#ifndef GAITSENSE_BOARD_H
#define GAITSENSE_BOARD_H

#include <stdint.h>

/* 设置时钟分频、初始化时基/串口/TWI，最后开启全局中断；返回启动时CLKPR。 */
uint8_t board_initialize(void);

#endif
