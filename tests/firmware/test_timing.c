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

static void blocked_sample(void)
{
    VL53L0X_Reading reading = {123, 456};
    VL53L0X_RangingMeasurementData_t result = {0};
    unsigned io = transactions();
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_NOT_READY);
    assert(ctx.ready && ctx.api_status == VL53L0X_ERROR_INVALID_COMMAND);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(VL53L0X_PerformSingleMeasurement(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_StartMeasurement(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) ==
           VL53L0X_ERROR_INVALID_COMMAND);
    uint32_t count;
    uint8_t aperture;
    VL53L0X_Profile profile;
    assert(VL53L0X_PerformRefSpadManagement(DEV, &count, &aperture) ==
           VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_Offset(&ctx, 100, &profile) == VL53L0X_NOT_READY);
    assert(VL53L0X_XTalk(&ctx, 600, &profile) == VL53L0X_NOT_READY);
    assert(transactions() == io);
}

static void test_phase_recovery(void)
{
    static const int errors[] = {
        VL53L0X_ERROR_RANGE_ERROR, VL53L0X_ERROR_TIME_OUT,
        VL53L0X_ERROR_INTERRUPT_NOT_CLEARED
    };
    for (unsigned i = 0; i < 8; ++i) {
        VL53L0X_VcselPeriod type = i < 4 ? PRE_CLOCK : FINAL_CLOCK;
        unsigned pclk = (i < 4 ? 12 : 8) + 2 * (i % 4);
        for (unsigned fault = 0; fault < 3; ++fault) {
            boot();
            sensor.range_error = fault == 0;
            sensor.stuck = fault == 1;
            sensor.stuck_irq = fault == 2;
            assert(VL53L0X_SetVcselPulsePeriod(DEV, type, pclk) == errors[fault]);
            assert(ctx.dev.io_error == 0 && REG(1) == 0xe8 && REG(0) == 0);
            assert(DATA.PalState == VL53L0X_STATE_ERROR && DATA.SequenceConfig == 0xe8);
            if (!sensor.stuck_irq)
                assert(REG(0x13) == 0);
            blocked_sample();
            sensor.range_error = sensor.stuck = sensor.stuck_irq = 0;
            unsigned vhv_before = sensor.vhv, phase_before = sensor.phase;
            assert(VL53L0X_SetVcselPulsePeriod(DEV, type, pclk) == 0);
            assert(sensor.vhv == vhv_before + 1 && sensor.phase == phase_before + 1);
            assert(REG(1) == 0xe8 && DATA.SequenceConfig == 0xe8 && REG(0x13) == 0);
            assert(DATA.PalState == VL53L0X_STATE_IDLE);
            uint32_t actual;
            assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
            assert(actual > 32000 && actual < 34000);
            if (type == FINAL_CLOCK && pclk == 12)
                assert(actual == 32953);
            assert(TIMING.PreRangeTimeoutMicroSecs > 0 && TIMING.FinalRangeTimeoutMicroSecs > 0);
            /* A return code alone cannot distinguish a fresh range from an
             * accidental phase calibration in the register model. */
            VL53L0X_Reading reading;
            unsigned starts = sensor.starts, phase = sensor.phase;
            assert(VL53L0X_Sample(&ctx, &reading) == 0);
            assert(sensor.starts == starts + 1 && sensor.phase == phase);
        }
    }

    /* A range error can coincide with an uncleared interrupt. Preserve
     * the first error and never treat the previous result as a fresh IRQ. */
    boot();
    REG(1) = 0xa8;
    sensor.range_error = sensor.stuck_irq = 1;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == VL53L0X_ERROR_RANGE_ERROR);
    assert(DATA.SequenceConfig == 0xa8 && REG(1) == 0xa8 && REG(0x13) == 0x0c);
    unsigned phase = sensor.phase;
    sensor.range_error = 0;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == VL53L0X_ERROR_RANGE_ERROR);
    assert(REG(1) == 0xa8 && sensor.phase == phase);
    blocked_sample();
    sensor.stuck_irq = 0;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
    assert(REG(1) == 0xa8 && sensor.phase == phase + 1);
}

