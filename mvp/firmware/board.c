#if F_CPU != 16000000UL
#error "This configuration requires a 16 MHz source, CLKPR /1."
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/power.h>
#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "twi0.h"
#include "buttons.h"

uint8_t board_initialize(void)
{
    uint8_t boot_clkpr = CLKPR; 
    clock_prescale_set(clock_div_1);
    timebase_initialize();//定时器初始化
    uart_log_initialize();//uart串口初始化
    twi0_initialize();//i2c初始化
    buttons_initialize();//按钮引脚初始化（屏幕在 ui_initialize 里初始化，因为它要等几百毫秒）
    sei();//开中断
    return boot_clkpr;
}
