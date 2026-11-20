#include "lsm6dso.h"
#include "timebase.h"

#define LSM6DSO_RESET_LIMIT_MS 50U

static imu_error_t lsm6dso_read_register(uint8_t reg, uint8_t *value)
{
    return twi0_transfer_registers(reg, value, 1U, false);
}

static imu_error_t lsm6dso_write_register(uint8_t reg, uint8_t value)
{
    return twi0_transfer_registers(reg, &value, 1U, true);
}

static imu_error_t lsm6dso_write_verified(uint8_t reg, uint8_t value)
{
    uint8_t got = 0;
    imu_error_t error = lsm6dso_write_register(reg, value);
    if (error == IO_OK) error = lsm6dso_read_register(reg, &got);
    if (error == IO_OK && got != value) error = IO_CONFIG;
    return error;
}

imu_error_t imu_configure(void)
{
    uint8_t v;
    uint32_t reset_start;
    imu_error_t error;
    twi0_recover_bus_if_needed(); /* Only at initialization/retry, not every sample. */
    error = lsm6dso_read_register(LSM6DSO_WHO_AM_I, &v);
    if (error != IO_OK) return error;
    if (v != LSM6DSO_WHO_AM_I_VALUE) return IO_BAD_ID;
    error = lsm6dso_write_register(LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_SW_RESET);
    if (error != IO_OK) return error;
    reset_start = time_now_ms();
    do {
        error = lsm6dso_read_register(LSM6DSO_CTRL3_C, &v);
        if (error != IO_OK) return error;
        if (time_has_elapsed(reset_start, LSM6DSO_RESET_LIMIT_MS)) return IO_RESET_TIMEOUT;
    } while (v & LSM6DSO_CTRL3_C_SW_RESET);

    error = lsm6dso_read_register(LSM6DSO_CTRL9_XL, &v);
    if (error != IO_OK) return error;
    v |= LSM6DSO_CTRL9_XL_I3C_DISABLE;
    error = lsm6dso_write_verified(LSM6DSO_CTRL9_XL, v);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_VALUE);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(LSM6DSO_CTRL1_XL, LSM6DSO_CTRL1_XL_VALUE);
    if (error != IO_OK) return error;
    error = lsm6dso_write_verified(LSM6DSO_CTRL2_G, LSM6DSO_CTRL2_G_VALUE);
    if (error != IO_OK) return error;

    error = lsm6dso_write_verified(LSM6DSO_FIFO_CTRL3, LSM6DSO_FIFO_CTRL3_VALUE);
    if (error != IO_OK) return error;
    return imu_fifo_reset();
}

imu_error_t imu_fifo_reset(void)
{
    imu_error_t error = lsm6dso_write_verified(LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_BYPASS);
    if (error != IO_OK) return error;
    return lsm6dso_write_verified(LSM6DSO_FIFO_CTRL4, LSM6DSO_FIFO_MODE_STREAM);
}

imu_error_t imu_read_fifo_status(uint16_t *words, bool *overrun)
{
    uint8_t s[2];
    imu_error_t error = twi0_transfer_registers(LSM6DSO_FIFO_STATUS1, s, 2U, false);
    if (error != IO_OK) return error;
    *words = (uint16_t)s[0] | ((uint16_t)(s[1] & LSM6DSO_FIFO_STATUS2_DIFF_HI) << 8);
    *overrun = (s[1] & (LSM6DSO_FIFO_STATUS2_OVR_LATCH | LSM6DSO_FIFO_STATUS2_OVR_IA)) != 0;
    return IO_OK;
}

imu_error_t imu_read_fifo_word(uint8_t word[LSM6DSO_FIFO_WORD_BYTES])
{
    return twi0_transfer_registers(LSM6DSO_FIFO_DATA_OUT_TAG, word, LSM6DSO_FIFO_WORD_BYTES, false);
}
