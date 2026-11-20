#include "gait_detect.h"
#include "uart_log.h"

#define SWING_THRESHOLD    (-2857)
#define RISE_HYSTERESIS    571
#define HEEL_THRESHOLD     2049
#define LANDING_TIMEOUT_MS 400U
#define MAX_CYCLE_MS       5000U

typedef enum { IDLE, SWING, LANDING } gait_state_t;

static gait_state_t state;
static uint32_t top_t, peak_t, spike_t, landing_start;
static int16_t top_gz;
static int16_t low_gz;
static int16_t peak_gz;
static int16_t spike_ay;

static uint32_t cycle_start;
static bool cycle_open;
static uint32_t toe_off_t;
static uint32_t last_interval;

static void log_event(PGM_P kind, uint32_t t_ms, int16_t value, uint32_t detected_ms)
{
    log_begin_line(); LOG_TEXT("G,"); log_text_p(kind);
    log_character(','); log_uint32(t_ms);
    log_character(','); log_int32(value);
    log_character(','); log_uint32(detected_ms);
    log_send_line();
}

static void log_cycle(uint32_t t_ms, uint32_t cycle_ms, uint32_t stance_ms, uint32_t swing_ms)
{
    log_begin_line(); LOG_TEXT("P,"); log_uint32(t_ms);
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

void gait_process_frame(const imu_frame_t *frame)
{
    uint32_t t_ms = frame->t_ms, interval;
    int16_t ay = frame->accel_raw[1], gz = frame->gyro_raw[2];
    if (frame->io_error != IO_OK) return;

    if (gz >= top_gz || (int32_t)gz > (int32_t)low_gz + RISE_HYSTERESIS) {
        top_t = t_ms; top_gz = gz; low_gz = gz;
    } else if (gz < low_gz) {
        low_gz = gz;
    }

    switch (state) {
    case IDLE:
        if (gz < SWING_THRESHOLD) {
            state = SWING;
            peak_t = t_ms; peak_gz = gz;
            toe_off_t = top_t;
            log_event(PSTR("TO"), top_t, top_gz, t_ms);
        }
        break;
    case SWING:
        if (gz < peak_gz) {
            peak_t = t_ms; peak_gz = gz;
        } else if (2 * (int32_t)gz > peak_gz) {
            state = LANDING;
            landing_start = t_ms;
            spike_t = t_ms; spike_ay = HEEL_THRESHOLD;
            log_event(PSTR("SP"), peak_t, peak_gz, t_ms);
        }
        break;
    case LANDING:
        if (ay > spike_ay) {
            spike_t = t_ms; spike_ay = ay;
        } else if (spike_ay > HEEL_THRESHOLD) {
            state = IDLE;
            log_event(PSTR("HS"), spike_t, spike_ay, t_ms);
            interval = spike_t - cycle_start;
            if (cycle_open && interval <= MAX_CYCLE_MS && interval <= last_interval + last_interval / 2)
                log_cycle(spike_t, interval, toe_off_t - cycle_start, spike_t - toe_off_t);
            cycle_start = spike_t; cycle_open = true; last_interval = interval;
        } else if (t_ms - landing_start > LANDING_TIMEOUT_MS) {
            state = IDLE;
            cycle_open = false;
        }
        break;
    }
}
