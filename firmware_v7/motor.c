#include <avr/io.h>
#include <util/atomic.h>
#include "config.h"
#include "motor.h"

// ---- 输出：PD3 / OC2B，Timer2 已经由 system_init.c 配成约 977 Hz 的快速 PWM ----

/* Electrical PWM duty, not calibrated vibration strength. Range: 0..100.
 * 0 disconnects PWM and drives LOW; 100 drives steady HIGH.
 * Called from the 1 ms interrupt and, with interrupts off, from the main loop.
 */
static void motor_set_percent(uint8_t percent)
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

static void motor_stop(void)
{
    motor_set_percent(0);
}

// ---- 节拍：每隔 period_ms 振动 BOARD_MOTOR_CUE_ON_MS ----

static volatile uint16_t period_ms = 1000;
static volatile uint16_t phase_ms;
/* The vibration strength is fixed (the commands that changed it came only from the serial port).
 * Cadence is set from the Pacing page. */
#define CUE_PERCENT 100U
static volatile uint8_t running;

void motor_cue_tick(void)
{
    if (!running) return;
    if (++phase_ms >= period_ms) {
        phase_ms = 0;
        motor_set_percent(CUE_PERCENT);
    } else if (phase_ms == BOARD_MOTOR_CUE_ON_MS) {
        motor_stop();
    }
}

void motor_cue_stop(void)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        running = 0;
        phase_ms = 0;
        motor_stop();
    }
}

bool motor_cue_set_cadence(uint8_t steps_per_minute)
{
    uint16_t period;
    if (steps_per_minute < MOTOR_CUE_MIN_SPM || steps_per_minute > MOTOR_CUE_MAX_SPM
        || steps_per_minute % MOTOR_CUE_STEP_SPM != 0U) return false;
    /* Round to the nearest 1 ms tick; keep division outside the atomic block. */
    period = (uint16_t)((60000UL + steps_per_minute / 2U) / steps_per_minute);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        period_ms = period;
        phase_ms = 0;
        motor_set_percent(running ? CUE_PERCENT : 0);
    }
    return true;
}

void motor_cue_get_status(motor_cue_status_t *status)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        status->period_ms = period_ms;
        status->duty_pct = CUE_PERCENT;
        status->running = running != 0;
    }
}

bool motor_cue_command(uint8_t command)
{
    if (command == 's') {
        ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
            running = 1;
            phase_ms = 0;
            motor_set_percent(CUE_PERCENT);
        }
        return true;
    }
    if (command == 'm') {
        motor_cue_stop();
        return true;
    }
    return false;
}
