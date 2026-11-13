#ifndef GAITSENSE_GYRO_BIAS_H
#define GAITSENSE_GYRO_BIAS_H

/* 整数流式零偏估计：只由明确的校准请求启动。
 * Use state == GB_READY before consuming bias/corrected data.
 */
#include <stdint.h>

#define GB_SETTLE_MS       UINT32_C(3000)
#define GB_COLLECT_MS      UINT32_C(5000)
#define GB_MAX_GAP_MS      20U
#define GB_GYRO_ABS_RAW    171 /* 每个样本每轴 |raw| 上限，约 3 dps */

typedef enum { GB_IDLE, GB_SETTLE, GB_COLLECT, GB_READY, GB_FAILED } gb_state_t;
typedef enum {
    GB_NONE, GB_GYRO_MOTION, GB_GAP, GB_ABORT
} gb_reason_t;

typedef struct {
    gb_state_t state;
    gb_reason_t reason;
    uint16_t n;
    uint32_t started_ms, first_ms, last_ms;
    int32_t bias_q8[3];
    int32_t sum[3];
} gyro_bias_t;

static inline void gb_start(gyro_bias_t *g, uint32_t now)
{
    *g = (gyro_bias_t){0}; /* 全部清零：state=GB_IDLE，reason=GB_NONE，n=0 */
    g->started_ms = now;
    g->state = GB_SETTLE;
}

static inline void gb_fail(gyro_bias_t *g, gb_reason_t reason)
{
    g->state = GB_FAILED; /* bias_q8 只在 GB_READY 时被读取，这里不用清零。 */
    g->reason = reason;
}

/* 每个窗口样本都参与检查；坏样本使整次失败，不筛点、不自动重启。 */
static inline void gb_push(gyro_bias_t *g, uint32_t now, const int16_t gyro[3])
{
    uint8_t i;
    /* 放稳3秒后，由第一帧有效数据开始采集；无符号时间差支持计时回绕。 */
    if (g->state == GB_SETTLE && (uint32_t)(now - g->started_ms) >= GB_SETTLE_MS)
        g->state = GB_COLLECT;
    if (g->state != GB_COLLECT) return;
    if (g->n != 0U && (uint32_t)(now - g->last_ms) > GB_MAX_GAP_MS) {
        gb_fail(g, GB_GAP);
        return;
    }
    for (i = 0; i < 3U; ++i) {
        /* Compare before abs, safe even for gyro=-32768. */
        if (gyro[i] < -GB_GYRO_ABS_RAW || gyro[i] > GB_GYRO_ABS_RAW) {
            gb_fail(g, GB_GYRO_MOTION);
            return;
        }
    }
    if (g->n == 0U) g->first_ms = now;
    for (i = 0; i < 3U; ++i)
        g->sum[i] += (int32_t)gyro[i];
    ++g->n;
    g->last_ms = now;
    if ((uint32_t)(now - g->first_ms) < GB_COLLECT_MS) return;
    /* 窗口结束：三轴均值即零偏，以 rawLSB/256 保存，整数除法向零截断；
     * 当前采样速率与5秒窗口下，sum*256可用int32_t保存。 */
    for (i = 0; i < 3U; ++i)
        g->bias_q8[i] = g->sum[i] * INT32_C(256) / g->n;
    g->state = GB_READY;
}

/* 只在 state == GB_READY 时调用，axis 为 0..2。 */
static inline int32_t gb_correct_mdps(const gyro_bias_t *g, uint8_t axis, int16_t raw)
{
    int32_t delta_q8 = (int32_t)raw * INT32_C(256) - g->bias_q8[axis];
    return delta_q8 * INT32_C(35) / INT32_C(512);
}

#endif
