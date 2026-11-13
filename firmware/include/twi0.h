#ifndef GAITSENSE_TWI0_H
#define GAITSENSE_TWI0_H

#include <stdint.h>
#include <stdbool.h>

/* 通信/配置错误码，IO_OK 表示成功。IO_BAD_ID 起由 lsm6dso/imu_service 使用。 */
typedef enum {
    IO_OK, IO_ADDR_NACK, IO_DATA_NACK, IO_TIMEOUT, IO_STATE, IO_STOP_TIMEOUT,
    IO_BAD_ID, IO_RESET_TIMEOUT, IO_CONFIG, IO_STALE
} imu_error_t;

void twi0_initialize(void);
/* SDA/SCL 未同时为高时尝试恢复并输出一行 #R；只在初始化/重试时调用。 */
void twi0_recover_bus_if_needed(void);
/* 对 IMU_ADDR 的寄存器事务；失败时调用方丢弃全部数据。 */
imu_error_t twi0_transfer_registers(uint8_t reg, uint8_t *data, uint8_t count, bool write);

#endif
