#include "imu_driver.h"

imu_error_t imu_read_register(uint8_t address, uint8_t reg, uint8_t *value)
{
    return i2c_transfer_registers(address, reg, value, 1U, false);
}

imu_error_t imu_write_register(uint8_t address, uint8_t reg, uint8_t value)
{
    return i2c_transfer_registers(address, reg, &value, 1U, true);
}

imu_error_t imu_write_verified(uint8_t address, uint8_t reg, uint8_t value)
{
    uint8_t got = 0;
    imu_error_t error = imu_write_register(address, reg, value);
    if (error == IO_OK) error = imu_read_register(address, reg, &got);
    if (error == IO_OK && got != value) error = IO_CONFIG;
    return error;
}

imu_error_t imu_fifo_reset(uint8_t address)
{
    imu_error_t error = imu_write_verified(address, LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_BYPASS);
    if (error != IO_OK) return error;
    return imu_write_verified(address, LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_STREAM);
}

imu_error_t imu_read_fifo_status(uint8_t address, uint16_t *words, bool *overrun)
{
    uint8_t s[2];
    imu_error_t error = i2c_transfer_registers(address, LSM6DSO_FIFO_STATUS1, s, 2U, false);
    if (error != IO_OK) return error;
    *words = (uint16_t)s[0] | ((uint16_t)(s[1] & LSM6DSO_FIFO_STATUS2_DIFF_HI) << 8);
    *overrun = (s[1] & (LSM6DSO_FIFO_STATUS2_OVR_LATCH | LSM6DSO_FIFO_STATUS2_OVR_IA)) != 0;
    return IO_OK;
}

imu_error_t imu_read_fifo_words(uint8_t address, uint8_t *data, uint8_t words)
{
    if (words == 0U || words > LSM6DSO_FIFO_BURST_WORDS) return IO_STATE;
    /* FIFO address wraps from 0x7E to 0x78 within the same transfer (ST AN5192). */
    return i2c_transfer_registers(address, LSM6DSO_FIFO_DATA_OUT_TAG, data,
                                  words * LSM6DSO_FIFO_WORD_BYTES, false);
}
