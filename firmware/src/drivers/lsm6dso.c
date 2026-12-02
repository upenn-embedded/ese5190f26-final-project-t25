#include "lsm6dso.h"
#include "timebase.h"

#define LSM6DSO_RESET_LIMIT_MS 50U

static imu_error_t lsm6dso_read_register(uint8_t address, uint8_t reg, uint8_t *value)
{
    return twi_transfer_registers(address, reg, value, 1U, false);
}

static imu_error_t lsm6dso_write_register(uint8_t address, uint8_t reg, uint8_t value)
{
    return twi_transfer_registers(address, reg, &value, 1U, true);
}

static imu_error_t lsm6dso_write_verified(uint8_t address, uint8_t reg, uint8_t value)
{
    uint8_t got = 0;
    imu_error_t error = lsm6dso_write_register(address, reg, value);
    if (error == IO_OK) error = lsm6dso_read_register(address, reg, &got);
    if (error == IO_OK && got != value) error = IO_CONFIG;
    return error;
}

imu_error_t imu_configure(uint8_t *address)
{
    uint8_t addr = 0x6BU;
    uint8_t v;
    uint32_t reset_start;
    imu_error_t error = lsm6dso_read_register(addr, LSM6DSO_WHO_AM_I, &v);
#ifdef IMU_PCA9546A
    if (error == IO_ADDR_NACK) {
        addr = 0x6AU;
        error = lsm6dso_read_register(addr, LSM6DSO_WHO_AM_I, &v);
    }
#endif
    if (error != IO_OK) return error;
    if (v != LSM6DSO_WHO_AM_I_VALUE) return IO_BAD_ID;
    error = lsm6dso_write_register(addr, LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_SW_RESET);
    if (error != IO_OK) return error;
    reset_start = time_now_ms();
    do {
        error = lsm6dso_read_register(addr, LSM6DSO_CTRL3_C, &v);
        if (error != IO_OK) return error;
        if (time_has_elapsed(reset_start, LSM6DSO_RESET_LIMIT_MS)) return IO_RESET_TIMEOUT;
    } while (v & LSM6DSO_CTRL3_C_SW_RESET);

    error = lsm6dso_read_register(addr, LSM6DSO_CTRL9_XL, &v);
    if (error != IO_OK) return error;
    v |= LSM6DSO_CTRL9_XL_I3C_DISABLE;
    error = lsm6dso_write_verified(addr, LSM6DSO_CTRL9_XL, v);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(addr, LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_VALUE);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(addr, LSM6DSO_CTRL1_XL, LSM6DSO_CTRL1_XL_VALUE);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(addr, LSM6DSO_CTRL2_G, LSM6DSO_CTRL2_G_VALUE);
    if (error != IO_OK) return error;

    error = lsm6dso_write_verified(addr, LSM6DSO_FIFO_CTRL3, LSM6DSO_FIFO_CTRL3_VALUE);
    if (error != IO_OK) return error;
    *address = addr;
    return imu_fifo_reset(addr);
}

imu_error_t imu_fifo_reset(uint8_t address)
{
    imu_error_t error = lsm6dso_write_verified(address, LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_BYPASS);
    if (error != IO_OK) return error;
    return lsm6dso_write_verified(address, LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_STREAM);
}

imu_error_t imu_read_fifo_status(uint8_t address, uint16_t *words, bool *overrun)
{
    uint8_t s[2];
    imu_error_t error = twi_transfer_registers(address, LSM6DSO_FIFO_STATUS1, s, 2U, false);
    if (error != IO_OK) return error;
    *words = (uint16_t)s[0] | ((uint16_t)(s[1] & LSM6DSO_FIFO_STATUS2_DIFF_HI) << 8);
    *overrun = (s[1] & (LSM6DSO_FIFO_STATUS2_OVR_LATCH | LSM6DSO_FIFO_STATUS2_OVR_IA)) != 0;
    return IO_OK;
}

imu_error_t imu_read_fifo_words(uint8_t address, uint8_t *data, uint8_t words)
{
    if (words == 0U || words > LSM6DSO_FIFO_BURST_WORDS) return IO_STATE;
    /* FIFO address wraps from 0x7E to 0x78 within the same transfer (ST AN5192). */
    return twi_transfer_registers(address, LSM6DSO_FIFO_DATA_OUT_TAG, data,
                                  words * LSM6DSO_FIFO_WORD_BYTES, false);
}
