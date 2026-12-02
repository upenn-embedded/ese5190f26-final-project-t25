#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "imu_service.h"
#include "lsm6dso.h"
#include "timebase.h"
#include "uart_log.h"

typedef struct {
    uint8_t address, word_count, word_position, last_burst_words;
    bool present, overrun;
    uint8_t registers[256];
    uint8_t fifo[8][LSM6DSO_FIFO_WORD_BYTES];
} mock_imu_t;

static mock_imu_t devices[2] = {
    {.address = 0x6B, .present = true},
    {.address = 0x6B, .present = true}
};
static uint8_t selected = 255U;
static bool route_written;
static uint32_t now;
static char line[160];
static unsigned length;

uint32_t time_now_ms(void) { return now; }
bool time_has_elapsed(uint32_t start, uint16_t duration) { return now - start >= duration; }
void twi_recover_bus_if_needed(void) {}

imu_error_t twi_write_byte(uint8_t address, uint8_t value)
{
    assert(address == 0x70 && (value == 1U || value == 2U));
    selected = value - 1U;
    route_written = true;
    return IO_OK;
}

imu_error_t twi_transfer_registers(uint8_t address, uint8_t reg, uint8_t *data,
                                   uint8_t count, bool write)
{
    assert(route_written && selected < 2U);
    mock_imu_t *device = &devices[selected];
    if (!device->present || address != device->address) return IO_ADDR_NACK;

    if (!write && reg == LSM6DSO_WHO_AM_I) {
        assert(count == 1U);
        *data = LSM6DSO_WHO_AM_I_VALUE;
    } else if (!write && reg == LSM6DSO_FIFO_STATUS1) {
        assert(count == 2U);
        data[0] = device->word_count - device->word_position;
        data[1] = device->overrun ? 0x40U : 0U;
    } else if (!write && reg == LSM6DSO_FIFO_DATA_OUT_TAG) {
        uint8_t words = count / LSM6DSO_FIFO_WORD_BYTES;
        assert(count % LSM6DSO_FIFO_WORD_BYTES == 0U && words <= LSM6DSO_FIFO_BURST_WORDS);
        assert(device->word_position + words <= device->word_count);
        memcpy(data, device->fifo[device->word_position], count);
        device->word_position += words;
        device->last_burst_words = words;
    } else if (write) {
        assert(count == 1U);
        if (reg == LSM6DSO_FIFO_CTRL4 && *data == LSM6DSO_FIFO_MODE_BYPASS) {
            device->word_count = device->word_position = 0U;
            device->overrun = false;
        }
        device->registers[reg] = reg == LSM6DSO_CTRL3_C &&
                                *data == LSM6DSO_CTRL3_C_SW_RESET ? 0U : *data;
    } else {
        assert(count == 1U);
        *data = device->registers[reg];
    }
    return IO_OK;
}

void log_begin_line(void) { line[0] = '\0'; length = 0; }
void log_character(char c)
{
    assert(length + 1 < sizeof(line));
    line[length++] = c;
    line[length] = '\0';
}
void log_text_p(PGM_P value) { while (*value) log_character(*value++); }
void log_uint32(uint32_t value)
{
    char number[16];
    snprintf(number, sizeof(number), "%lu", (unsigned long)value);
    log_text_p(number);
}
void log_int16(int16_t value)
{
    char number[8];
    snprintf(number, sizeof(number), "%d", (int)value);
    log_text_p(number);
}
bool log_send_line(void) { return true; }
bool log_is_enabled(void) { return true; }
void log_uint16(uint16_t value) { log_uint32(value); }

static bool service(uint8_t channel, imu_frame_t *frame)
{
    route_written = false;
    bool published = channel == 0 ? imu_service(frame) : imu_service_secondary(frame);
    if (route_written) assert(selected == channel);
    return published;
}

static void append_word(uint8_t channel, uint8_t tag, uint8_t slot, uint8_t value)
{
    mock_imu_t *device = &devices[channel];
    if (device->word_position == device->word_count)
        device->word_position = device->word_count = 0U;
    assert(device->word_count < sizeof(device->fifo) / sizeof(device->fifo[0]));
    uint8_t *word = device->fifo[device->word_count++];
    word[0] = (uint8_t)((tag << 3) | (slot << 1));
    word[1] = value;
}

static void load_word(uint8_t channel, uint8_t tag, uint8_t value)
{
    append_word(channel, tag, 0U, value);
}

