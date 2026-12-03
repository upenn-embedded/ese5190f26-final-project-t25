#include <string.h>
#include "recorder.h"
#include "sd_card.h"
#include "system_init.h"
#include "timebase.h"
#include "calibration.h"
#include "gait_detect.h"

#define FORMAT_VERSION     1U
#define DATA_START_SECTOR  1UL
#define CARD_BUSY_LIMIT_MS 1000U // 缓冲满了以后卡还忙这么久，就算出错
#define STOP_WAIT_MS       500U  // 停止时等卡空闲的上限

// 卡头的布局（扇区 0）
#define HEADER_MAGIC_LENGTH 8U
#define HEADER_VERSION      8U
#define HEADER_RECORD_SIZE  9U
#define HEADER_SESSION      10U
#define HEADER_PERIOD_MS    11U
#define HEADER_FLAGS        12U  // bit0 压力零点有效，bit1 有两个 IMU
#define HEADER_BASELINES    16U  // 8 个 uint16：记零点时的 ADC 读数
#define HEADER_START_MS     32U  // uint32
#define HEADER_GYRO_BIAS    36U  // 2 个 int16：左、右 IMU 的 gz 零偏，单位 0.01 dps

static const char magic[HEADER_MAGIC_LENGTH + 1U] = "GAITSENS";

static uint8_t buffer[SD_SECTOR_SIZE]; // 正在攒的那个扇区
static uint16_t fill;                  // 里面已经有多少字节
static uint32_t full_since_ms;         // 缓冲是什么时候攒满的
static uint32_t next_sector;
static recorder_status_t status;

static struct {
    int16_t gz, ay;
    bool fresh; // 上一条记录之后来过新数据
} imu_latest[2];

const recorder_status_t *recorder_status(void) { return &status; }

