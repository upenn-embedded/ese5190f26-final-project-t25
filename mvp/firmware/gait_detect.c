#include "gait_detect.h"
#include "uart_log.h"

/*
 步态事件检测：离地、摆动峰、触地。与 prototype/gait_detect.py 逐行对应，
 每帧只用原始整数值，不看未来的数据。

   gz  小腿屈伸角速度：蹬地时升到最大，向前摆腿时大幅变负
   ay  冲击方向加速度：脚跟落地时出现正向尖峰

   IDLE    --gz 低于 SWING_THRESHOLD-->  SWING    输出离地（之前记住的 gz 最大值）
   SWING   --gz 回升到最小值的一半-->    LANDING  输出摆动峰
   LANDING --ay 尖峰过了顶点-->          IDLE     输出触地
   LANDING --超时仍没有尖峰-->           IDLE

 一个步态周期是相邻两次触地之间的间隔，在第二次触地时输出，以中间的离地为界：
 周期 = 支撑期 + 摆动期。中间漏过触地，或者间隔超过 MAX_CYCLE_MS、
 超过上一次的 1.5 倍（停顿、转身、有一步没检测到），就不输出。
 */

#define SWING_THRESHOLD    (-2857) // -100 dps（35 mdps/LSB）：gz 低于它算开始摆动
#define RISE_HYSTERESIS    571     // 20 dps：gz 回升超过它才重新找最大值
#define HEEL_THRESHOLD     2049    // 0.5 g（0.244 mg/LSB）：ay 高于它算触地尖峰
#define LANDING_TIMEOUT_MS 400U
#define MAX_CYCLE_MS       5000U   // 间隔比它长算停顿，不算步态周期

typedef enum { IDLE, SWING, LANDING } gait_state_t;

static gait_state_t state;
static uint32_t top_t, peak_t, spike_t, landing_start;
static int16_t top_gz;   // 最近一个 gz 最大值：离地候选点
static int16_t low_gz;   // 该最大值之后的 gz 最小值
static int16_t peak_gz;  // 本次摆动里最深的 gz
static int16_t spike_ay; // 本次落地里最高的 ay

static uint32_t cycle_start;   // 上一次触地的时刻
static bool cycle_open;        // 从那以后没有漏过触地
static uint32_t toe_off_t;     // 其后的离地时刻
static uint32_t last_interval; // 上一次“触地到触地”的间隔

static gait_status_t status;   // 给界面看的计数，不参与检测

// 输出一行 G：事件类型、事件发生时刻、原始值、确认时刻
static void log_event(PGM_P kind, uint32_t t_ms, int16_t value, uint32_t detected_ms)
{
    log_begin_line(); LOG_TEXT("G,"); log_text_p(kind);
    log_character(','); log_uint32(t_ms);
    log_character(','); log_int32(value);
    log_character(','); log_uint32(detected_ms);
    log_send_line();
}

// 输出一行 P：结束本周期的触地时刻、周期、支撑期、摆动期（毫秒）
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

    // 跟着 gz 往上走。开始回落后，只有明显回升才移动最大值，
    // 所以一路下滑进入摆动时，记住的就是蹬地那一刻。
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
            ++status.heel_strikes;
            interval = spike_t - cycle_start;
            if (cycle_open && interval <= MAX_CYCLE_MS && interval <= last_interval + last_interval / 2) {
                log_cycle(spike_t, interval, toe_off_t - cycle_start, spike_t - toe_off_t);
                ++status.cycles;
                status.cycle_ms = (uint16_t)interval; // 不超过 MAX_CYCLE_MS，16 位放得下
                status.stance_ms = (uint16_t)(toe_off_t - cycle_start);
            }
            cycle_start = spike_t; cycle_open = true; last_interval = interval;
        } else if (t_ms - landing_start > LANDING_TIMEOUT_MS) {
            state = IDLE;
            cycle_open = false; // 这一步落地没有尖峰，周期无从得知
            ++status.missed;
        }
        break;
    }
}

const gait_status_t *gait_status(void)
{
    status.swing = state != IDLE;
    return &status;
}
