#ifndef GAITSENSE_IMU_SERVICE_H
#define GAITSENSE_IMU_SERVICE_H

#include "i2c.h"

#ifdef IMU_PCA9546A
#define IMU_CHANNEL_COUNT 2U
#else
#define IMU_CHANNEL_COUNT 1U
#endif

typedef struct imu_frame {
    uint32_t seq, t_ms, t_read_ms;
    int16_t accel_raw[3], gyro_raw[3];
    imu_error_t io_error;
    bool cal_valid; /* the gyro bias of this IMU is known, so gait detection may use the frame */
} imu_frame_t;

void imu_initialize(void);
bool imu_service(imu_frame_t *frame);

#ifdef IMU_PCA9546A
bool imu_service_secondary(imu_frame_t *frame);
#endif

#endif
