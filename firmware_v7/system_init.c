/*
 所有配置和初始化：单片机的外设和引脚、屏幕的上电序列、IMU 的寄存器配置。
 引脚分配在 config.h。各节的顺序就是 system_initialize() 里调用的顺序：

   1  时钟              16 MHz，不分频
   2  1 ms 定时器       Timer1，给 timebase.c 计时，也带着按钮扫描和振动节拍
   3  I2C               100 kHz，接 IMU
   4  振动电机          Timer2 的 PWM，PD3
   5  按钮              PD2、PD5、PB7，内部上拉
   6  屏幕              SPI0 8 MHz，上电命令序列，清屏，开背光（调用顺序上排在 SD 卡引脚之后）
   7  压力传感器        ADC，8 路模拟输入
   8  IMU               寄存器配置（每次连上 IMU 时由 imu_service.c 调用）
   9  SD 卡             引脚；认卡流程（每次开始录制时由 recorder.c 调用）
   10 system_initialize 按顺序调用上面各项
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include "config.h"
#include "system_init.h"
#include "timebase.h"
#include "i2c.h"
#include "lcd.h"
#include "imu_driver.h"
#include "imu_service.h"
#include "sd_card.h"
#include "buttons.h"
#include "motor.h"
#include "fsr.h"
#include "ui.h"

// ============================================================================
// 1  时钟
// ============================================================================

// 把系统时钟的分频改成 1。写 CLKPR 要求两条指令紧挨着（4 个时钟周期之内），所以用汇编。
static void clock_initialize(void)
{
    uint8_t sreg = SREG;
    cli();
    __asm__ __volatile__(
        "sts %[clkpr], %[enable]" "\n\t"
        "sts %[clkpr], %[div1]"   "\n\t"
        :
        : [clkpr] "n" (_SFR_MEM_ADDR(CLKPR)),
          [enable] "r" ((uint8_t)_BV(CLKPCE)),
          [div1] "r" ((uint8_t)0)
        : "memory");
    SREG = sreg;
}

// ============================================================================
// 2  1 ms 定时器（Timer1）
// ============================================================================

// CTC 模式，f = 16000000 / 64 / (249 + 1) = 1000 Hz。中断服务程序在 timebase.c。
static void tick_timer_initialize(void)
{
    PRR0 &= (uint8_t)~(1 << PRTIM1);
    TCCR1A = 0;
    TCCR1B = 0;
    TCNT1 = 0;
    OCR1A = 249U;
    TIFR1 = (1 << OCF1A);
    TIMSK1 = (1 << OCIE1A);
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);
}

// ============================================================================
// 3  I2C
// ============================================================================

void i2c_initialize(void)
{
    BUS_PRR &= (uint8_t)~(1 << BUS_PRTWI);
    BUS_CR = 0;
    BUS_PORT &= (uint8_t)~BUS_PINS; /* No pull-ups to the MCU's 5 V rail. */
    BUS_DDR &= (uint8_t)~BUS_PINS;
    BUS_SR = 0;
    BUS_BR = 72U; /* 100 kHz at the configured 16 MHz */
    BUS_CR = (1 << TWEN);
}

// ============================================================================
// 4  振动电机（Timer2 的 PWM）
// ============================================================================

// 输出脚先拉低，电机不转。快速 PWM，TOP = 255，16 MHz / 64 / 256 = 976.5625 Hz。
// OC2B 先不接到引脚上，等 motor.c 要输出非零占空比时才接上。
static void motor_pwm_initialize(void)
{
    PRR0 &= ~(1 << PRTIM2);
    TCCR2B = 0;
    TCCR2A = 0;
    TIMSK2 = 0;
    BOARD_MOTOR_PORT &= ~(1 << BOARD_MOTOR_BIT);
    BOARD_MOTOR_DDR |= (1 << BOARD_MOTOR_BIT);
    TCNT2 = 0;
    OCR2B = 0;
    TCCR2A = (1 << WGM21) | (1 << WGM20);
    TCCR2B = (1 << CS22);
}

// ============================================================================
// 5  按钮
// ============================================================================

static void button_pins_initialize(void)
{
    DDRD &= (uint8_t)~((1 << BUTTON_A_PIN) | (1 << BUTTON_B_PIN));
    PORTD |= (1 << BUTTON_A_PIN) | (1 << BUTTON_B_PIN); // 输入脚的 PORT 位写 1 = 打开内部上拉
    DDRB &= (uint8_t)~(1 << BOARD_SW0_PIN);
    PORTB |= (1 << BOARD_SW0_PIN);
}

