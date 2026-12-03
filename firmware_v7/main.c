/*
 GaitSense V7 主程序：主循环和命令分发。没有串口，一切看屏幕、用两个按钮操作；数据可以录到 SD 卡。

 文件一览
   config.h          引脚分配、总线选择
   system_init.c     所有配置和初始化（单片机外设、屏幕上电序列、IMU 寄存器配置）
   main.c            主循环；把界面发来的命令分给各模块
   timebase.c        1 ms 计时中断
   buttons.c         按钮去抖、短按/长按
   i2c.c             I2C 读写
   imu_driver.c      IMU 寄存器和 FIFO 读写
   imu_service.c     轮询 IMU，把 FIFO 里的数据配成一帧一帧
   calibration.c     陀螺零偏校准（算法在 gyro_bias.h）
   gait_detect.c     用 IMU 数据检测步态
   adc.c             读一次 ADC
   fsr.c             压力传感器：记零点、换算、着地检测
   motor.c           振动电机和节拍
   lcd.c             屏幕画图（字库在 font5x7.h）
   sd_card.c         SD 卡按扇区读写
   recorder.c        把数据录到 SD 卡（格式见 recorder.h；电脑上用 read_sd_card.py 读）
   ui.c              六页界面和热力图
 */
#include <string.h>
#include "system_init.h"
#include "timebase.h"
#include "imu_service.h"
#include "calibration.h"
#include "gait_detect.h"
#include "fsr.h"
#include "motor.h"
#include "buttons.h"
#include "ui.h"
#include "recorder.h"
#include "app_control.h"

#if FSR_COUNT != 8 || IMU_TWI_BUS != 1
#error "This application requires eight FSRs and I2C bus 1 on PE0/PE1"
#endif
#if !defined(FSR_SWAP_LEFT_HEEL_TOE) || FSR_SWAP_LEFT_HEEL_TOE != 1
#error "This application expects left heel on ADC3 and toe on ADC0"
#endif

#define FSR_GAP_RESET_MS 40U /* a sampling pause this long breaks partial FSR gait cycles */

static fsr_data_t fsr;

// ---- 给界面用的接口（app_control.h）----

const fsr_data_t *app_fsr_data(void) { return &fsr; }
void app_fsr_abort(void) { if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort(); }

bool app_set_cadence(uint8_t steps_per_minute)
{
    if (calibration_busy() || fsr_cal_state() == FSR_CAL_RUNNING) return false;
    return motor_cue_set_cadence(steps_per_minute);
}

/* Commands from the screen (ui.c):
 *   'c' calibrate IMU 0, 'v' calibrate IMU 1, 'f' zero the pressure sensors, 'x' abort all of these,
 *   's' start the vibration cue, 'm' stop it. */
void app_command(uint8_t command, uint32_t now)
{
    if (command == 'c' || command == 'f'
#ifdef IMU_PCA9546A
        || command == 'v'
#endif
        || command == 'x') {
        motor_cue_stop();
        if (command == 'f') {
            memset(&fsr, 0, sizeof(fsr));
            fsr_cal_start();
        } else if (command == 'x') {
            for (uint8_t channel = 0; channel < IMU_CHANNEL_COUNT; ++channel) {
                gb_state_t state = calibration_state(channel);
                if (state == GB_SETTLE || state == GB_COLLECT) {
                    calibration_command(channel, 'x', now);
                    gait_reset(channel);
                }
            }
            if (fsr_cal_state() == FSR_CAL_RUNNING) fsr_cal_abort();
        } else {
            uint8_t channel = command == 'v' ? 1U : 0U;
            calibration_command(channel, 'c', now);
            gait_reset(channel);
        }
    } else if (command == 'm' || (!calibration_busy() && fsr_cal_state() != FSR_CAL_RUNNING)) {
        (void)motor_cue_command(command);
    }
}

// ---- 主循环 ----

// 取一个 IMU 的新数据（如果有），依次交给校准、步态检测和界面
static void service_imu(uint8_t channel, imu_frame_t *frame)
{
    bool continuous;
#ifdef IMU_PCA9546A
    bool have_frame = channel == 0U ? imu_service(frame) : imu_service_secondary(frame);
#else
    bool have_frame = imu_service(frame);
#endif
    if (!have_frame) return;
    recorder_on_frame(channel, frame);
    continuous = calibration_process_frame(channel, frame);
    if (!continuous || !frame->cal_valid) gait_reset(channel);
    if (frame->cal_valid) gait_process_frame(channel, frame);
    ui_on_frame(channel, frame);
}

int main(void)
{
    imu_frame_t frame;
    uint32_t now, next_fsr;
#ifdef IMU_PCA9546A
    uint8_t first_imu = 0U;
#endif
    system_initialize();
    next_fsr = time_now_ms();
    while (1) {
        now = time_now_ms();

        // 按钮
        button_event_t button = buttons_take_event();
        if (button != BUTTON_NONE) ui_button(button, now);

        // 压力传感器：每 FSR_PERIOD_MS 采一次
        if ((int32_t)(now - next_fsr) >= 0) {
            uint32_t missed = (now - next_fsr) / FSR_PERIOD_MS;
            next_fsr += (missed + 1U) * FSR_PERIOD_MS;
            /* A late sample is still a good sample. Contact detection counts consecutive readings
             * and stamps events with the reading's own time, so short slips only add jitter. Reset
             * the gait state only after a pause long enough to hide a contact change. */
            if (missed * FSR_PERIOD_MS >= FSR_GAP_RESET_MS) fsr_sample_gap(&fsr);
            fsr_update(now, &fsr);
            recorder_on_sample(now, &fsr);
        }

        // IMU
#ifdef IMU_PCA9546A
        /* Both IMUs get one turn per loop. Rotate priority for the bus. */
        service_imu(first_imu, &frame);
        first_imu ^= 1U;
        service_imu(first_imu, &frame);
#else
        service_imu(0U, &frame);
#endif
        calibration_service(time_now_ms());

        recorder_service(time_now_ms());

        // 屏幕：每圈最多画一小块
        ui_service(time_now_ms());
    }
}
