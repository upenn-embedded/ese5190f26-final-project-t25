#ifndef GAITSENSE_IMU_SERVICE_H
#define GAITSENSE_IMU_SERVICE_H

#include "twi0.h"

typedef struct imu_frame {
    uint32_t seq, t_poll_ms, t_done_ms;
    int16_t accel_raw[3], gyro_raw[3];
    bool raw_valid;
    imu_error_t io_error;
    int32_t gyro_mdps[3];
    bool cal_valid;
    uint32_t cal_id;
} imu_frame_t;

void imu_initialize(void);

bool imu_service(imu_frame_t *frame);

void log_raw_sample(const imu_frame_t *frame);
void log_imu_error(imu_error_t error);

#endif
