#include <string.h>
#include "fsr_service.h"
#include "timebase.h"
#include "uart_log.h"

#define FSR_LOG_RESERVE 150U // 发送缓冲至少空出这么多才打 F 行（最长约 110 字节）

static fsr_data_t fsr;
static uint32_t next_ms;     // 下一次该采样的时刻
static uint32_t sequence;    // 采样序号
static uint32_t skipped;     // 错过的 10 ms 节拍数（主循环被别的事占住时）
static uint32_t log_dropped; // 因为缓冲不够没打出来的 F 行数
static uint8_t reported_state = 255U;

static void field(uint32_t value)
{
    log_character(',');
    log_uint32(value);
}

// 16 位的数用 16 位除法转成十进制，比 log_uint32 的 32 位除法快约三倍。
// F 行每 10 ms 一行、二十来个数，大部分都不超过 16 位，省下的时间留给 IMU 和屏幕。
static void field16(uint16_t value)
{
    char digits[5];
    uint8_t count = 0;
    log_character(',');
    do { digits[count++] = (char)('0' + value % 10U); value /= 10U; } while (value);
    while (count) log_character(digits[--count]);
}

static void log_sample(uint32_t now)
{
    uint8_t i;
    if (log_tx_free() < FSR_LOG_RESERVE) {
        ++log_dropped;
        return;
    }
    log_begin_line(); LOG_TEXT("F");
    field(sequence); field(now);
    for (i = 0; i < FSR_COUNT; ++i) field16(fsr.raw[i]);
    field16(fsr_cal_state() == FSR_CAL_READY);
    field16(fsr.foot[0].contact); field16(fsr.foot[1].contact);
    for (i = 0; i < 2U; ++i) {
        field16(fsr.foot[i].cycle_ms);
        field16(fsr.foot[i].stance_ms);
        field16(fsr.foot[i].swing_ms);
    }
    field(skipped); field(log_dropped);
    if (!log_send_line()) ++log_dropped;
}

// 零点校准的状态变了就打一行 #FC
static void log_calibration_state(void)
{
    fsr_cal_state_t state = fsr_cal_state();
    if (reported_state == (uint8_t)state || log_tx_free() < 80U) return;
    log_begin_line(); LOG_TEXT("#FC,state=");
    switch (state) {
    case FSR_CAL_RUNNING: LOG_TEXT("COLLECT"); break;
    case FSR_CAL_READY: LOG_TEXT("READY"); break;
    case FSR_CAL_FAILED: LOG_TEXT("FAILED"); break;
    default: LOG_TEXT("IDLE"); break;
    }
    if (log_send_line()) reported_state = (uint8_t)state;
}

void fsr_log_configuration(void)
{
    log_begin_line();
    LOG_TEXT("#C,app=mvp,motor=0,fsr_count="); log_uint32(FSR_COUNT);
    LOG_TEXT(",imu_twi=1,fsr_period_ms="); log_uint32(FSR_PERIOD_MS);
    LOG_TEXT(",fsr_cal_cmd=f,imu_cal_cmd=c,abort=x");
    log_send_line();
}

void fsr_service_initialize(void)
{
    fsr_init();
    next_ms = time_now_ms();
}

void fsr_service_start_calibration(void)
{
    memset(&fsr, 0, sizeof(fsr)); // 重新记零点时，之前的着地和周期记录一起清掉
    fsr_cal_start();
}

void fsr_service_abort_calibration(void)
{
    if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort();
}

const fsr_data_t *fsr_service_data(void) { return &fsr; }

void fsr_service(uint32_t now)
{
    uint32_t missed;
    log_calibration_state();
    if ((int32_t)(now - next_ms) < 0) return;

    // 晚了不补采：算出错过了几个节拍，直接排到下一个 10 ms
    missed = (now - next_ms) / FSR_PERIOD_MS;
    skipped += missed;
    next_ms += (missed + 1U) * FSR_PERIOD_MS;
    ++sequence;
    fsr_update(now, &fsr); // 读 8 个通道（约 1.7 ms），校准好之后顺便更新着地和周期
    log_sample(now);
}
