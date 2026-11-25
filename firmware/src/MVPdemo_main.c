/* MCU calibration/gait processing; UART backpressure never gates sampling. */
#include <string.h>
#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "calibration.h"
#include "gait_detect.h"
#include "fsr.h"
#include "motor_cue.h"
#include "runtime_mode.h"
#include "buttons.h"
#include "ui.h"
#include "app_control.h"

#if FSR_COUNT != 8 || IMU_TWI_BUS != 1
#error "MVPdemo requires eight FSRs and TWI1 on PE0/PE1"
#endif
#if !defined(FSR_SWAP_LEFT_HEEL_TOE) || FSR_SWAP_LEFT_HEEL_TOE != 1
#error "MVPdemo expects left heel on ADC3 and toe on ADC0"
#endif

#define FSR_PERIOD_MS 10U
#define RAW_IMU_LINE_MAX 80U

static fsr_data_t fsr;
static uint32_t fsr_seq, skipped_ticks, fsr_dropped, imu_dropped;
static uint8_t fsr_reported = 255U, report_step = 8U, boot_clock;
static bool fsr_baseline_pending;
const fsr_data_t *app_fsr_data(void) { return &fsr; }
void app_fsr_abort(void) { if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort(); }

static void field32(uint32_t value) { log_character(','); log_uint32(value); }
static void field16(uint16_t value) { log_character(','); log_uint16(value); }

static void log_fsr(uint32_t now)
{
    uint8_t i;
    log_begin_line(); LOG_TEXT("F"); field32(fsr_seq); field32(now);
    for (i = 0; i < FSR_COUNT; ++i) field16(fsr.raw[i]);
    field16(fsr_cal_state() == FSR_CAL_READY);
    field16(fsr.foot[0].contact); field16(fsr.foot[1].contact);
    for (i = 0; i < 2U; ++i) {
        field16(fsr.foot[i].cycle_ms);
        field16(fsr.foot[i].stance_ms);
        field16(fsr.foot[i].swing_ms);
    }
    field32(skipped_ticks); field32(fsr_dropped);
    if (!log_send_line()) ++fsr_dropped;
}

static void log_fsr_calibration(void)
{
    fsr_cal_state_t state = fsr_cal_state();
    if (!runtime_mode_pc()) return;
    if (fsr_reported == (uint8_t)state) {
        if (fsr_baseline_pending && state == FSR_CAL_READY) {
            log_begin_line(); LOG_TEXT("#FC,BASELINE");
            for (uint8_t i = 0; i < FSR_COUNT; ++i) {
                LOG_TEXT(",adc"); log_uint16(i); log_character('='); log_uint16(fsr_baseline(i));
            }
            if (log_send_line()) fsr_baseline_pending = false;
        }
        return;
    }
    log_begin_line(); LOG_TEXT("#FC,state=");
    switch (state) {
    case FSR_CAL_RUNNING: LOG_TEXT("COLLECT"); break;
    case FSR_CAL_READY: LOG_TEXT("READY"); break;
    case FSR_CAL_FAILED: LOG_TEXT("FAILED"); break;
    default: LOG_TEXT("IDLE"); break;
    }
    if (log_send_line()) { fsr_reported = (uint8_t)state; fsr_baseline_pending = state == FSR_CAL_READY; }
}

bool app_set_cadence(uint8_t steps_per_minute)
{
    if (calibration_busy() || fsr_cal_state() == FSR_CAL_RUNNING) return false;
    return motor_cue_set_cadence(steps_per_minute);
}

void app_command(uint8_t command, uint32_t now)
{
    if (runtime_mode_command(command, now)) return;
    if (command == 'c' || command == 'C' || command == 'f' || command == 'F'
        || command == 'x' || command == 'X') {
        motor_cue_stop();
        if (command == 'f' || command == 'F') {
            memset(&fsr, 0, sizeof(fsr));
            fsr_cal_start();
        } else {
            calibration_command(command, now);
            gait_reset();
            if ((command == 'x' || command == 'X') && fsr_cal_state() == FSR_CAL_RUNNING)
                fsr_cal_abort();
        }
    } else if (command == 'm' || command == '?'
               || (!calibration_busy() && fsr_cal_state() != FSR_CAL_RUNNING)) {
        (void)motor_cue_command(command);
    }
}

