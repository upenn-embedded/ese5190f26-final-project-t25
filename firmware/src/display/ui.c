#include <string.h>
#include "ui.h"
#include "st7735.h"
#include "timebase.h"
#include "uart_log.h"
#include "gait_detect.h"
#include "calibration.h"
#include "app_control.h"
#include "runtime_mode.h"
#include "motor_cue.h"

/*
 画面由两种元素组成，位置都写在下面的表里：
   文字槽  固定位置、固定长度的一行字，内容由 slot_text() 现算
   色条    一条矩形，分左右两段颜色，用来画分隔线、相位色带、比例条和进度条
 六页：Live、Stats、Sensor（IMU）、FSR（压力）、Mode（离线/电脑）、Pacing（振动节拍）。

 刷新的办法是“对比着画”：屏幕上每个文字槽现在显示的字符记在 shadow[] 里，
 ui_service() 轮流检查每个元素，发现和应该显示的内容不一样，就只画那一个字符
 （或那一段色条）然后返回，剩下的留给下一轮主循环。没有变化的东西一个像素都不发。
 */

enum { PAGE_LIVE, PAGE_STATS, PAGE_SENSOR, PAGE_FSR, PAGE_MODE, PAGE_PACING, LAYOUT_COUNT };
#ifdef IMU_PCA9546A
enum { PAGE_LIVE_1 = LAYOUT_COUNT, PAGE_STATS_1, PAGE_SENSOR_1, PAGE_COUNT };
#else
#define PAGE_COUNT LAYOUT_COUNT
#endif
enum { IMU_WAITING, IMU_RUNNING, IMU_FAILED };

#define MAX_BARS        4U
#define MAX_SLOTS       20U
#define SLOT_MAX_LENGTH 22U
#define SHADOW_SIZE     128U // 一页所有文字槽的长度之和不能超过它
#define CLEAR_ROWS      4U   // 翻页清屏一次清 4 行 = 640 像素
#define TICK_MS         200U // 没有事件时，每 200 ms 检查一遍（时间、实时数值）
#define RATE_WINDOW_MS  1000U

typedef struct { uint8_t x, y, scale, length; } slot_t;
typedef struct { uint8_t x, y, width, height; } bar_t;

// 文字槽 0..2 是所有页面共用的状态栏。length 为 0 表示这一格没用到。
static const slot_t slots[LAYOUT_COUNT][MAX_SLOTS] PROGMEM = {
    { // Live
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {26, 17, 3, 6},                    // 3  Stance / Swing
        {4, 55, 1, 7}, {88, 55, 1, 9},     // 4  "Strides"   5  "Steps/min"
        {4, 66, 3, 4}, {88, 66, 3, 3},     // 6  步数        7  步频
        {4, 101, 1, 12}, {94, 101, 1, 10}, // 8  上一个周期  9  支撑期占比
    },
    { // Stats：一行一项，左边标签，右边数值
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 16, 1, 15},
        {4, 32, 1, 10}, {76, 28, 2, 7},
        {4, 52, 1, 10}, {76, 48, 2, 7},
        {4, 72, 1, 10}, {76, 68, 2, 7},
        {4, 92, 1, 10}, {76, 88, 2, 7},
        {4, 112, 1, 10}, {76, 108, 2, 7},
    },
    { // Sensor
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 16, 1, 11},                                 // 3  "Calibration"
        {4, 27, 2, 7},                                  // 4  校准状态
        {4, 58, 1, 22},                                 // 5  提示 / 零偏 / 失败原因
        {4, 78, 1, 11}, {88, 78, 1, 9},                 // 6  采样率  7  错误计数
        {4, 96, 1, 2}, {28, 92, 2, 5}, {94, 96, 1, 3},  // 8..10   gz 数值 dps
        {4, 114, 1, 2}, {28, 110, 2, 5}, {94, 114, 1, 1}, // 11..13 ay 数值 g
    },
    { // FSR：左列左脚，右列右脚；四行从上到下是脚趾、前掌内侧、前掌外侧、脚跟（脚尖朝上）
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 16, 1, 22},                                 // 3  零点状态和提示
        {46, 27, 1, 6}, {108, 27, 1, 6},                // 4  左脚着地/离地  5  右脚
        {4, 42, 1, 4}, {40, 38, 2, 4}, {104, 38, 2, 4}, // 6..8   Toe   左 右
        {4, 60, 1, 4}, {40, 56, 2, 4}, {104, 56, 2, 4}, // 9..11  Med
        {4, 78, 1, 4}, {40, 74, 2, 4}, {104, 74, 2, 4}, // 12..14 Lat
        {4, 96, 1, 4}, {40, 92, 2, 4}, {104, 92, 2, 4}, // 15..17 Heel
        {4, 116, 1, 11}, {88, 116, 1, 11},              // 18 左脚周期和支撑期占比  19 右脚
    },
    { // Mode
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 23, 2, 12}, {4, 54, 1, 22}, {4, 72, 1, 22}, {4, 94, 1, 22},
    },
    { // Pacing: target cadence; actual measured cadence remains on Live.
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 19, 2, 9}, {116, 24, 1, 7},
        {4, 40, 3, 3}, {64, 54, 1, 9},
        {4, 76, 1, 22}, {4, 94, 1, 22}, {4, 111, 1, 22},
    },
};