// ============================================================================
// 6  屏幕（SPI0 + 上电命令序列）
// ============================================================================

#define CMD_SWRESET 0x01
#define CMD_SLPOUT  0x11
#define CMD_NORON   0x13
#define CMD_INVOFF  0x20
#define CMD_DISPON  0x29
#define CMD_CASET   0x2A // 设置列范围
#define CMD_RASET   0x2B // 设置行范围
#define CMD_MADCTL  0x36 // 扫描方向
#define CMD_COLMOD  0x3A
#define CMD_FRMCTR1 0xB1
#define CMD_FRMCTR2 0xB2
#define CMD_FRMCTR3 0xB3
#define CMD_INVCTR  0xB4
#define CMD_PWCTR1  0xC0
#define CMD_PWCTR2  0xC1
#define CMD_PWCTR3  0xC2
#define CMD_PWCTR4  0xC3
#define CMD_PWCTR5  0xC4
#define CMD_VMCTR1  0xC5
#define CMD_GMCTRP1 0xE0
#define CMD_GMCTRN1 0xE1

#define MADCTL_MY 0x80
#define MADCTL_MX 0x40
#define MADCTL_MV 0x20
#define MADCTL_NORMAL (MADCTL_MX | MADCTL_MV) // 横屏。要把屏幕倒过来装，改成 (MADCTL_MY | MADCTL_MV)

#define DELAY_500_MS 255U // 表里的延时只有一个字节，255 代表 500 ms

// 上电命令表，内容和顺序与 Lab 4 的 lcd_init() 相同，放在 Flash 里。
// 每条的格式：命令, 参数个数, 参数..., 之后等待的毫秒数
static const uint8_t lcd_power_up_sequence[] PROGMEM = {
    CMD_SWRESET, 0, 150,
    CMD_SLPOUT, 0, DELAY_500_MS,
    CMD_FRMCTR1, 3, 0x01, 0x2C, 0x2D, 0,
    CMD_FRMCTR2, 3, 0x01, 0x2C, 0x2D, 0,
    CMD_FRMCTR3, 6, 0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D, 0,
    CMD_INVCTR, 1, 0x07, 0,
    CMD_PWCTR1, 3, 0x0A, 0x02, 0x84, 5,
    CMD_PWCTR2, 1, 0xC5, 5,
    CMD_PWCTR3, 2, 0x0A, 0x00, 5,
    CMD_PWCTR4, 2, 0x8A, 0x2A, 5,
    CMD_PWCTR5, 2, 0x8A, 0xEE, 5,
    CMD_VMCTR1, 1, 0x0E, 0,
    CMD_INVOFF, 0, 0,
    CMD_MADCTL, 1, 0xC8, 0,
    CMD_COLMOD, 1, 0x05, 0, // 每个像素 16 位
    CMD_CASET, 4, 0x00, 0x00, 0x00, 0x7F, 0,
    CMD_RASET, 4, 0x00, 0x00, 0x00, 0x9F, 0,
    CMD_GMCTRP1, 16, 0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D,
                     0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10, 0,
    CMD_GMCTRN1, 16, 0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D,
                     0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10, 0,
    CMD_NORON, 0, 10,
    CMD_DISPON, 0, 100,
    CMD_MADCTL, 1, MADCTL_NORMAL, 10,
};

// 只在启动时用的阻塞等待；多等 1 ms，补上 1 ms 时基的取整误差
static void wait_ms(uint16_t duration)
{
    uint32_t start = time_now_ms();
    while (!time_has_elapsed(start, duration + 1U)) { }
}

// 要在 1 ms 定时器跑起来、开了中断之后调用（里面的等待靠它计时）。整个过程约 0.9 s。
static void lcd_initialize(void)
{
    const uint8_t *p = lcd_power_up_sequence;
    const uint8_t *end = lcd_power_up_sequence + sizeof(lcd_power_up_sequence);
    uint8_t count, delay;

    PRR0 &= (uint8_t)~(1 << PRSPI0);
    PORTD &= (uint8_t)~(1 << LCD_LITE); // 清屏之前先不开背光，免得看到上电时的花屏
    DDRD |= (1 << LCD_LITE);
    PORTB |= (1 << LCD_CS);             // 先拉高片选，再把引脚改成输出
    PORTB &= (uint8_t)~((1 << LCD_RST) | (1 << LCD_SCK) | (1 << LCD_MOSI));
    DDRB |= (1 << LCD_DC) | (1 << LCD_RST) | (1 << LCD_CS) | (1 << LCD_MOSI) | (1 << LCD_SCK);
    SPCR0 = (1 << SPE) | (1 << MSTR);   // 主机，模式 0，高位先发
    SPSR0 = (1 << SPI2X);               // 时钟 = F_CPU / 2 = 8 MHz

    wait_ms(50);                        // RST 保持低电平 50 ms：硬件复位
    PORTB |= (1 << LCD_RST);
    wait_ms(5);

    lcd_select();
    while (p < end) {
        lcd_command(pgm_read_byte(p++));
        count = pgm_read_byte(p++);
        while (count--) lcd_data(pgm_read_byte(p++));
        delay = pgm_read_byte(p++);
        if (delay != 0U) wait_ms(delay == DELAY_500_MS ? 500U : delay);
    }
    lcd_deselect();

    lcd_fill_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, LCD_BLACK); // 整屏清黑约 70 ms，只有启动时允许
    PORTD |= (1 << LCD_LITE);
}

