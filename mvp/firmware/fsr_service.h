#ifndef GAITSENSE_FSR_SERVICE_H
#define GAITSENSE_FSR_SERVICE_H

#include "fsr.h"

/*
 把队友写的 fsr.c（读 ADC、去零点、判断着地和周期）接进主循环：
   - 每 10 ms 采一轮 8 个通道，采样不等串口缓冲，缓冲不够就少打一行并计数
   - 输出 F 行和 #FC 行，格式和仓库里 sensors 版本一样，电脑端的采集工具可以直接用
   - 给界面提供只读的数据

 F 行：F,seq,t_ms,adc0..adc7,cal_valid,contact_L,contact_R,
       cycle_L,stance_L,swing_L,cycle_R,stance_R,swing_R,skipped_ticks,dropped_logs
 */

#define FSR_PERIOD_MS 10U

void fsr_log_configuration(void);        // 输出 FSR 参数 #C
void fsr_service_initialize(void);       // 初始化 ADC 和引脚，从现在开始计 10 ms
void fsr_service(uint32_t now);          // 主循环每轮调用一次，到点才采样
void fsr_service_start_calibration(void);// 记零点：两只脚离地约 1 s
void fsr_service_abort_calibration(void);// 正在记零点时中止
const fsr_data_t *fsr_service_data(void);// 最近一次采样的结果，只读

#endif
