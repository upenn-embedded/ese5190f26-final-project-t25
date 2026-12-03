#ifndef GAITSENSE_SD_CARD_H
#define GAITSENSE_SD_CARD_H

#include <stdint.h>
#include <stdbool.h>

/*
 SD 卡，SPI 模式，按扇区读写（一个扇区 512 字节），不带文件系统。
 和屏幕共用 SPI0，靠各自的片选区分；所有读写都在主循环里做，不会和画屏幕同时发生。
 引脚在 config.h。认卡的流程（上电后把卡切到 SPI 模式、判断卡的类型）在 system_init.c 的
 sd_card_configure() 里，每次开始录制时做一遍，所以卡可以中途插拔。
 */

#define SD_SECTOR_SIZE 512U

typedef enum {
    SD_OK,
    SD_NO_CARD,     // 没有应答：没插卡，或者线没接好
    SD_NOT_READY,   // 有应答，但 1 秒内没完成初始化
    SD_UNSUPPORTED  // 卡不接受 2.7-3.6 V 这档电压
} sd_error_t;

// ---- 读写 ----

// 上一个扇区写完了没有。写入是“数据交给卡就返回”，卡自己还要再忙几毫秒到几百毫秒。
bool sd_card_ready(void);
// 读一个扇区到 buffer（512 字节）。阻塞，一般不到 2 ms。
bool sd_read_sector(uint32_t sector, uint8_t *buffer);
// 把 buffer（512 字节）写到一个扇区。数据发完、卡回复“收到”就返回，约 1 ms；
// 调用之前要先确认 sd_card_ready()。
bool sd_write_sector(uint32_t sector, const uint8_t *buffer);

// ---- 下面几个只给 system_init.c 的 sd_card_configure() 用 ----

void sd_select(void);                                   // 拉低片选
void sd_deselect(void);                                 // 拉高片选，再多发 8 个时钟让卡放开数据线
uint8_t sd_transfer(uint8_t value);                     // 发一个字节，同时收回一个字节
uint8_t sd_command(uint8_t command, uint32_t argument); // 发一条命令，返回卡的应答；0xFF = 没有应答
void sd_set_byte_addressing(bool byte_addressing);      // 2 GB 及以下的老卡按字节编址，其余按扇区编址

#endif
