#include <string.h>
#include <avr/pgmspace.h>
#include "ui.h"
#include "lcd.h"
#include "timebase.h"
#include "gait_detect.h"
#include "calibration.h"
#include "app_control.h"
#include "motor.h"
#include "recorder.h"

/*
 画面由两种元素组成，位置都写在下面的表里：
   文字槽  固定位置、固定长度的一行字，内容由 slot_text() 现算
   色条    一条矩形，分左右两段颜色，用来画分隔线、相位色带、比例条和进度条
 六页：Live、Stats、Sensor（IMU）、FSR（压力）、Pacing（振动节拍）、Record（录到 SD 卡）。
 V7 去掉了串口，所以没有 Mode（离线/电脑）页，也不再输出 #C、#U 这些日志行。

 刷新的办法是“对比着画”：屏幕上每个文字槽现在显示的字符记在 shadow[] 里，
 ui_service() 轮流检查每个元素，发现和应该显示的内容不一样，就只画那一个字符
 （或那一段色条）然后返回，剩下的留给下一轮主循环。没有变化的东西一个像素都不发。
 */

enum { PAGE_LIVE, PAGE_STATS, PAGE_SENSOR, PAGE_FSR, PAGE_PACING, PAGE_RECORD, PAGE_COUNT };
/* V6（2026-12-02）：接两个 IMU 时，Live、Stats、Sensor 三页把两只脚并排画在同一页，
 * 左半屏是左脚（通道 0），右半屏是右脚（通道 1），不再有 Live 1 / Stats 1 / Sensor 1。 */
/* V6（2026-12-03）：版面比页面多一个，就是压力热力图。它不是单独的一页：
 * 在 FSR 页长按 B，在“数字”和“热力图”两个版面之间来回切换。 */
enum { LAYOUT_FSR_MAP = PAGE_COUNT, LAYOUT_COUNT };
enum { IMU_WAITING, IMU_RUNNING, IMU_FAILED };

#define MAX_BARS        4U
#define MAX_SLOTS       20U
#define SLOT_MAX_LENGTH 22U
#define SHADOW_SIZE     152U // 一页所有文字槽的长度之和不能超过它（双 IMU 的 Sensor 页用 146）
#define CLEAR_ROWS      4U   // 翻页清屏一次清 4 行 = 640 像素
#define TICK_MS         200U // 没有事件时，每 200 ms 检查一遍（时间、实时数值）
#define RATE_WINDOW_MS  1000U

typedef struct { uint8_t x, y, scale, length; } slot_t;
typedef struct { uint8_t x, y, width, height; } bar_t;

// 文字槽 0..2 是所有页面共用的状态栏。length 为 0 表示这一格没用到。
static const slot_t slots[LAYOUT_COUNT][MAX_SLOTS] PROGMEM = {
#ifdef IMU_PCA9546A
    { // Live：左右两列，槽 3 起左右交替（奇数号左脚，偶数号右脚）
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 16, 2, 6}, {84, 16, 2, 6},     // 3  4   Stance / Swing
        {4, 42, 1, 9}, {84, 42, 1, 9},     // 5  6   "L strides" "R strides"
        {4, 52, 3, 4}, {84, 52, 3, 4},     // 7  8   步数
        {4, 80, 1, 9}, {84, 80, 1, 9},     // 9  10  "Steps/min"
        {4, 90, 2, 3}, {84, 90, 2, 3},     // 11 12  步频
        {4, 114, 1, 10}, {84, 114, 1, 10}, // 13 14  上一个周期和支撑期占比
    },
    { // Stats：一行一项，三格依次是名称、左脚、右脚
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {50, 16, 1, 8}, {110, 16, 1, 8},                 // 3  4   列标题
        {4, 34, 1, 7}, {50, 30, 2, 4}, {110, 30, 2, 4},  // 5..7   Strides
        {4, 54, 1, 7}, {50, 50, 2, 4}, {110, 50, 2, 4},  // 8..10  Cycles
        {4, 74, 1, 7}, {50, 70, 2, 4}, {110, 70, 2, 4},  // 11..13 Mean s
        {4, 94, 1, 7}, {50, 90, 2, 4}, {110, 90, 2, 4},  // 14..16 Stance%
        {4, 114, 1, 7}, {50, 110, 2, 4}, {110, 110, 2, 4}, // 17..19 Missed
    },
    { // Sensor：槽 4 起左右交替（偶数号左脚，奇数号右脚）
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 16, 1, 22},                    // 3      提示
        {4, 27, 2, 6}, {84, 27, 2, 6},     // 4  5   校准状态
        {4, 55, 1, 12}, {84, 55, 1, 12},   // 6  7   零偏 / 失败原因
        {4, 70, 1, 11}, {84, 70, 1, 11},   // 8  9   采样率和错误计数
        {4, 84, 1, 6}, {84, 84, 1, 6},     // 10 11  "gz dps"
        {4, 93, 2, 5}, {84, 93, 2, 5},     // 12 13  gz 数值
        {4, 114, 1, 10}, {84, 114, 1, 10}, // 14 15  ay 数值
    },
