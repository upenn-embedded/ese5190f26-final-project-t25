#include "calibration.h"
#include "uart_log.h"
#include "gyro_bias.h"

static gyro_bias_t bias; 
static uint32_t cal_id;
static uint8_t cal_reported_state = 255U;
static uint8_t bias_divider;
static bool bias_pending;
static bool have_frame;
static uint32_t last_seq, last_sample_ms, last_read_ms;

bool calibration_busy(void)
{
    return bias.state == GB_SETTLE || bias.state == GB_COLLECT;
}

static void calibration_log_state_text(void)
{
    switch (bias.state) {
    case GB_IDLE: LOG_TEXT("IDLE"); break;
    case GB_SETTLE: LOG_TEXT("SETTLE"); break;
    case GB_COLLECT: LOG_TEXT("COLLECT"); break;
    case GB_READY: LOG_TEXT("READY"); break;
    default: LOG_TEXT("FAILED"); break;
    }
}

static void calibration_log_reason_text(void)
{
    switch (bias.reason) {
    case GB_NONE: LOG_TEXT("NONE"); break;
    case GB_GYRO_MOTION: LOG_TEXT("GYRO_MOTION"); break;
    case GB_GAP: LOG_TEXT("GAP"); break;
    case GB_IO: LOG_TEXT("IO"); break;
    default: LOG_TEXT("ABORT"); break;
    }
}

gb_state_t calibration_state(void) { return bias.state; }

gb_reason_t calibration_reason(void) { return bias.reason; }

uint16_t calibration_progress_ms(uint32_t now)
{
    uint32_t elapsed;
    if (bias.state == GB_READY) return (uint16_t)CALIBRATION_TOTAL_MS;
    if (bias.state != GB_SETTLE && bias.state != GB_COLLECT) return 0;
    elapsed = now - bias.started_ms;
    return (uint16_t)(elapsed < CALIBRATION_TOTAL_MS ? elapsed : CALIBRATION_TOTAL_MS);
}

int16_t calibration_bias_centi_dps(uint8_t axis)
{
    // bias_q8 的单位是 LSB/256，1 LSB = 35 mdps：先乘 35 得到 mdps * 256，再除以 2560 得到 0.01 dps
    int32_t scaled = bias.bias_q8[axis] * INT32_C(35);
    scaled += scaled >= 0 ? INT32_C(1280) : -INT32_C(1280); // 四舍五入
    return (int16_t)(scaled / INT32_C(2560));
}

void calibration_request_report(void) { cal_reported_state = 255U; }

void calibration_command(uint8_t command, uint32_t now)
{
    if (command == 'c' || command == 'C') {
        ++cal_id;
        gb_start(&bias, now);
        cal_reported_state = 255U;
    } else if (command == 'x' || command == 'X') {
        gb_fail(&bias, GB_ABORT);
    }
}

void calibration_service(uint32_t now)
{
    /* A stopped stream must not leave calibration running forever. */
    if (calibration_busy() && (uint32_t)(now - bias.started_ms) > GB_MAX_GAP_MS
        && (!have_frame || (uint32_t)(now - last_read_ms) > GB_MAX_GAP_MS))
        gb_fail(&bias, GB_GAP);
    if (!log_is_enabled()) return;
    if ((uint8_t)bias.state != cal_reported_state) {
        log_begin_line(); LOG_TEXT("#K,state="); calibration_log_state_text();
        LOG_TEXT(",id="); log_uint32(cal_id); LOG_TEXT(",t_ms="); log_uint32(now);
        LOG_TEXT(",reason="); calibration_log_reason_text();
        if (!log_send_line()) return;
        cal_reported_state = (uint8_t)bias.state;
        bias_pending = bias.state == GB_READY;
    }
    if (bias_pending) {
        log_begin_line(); LOG_TEXT("#K,BIAS,id="); log_uint32(cal_id);
        LOG_TEXT(",q8x="); log_int32(bias.bias_q8[0]);
        LOG_TEXT(",q8y="); log_int32(bias.bias_q8[1]);
        LOG_TEXT(",q8z="); log_int32(bias.bias_q8[2]);
        if (log_send_line()) bias_pending = false;
    }
}

void calibration_log_frame(const imu_frame_t *frame)
{
    uint8_t i;
    if (!log_is_enabled() || frame->io_error != IO_OK || ++bias_divider != 10U) return;
    bias_divider = 0;
    log_begin_line(); LOG_TEXT("B,"); log_uint32(frame->seq); log_character(','); log_uint32(frame->t_ms);
    for (i = 0; i < 3U; ++i) {
        log_character(',');
        if (frame->cal_valid) log_int32(frame->gyro_mdps[i]);
    }
    log_character(','); log_character(frame->cal_valid ? '1' : '0'); log_character(','); log_uint32(frame->cal_id);
    log_send_line(); 
}

void calibration_log_configuration(void)
{
    log_begin_line(); 
    LOG_TEXT("#C,cal=GB2,cmd=c,start=manual,settle_ms=3000,window_ms=5000,max_gap_ms=30,fail_on_io=1,bias_unit=rawLSB/256");
    log_send_line();
    log_begin_line(); 
    LOG_TEXT("#B,seq,t_ms,gx_mdps,gy_mdps,gz_mdps,cal_valid,cal_id");
    log_send_line();
}

bool calibration_process_frame(imu_frame_t *frame)
{
    uint8_t axis;
    bool gap = have_frame && (frame->seq != last_seq + 1U
        || (uint32_t)(frame->t_ms - last_sample_ms) > GB_MAX_GAP_MS
        || (uint32_t)(frame->t_read_ms - last_read_ms) > GB_MAX_GAP_MS
        || (frame->t_ms == last_sample_ms && frame->t_read_ms == last_read_ms));
    have_frame = true;
    last_seq = frame->seq;
    last_sample_ms = frame->t_ms;
    last_read_ms = frame->t_read_ms;
    frame->cal_valid = false;
    frame->cal_id = cal_id;
    if (gap && calibration_busy()) gb_fail(&bias, GB_GAP);
    if (frame->io_error != IO_OK) {
        if (calibration_busy()) gb_fail(&bias, GB_IO);
        return false;
    }
    gb_push(&bias, frame->t_ms, frame->gyro_raw);
    if (bias.state == GB_READY) {
        for (axis = 0; axis < 3U; ++axis)
            frame->gyro_mdps[axis] = gb_correct_mdps(&bias, axis, frame->gyro_raw[axis]);
        frame->cal_valid = true;
    }
    return !gap;
}
