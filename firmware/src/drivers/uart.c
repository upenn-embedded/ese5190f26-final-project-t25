#include "board_config.h"
#include "uart.h"

#include <avr/io.h>

void uart_init(void)
{
    UBRR0H = (uint8_t)(BOARD_UART_UBRR >> 8);
    UBRR0L = (uint8_t)BOARD_UART_UBRR;
    UCSR0B = (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

static void uart_send(char value)
{
    while (!(UCSR0A & (1 << UDRE0))) {
    }
    UDR0 = value;
}

void uart_print(const char *text)
{
    while (*text) {
        uart_send(*text++);
    }
}

void uart_enable_rx(void)
{
    UCSR0B |= (1 << RXEN0);
}

uint8_t uart_try_read(char *value)
{
    uint8_t status = UCSR0A;
    if (!(status & (1 << RXC0))) {
        return 0;
    }
    uint8_t received = UDR0;
    if (status & ((1 << FE0) | (1 << DOR0) | (1 << UPE0))) {
        return 0;
    }
    *value = (char)received;
    return 1;
}