// width 为 0 表示这一条没用到。每条的面积都不超过 LCD_CHUNK_PIXELS。
static const bar_t bars[LAYOUT_COUNT][MAX_BARS] PROGMEM = {
    { {0, 12, 160, 1}, {0, 45, 160, 3}, {0, 96, 160, 1}, {4, 114, 152, 4} }, // 线、相位色带、线、支撑/摆动比例
    { {0, 12, 160, 1} },
    { {0, 12, 160, 1}, {4, 47, 152, 4}, {0, 72, 160, 1} },                   // 线、校准进度、线
    { {0, 12, 160, 1}, {0, 110, 160, 1} },                                   // 线、线
    { {0, 12, 160, 1} },                                                     // Mode
    { {0, 12, 160, 1} },                                                     // Pacing
};

// ---- 界面状态 ----
static uint8_t page;
static bool flipped;
static bool seen_pc;
static bool running = true;       // 是否在累加统计
static uint32_t last_service_ms;
static uint32_t session_ms;       // 统计进行了多久（停止时不走）

/* The two sensors use the same layouts, each with its own samples and session totals. */
typedef struct {
    uint16_t strides, cycles, missed, last_cycle_ms;
    uint8_t last_stance_percent;
    uint32_t sum_cycle_ms, sum_stance_ms;
    uint16_t seen_heel_strikes, seen_cycles, seen_missed;
    bool seen_swing;
    uint8_t imu_state;
    uint16_t imu_errors, frames_in_window, rate_hz;
    int16_t live_gz, live_ay;
} imu_view_t;

static imu_view_t imu_views[IMU_CHANNEL_COUNT];
static uint8_t seen_fsr;
static uint32_t rate_window_ms;

static uint8_t view_channel(void)
{
#ifdef IMU_PCA9546A
    return page >= PAGE_LIVE_1 ? 1U : 0U;
#else
    return 0U;
#endif
}

static uint8_t layout_page(void)
{
#ifdef IMU_PCA9546A
    if (page >= PAGE_LIVE_1) return (uint8_t)(page - PAGE_LIVE_1);
#endif
    return page;
}

// ---- 刷新进度 ----
static uint8_t clear_row = LCD_HEIGHT; // 翻页清屏清到第几行；等于 LCD_HEIGHT 表示清完了
static bool scan_pending;              // 还有元素没检查完
static uint8_t scan_index;             // 正在检查第几个元素：先是色条，后是文字槽
static uint32_t last_tick_ms;

static char shadow[SHADOW_SIZE];       // 各文字槽在屏幕上现在显示的字符，一个接一个存放
static uint8_t slot_offset[MAX_SLOTS]; // 每个文字槽在 shadow[] 里的起点
static uint16_t slot_color[MAX_SLOTS]; // 每个文字槽现在的颜色
static struct {
    uint8_t split;                     // 左段的宽度
    uint16_t left, right;              // 左右两段的颜色
    bool left_drawn, right_drawn;
} bar_shown[MAX_BARS];

// ---- 拼一行字用的小工具 ----
static char text[SLOT_MAX_LENGTH];
static uint8_t text_length;

static void put_char(char c)
{
    if (text_length < SLOT_MAX_LENGTH) text[text_length++] = c;
}

static void put_text_p(PGM_P p)
{
    char c;
    while ((c = (char)pgm_read_byte(p++)) != '\0') put_char(c);
}
#define PUT_TEXT(s) put_text_p(PSTR(s))

static void put_uint(uint16_t n)
{
    char digits[5];
    uint8_t count = 0;
    do { digits[count++] = (char)('0' + n % 10U); n /= 10U; } while (n);
    while (count) put_char(digits[--count]);
}

static void put_two_digits(uint8_t n)
{
    put_char((char)('0' + n / 10U));
    put_char((char)('0' + n % 10U));
}

