#include <avr/io.h>
#include <util/delay.h>
#include "twi.h"
#include "timebase.h"
#include "uart_log.h"

#ifndef IMU_TWI_BUS
#define IMU_TWI_BUS 1
#endif
#if IMU_TWI_BUS == 0
#define BUS_CR TWCR0
#define BUS_BR TWBR0
#define BUS_SR TWSR0
#define BUS_DR TWDR0
#define BUS_PORT PORTC
#define BUS_DDR DDRC
#define BUS_PIN PINC
#define BUS_SDA PC4
#define BUS_SCL PC5
#define BUS_PRR PRR0
#define BUS_PRTWI PRTWI0
#elif IMU_TWI_BUS == 1
#define BUS_CR TWCR1
#define BUS_BR TWBR1
#define BUS_SR TWSR1
#define BUS_DR TWDR1
#define BUS_PORT PORTE
#define BUS_DDR DDRE
#define BUS_PIN PINE
#define BUS_SDA PE0
#define BUS_SCL PE1
#define BUS_PRR PRR1
#define BUS_PRTWI PRTWI1
#else
#error "IMU_TWI_BUS must be 0 or 1"
#endif
#define BUS_PINS ((1 << BUS_SDA) | (1 << BUS_SCL))

#define TWI_LIMIT_MS 5U

void twi_initialize(void)
{
    BUS_PRR &= (uint8_t)~(1 << BUS_PRTWI);
    BUS_CR = 0;
    BUS_PORT &= (uint8_t)~BUS_PINS; /* No pull-ups to the MCU's 5 V rail. */
    BUS_DDR &= (uint8_t)~BUS_PINS;
    BUS_SR = 0;
    BUS_BR = 72U; /* 100 kHz at the configured 16 MHz */
    BUS_CR = (1 << TWEN);
}

static bool twi_wait_scl_released(void)
{
    uint8_t tries;
    for (tries = 0; tries < 100U; ++tries) {
        if (BUS_PIN & (1 << BUS_SCL)) return true;
        _delay_us(10);
    }
    return (BUS_PIN & (1 << BUS_SCL)) != 0;
}

void twi_recover_bus_if_needed(void)
{
    uint8_t before = BUS_PIN & BUS_PINS, after, pulses = 0;
    bool stop_ready = false;
    if (before == BUS_PINS) return;
    BUS_CR = 0;
    BUS_PORT &= (uint8_t)~BUS_PINS;
    BUS_DDR &= (uint8_t)~BUS_PINS;
    _delay_us(5);
    if (!twi_wait_scl_released()) goto release;
    if (!(BUS_PIN & (1 << BUS_SDA))) {
        for (pulses = 0; pulses < 9U; ++pulses) {
            BUS_DDR |= (1 << BUS_SCL);
            _delay_us(5);
            BUS_DDR &= (uint8_t)~(1 << BUS_SCL);
            if (!twi_wait_scl_released()) goto release;
            _delay_us(5);
        }
    }
    /* SDA rising while SCL is high creates STOP. Never drive either high. */
    BUS_DDR |= (1 << BUS_SCL);
    _delay_us(5);
    BUS_DDR |= (1 << BUS_SDA);
    _delay_us(5);
    BUS_DDR &= (uint8_t)~(1 << BUS_SCL);
    if (!twi_wait_scl_released()) goto release;
    _delay_us(5);
    stop_ready = true;
release:
    BUS_DDR &= (uint8_t)~BUS_PINS;
    _delay_us(5);
    after = BUS_PIN & BUS_PINS;
    twi_initialize();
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
    BUS_CR = command;
    while (!(BUS_CR & (1 << TWINT))) {
        if (time_has_elapsed(start, TWI_LIMIT_MS)) {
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

static imu_error_t twi_transfer(uint8_t address, const uint8_t *reg, uint8_t *data,
                                uint8_t count, bool write)
{
    imu_error_t error = IO_OK;
    uint32_t start = time_now_ms();
    uint8_t i;
    const uint8_t run = (1 << TWINT) | (1 << TWEN);
    if (!twi_wait_step(run | (1 << TWSTA), 0x08, start, &error)) goto finish;
    BUS_DR = address << 1;
    if (!twi_wait_step(run, 0x18, start, &error)) goto finish;
    if (reg) {
        BUS_DR = *reg;
        if (!twi_wait_step(run, 0x28, start, &error)) goto finish;
    }
    if (write) {
        for (i = 0; i < count; ++i) {
            BUS_DR = data[i];
            if (!twi_wait_step(run, 0x28, start, &error)) goto finish;
        }
    } else {
        if (!twi_wait_step(run | (1 << TWSTA), 0x10, start, &error)) goto finish;
        BUS_DR = (address << 1) | 1U;
        if (!twi_wait_step(run, 0x40, start, &error)) goto finish;
        for (i = 0; i < count; ++i) {
            bool last = i == count - 1U;
            if (!twi_wait_step(run | (last ? 0 : (1 << TWEA)),
                               last ? 0x58 : 0x50, start, &error)) goto finish;
            data[i] = BUS_DR;
        }
    }
finish:
    BUS_CR = run | (1 << TWSTO);
    while (BUS_CR & (1 << TWSTO)) {
        if (time_has_elapsed(start, TWI_LIMIT_MS)) {
            if (error == IO_OK) error = IO_STOP_TIMEOUT;
            break;
        }
    }
    if (error != IO_OK) twi_initialize();
    return error;
}

imu_error_t twi_transfer_registers(uint8_t address, uint8_t reg, uint8_t *data,
                                   uint8_t count, bool write)
{
    return twi_transfer(address, &reg, data, count, write);
}

/* The PCA9546A takes one control byte and switches channels at STOP. */
imu_error_t twi_write_byte(uint8_t address, uint8_t value)
{
    return twi_transfer(address, 0, &value, 1U, true);
}