static void append_pair(uint8_t channel, uint8_t slot, uint8_t gyro, uint8_t accel)
{
    append_word(channel, LSM6DSO_FIFO_TAG_GYRO, slot, gyro);
    append_word(channel, LSM6DSO_FIFO_TAG_ACCEL, slot, accel);
}

int main(void)
{
    imu_frame_t frame;
    imu_initialize();
    assert(!service(0, &frame) && route_written);
    assert(!service(1, &frame) && route_written);
    assert(devices[0].registers[LSM6DSO_FIFO_CTRL4] == LSM6DSO_FIFO_MODE_STREAM);
    assert(devices[1].registers[LSM6DSO_FIFO_CTRL4] == LSM6DSO_FIFO_MODE_STREAM);
    now = 210;

    /* Interleave incomplete FIFO pairs, with both devices at the same address. */
    load_word(0, LSM6DSO_FIFO_TAG_GYRO, 11);
    load_word(1, LSM6DSO_FIFO_TAG_GYRO, 22);
    assert(!service(0, &frame) && !service(1, &frame));
    load_word(0, LSM6DSO_FIFO_TAG_ACCEL, 33);
    load_word(1, LSM6DSO_FIFO_TAG_ACCEL, 44);
    now += 2;
    assert(service(0, &frame) && frame.seq == 1 && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 11 && frame.accel_raw[0] == 33);
    log_raw_sample(&frame);
    assert(strncmp(line, "S,1,", 4) == 0);
    assert(service(1, &frame) && frame.seq == 1 && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 22 && frame.accel_raw[0] == 44);
    log_secondary_imu_sample(&frame);
    assert(strncmp(line, "S1,1,", 5) == 0);

    /* Disconnect port 1, then reconnect it at the alternate valid address. */
    now += 10;
    devices[1].present = false;
    assert(service(1, &frame) && frame.seq == 2 && frame.io_error == IO_ADDR_NACK);
    log_secondary_imu_error(frame.io_error);
    assert(strcmp(line, "#E1,ADDR_NACK") == 0);
    assert(!service(1, &frame) && !route_written);
    load_word(0, LSM6DSO_FIFO_TAG_GYRO, 55);
    assert(!service(0, &frame));
    load_word(0, LSM6DSO_FIFO_TAG_ACCEL, 66);
    now += 2;
    assert(service(0, &frame) && frame.seq == 2 && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 55 && frame.accel_raw[0] == 66);

    now += 1000;
    devices[1].present = true;
    devices[1].address = 0x6A;
    assert(!service(1, &frame) && route_written);
    now += 210;
    load_word(1, LSM6DSO_FIFO_TAG_GYRO, 77);
    assert(!service(1, &frame));
    load_word(1, LSM6DSO_FIFO_TAG_ACCEL, 88);
    now += 2;
    assert(service(1, &frame) && frame.seq == 3 && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 77 && frame.accel_raw[0] == 88);

    /* The second channel can run while the first channel has both cache and backlog. */
    now += 100;
    append_pair(0, 0, 10, 11);
    append_pair(0, 1, 20, 21);
    append_pair(0, 2, 30, 31);
    append_pair(1, 1, 52, 53);
    assert(service(0, &frame) && frame.io_error == IO_OK && frame.gyro_raw[0] == 10);
    assert(devices[0].last_burst_words == 4 && devices[0].word_position == 4);
    assert(service(1, &frame) && frame.io_error == IO_OK && frame.gyro_raw[0] == 52);
    devices[0].overrun = true;
    assert(service(0, &frame) && !route_written && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 20 && frame.accel_raw[0] == 21);
    assert(service(0, &frame) && route_written && frame.io_error == IO_FIFO_OVR);
    assert(!devices[0].overrun && devices[0].word_count == 0);

    /* A tag discontinuity preserves the rest of an already-read batch. */
    now += 2;
    append_word(0, LSM6DSO_FIFO_TAG_GYRO, 0, 60);
    append_pair(0, 1, 70, 71);
    append_word(0, LSM6DSO_FIFO_TAG_GYRO, 2, 80);
    assert(service(0, &frame) && frame.io_error == IO_FIFO_SYNC);
    assert(service(0, &frame) && !route_written && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 70 && frame.accel_raw[0] == 71);
    assert(!service(0, &frame) && !route_written);
    now += 8;
    append_word(0, LSM6DSO_FIFO_TAG_ACCEL, 2, 81);
    assert(service(0, &frame) && frame.io_error == IO_OK);
    assert(frame.gyro_raw[0] == 80 && frame.accel_raw[0] == 81);
    puts("PASS");
    return 0;
}
