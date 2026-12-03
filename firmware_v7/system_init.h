#ifndef GAITSENSE_SYSTEM_INIT_H
#define GAITSENSE_SYSTEM_INIT_H

#include <stdint.h>
#include "i2c.h"
#include "sd_card.h"

/*
 所有配置和初始化都在 system_init.c 一个文件里：
   单片机：时钟、1 ms 定时器、I2C、电机 PWM、按钮引脚、ADC 和压力引脚、SPI 和屏幕引脚、SD 卡引脚
   外接器件：屏幕的上电命令序列、IMU 的寄存器配置、SD 卡的认卡流程
 别的 .c 文件只负责“用”，不再改这些设置。
 */

// main() 开头调用一次，按顺序把上面的东西全部初始化，返回时屏幕已清黑并点亮（约 0.9 s）。
void system_initialize(void);

// 配置 I2C 控制器。system_initialize() 会调用；i2c.c 在一次传输失败后也调用它，把控制器恢复到初始状态。
void i2c_initialize(void);

// 配置 IMU：软复位，104 Hz、加速度 ±8 g、陀螺 ±1000 dps，FIFO 连续模式。
// IMU 是可以中途插拔的，所以这个函数不在 system_initialize() 里，
// 而是由 imu_service.c 在每次（重新）连上 IMU 时调用。找到的器件地址写到 *address。
imu_error_t imu_configure(uint8_t *address);

// 认卡：把 SD 卡切到 SPI 模式，等它初始化完，弄清它按字节还是按扇区编址。
// 卡也是可以中途插拔的，所以由 recorder.c 在每次开始录制时调用。最多阻塞约 1 秒。
// 过程中 SPI 临时降到 250 kHz（卡的要求），返回前恢复成屏幕用的 8 MHz。
sd_error_t sd_card_configure(void);

#endif
