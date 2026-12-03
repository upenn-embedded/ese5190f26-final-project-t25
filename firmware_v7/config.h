#ifndef GAITSENSE_CONFIG_H
#define GAITSENSE_CONFIG_H

/*
 硬件配置：哪个引脚接什么、用哪条总线。换接线只改这个文件。
 对这些引脚和外设的初始化全部在 system_init.c 里。

 另外有几个编译开关写在 MPLAB 工程的宏定义里（工程属性 -> XC8 Compiler -> Define macros），不在这里：
   F_CPU=16000000UL          主频
   FSR_COUNT=8               压力传感器个数：8 = 两只脚，4 = 只有左脚
   FSR_SWAP_LEFT_HEEL_TOE=1  左脚鞋垫的脚跟和脚趾对调（右脚的对调开关在 fsr.h）
   FSR_PERIOD_MS=10U         压力采样周期
   IMU_TWI_BUS=1             IMU 用第几条 I2C：1 = PE0 / PE1，0 = PC4 / PC5
   IMU_PCA9546A=1            两个 IMU 经 I2C 多路开关接入；不定义就是单 IMU
   ENABLE_MOTOR=1            1 ms 中断里驱动振动节拍
   GAITSENSE_DUAL_MODE=1     1 ms 中断里扫描按钮
 */

#include <avr/io.h>

#if !defined(F_CPU) || F_CPU != 16000000UL
#error "This configuration requires a 16 MHz clock (F_CPU=16000000UL)"
#endif

// ---- 屏幕：SPI0，1.8 寸 160 x 128 彩屏 ----
#define LCD_DC   PB0 // 低 = 这个字节是命令，高 = 是数据
#define LCD_RST  PB1 // 低 = 复位
#define LCD_CS   PB2 // 低 = 选中屏幕。它也是 SPI0 的 SS 脚，必须是输出，SPI 才保持主机模式
#define LCD_MOSI PB3
#define LCD_SCK  PB5 // 板载黄灯也在这个脚，刷屏时会闪
#define LCD_LITE PD6 // 背光，高 = 亮

// ---- 按钮：一端接引脚，一端接地，用内部上拉，按下读到低电平 ----
#define BUTTON_A_PIN  PD2
#define BUTTON_B_PIN  PD5
#define BOARD_SW0_PIN PB7 // 板载按钮，当作 A 的备用

// ---- 振动电机：PD3 = OC2B，Timer2 输出 PWM，经 MOSFET 驱动 ----
#define BOARD_MOTOR_DDR  DDRD
#define BOARD_MOTOR_PORT PORTD
#define BOARD_MOTOR_BIT  PD3
#define BOARD_MOTOR_CUE_ON_MS 150U // 每次提示振动多久

// ---- 压力传感器：ADC ----
// 左脚 ADC0-ADC3（PC0-PC3），右脚 ADC4-ADC7（PC4、PC5、PE2、PE3）。
// 哪一路是脚跟、哪一路是脚趾，由 fsr.c 的 read_all() 决定。

// ---- IMU：I2C ----
#ifndef IMU_TWI_BUS
#define IMU_TWI_BUS 1
#endif
#if IMU_TWI_BUS == 0
#define BUS_CR TWCR0
#define BUS_BR TWBR0
#define BUS_SR TWSR0
#define BUS_DR TWDR0
#define BUS_PORT PORTC
#define BUS_DDR DDRC
#define BUS_PIN PINC
#define BUS_SDA PC4
#define BUS_SCL PC5
#define BUS_PRR PRR0
#define BUS_PRTWI PRTWI0
#elif IMU_TWI_BUS == 1
#define BUS_CR TWCR1
#define BUS_BR TWBR1
#define BUS_SR TWSR1
#define BUS_DR TWDR1
#define BUS_PORT PORTE
#define BUS_DDR DDRE
#define BUS_PIN PINE
#define BUS_SDA PE0
#define BUS_SCL PE1
#define BUS_PRR PRR1
#define BUS_PRTWI PRTWI1
#else
#error "IMU_TWI_BUS must be 0 or 1"
#endif
#define BUS_PINS ((1 << BUS_SDA) | (1 << BUS_SCL))

#define IMU_MUX_ADDRESS 0x70U // I2C 多路开关的地址（A0-A2 不接）；通道 0 = 左脚的 IMU，通道 1 = 右脚
#define IMU_ADDRESS_HIGH 0x6BU // IMU 自己的地址，先试这个
#define IMU_ADDRESS_LOW  0x6AU // 双 IMU 构建里，上一个没应答就试这个

// ---- SD 卡：和屏幕共用 SPI0（SCK = PB5，MOSI = PB3），另外多接两根线 ----
#define SD_CS_PORT PORTD
#define SD_CS_DDR  DDRD
#define SD_CS      PD4 // 片选，低 = 选中 SD 卡。屏幕背面自带卡槽的话接它的 CARD_CS（有的板子印 CCS）
#define SD_MISO    PB4 // 卡 -> 单片机的数据线（SPI0 的 MISO）。开了内部上拉，没插卡时读到全 1

// ---- 空闲的引脚 ----
// PD0、PD1（原来的串口；PD0 在板上还连着调试器的串口输出）、PD7

#endif