// 把放大 100 倍的数显示成两位小数：-123 -> "-1.23"
static void put_hundredths(int16_t value)
{
    uint16_t magnitude = (uint16_t)value;
    if (value < 0) {
        put_char('-');
        magnitude = (uint16_t)(0U - magnitude);
    }
    put_uint(magnitude / 100U);
    put_char('.');
    put_two_digits((uint8_t)(magnitude % 100U));
}

// 把表里的一项从 Flash 复制到 RAM 里的变量（XC8 的库没有 memcpy_P，自己写一个）
static void copy_from_flash(void *destination, const void *source, uint8_t size)
{
    uint8_t *to = destination;
    const uint8_t *from = source;
    while (size--) *to++ = pgm_read_byte(from++);
}

static void request_scan(void)
{
    scan_pending = true;
    scan_index = 0;
}

// ---- 每个文字槽该显示什么：把内容写进 text[]，返回颜色 ----

static uint16_t status_bar_text(uint8_t index)
{
    uint16_t seconds;
#ifdef IMU_PCA9546A
    if (index < IMU_CHANNEL_COUNT) {
        uint8_t state = imu_views[index].imu_state;
        put_char(layout_page() <= PAGE_SENSOR && index == view_channel() ? '>' : ' ');
        PUT_TEXT("I");
        put_uint(index);
        if (state == IMU_RUNNING) {
            gb_state_t calibration = calibration_state(index);
            PUT_TEXT(" OK");
            if (calibration == GB_READY) put_char('+');
            else if (calibration == GB_SETTLE || calibration == GB_COLLECT) put_char('.');
            else if (calibration == GB_FAILED) put_char('!');
            return LCD_GREEN;
        }
        if (state == IMU_FAILED) { PUT_TEXT(" ERR"); return LCD_RED; }
        PUT_TEXT(" --");
        return LCD_GREY;
    }
#else
    gb_state_t calibration = calibration_state(0U);
    if (index == 0U) {
        if (imu_views[0].imu_state == IMU_RUNNING) { PUT_TEXT("IMU OK"); return LCD_GREEN; }
        if (imu_views[0].imu_state == IMU_FAILED) { PUT_TEXT("IMU ERR"); return LCD_RED; }
        PUT_TEXT("IMU --");
        return LCD_GREY;
    }
    if (index == 1U) {
        if (calibration == GB_READY) { PUT_TEXT("Cal OK"); return LCD_GREEN; }
        if (calibration == GB_FAILED) { PUT_TEXT("Cal !!"); return LCD_RED; }
        if (calibration == GB_IDLE) { PUT_TEXT("Cal --"); return LCD_GREY; }
        PUT_TEXT("Cal ..");
        return LCD_AMBER;
    }
#endif
    seconds = session_ms >= UINT32_C(5999000) ? 5999U : (uint16_t)(session_ms / 1000U); // 最多显示 99:59
    if (running) PUT_TEXT("Run  "); else PUT_TEXT("Stop ");
    put_two_digits((uint8_t)(seconds / 60U));
    put_char(':');
    put_two_digits((uint8_t)(seconds % 60U));
    return running ? LCD_WHITE : LCD_AMBER;
}

static uint16_t live_text(uint8_t index)
{
    imu_view_t *view = &imu_views[view_channel()];
    switch (index) {
    case 3:
        if (calibration_state(view_channel()) != GB_READY || view->imu_state != IMU_RUNNING) { PUT_TEXT("--"); return LCD_GREY; }
        if (view->seen_swing) { PUT_TEXT("Swing"); return LCD_BLUE; }
        PUT_TEXT("Stance");
        return LCD_GREEN;
    case 4: PUT_TEXT("Strides"); return LCD_GREY;
    case 5: PUT_TEXT("Steps/min"); return LCD_GREY;
    case 6: put_uint(view->strides); break;
    case 7: // 一个周期是同一只脚的两次触地，等于走了两步
        if (view->cycles != 0U) put_uint((uint16_t)(UINT32_C(120000) / view->last_cycle_ms)); else PUT_TEXT("--");
        break;
    case 8:
        if (view->cycles == 0U) { PUT_TEXT("No cycle yet"); return LCD_GREY; }
        PUT_TEXT("Cycle ");
        put_hundredths((int16_t)((view->last_cycle_ms + 5U) / 10U)); // 毫秒 -> 0.01 秒
        put_char('s');
        break;
    case 9:
        if (view->cycles == 0U) break;
        PUT_TEXT("Stance ");
        put_uint(view->last_stance_percent);
        put_char('%');
        break;
    default: break;
    }
    return LCD_WHITE;
}

