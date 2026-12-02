#include "calibration.h"
#include "uart_log.h"
#include "gyro_bias.h"

typedef struct {
    gyro_bias_t bias;
    uint32_t id, last_seq, last_sample_ms, last_read_ms;
    uint8_t reported_state, bias_divider;
    bool bias_pending, have_frame;
} imu_calibration_t;

static imu_calibration_t calibrations[IMU_CHANNEL_COUNT] = {
    {.reported_state = 255U},
#ifdef IMU_PCA9546A
    {.reported_state = 255U},
#endif
};

static bool is_busy(const imu_calibration_t *cal)
{
    return cal->bias.state == GB_SETTLE || cal->bias.state == GB_COLLECT;
}

bool calibration_busy(void)
{
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
        if (is_busy(&calibrations[channel])) return true;
    }
    return false;
}

static void calibration_log_state_text(const imu_calibration_t *cal)
{
    switch (cal->bias.state) {
    case GB_IDLE: LOG_TEXT("IDLE"); break;
    case GB_SETTLE: LOG_TEXT("SETTLE"); break;
    case GB_COLLECT: LOG_TEXT("COLLECT"); break;
    case GB_READY: LOG_TEXT("READY"); break;
    default: LOG_TEXT("FAILED"); break;
    }
}

static void calibration_log_reason_text(const imu_calibration_t *cal)
{
    switch (cal->bias.reason) {
    case GB_NONE: LOG_TEXT("NONE"); break;
    case GB_GYRO_MOTION: LOG_TEXT("GYRO_MOTION"); break;
    case GB_GAP: LOG_TEXT("GAP"); break;
    case GB_IO: LOG_TEXT("IO"); break;
    default: LOG_TEXT("ABORT"); break;
    }
}

gb_state_t calibration_state(uint8_t channel) { return calibrations[channel].bias.state; }

gb_reason_t calibration_reason(uint8_t channel) { return calibrations[channel].bias.reason; }

uint16_t calibration_progress_ms(uint8_t channel, uint32_t now)
{
    imu_calibration_t *cal = &calibrations[channel];
    uint32_t elapsed;
    if (cal->bias.state == GB_READY) return (uint16_t)CALIBRATION_TOTAL_MS;
    if (cal->bias.state != GB_SETTLE && cal->bias.state != GB_COLLECT) return 0;
    elapsed = now - cal->bias.started_ms;
    return (uint16_t)(elapsed < CALIBRATION_TOTAL_MS ? elapsed : CALIBRATION_TOTAL_MS);
}

int16_t calibration_bias_centi_dps(uint8_t channel, uint8_t axis)
{
    imu_calibration_t *cal = &calibrations[channel];
    // bias_q8 的单位是 LSB/256，1 LSB = 35 mdps：先乘 35 得到 mdps * 256，再除以 2560 得到 0.01 dps
    int32_t scaled = cal->bias.bias_q8[axis] * INT32_C(35);
    scaled += scaled >= 0 ? INT32_C(1280) : -INT32_C(1280); // 四舍五入
    return (int16_t)(scaled / INT32_C(2560));
}

void calibration_request_report(void)
{
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel)
        calibrations[channel].reported_state = 255U;
}

void calibration_command(uint8_t channel, uint8_t command, uint32_t now)
{
    imu_calibration_t *cal = &calibrations[channel];
    if (command == 'c' || command == 'C') {
        ++cal->id;
        gb_start(&cal->bias, now);
        cal->reported_state = 255U;
    } else if ((command == 'x' || command == 'X') && is_busy(cal)) {
        gb_fail(&cal->bias, GB_ABORT);
    }
}

static void service_channel(uint8_t channel, uint32_t now)
{
    imu_calibration_t *cal = &calibrations[channel];
    /* A stopped stream must not leave calibration running forever. */
    if (is_busy(cal) && (uint32_t)(now - cal->bias.started_ms) > GB_MAX_GAP_MS
        && (!cal->have_frame || (uint32_t)(now - cal->last_read_ms) > GB_MAX_GAP_MS))
        gb_fail(&cal->bias, GB_GAP);
    if (!log_is_enabled()) return;
    if ((uint8_t)cal->bias.state != cal->reported_state) {
        log_begin_line();
        if (channel == 0U) LOG_TEXT("#K,state="); else LOG_TEXT("#K1,state=");
        calibration_log_state_text(cal);
        LOG_TEXT(",id="); log_uint32(cal->id); LOG_TEXT(",t_ms="); log_uint32(now);
        LOG_TEXT(",reason="); calibration_log_reason_text(cal);
        if (!log_send_line()) return;
        cal->reported_state = (uint8_t)cal->bias.state;
        cal->bias_pending = cal->bias.state == GB_READY;
    }
    if (cal->bias_pending) {
        log_begin_line();
        if (channel == 0U) LOG_TEXT("#K,BIAS,id="); else LOG_TEXT("#K1,BIAS,id=");
        log_uint32(cal->id);
        LOG_TEXT(",q8x="); log_int32(cal->bias.bias_q8[0]);
        LOG_TEXT(",q8y="); log_int32(cal->bias.bias_q8[1]);
        LOG_TEXT(",q8z="); log_int32(cal->bias.bias_q8[2]);
        if (log_send_line()) cal->bias_pending = false;
    }
}

void calibration_service(uint32_t now)
{
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel)
        service_channel(channel, now);
}

void calibration_log_frame(uint8_t channel, const imu_frame_t *frame)
{
    imu_calibration_t *cal = &calibrations[channel];
    uint8_t i;
    if (!log_is_enabled() || frame->io_error != IO_OK || ++cal->bias_divider != 10U) return;
    cal->bias_divider = 0;
    log_begin_line();
    if (channel == 0U) LOG_TEXT("B,"); else LOG_TEXT("B1,");
    log_uint32(frame->seq); log_character(','); log_uint32(frame->t_ms);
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

bool calibration_process_frame(uint8_t channel, imu_frame_t *frame)
{
    imu_calibration_t *cal = &calibrations[channel];
    uint8_t axis;
    bool gap = cal->have_frame && (frame->seq != cal->last_seq + 1U
        || (uint32_t)(frame->t_ms - cal->last_sample_ms) > GB_MAX_GAP_MS
        || (uint32_t)(frame->t_read_ms - cal->last_read_ms) > GB_MAX_GAP_MS
        || (frame->t_ms == cal->last_sample_ms && frame->t_read_ms == cal->last_read_ms));
    cal->have_frame = true;
    cal->last_seq = frame->seq;
    cal->last_sample_ms = frame->t_ms;
    cal->last_read_ms = frame->t_read_ms;
    frame->cal_valid = false;
    frame->cal_id = cal->id;
    if (gap && is_busy(cal)) gb_fail(&cal->bias, GB_GAP);
    if (frame->io_error != IO_OK) {
        if (is_busy(cal)) gb_fail(&cal->bias, GB_IO);
        return false;
    }
    gb_push(&cal->bias, frame->t_ms, frame->gyro_raw);
    if (cal->bias.state == GB_READY) {
        for (axis = 0; axis < 3U; ++axis)
            frame->gyro_mdps[axis] = gb_correct_mdps(&cal->bias, axis, frame->gyro_raw[axis]);
        frame->cal_valid = true;
    }
    return !gap;
}
