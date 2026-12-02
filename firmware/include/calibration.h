#ifndef GAITSENSE_CALIBRATION_H
#define GAITSENSE_CALIBRATION_H

#include "imu_service.h"
#include "gyro_bias.h"
#define CALIBRATION_TOTAL_MS (GB_SETTLE_MS + GB_COLLECT_MS)
gb_state_t calibration_state(uint8_t channel);
gb_reason_t calibration_reason(uint8_t channel);
uint16_t calibration_progress_ms(uint8_t channel, uint32_t now);
int16_t calibration_bias_centi_dps(uint8_t channel, uint8_t axis);
void calibration_request_report(void);

void calibration_log_configuration(void);
void calibration_command(uint8_t channel, uint8_t command, uint32_t now);
void calibration_service(uint32_t now);
/* Returns false on an invalid/discontinuous frame; updates cal_valid. */
bool calibration_process_frame(uint8_t channel, imu_frame_t *frame);
bool calibration_busy(void);
void calibration_log_frame(uint8_t channel, const imu_frame_t *frame);

#endif
