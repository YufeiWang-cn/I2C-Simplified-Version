/* Timing changes exercised through the public ST API and the register model. */
#include "vl53l0x.h"
#include "vl53l0x_api.h"
#include "vl53l0x_api_core.h"
#include "sensor_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static VL53L0X_Context ctx;
#define DEV (&ctx.dev)
#define DATA ctx.dev.Data
#define TIMING DATA.DeviceSpecificParameters
#define REG(n) sensor.regs[0][n]
#define FINAL VL53L0X_SEQUENCESTEP_FINAL_RANGE
#define PRE VL53L0X_SEQUENCESTEP_PRE_RANGE
#define PRE_CLOCK VL53L0X_VCSEL_PERIOD_PRE_RANGE
#define FINAL_CLOCK VL53L0X_VCSEL_PERIOD_FINAL_RANGE
#define INVALID VL53L0X_ERROR_INVALID_PARAMS

static unsigned word(unsigned reg)
{
    return (unsigned)REG(reg) << 8 | REG(reg + 1);
}

static void boot(void)
{
    const VL53L0X_Profile original = {7, 0, 0, 0};
    sensor_reset();
    assert(VL53L0X_Open(&ctx, SENSOR_BASE, &original) == 0);
}

static unsigned transactions(void)
{
    return sensor.reads + sensor.writes;
}

static void test_final_timeout(void)
{
    VL53L0X_DeviceParameters_t snapshot = {0};
    FixPoint1616_t ms;
    uint32_t actual;
    boot();
    unsigned writes = sensor.writes;
    /* With 17579 us overhead a 1 ms final step is below the minimum. */
    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, 1U << 16) == INVALID);
    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, 0) == INVALID);
    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, UINT32_MAX) == INVALID);
    assert(VL53L0X_SetSequenceStepTimeout(DEV, PRE, 1534198) == INVALID);
    assert(VL53L0X_SetSequenceStepTimeout(DEV, VL53L0X_SEQUENCESTEP_MSRC, 15U << 16) == INVALID);
    assert(sensor.writes == writes && word(0x71) == 0x028a);

    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, 5U << 16) == 0);
    assert(sensor.writes == writes + 1 && word(0x71) == 0x018c);
    assert(TIMING.FinalRangeTimeoutMicroSecs == 4957);
    assert(VL53L0X_GetSequenceStepTimeout(DEV, FINAL, &ms) == 0);
    assert(ms == 1269U << 8);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
    assert(actual == 22536);
    assert(VL53L0X_GetDeviceParameters(DEV, &snapshot) == 0);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == 22579);
    static const unsigned expected_us[] = {8999, 12965, 17006, 20972};
    for (unsigned f = 9; f <= 21; f += 4) {
        assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, f << 16) == 0);
        assert(DATA.CurrentParameters.MeasurementTimingBudgetMicroSeconds == 17579 + 1000 * f);
        assert(VL53L0X_GetSequenceStepTimeout(DEV, FINAL, &ms) == 0);
        unsigned expected = expected_us[(f - 9) / 4];
        assert(TIMING.FinalRangeTimeoutMicroSecs == expected);
        assert(ms == ((expected * 256U + 500U) / 1000U) << 8);
    }
    assert(VL53L0X_SetDeviceParameters(DEV, &snapshot) == 0);
    assert(TIMING.FinalRangeTimeoutMicroSecs == 4957 && word(0x71) == 0x018c);

    assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 0) == 0);
    writes = sensor.writes;
    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, 10U << 16) == INVALID);
    assert(sensor.writes == writes);
    assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 1) == 0);
    assert(word(0x71) == 0x018c);
}

static void periods(uint8_t pre, uint8_t final)
{
    boot();
    assert(VL53L0X_SetVcselPulsePeriod(DEV, PRE_CLOCK, pre) == 0);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, final) == 0);
}

static int pre_us(unsigned us)
{
    return VL53L0X_SetSequenceStepTimeout(DEV, PRE, (us * 65536U + 500U) / 1000U);
}

