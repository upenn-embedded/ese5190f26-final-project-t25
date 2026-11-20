#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "calibration.h"
#include "gait_detect.h"
#include "fsr.h"
#ifdef ENABLE_MOTOR
#include "motor_cue.h"
#endif

#include <string.h>

#if FSR_COUNT == 8 && IMU_TWI_BUS == 0
#error "ADC4/5 conflict with TWI0: use TWI1 for eight FSRs"
#endif

#define FSR_PERIOD_MS 10U
#define IMU_LOG_RESERVE 200U
#define FSR_LOG_RESERVE 150U

static fsr_data_t fsr;
static uint32_t fsr_sequence, fsr_skipped, fsr_log_dropped;

static void field(uint32_t value)
{
    log_character(',');
    log_uint32(value);
}

static void log_fsr(uint32_t now)
{
    uint8_t i;
    if (log_tx_free() < FSR_LOG_RESERVE) {
        ++fsr_log_dropped;
        return;
    }
    log_begin_line(); LOG_TEXT("F");
    field(fsr_sequence); field(now);
    for (i = 0; i < FSR_COUNT; ++i) field(fsr.raw[i]);
    field(fsr_cal_state() == FSR_CAL_READY);
    field(fsr.foot[0].contact); field(fsr.foot[1].contact);
    for (i = 0; i < 2; ++i) {
        field(fsr.foot[i].cycle_ms);
        field(fsr.foot[i].stance_ms);
        field(fsr.foot[i].swing_ms);
    }
    field(fsr_skipped); field(fsr_log_dropped);
    if (!log_send_line()) ++fsr_log_dropped;
}

static void log_fsr_calibration(void)
{
    static uint8_t reported = 255;
    fsr_cal_state_t state = fsr_cal_state();
    if (reported == state || log_tx_free() < 80U) return;
    log_begin_line(); LOG_TEXT("#FC,state=");
    switch (state) {
    case FSR_CAL_RUNNING: LOG_TEXT("COLLECT"); break;
    case FSR_CAL_READY: LOG_TEXT("READY"); break;
    case FSR_CAL_FAILED: LOG_TEXT("FAILED"); break;
    default: LOG_TEXT("IDLE"); break;
    }
    if (log_send_line()) reported = state;
}

int main(void)
{
    imu_frame_t frame;
    uint32_t next_fsr, now;
    uint8_t command;
    uint8_t boot_clkpr = board_initialize();
#ifdef ENABLE_MOTOR
    motor_cue_init();
#endif
    fsr_init();
    log_startup(boot_clkpr);
    while (!time_has_elapsed(0, 100U)) { }
    calibration_log_configuration();
    while (!time_has_elapsed(0, 120U)) { }
    gait_log_configuration();
    while (!time_has_elapsed(0, 140U)) { }
    log_begin_line();
#ifdef ENABLE_MOTOR
    LOG_TEXT("#C,app=merged,motor=1,fsr_count=");
#else
    LOG_TEXT("#C,app=sensors,motor=0,fsr_count=");
#endif
    log_uint32(FSR_COUNT);
    LOG_TEXT(",imu_twi="); log_uint32(IMU_TWI_BUS);
    LOG_TEXT(",fsr_period_ms=10,fsr_cal_cmd=f,imu_cal_cmd=c,abort=x");
    log_send_line();
    imu_initialize();
    next_fsr = time_now_ms();

    while (1) {
        now = time_now_ms();
        if (uart_read_command(&command)) {
#ifdef ENABLE_MOTOR
            if (command == 'c' || command == 'C' || command == 'f' || command == 'F' ||
                command == 'x' || command == 'X') motor_cue_stop();
            (void)motor_cue_command(command);
#endif
            if (command == 'f' || command == 'F') {
                memset(&fsr, 0, sizeof(fsr));
                fsr_cal_start();
            } else {
                calibration_command(command, now);
                if ((command == 'x' || command == 'X') && fsr_cal_state() == FSR_CAL_RUNNING)
                    fsr_cal_abort();
            }
        }
        /* Sampling is never gated on serial-buffer space. Do not invent catch-up samples. */
        if ((int32_t)(now - next_fsr) >= 0) {
            uint32_t missed = (now - next_fsr) / FSR_PERIOD_MS;
            fsr_skipped += missed;
            next_fsr += (missed + 1U) * FSR_PERIOD_MS;
            ++fsr_sequence;
            fsr_update(now, &fsr);
            log_fsr(now);
        }
        calibration_service(time_now_ms());
        log_fsr_calibration();
#ifdef ENABLE_MOTOR
        motor_cue_log_status();
#endif
        if (log_tx_free() >= IMU_LOG_RESERVE && imu_service(&frame)) {
            calibration_process_frame(&frame);
            log_raw_sample(&frame);
            calibration_log_frame(&frame);
            gait_process_frame(&frame);
            if (frame.io_error != IO_OK) log_imu_error(frame.io_error);
        }
    }
}