static uint16_t stats_text(uint8_t index)
{
    imu_view_t *view = &imu_views[view_channel()];
    switch (index) {
    case 3: PUT_TEXT("Session summary"); return LCD_GREY;
    case 4: PUT_TEXT("Strides"); return LCD_GREY;
    case 6: PUT_TEXT("Cycles"); return LCD_GREY;
    case 8: PUT_TEXT("Mean cycle"); return LCD_GREY;
    case 10: PUT_TEXT("Stance"); return LCD_GREY;
    case 12: PUT_TEXT("Missed"); return LCD_GREY;
    case 5: put_uint(view->strides); break;
    case 7: put_uint(view->cycles); break;
    case 9:
        if (view->cycles == 0U) { PUT_TEXT("--"); break; }
        put_hundredths((int16_t)((view->sum_cycle_ms / view->cycles + 5U) / 10U));
        PUT_TEXT(" s");
        break;
    case 11:
        if (view->cycles == 0U) { PUT_TEXT("--"); break; }
        put_uint((uint16_t)((view->sum_stance_ms * 100U + view->sum_cycle_ms / 2U) / view->sum_cycle_ms));
        PUT_TEXT(" %");
        break;
    case 13: put_uint(view->missed); break;
    default: break;
    }
    return LCD_WHITE;
}

static void put_signed(int16_t value)
{
    uint16_t magnitude = (uint16_t)value;
    if (value < 0) {
        put_char('-');
        magnitude = (uint16_t)(0U - magnitude);
    }
    put_uint(magnitude);
}

static uint16_t sensor_text(uint8_t index)
{
    imu_view_t *view = &imu_views[view_channel()];
    gb_state_t calibration = calibration_state(view_channel());
    uint8_t axis;
    switch (index) {
    case 3: PUT_TEXT("Calibration"); return LCD_GREY;
    case 4:
        if (calibration == GB_SETTLE) { PUT_TEXT("Settle"); return LCD_AMBER; }
        if (calibration == GB_COLLECT) { PUT_TEXT("Collect"); return LCD_AMBER; }
        if (calibration == GB_READY) { PUT_TEXT("Ready"); return LCD_GREEN; }
        if (calibration == GB_FAILED) { PUT_TEXT("Failed"); return LCD_RED; }
        PUT_TEXT("Idle");
        break;
    case 5:
        if (calibration == GB_IDLE) PUT_TEXT("Press B to start");
        else if (calibration == GB_SETTLE) PUT_TEXT("Keep still, settling");
        else if (calibration == GB_COLLECT) PUT_TEXT("Keep still, collecting");
        else if (calibration == GB_READY) {
            PUT_TEXT("Bias");
            for (axis = 0; axis < 3U; ++axis) {
                put_char(' ');
                put_hundredths(calibration_bias_centi_dps(view_channel(), axis));
            }
        } else if (calibration_reason(view_channel()) == GB_GYRO_MOTION) PUT_TEXT("Moved, press B");
        else if (calibration_reason(view_channel()) == GB_GAP) PUT_TEXT("Data gap, press B");
        else if (calibration_reason(view_channel()) == GB_IO) PUT_TEXT("IMU error, press B");
        else PUT_TEXT("Aborted, press B");
        return LCD_GREY;
    case 6:
        PUT_TEXT("Rate ");
        put_uint(view->rate_hz);
        PUT_TEXT(" Hz");
        break;
    case 7:
        PUT_TEXT("Err ");
        put_uint(view->imu_errors);
        return view->imu_errors != 0U ? LCD_AMBER : LCD_WHITE;
    case 8: PUT_TEXT("gz"); return LCD_GREY;
    case 9:
        if (view->imu_state == IMU_RUNNING) put_signed((int16_t)((int32_t)view->live_gz * 35 / 1000));
        else PUT_TEXT("--");
        break; // 35 mdps/LSB -> dps
    case 10: PUT_TEXT("dps"); return LCD_GREY;
    case 11: PUT_TEXT("ay"); return LCD_GREY;
    case 12:
        if (view->imu_state == IMU_RUNNING) put_hundredths((int16_t)((int32_t)view->live_ay * 61 / 2500));
        else PUT_TEXT("--");
        break; // 0.244 mg/LSB -> 0.01 g
    case 13: PUT_TEXT("g"); return LCD_GREY;
    default: break;
    }
    return LCD_WHITE;
}

