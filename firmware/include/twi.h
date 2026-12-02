#ifndef GAITSENSE_TWI_H
#define GAITSENSE_TWI_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    IO_OK, IO_ADDR_NACK, IO_DATA_NACK, IO_TIMEOUT, IO_STATE, IO_STOP_TIMEOUT,
    IO_BAD_ID, IO_RESET_TIMEOUT, IO_CONFIG, IO_STALE, IO_FIFO_OVR, IO_FIFO_SYNC
} imu_error_t;

void twi_initialize(void);
void twi_recover_bus_if_needed(void);
imu_error_t twi_transfer_registers(uint8_t address, uint8_t reg, uint8_t *data,
                                   uint8_t count, bool write);
imu_error_t twi_write_byte(uint8_t address, uint8_t value);
#endif
