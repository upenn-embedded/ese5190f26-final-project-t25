#include "fsr.h"
#include "timebase.h"
#include "uart.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <stdio.h>
#include <util/delay.h>

/* FSR test: calibrate, then print load shares every 500 ms and each
 * completed gait cycle. Standalone; output will be replaced at integration.
 */
int main(void)
{
    fsr_data_t d = {0};
    char buf[96];
    uint32_t next;
    uint32_t last_print;
    uint8_t i;
    uint8_t f;

    CLKPR = (1 << CLKPCE);
    CLKPR = 0;

    uart_init();
    timebase_initialize();
    fsr_init();
    sei();

    uart_print("FSR test: keep both feet off the ground\r\n");
    _delay_ms(1000);
    while (!fsr_calibrate()) {
        uart_print("Calibration failed: a sensor is loaded or not connected, retrying\r\n");
        _delay_ms(1000);
    }
    uart_print("Calibrated, baselines:");
    for (i = 0; i < FSR_COUNT; ++i) {
        sprintf(buf, " %u", fsr_baseline(i));
        uart_print(buf);
    }
    uart_print("\r\n");

    next = time_now_ms();
    last_print = next;
    for (;;) {
        uint32_t now = time_now_ms();
        if ((int32_t)(now - next) < 0) {
            continue;
        }
        next = now + 10;
        fsr_update(now, &d);

        for (f = 0; f < 2; ++f) {
            fsr_foot_t *ft = &d.foot[f];
            if (ft->new_cycle) {
                ft->new_cycle = false;
                sprintf(buf, "STEP %c cycle=%u stance=%u swing=%u stance%%=%u cadence=%u\r\n",
                        f == FSR_LEFT ? 'L' : 'R', ft->cycle_ms, ft->stance_ms, ft->swing_ms,
                        (unsigned)((ft->stance_ms * 100UL) / ft->cycle_ms),
                        (unsigned)(120000UL / ft->cycle_ms));
                uart_print(buf);
            }
        }

        if (now - last_print >= 500) {
            fsr_foot_t *l = &d.foot[FSR_LEFT];
            fsr_foot_t *r = &d.foot[FSR_RIGHT];
            last_print = now;
            sprintf(buf, "L%u%% R%u%% | L %u %u %u %u | R %u %u %u %u | on %u%u\r\n",
                    d.left_pct, (l->total + r->total) ? 100 - d.left_pct : 0,
                    l->pct[0], l->pct[1], l->pct[2], l->pct[3],
                    r->pct[0], r->pct[1], r->pct[2], r->pct[3],
                    l->contact, r->contact);
            uart_print(buf);
        }
    }
}
