#ifndef TEST_SENSOR_MODEL_H
#define TEST_SENSOR_MODEL_H

#include <stdint.h>

/* Deterministic register fixture for ST's single-shot API. */
typedef struct {
    uint16_t distance_mm;
    int invalid, stuck, io_error; /* Signal failure, never ready, bus error. */
    int stuck_nvm, stuck_start, stuck_irq, fail_low_byte, range_error;
    unsigned reads, writes, nvm_reads, vhv, phase, spad_samples;
    unsigned starts, clears, sleep_us;
    uint8_t page, regs[8][256];
} SensorModel;

extern SensorModel sensor;
void sensor_reset(void);

#endif
