#ifndef GAITSENSE_LCD_H
#define GAITSENSE_LCD_H

#include <stdint.h>
#include <stdbool.h>

/*
 屏幕画图，横屏 160 x 128（Adafruit 358，1.8 寸，控制芯片 ST7735R）。
 引脚在 config.h；SPI 设置和上电命令序列在 system_init.c，内容与 Lab 4 相同。区别在画图方式：
 这里没有“画满整屏”或“画一个点”的函数，只有画一小块矩形和画一个字符，
 调用的人自己保证每次画的面积小（见 LCD_CHUNK_PIXELS），主循环才不会被卡住。
 */

#define LCD_WIDTH        160U
#define LCD_HEIGHT       128U
#define LCD_CELL_WIDTH   6U   // 一个字符格：5 列字形 + 1 列间距
#define LCD_CELL_HEIGHT  8U
#define LCD_CHUNK_PIXELS 640U // 主循环里一次最多画这么多像素（约 2 ms）

// RGB565 颜色：高 5 位红，中 6 位绿，低 5 位蓝
#define LCD_BLACK 0x0000U
#define LCD_WHITE 0xFFFFU
#define LCD_GREY  0x9D14U // 标签
#define LCD_LINE  0x39E8U // 分隔线、进度条底色
#define LCD_GREEN 0x3EF0U
#define LCD_BLUE  0x4E1EU
#define LCD_AMBER 0xFDA9U
#define LCD_RED   0xFA8AU

void lcd_fill_rect(uint8_t x, uint8_t y, uint8_t width, uint8_t height, uint16_t color);
// 在 (x, y) 画一个字符格，scale 是放大倍数（1 到 4），背景一起画，所以不用先擦
void lcd_draw_char(uint8_t x, uint8_t y, char c, uint8_t scale, uint16_t fg, uint16_t bg);
// 画一排小方格，从 (x, y) 向右排 count 个，每格 cell x cell 像素，颜色依次取 colors[]。
// 压力热力图用它一行一行地画；每格颜色不同，所以不能用 lcd_fill_rect。
void lcd_draw_cells(uint8_t x, uint8_t y, const uint16_t *colors, uint8_t count, uint8_t cell);

// 下面四个只给 system_init.c 发上电命令序列用，画图不要直接调用
void lcd_select(void);              // 拉低片选
void lcd_deselect(void);
void lcd_command(uint8_t command);  // 发一个命令字节
void lcd_data(uint8_t value);       // 发一个数据字节

#endif
