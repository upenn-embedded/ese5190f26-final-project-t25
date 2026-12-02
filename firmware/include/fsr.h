#ifndef GAITSENSE_FSR_H
#define GAITSENSE_FSR_H

#include <stdbool.h>
#include <stdint.h>

/* 8 FSRs, 4 per foot.
 * Sensors 0-3: left foot on ADC0-3 (PC0-PC3).
 * With FSR_SWAP_LEFT_HEEL_TOE=1 (MVPdemo), logical heel/toe use ADC3/ADC0.
 * Sensors 4-7: right foot on ADC4-7 (PC4, PC5, PE2, PE3).
 * Order within each foot: heel, medial forefoot, lateral forefoot, big toe.
 */
#ifndef FSR_COUNT
#define FSR_COUNT 8
#endif
#if FSR_COUNT != 4 && FSR_COUNT != 8
#error "FSR_COUNT must be 4 or 8"
#endif
#define FSR_FOOT_COUNT (FSR_COUNT / 4)
#define FSR_PER_FOOT 4
#define FSR_LEFT 0
#define FSR_RIGHT 1

#ifndef FSR_PERIOD_MS
#define FSR_PERIOD_MS 10U
#endif
#if FSR_PERIOD_MS != 5U && FSR_PERIOD_MS != 10U
#error "FSR_PERIOD_MS must be 5 or 10 ms"
#endif

#define FSR_ON_THRESHOLD 40      /* counts above baseline: contact starts */
#define FSR_OFF_THRESHOLD 20     /* counts above baseline: contact ends */
#define FSR_DEBOUNCE_SAMPLES (1U + 20U / FSR_PERIOD_MS) /* 20 ms from the first sample */
#define FSR_LIFTOFF_DIV 4        /* lift-off below 1/4 of the step's peak load */
#define FSR_REARM_DIV 8          /* new contact must rise 1/8 of last peak above swing minimum */
#define FSR_MAX_CYCLE_MS 3000    /* longer cycles (standing still) are ignored */
#define FSR_CAL_SAMPLES (1000U / FSR_PERIOD_MS)
#define FSR_CAL_MAX_BASELINE 100 /* higher means the sensor is loaded */

typedef struct {
    /* Results */
    uint16_t load[FSR_PER_FOOT]; /* raw - baseline (linear) */
    uint8_t pct[FSR_PER_FOOT];   /* each sensor's share of this foot, % */
    uint16_t total;              /* sum of this foot's loads */
    bool contact;                /* foot on the ground */
    uint16_t cycle_ms;           /* last complete gait cycle */
    uint16_t stance_ms;
    uint16_t swing_ms;
    bool new_cycle; /* set when cycle_ms/stance_ms/swing_ms update; caller clears */

    /* Internal state */
    uint8_t count;      /* samples the opposite state has been seen */
    uint32_t first_ms;  /* time of the first of those samples */
    uint32_t ic_ms;     /* last initial contact */
    uint32_t to_ms;     /* last lift-off */
    bool have_ic;
    bool have_to;
    uint16_t peak;      /* highest total in this stance */
    uint16_t last_peak; /* highest total in the previous stance */
    uint16_t swing_min; /* lowest total since lift-off */
} fsr_foot_t;

typedef struct {
    uint16_t raw[FSR_COUNT];
    fsr_foot_t foot[2];
    uint8_t left_pct; /* left foot's share of both feet, %; 0 when no load */
} fsr_data_t;

typedef enum { FSR_CAL_IDLE, FSR_CAL_RUNNING, FSR_CAL_READY, FSR_CAL_FAILED } fsr_cal_state_t;

void fsr_init(void);
void fsr_cal_start(void);
void fsr_cal_abort(void);
fsr_cal_state_t fsr_cal_state(void);

/* Feet off the ground. Takes about 1 s. Returns false if a sensor reads above
 * FSR_CAL_MAX_BASELINE (loaded or not connected).
 */
bool fsr_calibrate(void);
uint16_t fsr_baseline(uint8_t sensor);

/* Call every FSR_PERIOD_MS. Also advances nonblocking calibration when running.
 * Raw readings remain available before calibration; gait updates require READY. */
void fsr_update(uint32_t now_ms, fsr_data_t *data);
/* Break partial gait cycles; fail an in-progress zeroing after a missed tick. */
void fsr_sample_gap(fsr_data_t *data);

#endif
