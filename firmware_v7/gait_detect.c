#include "gait_detect.h"

/* Thresholds, in raw sensor units: gyro 1 = 35 mdps, accelerometer 1 = 0.244 mg.
 * V7 (2026-12-03): the first, third and fourth were lowered so that slow walking is counted too.
 * The new values are a first guess, not derived from recorded data; record a slow walk on the SD
 * card and look at L_gz_dps / L_ay_g to tune them. Lower values also let more non-walking
 * movements through (shuffling on the spot, swinging a leg while seated). */
#define SWING_THRESHOLD    (-1714) /* swing starts when gz drops below -60 dps (was -2857 = -100 dps) */
#define RISE_HYSTERESIS    571     /* 20 dps: how far gz must rise again before a new "top" is taken */
#define HEEL_THRESHOLD     1230    /* heel strike: ay spike above +0.3 g (was 2049 = +0.5 g) */
#define LANDING_TIMEOUT_MS 600U    /* the spike must come this soon after the swing slows (was 400) */
#define MAX_CYCLE_MS       5000U

typedef enum { IDLE, SWING, LANDING } gait_state_t;

/* V7: no serial port. Gone with it: the G event lines, the P cycle lines and peak_t, which only
 * the "SP" event line used. The detection itself is unchanged. */
typedef struct {
    gait_state_t state;
    uint32_t top_t, spike_t, landing_start;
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
    gait->top_t = gait->spike_t = gait->landing_start = 0;
    gait->top_gz = gait->low_gz = gait->peak_gz = gait->spike_ay = 0;
    gait->cycle_start = gait->toe_off_t = gait->last_interval = 0;
    gait->cycle_open = false;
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
        if (gz < SWING_THRESHOLD) { /* toe-off, timed at the last gyro peak */
            gait->state = SWING;
            gait->peak_gz = gz;
            gait->toe_off_t = gait->top_t;
        }
        break;
    case SWING:
        if (gz < gait->peak_gz) {
            gait->peak_gz = gz;
        } else if (2 * (int32_t)gz > gait->peak_gz) { /* swing peak passed */
            gait->state = LANDING;
            gait->landing_start = t_ms;
            gait->spike_t = t_ms; gait->spike_ay = HEEL_THRESHOLD;
        }
        break;
    case LANDING:
        if (ay > gait->spike_ay) {
            gait->spike_t = t_ms; gait->spike_ay = ay;
        } else if (gait->spike_ay > HEEL_THRESHOLD) { /* heel strike */
            gait->state = IDLE;
            ++gait->status.heel_strikes;
            interval = gait->spike_t - gait->cycle_start;
            if (gait->cycle_open) {
                if (interval != 0U && interval <= MAX_CYCLE_MS
                    && (gait->last_interval == 0U || interval <= gait->last_interval + gait->last_interval / 2U)
                    && (uint32_t)(gait->toe_off_t - gait->cycle_start) <= interval) {
                    ++gait->status.cycles;
                    gait->status.cycle_ms = (uint16_t)interval;
                    gait->status.stance_ms = (uint16_t)(gait->toe_off_t - gait->cycle_start);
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