// 右对齐的数字，占 width 格：数字位数变化时别的位不用重画
static void put_uint_right(uint16_t n, uint8_t width)
{
    uint8_t digits = 1;
    uint16_t rest = n;
    while (rest >= 10U) { rest /= 10U; ++digits; }
    while (digits < width) { put_char(' '); ++digits; }
    put_uint(n);
}

// 压力页。记好零点之前显示 ADC 原始读数（灰色），之后显示减掉零点的读数（白色）
static uint16_t fsr_text(uint8_t index)
{
    const fsr_data_t *fsr = app_fsr_data();
    fsr_cal_state_t state = fsr_cal_state();
    bool ready = state == FSR_CAL_READY;
    const fsr_foot_t *f;
    uint8_t foot, sensor, column;

    if (index == 3U) {
        PUT_TEXT("FSR  ");
        if (state == FSR_CAL_RUNNING) { PUT_TEXT("Zeroing..."); return LCD_AMBER; }
        if (ready) { PUT_TEXT("Ready"); return LCD_GREEN; }
        if (state == FSR_CAL_FAILED) { PUT_TEXT("Failed, press B"); return LCD_RED; }
        PUT_TEXT("Feet up, press B");
        return LCD_GREY;
    }
    if (index < 6U) { // 4、5：这只脚现在踩着地没有
        foot = (uint8_t)(index - 4U);
        if (foot >= FSR_FOOT_COUNT) return LCD_GREY;
        put_char(foot == FSR_LEFT ? 'L' : 'R');
        if (!ready) { PUT_TEXT(" --"); return LCD_GREY; }
        if (fsr->foot[foot].contact) { PUT_TEXT(" Down"); return LCD_GREEN; }
        PUT_TEXT(" Up");
        return LCD_BLUE;
    }
    if (index < 18U) { // 6..17：每行一个位置，三格依次是名称、左脚、右脚
        sensor = (uint8_t)((index - 6U) / 3U); // 第几行
        if (sensor == 0U) sensor = 3U;         // 只是显示顺序：最上面一行放脚趾（3 号），
        else if (sensor == 3U) sensor = 0U;    // 最下面一行放脚跟（0 号）；日志里的顺序不变
        column = (uint8_t)((index - 6U) % 3U);
        if (column == 0U) {
            if (sensor == 0U) PUT_TEXT("Heel");
            else if (sensor == 1U) PUT_TEXT("Med");
            else if (sensor == 2U) PUT_TEXT("Lat");
            else PUT_TEXT("Toe");
            return LCD_GREY;
        }
        foot = (uint8_t)(column - 1U);
        if (foot >= FSR_FOOT_COUNT) return LCD_GREY;
        put_uint_right(ready ? fsr->foot[foot].load[sensor] : fsr->raw[foot * FSR_PER_FOOT + sensor], 4);
        return ready ? LCD_WHITE : LCD_GREY;
    }
    foot = (uint8_t)(index - 18U); // 18、19：上一个周期多长、支撑期占多少
    if (foot >= FSR_FOOT_COUNT) return LCD_GREY;
    f = &fsr->foot[foot];
    put_char(foot == FSR_LEFT ? 'L' : 'R');
    put_char(' ');
    if (!ready || f->cycle_ms == 0U) { PUT_TEXT("--"); return LCD_GREY; }
    put_hundredths((int16_t)((f->cycle_ms + 5U) / 10U));
    PUT_TEXT("s ");
    put_uint((uint16_t)(((uint32_t)f->stance_ms * 100U + f->cycle_ms / 2U) / f->cycle_ms));
    put_char('%');
    return LCD_WHITE;
}

static uint8_t pacing_cadence(const motor_cue_status_t *motor)
{
    return (uint8_t)((60000UL + motor->period_ms / 2U) / motor->period_ms);
}

static uint16_t pacing_text(uint8_t index)
{
    motor_cue_status_t motor;
    bool busy = calibration_busy() || fsr_cal_state() == FSR_CAL_RUNNING;
    motor_cue_get_status(&motor);
    switch (index) {
    case 3: PUT_TEXT("Pacing"); return LCD_WHITE;
    case 4:
        if (busy) { PUT_TEXT("LOCKED"); return LCD_AMBER; }
        if (!motor.running) { PUT_TEXT("OFF"); return LCD_GREY; }
        if (motor.duty_pct == 0U) { PUT_TEXT("MUTED"); return LCD_AMBER; }
        PUT_TEXT("ON"); return LCD_GREEN;
    case 5: put_uint(pacing_cadence(&motor)); break;
    case 6: PUT_TEXT("steps/min"); return LCD_GREY;
    case 7:
        put_hundredths((int16_t)((100000UL + motor.period_ms / 2U) / motor.period_ms));
        PUT_TEXT("Hz Duty "); put_uint(motor.duty_pct); put_char('%');
        return LCD_GREY;
    case 8:
        if (busy) { PUT_TEXT("Calibrating: wait"); return LCD_AMBER; }
        PUT_TEXT("B: +10 (180 -> 60)"); return LCD_GREY;
    case 9:
        if (busy) PUT_TEXT("Motor paused");
        else if (motor.running) PUT_TEXT("Hold B: stop");
        else PUT_TEXT("Hold B: start");
        return LCD_GREY;
    default: break;
    }
    return LCD_WHITE;
}

