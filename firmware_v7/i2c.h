#ifndef GAITSENSE_I2C_H
#define GAITSENSE_I2C_H

#include <stdint.h>
#include <stdbool.h>

/*
 I2C 主机读写，阻塞式，每次传输最多等 5 ms。总线上接的是 IMU（双 IMU 时前面还有一个多路开关）。
 控制器的配置在 system_init.c 的 i2c_initialize()。
 注意：这里没有“总线卡死后自动恢复”（V6 起为了省空间删掉了）。如果某个器件把 SDA 一直拉低，
 IMU 会一直报错，要断电重新上电才恢复。
 */

// 读写 IMU 时可能出现的错误。前六个来自 I2C 传输，后面的来自 IMU 驱动和 FIFO 处理。
typedef enum {
    IO_OK, IO_ADDR_NACK, IO_DATA_NACK, IO_TIMEOUT, IO_STATE, IO_STOP_TIMEOUT,
    IO_BAD_ID, IO_RESET_TIMEOUT, IO_CONFIG, IO_STALE, IO_FIFO_OVR, IO_FIFO_SYNC
} imu_error_t;

// 从寄存器 reg 开始连续读（write 为 false）或写（write 为 true）count 个字节
imu_error_t i2c_transfer_registers(uint8_t address, uint8_t reg, uint8_t *data,
                                   uint8_t count, bool write);
// 只写一个字节，不带寄存器地址。多路开关就是这样选通道的，在 STOP 时切换。
imu_error_t i2c_write_byte(uint8_t address, uint8_t value);

#endif
