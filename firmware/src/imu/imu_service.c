#include <string.h>
#include "imu_service.h"
#include "timebase.h"
#include "uart_log.h"
#include "lsm6dso.h"

#define IMU_RETRY_MS 1000U
#define IMU_WARMUP_MS 200U
#define IMU_STALE_MS 100U
#define IMU_DATA_HOLDOFF_MS 8U
#define IMU_EMPTY_POLL_MS 2U
#define IMU_SAMPLE_PERIOD_US 9707UL
#define IMU_BACKLOG_LOG_WORDS 4U
#define IMU_BACKLOG_LOG_MS 1000U

#define PAIR_GYRO  0x01U
#define PAIR_ACCEL 0x02U
#define PAIR_BOTH  (PAIR_GYRO | PAIR_ACCEL)

typedef struct {
    uint32_t last_retry_ms, configured_at_ms, last_data_ms, batch_ms;
    uint32_t sequence, next_poll_ms, last_backlog_log_ms;
    uint16_t words_left;
    uint8_t pair_raw[12];
    uint8_t fifo_cache[LSM6DSO_FIFO_WORD_BYTES * LSM6DSO_FIFO_BURST_WORDS];
    uint8_t cache_pos, cache_count;
    uint8_t pair_have, pair_cnt, address;
    bool running;
} imu_state_t;

static imu_state_t primary;
#ifdef IMU_PCA9546A
static imu_state_t secondary;
#define PCA9546A_ADDRESS 0x70U
#endif

