/* Direct ST API boundary tests against the same register model as the demo. */
#include "vl53l0x.h"
#include "vl53l0x_api.h"
#include "sensor_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static VL53L0X_Context ctx;
#define DEV (&ctx.dev)
#define PAGE sensor.regs[0]
#define CONTROL PAGE[VL53L0X_REG_MSRC_CONFIG_CONTROL]
#define MSRC VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC
#define PRE VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE

static void boot(void)
{
    const VL53L0X_Profile original = {7, 0, 0, 1093};
    sensor_reset();
    assert(VL53L0X_Open(&ctx, SENSOR_BASE, &original) == 0);
}

static uint32_t timer(void)
{
    return ((uint32_t)PAGE[4] << 24) | ((uint32_t)PAGE[5] << 16) |
           ((uint32_t)PAGE[6] << 8) | PAGE[7];
}

/* A rejected batch must not partially apply its mode, timer or compensation. */
static void reject(const VL53L0X_DeviceParameters_t *req, int error)
{
    unsigned writes = sensor.writes;
    VL53L0X_DeviceParameters_t before = ctx.dev.Data.CurrentParameters;
    assert(VL53L0X_SetDeviceParameters(DEV, req) == error);
    assert(sensor.writes == writes);
    assert(ctx.dev.Data.CurrentParameters.DeviceMode == before.DeviceMode);
    assert(ctx.dev.Data.CurrentParameters.InterMeasurementPeriodMilliSeconds ==
           before.InterMeasurementPeriodMilliSeconds);
    assert(ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps ==
           before.XTalkCompensationRateMegaCps);
    assert(ctx.dev.Data.CurrentParameters.MeasurementTimingBudgetMicroSeconds ==
           before.MeasurementTimingBudgetMicroSeconds);
}

/* A failed read must preserve every byte of the user's recovery copy. */
static void test_snapshot_io(void)
{
    VL53L0X_DeviceParameters_t params;
    unsigned char previous[sizeof params];
    boot();
    unsigned base = sensor.reads + sensor.writes;
    assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
    unsigned total = sensor.reads + sensor.writes - base;
    assert(total > 0);
    for (unsigned i = 1; i <= total; ++i) {
        boot();
        memset(&params, 0x5a, sizeof params);
        memcpy(previous, &params, sizeof params);
        sensor.fail_at = sensor.reads + sensor.writes + i;
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == VL53L0X_ERROR_CONTROL_INTERFACE);
        assert(DEV->io_error == I2C_WYF_NACK && sensor.reads + sensor.writes == sensor.fail_at);
        assert(!memcmp(previous, &params, sizeof params));
    }
    printf("PASS: %u parameter snapshot NACKs preserve the complete output\n", total);
}

static void test_period(void)
{
    const uint16_t factors[] = {0, 1, 2, 1024, 32768, 65535};
    for (unsigned i = 0; i < sizeof factors / sizeof factors[0]; ++i) {
        uint16_t osc = factors[i];
        uint32_t scale = osc ? osc : 1U;
        uint32_t max_ms = UINT32_MAX / scale, observed = 0;
        VL53L0X_DeviceParameters_t req = {0};
        boot();
        PAGE[VL53L0X_REG_OSC_CALIBRATE_VAL] = (uint8_t)(osc >> 8);
        PAGE[VL53L0X_REG_OSC_CALIBRATE_VAL + 1] = (uint8_t)osc;
        assert(VL53L0X_SetInterMeasurementPeriodMilliSeconds(DEV, max_ms) == 0);
        assert(timer() == max_ms * scale);
        assert(VL53L0X_GetInterMeasurementPeriodMilliSeconds(DEV, &observed) == 0);
        assert(observed == max_ms);
        assert(VL53L0X_GetDeviceParameters(DEV, &req) == 0);
        assert(req.InterMeasurementPeriodMilliSeconds == max_ms);
        assert(VL53L0X_SetDeviceParameters(DEV, &req) == 0);
        assert(timer() == max_ms * scale);
        if (max_ms == UINT32_MAX)
            continue;
        unsigned writes = sensor.writes;
        assert(VL53L0X_SetInterMeasurementPeriodMilliSeconds(DEV, max_ms + 1U) ==
               VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && timer() == max_ms * scale);
        assert(ctx.dev.Data.CurrentParameters.InterMeasurementPeriodMilliSeconds == max_ms);
        req.InterMeasurementPeriodMilliSeconds = max_ms + 1U;
        req.DeviceMode = VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING;
        reject(&req, VL53L0X_ERROR_INVALID_PARAMS);
    }
}

