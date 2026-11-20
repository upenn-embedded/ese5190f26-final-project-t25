/* Acquisition/transport only: the PC owns calibration and gait algorithms. */
#include <avr/io.h>
#include "board.h"
#include "adc.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "motor_cue.h"

#if FSR_COUNT != 8 || IMU_TWI_BUS != 1
#error "merged requires ADC0-7 for eight FSRs and TWI1 on PE0/PE1"
#endif

static uint16_t raw[8];
static uint32_t fsr_seq, skipped_ticks, fsr_dropped, imu_dropped;

static void field(uint32_t value)
{
    log_character(','); log_uint32(value);
}

static void sample_fsr(uint32_t now)
{
    uint8_t ch;
    ++fsr_seq;
    for (ch = 0; ch < 8U; ++ch) {
        (void)adc_read(ch);
        raw[ch] = adc_read(ch);
    }
    if (log_tx_free() < 96U) { ++fsr_dropped; return; }
    log_begin_line(); LOG_TEXT("F"); field(fsr_seq); field(now);
    for (ch = 0; ch < 8U; ++ch) field(raw[ch]);
    field(skipped_ticks); field(fsr_dropped);
    if (!log_send_line()) ++fsr_dropped;
}

int main(void)
{
    imu_frame_t frame;
    uint32_t now, next_fsr, last_status = 0;
    uint8_t command, boot_clkpr = board_initialize();
    motor_cue_init();
    adc_init();
    DDRC &= (uint8_t)~0x3F;
    PORTC &= (uint8_t)~0x3F;
    DDRE &= (uint8_t)~((1 << PE2) | (1 << PE3));
    PORTE &= (uint8_t)~((1 << PE2) | (1 << PE3));
    DIDR0 = 0xFF;
    log_startup(boot_clkpr);
    while (!time_has_elapsed(0, 100U)) { }
    log_begin_line();
    LOG_TEXT("#C,app=merged,motor=1,processing=host,protocol=raw1,fsr_count=8,imu_twi=1,fsr_period_ms=10");
    log_send_line();
    imu_initialize();
    next_fsr = time_now_ms();
    while (1) {
        now = time_now_ms();
        if (uart_read_command(&command)) {
            /* c/f from an old client only stop the motor; calibration is host-side. */
            if (command == 'x' || command == 'X' || command == 'c' || command == 'f')
                motor_cue_stop();
            else
                (void)motor_cue_command(command);
        }
        if ((int32_t)(now - next_fsr) >= 0) {
            uint32_t missed = (now - next_fsr) / 10U;
            skipped_ticks += missed;
            next_fsr += (missed + 1U) * 10U;
            sample_fsr(now);
        }
        /* Drain the sensor independently of UART capacity. Count unsent frames. */
        if (imu_service(&frame)) {
            if (log_tx_free() >= 96U) log_raw_sample(&frame);
            else ++imu_dropped;
            if (frame.io_error != IO_OK) log_imu_error(frame.io_error);
        }
        motor_cue_log_status();
        if (time_has_elapsed(last_status, 1000U) && log_tx_free() >= 70U) {
            log_begin_line(); LOG_TEXT("#D,t_ms="); log_uint32(time_now_ms());
            LOG_TEXT(",imu_dropped="); log_uint32(imu_dropped);
            if (log_send_line()) last_status = time_now_ms();
        }
    }
}