static void test_reference_recovery(void)
{
    uint8_t vhv, phase;
    VL53L0X_Reading reading;
    boot();
    sensor.range_error = 1;
    assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) == VL53L0X_ERROR_RANGE_ERROR);
    assert(REG(1) == 0xe8 && REG(0x13) == 0 && DATA.PalState == VL53L0X_STATE_ERROR);
    unsigned io = transactions();
    assert(VL53L0X_StaticInit(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_DataInit(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(transactions() == io && DATA.PalState == VL53L0X_STATE_ERROR);
    assert(VL53L0X_StopMeasurement(DEV) == 0);
    assert(VL53L0X_SetPowerMode(DEV, VL53L0X_POWERMODE_STANDBY_LEVEL1) ==
           VL53L0X_ERROR_INVALID_COMMAND);
    blocked_sample();
    sensor.range_error = 0;
    assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) == 0);
    assert(REG(1) == 0xe8 && DATA.PalState == VL53L0X_STATE_IDLE);
    unsigned starts = sensor.starts;
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && sensor.starts == starts + 1);

    /* A period change must not unlock an incomplete VHV calibration
     * by running phase alone. */
    sensor.range_error = 1;
    assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) == VL53L0X_ERROR_RANGE_ERROR);
    sensor.range_error = 0;
    unsigned vhv_before = sensor.vhv, phase_before = sensor.phase;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
    assert(sensor.vhv == vhv_before + 1 && sensor.phase == phase_before + 1);
    assert(DATA.PalState == VL53L0X_STATE_IDLE && REG(1) == 0xe8);
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && sensor.starts == starts + 2);
}

static void reject_calibration(void)
{
    uint8_t vhv, phase;
    VL53L0X_Profile profile;
    unsigned io = transactions(), start = REG(0);
    assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(VL53L0X_Refresh(&ctx) == VL53L0X_NOT_READY);
    assert(VL53L0X_Offset(&ctx, 100, &profile) == VL53L0X_NOT_READY);
    assert(VL53L0X_XTalk(&ctx, 600, &profile) == VL53L0X_NOT_READY);
    assert(transactions() == io && REG(0) == start && ctx.ready);
}

static void test_standby(void)
{
    VL53L0X_Reading reading;
    boot();
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(DEV, 1093) == 0);
    assert(VL53L0X_SetXTalkCompensationEnable(DEV, 1) == 0 && word(0x20) == 136);
    assert(VL53L0X_SetPowerMode(DEV, VL53L0X_POWERMODE_STANDBY_LEVEL1) == 0);
    blocked_sample();
    reject_calibration();
    assert(DATA.PalState == VL53L0X_STATE_STANDBY && word(0x20) == 136);
    assert(DATA.CurrentParameters.XTalkCompensationEnable == 1);
    assert(VL53L0X_SetPowerMode(DEV, VL53L0X_POWERMODE_IDLE_LEVEL1) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
}

static void continuous_frame(uint16_t mm)
{
    /* The model does not generate continuous samples. Preserve the seeded
     * return signal, ambient rate and effective SPAD count. */
    REG(0x1e) = mm >> 8;
    REG(0x1f) = mm & 0xff;
    REG(0x14) = (11 << 3) | 1;
    REG(0x13) = 4;
}

static void test_fraction_switch(void)
{
    const VL53L0X_DeviceModes modes[] = {
        VL53L0X_DEVICEMODE_CONTINUOUS_RANGING,
        VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING,
        VL53L0X_DEVICEMODE_SINGLE_RANGING
    };
    for (unsigned mode = 0; mode < 3; ++mode) {
        VL53L0X_RangingMeasurementData_t result = {0};
        boot();
        unsigned io = transactions();
        for (unsigned value = 2; value <= 255; ++value)
            assert(VL53L0X_SetRangeFractionEnable(DEV, value) == INVALID);
        assert(transactions() == io && !REG(9) && !DATA.RangeFractionalEnable);
        assert(!VL53L0X_SetInterMeasurementPeriodMilliSeconds(DEV, 100));
        assert(!VL53L0X_SetDeviceMode(DEV, modes[mode]));
        for (unsigned fraction = 0; fraction < 2; ++fraction) {
            /* The same 550 register units mean 550 mm or 137.5 mm. */
            assert(REG(9) == fraction);
            if (modes[mode] == VL53L0X_DEVICEMODE_SINGLE_RANGING) {
                sensor.distance_mm = 550;
                assert(!VL53L0X_PerformSingleMeasurement(DEV));
            } else {
                assert(!VL53L0X_StartMeasurement(DEV));
                continuous_frame(550);
                io = transactions();
                assert(VL53L0X_SetRangeFractionEnable(DEV, !fraction) ==
                       VL53L0X_ERROR_INVALID_COMMAND);
                assert(transactions() == io && REG(9) == fraction);
                assert(!VL53L0X_StopMeasurement(DEV));
            }
            assert(!VL53L0X_SetRangeFractionEnable(DEV, !fraction));
            assert(REG(9) == !fraction && word(0x1e) == 550 && REG(0x13) == 4);
            assert(!VL53L0X_GetRangingMeasurementData(DEV, &result));
            assert(!result.RangeStatus && result.RangeMilliMeter == (fraction ? 137 : 550));
            assert(result.RangeFractionalPart == (fraction ? 128 : 0));
            assert(!VL53L0X_ClearInterruptMask(DEV, 0));
        }
    }
}