static void test_batch(void)
{
    VL53L0X_DeviceParameters_t req = {0};
    boot();
    assert(VL53L0X_GetDeviceParameters(DEV, &req) == 0);
    req.DeviceMode = VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING;
    req.InterMeasurementPeriodMilliSeconds = 123;
    req.XTalkCompensationRateMegaCps = 80;
    req.MeasurementTimingBudgetMicroSeconds = 19981;
    unsigned reads = sensor.reads;
    reject(&req, VL53L0X_ERROR_INVALID_PARAMS);
    assert(sensor.reads == reads);
    req.MeasurementTimingBudgetMicroSeconds = UINT32_MAX;
    reject(&req, VL53L0X_ERROR_INVALID_PARAMS);
    req.MeasurementTimingBudgetMicroSeconds = 33000;
    assert(VL53L0X_SetDeviceParameters(DEV, &req) == 0);
    assert(timer() == 123 && PAGE[0x20] == 0 && PAGE[0x21] == 10);
    assert(ctx.dev.Data.CurrentParameters.DeviceMode == req.DeviceMode);

    /* Fail the scaling read, then the first timing preflight read. */
    for (unsigned i = 1; i <= 2; ++i) {
        boot();
        sensor.fail_at = sensor.reads + sensor.writes + i;
        reject(&req, VL53L0X_ERROR_CONTROL_INTERFACE);
        assert(ctx.dev.io_error == I2C_WYF_NACK);
    }
}

