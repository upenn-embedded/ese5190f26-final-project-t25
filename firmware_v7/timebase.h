#ifndef GAITSENSE_TIMEBASE_H
#define GAITSENSE_TIMEBASE_H

#include <stdint.h>
#include <stdbool.h>

/* 1 ms 计时。定时器（Timer1）的配置在 system_init.c；这里是它的中断和读时间的函数。 */

uint32_t time_now_ms(void);                               // 上电以来的毫秒数
bool time_has_elapsed(uint32_t start, uint16_t duration); // 从 start 起是否已经过了 duration 毫秒

#endif
