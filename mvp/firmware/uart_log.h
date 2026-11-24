#ifndef GAITSENSE_UART_LOG_H
#define GAITSENSE_UART_LOG_H

#include <stdint.h>
#include <stdbool.h>
#include <avr/pgmspace.h>

void uart_log_initialize(void);//初始化
void log_begin_line(void);//开始拼新的一行
void log_character(char value);//追加一个字符

void log_text_p(PGM_P text);// 追加一个存在 Flash 里的字符串
//log_text_p 负责把 Flash 里的字符串复制进 SRAM 里的行缓冲 line[160]
#define LOG_TEXT(text) log_text_p(PSTR(text))

void log_uint32(uint32_t value);// 追加十进制无符号数
void log_int32(int32_t value);// 追加十进制有符号数
void log_hex_byte(uint8_t value);// 追加 0xAB 格式
bool log_send_line(void);// 加 \r\n 并放进发送缓冲，成功返回 true
uint8_t log_tx_free(void); // 发送缓冲还有多少空字
bool uart_read_command(uint8_t *command);// 轮询读一个接收字节
void log_startup(uint8_t boot_clkpr);// 打印启动行

#endif
