#define F_CPU 16000000UL

#include <avr/io.h>
#include <stdint.h>
#include <stdio.h>
#include <util/delay.h>

// ====================================
// UART Initialization - 9600 baud
// ====================================
void UART_init(void)
{
    UBRR0H = 0;
    UBRR0L = 103;

    UCSR0B = (1 << TXEN0);
    UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

void UART_send(char c)
{
    while (!(UCSR0A & (1 << UDRE0)));
    UDR0 = c;
}

void UART_print(const char *str)
{
    while (*str)
    {
        UART_send(*str++);
    }
}

// ====================================
// ADC Initialization
// ====================================
void ADC_init(void)
{
    // AVcc reference, right adjusted
    ADMUX = (1 << REFS0);

    // Enable ADC, prescaler = 128
    // ADC clock = 125 kHz
    ADCSRA = (1 << ADEN) |
             (1 << ADPS2) |
             (1 << ADPS1) |
             (1 << ADPS0);

    // Disable digital inputs PC0-PC3
    DIDR0 = (1 << ADC0D) |
            (1 << ADC1D) |
            (1 << ADC2D) |
            (1 << ADC3D);
}

// ====================================
// Read ADC Channel (0-3)
// ====================================
uint16_t ADC_read(uint8_t channel)
{
    ADMUX = (ADMUX & 0xF0) | (channel & 0x0F);

    ADCSRA |= (1 << ADSC);

    while (ADCSRA & (1 << ADSC));

    return ADC;
}

// ====================================
// Main
// ====================================
int main(void)
{
    char buffer[100];
    uint16_t fsr[4];

    UART_init();
    ADC_init();

    UART_print("4 FSR Test Started\r\n");

    while (1)
    {
        fsr[0] = ADC_read(0);  // PC0
        fsr[1] = ADC_read(1);  // PC1
        fsr[2] = ADC_read(2);  // PC2
        fsr[3] = ADC_read(3);  // PC3

        sprintf(buffer,
                "FSR1:%u  FSR2:%u  FSR3:%u  FSR4:%u\r\n",
                fsr[0], fsr[1], fsr[2], fsr[3]);

        UART_print(buffer);

        _delay_ms(200);
    }
}