static void test_limit_controls(void)
{
    uint8_t before[256], enabled;
    VL53L0X_DeviceParameters_t snap = {0};
    boot();
    /* The tuning table overwrites both earlier disable bits. */
    assert(CONTROL == 0 && ctx.dev.Data.CurrentParameters.LimitChecksEnable[MSRC] == 1);
    assert(ctx.dev.Data.CurrentParameters.LimitChecksEnable[PRE] == 1);
    for (unsigned pattern = 0; pattern < 256; ++pattern) {
        CONTROL = (uint8_t)pattern;
        memcpy(before, PAGE, sizeof before);
        assert(VL53L0X_GetDeviceParameters(DEV, &snap) == 0);
        assert(snap.LimitChecksEnable[MSRC] == !(pattern & 2U));
        assert(snap.LimitChecksEnable[PRE] == !(pattern & 16U));
        assert(VL53L0X_SetDeviceParameters(DEV, &snap) == 0);
        assert(!memcmp(before, PAGE, sizeof before));
        for (unsigned i = 0; i < 2; ++i) {
            uint16_t id = i ? PRE : MSRC;
            uint8_t mask = i ? 16U : 2U;
            CONTROL = (uint8_t)pattern;
            assert(VL53L0X_GetLimitCheckEnable(DEV, id, &enabled) == 0);
            assert(enabled == !(pattern & mask));
            assert(VL53L0X_SetLimitCheckEnable(DEV, id, 0) == 0);
            assert(CONTROL == (pattern | mask));
            assert(VL53L0X_SetLimitCheckEnable(DEV, id, 1) == 0);
            assert(CONTROL == (pattern & ~mask));
            assert(VL53L0X_GetLimitCheckEnable(DEV, id, &enabled) == 0 && enabled);
        }
    }
    assert(VL53L0X_SetLimitCheckValue(DEV, VL53L0X_CHECKENABLE_NUMBER_OF_CHECKS, 0) ==
           VL53L0X_ERROR_INVALID_PARAMS);
    sensor.fail_at = sensor.reads + sensor.writes + 1;
    enabled = 7;
    assert(VL53L0X_GetLimitCheckEnable(DEV, MSRC, &enabled) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(enabled == 7 && ctx.dev.io_error == I2C_WYF_NACK);
}

#define FINAL_STEP VL53L0X_SEQUENCESTEP_FINAL_RANGE
#define PRE_STEP VL53L0X_SEQUENCESTEP_PRE_RANGE
#define TIMING ctx.dev.Data.DeviceSpecificParameters

/* Reject untrusted register contents without issuing a shot, consuming a
 * pending budget or making an otherwise healthy context unusable. */
static void reject_live_timing(unsigned budget)
{
    VL53L0X_Reading reading = {123, 456};
    VL53L0X_DeviceParameters_t params = {0};
    uint32_t us = 123;
    unsigned writes = sensor.writes, starts = sensor.starts;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_NOT_READY);
    assert(ctx.ready && ctx.api_status == VL53L0X_ERROR_INVALID_COMMAND);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(DEV, &us) ==
           VL53L0X_ERROR_INVALID_PARAMS && us == 123);
    unsigned char previous[sizeof params];
    memset(&params, 0xa5, sizeof params);
    memcpy(previous, &params, sizeof params);
    assert(VL53L0X_GetDeviceParameters(DEV, &params) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(!memcmp(&params, previous, sizeof params));
    assert(VL53L0X_StartMeasurement(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
    assert(sensor.starts == starts && sensor.writes == writes);
    assert(!TIMING.FinalRangeTimeoutMicroSecs && !TIMING.FinalRangeVcselPulsePeriod);
    assert(ctx.dev.Data.CurrentParameters.MeasurementTimingBudgetMicroSeconds == budget);
}

/* Exercise every setter input in PCLK, including odd periods and
 * the boundaries just outside the phase tables. */
static void check_vcsel_requests(VL53L0X_VcselPeriod type, unsigned first)
{
    for (unsigned pclk = 0; pclk <= UINT8_MAX; ++pclk) {
        boot();
        unsigned transactions = sensor.reads + sensor.writes;
        int rc = VL53L0X_SetVcselPulsePeriod(DEV, type, (uint8_t)pclk);
        if (pclk % 2 == 0 && pclk >= first && pclk <= first + 6) {
            uint8_t actual;
            assert(rc == 0 && VL53L0X_GetVcselPulsePeriod(DEV, type, &actual) == 0);
            assert(actual == pclk);
        } else {
            assert(rc == VL53L0X_ERROR_INVALID_PARAMS);
            assert(sensor.reads + sensor.writes == transactions);
        }
    }
}

/* Decode both register bytes independently of the driver's conversion.
 * Out-of-range and wrapped high bytes must never select a timing plan. */
static void test_vcsel_periods(void)
{
    static const struct {
        VL53L0X_VcselPeriod type;
        uint8_t reg, first;
    } clocks[] = {
        {VL53L0X_VCSEL_PERIOD_PRE_RANGE, 0x50, 5},
        {VL53L0X_VCSEL_PERIOD_FINAL_RANGE, 0x70, 3}
    };
    VL53L0X_Reading reading;
    for (unsigned i = 0; i < sizeof clocks / sizeof clocks[0]; ++i) {
        VL53L0X_VcselPeriod type = clocks[i].type;
        unsigned reg = clocks[i].reg, first = clocks[i].first;
        check_vcsel_requests(type, 2 * (first + 1));
        for (unsigned byte = 0; byte <= UINT8_MAX; ++byte) {
            uint8_t period = 0xa5;
            int valid = byte >= first && byte < first + 4;
            sensor_reset();
            sensor.corrupt_reg = (uint8_t)reg;
            sensor.corrupt_value = (uint8_t)byte;
            int rc = VL53L0X_Open(&ctx, SENSOR_BASE, NULL);
            if (valid) {
                assert(rc == 0 && ctx.ready);
                assert(VL53L0X_GetVcselPulsePeriod(DEV, type, &period) == 0);
                assert(period == 2 * (byte + 1));
                assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
            } else {
                assert(rc == VL53L0X_API_ERROR && !ctx.ready);
                assert(ctx.api_status == VL53L0X_ERROR_INVALID_PARAMS);
                assert(!sensor.vhv && !sensor.spad_samples && !sensor.starts);
                assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_NOT_READY);
            }

            /* A direct read after a raw change must invalidate stale timing,
             * even when the sequence-enable bits have not changed. */
            boot();
            uint8_t original = PAGE[reg];
            assert(VL53L0X_WrByte(DEV, reg, (uint8_t)byte) == 0);
            unsigned writes = sensor.writes;
            period = 0xa5;
            rc = VL53L0X_GetVcselPulsePeriod(DEV, type, &period);
            if (valid) {
                assert(rc == 0 && period == 2 * (byte + 1));
                assert(VL53L0X_Sample(&ctx, &reading) == 0);
                assert((i ? TIMING.FinalRangeVcselPulsePeriod :
                        TIMING.PreRangeVcselPulsePeriod) == period);
            } else {
                assert(rc == VL53L0X_ERROR_INVALID_PARAMS && period == 0xa5);
                reject_live_timing(33000);
                assert(sensor.writes == writes);
                assert(VL53L0X_WrByte(DEV, reg, original) == 0);
                assert(VL53L0X_Sample(&ctx, &reading) == 0);
            }
        }

        /* An external enable refreshes the active periods at the next
         * start. Do not rely on a preceding GetVcselPulsePeriod call. */
        boot();
        uint8_t enabled, original = PAGE[reg];
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 0) == 0);
        assert(VL53L0X_WrByte(DEV, reg, first + 4) == 0);
        assert(VL53L0X_WrByte(DEV, 1, 0xe8) == 0);
        assert(VL53L0X_GetSequenceStepEnable(DEV, FINAL_STEP, &enabled) == 0 && enabled);
        reject_live_timing(33000);
        unsigned writes = sensor.writes;
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 1) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes);
        assert(VL53L0X_WrByte(DEV, reg, original) == 0);
        assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 1) == 0);
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);

        /* The I/O fault takes priority over register decoding. */
        sensor.fail_at = sensor.reads + sensor.writes + 1;
        uint8_t period = 0xa5;
        assert(VL53L0X_GetVcselPulsePeriod(DEV, type, &period) == VL53L0X_ERROR_CONTROL_INTERFACE);
        assert(period == 0xa5 && DEV->io_error == I2C_WYF_NACK);
    }
    puts("PASS: 512 VCSEL requests, 512 readbacks at startup and after raw writes, external enable and NACKs");
}