#else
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
#endif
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
    { // Pacing: target cadence; actual measured cadence remains on Live.
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 19, 2, 9}, {116, 24, 1, 7},
        {4, 40, 3, 3}, {64, 54, 1, 9},
        {4, 76, 1, 22}, {4, 94, 1, 22}, {4, 111, 1, 22},
    },
    { // Record：录到 SD 卡
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {4, 19, 2, 9}, {116, 24, 1, 7},    // 3  "Record"   4  状态
        {4, 40, 3, 5}, {106, 54, 1, 6},    // 5  时长       6  第几次录制
        {4, 76, 1, 22}, {4, 94, 1, 22}, {4, 111, 1, 22}, // 7  写了多少  8  提示或错误  9  按键说明
    },
    { // FSR 热力图：两个脚印由 draw_map_row() 画，这里只有脚印上下的文字
        {2, 2, 1, 7}, {50, 2, 1, 7}, {98, 2, 1, 10},
        {22, 15, 1, 6}, {102, 15, 1, 6},   // 3  左脚着地/离地  4  右脚
        {14, 118, 1, 22},                  // 5  左右脚压力比例，或记零点的提示
    },
};

// width 为 0 表示这一条没用到。每条的面积都不超过 LCD_CHUNK_PIXELS。
static const bar_t bars[LAYOUT_COUNT][MAX_BARS] PROGMEM = {
#ifdef IMU_PCA9546A
    // 双 IMU：色条 1 属于左脚，色条 2 属于右脚，色条 3 是中间的竖线
    { {0, 12, 160, 1}, {4, 35, 72, 3}, {84, 35, 72, 3}, {79, 14, 1, 114} },  // 线、左相位色带、右相位色带、竖线
    { {0, 12, 160, 1}, {0, 26, 160, 1} },                                    // 线、列标题下面的线
    { {0, 12, 160, 1}, {4, 46, 72, 4}, {84, 46, 72, 4}, {79, 26, 1, 102} },  // 线、左校准进度、右校准进度、竖线
#else
    { {0, 12, 160, 1}, {0, 45, 160, 3}, {0, 96, 160, 1}, {4, 114, 152, 4} }, // 线、相位色带、线、支撑/摆动比例
    { {0, 12, 160, 1} },
    { {0, 12, 160, 1}, {4, 47, 152, 4}, {0, 72, 160, 1} },                   // 线、校准进度、线
#endif
    { {0, 12, 160, 1}, {0, 110, 160, 1} },                                   // 线、线
    { {0, 12, 160, 1} },                                                     // Pacing
    { {0, 12, 160, 1} },                                                     // Record
    { {0, 12, 160, 1}, {4, 112, 152, 3} },                                   // FSR 热力图：线、左右脚压力比例
};

// ---- 界面状态 ----
static uint8_t page;
static bool fsr_map;              // FSR 页现在显示的是热力图（true）还是数字（false）
static uint8_t map_row;           // 热力图下一次该画哪一行：偶数是左脚的行，奇数是右脚的行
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

#ifndef IMU_PCA9546A
static uint8_t view_channel(void) { return 0U; } // 单 IMU：所有页面都看通道 0
#endif

// 现在用哪个版面：除了 FSR 页的热力图，版面号就是页面号
static uint8_t layout_page(void) { return page == PAGE_FSR && fsr_map ? (uint8_t)LAYOUT_FSR_MAP : page; }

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
        put_char(index == 0U ? 'L' : 'R'); // 通道 0 是左脚，通道 1 是右脚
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