static void no_public_result(void)
{
    VL53L0X_RangingMeasurementData_t result, before;
    unsigned bursts = sensor.result_bursts;
    memset(&result, 0xa5, sizeof result);
    memcpy(&before, &result, sizeof result);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) ==
           VL53L0X_ERROR_INVALID_COMMAND);
    assert(!memcmp(&result, &before, sizeof result) && sensor.result_bursts == bursts);
}

static void test_calibration_results(void)
{
    VL53L0X_Reading reading;
    VL53L0X_RangingMeasurementData_t result = {0};
    uint8_t ready, vhv, phase, aperture;
    uint32_t count;
    int32_t offset;
    FixPoint1616_t rate;

    for (unsigned saved = 0; saved < 2; ++saved) {
        const VL53L0X_Profile profile = {7, 0, 0, 0};
        sensor_reset();
        sensor.distance_mm = 420;
        assert(!VL53L0X_Open(&ctx, SENSOR_BASE, saved ? &profile : NULL));
        assert(!sensor.starts && word(0x1e) == 420);
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
        no_public_result();
    }

    /* A completed single can normally be read again after clearing its
     * interrupt. Calibration replaces that result block with internal data. */
    for (unsigned cal = 0; cal < 6; ++cal) {
        boot();
        sensor.distance_mm = 180;
        assert(!VL53L0X_Sample(&ctx, &reading) && reading.raw_mm == 180);
        assert(!VL53L0X_GetRangingMeasurementData(DEV, &result));
        assert(result.RangeMilliMeter == 180);
        sensor.distance_mm = 570;
        switch (cal) {
        case 0:
            assert(!VL53L0X_PerformRefCalibration(DEV, &vhv, &phase));
            break;
        case 1:
            assert(!VL53L0X_PerformRefSpadManagement(DEV, &count, &aperture));
            break;
        case 2:
            assert(!VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12));
            break;
        case 3:
            assert(!VL53L0X_PerformOffsetCalibration(DEV, 570U << 16, &offset));
            break;
        case 4:
            assert(!VL53L0X_PerformXTalkCalibration(DEV, 600U << 16, &rate));
            break;
        case 5:
            assert(VL53L0X_PerformXTalkCalibration(DEV, 570U << 16, &rate) ==
                   VL53L0X_ERROR_RANGE_ERROR);
            break;
        }
        assert(word(0x1e) == 570 && !REG(0x13));
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
        no_public_result();
        sensor.distance_mm = 222;
        assert(!VL53L0X_Sample(&ctx, &reading) && reading.raw_mm == 222);
    }

    /* A timed-out calibration shot still belongs to the calibration if
     * its ready IRQ arrives late. Require an explicit stop before reuse. */
    boot();
    sensor.stuck = 1;
    assert(VL53L0X_PerformOffsetCalibration(DEV, 300U << 16, &offset) ==
           VL53L0X_ERROR_TIME_OUT);
    sensor.stuck = 0;
    assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
    assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && ready);
    no_public_result();
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(!VL53L0X_StopMeasurement(DEV));
    no_public_result();
    sensor.distance_mm = 333;
    assert(!VL53L0X_Sample(&ctx, &reading) && reading.raw_mm == 333);
}

