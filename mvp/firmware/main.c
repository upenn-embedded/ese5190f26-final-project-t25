#include "board.h"
#include "timebase.h"
#include "uart_log.h"
#include "imu_service.h"
#include "calibration.h"
#include "gait_detect.h"
#include "fsr_service.h"
#include "buttons.h"
#include "ui.h"

#define LOG_FRAME_RESERVE 200U // 串口发送缓冲至少要有 200 字节空位才去取新样本（S+B+G+P 四行实际最长约 185 字节）

/*
 一帧 IMU 数据的旅程
1.  LSM6DSO 每 ~9.7 ms 产生一组陀螺+加速度，放进自己的 FIFO。
2.  main 循环调用 imu_service()，它通过 twi（TWI1，PE0/PE1）读 FIFO 状态和数据字。
3.  凑齐一对（陀螺 + 加速度）就填好一个 imu_frame_t 返回 true。
4.  calibration_process_frame() 把原始陀螺值喂给零偏算法；校准完成后算出 mdps。
5.  log_raw_sample() 和 calibration_log_frame() 把结果写进串口环形缓冲，中断在后台一个字节一个字节发出去。
6.  gait_process_frame() 用原始 gz、ay 做步态检测，确认到离地/摆动峰/触地就输出一行 G，
    每完成一个步态周期再输出一行 P（周期、支撑期、摆动期）。
7.  ui_on_frame() 记下这一帧给屏幕用；ui_service() 每轮循环画一小块屏幕，画不完的下一轮接着画。

 压力传感器：fsr_service() 每 10 ms 读一轮 8 个通道（PC0-PC5、PE2、PE3），输出一行 F。
 它和 IMU 各走各的，互不等待；两边的结果靠时间戳 t_ms 对齐。

 按钮：buttons_service() 去抖并分辨短按/长按，ui_button() 执行对应的操作并输出一行 #U。
 串口命令：c 校准陀螺零偏，f 记压力零点，x 中止。
 */

int main(void)
{
    imu_frame_t frame; // 存放一帧 IMU 数据的结构体
    uint32_t now; // 本轮循环的当前毫秒数
    uint8_t command;  // 从串口收到的单字节命令
    button_event_t button; // 本轮循环的按钮事件
    uint8_t boot_clkpr = board_initialize();  // 初始化所有外设，定时器，串口，i2c，按钮引脚
    log_startup(boot_clkpr);// 输出第一行 #C：版本号、F_CPU、CLKPR、波特率
    while (!time_has_elapsed(0, 100U)) { } //忙等到上电后第 100 ms（起点是 0，即开机时刻）
    calibration_log_configuration(); // 输出校准参数 #C 和 B 行表头 #B
    while (!time_has_elapsed(0, 120U)) { }
    gait_log_configuration(); // 输出步态检测参数 #C 和 G、P 行表头（等上面两行发完再发，免得缓冲放不下）
    while (!time_has_elapsed(0, 140U)) { }
    ui_log_configuration(); // 输出界面参数 #C
    while (!time_has_elapsed(0, 160U)) { }
    fsr_log_configuration(); // 输出压力传感器参数 #C
    ui_initialize(); // 初始化屏幕并显示第一页，约 0.9 s；这时 IMU 还没启动，等一会儿没有影响
    imu_initialize();// 安排“立刻去配置传感器”
    fsr_service_initialize();// 初始化 ADC；放在屏幕初始化之后，10 ms 的节拍从这里算起

    while (1) {
        now = time_now_ms();  // 取当前时间

        if (uart_read_command(&command))
        {
            if (command == 'f' || command == 'F') {
                fsr_service_start_calibration();// 记压力零点
            } else {
                calibration_command(command, now);// 收到 c/x 就启动/中止陀螺校准
                if (command == 'x' || command == 'X') fsr_service_abort_calibration();
            }
        }
        button = buttons_service(now);// 读按钮
        if (button != BUTTON_NONE)
        {
            ui_button(button, now);// 翻页、开始/停止、清零、校准，并打印 #U 行
        }
        fsr_service(now);// 到 10 ms 就读一轮压力，打印 F 行（不等串口缓冲）
        calibration_service(time_now_ms());// 校准状态变了就打印 #K 行

        if (log_tx_free() >= LOG_FRAME_RESERVE && imu_service(&frame)) // 缓冲够空且拿到一帧，
        {
            calibration_process_frame(&frame); // 喂给校准算法，必要时算 mdps
            log_raw_sample(&frame); // 打印 S 行
            calibration_log_frame(&frame);// 每 10 帧打印一次 B 行
            gait_process_frame(&frame);// 步态检测，有事件打印 G 行，周期完成打印 P 行
            ui_on_frame(&frame);// 记下 IMU 状态和 gz、ay 给屏幕用
            if (frame.io_error != IO_OK)
            {
                log_imu_error(frame.io_error);// 这帧是错误帧就再打印 #E
            }
        }

        ui_service(now);// 画屏幕：每次最多画一小块（约 2 ms 以内）
    }
}
