#include <avr/io.h>
#include "config.h"
#include "sd_card.h"
#include "timebase.h"

#define CMD_READ_SECTOR   17U
#define CMD_WRITE_SECTOR  24U
#define TOKEN_START_BLOCK 0xFEU // 一个数据块开头的标记字节
#define DATA_ACCEPTED     0x05U // 写入后卡的回复，低 5 位是这个值表示数据收下了
#define READ_TIMEOUT_MS   200U

static bool byte_addressing;

void sd_set_byte_addressing(bool enabled) { byte_addressing = enabled; }

uint8_t sd_transfer(uint8_t value)
{
    SPDR0 = value;
    while (!(SPSR0 & (1 << SPIF))) { }
    return SPDR0;
}

void sd_select(void) { SD_CS_PORT &= (uint8_t)~(1 << SD_CS); }

void sd_deselect(void)
{
    SD_CS_PORT |= (1 << SD_CS);
    (void)sd_transfer(0xFF);
}

// 命令是 6 个字节：0x40 + 命令号、4 字节参数（高位在前）、1 字节校验。
// SPI 模式下只有 CMD0 和 CMD8 检查校验，所以只给这两条填了正确的值。
uint8_t sd_command(uint8_t command, uint32_t argument)
{
    uint8_t response = 0xFF, tries;
    (void)sd_transfer(0xFF);
    (void)sd_transfer((uint8_t)(0x40U | command));
    (void)sd_transfer((uint8_t)(argument >> 24));
    (void)sd_transfer((uint8_t)(argument >> 16));
    (void)sd_transfer((uint8_t)(argument >> 8));
    (void)sd_transfer((uint8_t)argument);
    (void)sd_transfer(command == 0U ? 0x95U : command == 8U ? 0x87U : 0x01U);
    for (tries = 0; tries < 10U; ++tries) { // 应答在 1 到 8 个字节之后到，最高位是 0
        response = sd_transfer(0xFF);
        if (!(response & 0x80U)) break;
    }
    return response;
}

static uint32_t address_of(uint32_t sector)
{
    return byte_addressing ? sector << 9 : sector;
}

// 卡在忙的时候把数据线拉低，读到的是 0；空闲时读到 0xFF。
// 没插卡时数据线被上拉，也读到 0xFF，随后的写命令会因为没有应答而失败。
bool sd_card_ready(void)
{
    uint8_t value;
    sd_select();
    (void)sd_transfer(0xFF);
    value = sd_transfer(0xFF);
    sd_deselect();
    return value == 0xFFU;
}

bool sd_read_sector(uint32_t sector, uint8_t *buffer)
{
    uint32_t start = time_now_ms();
    uint16_t i;
    uint8_t token = 0xFF;
    bool ok = false;
    sd_select();
    if (sd_command(CMD_READ_SECTOR, address_of(sector)) == 0U) {
        do {
            token = sd_transfer(0xFF);
        } while (token == 0xFFU && !time_has_elapsed(start, READ_TIMEOUT_MS));
        if (token == TOKEN_START_BLOCK) {
            for (i = 0; i < SD_SECTOR_SIZE; ++i) buffer[i] = sd_transfer(0xFF);
            (void)sd_transfer(0xFF); // 两个字节的校验，不检查
            (void)sd_transfer(0xFF);
            ok = true;
        }
    }
    sd_deselect();
    return ok;
}

bool sd_write_sector(uint32_t sector, const uint8_t *buffer)
{
    uint16_t i;
    bool ok = false;
    sd_select();
    if (sd_command(CMD_WRITE_SECTOR, address_of(sector)) == 0U) {
        (void)sd_transfer(0xFF);
        (void)sd_transfer(TOKEN_START_BLOCK);
        for (i = 0; i < SD_SECTOR_SIZE; ++i) (void)sd_transfer(buffer[i]);
        (void)sd_transfer(0xFF); // 两个字节的校验，SPI 模式下卡不检查
        (void)sd_transfer(0xFF);
        ok = (sd_transfer(0xFF) & 0x1FU) == DATA_ACCEPTED;
    }
    // 片选拉高之后卡继续把数据写进闪存；写完没有，用 sd_card_ready() 查。
    sd_deselect();
    return ok;
}