// ============================================================================
// 7  压力传感器（ADC）
// ============================================================================

// 参考电压 AVCC，结果右对齐 10 位，ADC 时钟 = 16 MHz / 128 = 125 kHz。
// 传感器用到的引脚设成输入、不开上拉，并关掉它们的数字输入缓冲。
static void pressure_adc_initialize(void)
{
    ADMUX = (1 << REFS0);
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
    DDRC &= (uint8_t)~(FSR_COUNT == 8 ? 0x3F : 0x0F);
    PORTC &= (uint8_t)~(FSR_COUNT == 8 ? 0x3F : 0x0F);
#if FSR_COUNT == 8
    DDRE &= (uint8_t)~((1 << PE2) | (1 << PE3));
    PORTE &= (uint8_t)~((1 << PE2) | (1 << PE3));
#endif
    DIDR0 = FSR_COUNT == 8 ? 0xFF : 0x0F;
}

// ============================================================================
// 8  IMU 的寄存器配置
// ============================================================================

#define IMU_RESET_LIMIT_MS 50U

imu_error_t imu_configure(uint8_t *address)
{
    uint8_t addr = IMU_ADDRESS_HIGH;
    uint8_t v;
    uint32_t reset_start;
    imu_error_t error = imu_read_register(addr, LSM6DSO_WHO_AM_I, &v);
#ifdef IMU_PCA9546A
    if (error == IO_ADDR_NACK) {
        addr = IMU_ADDRESS_LOW;
        error = imu_read_register(addr, LSM6DSO_WHO_AM_I, &v);
    }
#endif
    if (error != IO_OK) return error;
    if (v != LSM6DSO_WHO_AM_I_VALUE) return IO_BAD_ID;

    // 软复位，等它完成
    error = imu_write_register(addr, LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_SW_RESET);
    if (error != IO_OK) return error;
    reset_start = time_now_ms();
    do {
        error = imu_read_register(addr, LSM6DSO_CTRL3_C, &v);
        if (error != IO_OK) return error;
        if (time_has_elapsed(reset_start, IMU_RESET_LIMIT_MS)) return IO_RESET_TIMEOUT;
    } while (v & LSM6DSO_CTRL3_C_SW_RESET);

    // 关 I3C；数据更新时锁存、地址自动加一；加速度 104 Hz ±8 g；陀螺 104 Hz ±1000 dps
    error = imu_read_register(addr, LSM6DSO_CTRL9_XL, &v);
    if (error != IO_OK) return error;
    v |= LSM6DSO_CTRL9_XL_I3C_DISABLE;
    error = imu_write_verified(addr, LSM6DSO_CTRL9_XL, v);
    if (error != IO_OK) return error;
    error = imu_write_verified(addr, LSM6DSO_CTRL3_C, LSM6DSO_CTRL3_C_VALUE);
    if (error != IO_OK) return error;
    error = imu_write_verified(addr, LSM6DSO_CTRL1_XL, LSM6DSO_CTRL1_XL_VALUE);
    if (error != IO_OK) return error;
    error = imu_write_verified(addr, LSM6DSO_CTRL2_G, LSM6DSO_CTRL2_G_VALUE);
    if (error != IO_OK) return error;

    // 加速度和陀螺都以 104 Hz 进 FIFO，然后清空 FIFO 并进入连续模式
    error = imu_write_verified(addr, LSM6DSO_FIFO_CTRL3, LSM6DSO_FIFO_CTRL3_VALUE);
    if (error != IO_OK) return error;
    *address = addr;
    return imu_fifo_reset(addr);
}

// ============================================================================
// 9  SD 卡
// ============================================================================

