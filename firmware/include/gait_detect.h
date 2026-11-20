#ifndef GAITSENSE_GAIT_DETECT_H
#define GAITSENSE_GAIT_DETECT_H

#include "imu_service.h"

void gait_log_configuration(void);
void gait_process_frame(const imu_frame_t *frame);

#endif
