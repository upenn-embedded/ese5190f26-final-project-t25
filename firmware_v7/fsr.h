#ifndef GAITSENSE_FSR_H
#define GAITSENSE_FSR_H

#include <stdbool.h>
#include <stdint.h>

/* 8 FSRs, 4 per foot.
 * Sensors 0-3: left foot on ADC0-3 (PC0-PC3).
 * With FSR_SWAP_LEFT_HEEL_TOE=1 (MVPdemo), logical heel/toe use ADC3/ADC0.
 * Sensors 4-7: right foot on ADC4-7 (PC4, PC5, PE2, PE3).
 * With FSR_SWAP_RIGHT_HEEL_TOE=1, logical right heel/toe use ADC7/ADC4.
 * Order within each foot: heel, medial forefoot, lateral forefoot, big toe.
 */
#ifndef FSR_COUNT
#define FSR_COUNT 8
#endif
/* V6 (2026-12-02): the right insole is wired like the left one, with the heel on
 * ADC7 (PE3) and the big toe on ADC4 (PC4). Set to 0 if it is rewired in order.
 */
#ifndef FSR_SWAP_RIGHT_HEEL_TOE
#define FSR_SWAP_RIGHT_HEEL_TOE 1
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

/* V6 (2026-12-03): contact detection works on ADC counts above the unloaded reading, exactly as in
 * the team repository; only the displayed loads are in conductance units (see fsr.c). */
#define FSR_ON_THRESHOLD 40      /* ADC counts above baseline: contact starts */
#define FSR_OFF_THRESHOLD 20     /* ADC counts above baseline: contact ends */
#define FSR_DEBOUNCE_SAMPLES (1U + 20U / FSR_PERIOD_MS) /* 20 ms from the first sample */
#define FSR_LIFTOFF_DIV 4        /* lift-off below 1/4 of the step's peak load */
#define FSR_REARM_DIV 8          /* new contact must rise 1/8 of last peak above swing minimum */
/* V6 (2026-12-03): with no contact for this long after a lift-off, the rise needed drops to
 * FSR_ON_THRESHOLD. Before, one very hard step left light steps undetected for good. */
#define FSR_REARM_TIMEOUT_MS 3000U
#define FSR_MAX_CYCLE_MS 3000    /* longer cycles (standing still) are ignored */
#define FSR_CAL_SAMPLES (1000U / FSR_PERIOD_MS)
#define FSR_CAL_MAX_BASELINE 450 /* higher means the sensor is loaded; V6 (2026-12-03): raised from 100 */

typedef struct {
    /* Results */
    uint16_t load[FSR_PER_FOOT]; /* conductance above the unloaded value: proportional to force, 0..9993, not newtons */
    uint16_t total;              /* sum of this foot's loads */
    bool contact;                /* foot on the ground */
    uint16_t cycle_ms;           /* last complete gait cycle */
    uint16_t stance_ms;          /* V7: swing_ms removed; only the serial F line reported it */

    /* Internal state. peak, last_peak and swing_min are in ADC counts above the unloaded readings,
     * summed over the foot's four sensors - not in the conductance units of load[] and total. */
    uint8_t count;      /* samples the opposite state has been seen */
    uint32_t first_ms;  /* time of the first of those samples */
    uint32_t ic_ms;     /* last initial contact */
    uint32_t to_ms;     /* last lift-off */
    bool have_ic;
    bool have_to;
    uint16_t peak;      /* highest sum in this stance */
    uint16_t last_peak; /* highest sum in the previous stance */
    uint16_t swing_min; /* lowest sum since lift-off */
} fsr_foot_t;

typedef struct {
    uint16_t raw[FSR_COUNT];
    fsr_foot_t foot[2];
    uint8_t left_pct; /* left foot's share of both feet, %; 0 when no load */
} fsr_data_t;

typedef enum { FSR_CAL_IDLE, FSR_CAL_RUNNING, FSR_CAL_READY, FSR_CAL_FAILED } fsr_cal_state_t;

/* The ADC and the sensor pins are set up in system_init.c. */
void fsr_cal_start(void);
void fsr_cal_abort(void);
fsr_cal_state_t fsr_cal_state(void);
/* After FSR_CAL_FAILED: the sensor (0..FSR_COUNT-1, logical order) whose unloaded reading was above
 * FSR_CAL_MAX_BASELINE. This is the only reason zeroing can fail. */
uint8_t fsr_cal_failed_sensor(void);
/* The unloaded ADC reading of one sensor from the last zeroing (0 before any zeroing). The SD card
 * recorder stores these so that the PC can turn raw readings into loads. */
uint16_t fsr_baseline(uint8_t sensor);

/* Call every FSR_PERIOD_MS. Also advances nonblocking calibration when running.
 * Raw readings remain available before calibration; gait updates require READY. */
void fsr_update(uint32_t now_ms, fsr_data_t *data);
/* Break partial gait cycles after a long pause in sampling. Does not affect a running zeroing. */
void fsr_sample_gap(fsr_data_t *data);

#endif
