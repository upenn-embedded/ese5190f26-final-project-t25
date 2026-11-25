#ifndef GAITSENSE_MOTOR_CUE_H
#define GAITSENSE_MOTOR_CUE_H

#include <stdbool.h>
#include <stdint.h>

#define MOTOR_CUE_MIN_SPM 60U
#define MOTOR_CUE_MAX_SPM 180U
#define MOTOR_CUE_STEP_SPM 10U

typedef struct {
    uint16_t period_ms;
    uint8_t duty_pct;
    bool running;
} motor_cue_status_t;

void motor_cue_init(void);
/* Called only by the shared Timer1 ISR, once per millisecond. */
void motor_cue_tick(void);
/* Main-loop API; protects ISR-shared state. */
bool motor_cue_command(uint8_t command);
/* One cue per step. Setting cadence never starts a stopped motor. */
bool motor_cue_set_cadence(uint8_t steps_per_minute);
void motor_cue_get_status(motor_cue_status_t *status);
void motor_cue_stop(void);
void motor_cue_log_status(void);

#endif
