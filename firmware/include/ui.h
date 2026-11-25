#ifndef GAITSENSE_UI_H
#define GAITSENSE_UI_H

#include "imu_service.h"
#include "buttons.h"

/*
 屏幕界面，六页，A 短按翻页，A 长按把画面转 180 度：
   Live    实时相位（Stance / Swing）、步数、步频、上一个周期
   Stats   本次统计：步数、周期数、平均周期、平均支撑期占比、漏检次数
   Sensor  校准状态和进度、采样率、错误计数、gz / ay 实时值
   FSR     两只脚各四个压力读数、是否着地、上一个周期
   Mode    离线/电脑模式；B 短按切换，长按离线；电脑心跳超时自动离线
   Pacing  目标步频 60–180 步/分钟；B 短按加 10，到顶回到 60；B 长按启动/停止振动
 B 在前两页：短按开始/停止统计，长按清零；在 Sensor 页：短按开始校准，长按中止；
 在 FSR 页：短按记压力零点（两只脚先离地），长按中止。

 界面通过应用控制接口发出校准和电机命令。ui_service() 每次调用最多画一小块
（一个字符或一条不超过 LCD_CHUNK_PIXELS 的矩形），所以不会长时间占住主循环。
 */

void ui_log_configuration(void);                    // 输出界面参数 #C
void ui_initialize(void);                           // 初始化屏幕（约 0.9 s）并显示第一页
void ui_button(button_event_t event, uint32_t now); // 处理一个按钮事件，并输出一行 #U
void ui_on_frame(const imu_frame_t *frame);         // 每拿到一帧 IMU 数据调用一次
void ui_service(uint32_t now);                      // 主循环每轮调用一次

#endif