static void test_stop_history(void)
{
    const int busy = VL53L0X_ERROR_INVALID_COMMAND;
    const VL53L0X_DeviceModes modes[] = {
        VL53L0X_DEVICEMODE_CONTINUOUS_RANGING,
        VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING
    };
    for (unsigned mode = 0; mode < 2; ++mode)
    for (unsigned gpio = 0; gpio <= 4; ++gpio)
    for (unsigned cancel = 0; cancel < 2; ++cancel) {
        VL53L0X_RangingMeasurementData_t result = {0};
        uint8_t ready;
        boot();
        assert(!VL53L0X_SetGpioConfig(DEV, 0, 0, gpio, VL53L0X_INTERRUPTPOLARITY_LOW));
        sensor.distance_mm = 180;
        assert(!VL53L0X_StartMeasurement(DEV));
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && ready);
        if (cancel) {
            assert(!VL53L0X_StopMeasurement(DEV));
            assert(!REG(0x13) && !(REG(0x14) & 1));
        } else {
            assert(!VL53L0X_GetRangingMeasurementData(DEV, &result));
            assert(result.RangeMilliMeter == 180 && !result.RangeStatus);
            /* Leave the prior ready IRQ latched to test start-time cleanup. */
        }
        assert(!VL53L0X_SetInterMeasurementPeriodMilliSeconds(DEV, 100));
        assert(!VL53L0X_SetDeviceMode(DEV, modes[mode]));
        assert(!VL53L0X_StartMeasurement(DEV));
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
        result.RangeMilliMeter = 73;
        unsigned bursts = sensor.result_bursts;
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
        assert(result.RangeMilliMeter == 73 && sensor.result_bursts == bursts);

        continuous_frame(550);
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && ready);
        assert(!VL53L0X_StopMeasurement(DEV) && DATA.PalState == VL53L0X_STATE_IDLE);
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && ready);
        assert(!VL53L0X_GetRangingMeasurementData(DEV, &result));
        assert(result.RangeMilliMeter == 550 && !result.RangeStatus);
        assert(!VL53L0X_ClearInterruptMask(DEV, 0));
        assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
        result.RangeMilliMeter = 73;
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
        assert(result.RangeMilliMeter == 73 && sensor.result_bursts == bursts + 1);
    }
}

static void test_stop_faults(void)
{
    const int busy = VL53L0X_ERROR_INVALID_COMMAND;
    const int stuck = VL53L0X_ERROR_INTERRUPT_NOT_CLEARED;
    VL53L0X_RangingMeasurementData_t result = {0};
    uint8_t ready;

    boot();
    sensor.range_error = 1;
    assert(!VL53L0X_StartMeasurement(DEV));
    assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
    assert(VL53L0X_GetMeasurementDataReady(DEV, &ready) == VL53L0X_ERROR_RANGE_ERROR);
    sensor.stuck_irq = 1;
    unsigned clears = sensor.clears;
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == stuck);
    assert(VL53L0X_StopMeasurement(DEV) == stuck && REG(0x13) == 0x0c);
    assert(sensor.clears == clears + 6 && DATA.PalState == VL53L0X_STATE_RUNNING);
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    assert(VL53L0X_SetDeviceMode(DEV, VL53L0X_DEVICEMODE_CONTINUOUS_RANGING) == busy);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
    sensor.stuck_irq = sensor.range_error = 0;
    assert(!VL53L0X_StopMeasurement(DEV) && !REG(0x13));
    assert(DATA.PalState == VL53L0X_STATE_IDLE);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);

    /* A stop timeout cannot be bypassed by clearing a latched IRQ. */
    assert(!VL53L0X_StartMeasurement(DEV));
    sensor.regs[1][4] = 1;
    assert(VL53L0X_StopMeasurement(DEV) == VL53L0X_ERROR_TIME_OUT);
    assert(DATA.PalState == VL53L0X_STATE_RUNNING && !sensor.page);
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == busy);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    sensor.regs[1][4] = 0;
    assert(!VL53L0X_StopMeasurement(DEV));

    /* Without a new-data IRQ only the range-status bit may be set. */
    assert(!VL53L0X_SetGpioConfig(DEV, 0, 0, 0, VL53L0X_INTERRUPTPOLARITY_LOW));
    assert(!VL53L0X_StartMeasurement(DEV));
    assert(!VL53L0X_GetMeasurementDataReady(DEV, &ready) && !ready);
    REG(0x13) = 0;
    sensor.stuck_irq = 1;
    assert(VL53L0X_StopMeasurement(DEV) == stuck && (REG(0x14) & 1));
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == stuck);
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    sensor.stuck_irq = 0;
    assert(!VL53L0X_ClearInterruptMask(DEV, 0));
    assert(DATA.PalState == VL53L0X_STATE_IDLE);

    assert(!VL53L0X_SetDeviceMode(DEV, VL53L0X_DEVICEMODE_CONTINUOUS_RANGING));
    REG(0x13) = 0x10;
    sensor.stuck_irq = 1;
    assert(VL53L0X_StartMeasurement(DEV) == stuck);
    assert(DATA.PalState == VL53L0X_STATE_IDLE && REG(0) == 0);
    sensor.stuck_irq = 0;
    assert(!VL53L0X_StartMeasurement(DEV));
    REG(0x13) = 0x08;
    sensor.stuck_irq = 1;
    assert(VL53L0X_StopMeasurement(DEV) == stuck);
    assert(DATA.PalState == VL53L0X_STATE_RUNNING && REG(0x13) == 8);
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    sensor.stuck_irq = 0;
    assert(!VL53L0X_StopMeasurement(DEV));
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
}

