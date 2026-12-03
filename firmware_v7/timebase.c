#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "timebase.h"
#ifdef GAITSENSE_DUAL_MODE
#include "buttons.h"
#endif
#ifdef ENABLE_MOTOR
#include "motor.h"
#endif

static volatile uint32_t tick_ms;
#ifdef GAITSENSE_DUAL_MODE
#define BUTTON_SCAN_PERIOD_MS 5U
static uint8_t button_scan_ticks;
#endif

// 每 1 ms 一次：计时，每 5 ms 扫描一次按钮，推进振动节拍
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
