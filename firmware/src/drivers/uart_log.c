#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "uart_log.h"

#define RX_RING_SIZE 16U
#define RX_RING_MASK (RX_RING_SIZE - 1U)

static volatile uint8_t tx_head, tx_tail;
static uint8_t tx[256];
static volatile uint8_t rx_head, rx_tail;
static volatile uint8_t rx[RX_RING_SIZE];
static volatile uint16_t rx_dropped;
static char line[160];
static uint8_t line_len;
static uint32_t dropped_lines;
static bool output_enabled = true;

ISR(USART0_RX_vect)
{
    uint8_t flags = UCSR0A;
    uint8_t byte = UDR0; /* Read status before data to get this byte's error flags. */
    uint8_t next = (uint8_t)((rx_head + 1U) & RX_RING_MASK);
    if ((flags & ((1 << FE0) | (1 << DOR0))) || next == rx_tail) {
        if (rx_dropped != UINT16_MAX) ++rx_dropped;
        return;
    }
    rx[rx_head] = byte;
    rx_head = next;
}

ISR(USART0_UDRE_vect)
{
    if (tx_tail == tx_head) {
        UCSR0B &= (uint8_t)~(1 << UDRIE0);
    } else {
        UDR0 = tx[tx_tail];
        ++tx_tail;
    }
}

void uart_log_initialize(void)
{
    PRR0 &= (uint8_t)~(1 << PRUSART0);
    UCSR0B = 0;
    UCSR0A = 0;
    UBRR0H = 0;
    UBRR0L = 3U;
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
    rx_head = rx_tail = 0;
    rx_dropped = 0;
    UCSR0B = (1 << RXEN0) | (1 << RXCIE0);
#ifdef GAITSENSE_DUAL_MODE
    log_set_enabled(false);
#else
    log_set_enabled(true);
#endif
}

void log_set_enabled(bool enabled)
{
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        UCSR0B &= (uint8_t)~((1 << UDRIE0) | (1 << TXEN0));
        tx_head = tx_tail = 0;
        line_len = 0;
        output_enabled = enabled;
        if (enabled) UCSR0B |= (1 << TXEN0);
    }
}

bool log_is_enabled(void) { return output_enabled; }

void log_begin_line(void) { line_len = 0; }

void log_character(char c)
{
    if (!output_enabled) return;
    if (line_len < sizeof(line)) line[line_len++] = c;
}

void log_text_p(PGM_P p)
{
    if (!output_enabled) return;
    char c;
    while ((c = (char)pgm_read_byte(p++)) != '\0')
    {
        log_character(c);
    }
}

void log_uint16(uint16_t n)
{
    if (!output_enabled) return;
    char digits[5];
    uint8_t count = 0;
    do { digits[count++] = (char)('0' + n % 10U); n /= 10U; } while (n);
    while (count) log_character(digits[--count]);
}

void log_int16(int16_t n)
{
    if (!output_enabled) return;
    uint16_t magnitude = (uint16_t)n;
    if (n < 0) {
        log_character('-');
        magnitude = (uint16_t)(0U - magnitude);
    }
    log_uint16(magnitude);
}

void log_uint32(uint32_t n)
{
    if (!output_enabled) return;
    char digits[10];
    uint8_t count = 0;
    do { digits[count++] = (char)('0' + n % 10U); n /= 10U; } while (n);
    while (count) log_character(digits[--count]);
}

void log_int32(int32_t n)
{
    if (!output_enabled) return;
    if (n < 0) {
        log_character('-');
        log_uint32(0UL - (uint32_t)n);
    } else log_uint32((uint32_t)n);
}

void log_hex_byte(uint8_t n)
{
    if (!output_enabled) return;
    uint8_t hi = n >> 4, lo = n & 0x0F;
    LOG_TEXT("0x");
    log_character((char)(hi < 10 ? '0' + hi : 'A' + hi - 10));
    log_character((char)(lo < 10 ? '0' + lo : 'A' + lo - 10));
}

bool log_send_line(void)
{
    if (!output_enabled) return true; /* Intentional suppression, not transport loss. */
    uint8_t head = tx_head, i;
    if (line_len > sizeof(line) - 2U) { ++dropped_lines; return false; }
    log_character('\r'); log_character('\n');
    if ((uint8_t)(tx_tail - head - 1U) < line_len) { ++dropped_lines; return false; }
    for (i = 0; i < line_len; ++i) tx[head++] = (uint8_t)line[i];
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        tx_head = head;
        UCSR0B |= (1 << UDRIE0);
    }
    return true;
}

uint32_t log_dropped_lines(void) { return dropped_lines; }

uint8_t log_tx_free(void)
{
    return (uint8_t)(tx_tail - tx_head - 1U);
}

void log_startup(uint8_t boot_clkpr)
{
    log_begin_line();
    LOG_TEXT("#C,GaitSense_v0.6.1-dev,CPU_cfg=");
    log_uint32(F_CPU);
    LOG_TEXT(",CLKPR_boot=");
    log_hex_byte(boot_clkpr);
    LOG_TEXT(",CLKPR_run="); 
    log_hex_byte(CLKPR);
    LOG_TEXT(",baud=250000");
    log_send_line();
}

bool uart_read_command(uint8_t *command)
{
    uint8_t tail = rx_tail;
    if (tail == rx_head) return false;
    *command = rx[tail];
    rx_tail = (uint8_t)((tail + 1U) & RX_RING_MASK);
    return true;
}

uint16_t uart_dropped_rx(void)
{
    uint16_t dropped;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { dropped = rx_dropped; }
    return dropped;
}
