#ifndef GAITSENSE_ADC_H
#define GAITSENSE_ADC_H

#include <stdint.h>

/* AVCC reference, 10-bit right-adjusted results, ADC clock = F_CPU / 128. */
void adc_init(void);

/* Blocking conversion. Current application uses channels 0 through 3 only. */
uint16_t adc_read(uint8_t channel);

#endif
