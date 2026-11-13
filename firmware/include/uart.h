#ifndef GAITSENSE_UART_H
#define GAITSENSE_UART_H

#include <stdint.h>

/* USART0, TX-only, 8N1. Baud rate is defined in board_config.h. */
void uart_init(void);

/* Blocking transmission; callers must supply a null-terminated string. */
void uart_print(const char *text);

/* Optional polled receive, enabled only by applications that need commands. */
void uart_enable_rx(void);
uint8_t uart_try_read(char *value);

#endif