static int16_t decode_axis(const uint8_t *bytes)
{
    return (int16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static bool publish_frame(imu_state_t *state, imu_frame_t *frame, uint32_t t_ms,
                          uint32_t t_read_ms, imu_error_t error, const uint8_t *raw)
{
    uint8_t axis;
    *frame = (imu_frame_t){0};
    frame->seq = ++state->sequence;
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

static void fifo_state_clear(imu_state_t *state)
{
    state->words_left = 0;
    state->cache_count = state->cache_pos = 0;
    state->pair_have = 0;
}

static bool imu_fail(imu_state_t *state, imu_frame_t *frame, uint32_t observed,
                     imu_error_t error)
{
    state->running = false;
    fifo_state_clear(state);
    state->last_retry_ms = time_now_ms();
    return publish_frame(state, frame, observed, state->last_retry_ms, error, 0);
}

static bool in_warmup(const imu_state_t *state, uint32_t t)
{
    return (int32_t)(t - state->configured_at_ms) < (int32_t)IMU_WARMUP_MS;
}

static void log_sample(const imu_frame_t *frame, bool channel1)
{
    uint8_t i;
    log_begin_line();
    if (channel1) LOG_TEXT("S1,");
    else LOG_TEXT("S,");
    log_uint32(frame->seq);
    log_character(','); log_uint32(frame->t_ms);
    log_character(','); log_uint32(frame->t_read_ms);
    for (i = 0; i < 6U; ++i) {
        log_character(',');
        if (frame->io_error == IO_OK)
            log_int16(i < 3U ? frame->accel_raw[i] : frame->gyro_raw[i - 3U]);
    }
    log_character(','); log_character(frame->io_error == IO_OK ? '1' : '0');
    log_send_line();
}

void log_raw_sample(const imu_frame_t *frame)
{
    log_sample(frame, false);
}

static void log_error(imu_error_t error, bool channel1)
{
    log_begin_line();
    if (channel1) LOG_TEXT("#E1,");
    else LOG_TEXT("#E,");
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

void log_imu_error(imu_error_t error)
{
    log_error(error, false);
}

void imu_log_configuration(void)
{
    log_begin_line(); LOG_TEXT("#C,ODR=104,A=8g,G=1000dps,fifo=stream,period_us="); log_uint32(IMU_SAMPLE_PERIOD_US);
    LOG_TEXT(",warmup_ms="); log_uint32(IMU_WARMUP_MS);
    log_send_line();
    log_begin_line(); LOG_TEXT("#type,seq,t_ms,t_read_ms,ax,ay,az,gx,gy,gz,valid");
    log_send_line();
}

static void log_backlog(uint8_t channel, uint16_t words, uint32_t now)
{
    log_begin_line(); LOG_TEXT("#F,backlog_words="); log_uint32(words);
    LOG_TEXT(",t_ms="); log_uint32(now);
    LOG_TEXT(",imu="); log_uint16(channel);
    log_send_line();
}

void imu_initialize(void)
{
    uint32_t ready_at = time_now_ms() - (uint32_t)IMU_RETRY_MS;
    primary.last_retry_ms = ready_at;
#ifdef IMU_PCA9546A
    secondary.last_retry_ms = ready_at;
#endif
}

/* Return true only when a new error frame is ready. A successful read fills the cache. */
static bool refill_fifo(imu_state_t *state, uint8_t channel, imu_frame_t *frame)
{
    bool overrun;
    uint16_t words;
    uint32_t now;
    imu_error_t error = imu_read_fifo_status(state->address, &words, &overrun);
    now = time_now_ms();
    state->cache_count = state->cache_pos = 0;
    if (error != IO_OK) return imu_fail(state, frame, now, error);
    if (overrun) {
        fifo_state_clear(state);
        error = imu_fifo_reset(state->address);
        if (error != IO_OK) return imu_fail(state, frame, now, error);
        state->last_data_ms = now;
        state->next_poll_ms = now + IMU_EMPTY_POLL_MS;
        return publish_frame(state, frame, now, time_now_ms(), IO_FIFO_OVR, 0);
    }
    if (words == 0U) {
        state->next_poll_ms = now + IMU_EMPTY_POLL_MS;
        if (in_warmup(state, now) || !time_has_elapsed(state->last_data_ms, IMU_STALE_MS))
            return false;
        return imu_fail(state, frame, now, IO_STALE);
    }
    if (words > IMU_BACKLOG_LOG_WORDS && log_is_enabled() &&
        (uint32_t)(now - state->last_backlog_log_ms) >= IMU_BACKLOG_LOG_MS) {
        state->last_backlog_log_ms = now;
        log_backlog(channel, words, now);
    }
    state->words_left = words;
    state->batch_ms = now;
    state->last_data_ms = now;
    uint8_t count = words > LSM6DSO_FIFO_BURST_WORDS ? LSM6DSO_FIFO_BURST_WORDS : (uint8_t)words;
    error = imu_read_fifo_words(state->address, state->fifo_cache, count);
    if (error != IO_OK) return imu_fail(state, frame, time_now_ms(), error);
    state->cache_count = count;
    if (words > count) state->next_poll_ms = now;
    else state->next_poll_ms = now + ((words & 1U) ? IMU_EMPTY_POLL_MS : IMU_DATA_HOLDOFF_MS);
    return false;
}

static bool process_cached_fifo(imu_state_t *state, imu_frame_t *frame)
{
    while (state->cache_pos < state->cache_count) {
        const uint8_t *word = state->fifo_cache + state->cache_pos * LSM6DSO_FIFO_WORD_BYTES;
        ++state->cache_pos;
        --state->words_left;
        uint8_t tag = word[0] >> 3;
        uint8_t cnt = (word[0] >> 1) & 0x03U;
        if (tag != LSM6DSO_FIFO_TAG_GYRO && tag != LSM6DSO_FIFO_TAG_ACCEL) continue;
        uint8_t sensor = tag == LSM6DSO_FIFO_TAG_GYRO ? PAIR_GYRO : PAIR_ACCEL;
        bool sync_lost = state->pair_have != 0U &&
                         (cnt != state->pair_cnt || (state->pair_have & sensor) != 0U);
        if (sync_lost) state->pair_have = 0;
        state->pair_cnt = cnt;
        memcpy(state->pair_raw + (sensor == PAIR_GYRO ? 0U : 6U), word + 1, 6U);
        state->pair_have |= sensor;
        if (sync_lost && !in_warmup(state, state->batch_ms))
            return publish_frame(state, frame, state->batch_ms, time_now_ms(), IO_FIFO_SYNC, 0);
        if (state->pair_have == PAIR_BOTH) break;
    }
    if (state->pair_have != PAIR_BOTH) return false;
    state->pair_have = 0;

    uint16_t newer = (uint16_t)((state->words_left + 1U) / 2U);
    uint32_t t_sample = state->batch_ms -
                       (uint32_t)(((uint32_t)newer * IMU_SAMPLE_PERIOD_US + 500UL) / 1000UL);
    if (in_warmup(state, t_sample)) return false;
    return publish_frame(state, frame, t_sample, time_now_ms(), IO_OK, state->pair_raw);
}

static bool service_channel(imu_state_t *state, uint8_t channel, imu_frame_t *frame)
{
    if (state->cache_pos < state->cache_count) return process_cached_fifo(state, frame);

    uint32_t now = time_now_ms();
    if (!state->running) {
        if ((uint32_t)(now - state->last_retry_ms) < IMU_RETRY_MS) return false;
        twi_recover_bus_if_needed();
    } else if ((int32_t)(now - state->next_poll_ms) < 0) {
        return false;
    }

#ifdef IMU_PCA9546A
    /* Each hardware read is preceded by a one-hot route selection. */
    imu_error_t mux_error = twi_write_byte(PCA9546A_ADDRESS, (uint8_t)(1U << channel));
    if (mux_error != IO_OK) return imu_fail(state, frame, now, mux_error);
#endif

    if (!state->running) {
        imu_error_t error = imu_configure(&state->address);
        state->last_retry_ms = time_now_ms();
        if (error != IO_OK)
            return publish_frame(state, frame, state->last_retry_ms, state->last_retry_ms, error, 0);
        state->configured_at_ms = state->last_retry_ms;
        state->last_data_ms = state->configured_at_ms;
        state->next_poll_ms = state->configured_at_ms + IMU_DATA_HOLDOFF_MS;
        state->last_backlog_log_ms = state->configured_at_ms - IMU_BACKLOG_LOG_MS;
        fifo_state_clear(state);
        state->running = true;
        if (channel == 0U) imu_log_configuration();
        return false;
    }

    if (refill_fifo(state, channel, frame)) return true;
    return process_cached_fifo(state, frame);
}

bool imu_service(imu_frame_t *frame)
{
    return service_channel(&primary, 0U, frame);
}

#ifdef IMU_PCA9546A
bool imu_service_secondary(imu_frame_t *frame)
{
    return service_channel(&secondary, 1U, frame);
}

void log_secondary_imu_sample(const imu_frame_t *frame)
{
    log_sample(frame, true);
}

void log_secondary_imu_error(imu_error_t error)
{
    log_error(error, true);
}
#endif
