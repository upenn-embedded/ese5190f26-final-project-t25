#include "calibration.h"
#include "gyro_bias.h"

/* V7: no serial port. Gone with it: the #K state and bias lines, the B lines, the calibration
 * counter (id) that those lines carried, and the description lines sent on entering PC mode. */
typedef struct {
    gyro_bias_t bias;
    uint32_t last_seq, last_sample_ms, last_read_ms;
    bool have_frame;
} imu_calibration_t;

static imu_calibration_t calibrations[IMU_CHANNEL_COUNT];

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

void calibration_command(uint8_t channel, uint8_t command, uint32_t now)
{
    imu_calibration_t *cal = &calibrations[channel];
    if (command == 'c') {
        gb_start(&cal->bias, now);
    } else if (command == 'x' && is_busy(cal)) {
        gb_fail(&cal->bias, GB_ABORT);
    }
}

void calibration_service(uint32_t now)
{
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
        imu_calibration_t *cal = &calibrations[channel];
        /* A stopped stream must not leave calibration running forever. */
        if (is_busy(cal) && (uint32_t)(now - cal->bias.started_ms) > GB_MAX_GAP_MS
            && (!cal->have_frame || (uint32_t)(now - cal->last_read_ms) > GB_MAX_GAP_MS))
            gb_fail(&cal->bias, GB_GAP);
    }
}

bool calibration_process_frame(uint8_t channel, imu_frame_t *frame)
{
    imu_calibration_t *cal = &calibrations[channel];
    bool gap = cal->have_frame && (frame->seq != cal->last_seq + 1U
        || (uint32_t)(frame->t_ms - cal->last_sample_ms) > GB_MAX_GAP_MS
        || (uint32_t)(frame->t_read_ms - cal->last_read_ms) > GB_MAX_GAP_MS
        || (frame->t_ms == cal->last_sample_ms && frame->t_read_ms == cal->last_read_ms));
    cal->have_frame = true;
    cal->last_seq = frame->seq;
    cal->last_sample_ms = frame->t_ms;
    cal->last_read_ms = frame->t_read_ms;
    frame->cal_valid = false;
    if (gap && is_busy(cal)) gb_fail(&cal->bias, GB_GAP);
    if (frame->io_error != IO_OK) {
        if (is_busy(cal)) gb_fail(&cal->bias, GB_IO);
        return false;
    }
    gb_push(&cal->bias, frame->t_ms, frame->gyro_raw);
    /* The bias is shown on the Sensor page and gates gait detection; gait detection itself works on
     * the raw gyro reading, as in the team repository. */
    if (cal->bias.state == GB_READY) frame->cal_valid = true;
    return !gap;
}
