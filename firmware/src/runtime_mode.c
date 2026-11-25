#include "runtime_mode.h"
#include "uart_log.h"
static uint32_t last_host_ms;
static bool report_pending;
void runtime_mode_initialize(void) { log_set_enabled(false); report_pending = false; }
bool runtime_mode_pc(void) { return log_is_enabled(); }
void runtime_mode_set(bool pc, uint32_t now)
{
    log_set_enabled(pc);
    last_host_ms = now;
    report_pending = pc;
    if (pc) { log_begin_line(); log_send_line(); } /* Resync after a partial old line. */
}
bool runtime_mode_command(uint8_t command, uint32_t now)
{
    if (command == 'p') runtime_mode_set(true, now);
    else if (command == 'l') runtime_mode_set(false, now);
    else if (command == 'h') { if (runtime_mode_pc()) last_host_ms = now; }
    else return false;
    return true;
}
void runtime_mode_service(uint32_t now)
{
    if (runtime_mode_pc() && (uint32_t)(now - last_host_ms) >= PC_TIMEOUT_MS)
        runtime_mode_set(false, now);
}
bool runtime_mode_take_report_request(void)
{
    bool pending = report_pending;
    report_pending = false;
    return pending;
}