static void test_stop_io(void)
{
    /* Count a successful cancellation, then fail each stop transaction
     * including the final ready-bit verification in GPIO-off mode. */
    const int io_error = VL53L0X_ERROR_CONTROL_INTERFACE;
    unsigned count = 0;
    for (unsigned fail = 0; fail <= count; ++fail) {
        VL53L0X_RangingMeasurementData_t result = {0};
        boot();
        assert(!VL53L0X_SetGpioConfig(DEV, 0, 0, 0, VL53L0X_INTERRUPTPOLARITY_LOW));
        assert(!VL53L0X_StartMeasurement(DEV));
        unsigned before = transactions();
        if (!fail) {
            assert(!VL53L0X_StopMeasurement(DEV));
            count = transactions() - before;
            assert(count > 0);
            continue;
        }
        sensor.fail_at = before + fail;
        assert(VL53L0X_StopMeasurement(DEV) == io_error);
        assert(DATA.PalState == VL53L0X_STATE_RUNNING && DEV->io_error == I2C_WYF_NACK);
        assert(VL53L0X_StartMeasurement(DEV) == io_error);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == io_error);
        assert(transactions() == sensor.fail_at);
    }
    printf("PASS: %u single-shot cancellation NACKs\n", count);
}

static void test_continuous_modes(void)
{
    const VL53L0X_DeviceModes modes[] = {
        VL53L0X_DEVICEMODE_CONTINUOUS_RANGING,
        VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING
    };
    for (unsigned i = 0; i < 2; ++i) {
        VL53L0X_RangingMeasurementData_t result = {0};
        VL53L0X_Reading reading;
        boot();
        /* Seed the result registers. The single-shot fixture does not
         * generate continuous samples or model oscillator cadence. */
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(VL53L0X_SetInterMeasurementPeriodMilliSeconds(DEV, 100) == 0);
        assert(VL53L0X_SetDeviceMode(DEV, modes[i]) == 0);
        assert(VL53L0X_StartMeasurement(DEV) == 0 && DATA.PalState == VL53L0X_STATE_RUNNING);
        reject_calibration();
        assert(DATA.PalState == VL53L0X_STATE_RUNNING);
        continuous_frame(reading.raw_mm);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == 0);
        assert(result.RangeMilliMeter == reading.raw_mm);
        assert(VL53L0X_StopMeasurement(DEV) == 0 && DATA.PalState == VL53L0X_STATE_IDLE);
        assert(VL53L0X_SetWrapAroundCheckEnable(DEV, 0) == 0);
        blocked_sample();
        assert(DATA.CurrentParameters.DeviceMode == modes[i]);
    }
}

static void test_cleanup_io(void)
{
    boot();
    sensor.range_error = 1;
    SensorModel before = sensor;
    VL53L0X_Context saved = ctx;
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == VL53L0X_ERROR_RANGE_ERROR);
    unsigned end = transactions();
    /* Stop, assert and release IRQ clear, read IRQ status, restore sequence. */
    for (unsigned n = end - 4; n <= end; ++n) {
        sensor = before;
        ctx = saved;
        sensor.fail_at = n;
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == VL53L0X_ERROR_RANGE_ERROR);
        assert(ctx.dev.io_error == I2C_WYF_NACK && transactions() == n);
        assert(DATA.PalState == VL53L0X_STATE_ERROR);
        assert(VL53L0X_StaticInit(DEV) == VL53L0X_ERROR_CONTROL_INTERFACE);
        uint8_t vhv, phase;
        assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) ==
               VL53L0X_ERROR_CONTROL_INTERFACE);
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) ==
               VL53L0X_ERROR_CONTROL_INTERFACE);
        VL53L0X_Reading reading = {123, 456};
        assert(VL53L0X_Sample(&ctx, &reading) == I2C_WYF_NACK);
        assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
        assert(!ctx.ready && transactions() == n);
    }
    boot();
    VL53L0X_Reading reading;
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
}

