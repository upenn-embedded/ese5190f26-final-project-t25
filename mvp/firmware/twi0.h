#ifndef GAITSENSE_TWI0_H
#define GAITSENSE_TWI0_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    IO_OK, IO_ADDR_NACK, IO_DATA_NACK, IO_TIMEOUT, IO_STATE, IO_STOP_TIMEOUT,
    IO_BAD_ID, IO_RESET_TIMEOUT, IO_CONFIG, IO_STALE, IO_FIFO_OVR, IO_FIFO_SYNC
} imu_error_t;

void twi0_initialize(void);
void twi0_recover_bus_if_needed(void);
imu_error_t twi0_transfer_registers(uint8_t reg, uint8_t *data, uint8_t count, bool write);
 // reg=起始寄存器地址；data/count=缓冲和字节数；write=true 写 / false 读
#endif
