#ifndef GAITSENSE_ADC_H
#define GAITSENSE_ADC_H

#include <stdint.h>

/* The ADC is set up in system_init.c: AVCC reference, 10-bit results, ADC clock = F_CPU / 128. */

/* One blocking conversion on the given channel (0-7), about 0.1 ms. */
uint16_t adc_read(uint8_t channel);

#endif
