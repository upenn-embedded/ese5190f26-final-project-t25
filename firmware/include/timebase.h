#ifndef GAITSENSE_TIMEBASE_H
#define GAITSENSE_TIMEBASE_H

#include <stdint.h>
#include <stdbool.h>

/* Timer1 CTC 1 ms 时基；在开启全局中断前调用一次。 */
void timebase_initialize(void);
uint32_t time_now_ms(void);
bool time_has_elapsed(uint32_t start, uint16_t duration);

#endif
