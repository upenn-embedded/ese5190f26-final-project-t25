#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include "timebase.h"

static volatile uint32_t tick_ms;
// 毫秒计数,static=只在本文件可见；volatile=会被中断修改
ISR(TIMER1_COMPA_vect)
{
    ++tick_ms; // 每 1 ms 加一
}

uint32_t time_now_ms(void)
{
    uint32_t t;
    // 读当前时刻：关中断→复制→恢复原中断状态
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) { t = tick_ms; }
    return t;
}

bool time_has_elapsed(uint32_t start, uint16_t duration)
{
    return (uint32_t)(time_now_ms() - start) >= duration;
}

//Timer1 工作在 CTC 模式、64 分频、比较值 249
//每 1 ms 触发一次中断，中断里：计数器加 1
//f_tick = 16000000 / 64 / (249 + 1) = 1000Hz
void timebase_initialize(void)
{
    PRR0 &= (uint8_t)~(1 << PRTIM1);
    TCCR1A = 0;
    TCCR1B = 0;
    TCNT1 = 0;
    OCR1A = 249U;
    TIFR1 = (1 << OCF1A);
    TIMSK1 = (1 << OCIE1A);
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);
}
