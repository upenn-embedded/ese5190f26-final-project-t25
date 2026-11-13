/* GaitSense：命令、校准状态与日志适配；数值算法在gyro_bias.h。 */
#include "calibration.h"
#include "uart_log.h"
#include "gyro_bias.h"

static gyro_bias_t bias; /* 静态零初始化即 GB_IDLE/GB_NONE */
static uint32_t cal_id;
static uint8_t cal_reported_state = 255U; /* 255 不是任何状态，保证下一轮上报 */
static uint8_t bias_divider; /* 仅上电清零，不随c/x或通信重试重置。 */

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
    default: LOG_TEXT("ABORT"); break;
    }
}

/* 每轮先处理一个命令；状态变化时输出一行状态，变为READY时紧跟一行零偏。 */
void calibration_service(uint32_t now)
{
    uint8_t command;
    if (uart_read_command(&command)) {
        if (command == 'c' || command == 'C') {
            /* c 总是开始一次新校准；进行中的校准或已有的零偏被放弃。 */
            ++cal_id;
            gb_start(&bias, now);
            cal_reported_state = 255U;
        } else if (command == 'x' || command == 'X') {
            gb_fail(&bias, GB_ABORT);
        }
    }
    if ((uint8_t)bias.state != cal_reported_state) {
        log_begin_line(); LOG_TEXT("#K,state="); calibration_log_state_text();
        LOG_TEXT(",id="); log_uint32(cal_id); LOG_TEXT(",t_ms="); log_uint32(now);
        LOG_TEXT(",reason="); calibration_log_reason_text();
        log_send_line();
        cal_reported_state = (uint8_t)bias.state;
        if (bias.state == GB_READY) {
            log_begin_line(); LOG_TEXT("#K,BIAS,id="); log_uint32(cal_id);
            LOG_TEXT(",q8x="); log_int32(bias.bias_q8[0]);
            LOG_TEXT(",q8y="); log_int32(bias.bias_q8[1]);
            LOG_TEXT(",q8z="); log_int32(bias.bias_q8[2]);
            log_send_line();
        }
    }
}

void calibration_log_frame(const imu_frame_t *frame)
{
    uint8_t i;
    if (!frame->raw_valid || ++bias_divider != 10U) return;
    bias_divider = 0;
    log_begin_line(); LOG_TEXT("B,"); log_uint32(frame->seq); log_character(','); log_uint32(frame->t_poll_ms);
    for (i = 0; i < 3U; ++i) {
        log_character(',');
        if (frame->cal_valid) log_int32(frame->gyro_mdps[i]);
    }
    log_character(','); log_character(frame->cal_valid ? '1' : '0'); log_character(','); log_uint32(frame->cal_id);
    log_send_line(); /* Diagnostic about 10 Hz; raw S records remain full rate. */
}

void calibration_log_configuration(void)
{
    log_begin_line(); LOG_TEXT("#C,cal=GB1,cmd=c,start=manual,settle_ms=3000,window_ms=5000,bias_unit=rawLSB/256");
    log_send_line();
    log_begin_line(); LOG_TEXT("#B,seq,t_poll_ms,gx_mdps,gy_mdps,gz_mdps,cal_valid,cal_id");
    log_send_line();
}

void calibration_process_frame(imu_frame_t *frame)
{
    uint8_t axis;
    frame->cal_id = cal_id;
    if (!frame->raw_valid) return;
    gb_push(&bias, frame->t_poll_ms, frame->gyro_raw);
    if (bias.state == GB_READY) {
        /* 每帧提供整数mdps；数据处理不依赖日志是否入队。 */
        for (axis = 0; axis < 3U; ++axis)
            frame->gyro_mdps[axis] = gb_correct_mdps(&bias, axis, frame->gyro_raw[axis]);
        frame->cal_valid = true;
    }
}