/* While FINAL is disabled, removing PRE changes how its dormant timeout
 * will be interpreted. Compare raw reactivation with a deliberate replan. */
static void test_restore_budget(void)
{
    VL53L0X_Reading reading;
    VL53L0X_DeviceParameters_t params = {0};
    uint8_t enabled;
    unsigned rejected = 0;
    for (unsigned us = 20000; us <= 35000; us += 100) {
        for (int replan = 0; replan <= 1; ++replan) {
            boot();
            assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, us) == 0);
            assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 0) == 0);
            assert(VL53L0X_SetSequenceStepEnable(DEV, PRE_STEP, 0) == 0);
            assert(VL53L0X_WrByte(DEV, 1, 0xa8) == 0);
            if (replan)
                assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 1) == 0);
            assert(VL53L0X_GetSequenceStepEnable(DEV, FINAL_STEP, &enabled) == 0 && enabled);
            if (!replan && us == 20000)
                assert(PAGE[0x71] == 0 && PAGE[0x72] == 0xd5);
            if (!replan && us <= 22800) {
                ++rejected;
                reject_live_timing(us);
                assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 1) == 0);
                if (us == 20000) {
                    assert(PAGE[0x71] == 1 && PAGE[0x72] == 0x91);
                    assert(TIMING.FinalRangeTimeoutMicroSecs == 11096);
                }
            }
            assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
            assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
            if (replan || us <= 22800)
                assert(params.MeasurementTimingBudgetMicroSeconds == us);
            if (!replan && us == 22900)
                assert(params.MeasurementTimingBudgetMicroSeconds == 20000);
            uint8_t hi = PAGE[0x71], lo = PAGE[0x72];
            assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0);
            assert(PAGE[0x71] == hi && PAGE[0x72] == lo);
        }
    }
    assert(rejected == 29);

    /* A changed PRE bit can also invalidate an active, cached FINAL. */
    boot();
    assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 20000) == 0);
    assert(VL53L0X_WrByte(DEV, 1, 0xa8) == 0);
    assert(VL53L0X_GetWrapAroundCheckEnable(DEV, &enabled) == 0 && enabled);
    reject_live_timing(20000);
    assert(VL53L0X_SetWrapAroundCheckEnable(DEV, 1) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
}