#ifdef IMU_PCA9546A
// ======== 双 IMU：Live、Stats、Sensor 三页左右并排。foot 0 = 左脚 = 通道 0，foot 1 = 右脚 = 通道 1 ========
static void put_uint_right(uint16_t n, uint8_t width);

static uint16_t cap(uint16_t n, uint16_t limit) { return n > limit ? limit : n; }

// 右对齐的带符号数，占 width 格
static void put_int_right(int16_t value, uint8_t width)
{
    uint16_t magnitude = value < 0 ? (uint16_t)(0U - (uint16_t)value) : (uint16_t)value;
    uint16_t rest = magnitude;
    uint8_t digits = value < 0 ? 2U : 1U;
    while (rest >= 10U) { rest /= 10U; ++digits; }
    while (digits < width) { put_char(' '); ++digits; }
    if (value < 0) put_char('-');
    put_uint(magnitude);
}

static bool foot_ready(uint8_t foot)
{
    return calibration_state(foot) == GB_READY && imu_views[foot].imu_state == IMU_RUNNING;
}

static uint16_t live_text(uint8_t index)
{
    uint8_t foot = (uint8_t)((index - 3U) & 1U), row = (uint8_t)((index - 3U) >> 1);
    const imu_view_t *view = &imu_views[foot];
    switch (row) {
    case 0:
        if (!foot_ready(foot)) { PUT_TEXT("--"); return LCD_GREY; }
        if (view->seen_swing) { PUT_TEXT("Swing"); return LCD_BLUE; }
        PUT_TEXT("Stance");
        return LCD_GREEN;
    case 1: put_char(foot == 0U ? 'L' : 'R'); PUT_TEXT(" strides"); return LCD_GREY;
    case 2: put_uint_right(cap(view->strides, 9999U), 4); break;
    case 3: PUT_TEXT("Steps/min"); return LCD_GREY;
    case 4: // 一个周期是同一只脚的两次触地，等于走了两步
        if (view->cycles != 0U) put_uint(cap((uint16_t)(UINT32_C(120000) / view->last_cycle_ms), 999U));
        else PUT_TEXT("--");
        break;
    case 5:
        if (view->cycles == 0U) { PUT_TEXT("No cycle"); return LCD_GREY; }
        put_hundredths((int16_t)((view->last_cycle_ms + 5U) / 10U)); // 毫秒 -> 0.01 秒
        put_char('s');
        put_char(' ');
        put_uint_right(view->last_stance_percent, 3);
        put_char('%');
        break;
    default: break;
    }
    return LCD_WHITE;
}

static uint16_t stats_text(uint8_t index)
{
    uint8_t row, column;
    const imu_view_t *view;
    if (index == 3U) { PUT_TEXT("    Left"); return LCD_GREY; }
    if (index == 4U) { PUT_TEXT("   Right"); return LCD_GREY; }
    row = (uint8_t)((index - 5U) / 3U);
    column = (uint8_t)((index - 5U) % 3U);
    if (column == 0U) {
        if (row == 0U) PUT_TEXT("Strides");
        else if (row == 1U) PUT_TEXT("Cycles");
        else if (row == 2U) PUT_TEXT("Mean s");
        else if (row == 3U) PUT_TEXT("Stance%");
        else PUT_TEXT("Missed");
        return LCD_GREY;
    }
    view = &imu_views[column - 1U];
    switch (row) {
    case 0: put_uint_right(cap(view->strides, 9999U), 4); break;
    case 1: put_uint_right(cap(view->cycles, 9999U), 4); break;
    case 2:
        if (view->cycles == 0U) { PUT_TEXT("  --"); break; }
        put_hundredths((int16_t)((view->sum_cycle_ms / view->cycles + 5U) / 10U));
        break;
    case 3:
        if (view->cycles == 0U) { PUT_TEXT("  --"); break; }
        put_uint_right((uint16_t)((view->sum_stance_ms * 100U + view->sum_cycle_ms / 2U) / view->sum_cycle_ms), 4);
        break;
    default: put_uint_right(cap(view->missed, 9999U), 4); break;
    }
    return LCD_WHITE;
}