static void test_period_boundaries(void)
{
    uint32_t actual;
    periods(12, 8);
    assert(pre_us(23360) == 0);
    assert(TIMING.FinalRangeTimeoutMicroSecs == 61);
    unsigned phase = sensor.phase;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
    assert(sensor.phase == phase + 1 && REG(0x70) == 5);
    assert(word(0x51) == 0x01ff && word(0x71) == 0x0280);
    assert(TIMING.FinalRangeTimeoutMicroSecs == 92);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0 && actual == 32960);

    periods(14, 8);
    assert(pre_us(23410) == 0);
    unsigned writes = sensor.writes;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, PRE_CLOCK, 18) == INVALID);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, PRE_CLOCK, 8) == INVALID);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 11) == INVALID);
    assert(sensor.writes == writes && REG(0x50) == 6);
    assert(word(0x51) == 0x01db && word(0x71) == 0x01dc);
    assert(TIMING.PreRangeTimeoutMicroSecs == 23436 && TIMING.FinalRangeTimeoutMicroSecs == 61);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0 && actual == 33015);
}

/* Revisit every accepted starting point near the 33 ms budget boundary.
 * Test all four targets of each VCSEL clock from the same register image. */
static void test_period_grid(void)
{
    unsigned success = 0, rejected = 0;
    for (unsigned pre = 12; pre <= 18; pre += 2) {
        for (unsigned final = 8; final <= 14; final += 2) {
            periods(pre, final);
            VL53L0X_Context seed = ctx;
            SensorModel base = sensor;
            for (unsigned us = 22700; us <= 23570; us += 10) {
                ctx = seed;
                sensor = base;
                int rc = pre_us(us);
                if (rc == INVALID) {
                    assert(sensor.writes == base.writes);
                    continue;
                }
                assert(rc == 0);
                SensorModel before = sensor;
                VL53L0X_Context saved = ctx;
                for (unsigned i = 0; i < 8; ++i) {
                    VL53L0X_VcselPeriod type = i < 4 ? PRE_CLOCK : FINAL_CLOCK;
                    unsigned period = (i < 4 ? 12 : 8) + 2 * (i % 4);
                    sensor = before;
                    ctx = saved;
                    rc = VL53L0X_SetVcselPulsePeriod(DEV, type, period);
                    if (rc == INVALID) {
                        ++rejected;
                        assert(sensor.writes == before.writes);
                        assert(sensor.phase == before.phase);
                        assert(!memcmp(sensor.regs, before.regs, sizeof sensor.regs));
                        assert(TIMING.PreRangeTimeoutMicroSecs ==
                               saved.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs);
                        assert(TIMING.FinalRangeTimeoutMicroSecs ==
                               saved.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs);
                    } else {
                        ++success;
                        assert(rc == 0);
                        assert(REG(i < 4 ? 0x50 : 0x70) == period / 2 - 1);
                        assert(sensor.phase == before.phase + 1);
                        assert(REG(1) == before.regs[0][1] && sensor.page == 0);
                    }
                    uint32_t actual;
                    unsigned pre_time = TIMING.PreRangeTimeoutMicroSecs;
                    unsigned final_time = TIMING.FinalRangeTimeoutMicroSecs;
                    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
                    assert(pre_time == TIMING.PreRangeTimeoutMicroSecs);
                    assert(final_time == TIMING.FinalRangeTimeoutMicroSecs && final_time > 0);
                    assert(DATA.CurrentParameters.MeasurementTimingBudgetMicroSeconds == 33000);
                }
            }
        }
    }
    assert(success == 9356 && rejected == 44);
}