/* DSS uses the PRE clock even with pre-ranging disabled. A register edit
 * changes the shared overhead without changing the final timeout word. */
static void test_shared_clock(void)
{
    VL53L0X_DeviceParameters_t params;
    VL53L0X_Reading reading;
    const VL53L0X_VcselPeriod pre = VL53L0X_VCSEL_PERIOD_PRE_RANGE;
    uint8_t period;

    for (unsigned us = 20000; us <= 35000; us += 100) {
        boot();
        assert(VL53L0X_SetSequenceStepEnable(DEV, PRE_STEP, 0) == 0);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, us) == 0);
        assert(PAGE[1] == 0xa8 && PAGE[0x50] == 6);
        assert(VL53L0X_WrByte(DEV, 0x50, 5) == 0);
        assert(VL53L0X_GetVcselPulsePeriod(DEV, pre, &period) == 0 && period == 12);
        if (us <= 20500) {
            reject_live_timing(us);
            assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, us) == 0);
        }
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
        assert(!TIMING.PreRangeTimeoutMicroSecs && TIMING.PreRangeVcselPulsePeriod == 12);
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
        if (us <= 20500)
            assert(params.MeasurementTimingBudgetMicroSeconds == us);
        uint8_t hi = PAGE[0x71], lo = PAGE[0x72];
        assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0);
        assert(PAGE[0x71] == hi && PAGE[0x72] == lo);
    }

    /* The setter reprograms both timeouts. Reading the same clock back
     * must leave a live timing usable without any extra bus transactions. */
    boot();
    assert(VL53L0X_SetSequenceStepEnable(DEV, PRE_STEP, 0) == 0);
    assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 20000) == 0);
    assert(VL53L0X_SetVcselPulsePeriod(DEV, pre, 12) == 0);
    assert(!TIMING.PreRangeTimeoutMicroSecs && TIMING.PreRangeVcselPulsePeriod == 12);
    unsigned io = sensor.reads + sensor.writes;
    assert(VL53L0X_GetVcselPulsePeriod(DEV, pre, &period) == 0 && period == 12);
    assert(sensor.reads + sensor.writes == io + 1 && TIMING.FinalRangeTimeoutMicroSecs);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
    assert(params.MeasurementTimingBudgetMicroSeconds == 20000);
    puts("PASS: 151 DSS clock changes with PRE off, 6 blocked then restored");
}

static void timing_setup(unsigned period, int pre)
{
    boot();
    if (!pre) {
        assert(VL53L0X_SetSequenceStepEnable(DEV, PRE_STEP, 0) == 0);
        assert(VL53L0X_SetSequenceStepTimeout(DEV, VL53L0X_SEQUENCESTEP_DSS, 8U << 16) == 0);
    }
    assert(VL53L0X_SetVcselPulsePeriod(DEV, VL53L0X_VCSEL_PERIOD_FINAL_RANGE, period) == 0);
}

/* Independently classify every combined timeout word at 8, 10, 12 and
 * 14 PCLK. With PRE off, 20,816 us overhead already covers the minimum
 * budget, but Sigma still needs 500 us. With PRE on, add 151 PRE clocks
 * to the closest clock count for 20,000 - 17,579 us. */