static uint16_t sensor_text(uint8_t index)
{
    uint8_t foot, row;
    const imu_view_t *view;
    gb_state_t calibration;
    gb_reason_t reason;
    if (index == 3U) {
        if (calibration_busy()) { PUT_TEXT("Keep both feet still"); return LCD_AMBER; }
        PUT_TEXT("B: calibrate both feet");
        return LCD_GREY;
    }
    foot = (uint8_t)(index & 1U);
    row = (uint8_t)((index - 4U) >> 1);
    view = &imu_views[foot];
    calibration = calibration_state(foot);
    switch (row) {
    case 0:
        if (calibration == GB_SETTLE) { PUT_TEXT("Settle"); return LCD_AMBER; }
        if (calibration == GB_COLLECT) { PUT_TEXT("Sample"); return LCD_AMBER; }
        if (calibration == GB_READY) { PUT_TEXT("Ready"); return LCD_GREEN; }
        if (calibration == GB_FAILED) { PUT_TEXT("Failed"); return LCD_RED; }
        PUT_TEXT("Idle");
        break;
    case 1:
        reason = calibration_reason(foot);
        if (calibration == GB_IDLE) PUT_TEXT("Not done");
        else if (calibration == GB_SETTLE || calibration == GB_COLLECT) PUT_TEXT("Keep still");
        else if (calibration == GB_READY) {
            PUT_TEXT("bias "); // 只显示 gz 的零偏：步态检测用的就是这一个轴
            put_hundredths(calibration_bias_centi_dps(foot, 2U));
        } else if (reason == GB_GYRO_MOTION) PUT_TEXT("Moved");
        else if (reason == GB_GAP) PUT_TEXT("Data gap");
        else if (reason == GB_IO) PUT_TEXT("IMU error");
        else PUT_TEXT("Aborted");
        return LCD_GREY;
    case 2:
        put_uint(cap(view->rate_hz, 999U));
        PUT_TEXT("Hz E:");
        put_uint(cap(view->imu_errors, 999U));
        return view->imu_errors != 0U ? LCD_AMBER : LCD_WHITE;
    case 3: PUT_TEXT("gz dps"); return LCD_GREY;
    case 4:
        if (view->imu_state == IMU_RUNNING) put_int_right((int16_t)((int32_t)view->live_gz * 35 / 1000), 5);
        else PUT_TEXT("   --");
        break; // 35 mdps/LSB -> dps
    case 5:
        PUT_TEXT("ay ");
        if (view->imu_state == IMU_RUNNING) {
            put_hundredths((int16_t)((int32_t)view->live_ay * 61 / 2500)); // 0.244 mg/LSB -> 0.01 g
            PUT_TEXT(" g");
        } else PUT_TEXT("--");
        break;
    default: break;
    }
    return LCD_WHITE;
}
#else
// ======== 单 IMU：一页只看一个传感器 ========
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
#endif

// 右对齐的数字，占 width 格：数字位数变化时别的位不用重画
static void put_uint_right(uint16_t n, uint8_t width)
{
    uint8_t digits = 1;
    uint16_t rest = n;
    while (rest >= 10U) { rest /= 10U; ++digits; }
    while (digits < width) { put_char(' '); ++digits; }
    put_uint(n);
}

