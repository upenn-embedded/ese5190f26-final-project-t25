#ifndef GAITSENSE_APP_CONTROL_H
#define GAITSENSE_APP_CONTROL_H
#include "fsr.h"
void app_command(uint8_t command, uint32_t now);
bool app_set_cadence(uint8_t steps_per_minute);
const fsr_data_t *app_fsr_data(void);
void app_fsr_abort(void);
#endif
