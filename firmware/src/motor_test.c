#include "board_config.h"
#include "motor.h"
#include "uart.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdio.h>
#include <util/atomic.h>

/* Test-only scheduler. The integrated app can use its existing 1 ms timebase. */
static volatile uint16_t cue_period_ms = 1000;
static volatile uint16_t cue_phase_ms;
static volatile uint8_t cue_percent = 100;
static volatile uint8_t cue_running;

ISR(TIMER0_COMPA_vect)
{
    if (!cue_running) {
        return;
    }
    ++cue_phase_ms;
    if (cue_phase_ms >= cue_period_ms) {
        cue_phase_ms = 0;
        motor_set_percent(cue_percent);
    } else if (cue_phase_ms == BOARD_MOTOR_CUE_ON_MS) {
        motor_stop();
    }
}

static void test_tick_init(void)
{
    PRR0 &= ~(1 << PRTIM0);
    TCCR0B = 0;
    TCCR0A = (1 << WGM01);
    TCNT0 = 0;
    OCR0A = 249; /* 16 MHz / 64 / (249 + 1) = 1 kHz. */
    TIFR0 = (1 << OCF0A);
    TIMSK0 = (1 << OCIE0A);
    TCCR0B = (1 << CS01) | (1 << CS00);
}

static void print_status(void)
{
    char text[80];
    uint16_t period;
    uint8_t percent;
    uint8_t running;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        period = cue_period_ms;
        percent = cue_percent;
        running = cue_running;
    }
    snprintf(text, sizeof(text), "run=%u period_ms=%u on_ms=%u duty_pct=%u\r\n",
             (unsigned)running, (unsigned)period,
             (unsigned)BOARD_MOTOR_CUE_ON_MS, (unsigned)percent);
    uart_print(text);
}

static void handle_command(char command)
{
    if (command == '\r' || command == '\n' || command == ' ') {
        return;
    }
    if (command == '?') {
        uart_print("1/2/3:60/90/120 cues/min; s:start; x:stop; +/-:duty 10%; ?:help\r\n");
        print_status();
        return;
    }

    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        switch (command) {
        case '1':
        case '2':
        case '3':
            cue_period_ms = command == '1' ? 1000 : (command == '2' ? 667 : 500);
            /* Selecting a new rate restarts the cycle if already running. */
            cue_phase_ms = 0;
            motor_set_percent(cue_running ? cue_percent : 0);
            break;
        case 's':
            cue_phase_ms = 0;
            cue_running = 1;
            motor_set_percent(cue_percent);
            break;
        case 'x':
            cue_running = 0;
            cue_phase_ms = 0;
            motor_stop();
            break;
        case '+':
            if (cue_percent <= 90) {
                cue_percent += 10;
            }
            if (cue_running && cue_phase_ms < BOARD_MOTOR_CUE_ON_MS) {
                motor_set_percent(cue_percent);
            }
            break;
        case '-':
            if (cue_percent >= 10) {
                cue_percent -= 10;
            }
            if (cue_running && cue_phase_ms < BOARD_MOTOR_CUE_ON_MS) {
                motor_set_percent(cue_percent);
            }
            break;
        default:
            break;
        }
    }
    print_status();
}

int main(void)
{
    motor_init();
    uart_init();
    uart_enable_rx();
    test_tick_init();
    sei();

    uart_print("Motor test: OFF. PD3/OC2B, 976.56 Hz PWM. Send ? for commands.\r\n");
    print_status();
    while (1) {
        char command;
        if (uart_try_read(&command)) {
            handle_command(command);
        }
    }
}
