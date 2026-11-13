#ifndef GAITSENSE_BOARD_CONFIG_H
#define GAITSENSE_BOARD_CONFIG_H

/* PlatformIO defines F_CPU; configure the actual board clock separately. */
#if !defined(F_CPU) || F_CPU != 16000000UL
#error "The current board configuration requires a 16 MHz CPU clock"
#endif

#define BOARD_UART_BAUD 9600UL
#define BOARD_UART_UBRR ((F_CPU / (16UL * BOARD_UART_BAUD)) - 1UL)

/* ATmega328PB Xplained Mini: J203 pins 1 through 4. */
#define BOARD_FSR_HEEL_CHANNEL 0
#define BOARD_FSR_MEDIAL_CHANNEL 1
#define BOARD_FSR_LATERAL_CHANNEL 2
#define BOARD_FSR_TOE_CHANNEL 3

/* Hardware PWM is tied to PD3/OC2B (J201 pin 4), owned by Timer2.
 * Changing the pin alone cannot remap the timer output.
 */
#define BOARD_MOTOR_DDR DDRD
#define BOARD_MOTOR_PORT PORTD
#define BOARD_MOTOR_BIT PD3
#define BOARD_MOTOR_CUE_ON_MS 150U

#endif