static void put16(uint8_t *to, uint16_t value)
{
    to[0] = (uint8_t)value;
    to[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *to, uint32_t value)
{
    put16(to, (uint16_t)value);
    put16(to + 2, (uint16_t)(value >> 16));
}

static void fail(recorder_error_t error)
{
    status.state = RECORDER_ERROR;
    status.error = error;
}

void recorder_dismiss(void)
{
    if (status.state != RECORDER_RECORDING) status.state = RECORDER_OFF;
}

void recorder_start(uint32_t now, bool overwrite)
{
    uint8_t i, session = 1;
    bool ours;
    sd_error_t card;
    if (status.state == RECORDER_RECORDING) return;

    card = sd_card_configure();
    if (card != SD_OK) {
        fail(card == SD_NO_CARD ? RECORDER_ERROR_NO_CARD : RECORDER_ERROR_CARD_INIT);
        return;
    }
    if (!sd_read_sector(0, buffer)) { fail(RECORDER_ERROR_READ); return; }
    ours = memcmp(buffer, magic, HEADER_MAGIC_LENGTH) == 0;
    if (!ours && !overwrite) { status.state = RECORDER_CONFIRM; return; }
    if (ours) {
        session = (uint8_t)(buffer[HEADER_SESSION] + 1U);
        if (session == 0U) session = 1; // 255 之后回到 1；0 留给“没录过”
    }

    memset(buffer, 0, sizeof(buffer));
    memcpy(buffer, magic, HEADER_MAGIC_LENGTH);
    buffer[HEADER_VERSION] = FORMAT_VERSION;
    buffer[HEADER_RECORD_SIZE] = RECORD_SIZE;
    buffer[HEADER_SESSION] = session;
    buffer[HEADER_PERIOD_MS] = FSR_PERIOD_MS;
    buffer[HEADER_FLAGS] = (uint8_t)((fsr_cal_state() == FSR_CAL_READY ? 1U : 0U)
                                     | (IMU_CHANNEL_COUNT == 2U ? 2U : 0U));
    for (i = 0; i < FSR_COUNT; ++i) put16(buffer + HEADER_BASELINES + 2U * i, fsr_baseline(i));
    put32(buffer + HEADER_START_MS, now);
    for (i = 0; i < IMU_CHANNEL_COUNT; ++i)
        put16(buffer + HEADER_GYRO_BIAS + 2U * i, (uint16_t)calibration_bias_centi_dps(i, 2U));
    if (!sd_write_sector(0, buffer)) { fail(RECORDER_ERROR_WRITE); return; }

    next_sector = DATA_START_SECTOR;
    fill = 0;
    imu_latest[0].fresh = imu_latest[1].fresh = false;
    status.state = RECORDER_RECORDING;
    status.error = RECORDER_ERROR_NONE;
    status.session = session;
    status.sectors = 0;
    status.lost = 0;
    status.started_ms = now;
    status.duration_ms = 0;
}

void recorder_stop(uint32_t now)
{
    uint32_t start = time_now_ms();
    if (status.state != RECORDER_RECORDING) return;
    status.duration_ms = now - status.started_ms;
    status.state = RECORDER_OFF;
    if (fill == 0U) return;
    // 剩下的位置填 0：第 31 字节不是 0xA5，读的时候就知道这些不是记录
    memset(buffer + fill, 0, sizeof(buffer) - fill);
    while (!sd_card_ready()) {
        if (time_has_elapsed(start, STOP_WAIT_MS)) { fail(RECORDER_ERROR_TOO_SLOW); return; }
    }
    if (!sd_write_sector(next_sector, buffer)) { fail(RECORDER_ERROR_WRITE); return; }
    ++status.sectors;
    fill = 0;
}

void recorder_on_frame(uint8_t channel, const imu_frame_t *frame)
{
    if (frame->io_error != IO_OK) return;
    imu_latest[channel].gz = frame->gyro_raw[2];
    imu_latest[channel].ay = frame->accel_raw[1];
    imu_latest[channel].fresh = true;
}

void recorder_on_sample(uint32_t now, const fsr_data_t *fsr)
{
    uint8_t *record, i, flags;
    if (status.state != RECORDER_RECORDING) return;
    if (fill >= sizeof(buffer)) { // 上一个扇区还没写出去：这条只能丢掉
        if (status.lost != UINT16_MAX) ++status.lost;
        return;
    }
    record = buffer + fill;
    put32(record, now);
    for (i = 0; i < FSR_COUNT; ++i) put16(record + 4U + 2U * i, fsr->raw[i]);

    flags = (uint8_t)((fsr->foot[FSR_LEFT].contact ? 0x01U : 0U) | (fsr->foot[FSR_RIGHT].contact ? 0x02U : 0U)
                      | (fsr_cal_state() == FSR_CAL_READY ? 0x10U : 0U));
    for (i = 0; i < 2U; ++i) {
        put16(record + 20U + 4U * i, (uint16_t)imu_latest[i].gz);
        put16(record + 22U + 4U * i, (uint16_t)imu_latest[i].ay);
        if (imu_latest[i].fresh) flags |= (uint8_t)(0x20U << i);
        imu_latest[i].fresh = false;
        if (i < IMU_CHANNEL_COUNT && gait_status(i)->swing) flags |= (uint8_t)(0x04U << i);
    }
    record[28] = flags;
    record[29] = status.lost > 255U ? 255U : (uint8_t)status.lost;
    record[30] = status.session;
    record[31] = RECORD_MARKER;

    fill = (uint16_t)(fill + RECORD_SIZE);
    if (fill >= sizeof(buffer)) full_since_ms = now;
}

void recorder_service(uint32_t now)
{
    if (status.state != RECORDER_RECORDING || fill < sizeof(buffer)) return;
    if (!sd_card_ready()) { // 卡还在写上一个扇区：这一圈先不等，下一圈再看
        if ((uint32_t)(now - full_since_ms) > CARD_BUSY_LIMIT_MS) {
            status.duration_ms = now - status.started_ms;
            fail(RECORDER_ERROR_TOO_SLOW);
        }
        return;
    }
    if (!sd_write_sector(next_sector, buffer)) {
        status.duration_ms = now - status.started_ms;
        fail(RECORDER_ERROR_WRITE);
        return;
    }
    ++next_sector;
    ++status.sectors;
    fill = 0;
}
