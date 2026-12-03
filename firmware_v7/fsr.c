#include "fsr.h"
#include "adc.h"

#include <avr/pgmspace.h>
#include <string.h>

/* V6 (2026-12-03): loads are computed from the sensor's conductance, not from the ADC voltage.
 * This applies to the numbers that are shown (load[], total, left_pct). Contact detection still
 * uses ADC counts above the unloaded reading, as in the team repository: in conductance units one
 * hard step gives a peak in the thousands, and the rule "a new contact must rise 1/8 of the last
 * peak" then ignored every lighter step.
 *
 * The GHF10 sensor's conductance (1 / resistance) is proportional to force; its datasheet gives a
 * linearity of 0.99. The divider voltage is not: raw = 1023 * R1 / (Rs + R1) flattens out as force
 * grows. Solving for the conductance gives 1 / Rs proportional to raw / (1023 - raw).
 *
 * fsr_conductance() returns raw * 1023 / (1023 - raw). For small readings this equals the ADC
 * count; for larger readings it keeps growing in
 * proportion to force where the ADC count would level off. Subtracting the unloaded value then
 * gives the same number for the same added force whether the sensor idles at 0 or at 400.
 *
 * It is still a relative number, NOT newtons: the factor from conductance to force differs from
 * sensor to sensor and is not in the datasheet.
 *
 * The table holds the value at every 16th ADC count from 0 to 928, with linear interpolation in
 * between (within 1 % of the exact value). Above 928 one ADC count is worth more
 * than 100 units, so the reading is held at the last entry: 9993 is "off scale".
 */
#define CONDUCTANCE_STEPS 58U
static const uint16_t conductance_table[CONDUCTANCE_STEPS + 1U] PROGMEM = {
    0U, 16U, 33U, 50U, 68U, 87U, 106U, 126U, 146U, 168U,
    190U, 213U, 236U, 261U, 287U, 314U, 341U, 371U, 401U, 433U,
    466U, 500U, 537U, 575U, 615U, 657U, 701U, 748U, 797U, 849U,
    904U, 963U, 1025U, 1091U, 1162U, 1237U, 1318U, 1405U, 1499U, 1600U,
    1709U, 1829U, 1959U, 2101U, 2258U, 2431U, 2623U, 2839U, 3081U, 3356U,
    3670U, 4033U, 4456U, 4957U, 5559U, 6295U, 7217U, 8405U, 9993U,
};

static uint16_t fsr_conductance(uint16_t raw)
{
    uint8_t step = (uint8_t)(raw >> 4), rest = (uint8_t)(raw & 15U);
    uint16_t low, high;
    if (raw >= CONDUCTANCE_STEPS * 16U) return pgm_read_word(&conductance_table[CONDUCTANCE_STEPS]);
    low = pgm_read_word(&conductance_table[step]);
    high = pgm_read_word(&conductance_table[step + 1U]);
    return (uint16_t)(low + (((uint16_t)(high - low) * rest) >> 4)); /* (high - low) * 15 fits 16 bits */
}

static uint16_t baseline[FSR_COUNT];           /* unloaded ADC reading: what contact detection subtracts */
static uint16_t baseline_conductance[FSR_COUNT]; /* the same in conductance units: what loads subtract */
static uint32_t cal_sum[FSR_COUNT];
static uint8_t cal_samples;
static uint8_t cal_failed_sensor = FSR_COUNT; /* which sensor read too high; FSR_COUNT = none */
static fsr_cal_state_t cal_state;

void fsr_cal_start(void)
{
    uint8_t i;
    for (i = 0; i < FSR_COUNT; ++i) cal_sum[i] = 0;
    cal_samples = 0;
    cal_failed_sensor = FSR_COUNT;
    cal_state = FSR_CAL_RUNNING;
}

uint8_t fsr_cal_failed_sensor(void) { return cal_failed_sensor; }

uint16_t fsr_baseline(uint8_t sensor) { return baseline[sensor]; }

void fsr_cal_abort(void) { cal_state = FSR_CAL_IDLE; }
fsr_cal_state_t fsr_cal_state(void) { return cal_state; }

static void calibration_sample(const uint16_t *raw)
{
    uint8_t i;
    for (i = 0; i < FSR_COUNT; ++i) cal_sum[i] += raw[i];
    if (++cal_samples < FSR_CAL_SAMPLES) return;
    for (i = 0; i < FSR_COUNT; ++i) {
        if (cal_sum[i] / FSR_CAL_SAMPLES > FSR_CAL_MAX_BASELINE) {
            cal_failed_sensor = i;
            cal_state = FSR_CAL_FAILED;
            return;
        }
    }
    for (i = 0; i < FSR_COUNT; ++i)
        baseline[i] = (uint16_t)(cal_sum[i] / FSR_CAL_SAMPLES);
    for (i = 0; i < FSR_COUNT; ++i)
        baseline_conductance[i] = fsr_conductance(baseline[i]);
    cal_state = FSR_CAL_READY;
}

