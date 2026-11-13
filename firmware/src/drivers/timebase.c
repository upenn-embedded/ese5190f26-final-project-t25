/* GaitSense：Timer1 1 ms 时基（16 MHz / 64 / 250）。 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "timebase.h"

static volatile uint32_t tick_ms;

ISR(TIMER1_COMPA_vect)
{
    ++tick_ms;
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

void timebase_initialize(void)
{
    PRR0 &= (uint8_t)~_BV(PRTIM1);
    TCCR1A = 0;
    TCCR1B = 0;
    TCNT1 = 0;
    OCR1A = 249U;
    TIFR1 = _BV(OCF1A);
    TIMSK1 = _BV(OCIE1A);
    TCCR1B = _BV(WGM12) | _BV(CS11) | _BV(CS10);
}
