#ifndef GAITSENSE_CALIBRATION_H
#define GAITSENSE_CALIBRATION_H

#include "imu_service.h"

void calibration_log_configuration(void);
void calibration_command(uint8_t command, uint32_t now);
void calibration_service(uint32_t now);
void calibration_process_frame(imu_frame_t *frame);
void calibration_log_frame(const imu_frame_t *frame);

#endif
