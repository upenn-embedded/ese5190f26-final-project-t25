#include "fsr.h"
#include "adc.h"

#include <avr/io.h>
#include <util/delay.h>

static uint16_t baseline[FSR_COUNT];

void fsr_init(void)
{
    adc_init();
    DIDR0 = 0xFF; /* digital input buffers off on ADC0-7 */
}

static void read_all(uint16_t raw[FSR_COUNT])
{
    uint8_t ch;
    for (ch = 0; ch < FSR_COUNT; ++ch) {
        (void)adc_read(ch); /* discard first conversion after switching channel */
        raw[ch] = adc_read(ch);
    }
}

bool fsr_calibrate(void)
{
    uint32_t sum[FSR_COUNT] = {0};
    uint16_t raw[FSR_COUNT];
    uint8_t i;
    uint8_t n;

    for (n = 0; n < FSR_CAL_SAMPLES; ++n) {
        read_all(raw);
        for (i = 0; i < FSR_COUNT; ++i) {
            sum[i] += raw[i];
        }
        _delay_ms(10);
    }
    for (i = 0; i < FSR_COUNT; ++i) {
        baseline[i] = (uint16_t)(sum[i] / FSR_CAL_SAMPLES);
        if (baseline[i] > FSR_CAL_MAX_BASELINE) {
            return false;
        }
    }
    return true;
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
    uint16_t raw[FSR_COUNT];
    uint32_t both;

    read_all(raw);
    update_foot(&data->foot[FSR_LEFT], &raw[0], &baseline[0], now_ms);
    update_foot(&data->foot[FSR_RIGHT], &raw[4], &baseline[4], now_ms);

    both = (uint32_t)data->foot[FSR_LEFT].total + data->foot[FSR_RIGHT].total;
    data->left_pct = both ? (uint8_t)((data->foot[FSR_LEFT].total * 100UL + both / 2) / both) : 0;
}
