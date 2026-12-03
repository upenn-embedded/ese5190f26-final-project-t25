#ifndef GAITSENSE_UI_H
#define GAITSENSE_UI_H

#include "imu_service.h"
#include "buttons.h"

/*
 屏幕界面，六页，A 短按翻页（A 长按没有作用）：
   Live    实时相位（Stance / Swing）、步数、步频、上一个周期
   Stats   本次统计：步数、周期数、平均周期、平均支撑期占比、漏检次数
   Sensor  校准状态和进度、采样率、错误计数、gz / ay 实时值
   FSR     两只脚各四个压力读数、是否着地、上一个周期
   Pacing  目标步频 60–180 步/分钟；B 短按加 10，到顶回到 60；B 长按启动/停止振动
   Record  把数据录到 SD 卡；B 长按开始/停止。卡上有别的数据时要再长按一次确认覆盖，短按取消
 B 在前两页：短按开始/停止统计，长按清零；在 Sensor 页：短按开始校准，长按中止；
 在 FSR 页：短按记压力零点（两只脚先离地）；长按在“数字”和“压力热力图”两个画面之间切换，
 正在记零点时长按是中止。热力图里只有每只脚 4 个传感器的位置是实测值，其余颜色是插值估算的。

 V7 去掉了串口：没有 Mode（离线/电脑）页，按键也不再输出 #U 行。
 界面通过应用控制接口（app_control.h）发出校准和电机命令。ui_service() 每次调用最多画一小块
（一个字符或一条不超过 LCD_CHUNK_PIXELS 的矩形），所以不会长时间占住主循环。
 */

void ui_initialize(void);                           // 屏幕初始化之后调用一次：安排画出第一页
void ui_button(button_event_t event, uint32_t now); // 处理一个按钮事件
void ui_on_frame(uint8_t channel, const imu_frame_t *frame);
void ui_service(uint32_t now);                      // 主循环每轮调用一次

#endif
