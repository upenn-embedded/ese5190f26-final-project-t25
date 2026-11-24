#ifndef GAITSENSE_CALIBRATION_H
#define GAITSENSE_CALIBRATION_H

#include "imu_service.h"
#include "gyro_bias.h"

#define CALIBRATION_TOTAL_MS (GB_SETTLE_MS + GB_COLLECT_MS) // 静置 3 s + 采集 5 s

// 给界面看的校准状态，只读
gb_state_t calibration_state(void);
gb_reason_t calibration_reason(void);                // 失败原因，只在 GB_FAILED 时有意义
uint16_t calibration_progress_ms(uint32_t now);      // 进度：0 到 CALIBRATION_TOTAL_MS
int16_t calibration_bias_centi_dps(uint8_t axis);    // 零偏，单位 0.01 dps，只在 GB_READY 时有意义

void calibration_log_configuration(void);
void calibration_command(uint8_t command, uint32_t now);
void calibration_service(uint32_t now);
void calibration_process_frame(imu_frame_t *frame);
void calibration_log_frame(const imu_frame_t *frame);

#endif
