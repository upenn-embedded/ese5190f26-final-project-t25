#ifndef GAITSENSE_TIMEBASE_H
#define GAITSENSE_TIMEBASE_H

#include <stdint.h>
#include <stdbool.h>

void timebase_initialize(void);
uint32_t time_now_ms(void);
bool time_has_elapsed(uint32_t start, uint16_t duration);

#endif
