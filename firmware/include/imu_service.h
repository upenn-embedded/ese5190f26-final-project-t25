#ifndef GAITSENSE_IMU_SERVICE_H
#define GAITSENSE_IMU_SERVICE_H

#include "twi0.h"

typedef struct imu_frame {
    uint32_t seq, t_poll_ms, t_done_ms;
    /* 传感器坐标 XYZ；加速度 0.122 mg/LSB，角速度 17.5 mdps/LSB。 */
    int16_t accel_raw[3], gyro_raw[3];
    bool raw_valid;
    imu_error_t io_error; /* IO_OK 表示本帧通信成功。 */
    /* 校准模块在每个有效原始帧上补齐；cal_valid=false 时不可使用。 */
    int32_t gyro_mdps[3];
    bool cal_valid;
    uint32_t cal_id;
} imu_frame_t;

/* 开中断后调用一次，让第一次传感器配置立即进行（否则要等 1 s 重试间隔）。 */
void imu_initialize(void);

/* true：发布一个新结果，raw_valid 区分完整帧和错误事件。
 * false：没有新结果，frame 保持不变，调用者不可重复处理旧帧。
 * 无效帧的轴值清零，仅用于占位；不得把它们解释成测得的零。
 * 时间戳是 MCU 观察/读完时刻，不保证六轴严格同时转换。
 */
bool imu_service(imu_frame_t *frame);

/* 由 main 对每个新结果调用：S 行每个结果一行；#E 行只在 raw_valid=false 时输出原因。 */
void log_raw_sample(const imu_frame_t *frame);
void log_imu_error(imu_error_t error);

#endif
