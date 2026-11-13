#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "calibration.h"

int main(void)
{
    imu_frame_t frame;
    uint8_t boot_clkpr = board_initialize();
    log_startup(boot_clkpr);
    while (!time_has_elapsed(0, 100U)) { }
    calibration_log_configuration();
    while (!time_has_elapsed(0, 120U)) { }
    imu_initialize();

    while (1) {
        calibration_service(time_now_ms());
        if (imu_service(&frame)) {
            calibration_process_frame(&frame);
            log_raw_sample(&frame);
            calibration_log_frame(&frame);
            if (!frame.raw_valid) log_imu_error(frame.io_error);
        }
    }
}
