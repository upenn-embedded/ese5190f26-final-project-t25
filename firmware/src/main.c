#include "board_config.h"
#include "adc.h"
#include "uart.h"

#include <stdint.h>
#include <stdio.h>
#include <util/delay.h>

/* Standalone wiring check, not the integrated gait-tracking application. */
int main(void)
{
    char buffer[100];
    uint16_t fsr[4];

    uart_init();
    adc_init();
    uart_print("4 FSR Test Started\r\n");

    while (1) {
        fsr[0] = adc_read(BOARD_FSR_HEEL_CHANNEL);
        fsr[1] = adc_read(BOARD_FSR_MEDIAL_CHANNEL);
        fsr[2] = adc_read(BOARD_FSR_LATERAL_CHANNEL);
        fsr[3] = adc_read(BOARD_FSR_TOE_CHANNEL);

        sprintf(buffer, "FSR1:%u  FSR2:%u  FSR3:%u  FSR4:%u\r\n",
                fsr[0], fsr[1], fsr[2], fsr[3]);
        uart_print(buffer);
        _delay_ms(200);
    }
}
