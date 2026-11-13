#include "board_config.h"
#include "motor.h"

#include <avr/io.h>

void motor_init(void)
{
    PRR0 &= ~(1 << PRTIM2);
    TCCR2B = 0;
    TCCR2A = 0;
    TIMSK2 = 0;
    BOARD_MOTOR_PORT &= ~(1 << BOARD_MOTOR_BIT);
    BOARD_MOTOR_DDR |= (1 << BOARD_MOTOR_BIT);
    TCNT2 = 0;
    OCR2B = 0;

    /* Fast PWM, TOP=255; 16 MHz / 64 / 256 = 976.5625 Hz.
     * OC2B stays disconnected until a nonzero duty is requested.
     */
    TCCR2A = (1 << WGM21) | (1 << WGM20);
    TCCR2B = (1 << CS22);
}

void motor_set_percent(uint8_t percent)
{
    if (percent == 0) {
        BOARD_MOTOR_PORT &= ~(1 << BOARD_MOTOR_BIT);
        TCCR2A &= ~((1 << COM2B1) | (1 << COM2B0));
    } else if (percent >= 100) {
        BOARD_MOTOR_PORT |= (1 << BOARD_MOTOR_BIT);
        TCCR2A &= ~((1 << COM2B1) | (1 << COM2B0));
    } else {
        /* Fast PWM high time is (OCR2B + 1) timer clocks. */
        uint16_t high_ticks = ((uint16_t)percent * 256U + 50U) / 100U;
        OCR2B = (uint8_t)(high_ticks - 1U);
        TCCR2A = (TCCR2A & ~(1 << COM2B0)) | (1 << COM2B1);
    }
}

void motor_stop(void)
{
    motor_set_percent(0);
}
