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

#define FSR_LOG_PERIOD_MS 10U
#define FSR_SAMPLES_PER_LOG (FSR_LOG_PERIOD_MS / FSR_PERIOD_MS)
#define RAW_IMU_LINE_MAX 80U

static fsr_data_t fsr;
static uint32_t fsr_log_seq, skipped_ticks, fsr_dropped, imu_dropped;
#ifdef IMU_PCA9546A
static uint32_t imu1_dropped;
#endif
static uint8_t fsr_reported = 255U, report_step = 8U, boot_clock;
static bool fsr_baseline_pending;
const fsr_data_t *app_fsr_data(void) { return &fsr; }
void app_fsr_abort(void) { if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort(); }

static void field32(uint32_t value) { log_character(','); log_uint32(value); }
static void field16(uint16_t value) { log_character(','); log_uint16(value); }

static void log_fsr(uint32_t now)
{
    uint8_t i;
    log_begin_line(); LOG_TEXT("F"); field32(fsr_log_seq); field32(now);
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
#ifdef IMU_PCA9546A
        || command == 'v' || command == 'V'
#endif
        || command == 'x' || command == 'X') {
        motor_cue_stop();
        if (command == 'f' || command == 'F') {
            memset(&fsr, 0, sizeof(fsr));
            fsr_cal_start();
        } else if (command == 'x' || command == 'X') {
            for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
                gb_state_t state = calibration_state(channel);
                if (state == GB_SETTLE || state == GB_COLLECT) {
                    calibration_command(channel, 'x', now);
                    gait_reset(channel);
                }
            }
            if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort();
        } else {
            uint8_t channel = (command == 'v' || command == 'V') ? 1U : 0U;
            calibration_command(channel, 'c', now);
            gait_reset(channel);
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
        LOG_TEXT("#C,app=MVPdemo,motor=1,processing=hybrid,protocol=gait2,mode=pc,fsr_count=8,imu_twi=1,fsr_period_ms=");
        log_uint16(FSR_PERIOD_MS);
        LOG_TEXT(",fsr_log_period_ms="); log_uint16(FSR_LOG_PERIOD_MS);
        LOG_TEXT(",timeout_ms=3000");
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
#ifdef IMU_PCA9546A
        log_begin_line(); LOG_TEXT("#C,imu_mux=0x70,imu_channels=0:1,imu1_cal_cmd=v");
        log_send_line();
#endif
        log_begin_line(); LOG_TEXT("#MODE,mode=pc"); log_send_line(); break;
    }
}

static void process_imu_frame(uint8_t channel, imu_frame_t *frame)
{
    bool continuous = calibration_process_frame(channel, frame);
    if (!continuous || !frame->cal_valid) gait_reset(channel);
    if (frame->cal_valid) gait_process_frame(channel, frame);
    ui_on_frame(channel, frame);
}

static void service_imu(uint8_t channel, imu_frame_t *frame)
{
#ifdef IMU_PCA9546A
    bool have_frame = channel == 0U ? imu_service(frame) : imu_service_secondary(frame);
#else
    bool have_frame = imu_service(frame);
#endif
    if (!have_frame) return;
    process_imu_frame(channel, frame);
    if (!runtime_mode_pc()) return;

    if (channel == 0U) {
        if (frame->io_error != IO_OK) log_imu_error(frame->io_error);
        if (report_step >= 8U) {
            if (log_tx_free() >= RAW_IMU_LINE_MAX) log_raw_sample(frame);
            else ++imu_dropped;
        }
    }
#ifdef IMU_PCA9546A
    else {
        if (frame->io_error != IO_OK) log_secondary_imu_error(frame->io_error);
        if (report_step >= 8U) {
            if (log_tx_free() >= RAW_IMU_LINE_MAX) log_secondary_imu_sample(frame);
            else ++imu1_dropped;
        }
    }
#endif
    if (report_step >= 8U) calibration_log_frame(channel, frame);
}

int main(void)
{
    imu_frame_t frame;
    uint32_t now, next_fsr, last_status = 0;
    uint8_t command, fsr_samples_since_log = 0;
#ifdef IMU_PCA9546A
    uint8_t first_imu = 0U;
#endif
    boot_clock = board_initialize();
    runtime_mode_initialize();
    motor_cue_init();
    buttons_initialize();
    ui_initialize(); /* Blocking display setup occurs before sensor acquisition. */
    fsr_init();
    imu_initialize();
    next_fsr = time_now_ms();
    while (1) {
        bool fsr_log_due = false;
        now = time_now_ms();
        if (uart_read_command(&command)) app_command(command, now);
        button_event_t button = buttons_take_event();
        if (button != BUTTON_NONE) ui_button(button, now);
        runtime_mode_service(now);
        if ((int32_t)(now - next_fsr) >= 0) {
            uint32_t missed = (now - next_fsr) / FSR_PERIOD_MS;
            skipped_ticks += missed;
            next_fsr += (missed + 1U) * FSR_PERIOD_MS;
            if (missed != 0U) fsr_sample_gap(&fsr);
            fsr_update(now, &fsr);
            if (++fsr_samples_since_log == FSR_SAMPLES_PER_LOG) {
                fsr_samples_since_log = 0;
                ++fsr_log_seq;
                fsr_log_due = true;
            }
        }
        report_configuration();
#ifdef IMU_PCA9546A
        /* Both IMUs get one turn per loop. Rotate priority for bus and serial output. */
        service_imu(first_imu, &frame);
        first_imu ^= 1U;
        service_imu(first_imu, &frame);
#else
        service_imu(0U, &frame);
#endif
        calibration_service(time_now_ms());
        if (runtime_mode_pc() && report_step >= 8U) {
            log_fsr_calibration();
            if (fsr_log_due) log_fsr(now);
            motor_cue_log_status();
            if (time_has_elapsed(last_status, 1000U) && log_tx_free() >= 100U) {
                log_begin_line(); LOG_TEXT("#D,t_ms="); log_uint32(time_now_ms());
                LOG_TEXT(",imu_dropped="); log_uint32(imu_dropped);
#ifdef IMU_PCA9546A
                LOG_TEXT(",imu1_dropped="); log_uint32(imu1_dropped);
#endif
                LOG_TEXT(",tx_dropped="); log_uint32(log_dropped_lines());
                LOG_TEXT(",rx_dropped="); log_uint16(uart_dropped_rx());
                if (log_send_line()) last_status = time_now_ms();
            }
        }
        ui_service(time_now_ms());
    }
}
