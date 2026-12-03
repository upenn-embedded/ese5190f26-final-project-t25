#ifndef GAITSENSE_MOTOR_H
#define GAITSENSE_MOTOR_H

#include <stdbool.h>
#include <stdint.h>

/*
 振动电机：按设定的步频，每一步振动一下（BOARD_MOTOR_CUE_ON_MS 毫秒）。
 引脚在 config.h；PWM 定时器（Timer2）的配置在 system_init.c。
 */

#define MOTOR_CUE_MIN_SPM 60U   // 步频范围，步/分钟
#define MOTOR_CUE_MAX_SPM 180U
#define MOTOR_CUE_STEP_SPM 10U

typedef struct {
    uint16_t period_ms; // 两次振动的间隔
    uint8_t duty_pct;   // 振动强度（PWM 占空比），现在固定 100
    bool running;
} motor_cue_status_t;

/* Called only by the shared Timer1 ISR, once per millisecond. */
void motor_cue_tick(void);
/* Main-loop API; protects ISR-shared state. command: 's' start, 'm' stop. */
bool motor_cue_command(uint8_t command);
/* One cue per step. Setting cadence never starts a stopped motor. */
bool motor_cue_set_cadence(uint8_t steps_per_minute);
void motor_cue_get_status(motor_cue_status_t *status);
void motor_cue_stop(void);

#endif
