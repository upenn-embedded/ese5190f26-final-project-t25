#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "timebase.h"
#ifdef GAITSENSE_DUAL_MODE
#include "buttons.h"
#endif
#ifdef ENABLE_MOTOR
#include "motor_cue.h"
#endif

static volatile uint32_t tick_ms;
#ifdef GAITSENSE_DUAL_MODE
#define BUTTON_SCAN_PERIOD_MS 5U
static uint8_t button_scan_ticks;
#endif

ISR(TIMER1_COMPA_vect)
{
    ++tick_ms;
#ifdef GAITSENSE_DUAL_MODE
    if (++button_scan_ticks == BUTTON_SCAN_PERIOD_MS) {
        button_scan_ticks = 0;
        buttons_sample(tick_ms);
    }
#endif
#ifdef ENABLE_MOTOR
    motor_cue_tick();
#endif
}

uint32_t time_now_ms(void)
{
    uint32_t t;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { t = tick_ms; }
    return t;
}

bool time_has_elapsed(uint32_t start, uint16_t duration)
{
    return (uint32_t)(time_now_ms() - start) >= duration;
}

// f_tick = 16000000 / 64 / (249 + 1) = 1000 Hz
void timebase_initialize(void)
{
    PRR0 &= (uint8_t)~(1 << PRTIM1);
    TCCR1A = 0;
    TCCR1B = 0;
    TCNT1 = 0;
    OCR1A = 249U;
    TIFR1 = (1 << OCF1A);
    TIMSK1 = (1 << OCIE1A);
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);
}