static void test_sequence_failure(void)
{
    periods(12, 14);
    assert(pre_us(23000) == 0);
    for (int enable = 0; enable <= 1; ++enable) {
        SensorModel before = sensor;
        VL53L0X_Context saved = ctx;
        unsigned start = transactions();
        assert(VL53L0X_SetSequenceStepEnable(DEV, PRE, enable) == 0);
        unsigned count = transactions() - start;
        assert(sensor.writes == before.writes + 2);
        SensorModel after = sensor;
        VL53L0X_Context success = ctx;
        for (unsigned n = 1; n <= count; ++n) {
            sensor = before;
            ctx = saved;
            sensor.fail_at = start + n;
            assert(VL53L0X_SetSequenceStepEnable(DEV, PRE, enable) ==
                   VL53L0X_ERROR_CONTROL_INTERFACE);
            assert(ctx.dev.io_error == I2C_WYF_NACK && transactions() == start + n);
            /* Inspect the raw model without clearing the latched error. */
            assert(!(REG(1) & 0x40) ||
                   VL53L0X_decode_timeout((uint16_t)word(0x71)) >
                   VL53L0X_decode_timeout((uint16_t)word(0x51)));
            assert(REG(1) == (n == count && !enable ? 0xa8 : before.regs[0][1]));
            unsigned raw = enable && n != count ? 0x01e2 : 0x01ff;
            assert(word(0x71) == raw);
            assert(DATA.SequenceConfig == saved.dev.Data.SequenceConfig);
            assert(TIMING.PreRangeTimeoutMicroSecs ==
                   saved.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs);
            assert(TIMING.FinalRangeTimeoutMicroSecs ==
                   saved.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs);
        }
        ctx = success;
        sensor = after;
    }
}

static void test_external_sequence(void)
{
    uint32_t actual;
    boot();
    /* The calibration following a VCSEL change must restore the live
     * sequence, even if an external register write bypassed the cache. */
    REG(1) = 0xa8;
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
    assert(actual == 29944 && DATA.SequenceConfig == 0xa8);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
    assert(REG(1) == 0xa8 && TIMING.PreRangeTimeoutMicroSecs == 0);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
    assert(TIMING.PreRangeTimeoutMicroSecs == 0);
    assert(DATA.CurrentParameters.MeasurementTimingBudgetMicroSeconds == 29944);
}

static void test_phase_timeout(void)
{
    for (int irq = 0; irq <= 1; ++irq) {
        boot();
        sensor.stuck = !irq;
        sensor.stuck_irq = irq;
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) ==
               (irq ? VL53L0X_ERROR_INTERRUPT_NOT_CLEARED : VL53L0X_ERROR_TIME_OUT));
        assert(ctx.dev.io_error == 0 && REG(1) == 0xe8 && REG(0) == 0);
        sensor.stuck = sensor.stuck_irq = 0;
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
        assert(REG(1) == 0xe8 && DATA.SequenceConfig == 0xe8);
        uint32_t actual;
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
        assert(actual > 32000 && actual < 34000);
        assert(TIMING.PreRangeTimeoutMicroSecs > 0 && TIMING.FinalRangeTimeoutMicroSecs > 0);
    }
}

static void test_vcsel_io(void)
{
    periods(12, 8);
    SensorModel before = sensor;
    VL53L0X_Context saved = ctx;
    for (unsigned i = 0; i < 2; ++i) {
        VL53L0X_VcselPeriod type = i ? PRE_CLOCK : FINAL_CLOCK;
        sensor = before;
        ctx = saved;
        unsigned start = transactions();
        assert(VL53L0X_SetVcselPulsePeriod(DEV, type, 14) == 0);
        unsigned count = transactions() - start;
        for (unsigned n = 1; n <= count; ++n) {
            sensor = before;
            ctx = saved;
            sensor.fail_at = start + n;
            assert(VL53L0X_SetVcselPulsePeriod(DEV, type, 14) == VL53L0X_ERROR_CONTROL_INTERFACE);
            assert(ctx.dev.io_error == I2C_WYF_NACK && transactions() == start + n);
        }
    }
}

int main(void)
{
    test_final_timeout();
    test_period_boundaries();
    test_period_grid();
    test_sequence_failure();
    test_external_sequence();
    test_phase_timeout();
    test_vcsel_io();
    puts("PASS: direct final timeout, 9400 VCSEL switches, pre-range and phase I/O failures");
    return 0;
}
