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

static void clock_set_div1(void)
{
    uint8_t sreg = SREG;
    cli();
    __asm__ __volatile__(
        "sts %[clkpr], %[enable]" "\n\t"
        "sts %[clkpr], %[div1]"   "\n\t"
        :
        : [clkpr] "n" (_SFR_MEM_ADDR(CLKPR)),
          [enable] "r" ((uint8_t)_BV(CLKPCE)),
          [div1] "r" ((uint8_t)0)
        : "memory");
    SREG = sreg;
}

uint8_t board_initialize(void)
{
    uint8_t boot_clkpr = CLKPR;
    clock_set_div1();
    timebase_initialize();
    uart_log_initialize();
    twi0_initialize();
    sei();
    return boot_clkpr;
}
