#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "calibration.h"
#include "gait_detect.h"

#define LOG_FRAME_RESERVE 200U

int main(void)
{
    imu_frame_t frame;
    uint32_t now;
    uint8_t command;
    uint8_t boot_clkpr = board_initialize();
    log_startup(boot_clkpr);
    while (!time_has_elapsed(0, 100U)) { }
    calibration_log_configuration();
    while (!time_has_elapsed(0, 120U)) { }
    gait_log_configuration();
    imu_initialize();

    while (1) {
        now = time_now_ms();
       
        if (uart_read_command(&command))
        {
            calibration_command(0U, command, now);
        }
        calibration_service(now);
       
        if (log_tx_free() >= LOG_FRAME_RESERVE && imu_service(&frame))
        {
            calibration_process_frame(0U, &frame);
            log_raw_sample(&frame);
            calibration_log_frame(0U, &frame);
            gait_process_frame(0U, &frame);
            if (frame.io_error != IO_OK) 
            {
                log_imu_error(frame.io_error);
            }
        }
    }
}
