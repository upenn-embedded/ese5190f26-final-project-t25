#include <avr/io.h>
#include <util/delay.h>
#include "twi0.h"
#include "timebase.h"
#include "uart_log.h"

#define IMU_ADDR 0x6B  // LSM6DSO 7 位地址（SA0 脚接高时是 0x6B，接低是 0x6A）
#define BUS_PINS ((1 << PC4) | (1 << PC5)) // SDA 和 SCL 两个引脚的掩码
#define TWI_LIMIT_MS 5U  // 一次传输的总超时

void twi0_initialize(void)
{
    PRR0 &= (uint8_t)~(1 << PRTWI0);
    TWCR0 = 0;
    PORTC &= (uint8_t)~BUS_PINS; /* No pull-ups to the MCU's 5 V rail. */
    DDRC &= (uint8_t)~BUS_PINS;
    TWSR0 = 0;
    TWBR0 = 72U; /* 100 kHz at the configured 16 MHz */
    TWCR0 = (1 << TWEN);
}

static bool twi_wait_scl_released(void) // 等 SCL 变高，最多约 1 ms
{
    uint8_t tries;
    for (tries = 0; tries < 100U; ++tries) {
        if (PINC & (1 << PC5)) return true;
        _delay_us(10);
    }
    return (PINC & (1 << PC5)) != 0;
}

void twi0_recover_bus_if_needed(void)
{
    uint8_t before = PINC & BUS_PINS, after, pulses = 0;
    bool stop_ready = false;
    if (before == BUS_PINS) return;
    TWCR0 = 0;
    PORTC &= (uint8_t)~BUS_PINS;
    DDRC &= (uint8_t)~BUS_PINS;
    _delay_us(5);
    if (!twi_wait_scl_released()) goto release;
    if (!(PINC & (1 << PC4))) {
        for (pulses = 0; pulses < 9U; ++pulses) {
            DDRC |= (1 << PC5);
            _delay_us(5);
            DDRC &= (uint8_t)~(1 << PC5);
            if (!twi_wait_scl_released()) goto release;
            _delay_us(5);
        }
    }
    /* SDA rising while SCL is high creates STOP. Never drive either high. */
    DDRC |= (1 << PC5);
    _delay_us(5);
    DDRC |= (1 << PC4);
    _delay_us(5);
    DDRC &= (uint8_t)~(1 << PC5);
    if (!twi_wait_scl_released()) goto release;
    _delay_us(5);
    stop_ready = true;
release:
    DDRC &= (uint8_t)~BUS_PINS;
    _delay_us(5);
    after = PINC & BUS_PINS;
    twi0_initialize();
    log_begin_line(); LOG_TEXT("#R,bus_clear,before="); log_hex_byte(before);
    LOG_TEXT(",after="); log_hex_byte(after); LOG_TEXT(",pulses="); log_uint32(pulses);
    LOG_TEXT(",ok="); log_character(stop_ready && after == BUS_PINS ? '1' : '0');
    log_send_line();
}

static bool twi_wait_step(uint8_t command, uint8_t expected,
                          uint32_t start, imu_error_t *error)
{
    uint8_t tw;
    if (time_has_elapsed(start, TWI_LIMIT_MS)) {
        *error = IO_TIMEOUT;
        return false;
    }
    TWCR0 = command;
    while (!(TWCR0 & (1 << TWINT))) {
        if (time_has_elapsed(start, TWI_LIMIT_MS)) {
            *error = IO_TIMEOUT;
            return false;
        }
    }
    tw = TWSR0 & 0xF8;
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

imu_error_t twi0_transfer_registers(uint8_t reg, uint8_t *data, uint8_t count, bool write)
{
    imu_error_t error = IO_OK;
    uint32_t start = time_now_ms();
    uint8_t i;
    const uint8_t run = (1 << TWINT) | (1 << TWEN);
    if (!twi_wait_step(run | (1 << TWSTA), 0x08, start, &error)) goto finish;
    TWDR0 = IMU_ADDR << 1;
    if (!twi_wait_step(run, 0x18, start, &error)) goto finish;
    TWDR0 = reg;
    if (!twi_wait_step(run, 0x28, start, &error)) goto finish;
    if (write) {
        for (i = 0; i < count; ++i) {
            TWDR0 = data[i];
            if (!twi_wait_step(run, 0x28, start, &error)) goto finish;
        }
    } else {
        if (!twi_wait_step(run | (1 << TWSTA), 0x10, start, &error)) goto finish;
        TWDR0 = (IMU_ADDR << 1) | 1U;
        if (!twi_wait_step(run, 0x40, start, &error)) goto finish;
        for (i = 0; i < count; ++i) {
            bool last = i == count - 1U;
            if (!twi_wait_step(run | (last ? 0 : (1 << TWEA)),
                               last ? 0x58 : 0x50, start, &error)) goto finish;
            data[i] = TWDR0;
        }
    }
finish:
    TWCR0 = run | (1 << TWSTO);
    while (TWCR0 & (1 << TWSTO)) {
        if (time_has_elapsed(start, TWI_LIMIT_MS)) {
            if (error == IO_OK) error = IO_STOP_TIMEOUT;
            break;
        }
    }
    if (error != IO_OK) twi0_initialize();
    return error;
}
