#ifndef GAITSENSE_MOTOR_CUE_H
#define GAITSENSE_MOTOR_CUE_H

#include <stdbool.h>
#include <stdint.h>

void motor_cue_init(void);
/* Called only by the shared Timer1 ISR, once per millisecond. */
void motor_cue_tick(void);
/* Main-loop API; protects ISR-shared state. */
bool motor_cue_command(uint8_t command);
void motor_cue_stop(void);
void motor_cue_log_status(void);

#endif
