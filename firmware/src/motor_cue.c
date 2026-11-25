#include "motor_cue.h"
#include "motor.h"
#include "board_config.h"
#include "uart_log.h"
#include <util/atomic.h>

static volatile uint16_t period_ms = 1000;
static volatile uint16_t phase_ms;
static volatile uint8_t percent = 100;
static volatile uint8_t running;
static bool status_pending = true;

void motor_cue_init(void)
{
    motor_init();
    motor_cue_stop();
}

void motor_cue_tick(void)
{
    if (!running) return;
    if (++phase_ms >= period_ms) {
        phase_ms = 0;
        motor_set_percent(percent);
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
    status_pending = true;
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
        motor_set_percent(running ? percent : 0);
    }
    status_pending = true;
    return true;
}

void motor_cue_get_status(motor_cue_status_t *status)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        status->period_ms = period_ms;
        status->duty_pct = percent;
        status->running = running != 0;
    }
}

bool motor_cue_command(uint8_t command)
{
    bool handled = true;
    if (command >= '1' && command <= '3')
        return motor_cue_set_cadence(command == '1' ? 60U : command == '2' ? 90U : 120U);
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        switch (command) {
        case 's':
            running = 1;
            phase_ms = 0;
            motor_set_percent(percent);
            break;
        case 'm':
            running = 0;
            phase_ms = 0;
            motor_stop();
            break;
        case '+':
            if (percent <= 90) percent += 10;
            if (running && phase_ms < BOARD_MOTOR_CUE_ON_MS) motor_set_percent(percent);
            break;
        case '-':
            if (percent >= 10) percent -= 10;
            if (running && phase_ms < BOARD_MOTOR_CUE_ON_MS) motor_set_percent(percent);
            break;
        case '?': break;
        default: handled = false; break;
        }
    }
    if (handled) status_pending = true;
    return handled;
}

void motor_cue_log_status(void)
{
    uint16_t period;
    uint8_t duty, run;
    if (!status_pending || log_tx_free() < 100U) return;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        period = period_ms;
        duty = percent;
        run = running;
    }
    log_begin_line(); LOG_TEXT("#M,run="); log_uint32(run);
    LOG_TEXT(",period_ms="); log_uint32(period);
    LOG_TEXT(",on_ms="); log_uint32(BOARD_MOTOR_CUE_ON_MS);
    LOG_TEXT(",duty_pct="); log_uint32(duty);
    if (log_send_line()) status_pending = false;
}
