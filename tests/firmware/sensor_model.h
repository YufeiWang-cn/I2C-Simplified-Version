#ifndef TEST_SENSOR_MODEL_H
#define TEST_SENSOR_MODEL_H

#include <stdint.h>

#define SENSOR_BASE   0x40000000U
#define SENSOR_B_BASE 0x40010000U

/* Deterministic register fixture for ST's single-shot API. */
typedef struct {
    uint16_t distance_mm, signal, ambient;
    const uint16_t *samples;
    const uint16_t *sample_spads_q8; /* Optional, paired with samples. */
    unsigned sample_count, invalid_from;
    int invalid, stuck, io_error; /* Signal failure, never ready, bus error. */
    int stuck_nvm, stuck_start, stuck_irq, fail_low_byte, range_error;
    unsigned reads, writes, nvm_reads, vhv, phase, spad_samples;
    unsigned starts, clears, result_bursts, nonzero_xtalk_writes;
    unsigned start_busy, start_polls, fail_at, version_checks, recoveries;
    uint32_t version;
    int pending, spad_exact, probe_error, recover_error;
    int no_reference;
    int apply_offset; /* Opt in to the simplified offset model for ranging. */
    uint8_t nvm_spads, corrupt_reg, corrupt_value;
    uint8_t page, regs[8][256];
} SensorModel;

extern SensorModel sensor, sensor_b;
void sensor_reset(void);

#endif
