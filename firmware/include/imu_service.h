#ifndef GAITSENSE_IMU_SERVICE_H
#define GAITSENSE_IMU_SERVICE_H

#include "twi.h"

#ifdef IMU_PCA9546A
#define IMU_CHANNEL_COUNT 2U
#else
#define IMU_CHANNEL_COUNT 1U
#endif

typedef struct imu_frame {
    uint32_t seq, t_ms, t_read_ms;
    int16_t accel_raw[3], gyro_raw[3];
    imu_error_t io_error;
    int32_t gyro_mdps[3];
    bool cal_valid;
    uint32_t cal_id;
} imu_frame_t;

void imu_initialize(void);
void imu_log_configuration(void);
bool imu_service(imu_frame_t *frame);
void log_raw_sample(const imu_frame_t *frame);
void log_imu_error(imu_error_t error);

#ifdef IMU_PCA9546A
bool imu_service_secondary(imu_frame_t *frame);
void log_secondary_imu_sample(const imu_frame_t *frame);
void log_secondary_imu_error(imu_error_t error);
#endif

#endif