static void test_timeout_words(void)
{
    static const unsigned minimum[2][4] = {{17, 14, 11, 10}, {230, 214, 204, 196}};
    unsigned accepted = 0;
    for (unsigned pre = 0; pre <= 1; ++pre) {
        for (unsigned i = 0; i < 4; ++i) {
            timing_setup(8 + 2 * i, pre);
            SensorModel base = sensor;
            VL53L0X_Context seed = ctx;
            for (unsigned word = 0; word <= UINT16_MAX; ++word) {
                VL53L0X_DeviceParameters_t params = {0};
                VL53L0X_Reading reading;
                unsigned exp = word >> 8;
                unsigned clocks = exp < 16 ? ((word & 255U) << exp) + 1U : 0;
                ctx = seed;
                sensor = base;
                PAGE[0x71] = (uint8_t)exp;
                PAGE[0x72] = (uint8_t)word;
                int rc = VL53L0X_GetDeviceParameters(DEV, &params);
                if (clocks >= minimum[pre][i] && clocks <= UINT16_MAX) {
                    ++accepted;
                    assert(rc == 0 && params.MeasurementTimingBudgetMicroSeconds >= 20000);
                    assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0);
                    assert(PAGE[0x71] < 16 && ((unsigned)PAGE[0x72] << PAGE[0x71]) + 1U == clocks);
                } else {
                    assert(rc == VL53L0X_ERROR_INVALID_PARAMS);
                    assert(VL53L0X_StartMeasurement(DEV) == VL53L0X_ERROR_INVALID_COMMAND);
                    assert(sensor.starts == base.starts && sensor.writes == base.writes);
                    assert(VL53L0X_SetSequenceStepEnable(DEV, FINAL_STEP, 1) == 0);
                }
                assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 300);
            }
        }
    }
    assert(accepted == 18600);
}

static void test_short_integration(void)
{
    /* First request whose decoded PRE + FINAL rounds to at least 1 ms.
     * With PRE disabled, the four VCSEL periods straddle 500 us differently. */
    static const unsigned first_us[] = {504, 515, 481, 508};
    static const unsigned actual_us[] = {519, 534, 503, 534};
    VL53L0X_DeviceParameters_t params = {0};
    VL53L0X_Reading reading;
    for (unsigned i = 0; i < 4; ++i) {
        timing_setup(8 + 2 * i, 0);
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
        unsigned writes = sensor.writes;
        unsigned old_us = TIMING.FinalRangeTimeoutMicroSecs;
        if (i == 1)
            assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL_STEP, 1U << 15) ==
                   VL53L0X_ERROR_INVALID_PARAMS);
        unsigned below = first_us[i] - 1;
        assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL_STEP,
               (below * 65536U + 500U) / 1000U) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 20816 + below) ==
               VL53L0X_ERROR_INVALID_PARAMS);
        params.MeasurementTimingBudgetMicroSeconds = 20816 + below;
        reject(&params, VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && TIMING.FinalRangeTimeoutMicroSecs == old_us);
        assert(VL53L0X_SetSequenceStepTimeout(DEV, FINAL_STEP,
               (first_us[i] * 65536U + 500U) / 1000U) == 0);
        assert(TIMING.FinalRangeTimeoutMicroSecs == actual_us[i]);
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
        assert(params.MeasurementTimingBudgetMicroSeconds == 20816 + first_us[i]);
        /* An external change by just one clock makes integration too short. */
        --PAGE[0x72];
        FixPoint1616_t timeout = 123;
        assert(VL53L0X_GetSequenceStepTimeout(DEV, FINAL_STEP, &timeout) ==
               VL53L0X_ERROR_INVALID_PARAMS && timeout == 123);
        reject_live_timing(20816 + first_us[i]);
        assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0);
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
    }
}

int main(void)
{
    test_snapshot_io();
    test_period();
    test_batch();
    test_limit_controls();
    test_vcsel_periods();
    test_restore_budget();
    test_shared_clock();
    test_short_integration();
    test_timeout_words();
    puts("PASS: 524288 final timeout cases, 18600 restorable and 505688 blocked then repaired");
    puts("PASS: 151 external timing budgets with and without replan, 4 integration boundaries");
    puts("PASS: timer scaling, batch preflight and all 256 signal control bytes");
    return 0;
}