static uint16_t slot_text(uint8_t index)
{
    if (index < 3U) return status_bar_text(index);
    if (layout_page() == PAGE_LIVE) return live_text(index);
    if (layout_page() == PAGE_STATS) return stats_text(index);
    if (layout_page() == PAGE_SENSOR) return sensor_text(index);
    if (page == PAGE_PACING) return pacing_text(index);
    if (page == PAGE_MODE) {
        if (index == 3U) { if (runtime_mode_pc()) PUT_TEXT("PC mode"); else PUT_TEXT("Offline"); }
        else if (index == 4U) PUT_TEXT("LCD + MCU always on");
        else if (index == 5U) { if (runtime_mode_pc()) PUT_TEXT("UART + PC analysis"); else PUT_TEXT("UART output off"); }
        else if (index == 6U) { if (runtime_mode_pc()) PUT_TEXT("B: go offline"); else PUT_TEXT("B: request PC"); }
        return runtime_mode_pc() ? LCD_GREEN : LCD_WHITE;
    }
    return fsr_text(index);
}

// ---- 每条色条该是什么样：左段宽度和两段的颜色。默认整条是一根分隔线 ----
static void bar_state(uint8_t index, uint8_t width, uint8_t *split, uint16_t *left, uint16_t *right)
{
    const imu_view_t *view = &imu_views[view_channel()];
    *split = width;
    *left = LCD_LINE;
    *right = LCD_LINE;
    if (layout_page() == PAGE_LIVE && index == 1U) {
        *left = calibration_state(view_channel()) == GB_READY && view->imu_state == IMU_RUNNING ? (view->seen_swing ? LCD_BLUE : LCD_GREEN) : LCD_GREY;
    } else if (layout_page() == PAGE_LIVE && index == 3U && view->cycles != 0U) {
        *split = (uint8_t)((uint16_t)width * view->last_stance_percent / 100U); // 左绿 = 支撑期，右蓝 = 摆动期
        *left = LCD_GREEN;
        *right = LCD_BLUE;
    } else if (layout_page() == PAGE_SENSOR && index == 1U) {
        *split = (uint8_t)((uint32_t)width * calibration_progress_ms(view_channel(), last_service_ms) / CALIBRATION_TOTAL_MS);
        *left = calibration_state(view_channel()) == GB_READY ? LCD_GREEN : LCD_AMBER;
    }
}

// 检查一条色条，需要的话画其中一段。画了返回 true。
static bool service_bar(uint8_t index)
{
    bar_t bar;
    uint8_t split;
    uint16_t left, right;
    copy_from_flash(&bar, &bars[layout_page()][index], sizeof(bar));
    if (bar.width == 0U) return false;
    bar_state(index, bar.width, &split, &left, &right);

    if (!bar_shown[index].left_drawn || bar_shown[index].split != split || bar_shown[index].left != left) {
        if (bar_shown[index].split != split) bar_shown[index].right_drawn = false; // 分界动了，右段也要重画
        bar_shown[index].split = split;
        bar_shown[index].left = left;
        bar_shown[index].left_drawn = true;
        if (split != 0U) {
            lcd_fill_rect(bar.x, bar.y, split, bar.height, left);
            return true;
        }
    }
    if (!bar_shown[index].right_drawn || bar_shown[index].right != right) {
        bar_shown[index].right = right;
        bar_shown[index].right_drawn = true;
        if (split != bar.width) {
            lcd_fill_rect((uint8_t)(bar.x + split), bar.y, (uint8_t)(bar.width - split), bar.height, right);
            return true;
        }
    }
    return false;
}

