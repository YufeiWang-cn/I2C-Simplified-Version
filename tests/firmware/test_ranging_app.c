/* Run the board application unchanged. Only the application's inter-round
 * delay drives this script. ST's internal delays stay in sensor_model.c. */
#include "vl53l0x.h"
#include "board_config.h"
#include "sensor_model.h"
#include "xil_printf.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>

int ranging_main(void);

void xil_printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

#if (WYF_MODE) == WYF_RANGE
static unsigned rounds;

#ifdef TEST_DISABLED_CHANNEL
#include "vl53l0x_api.h"

/* Disable the final step on the first bus before its first conversion. */
int sample_with_disabled_channel(VL53L0X_Context *ctx, VL53L0X_Reading *reading)
{
    static VL53L0X_Context *first;
    if (!first) {
        first = ctx;
        assert(VL53L0X_SetSequenceStepEnable(&ctx->dev,
            VL53L0X_SEQUENCESTEP_FINAL_RANGE, 0) == 0);
    } else {
        assert(ctx != first);
    }
    return VL53L0X_Sample(ctx, reading);
}
#endif

void app_delay(unsigned int usec)
{
    assert(usec == 100000U);
    ++rounds;
    assert(rounds <= 13);
    if (rounds == 1) {
        /* Profile restored only on channel 0, after a recoverable probe. */
        assert(sensor.recoveries == 1 && !sensor.spad_samples);
        assert(!sensor_b.recoveries && sensor_b.spad_samples);
        assert(sensor.regs[0][0x28] == 0 && sensor.regs[0][0x29] == 2);
        assert(sensor.regs[0][0x20] == 0 && sensor.regs[0][0x21] == (1093 >> 3));
        assert(sensor_b.regs[0][0x28] == 0 && sensor_b.regs[0][0x29] == 0);
        assert(sensor_b.regs[0][0x20] == 0 && sensor_b.regs[0][0x21] == 0);
    }
    if (rounds == 5)
        sensor.invalid = 1;
    if (rounds == 10) {
        sensor.invalid = 0;
        sensor.distance_mm = 899;
    }
    if (rounds == 11)
        sensor.io_error = I2C_WYF_NACK;
    if (rounds == 13)
        sensor_b.io_error = I2C_WYF_NACK;
}
#endif

int main(void)
{
    sensor_reset();
#if (WYF_MODE) == WYF_OFFSET
    uint16_t shots[50];
    for (unsigned i = 0; i < 50; ++i)
        shots[i] = i % 2 ? 99 : 100;
    sensor.samples = shots;
    sensor.sample_count = 50;
#elif (WYF_MODE) == WYF_XTALK
    sensor.apply_offset = 1;
    sensor.distance_mm = 559; /* 560 mm with the restored offset. */
#endif
#if defined(TEST_CALIBRATION_STARTUP_FAILURE)
    sensor.io_error = I2C_WYF_NACK;
    assert(ranging_main() == 1);
    assert(sensor.reads && !sensor.writes && !sensor.starts);
#elif (WYF_MODE) != WYF_RANGE
    assert(ranging_main() == 0);
    assert(sensor.starts == 50);
#elif defined(TEST_MIXED_STARTUP)
    /* First sensor NACKs. Only the second reaches the invalid filter. */
    sensor.io_error = I2C_WYF_NACK;
    assert(ranging_main() == 1);
    assert(!rounds && !sensor.starts && !sensor_b.starts);
    assert(sensor.reads && !sensor.writes && sensor_b.reads && sensor_b.writes);
#elif defined(TEST_DUPLICATE_BASE) || defined(TEST_INVALID_FILTER)
    assert(ranging_main() == 1);
    assert(!rounds && !sensor.starts && !sensor_b.starts);
    assert(!sensor_b.reads && !sensor_b.writes);
#ifdef TEST_DUPLICATE_BASE
    assert(!sensor.reads && !sensor.writes);
#else
    assert(sensor.reads && sensor.writes); /* Channel 0 opened before filter setup. */
#endif
#else
    sensor.probe_error = I2C_WYF_BUS_TIMEOUT;
    sensor.apply_offset = 1;
    sensor.distance_mm = 99;
    sensor_b.distance_mm = 300;
    assert(ranging_main() == 1); /* Stops only after both channels fail. */
#ifdef TEST_DISABLED_CHANNEL
    assert(rounds == 13 && !sensor.starts && sensor_b.starts == 13);
#else
    assert(rounds == 13 && sensor.starts == 11 && sensor_b.starts == 13);
#endif
#endif
    return 0;
}
