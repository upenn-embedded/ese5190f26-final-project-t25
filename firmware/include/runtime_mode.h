#ifndef GAITSENSE_RUNTIME_MODE_H
#define GAITSENSE_RUNTIME_MODE_H
#include <stdint.h>
#include <stdbool.h>
#define PC_TIMEOUT_MS 3000U
void runtime_mode_initialize(void);
void runtime_mode_set(bool pc, uint32_t now);
bool runtime_mode_pc(void);
bool runtime_mode_command(uint8_t command, uint32_t now);
void runtime_mode_service(uint32_t now);
bool runtime_mode_take_report_request(void);
#endif