/* Different clock histories converge on identical dormant registers.
 * Neither history may supply a stale integration time to Sigma. */
static void test_inactive_final(void)
{
    SensorModel first = {0};
    FixPoint1616_t sigma = 0;
    for (unsigned n = 0; n < 2; ++n) {
        boot();
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, n ? 14 : 8) == 0);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, n ? 39045 : 29842) == 0);
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 0) == 0);
        assert(!TIMING.FinalRangeVcselPulsePeriod && !TIMING.FinalRangeTimeoutMicroSecs);
        blocked_sample();
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 33000) == 0);
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
        FixPoint1616_t ms = 123;
        assert(VL53L0X_GetSequenceStepTimeout(DEV, FINAL, &ms) == INVALID && ms == 123);
        uint32_t actual;
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &actual) == 0);
        assert(actual == 17029 && REG(1) == 0x68 && REG(0x70) == 5 && word(0x71) == 0x028a);
        assert(!TIMING.FinalRangeVcselPulsePeriod && !TIMING.FinalRangeTimeoutMicroSecs);
        if (!n)
            first = sensor;
        else
            assert(!memcmp(first.regs, sensor.regs, sizeof first.regs));
        sensor.distance_mm = 100;
        sensor.signal = 32;
        sensor.ambient = 53;
        blocked_sample();
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 1) == 0);
        assert(TIMING.FinalRangeVcselPulsePeriod == 12 && TIMING.FinalRangeTimeoutMicroSecs == 15374);
        VL53L0X_Reading reading;
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 100);
        if (!n)
            sigma = DATA.SigmaEstimate;
        else
            assert(sigma != 0 && DATA.SigmaEstimate == sigma);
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

static void test_final_resync(void)
{
    VL53L0X_Reading reading;
    for (unsigned setter = 0; setter < 2; ++setter) {
        uint8_t enabled;
        boot();
        unsigned us = TIMING.FinalRangeTimeoutMicroSecs;
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 0) == 0);
        assert(REG(1) == 0x68 && TIMING.FinalRangeTimeoutMicroSecs == 0);
        assert(VL53L0X_WrByte(DEV, 1, 0xe8) == 0);
        if (setter) {
            assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 1) == 0);
            assert(TIMING.FinalRangeTimeoutMicroSecs == us);
        }
        assert(VL53L0X_GetSequenceStepEnable(DEV, FINAL, &enabled) == 0 && enabled);
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
        assert(TIMING.FinalRangeTimeoutMicroSecs == us && DATA.SequenceConfig == 0xe8);
    }
}

