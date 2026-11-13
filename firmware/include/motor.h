#ifndef GAITSENSE_MOTOR_H
#define GAITSENSE_MOTOR_H

#include <stdint.h>

/* Owns Timer2 and PD3/OC2B. Initializes the MOSFET output LOW. */
void motor_init(void);

/* Electrical PWM duty, not calibrated vibration strength. Range: 0..100.
 * 0 disconnects PWM and drives LOW; 100 drives steady HIGH.
 * Call from one context, or protect main-loop calls if also used in an ISR.
 */
void motor_set_percent(uint8_t percent);
void motor_stop(void);

#endif