// 记零点失败只有一种原因：有一个传感器在“脚离地”时读数就高于上限（受着力，或线没接好在乱飘）。
// 这里说出是哪一个，例如 "R heel high: B"（右脚脚跟偏高，按 B 重试）。
static void put_fsr_failure(void)
{
    uint8_t sensor = fsr_cal_failed_sensor();
    put_char(sensor < FSR_PER_FOOT ? 'L' : 'R');
    sensor %= FSR_PER_FOOT;
    if (sensor == 0U) PUT_TEXT(" heel");
    else if (sensor == 1U) PUT_TEXT(" med");
    else if (sensor == 2U) PUT_TEXT(" lat");
    else PUT_TEXT(" toe");
    PUT_TEXT(" high: B");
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
        if (ready) { PUT_TEXT("Ready, hold B:map"); return LCD_GREEN; }
        if (state == FSR_CAL_FAILED) { put_fsr_failure(); return LCD_RED; }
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

// 热力图版面的文字：槽 3、4 是两只脚着地/离地（和数字版面的槽 4、5 一样），槽 5 在最下面一行
static uint16_t fsr_map_text(uint8_t index)
{
    const fsr_data_t *fsr = app_fsr_data();
    fsr_cal_state_t state = fsr_cal_state();
    if (index < 5U) return fsr_text((uint8_t)(index + 1U));
    if (state == FSR_CAL_RUNNING) { PUT_TEXT("Zeroing..."); return LCD_AMBER; }
    if (state == FSR_CAL_FAILED) { put_fsr_failure(); return LCD_RED; }
    if (state != FSR_CAL_READY) { PUT_TEXT("Feet up, press B"); return LCD_GREY; }
    if (fsr->foot[FSR_LEFT].total == 0U && fsr->foot[FSR_RIGHT].total == 0U) { PUT_TEXT("Both feet up"); return LCD_GREY; }
    PUT_TEXT("L ");
    put_uint_right(fsr->left_pct, 3);
    PUT_TEXT("%          R "); // 中间空 10 格，左右两个数分别落在比例条的两端下面
    put_uint_right((uint16_t)(100U - fsr->left_pct), 3);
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
        PUT_TEXT("ON"); return LCD_GREEN; // V6：占空比固定 100%，不再有 "MUTED"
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

// 录制页：把数据录到 SD 卡（recorder.c）。长按 B 开始 / 停止。
static uint16_t record_text(uint8_t index)
{
    const recorder_status_t *rec = recorder_status();
    bool on = rec->state == RECORDER_RECORDING;
    uint32_t elapsed_ms;
    uint16_t seconds;
    switch (index) {
    case 3: PUT_TEXT("Record"); return LCD_WHITE;
    case 4:
        if (on) { PUT_TEXT("REC"); return LCD_RED; }
        if (rec->state == RECORDER_ERROR) { PUT_TEXT("ERROR"); return LCD_RED; }
        if (rec->state == RECORDER_CONFIRM) { PUT_TEXT("CONFIRM"); return LCD_AMBER; }
        PUT_TEXT("OFF");
        return LCD_GREY;
    case 5: // 录了多久；停止后显示上一次的时长
        if (!on && rec->session == 0U) { PUT_TEXT("--:--"); return LCD_GREY; }
        elapsed_ms = on ? last_service_ms - rec->started_ms : rec->duration_ms;
        seconds = elapsed_ms >= UINT32_C(5999000) ? 5999U : (uint16_t)(elapsed_ms / 1000U); // 最多显示 99:59
        put_two_digits((uint8_t)(seconds / 60U));
        put_char(':');
        put_two_digits((uint8_t)(seconds % 60U));
        return on ? LCD_WHITE : LCD_GREY;
    case 6: // 第几次录制
        if (rec->session != 0U) { PUT_TEXT("No."); put_uint(rec->session); }
        return LCD_GREY;
    case 7: // 写了多少、丢了多少。一个扇区是 0.5 KB
        if (rec->session == 0U) break;
        PUT_TEXT("Saved ");
        put_uint(rec->sectors >= UINT32_C(131070) ? 65535U : (uint16_t)(rec->sectors / 2U));
        PUT_TEXT("KB lost ");
        put_uint(rec->lost > 999U ? 999U : rec->lost); // 这一行最多 22 个字符，丢失数显示到 999 为止
        return rec->lost != 0U ? LCD_AMBER : LCD_WHITE;
    case 8:
        if (rec->state == RECORDER_ERROR) {
            if (rec->error == RECORDER_ERROR_NO_CARD) PUT_TEXT("No card found");
            else if (rec->error == RECORDER_ERROR_CARD_INIT) PUT_TEXT("Card did not start");
            else if (rec->error == RECORDER_ERROR_READ) PUT_TEXT("Card read failed");
            else if (rec->error == RECORDER_ERROR_WRITE) PUT_TEXT("Card write failed");
            else PUT_TEXT("Card is too slow");
            return LCD_RED;
        }
        if (rec->state == RECORDER_CONFIRM) { PUT_TEXT("Card holds other data"); return LCD_AMBER; }
        if (on) PUT_TEXT("Do not remove the card");
        else if (rec->session != 0U) PUT_TEXT("Stopped. Data is saved");
        return LCD_GREY;
    case 9:
        if (on) PUT_TEXT("Hold B: stop");
        else if (rec->state == RECORDER_CONFIRM) PUT_TEXT("Hold B: overwrite it");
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
    if (page == PAGE_RECORD) return record_text(index);
    if (layout_page() == LAYOUT_FSR_MAP) return fsr_map_text(index);
    return fsr_text(index);
}

// 热力图版面的色条 1 是左右脚压力比例：左白右灰；没记零点或两只脚都没受力时是一条暗线。
// 不是热力图版面就返回 false，交给下面各自的 bar_state()。
static bool map_bar_state(uint8_t index, uint8_t width, uint8_t *split, uint16_t *left, uint16_t *right)
{
    const fsr_data_t *fsr = app_fsr_data();
    if (layout_page() != LAYOUT_FSR_MAP) return false;
    if (index == 1U && fsr_cal_state() == FSR_CAL_READY
        && (fsr->foot[FSR_LEFT].total != 0U || fsr->foot[FSR_RIGHT].total != 0U)) {
        *split = (uint8_t)((uint16_t)width * fsr->left_pct / 100U);
        *left = LCD_WHITE;
        *right = LCD_GREY;
    }
    return true;
}

// ---- 每条色条该是什么样：左段宽度和两段的颜色。默认整条是一根分隔线 ----
#ifdef IMU_PCA9546A
static void bar_state(uint8_t index, uint8_t width, uint8_t *split, uint16_t *left, uint16_t *right)
{
    uint8_t foot = (uint8_t)(index - 1U); // 色条 1 是左脚的，色条 2 是右脚的
    *split = width;
    *left = LCD_LINE;
    *right = LCD_LINE;
    if (map_bar_state(index, width, split, left, right)) return;
    if (index != 1U && index != 2U) return;
    if (page == PAGE_LIVE) {
        *left = foot_ready(foot) ? (imu_views[foot].seen_swing ? LCD_BLUE : LCD_GREEN) : LCD_GREY;
    } else if (page == PAGE_SENSOR) {
        *split = (uint8_t)((uint32_t)width * calibration_progress_ms(foot, last_service_ms) / CALIBRATION_TOTAL_MS);
        *left = calibration_state(foot) == GB_READY ? LCD_GREEN : LCD_AMBER;
    }
}
#else
static void bar_state(uint8_t index, uint8_t width, uint8_t *split, uint16_t *left, uint16_t *right)
{
    const imu_view_t *view = &imu_views[view_channel()];
    *split = width;
    *left = LCD_LINE;
    *right = LCD_LINE;
    if (map_bar_state(index, width, split, left, right)) return;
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
#endif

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

/*
 ---- 压力热力图 ----
 每只脚只有 4 个传感器（脚跟、前掌内侧、前掌外侧、大脚趾），脚印里其余位置的颜色是估算的：
 每个传感器的读数以它为中心向四周按高斯曲线衰减，四个传感器的贡献相加，再查颜色表。
 所以只有那 4 个点是实测值，其余是为了好看和直观做的插值，不能当成真实的压力分布。

 脚印占 28 x 42 格，每格 2 x 2 像素。下面的表都是左脚的（脚尖朝上，外侧在左，大脚趾在右上）；
 右脚是左脚的镜像，画的时候把列号倒过来。
 画法和别的元素一样“每次只画一小块”：draw_map_row() 一次只算、只画一行（最多 26 格 = 104 像素）。
 */
#define MAP_COLS          28U
#define MAP_ROWS          42U
#define MAP_CELL          2U   // 一格的边长（像素）
#define MAP_X_LEFT        12U  // 左脚脚印的左上角
#define MAP_X_RIGHT       92U  // 右脚脚印的左上角
#define MAP_Y             25U
#define MAP_KERNEL_LENGTH 20U
#define MAP_FLOOR         12U  // 估算值低于它就当没受力，画成脚印的底色
#define MAP_FULL          560U // 估算值到这里颜色就到顶（最红）；要按传感器的实际读数范围调
#define MAP_LOAD_SHIFT    1U   // 读数先右移这么多位（除以 2）再画：读数现在是电导刻度，最大近 10000，
                               // 除以 2 后 1120 左右就到最红（相当于零点为 0 时 ADC 读到约 535）；想让重压才变红就加大它
#define MAP_SOLE          0x2987U

// 脚印轮廓：每一行里，脚印从第几格到第几格（含两端）
static const uint8_t map_span[MAP_ROWS][2] PROGMEM = {
    {17, 21}, {10, 23}, {8, 24}, {6, 24}, {5, 25}, {4, 25}, {3, 25},
    {2, 25}, {2, 25}, {2, 26}, {2, 26}, {1, 26}, {1, 26}, {2, 26},
    {2, 26}, {2, 26}, {2, 26}, {2, 26}, {3, 26}, {3, 25}, {4, 25},
    {4, 25}, {5, 24}, {5, 24}, {6, 23}, {6, 23}, {7, 22}, {7, 22},
    {8, 22}, {8, 22}, {8, 22}, {8, 22}, {8, 22}, {8, 22}, {9, 22},
    {9, 23}, {9, 23}, {9, 22}, {9, 22}, {10, 21}, {12, 20}, {13, 18},
};
// 四个传感器在脚印里的位置（列、行）和各自用哪条衰减曲线。顺序和 fsr_foot_t.load[] 一样：
// 脚跟、前掌内侧、前掌外侧、大脚趾。位置是估的，应该按鞋垫上传感器的实际位置调。
static const uint8_t map_sensor[FSR_PER_FOOT][3] PROGMEM = {
    {16, 34, 2}, {20, 15, 1}, {7, 16, 1}, {21, 5, 0},
};
// 衰减曲线：离传感器 d 格远的地方，读数还剩 kernel[d] / 256。三条曲线的宽度不同
static const uint8_t map_kernel[3][MAP_KERNEL_LENGTH] PROGMEM = {
    {255, 245, 217, 177, 133, 92, 59, 35, 19, 9, 4, 2, 1, 0, 0, 0, 0, 0, 0, 0},             // 大脚趾：窄
    {255, 250, 235, 213, 185, 155, 124, 96, 71, 50, 35, 23, 14, 9, 5, 3, 2, 1, 0, 0},       // 前掌
    {255, 252, 242, 227, 208, 185, 161, 136, 112, 90, 71, 54, 40, 29, 21, 14, 10, 6, 4, 3}, // 脚跟：宽
};
// 颜色表（RGB565）：从暗蓝经青、绿、黄、橙到红，共 32 级
static const uint16_t map_palette[32] PROGMEM = {
    0x1906U, 0x1928U, 0x196BU, 0x198EU, 0x19D1U, 0x1A33U, 0x1AB4U, 0x1336U,
    0x13B7U, 0x1439U, 0x1498U, 0x14D7U, 0x1D35U, 0x1D74U, 0x1DD2U, 0x2DF0U,
    0x460DU, 0x562BU, 0x6E68U, 0x7E67U, 0x9E86U, 0xB6A5U, 0xD6A5U, 0xEEA4U,
    0xEE04U, 0xED84U, 0xECE4U, 0xEC44U, 0xEB84U, 0xE2C4U, 0xE204U, 0xD964U,
};

// value 乘以“离传感器 a 和 b 相差的格数”对应的衰减系数。value 不超过 1023。
// 先除以 4 再乘，是为了让乘法落在 8 位 x 8 位里（单片机上一条指令），最后再除以 64，合起来是除以 256。
static uint16_t map_attenuate(uint16_t value, uint8_t table, uint8_t a, uint8_t b)
{
    uint8_t distance = a > b ? (uint8_t)(a - b) : (uint8_t)(b - a);
    if (distance >= MAP_KERNEL_LENGTH) return 0U;
    return (uint16_t)((uint16_t)(uint8_t)(value >> 2) * pgm_read_byte(&map_kernel[table][distance])) >> 6;
}

// 画热力图的一行，然后把 map_row 挪到下一行。左右脚交替着画，两只脚更新得一样快。
static void draw_map_row(void)
{
    const fsr_data_t *fsr = app_fsr_data();
    uint8_t foot = (uint8_t)(map_row & 1U), row = (uint8_t)(map_row >> 1);
    uint8_t first = pgm_read_byte(&map_span[row][0]), last = pgm_read_byte(&map_span[row][1]);
    uint8_t count = (uint8_t)(last - first + 1U), sensor, cell;
    uint8_t sensor_column[FSR_PER_FOOT], sensor_table[FSR_PER_FOOT];
    uint16_t in_row[FSR_PER_FOOT]; // 每个传感器的读数衰减到这一行还剩多少
    uint16_t colors[MAP_COLS];
    bool ready = fsr_cal_state() == FSR_CAL_READY;

    if (++map_row >= 2U * MAP_ROWS) map_row = 0;

    for (sensor = 0; sensor < FSR_PER_FOOT; ++sensor) {
        uint16_t load = ready ? (uint16_t)(fsr->foot[foot].load[sensor] >> MAP_LOAD_SHIFT) : 0U; // 没记零点时只画脚印
        sensor_column[sensor] = pgm_read_byte(&map_sensor[sensor][0]);
        sensor_table[sensor] = pgm_read_byte(&map_sensor[sensor][2]);
        in_row[sensor] = map_attenuate(load > 1023U ? 1023U : load, sensor_table[sensor],
                                       row, pgm_read_byte(&map_sensor[sensor][1]));
    }
    for (cell = 0; cell < count; ++cell) {
        uint16_t value = 0, color = MAP_SOLE;
        for (sensor = 0; sensor < FSR_PER_FOOT; ++sensor)
            if (in_row[sensor] != 0U)
                value = (uint16_t)(value + map_attenuate(in_row[sensor], sensor_table[sensor],
                                                         (uint8_t)(first + cell), sensor_column[sensor]));
        if (value >= MAP_FLOOR) // 0..559 映射到颜色表的 0..31：乘 57 再除以 1024，约等于除以 18
            copy_from_flash(&color, &map_palette[value >= MAP_FULL ? 31U : (uint8_t)((value * 57U) >> 10)], sizeof(color));
        colors[foot == FSR_LEFT ? cell : (uint8_t)(count - 1U - cell)] = color; // 右脚是镜像：倒着放
    }
    lcd_draw_cells((uint8_t)(foot == FSR_LEFT ? MAP_X_LEFT + first * MAP_CELL
                                              : MAP_X_RIGHT + (MAP_COLS - 1U - last) * MAP_CELL),
                   (uint8_t)(MAP_Y + row * MAP_CELL), colors, count, MAP_CELL);
}

// 屏幕已经全黑：把“屏幕上现在是什么”的记录也清空，然后安排把当前页画出来
static void screen_is_blank(void)
{
    uint8_t i, offset = 0;
    map_row = 0;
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

// 屏幕已经由 system_init.c 初始化并清黑
void ui_initialize(void)
{
    screen_is_blank();
    last_service_ms = time_now_ms();
    last_tick_ms = last_service_ms;
    rate_window_ms = last_service_ms;
}

void ui_button(button_event_t event, uint32_t now)
{
    motor_cue_status_t motor;
    uint8_t cadence;
    switch (event) {
    case BUTTON_A_SHORT:
        page = (uint8_t)((page + 1U) % PAGE_COUNT);
        clear_row = 0; // 从第 0 行开始分段清屏，清完再画新的一页
        break;
    case BUTTON_B_SHORT:
        if (page == PAGE_PACING) {
            motor_cue_get_status(&motor);
            cadence = pacing_cadence(&motor);
            (void)app_set_cadence(cadence >= MOTOR_CUE_MAX_SPM ? MOTOR_CUE_MIN_SPM
                                 : (uint8_t)(cadence + MOTOR_CUE_STEP_SPM));
        } else if (page == PAGE_SENSOR) {
            app_command('c', now); // 通道 0
#ifdef IMU_PCA9546A
            app_command('v', now); // 通道 1：按一次 B，两只脚一起校准
#endif
        } else if (page == PAGE_FSR) app_command('f', now);
        else if (page == PAGE_RECORD) recorder_dismiss(); // 取消“等确认”，或者清掉错误提示
        else running = !running;
        break;
    case BUTTON_B_LONG:
        if (page == PAGE_PACING) {
            motor_cue_get_status(&motor);
            app_command(motor.running ? 'm' : 's', now);
        } else if (page == PAGE_FSR) {
            if (fsr_cal_state() == FSR_CAL_RUNNING) app_fsr_abort(); // 正在记零点：长按还是中止
            else {                                                   // 否则在数字和热力图之间切换
                fsr_map = !fsr_map;
                clear_row = 0; // 版面换了：分段清屏，清完重画
            }
        }
        else if (page == PAGE_RECORD) {
            const recorder_status_t *rec = recorder_status();
            if (rec->state == RECORDER_RECORDING) recorder_stop(now);
            else recorder_start(now, rec->state == RECORDER_CONFIRM); // 第二次长按 = 确认覆盖卡上的数据
        }
        else if (page != PAGE_SENSOR) reset_session();
        else if (calibration_busy()) app_command('x', now); // 中止所有正在进行的校准
        break;
    default: // 长按 A 没有作用
        return;
    }
    request_scan();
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
    if (!scan_pending) {
        // 文字和色条都是最新的了。热力图不等事件：只要有空就一行一行地一直重画，压力变了颜色就跟着变
        if (layout_page() == LAYOUT_FSR_MAP) draw_map_row();
        return;
    }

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
