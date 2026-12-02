#include "gait_detect.h"
#include "uart_log.h"

#define SWING_THRESHOLD    (-2857)
#define RISE_HYSTERESIS    571
#define HEEL_THRESHOLD     2049
#define LANDING_TIMEOUT_MS 400U
#define MAX_CYCLE_MS       5000U

typedef enum { IDLE, SWING, LANDING } gait_state_t;

typedef struct {
    gait_state_t state;
    uint32_t top_t, peak_t, spike_t, landing_start;
    int16_t top_gz;
    int16_t low_gz;
    int16_t peak_gz;
    int16_t spike_ay;
    uint32_t cycle_start;
    bool cycle_open;
    uint32_t toe_off_t;
    uint32_t last_interval;
    gait_status_t status;
} gait_detector_t;

static gait_detector_t detectors[IMU_CHANNEL_COUNT];

void gait_reset(uint8_t channel)
{
    gait_detector_t *gait = &detectors[channel];
    gait->state = IDLE;
    gait->top_t = gait->peak_t = gait->spike_t = gait->landing_start = 0;
    gait->top_gz = gait->low_gz = gait->peak_gz = gait->spike_ay = 0;
    gait->cycle_start = gait->toe_off_t = gait->last_interval = 0;
    gait->cycle_open = false;
}

static void log_event(uint8_t channel, PGM_P kind, uint32_t t_ms, int16_t value, uint32_t detected_ms)
{
    log_begin_line();
    if (channel == 0U) LOG_TEXT("G,"); else LOG_TEXT("G1,");
    log_text_p(kind);
    log_character(','); log_uint32(t_ms);
    log_character(','); log_int16(value);
    log_character(','); log_uint32(detected_ms);
    log_send_line();
}

static void log_cycle(uint8_t channel, uint32_t t_ms, uint32_t cycle_ms, uint32_t stance_ms, uint32_t swing_ms)
{
    log_begin_line();
    if (channel == 0U) LOG_TEXT("P,"); else LOG_TEXT("P1,");
    log_uint32(t_ms);
    log_character(','); log_uint32(cycle_ms);
    log_character(','); log_uint32(stance_ms);
    log_character(','); log_uint32(swing_ms);
    log_send_line();
}

void gait_log_configuration(void)
{
    log_begin_line();
    LOG_TEXT("#C,gait=GD3,swing_raw=-2857,rise_raw=571,heel_raw=2049,landing_timeout_ms=400,cycle_max_ms=5000,cycle_max_ratio=1.5");
    log_send_line();
    log_begin_line();
    LOG_TEXT("#G,kind,t_ms,value_raw,detected_ms");
    log_send_line();
    log_begin_line();
    LOG_TEXT("#P,t_ms,cycle_ms,stance_ms,swing_ms");
    log_send_line();
}

void gait_process_frame(uint8_t channel, const imu_frame_t *frame)
{
    gait_detector_t *gait = &detectors[channel];
    uint32_t t_ms = frame->t_ms, interval;
    int16_t ay = frame->accel_raw[1], gz = frame->gyro_raw[2];
    if (frame->io_error != IO_OK) return;

    if (gz >= gait->top_gz || (int32_t)gz > (int32_t)gait->low_gz + RISE_HYSTERESIS) {
        gait->top_t = t_ms; gait->top_gz = gz; gait->low_gz = gz;
    } else if (gz < gait->low_gz) {
        gait->low_gz = gz;
    }

    switch (gait->state) {
    case IDLE:
        if (gz < SWING_THRESHOLD) {
            gait->state = SWING;
            gait->peak_t = t_ms; gait->peak_gz = gz;
            gait->toe_off_t = gait->top_t;
            log_event(channel, PSTR("TO"), gait->top_t, gait->top_gz, t_ms);
        }
        break;
    case SWING:
        if (gz < gait->peak_gz) {
            gait->peak_t = t_ms; gait->peak_gz = gz;
        } else if (2 * (int32_t)gz > gait->peak_gz) {
            gait->state = LANDING;
            gait->landing_start = t_ms;
            gait->spike_t = t_ms; gait->spike_ay = HEEL_THRESHOLD;
            log_event(channel, PSTR("SP"), gait->peak_t, gait->peak_gz, t_ms);
        }
        break;
    case LANDING:
        if (ay > gait->spike_ay) {
            gait->spike_t = t_ms; gait->spike_ay = ay;
        } else if (gait->spike_ay > HEEL_THRESHOLD) {
            gait->state = IDLE;
            log_event(channel, PSTR("HS"), gait->spike_t, gait->spike_ay, t_ms);
            ++gait->status.heel_strikes;
            interval = gait->spike_t - gait->cycle_start;
            if (gait->cycle_open) {
                if (interval != 0U && interval <= MAX_CYCLE_MS
                    && (gait->last_interval == 0U || interval <= gait->last_interval + gait->last_interval / 2U)
                    && (uint32_t)(gait->toe_off_t - gait->cycle_start) <= interval) {
                    ++gait->status.cycles;
                    gait->status.cycle_ms = (uint16_t)interval;
                    gait->status.stance_ms = (uint16_t)(gait->toe_off_t - gait->cycle_start);
                    log_cycle(channel, gait->spike_t, interval, gait->toe_off_t - gait->cycle_start, gait->spike_t - gait->toe_off_t);
                }
                gait->last_interval = interval;
            }
            gait->cycle_start = gait->spike_t; gait->cycle_open = true;
        } else if (t_ms - gait->landing_start > LANDING_TIMEOUT_MS) {
            gait->state = IDLE;
            gait->cycle_open = false;
            ++gait->status.missed;
        }
        break;
    }
}

const gait_status_t *gait_status(uint8_t channel)
{
    gait_detector_t *gait = &detectors[channel];
    gait->status.swing = gait->state != IDLE;
    return &gait->status;
}
