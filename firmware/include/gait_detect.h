#ifndef GAITSENSE_GAIT_DETECT_H
#define GAITSENSE_GAIT_DETECT_H

#include "imu_service.h"

// 给界面看的检测结果，只读。计数从上电开始累加，界面自己记“上次看到几”来算增量。
typedef struct gait_status {
    bool swing;            // 现在是否在摆动期（确认离地之后、确认触地之前）
    uint16_t heel_strikes; // 确认的触地次数（G,HS 行数）
    uint16_t cycles;       // 输出的步态周期数（P 行数）
    uint16_t missed;       // 摆动之后没等到触地尖峰的次数（LANDING 超时）
    uint16_t cycle_ms;     // 最近一个周期
    uint16_t stance_ms;    // 其中的支撑期
} gait_status_t;

void gait_reset(uint8_t channel);
void gait_log_configuration(void);                 // 输出检测参数 #C 和 G、P 行表头
void gait_process_frame(uint8_t channel, const imu_frame_t *frame);
const gait_status_t *gait_status(uint8_t channel);

#endif
