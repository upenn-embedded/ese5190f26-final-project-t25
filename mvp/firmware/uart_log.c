#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "uart_log.h"

// 环形缓冲的写指针(head, main 写)和读指针(tail, 中断写)
//tx_head 和 tx_tail 都是 0~255 的数字，表示 tx[256] 数组里的位置
//注释里的“指针”是数据结构的说法，意思是“指向某个位置的标记”。
//tx_head（写指针）：下一个新字节该写到哪个位置。
//tx_tail（读指针）：下一个该发出去的字节在哪个位置。
static volatile uint8_t tx_head, tx_tail;
static uint8_t tx[256];/// 发送环形缓冲。长度恰好 256，uint8_t 下标自动回绕
static char line[160];//正在拼接的一行
static uint8_t line_len; // 当前行长度

//中断函数从 SRAM 里的 tx 数组取出一个字节，
//写进 USART0 的硬件寄存器 UDR0
ISR(USART0_UDRE_vect) // 发送数据寄存器 UDR0 空了就进来
{
    if (tx_tail == tx_head) { // 缓冲里没有数据了
        UCSR0B &= (uint8_t)~(1 << UDRIE0);// 关掉这个中断，否则会不停地进来
    } else {
        UDR0 = tx[tx_tail]; //把下一个字节交给硬件
        ++tx_tail;//// 读指针前进，255 之后自动变 0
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
    UCSR0B = (1 << TXEN0) | (1 << RXEN0); /* Single-byte c/x commands, main-loop RX. */
}

void log_begin_line(void) { line_len = 0; } // 清空行缓冲

void log_character(char c)
{
    // 追加一个字符，没满才追加，满了静默丢弃（不会越界）
    if (line_len < sizeof(line)) line[line_len++] = c;
}

void log_text_p(PGM_P p)
{
    //追加一个从flash读取的字符串
    char c;
    // 从 Flash 逐字节读到 '\0' 为止
    while ((c = (char)pgm_read_byte(p++)) != '\0')
    {
        log_character(c);
    }
}

void log_uint32(uint32_t n)
{
    char digits[10];
    uint8_t count = 0;
    do { digits[count++] = (char)('0' + n % 10U); n /= 10U; } while (n);
    while (count) log_character(digits[--count]);
}

void log_int32(int32_t n)
{
    if (n < 0) {
        log_character('-');
        log_uint32(0UL - (uint32_t)n);
    } else log_uint32((uint32_t)n);
}

void log_hex_byte(uint8_t n)
{
    uint8_t hi = n >> 4, lo = n & 0x0F;
    LOG_TEXT("0x");
    log_character((char)(hi < 10 ? '0' + hi : 'A' + hi - 10));
    log_character((char)(lo < 10 ? '0' + lo : 'A' + lo - 10));
}

bool log_send_line(void)
{
    uint8_t head = tx_head, i;
    if (line_len > sizeof(line) - 2U) return false;
    log_character('\r'); log_character('\n');
    if ((uint8_t)(tx_tail - head - 1U) < line_len) return false;
    for (i = 0; i < line_len; ++i) tx[head++] = (uint8_t)line[i];
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
        tx_head = head;
        UCSR0B |= (1 << UDRIE0);
    }
    return true;
}

uint8_t log_tx_free(void)
{
    // 空位 = tail - head - 1（模 256），最多 255
    return (uint8_t)(tx_tail - tx_head - 1U);
}

void log_startup(uint8_t boot_clkpr)
{
    //打印初始化参数
    log_begin_line();
    LOG_TEXT("#C,GaitSense_v0.7.0-dev,CPU_cfg=");
    log_uint32(F_CPU);
    LOG_TEXT(",CLKPR_boot=");
    log_hex_byte(boot_clkpr);
    LOG_TEXT(",CLKPR_run="); 
    log_hex_byte(CLKPR);
    LOG_TEXT(",baud=250000");
    log_send_line();
}

//轮询读取一个字节
bool uart_read_command(uint8_t *command)
{
    uint8_t flags = UCSR0A; 
    if (!(flags & (1 << RXC0))) return false;
    *command = UDR0;
    return (flags & ((1 << FE0) | (1 << DOR0))) == 0;
}
