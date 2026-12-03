#include <avr/io.h>
#include <avr/pgmspace.h>
#include "config.h"
#include "lcd.h"
#include "font5x7.h"

// 引脚在 config.h。SPI 的设置和屏幕的上电命令序列在 system_init.c。
#define CMD_CASET 0x2A // 设置列范围
#define CMD_RASET 0x2B // 设置行范围
#define CMD_RAMWR 0x2C // 之后的数据是像素

// 发一个字节并等它发完。8 MHz 时钟下一个字节 1 微秒，不需要超时。
// inline：一屏有上万个字节要发，把函数体直接展开到调用处，省掉每个字节一次调用和返回的时间。
static inline void spi_write(uint8_t value)
{
    SPDR0 = value;
    while (!(SPSR0 & (1 << SPIF))) { }
}

void lcd_select(void)   { PORTB &= (uint8_t)~(1 << LCD_CS); }
void lcd_deselect(void) { PORTB |= (1 << LCD_CS); }

void lcd_command(uint8_t command)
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

void lcd_data(uint8_t value) { spi_write(value); }

void lcd_fill_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height, uint16_t color)
{
    uint16_t count = (uint16_t)width * height;
    if (count == 0U || (uint16_t)x + width > LCD_WIDTH || (uint16_t)y + height > LCD_HEIGHT) return;
    lcd_select();
    lcd_set_window(x, y, (uint8_t)(x + width - 1U), (uint8_t)(y + height - 1U));
    while (count--) lcd_pixel(color);
    lcd_deselect();
}

void lcd_draw_cells(uint8_t x, uint8_t y, const uint16_t *colors, uint8_t count, uint8_t cell)
{
    uint8_t i, repeat_x, repeat_y;
    uint16_t width = (uint16_t)count * cell;
    if (width == 0U || (uint16_t)x + width > LCD_WIDTH || (uint16_t)y + cell > LCD_HEIGHT) return;
    lcd_select();
    lcd_set_window(x, y, (uint8_t)(x + width - 1U), (uint8_t)(y + cell - 1U));
    // 屏幕按行收像素：这一排方格的每一行像素都是同一串颜色，每个颜色横向重复 cell 次
    for (repeat_y = 0; repeat_y < cell; ++repeat_y)
        for (i = 0; i < count; ++i)
            for (repeat_x = 0; repeat_x < cell; ++repeat_x) lcd_pixel(colors[i]);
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