/* Send a fresh snapshot on each PC entry without restarting sensors/statistics. */
static void report_configuration(void)
{
    if (runtime_mode_take_report_request()) {
        report_step = 0;
        fsr_reported = 255U;
        calibration_request_report();
        (void)motor_cue_command('?');
    }
    if (!runtime_mode_pc() || report_step >= 8U || log_tx_free() < 220U) return;
    switch (report_step++) {
    case 0: log_startup(boot_clock); break;
    case 1:
        log_begin_line();
        LOG_TEXT("#C,app=MVPdemo,motor=1,processing=hybrid,protocol=gait2,mode=pc,fsr_count=8,imu_twi=1,fsr_period_ms=10,timeout_ms=3000");
        log_send_line(); break;
    case 2:
        log_begin_line(); LOG_TEXT("#C,fsr_order=heel-med-lat-toe,adc_map=3:1:2:0:4:5:6:7");
        log_send_line(); break;
    case 3: calibration_log_configuration(); break;
    case 4: gait_log_configuration(); break;
    case 5: ui_log_configuration(); break;
    case 6: imu_log_configuration(); break;
    default:
        calibration_request_report(); fsr_reported = 255U;
        log_begin_line(); LOG_TEXT("#MODE,mode=pc"); log_send_line(); break;
    }
}

int main(void)
{
    imu_frame_t frame;
    uint32_t now, next_fsr, last_status = 0;
    uint8_t command;
    boot_clock = board_initialize();
    runtime_mode_initialize();
    motor_cue_init();
    buttons_initialize();
    ui_initialize(); /* Blocking display setup occurs before sensor acquisition. */
    fsr_init();
    imu_initialize();
    next_fsr = time_now_ms();
    while (1) {
        bool fsr_due, have_imu;
        button_event_t button;
        now = time_now_ms();
        if (uart_read_command(&command)) app_command(command, now);
        button = buttons_service(now);
        if (button != BUTTON_NONE) ui_button(button, now);
        runtime_mode_service(now);
        fsr_due = (int32_t)(now - next_fsr) >= 0;
        if (fsr_due) {
            uint32_t missed = (now - next_fsr) / FSR_PERIOD_MS;
            skipped_ticks += missed;
            next_fsr += (missed + 1U) * FSR_PERIOD_MS;
            if (missed != 0U) fsr_sample_gap(&fsr);
            ++fsr_seq;
            fsr_update(now, &fsr);
        }
        have_imu = imu_service(&frame); /* Never wait for UART capacity. */
        if (have_imu) {
            bool continuous = calibration_process_frame(&frame);
            if (!continuous || !frame.cal_valid) gait_reset();
            if (frame.cal_valid) gait_process_frame(&frame);
            ui_on_frame(&frame);
            if (frame.io_error != IO_OK && runtime_mode_pc()) log_imu_error(frame.io_error);
        }
        report_configuration();
        calibration_service(time_now_ms());
        if (runtime_mode_pc() && report_step >= 8U) {
            log_fsr_calibration();
            if (fsr_due) log_fsr(now);
            if (have_imu) {
                if (log_tx_free() >= RAW_IMU_LINE_MAX) log_raw_sample(&frame);
                else ++imu_dropped;
                calibration_log_frame(&frame);
            }
            motor_cue_log_status();
            if (time_has_elapsed(last_status, 1000U) && log_tx_free() >= 100U) {
                log_begin_line(); LOG_TEXT("#D,t_ms="); log_uint32(time_now_ms());
                LOG_TEXT(",imu_dropped="); log_uint32(imu_dropped);
                LOG_TEXT(",tx_dropped="); log_uint32(log_dropped_lines());
                if (log_send_line()) last_status = time_now_ms();
            }
        }
        ui_service(time_now_ms());
    }
}
