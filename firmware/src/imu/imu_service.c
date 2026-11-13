/* GaitSense：六轴轮询、完整帧发布、有间隔的配置重试，以及 S/#E/#C 日志行。 */
#include "imu_service.h"
#include "timebase.h"
#include "uart_log.h"
#include "lsm6dso.h"

#define IMU_RETRY_MS 1000U
#define IMU_WARMUP_MS 200U
#define IMU_STALE_MS 100U
/* 退避：从观察到数据就绪的时刻(last_ready_ms，即读完STATUS时)起算，
 * 这段时间内不轮询STATUS。不丢样的条件是：退避 + 一次STATUS读(约0.4 ms)
 * + 退避结束时主循环里其他任务的阻塞 < 实际采样周期(104 Hz，约9.6 ms)；
 * 否则每个周期都读晚一点，最终周期性丢样。8 ms 时余量约1.2 ms；
 * 要加大余量应调小退避（代价是多几次STATUS轮询），不能调大。 */
#define IMU_DATA_HOLDOFF_MS 8U

static uint32_t last_retry_ms, configured_at_ms, last_ready_ms;
static uint32_t sequence;
static bool sensor_running;

static int16_t decode_axis(const uint8_t *bytes)
{
    return (int16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static bool publish_frame(imu_frame_t *frame, uint32_t observed, uint32_t done,
                          imu_error_t error, const uint8_t *raw)
{
    uint8_t axis;
    *frame = (imu_frame_t){0};
    frame->seq = ++sequence; /* 包括错误事件；序号不依赖日志是否发送成功。 */
    frame->t_poll_ms = observed;
    frame->t_done_ms = done;
    frame->io_error = error;
    frame->raw_valid = raw != 0;
    if (raw) {
        for (axis = 0; axis < 3U; ++axis) {
            /* 芯片寄存器顺序 GXYZ、AXYZ；对外数组均为 XYZ。 */
            frame->gyro_raw[axis] = decode_axis(raw + axis * 2U);
            frame->accel_raw[axis] = decode_axis(raw + 6U + axis * 2U);
        }
    }
    return true;
}

void log_raw_sample(const imu_frame_t *frame)
{
    uint8_t i;
    log_begin_line(); LOG_TEXT("S,"); log_uint32(frame->seq);
    log_character(','); log_uint32(frame->t_poll_ms);
    log_character(','); log_uint32(frame->t_done_ms);
    for (i = 0; i < 6U; ++i) {
        log_character(',');
        if (frame->raw_valid)
            log_int32(i < 3U ? frame->accel_raw[i] : frame->gyro_raw[i - 3U]);
    }
    log_character(','); log_character(frame->raw_valid ? '1' : '0');
    log_send_line(); /* 队列丢行不改变服务帧及其序号。 */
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
    default: LOG_TEXT("STATE"); break;
    }
    log_send_line();
}

/* 每次配置成功后输出：量程/速率说明和 S 行的列名。 */
static void log_imu_configuration(void)
{
    log_begin_line(); LOG_TEXT("#C,ODR=104,A=4g,G=500dps,warmup_ms="); log_uint32(IMU_WARMUP_MS);
    log_send_line();
    log_begin_line(); LOG_TEXT("#type,seq,t_poll_ms,t_done_ms,ax,ay,az,gx,gy,gz,valid");
    log_send_line();
}

void imu_initialize(void)
{
    last_retry_ms = time_now_ms() - (uint32_t)IMU_RETRY_MS;
}

bool imu_service(imu_frame_t *frame)
{
    uint8_t status = 0, raw[12];
    uint32_t observed_ms, done_ms;
    imu_error_t error;

    if (!sensor_running) {
        if (!time_has_elapsed(last_retry_ms, IMU_RETRY_MS)) return false;
        error = imu_configure();
        last_retry_ms = time_now_ms();
        if (error != IO_OK)
            return publish_frame(frame, last_retry_ms, last_retry_ms, error, 0);
        configured_at_ms = time_now_ms();
        last_ready_ms = configured_at_ms;
        sensor_running = true;
        log_imu_configuration();
    }

    if (!time_has_elapsed(last_ready_ms, IMU_DATA_HOLDOFF_MS)) return false;
    error = imu_read_status(&status);
    observed_ms = time_now_ms();
    if (error == IO_OK && (status & 0x03U) != 0x03U) {
        if (!time_has_elapsed(configured_at_ms, IMU_WARMUP_MS) ||
            !time_has_elapsed(last_ready_ms, IMU_STALE_MS)) return false;
        error = IO_STALE;
    } else if (error == IO_OK) {
        error = imu_read_raw_axes(raw);
    }
    done_ms = time_now_ms();
    if (error != IO_OK) {
        sensor_running = false;
        last_retry_ms = done_ms;
        /* 任一步失败都丢弃整帧，不解码部分读到的轴数据。 */
        return publish_frame(frame, observed_ms, done_ms, error, 0);
    }
    last_ready_ms = observed_ms;
    if (!time_has_elapsed(configured_at_ms, IMU_WARMUP_MS)) return false;
    return publish_frame(frame, observed_ms, done_ms, error, raw);
}
