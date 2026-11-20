#include <string.h>
#include "imu_service.h"
#include "timebase.h"
#include "uart_log.h"
#include "lsm6dso.h"

#define IMU_RETRY_MS 1000U
#define IMU_WARMUP_MS 200U
#define IMU_STALE_MS 100U
#define IMU_DATA_HOLDOFF_MS 8U
#define IMU_SAMPLE_PERIOD_US 9707UL
#define IMU_WORDS_PER_CALL 2U
#define IMU_BACKLOG_LOG_WORDS 4U

#define PAIR_GYRO  0x01U
#define PAIR_ACCEL 0x02U
#define PAIR_BOTH  (PAIR_GYRO | PAIR_ACCEL)

static uint32_t last_retry_ms, configured_at_ms, last_data_ms, batch_ms;
static uint32_t sequence;
static bool sensor_running;
static uint16_t words_left;
static uint8_t pair_raw[12];
static uint8_t pair_have;
static uint8_t pair_cnt;

static int16_t decode_axis(const uint8_t *bytes)
{
    return (int16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static bool publish_frame(imu_frame_t *frame, uint32_t t_ms, uint32_t t_read_ms,
                          imu_error_t error, const uint8_t *raw)
{
    uint8_t axis;
    *frame = (imu_frame_t){0};
    frame->seq = ++sequence;
    frame->t_ms = t_ms;
    frame->t_read_ms = t_read_ms;
    frame->io_error = error;
    if (raw) {
        for (axis = 0; axis < 3U; ++axis) {
            frame->gyro_raw[axis] = decode_axis(raw + axis * 2U);
            frame->accel_raw[axis] = decode_axis(raw + 6U + axis * 2U);
        }
    }
    return true;
}

static void fifo_state_clear(void)
{
    words_left = 0;
    pair_have = 0;
}

static bool imu_fail(imu_frame_t *frame, uint32_t observed, imu_error_t error)
{
    sensor_running = false;
    fifo_state_clear();
    last_retry_ms = time_now_ms();
    return publish_frame(frame, observed, last_retry_ms, error, 0);
}

static bool in_warmup(uint32_t t)
{
    return (int32_t)(t - configured_at_ms) < (int32_t)IMU_WARMUP_MS;
}

void log_raw_sample(const imu_frame_t *frame)
{
    uint8_t i;
    log_begin_line(); LOG_TEXT("S,"); log_uint32(frame->seq);
    log_character(','); log_uint32(frame->t_ms);
    log_character(','); log_uint32(frame->t_read_ms);
    for (i = 0; i < 6U; ++i) {
        log_character(',');
        if (frame->io_error == IO_OK)
            log_int32(i < 3U ? frame->accel_raw[i] : frame->gyro_raw[i - 3U]);
    }
    log_character(','); log_character(frame->io_error == IO_OK ? '1' : '0');
    log_send_line();
}

void log_imu_error(imu_error_t error)
{
    log_begin_line(); LOG_TEXT("#E,");
    switch (error) {
    case IO_ADDR_NACK: LOG_TEXT("ADDR_NACK"); break;
    case IO_DATA_NACK: LOG_TEXT("DATA_NACK"); break;
    case IO_TIMEOUT: LOG_TEXT("TIMEOUT"); break;
    case IO_STOP_TIMEOUT: LOG_TEXT("STOP_TIMEOUT"); break;
    case IO_BAD_ID: LOG_TEXT("BAD_ID"); break;
    case IO_RESET_TIMEOUT: LOG_TEXT("RESET_TIMEOUT"); break;
    case IO_CONFIG: LOG_TEXT("CONFIG_MISMATCH"); break;
    case IO_STALE: LOG_TEXT("STALE"); break;
    case IO_FIFO_OVR: LOG_TEXT("FIFO_OVR"); break;
    case IO_FIFO_SYNC: LOG_TEXT("FIFO_SYNC"); break;
    default: LOG_TEXT("STATE"); break;
    }
    log_send_line();
}

static void log_imu_configuration(void)
{
    log_begin_line(); LOG_TEXT("#C,ODR=104,A=8g,G=1000dps,fifo=stream,period_us="); log_uint32(IMU_SAMPLE_PERIOD_US);
    LOG_TEXT(",warmup_ms="); log_uint32(IMU_WARMUP_MS);
    log_send_line();
    log_begin_line(); LOG_TEXT("#type,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid");
    log_send_line();
}

static void log_backlog(uint16_t words, uint32_t now)
{
    log_begin_line(); LOG_TEXT("#F,backlog_words="); log_uint32(words);
    LOG_TEXT(",t_ms="); log_uint32(now);
    log_send_line();
}

void imu_initialize(void)
{
    last_retry_ms = time_now_ms() - (uint32_t)IMU_RETRY_MS;
}

static bool start_batch(imu_frame_t *frame, bool *have_batch)
{
    bool overrun;
    uint16_t words;
    uint32_t now;
    imu_error_t error = imu_read_fifo_status(&words, &overrun);
    now = time_now_ms();
    *have_batch = false;
    if (error != IO_OK) return imu_fail(frame, now, error);
    if (overrun) {
        fifo_state_clear();
        error = imu_fifo_reset();
        if (error != IO_OK) return imu_fail(frame, now, error);
        last_data_ms = now;
        return publish_frame(frame, now, time_now_ms(), IO_FIFO_OVR, 0);
    }
    if (words == 0U) {
        if (in_warmup(now) || !time_has_elapsed(last_data_ms, IMU_STALE_MS)) return false;
        return imu_fail(frame, now, IO_STALE);
    }
    if (words > IMU_BACKLOG_LOG_WORDS) log_backlog(words, now);
    words_left = words;
    batch_ms = now;
    last_data_ms = now;
    *have_batch = true;
    return false;
}

bool imu_service(imu_frame_t *frame)
{
    uint8_t word[LSM6DSO_FIFO_WORD_BYTES], tag, cnt, i;
    uint32_t t_sample;
    uint16_t newer;
    imu_error_t error;
    bool have_batch, sync_lost;

    if (!sensor_running) {
        if (!time_has_elapsed(last_retry_ms, IMU_RETRY_MS)) return false;
        error = imu_configure();
        last_retry_ms = time_now_ms();
        if (error != IO_OK)
            return publish_frame(frame, last_retry_ms, last_retry_ms, error, 0);
        configured_at_ms = time_now_ms();
        last_data_ms = configured_at_ms;
        fifo_state_clear();
        sensor_running = true;
        log_imu_configuration();
    }

    if (words_left == 0U) {
        if (pair_have == 0U && !time_has_elapsed(last_data_ms, IMU_DATA_HOLDOFF_MS)) return false;
        if (start_batch(frame, &have_batch)) return true;
        if (!have_batch) return false;
    }

    for (i = 0; i < IMU_WORDS_PER_CALL && words_left != 0U; ++i) {
        error = imu_read_fifo_word(word);
        if (error != IO_OK) return imu_fail(frame, time_now_ms(), error);
        --words_left;
        tag = word[0] >> 3;
        cnt = (word[0] >> 1) & 0x03U;
        if (tag != LSM6DSO_FIFO_TAG_GYRO && tag != LSM6DSO_FIFO_TAG_ACCEL) continue;
        sync_lost = pair_have != 0U && cnt != pair_cnt;
        if (sync_lost) pair_have = 0;
        pair_cnt = cnt;
        if (tag == LSM6DSO_FIFO_TAG_GYRO) {
            memcpy(pair_raw, word + 1, 6U);
            pair_have |= PAIR_GYRO;
        } else {
            memcpy(pair_raw + 6U, word + 1, 6U);
            pair_have |= PAIR_ACCEL;
        }
        if (sync_lost && !in_warmup(batch_ms))
            return publish_frame(frame, batch_ms, time_now_ms(), IO_FIFO_SYNC, 0);
        if (pair_have == PAIR_BOTH) break;
    }
    if (pair_have != PAIR_BOTH) return false;
    pair_have = 0;

    newer = (uint16_t)((words_left + 1U) / 2U);
    t_sample = batch_ms - (uint32_t)(((uint32_t)newer * IMU_SAMPLE_PERIOD_US + 500UL) / 1000UL);
    if (in_warmup(t_sample)) return false;
    return publish_frame(frame, t_sample, time_now_ms(), IO_OK, pair_raw);
}
