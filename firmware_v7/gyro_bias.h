#ifndef GAITSENSE_GYRO_BIAS_H
#define GAITSENSE_GYRO_BIAS_H

#include <stdint.h>

#define GB_SETTLE_MS       UINT32_C(3000)
#define GB_COLLECT_MS      UINT32_C(5000)
#define GB_MAX_GAP_MS      30U
#define GB_GYRO_ABS_RAW    143 /* 5 dps at 35 mdps/LSB (1000 dps range); was 86 = 3 dps */

typedef enum { 
    GB_IDLE, GB_SETTLE, GB_COLLECT, GB_READY, GB_FAILED
} gb_state_t;

typedef enum {
    GB_NONE, GB_GYRO_MOTION, GB_GAP, GB_IO, GB_ABORT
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
    *g = (gyro_bias_t){0};
    g->started_ms = now;
    g->state = GB_SETTLE;
}

static inline void gb_fail(gyro_bias_t *g, gb_reason_t reason)
{
    g->state = GB_FAILED;
    g->reason = reason;
}

static inline int32_t gb_elapsed(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b);
}

static inline void gb_push(gyro_bias_t *g, uint32_t now, const int16_t gyro[3])
{
    uint8_t i;
    if (g->state == GB_SETTLE && gb_elapsed(now, g->started_ms) >= (int32_t)GB_SETTLE_MS)
        g->state = GB_COLLECT;
    if (g->state != GB_COLLECT) return;
    if (g->n != 0U && gb_elapsed(now, g->last_ms) > (int32_t)GB_MAX_GAP_MS) {
        gb_fail(g, GB_GAP);
        return;
    }
    for (i = 0; i < 3U; ++i) {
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
    if (gb_elapsed(now, g->first_ms) < (int32_t)GB_COLLECT_MS) return;
    
    for (i = 0; i < 3U; ++i)
        g->bias_q8[i] = g->sum[i] * INT32_C(256) / g->n;
    g->state = GB_READY;
}

static inline int32_t gb_correct_mdps(const gyro_bias_t *g, uint8_t axis, int16_t raw)
{
    int32_t delta_q8 = (int32_t)raw * INT32_C(256) - g->bias_q8[axis];
    return delta_q8 * INT32_C(35) / INT32_C(256); /* 35 mdps/LSB at 1000 dps */
}

#endif
