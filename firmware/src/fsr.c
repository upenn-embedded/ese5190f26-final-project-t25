#include "fsr.h"
#include "adc.h"

#include <avr/io.h>
#include <util/delay.h>
#include <string.h>

static uint16_t baseline[FSR_COUNT];
static uint32_t cal_sum[FSR_COUNT];
static uint8_t cal_samples;
static fsr_cal_state_t cal_state;

void fsr_cal_start(void)
{
    uint8_t i;
    for (i = 0; i < FSR_COUNT; ++i) cal_sum[i] = 0;
    cal_samples = 0;
    cal_state = FSR_CAL_RUNNING;
}

void fsr_cal_abort(void) { cal_state = FSR_CAL_IDLE; }
fsr_cal_state_t fsr_cal_state(void) { return cal_state; }

static void calibration_sample(const uint16_t *raw)
{
    uint8_t i;
    for (i = 0; i < FSR_COUNT; ++i) cal_sum[i] += raw[i];
    if (++cal_samples < FSR_CAL_SAMPLES) return;
    for (i = 0; i < FSR_COUNT; ++i) {
        if (cal_sum[i] / FSR_CAL_SAMPLES > FSR_CAL_MAX_BASELINE) {
            cal_state = FSR_CAL_FAILED;
            return;
        }
    }
    for (i = 0; i < FSR_COUNT; ++i)
        baseline[i] = (uint16_t)(cal_sum[i] / FSR_CAL_SAMPLES);
    cal_state = FSR_CAL_READY;
}

void fsr_init(void)
{
    adc_init();
    DDRC &= (uint8_t)~(FSR_COUNT == 8 ? 0x3F : 0x0F);
    PORTC &= (uint8_t)~(FSR_COUNT == 8 ? 0x3F : 0x0F);
#if FSR_COUNT == 8
    DDRE &= (uint8_t)~((1 << PE2) | (1 << PE3));
    PORTE &= (uint8_t)~((1 << PE2) | (1 << PE3));
#endif
    DIDR0 = FSR_COUNT == 8 ? 0xFF : 0x0F;
    fsr_cal_abort();
}

void fsr_sample_gap(fsr_data_t *data)
{
    memset(data->foot, 0, sizeof(data->foot));
    data->left_pct = 0;
    if (cal_state == FSR_CAL_RUNNING) cal_state = FSR_CAL_FAILED;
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
        (void)adc_read(physical); /* discard first conversion after switching channel */
        raw[ch] = adc_read(physical);
    }
}

/* Blocking wrapper retained only for the standalone fsr_gait app. */
bool fsr_calibrate(void)
{
    uint16_t raw[FSR_COUNT];
    fsr_cal_start();
    while (cal_state == FSR_CAL_RUNNING) {
        read_all(raw);
        calibration_sample(raw);
        _delay_ms(FSR_PERIOD_MS);
    }
    return cal_state == FSR_CAL_READY;
}

uint16_t fsr_baseline(uint8_t sensor)
{
    return baseline[sensor];
}

static void update_foot(fsr_foot_t *f, const uint16_t *raw, const uint16_t *base, uint32_t now)
{
    uint16_t max_load = 0;
    bool want;
    uint8_t i;

    /* Loads and shares */
    f->total = 0;
    for (i = 0; i < FSR_PER_FOOT; ++i) {
        f->load[i] = raw[i] > base[i] ? raw[i] - base[i] : 0;
        f->total += f->load[i];
        if (f->load[i] > max_load) {
            max_load = f->load[i];
        }
    }
    for (i = 0; i < FSR_PER_FOOT; ++i) {
        f->pct[i] = f->total ? (uint8_t)(((uint32_t)f->load[i] * 100 + f->total / 2) / f->total) : 0;
    }

    /* Contact detection. The peak-relative rules stop the slow release tail of
     * the FSR from delaying lift-off or starting a false new contact.
     */
    if (!f->contact) {
        if (f->total < f->swing_min) {
            f->swing_min = f->total;
        }
        want = max_load >= FSR_ON_THRESHOLD && f->total >= f->swing_min + f->last_peak / FSR_REARM_DIV;
    } else {
        if (f->total > f->peak) {
            f->peak = f->total;
        }
        want = max_load >= FSR_OFF_THRESHOLD && f->total >= f->peak / FSR_LIFTOFF_DIV;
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
            f->swing_ms = (uint16_t)(f->first_ms - f->to_ms);
            f->new_cycle = true;
        }
        f->ic_ms = f->first_ms;
        f->have_ic = true;
        f->have_to = false;
        f->peak = f->total;
    } else { /* lift-off */
        f->to_ms = f->first_ms;
        f->have_to = true;
        f->last_peak = f->peak;
        f->swing_min = f->total;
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
    update_foot(&data->foot[FSR_LEFT], &raw[0], &baseline[0], now_ms);
#if FSR_COUNT == 8
    update_foot(&data->foot[FSR_RIGHT], &raw[4], &baseline[4], now_ms);
#endif

    both = (uint32_t)data->foot[FSR_LEFT].total + data->foot[FSR_RIGHT].total;
    data->left_pct = both ? (uint8_t)((data->foot[FSR_LEFT].total * 100UL + both / 2) / both) : 0;
}
