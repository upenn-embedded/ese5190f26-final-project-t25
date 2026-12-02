#include <assert.h>
#include <stdio.h>
#include <avr/io.h>
#include "buttons.h"
#include "timebase.h"

uint8_t DDRB, PORTB, PINB, DDRD, PORTD, PIND, PRR0, TCCR1A, TCCR1B, TIFR1, TIMSK1;
uint16_t TCNT1, OCR1A;

void TIMER1_COMPA_vect(void);

static void tick(unsigned count)
{
    for (unsigned i = 0; i < count; ++i) TIMER1_COMPA_vect();
}

int main(void)
{
    PINB = 1 << PB7;
    PIND = (1 << PD2) | (1 << PD5);
    timebase_initialize();
    tick(5);
    buttons_initialize();

    /* A short bounce produces no event. */
    PIND &= (uint8_t)~(1 << PD2);
    tick(5);
    PIND |= 1 << PD2;
    tick(35);
    assert(buttons_take_event() == BUTTON_NONE);

    /* Simultaneous SW0 and B presses are both queued after a stable release. */
    PINB &= (uint8_t)~(1 << PB7);
    PIND &= (uint8_t)~(1 << PD5);
    tick(35);
    PINB |= 1 << PB7;
    PIND |= 1 << PD5;
    tick(34);
    assert(buttons_take_event() == BUTTON_NONE);
    tick(1);
    assert(buttons_take_event() == BUTTON_A_SHORT);
    assert(buttons_take_event() == BUTTON_B_SHORT);
    assert(buttons_take_event() == BUTTON_NONE);

    PIND &= (uint8_t)~(1 << PD5);
    tick(35 + BUTTON_LONG_PRESS_MS - 1);
    assert(buttons_take_event() == BUTTON_NONE);
    tick(1);
    assert(buttons_take_event() == BUTTON_B_LONG);
    PIND |= 1 << PD5;
    tick(35);
    assert(buttons_take_event() == BUTTON_NONE);
    puts("PASS");
    return 0;
}
