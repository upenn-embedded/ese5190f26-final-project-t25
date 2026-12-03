#ifndef GAITSENSE_RECORDER_H
#define GAITSENSE_RECORDER_H

#include <stdint.h>
#include <stdbool.h>
#include "fsr.h"
#include "imu_service.h"

/*
 把数据录到 SD 卡上。卡不带文件系统，整张卡归这个固件用：

   扇区 0      卡头：标记 "GAITSENS"、格式版本、第几次录制、压力零点、陀螺零偏
   扇区 1 起   数据，每个扇区 16 条记录，每条 32 字节，每次压力采样（FSR_PERIOD_MS）记一条

 一条记录（多字节的数都是低字节在前）：
   0-3    时间，毫秒（上电以来）
   4-19   8 路压力的原始 ADC 读数，各 2 字节：左脚 脚跟、前掌内侧、前掌外侧、脚趾，然后右脚同样四个
   20-21  左脚 IMU 的 gz 原始值（有符号，1 = 35 mdps）   22-23  左脚 ay 原始值（有符号，1 = 0.244 mg）
   24-25  右脚 gz                                        26-27  右脚 ay
   28     标志位：bit0 左脚着地（压力） bit1 右脚着地 bit2 左脚摆动期（IMU） bit3 右脚摆动期
                  bit4 压力已记零点   bit5 上一条记录之后左脚 IMU 来过新数据   bit6 右脚 IMU 来过新数据
   29     开始录制以来丢掉的记录数（卡太慢来不及写时会丢；到 255 封顶）
   30     第几次录制（和卡头里的一样）
   31     固定是 0xA5
 电脑上用 read_sd_card.py 读。它靠 30、31 两个字节判断数据到哪里结束，所以录制中途断电也能读出已写的部分。

 每次开始录制都从扇区 1 重新写，上一次的数据会被覆盖：录新的之前要先把旧的读到电脑里。
 卡上原来如果有文件系统（比如相机用过的卡），开始录制会把它破坏掉，所以第一次用一张卡时要在屏幕上再确认一次。
 */

#define RECORD_SIZE   32U
#define RECORD_MARKER 0xA5U

typedef enum {
    RECORDER_OFF,
    RECORDER_CONFIRM,   // 卡上有别的数据，等用户确认可以覆盖
    RECORDER_RECORDING,
    RECORDER_ERROR
} recorder_state_t;

typedef enum {
    RECORDER_ERROR_NONE,
    RECORDER_ERROR_NO_CARD,   // 卡没有应答
    RECORDER_ERROR_CARD_INIT, // 卡有应答但初始化不成功
    RECORDER_ERROR_READ,
    RECORDER_ERROR_WRITE,
    RECORDER_ERROR_TOO_SLOW   // 卡连续 1 秒都在忙
} recorder_error_t;

typedef struct {
    recorder_state_t state;
    recorder_error_t error;
    uint8_t session;       // 第几次录制；0 = 上电以来还没录过
    uint32_t sectors;      // 这次（或上一次）录制已经写了多少个数据扇区
    uint16_t lost;         // 丢掉的记录数
    uint32_t started_ms;   // 开始的时刻
    uint32_t duration_ms;  // 录制结束后：录了多久
} recorder_status_t;

const recorder_status_t *recorder_status(void);

// 开始录制。会阻塞 0.1 到 1 秒左右（认卡、读写卡头）。
// 卡上不是本固件的数据时：overwrite 为 false 就进入 RECORDER_CONFIRM 等确认，为 true 就直接覆盖。
void recorder_start(uint32_t now, bool overwrite);
// 停止录制，把最后不满一个扇区的记录补齐写进卡。最多阻塞约 0.5 秒。
void recorder_stop(uint32_t now);
// 取消等待确认，或者清掉错误，回到 RECORDER_OFF
void recorder_dismiss(void);

// 主循环里调用：
void recorder_on_frame(uint8_t channel, const imu_frame_t *frame); // 每来一帧 IMU 数据
void recorder_on_sample(uint32_t now, const fsr_data_t *fsr);      // 每做完一次压力采样
void recorder_service(uint32_t now);                               // 每圈一次：缓冲满了就写一个扇区

#endif
