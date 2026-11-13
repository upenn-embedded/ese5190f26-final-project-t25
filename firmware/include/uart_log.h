#ifndef GAITSENSE_UART_LOG_H
#define GAITSENSE_UART_LOG_H

#include <stdint.h>
#include <stdbool.h>
#include <avr/pgmspace.h>

/* USART0：TX 由 UDRE 中断从发送队列取字节，RX 由主循环轮询单字节命令。 */
void uart_log_initialize(void);

/* 仅由主循环调用；一次构造一行，整行入队或丢弃，不等待串口。 */
void log_begin_line(void);
void log_character(char value);
void log_text_p(PGM_P text);
#define LOG_TEXT(text) log_text_p(PSTR(text))
void log_uint32(uint32_t value);
void log_int32(int32_t value);
void log_hex_byte(uint8_t value);
void log_send_line(void);
bool uart_read_command(uint8_t *command);

void log_startup(uint8_t boot_clkpr);

#endif
