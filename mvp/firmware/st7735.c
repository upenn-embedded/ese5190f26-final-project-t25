#include <avr/io.h>
#include <avr/pgmspace.h>
#include "st7735.h"
#include "font5x7.h"
#include "timebase.h"

// 接线，与 Lab 4 相同
#define LCD_DC   PB0 // 低 = 这个字节是命令，高 = 是数据
#define LCD_RST  PB1 // 低 = 复位
#define LCD_CS   PB2 // 低 = 选中屏幕。它也是 SPI0 的 SS 脚，必须是输出，SPI 才保持主机模式
#define LCD_MOSI PB3
#define LCD_SCK  PB5 // 板载黄灯也在这个脚，刷屏时会闪
#define LCD_LITE PD6 // 背光，高 = 亮

#define CMD_SWRESET 0x01
#define CMD_SLPOUT  0x11
#define CMD_NORON   0x13
#define CMD_INVOFF  0x20
#define CMD_DISPON  0x29
#define CMD_CASET   0x2A // 设置列范围
#define CMD_RASET   0x2B // 设置行范围
#define CMD_RAMWR   0x2C // 之后的数据是像素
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
#define MADCTL_NORMAL  (MADCTL_MX | MADCTL_MV) // 横屏，Lab 4 的默认方向
#define MADCTL_FLIPPED (MADCTL_MY | MADCTL_MV) // 再转 180 度

#define DELAY_500_MS 255U // 表里的延时只有一个字节，255 代表 500 ms

// 初始化命令表，内容和顺序与 Lab 4 的 lcd_init() 相同，只是放进了 Flash。
// 每条的格式：命令, 参数个数, 参数..., 之后等待的毫秒数
static const uint8_t init_sequence[] PROGMEM = {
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

// 发一个字节并等它发完。8 MHz 时钟下一个字节 1 微秒，不需要超时。
// inline：一屏有上万个字节要发，把函数体直接展开到调用处，省掉每个字节一次调用和返回的时间。
static inline void spi_write(uint8_t value)
{
    SPDR0 = value;
    while (!(SPSR0 & (1 << SPIF))) { }
}

static void lcd_select(void)   { PORTB &= (uint8_t)~(1 << LCD_CS); }
static void lcd_deselect(void) { PORTB |= (1 << LCD_CS); }

static void lcd_command(uint8_t command)
{
    PORTB &= (uint8_t)~(1 << LCD_DC);
    spi_write(command);
    PORTB |= (1 << LCD_DC); // 命令之后跟的都是数据
}

static inline void lcd_pixel(uint16_t color)
{
    spi_write((uint8_t)(color >> 8)); // 先发高字节
    spi_write((uint8_t)color);
}

// 告诉屏幕接下来的像素填进哪个矩形（含两端），之后按从左到右、从上到下的顺序发像素
static void lcd_set_window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1)
{
    lcd_command(CMD_CASET);
    spi_write(0); spi_write(x0); spi_write(0); spi_write(x1);
    lcd_command(CMD_RASET);
    spi_write(0); spi_write(y0); spi_write(0); spi_write(y1);
    lcd_command(CMD_RAMWR);
}

// 只在启动时用的阻塞等待；多等 1 ms，补上 1 ms 时基的取整误差
static void wait_ms(uint16_t duration)
{
    uint32_t start = time_now_ms();
    while (!time_has_elapsed(start, duration + 1U)) { }
}

void lcd_initialize(void)
{
    const uint8_t *p = init_sequence;
    const uint8_t *end = init_sequence + sizeof(init_sequence);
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
        while (count--) spi_write(pgm_read_byte(p++));
        delay = pgm_read_byte(p++);
        if (delay != 0U) wait_ms(delay == DELAY_500_MS ? 500U : delay);
    }
    lcd_deselect();

    lcd_fill_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, LCD_BLACK); // 整屏清黑约 70 ms，只有启动时允许
    PORTD |= (1 << LCD_LITE);
}

void lcd_set_flipped(bool flipped)
{
    lcd_select();
    lcd_command(CMD_MADCTL);
    spi_write(flipped ? MADCTL_FLIPPED : MADCTL_NORMAL);
    lcd_deselect();
}

void lcd_fill_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height, uint16_t color)
{
    uint16_t count = (uint16_t)width * height;
    if (count == 0U || (uint16_t)x + width > LCD_WIDTH || (uint16_t)y + height > LCD_HEIGHT) return;
    lcd_select();
    lcd_set_window(x, y, (uint8_t)(x + width - 1U), (uint8_t)(y + height - 1U));
    while (count--) lcd_pixel(color);
    lcd_deselect();
}

void lcd_draw_char(uint8_t x, uint8_t y, char c, uint8_t scale, uint16_t fg, uint16_t bg)
{
    uint8_t columns[LCD_CELL_WIDTH];
    uint8_t width = (uint8_t)(LCD_CELL_WIDTH * scale), height = (uint8_t)(LCD_CELL_HEIGHT * scale);
    uint8_t row, column, repeat_x, repeat_y;
    if (scale == 0U || scale > 4U) return;
    if ((uint16_t)x + width > LCD_WIDTH || (uint16_t)y + height > LCD_HEIGHT) return;
    if (c < FONT_FIRST_CHAR || c > FONT_LAST_CHAR) c = '?';

    // 先把这个字符的 5 列字形从 Flash 读出来；第 6 列全空，是字间距
    for (column = 0; column < FONT_COLUMNS; ++column)
        columns[column] = pgm_read_byte(&font5x7[c - FONT_FIRST_CHAR][column]);
    columns[FONT_COLUMNS] = 0;

    lcd_select();
    lcd_set_window(x, y, (uint8_t)(x + width - 1U), (uint8_t)(y + height - 1U));
    // 字库按列存，屏幕按行收：外层走行，内层走列；放大就是每行、每个点各重复 scale 次
    for (row = 0; row < LCD_CELL_HEIGHT; ++row) {
        for (repeat_y = 0; repeat_y < scale; ++repeat_y) {
            for (column = 0; column < LCD_CELL_WIDTH; ++column) {
                uint16_t color = ((columns[column] >> row) & 1U) ? fg : bg;
                for (repeat_x = 0; repeat_x < scale; ++repeat_x) lcd_pixel(color);
            }
        }
    }
    lcd_deselect();
}