static void test_spad_lock(void)
{
    VL53L0X_Reading reading;
    for (unsigned n = 0; n < 3; ++n) {
        uint8_t aperture = 8;
        uint32_t count = 19;
        int expected[] = {VL53L0X_ERROR_TIME_OUT, VL53L0X_ERROR_REF_SPAD_INIT,
                          VL53L0X_ERROR_RANGE_ERROR};
        boot();
        sensor.stuck_start = n == 0; /* The first SPAD shot, after VHV + phase. */
        sensor.no_reference = n == 1;
        sensor.range_error = n == 2;
        assert(VL53L0X_PerformRefSpadManagement(DEV, &count, &aperture) == expected[n]);
        assert(count == 19 && aperture == 8);
        assert(DATA.PalState == VL53L0X_STATE_UNKNOWN && !TIMING.RefSpadsInitialised);
        assert(REG(1) == 0xe8 && DATA.SequenceConfig == 0xe8);
        if (!n)
            assert(sensor.spad_samples == 1 && REG(0xb0) == 7 && REG(0) == 0);
        sensor.stuck_start = sensor.no_reference = sensor.range_error = 0;
        assert(VL53L0X_StopMeasurement(DEV) == 0);
        unsigned io = transactions();
        assert(VL53L0X_DataInit(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
        assert(VL53L0X_StaticInit(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
        assert(VL53L0X_SetPowerMode(DEV, VL53L0X_POWERMODE_IDLE_LEVEL1) ==
               VL53L0X_ERROR_INVALID_COMMAND);
        assert(transactions() == io);
        reject_calibration();
        blocked_sample();
        assert(DATA.PalState == VL53L0X_STATE_UNKNOWN);
    }
    boot();
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
}

static void test_gpio_errors(void)
{
    const int range = VL53L0X_ERROR_RANGE_ERROR;
    for (unsigned mode = 0; mode <= 4; ++mode) {
        VL53L0X_Reading reading = {123, 456};
        uint8_t vhv, phase;
        boot();
        assert(VL53L0X_SetGpioConfig(DEV, 0, 0, mode, VL53L0X_INTERRUPTPOLARITY_LOW) == 0);
        sensor.range_error = 1;
        assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == range);
        assert(DATA.PalState == VL53L0X_STATE_ERROR && REG(1) == 0xe8);
        blocked_sample();
        /* Selecting another source for data-ready must not hide an error. */
        assert(VL53L0X_SetGpioConfig(DEV, 0, 0, (mode + 1) % 5,
                                     VL53L0X_INTERRUPTPOLARITY_LOW) == 0);
        assert(VL53L0X_PerformRefCalibration(DEV, &vhv, &phase) == range);
        blocked_sample();
        sensor.range_error = 0;
        assert(VL53L0X_Refresh(&ctx) == 0);
        sensor.range_error = 1;
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(reading.raw_mm == 123 && reading.filtered_mm == 456 && ctx.api_status == range);
        sensor.range_error = 0;
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
    }
}

static void test_single_pending(void)
{
    VL53L0X_RangingMeasurementData_t result = {0};
    VL53L0X_Reading reading = {123, 456};
    VL53L0X_DeviceParameters_t params;
    uint8_t ready;
    const int busy = VL53L0X_ERROR_INVALID_COMMAND;
    boot();
    assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
    sensor.distance_mm = 180;
    assert(VL53L0X_StartMeasurement(DEV) == 0);
    assert(DATA.PalState == VL53L0X_STATE_RUNNING && sensor.pending && !REG(0x13));
    sensor.distance_mm = 550;
    reject_calibration();
    unsigned io = transactions();
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    assert(VL53L0X_PerformSingleMeasurement(DEV) == busy);
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_NOT_READY);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(VL53L0X_SetDeviceParameters(DEV, &params) == busy);
    assert(VL53L0X_SetRangeFractionEnable(DEV, 1) == busy);
    assert(VL53L0X_SetDeviceMode(DEV, VL53L0X_DEVICEMODE_CONTINUOUS_RANGING) == busy);
    assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL, 0) == busy);
    assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL, 5U << 16) == busy);
    assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 42000) == busy);
    assert(VL53L0X_SetDmaxCalParameters(DEV, 400, 65536) == busy);
    assert(VL53L0X_SetReferenceSpads(DEV, 8, 0) == busy);
    assert(transactions() == io && sensor.starts == 1);
    result.RangeMilliMeter = 73;
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
    assert(result.RangeMilliMeter == 73 && DATA.PalState == VL53L0X_STATE_RUNNING);
    assert(VL53L0X_GetMeasurementDataReady(DEV, &ready) == 0 && ready);
    assert(VL53L0X_StartMeasurement(DEV) == busy);
    unsigned clears = sensor.clears;
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == busy);
    assert(sensor.clears == clears && DATA.PalState == VL53L0X_STATE_RUNNING && REG(0x13) == 4);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == 0);
    assert(!result.RangeStatus && result.RangeMilliMeter == 180);
    assert(DATA.PalState == VL53L0X_STATE_IDLE && REG(0x13) == 4);
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, FINAL_CLOCK, 12) == 0);
    assert(VL53L0X_PerformSingleMeasurement(DEV) == 0);
    assert(DATA.PalState == VL53L0X_STATE_IDLE);
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == 0 && result.RangeMilliMeter == 550);
    assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0);
    assert(VL53L0X_StartMeasurement(DEV) == 0);
    assert(VL53L0X_StopMeasurement(DEV) == 0 && DATA.PalState == VL53L0X_STATE_IDLE);
    result.RangeMilliMeter = 73;
    assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
    assert(result.RangeMilliMeter == 73);
    sensor.distance_mm = 222;
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 222);
}