// 检查一个文字槽，画出第一个和屏幕上不一样的字符。画了返回 true。
static bool service_slot(uint8_t index)
{
    slot_t slot;
    uint16_t color;
    char *shown;
    uint8_t i;
    copy_from_flash(&slot, &slots[layout_page()][index], sizeof(slot));
    if (slot.length == 0U) return false;

    text_length = 0;
    color = slot_text(index);
    while (text_length < slot.length) text[text_length++] = ' '; // 不够长的用空格补齐，盖掉旧内容

    shown = shadow + slot_offset[index];
    if (slot_color[index] != color) { // 颜色变了：空格看不出颜色，其余字符都要重画
        slot_color[index] = color;
        for (i = 0; i < slot.length; ++i) if (shown[i] != ' ') shown[i] = '\0';
    }
    for (i = 0; i < slot.length; ++i) {
        if (shown[i] != text[i]) {
            lcd_draw_char((uint8_t)(slot.x + i * LCD_CELL_WIDTH * slot.scale), slot.y,
                          text[i], slot.scale, color, LCD_BLACK);
            shown[i] = text[i];
            return true;
        }
    }
    return false;
}

// 屏幕已经全黑：把“屏幕上现在是什么”的记录也清空，然后安排把当前页画出来
static void screen_is_blank(void)
{
    uint8_t i, offset = 0;
    memset(shadow, ' ', sizeof(shadow));
    memset(slot_color, 0, sizeof(slot_color));
    memset(bar_shown, 0, sizeof(bar_shown));
    for (i = 0; i < MAX_SLOTS; ++i) {
        slot_offset[i] = offset;
        offset = (uint8_t)(offset + pgm_read_byte(&slots[layout_page()][i].length));
    }
    clear_row = LCD_HEIGHT;
    request_scan();
}

static void reset_session(void)
{
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
        imu_view_t *view = &imu_views[channel];
        view->strides = view->cycles = view->missed = 0;
        view->last_cycle_ms = view->last_stance_percent = 0;
        view->sum_cycle_ms = view->sum_stance_ms = 0;
    }
    session_ms = 0;
}

// 看检测器的计数有没有变；在统计的时候把增量记进本次统计
static void poll_gait(uint8_t channel)
{
    imu_view_t *view = &imu_views[channel];
    const gait_status_t *gait = gait_status(channel);
    if (gait->swing != view->seen_swing) {
        view->seen_swing = gait->swing;
        request_scan(); // 相位变了马上刷新，不等 200 ms
    }
    if (gait->heel_strikes != view->seen_heel_strikes) {
        if (running) view->strides = (uint16_t)(view->strides + gait->heel_strikes - view->seen_heel_strikes);
        view->seen_heel_strikes = gait->heel_strikes;
        request_scan();
    }
    if (gait->missed != view->seen_missed) {
        if (running) view->missed = (uint16_t)(view->missed + gait->missed - view->seen_missed);
        view->seen_missed = gait->missed;
        request_scan();
    }
    if (gait->cycles != view->seen_cycles) {
        view->seen_cycles = gait->cycles;
        if (running && gait->cycle_ms != 0U && gait->stance_ms <= gait->cycle_ms) {
            ++view->cycles;
            view->last_cycle_ms = gait->cycle_ms;
            view->last_stance_percent = (uint8_t)(((uint32_t)gait->stance_ms * 100U + gait->cycle_ms / 2U) / gait->cycle_ms);
            view->sum_cycle_ms += gait->cycle_ms;
            view->sum_stance_ms += gait->stance_ms;
        }
        request_scan();
    }
}

// 压力那边着地状态或零点状态变了，就马上刷新，不等 200 ms
static void poll_fsr(void)
{
    const fsr_data_t *fsr = app_fsr_data();
    uint8_t value = (uint8_t)((fsr->foot[FSR_LEFT].contact ? 1U : 0U) | (fsr->foot[FSR_RIGHT].contact ? 2U : 0U)
                              | ((uint8_t)fsr_cal_state() << 2));
    if (value == seen_fsr) return;
    seen_fsr = value;
    if (page == PAGE_FSR) request_scan();
}

void ui_log_configuration(void)
{
    log_begin_line();
#ifdef IMU_PCA9546A
    LOG_TEXT("#C,ui=UI5,pages=9");
#else
    LOG_TEXT("#C,ui=UI4,pages=6");
#endif
    LOG_TEXT(",lcd=ST7735R_160x128,btn_a=PD2+PB7,btn_b=PD5,debounce_ms=30,long_ms=800,chunk_px=640");
    log_send_line();
}

void ui_initialize(void)
{
    lcd_initialize();
    screen_is_blank();
    last_service_ms = time_now_ms();
    last_tick_ms = last_service_ms;
    rate_window_ms = last_service_ms;
}

