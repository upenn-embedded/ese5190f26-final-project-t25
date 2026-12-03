#ifndef GAITSENSE_BUTTONS_H
#define GAITSENSE_BUTTONS_H

#include <stdint.h>

/*
 两个按钮，一端接引脚，一端接地，用单片机内部上拉，所以按下时读到低电平。
   A  PD2   面板按钮没接好之前，板载按钮（PB7）也算 A
   B  PD5
 短按在松手时报告，长按在按住满 BUTTON_LONG_PRESS_MS 时报告（之后松手不再报短按）。
 */

#define BUTTON_DEBOUNCE_MS   30U
#define BUTTON_LONG_PRESS_MS 800U

typedef enum {
    BUTTON_NONE, BUTTON_A_SHORT, BUTTON_A_LONG, BUTTON_B_SHORT, BUTTON_B_LONG
} button_event_t;

void buttons_initialize(void);     // 引脚设好之后调用一次（system_init.c）
void buttons_sample(uint32_t now); // Timer1 每 5 ms 采样并入队
button_event_t buttons_take_event(void); // 主循环从队列取事件

#endif
