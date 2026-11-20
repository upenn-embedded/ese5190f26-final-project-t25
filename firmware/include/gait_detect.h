#ifndef GAITSENSE_GAIT_DETECT_H
#define GAITSENSE_GAIT_DETECT_H

#include "imu_service.h"

void gait_log_configuration(void);                 // 输出检测参数 #C 和 G、P 行表头
void gait_process_frame(const imu_frame_t *frame); // 喂一帧；确认到事件输出 G 行，周期完成输出 P 行

#endif