void ui_button(button_event_t event, uint32_t now)
{
    gb_state_t calibration = calibration_state(view_channel());
    motor_cue_status_t motor;
    uint8_t cadence;
    switch (event) {
    case BUTTON_A_SHORT:
        page = (uint8_t)((page + 1U) % PAGE_COUNT);
        clear_row = 0; // 从第 0 行开始分段清屏，清完再画新的一页
        break;
    case BUTTON_A_LONG:
        flipped = !flipped;
        lcd_set_flipped(flipped);
        clear_row = 0;
        break;
    case BUTTON_B_SHORT:
        if (page == PAGE_PACING) {
            motor_cue_get_status(&motor);
            cadence = pacing_cadence(&motor);
            (void)app_set_cadence(cadence >= MOTOR_CUE_MAX_SPM ? MOTOR_CUE_MIN_SPM
                                 : (uint8_t)(cadence + MOTOR_CUE_STEP_SPM));
        } else if (page == PAGE_MODE) runtime_mode_set(!runtime_mode_pc(), now);
        else if (layout_page() == PAGE_SENSOR) app_command(view_channel() == 0U ? 'c' : 'v', now);
        else if (page == PAGE_FSR) app_command('f', now);
        else running = !running;
        break;
    case BUTTON_B_LONG:
        if (page == PAGE_PACING) {
            motor_cue_get_status(&motor);
            app_command(motor.running ? 'm' : 's', now);
        } else if (page == PAGE_MODE) runtime_mode_set(false, now);
        else if (page == PAGE_FSR) app_fsr_abort();
        else if (layout_page() != PAGE_SENSOR) reset_session();
        else if (calibration == GB_SETTLE || calibration == GB_COLLECT) app_command('x', now);
        break;
    default:
        return;
    }
    request_scan();

    log_begin_line(); LOG_TEXT("#U,btn=");
    log_character(event == BUTTON_A_SHORT || event == BUTTON_A_LONG ? 'A' : 'B');
    if (event == BUTTON_A_SHORT || event == BUTTON_B_SHORT) LOG_TEXT(",press=short"); else LOG_TEXT(",press=long");
    LOG_TEXT(",t_ms="); log_uint32(now);
    LOG_TEXT(",page="); log_uint32(page);
    LOG_TEXT(",run="); log_character(running ? '1' : '0');
    log_send_line();
}

void ui_on_frame(uint8_t channel, const imu_frame_t *frame)
{
    imu_view_t *view = &imu_views[channel];
    if (frame->io_error != IO_OK) {
        if (view->imu_state != IMU_FAILED) request_scan();
        view->imu_state = IMU_FAILED;
        if (view->imu_errors != UINT16_MAX) ++view->imu_errors;
        return;
    }
    if (view->imu_state != IMU_RUNNING) request_scan();
    view->imu_state = IMU_RUNNING;
    ++view->frames_in_window;
    view->live_gz = frame->gyro_raw[2];
    view->live_ay = frame->accel_raw[1];
}

void ui_service(uint32_t now)
{
    uint8_t slot;

    if (running) session_ms += now - last_service_ms;
    last_service_ms = now;
    if ((uint32_t)(now - rate_window_ms) >= RATE_WINDOW_MS) { // 每秒数一次有效帧，就是采样率
        rate_window_ms = now;
        for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
            imu_views[channel].rate_hz = imu_views[channel].frames_in_window;
            imu_views[channel].frames_in_window = 0;
        }
    }
    for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel)
        poll_gait(channel);
    poll_fsr();
    if (seen_pc != runtime_mode_pc()) { seen_pc = runtime_mode_pc(); request_scan(); }

    if (clear_row < LCD_HEIGHT) { // 正在翻页：先一段一段清屏
        lcd_fill_rect(0, clear_row, LCD_WIDTH, CLEAR_ROWS, LCD_BLACK);
        clear_row = (uint8_t)(clear_row + CLEAR_ROWS);
        if (clear_row >= LCD_HEIGHT) screen_is_blank();
        return;
    }

    if ((uint32_t)(now - last_tick_ms) >= TICK_MS) {
        last_tick_ms = now;
        scan_pending = true;
    }
    if (!scan_pending) return;

    // 每次调用只检查一个元素：画了东西就停在它上面，下次接着查它；没画就换下一个
    if (scan_index < MAX_BARS) {
        if (!service_bar(scan_index)) ++scan_index;
        return;
    }
    slot = (uint8_t)(scan_index - MAX_BARS);
    if (slot < MAX_SLOTS) {
        if (!service_slot(slot)) ++scan_index;
        return;
    }
    scan_pending = false; // 全部查完，等下一次事件或下一个 200 ms
    scan_index = 0;
}