// 上电时只设引脚：片选先拉高，这样屏幕初始化时 SPI 上的数据不会被卡当成命令。
static void sd_pins_initialize(void)
{
    SD_CS_PORT |= (1 << SD_CS);
    SD_CS_DDR |= (1 << SD_CS);
    DDRB &= (uint8_t)~(1 << SD_MISO);
    PORTB |= (1 << SD_MISO); // 上拉
}

#define SD_CMD_GO_IDLE          0U  // 复位，进入 SPI 模式
#define SD_CMD_SEND_IF_COND     8U  // 问卡接不接受 2.7-3.6 V；老卡不认识这条命令
#define SD_CMD_SET_BLOCK_LENGTH 16U
#define SD_CMD_APP_PREFIX       55U // 下一条是“应用命令”
#define SD_ACMD_START_INIT      41U // 开始初始化；应答从 0x01（还在初始化）变成 0x00 就好了
#define SD_CMD_READ_OCR         58U
#define SD_R1_IDLE              0x01U
#define SD_HIGH_CAPACITY        0x40000000UL // 告诉卡：主机支持大容量卡
#define SD_INIT_LIMIT_MS        1000U

sd_error_t sd_card_configure(void)
{
    uint8_t response = 0xFF, i, reply[4];
    uint32_t argument = 0, start;
    bool byte_addressing = true;
    sd_error_t result = SD_OK;

    SPCR0 = (1 << SPE) | (1 << MSTR) | (1 << SPR1); // 认卡期间时钟不能超过 400 kHz：16 MHz / 64 = 250 kHz
    SPSR0 = 0;
    SD_CS_PORT |= (1 << SD_CS);
    for (i = 0; i < 10U; ++i) (void)sd_transfer(0xFF); // 片选为高时先给 80 个时钟，让卡完成上电

    sd_select();
    for (i = 0; i < 20U && response != SD_R1_IDLE; ++i) response = sd_command(SD_CMD_GO_IDLE, 0);
    if (response != SD_R1_IDLE) {
        result = SD_NO_CARD;
    } else {
        if (sd_command(SD_CMD_SEND_IF_COND, 0x1AAUL) == SD_R1_IDLE) { // 新卡（2.0 版以后）会回 4 个字节
            for (i = 0; i < 4U; ++i) reply[i] = sd_transfer(0xFF);
            if (reply[2] != 0x01U || reply[3] != 0xAAU) result = SD_UNSUPPORTED;
            argument = SD_HIGH_CAPACITY;
        }
        if (result == SD_OK) {
            start = time_now_ms();
            do {
                (void)sd_command(SD_CMD_APP_PREFIX, 0);
                response = sd_command(SD_ACMD_START_INIT, argument);
            } while (response == SD_R1_IDLE && !time_has_elapsed(start, SD_INIT_LIMIT_MS));
            if (response != 0U) result = SD_NOT_READY;
        }
        if (result == SD_OK && argument != 0U) { // 新卡：读 OCR，看它是不是大容量卡（按扇区编址）
            if (sd_command(SD_CMD_READ_OCR, 0) != 0U) {
                result = SD_NOT_READY;
            } else {
                for (i = 0; i < 4U; ++i) reply[i] = sd_transfer(0xFF);
                byte_addressing = !(reply[0] & 0x40U);
            }
        }
        // 按字节编址的卡：把块长度定成 512
        if (result == SD_OK && byte_addressing && sd_command(SD_CMD_SET_BLOCK_LENGTH, 512UL) != 0U)
            result = SD_NOT_READY;
        sd_set_byte_addressing(byte_addressing);
    }
    sd_deselect();

    SPCR0 = (1 << SPE) | (1 << MSTR); // 恢复成屏幕用的设置：8 MHz
    SPSR0 = (1 << SPI2X);
    return result;
}

// ============================================================================
// 10  总入口
// ============================================================================

void system_initialize(void)
{
    clock_initialize();
    tick_timer_initialize();
    i2c_initialize();
    sei();                     // 从这里起 1 ms 中断开始计时

    motor_pwm_initialize();
    motor_cue_stop();          // 振动节拍从“停止”开始

    button_pins_initialize();
    buttons_initialize();      // 记下上电时按钮的状态，之后 1 ms 中断才开始扫描按钮

    sd_pins_initialize();      // 要在屏幕之前：两者共用 SPI，卡的片选必须先拉高
    lcd_initialize();          // 约 0.9 s，在开始采集传感器之前做完
    ui_initialize();           // 安排画出第一页

    pressure_adc_initialize();
    imu_initialize();          // 让主循环第一圈就去连 IMU；IMU 的寄存器配置见 imu_configure()
}
