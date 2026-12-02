#ifndef GAITSENSE_UART_LOG_H
#define GAITSENSE_UART_LOG_H

#include <stdint.h>
#include <stdbool.h>
#include <avr/pgmspace.h>

void uart_log_initialize(void);
void log_set_enabled(bool enabled);
bool log_is_enabled(void);
void log_begin_line(void);
void log_character(char value);

void log_text_p(PGM_P text);
#define LOG_TEXT(text) log_text_p(PSTR(text))

void log_uint16(uint16_t value);
void log_int16(int16_t value);
void log_uint32(uint32_t value);
void log_int32(int32_t value);
void log_hex_byte(uint8_t value);
bool log_send_line(void);
uint8_t log_tx_free(void);
uint32_t log_dropped_lines(void);
bool uart_read_command(uint8_t *command);
uint16_t uart_dropped_rx(void);
void log_startup(uint8_t boot_clkpr);

#endif