static void test_single_irq_recovery(void)
{
    const int busy = VL53L0X_ERROR_INVALID_COMMAND;
    const int stuck = VL53L0X_ERROR_INTERRUPT_NOT_CLEARED;
    const int error = VL53L0X_ERROR_RANGE_ERROR;
    VL53L0X_RangingMeasurementData_t result = {0};
    uint8_t ready;
    for (unsigned mode = 0; mode <= 4; ++mode) {
        boot();
        assert(VL53L0X_SetGpioConfig(DEV, 0, 0, mode, VL53L0X_INTERRUPTPOLARITY_LOW) == 0);
        sensor.range_error = 1;
        assert(VL53L0X_StartMeasurement(DEV) == 0);
        result.RangeMilliMeter = 73;
        int rc = VL53L0X_GetMeasurementDataReady(DEV, &ready);
        if (!rc) {
            assert(!ready);
            rc = VL53L0X_GetMeasurementDataReady(DEV, &ready);
        }
        assert(rc == error && !ready);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == error);
        assert(result.RangeMilliMeter == 73 && REG(0x13) == 0x0c);
        assert(VL53L0X_StartMeasurement(DEV) == busy);
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0 && REG(0x13) == 0);
        assert(DATA.PalState == VL53L0X_STATE_IDLE);
        unsigned io = transactions();
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
        assert(result.RangeMilliMeter == 73 && transactions() == io);
        sensor.range_error = 0;
        sensor.distance_mm = 470;
        assert(VL53L0X_StartMeasurement(DEV) == 0);
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == busy);
        assert(DATA.PalState == VL53L0X_STATE_RUNNING);
        assert(VL53L0X_GetMeasurementDataReady(DEV, &ready) == 0 && ready);
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == busy);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == 0);
        assert(result.RangeMilliMeter == 470 && result.RangeStatus == 0);
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0);
    }
    /* No range bits need be present for either error bit to remain latched. */
    for (unsigned bit = 8; bit <= 16; bit <<= 1) {
        boot();
        sensor.stuck_irq = 1;
        REG(0x13) = bit;
        unsigned clears = sensor.clears;
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == stuck);
        assert(REG(0x13) == bit && sensor.clears == clears + 3);
        sensor.stuck_irq = 0;
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0 && !REG(0x13));
        assert(VL53L0X_StartMeasurement(DEV) == 0);
        sensor.pending = 0;
        REG(0x13) = bit;
        sensor.stuck_irq = 1;
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == stuck);
        assert(DATA.PalState == VL53L0X_STATE_RUNNING && REG(0x13) == bit);
        assert(VL53L0X_StartMeasurement(DEV) == busy);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == error);
        sensor.stuck_irq = 0;
        assert(VL53L0X_ClearInterruptMask(DEV, 0) == 0);
        assert(VL53L0X_GetRangingMeasurementData(DEV, &result) == busy);
        assert(VL53L0X_PerformSingleRangingMeasurement(DEV, &result) == 0);
    }
}

int main(void)
{
    test_final_timeout();
    test_period_boundaries();
    test_period_grid();
    test_sequence_failure();
    test_external_sequence();
    test_phase_recovery();
    test_reference_recovery();
    test_continuous_modes();
    test_stop_history();
    test_fraction_switch();
    test_calibration_results();
    test_stop_faults();
    test_stop_io();
    test_standby();
    test_cleanup_io();
    test_inactive_final();
    test_vcsel_io();
    test_final_resync();
    test_spad_lock();
    test_gpio_errors();
    test_single_pending();
    test_single_irq_recovery();
    puts("PASS: 6 range-format switches, calibration results and late interrupts");
    puts("PASS: 20 single-to-continuous transitions, stop timeout and stuck IRQs");
    puts("PASS: single-shot IRQ recovery, unread result protection and stuck error bits");
    puts("PASS: external final enable, SPAD failures, all GPIO modes and pending single shots");
    puts("PASS: 24 calibration retries, 5 cleanup NACKs and inactive final step");
    puts("PASS: direct final timeout, 9400 VCSEL switches, pre-range and phase I/O failures");
    return 0;
}
