#ifndef GAITSENSE_CALIBRATION_H
#define GAITSENSE_CALIBRATION_H

#include "imu_service.h"

void calibration_log_configuration(void);
void calibration_service(uint32_t now);

/* 每个新结果调用一次：更新校准并填写本帧的校正值/有效性，不输出日志。
 * 原始帧无效时不改变校准状态（窗口内出错由间隔检查拒绝）；校正值为0且cal_valid=false。
 */
void calibration_process_frame(imu_frame_t *frame);

/* main先输出S，再调用此函数；每10个有效原始帧输出一次B，帧本身不变。 */
void calibration_log_frame(const imu_frame_t *frame);

#endif