void fsr_sample_gap(fsr_data_t *data)
{
    memset(data->foot, 0, sizeof(data->foot));
    data->left_pct = 0;
    /* V6 (2026-12-03): a pause no longer fails a running zeroing. The baseline is an average of
     * FSR_CAL_SAMPLES readings; when they were taken does not matter. On the two-IMU build the
     * main loop slips FSR ticks many times a second (measured 56 per second in PC mode), so the
     * old rule "any missed tick fails the zeroing" could never be satisfied. */
}

static void read_all(uint16_t raw[FSR_COUNT])
{
    uint8_t ch;
    for (ch = 0; ch < FSR_COUNT; ++ch) {
        uint8_t physical = ch;
#if defined(FSR_SWAP_LEFT_HEEL_TOE) && FSR_SWAP_LEFT_HEEL_TOE
        /* Logical order remains heel, medial, lateral, toe, then right foot. */
        if (ch == 0U) physical = 3U;
        else if (ch == 3U) physical = 0U;
#endif
#if FSR_COUNT == 8 && FSR_SWAP_RIGHT_HEEL_TOE
        if (ch == 4U) physical = 7U;
        else if (ch == 7U) physical = 4U;
#endif
        (void)adc_read(physical); /* discard first conversion after switching channel */
        raw[ch] = adc_read(physical);
    }
}

/* base[] is the unloaded reading in ADC counts, base_conductance[] the same in conductance units. */
static void update_foot(fsr_foot_t *f, const uint16_t *raw, const uint16_t *base,
                        const uint16_t *base_conductance, uint32_t now)
{
    uint16_t max_counts = 0, sum_counts = 0; /* ADC counts above baseline: what contact detection uses */
    bool want;
    uint8_t i;

    f->total = 0;
    for (i = 0; i < FSR_PER_FOOT; ++i) {
        uint16_t value = fsr_conductance(raw[i]);
        uint16_t counts = raw[i] > base[i] ? (uint16_t)(raw[i] - base[i]) : 0U;
        f->load[i] = value > base_conductance[i] ? value - base_conductance[i] : 0;
        f->total += f->load[i];
        sum_counts = (uint16_t)(sum_counts + counts);
        if (counts > max_counts) {
            max_counts = counts;
        }
    }

    /* Contact detection. The peak-relative rules stop the slow release tail of
     * the FSR from delaying lift-off or starting a false new contact.
     */
    if (!f->contact) {
        /* V6: the "1/8 of the last peak" rule must not last for ever. After FSR_REARM_TIMEOUT_MS
         * without a contact the release tail is long over, so a rise of FSR_ON_THRESHOLD above the
         * swing minimum is enough again. last_peak is nonzero only after a lift-off, so to_ms is valid. */
        if (f->last_peak > FSR_ON_THRESHOLD * FSR_REARM_DIV
            && (uint32_t)(now - f->to_ms) > FSR_REARM_TIMEOUT_MS) {
            f->last_peak = FSR_ON_THRESHOLD * FSR_REARM_DIV;
        }
        if (sum_counts < f->swing_min) {
            f->swing_min = sum_counts;
        }
        want = max_counts >= FSR_ON_THRESHOLD && sum_counts >= f->swing_min + f->last_peak / FSR_REARM_DIV;
    } else {
        if (sum_counts > f->peak) {
            f->peak = sum_counts;
        }
        want = max_counts >= FSR_OFF_THRESHOLD && sum_counts >= f->peak / FSR_LIFTOFF_DIV;
    }

    if (want == f->contact) {
        f->count = 0;
        return;
    }
    if (f->count == 0) {
        f->first_ms = now; /* event time = first sample of the change */
    }
    if (++f->count < FSR_DEBOUNCE_SAMPLES) {
        return;
    }
    f->count = 0;
    f->contact = want;

    if (want) { /* initial contact */
        if (f->have_ic && f->have_to && f->first_ms - f->ic_ms <= FSR_MAX_CYCLE_MS) {
            f->cycle_ms = (uint16_t)(f->first_ms - f->ic_ms);
            f->stance_ms = (uint16_t)(f->to_ms - f->ic_ms);
        }
        f->ic_ms = f->first_ms;
        f->have_ic = true;
        f->have_to = false;
        f->peak = sum_counts;
    } else { /* lift-off */
        f->to_ms = f->first_ms;
        f->have_to = true;
        f->last_peak = f->peak;
        f->swing_min = sum_counts;
    }
}

void fsr_update(uint32_t now_ms, fsr_data_t *data)
{
    uint16_t *raw = data->raw;
    uint32_t both;

    read_all(raw);
    if (cal_state == FSR_CAL_RUNNING) {
        calibration_sample(raw);
        return;
    }
    if (cal_state != FSR_CAL_READY) return;
    update_foot(&data->foot[FSR_LEFT], &raw[0], &baseline[0], &baseline_conductance[0], now_ms);
#if FSR_COUNT == 8
    update_foot(&data->foot[FSR_RIGHT], &raw[4], &baseline[4], &baseline_conductance[4], now_ms);
#endif

    both = (uint32_t)data->foot[FSR_LEFT].total + data->foot[FSR_RIGHT].total;
    data->left_pct = both ? (uint8_t)((data->foot[FSR_LEFT].total * 100UL + both / 2) / both) : 0;
}
