#include <avr/io.h>
#include "config.h"
#include "i2c.h"
#include "system_init.h"
#include "timebase.h"

#define I2C_LIMIT_MS 5U // 一次传输最多等这么久

static bool i2c_wait_step(uint8_t command, uint8_t expected,
                          uint32_t start, imu_error_t *error)
{
    uint8_t tw;
    if (time_has_elapsed(start, I2C_LIMIT_MS)) {
        *error = IO_TIMEOUT;
        return false;
    }
    BUS_CR = command;
    while (!(BUS_CR & (1 << TWINT))) {
        if (time_has_elapsed(start, I2C_LIMIT_MS)) {
            *error = IO_TIMEOUT;
            return false;
        }
    }
    tw = BUS_SR & 0xF8;
    if (tw == expected) return true;
    switch (tw) {
    case 0x20:
    case 0x48:
        *error = IO_ADDR_NACK;
        break;
    case 0x30:
        *error = IO_DATA_NACK;
        break;
    default:
        *error = IO_STATE;
        break;
    }
    return false;
}

static imu_error_t i2c_transfer(uint8_t address, const uint8_t *reg, uint8_t *data,
                                uint8_t count, bool write)
{
    imu_error_t error = IO_OK;
    uint32_t start = time_now_ms();
    uint8_t i;
    const uint8_t run = (1 << TWINT) | (1 << TWEN);
    if (!i2c_wait_step(run | (1 << TWSTA), 0x08, start, &error)) goto finish;
    BUS_DR = address << 1;
    if (!i2c_wait_step(run, 0x18, start, &error)) goto finish;
    if (reg) {
        BUS_DR = *reg;
        if (!i2c_wait_step(run, 0x28, start, &error)) goto finish;
    }
    if (write) {
        for (i = 0; i < count; ++i) {
            BUS_DR = data[i];
            if (!i2c_wait_step(run, 0x28, start, &error)) goto finish;
        }
    } else {
        if (!i2c_wait_step(run | (1 << TWSTA), 0x10, start, &error)) goto finish;
        BUS_DR = (address << 1) | 1U;
        if (!i2c_wait_step(run, 0x40, start, &error)) goto finish;
        for (i = 0; i < count; ++i) {
            bool last = i == count - 1U;
            if (!i2c_wait_step(run | (last ? 0 : (1 << TWEA)),
                               last ? 0x58 : 0x50, start, &error)) goto finish;
            data[i] = BUS_DR;
        }
    }
finish:
    BUS_CR = run | (1 << TWSTO);
    while (BUS_CR & (1 << TWSTO)) {
        if (time_has_elapsed(start, I2C_LIMIT_MS)) {
            if (error == IO_OK) error = IO_STOP_TIMEOUT;
            break;
        }
    }
    if (error != IO_OK) i2c_initialize(); // 出错后把控制器恢复到初始状态（system_init.c）
    return error;
}

imu_error_t i2c_transfer_registers(uint8_t address, uint8_t reg, uint8_t *data,
                                   uint8_t count, bool write)
{
    return i2c_transfer(address, &reg, data, count, write);
}

imu_error_t i2c_write_byte(uint8_t address, uint8_t value)
{
    return i2c_transfer(address, 0, &value, 1U, true);
}
