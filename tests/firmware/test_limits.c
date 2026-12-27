/* Hardware limit registers and Sigma boundaries, using the real ST API. */
#include "vl53l0x.h"
#include "vl53l0x_api.h"
#include "sensor_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static VL53L0X_Context ctx;
#define DEV (&ctx.dev)
#define MSRC VL53L0X_CHECKENABLE_SIGNAL_RATE_MSRC
#define PRE VL53L0X_CHECKENABLE_SIGNAL_RATE_PRE_RANGE
#define FINAL VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE
#define IGNORE VL53L0X_CHECKENABLE_RANGE_IGNORE_THRESHOLD
#define SIGMA VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE
#define SHARED_REG VL53L0X_REG_PRE_RANGE_MIN_COUNT_RATE_RTN_LIMIT
#define FINAL_REG VL53L0X_REG_FINAL_RANGE_CONFIG_MIN_COUNT_RATE_RTN_LIMIT

static unsigned word(unsigned reg)
{
    return ((unsigned)sensor.regs[0][reg] << 8) | sensor.regs[0][reg + 1U];
}

static void boot(void)
{
    sensor_reset();
    assert(VL53L0X_Open(&ctx, SENSOR_BASE, NULL) == 0);
}

static uint8_t status_of(uint16_t id)
{
    uint8_t status = 7;
    assert(VL53L0X_GetLimitCheckStatus(DEV, id, &status) == 0);
    return status;
}

static void test_shared_limits(void)
{
    VL53L0X_DeviceParameters_t snap = {0}, restored = {0};
    VL53L0X_Reading reading;
    for (unsigned flags = 0; flags < 4; ++flags) {
        boot();
        assert(VL53L0X_SetLimitCheckEnable(DEV, MSRC, flags & 1U) == 0);
        assert(VL53L0X_SetLimitCheckEnable(DEV, PRE, flags >> 1) == 0);
        assert(VL53L0X_SetLimitCheckValue(DEV, PRE, 65536) == 0);
        assert(word(SHARED_REG) == 128);
        assert(VL53L0X_GetDeviceParameters(DEV, &snap) == 0);
        assert(snap.LimitChecksValue[MSRC] == 65536 && snap.LimitChecksValue[PRE] == 65536);
        /* Change the register between capture and restore, even for 00. */
        assert(VL53L0X_SetLimitCheckEnable(DEV, MSRC, 1) == 0);
        assert(VL53L0X_SetLimitCheckValue(DEV, MSRC, 131072) == 0);
        assert(word(SHARED_REG) == 256);
        assert(VL53L0X_SetDeviceParameters(DEV, &snap) == 0);
        assert(word(SHARED_REG) == 128);
        assert(VL53L0X_GetDeviceParameters(DEV, &restored) == 0);
        assert(restored.LimitChecksEnable[MSRC] == (flags & 1U));
        assert(restored.LimitChecksEnable[PRE] == (flags >> 1));
        assert(restored.LimitChecksValue[MSRC] == 65536 && restored.LimitChecksValue[PRE] == 65536);
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(status_of(MSRC) == !(flags & 1U));
        assert(status_of(PRE) == !(flags & 2U));
        assert(VL53L0X_GetDeviceParameters(DEV, &restored) == 0);
        assert(restored.LimitChecksStatus[MSRC] == !(flags & 1U));
        assert(restored.LimitChecksStatus[PRE] == !(flags & 2U));
        sensor.invalid = 1;
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(status_of(MSRC) == 1 && status_of(PRE) == 1);
        assert(VL53L0X_GetDeviceParameters(DEV, &restored) == 0);
        assert(restored.LimitChecksStatus[MSRC] == 1 && restored.LimitChecksStatus[PRE] == 1);
        sensor.invalid = 0;
        assert(VL53L0X_SetLimitCheckEnable(DEV, PRE, 1) == 0);
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(word(SHARED_REG) == 128 && status_of(PRE) == 0);
    }
}

static void bad_batch(const VL53L0X_DeviceParameters_t *params)
{
    VL53L0X_DeviceParameters_t before = ctx.dev.Data.CurrentParameters;
    unsigned io = sensor.reads + sensor.writes;
    assert(VL53L0X_SetDeviceParameters(DEV, params) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(sensor.reads + sensor.writes == io);
    assert(ctx.dev.Data.CurrentParameters.DeviceMode == before.DeviceMode);
    assert(ctx.dev.Data.CurrentParameters.InterMeasurementPeriodMilliSeconds ==
           before.InterMeasurementPeriodMilliSeconds);
    assert(!memcmp(before.LimitChecksValue, ctx.dev.Data.CurrentParameters.LimitChecksValue,
                   sizeof before.LimitChecksValue));
}

static void test_encoding(void)
{
    const uint16_t ids[] = {FINAL, MSRC, PRE};
    const uint32_t invalid[] = {1, 511, 33554432, 33554944, UINT32_MAX};
    VL53L0X_DeviceParameters_t params = {0};
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
        boot();
        uint16_t id = ids[i];
        unsigned reg = id == FINAL ? FINAL_REG : SHARED_REG;
        assert(VL53L0X_SetLimitCheckValue(DEV, id, 512) == 0 && word(reg) == 1);
        assert(VL53L0X_SetLimitCheckValue(DEV, id, 33554431U) == 0 && word(reg) == 65535);
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
        params.InterMeasurementPeriodMilliSeconds = 123;
        params.DeviceMode = VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING;
        for (unsigned j = 0; j < sizeof invalid / sizeof invalid[0]; ++j) {
            unsigned w = sensor.writes;
            assert(VL53L0X_SetLimitCheckValue(DEV, id, invalid[j]) == VL53L0X_ERROR_INVALID_PARAMS);
            assert(sensor.writes == w && word(reg) == 65535);
            params.LimitChecksValue[id] = invalid[j];
            if (id != FINAL)
                params.LimitChecksValue[MSRC] = params.LimitChecksValue[PRE] = invalid[j];
            bad_batch(&params);
        }
    }
    boot();
    assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
    params.LimitChecksValue[MSRC] = 65536;
    params.LimitChecksValue[PRE] = 131072;
    bad_batch(&params);
    params.LimitChecksValue[PRE] = 65537; /* both encode as 128 */
    assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0 && word(SHARED_REG) == 128);
    params.LimitChecksValue[FINAL] = 0;
    bad_batch(&params);
    assert(VL53L0X_SetLimitCheckValue(DEV, FINAL, 0) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_SetLimitCheckEnable(DEV, FINAL, 0) == 0 && word(FINAL_REG) == 0);
    assert(VL53L0X_SetLimitCheckValue(DEV, FINAL, 65536) == 0 && word(FINAL_REG) == 0);
    assert(VL53L0X_SetLimitCheckEnable(DEV, FINAL, 1) == 0 && word(FINAL_REG) == 128);
    assert(VL53L0X_SetLimitCheckValue(DEV, PRE, 0) == 0 && word(SHARED_REG) == 0);
    sensor.fail_at = sensor.reads + sensor.writes + 1;
    assert(VL53L0X_SetLimitCheckValue(DEV, PRE, 65536) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(ctx.dev.io_error == I2C_WYF_NACK && word(SHARED_REG) == 0);
    assert(ctx.dev.Data.CurrentParameters.LimitChecksValue[PRE] == 0);
    assert(ctx.dev.Data.CurrentParameters.LimitChecksValue[MSRC] == 0);
}

static void test_event_count(void)
{
    VL53L0X_Reading reading;
    boot();
    sensor.distance_mm = 100;
    sensor.ambient = 200;
    assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 200000) == 0);
    /* 42847 * 2 * 50120 crosses 2^32 before the Q24.8 rounding. */
    for (unsigned rate = 42845; rate <= 42849; ++rate) {
        sensor.signal = (uint16_t)rate;
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(reading.raw_mm == 100 && ctx.dev.Data.SigmaEstimate == 24000);
    }
}

static void test_signal_per_spad(void)
{
    /* At 256 MCPS the Q16.16 numerator times 256 exceeds 32 bits. */
    static const struct {
        uint16_t signal_q7, spads_q8;
        uint32_t expected;
    } cases[] = {
        {1024, 8192, 16384}, {4095, 8192, 65520}, {4096, 8192, 65536},
        {32767, 8192, 524272}, {32768, 8192, 524288}, {32769, 8192, 524304},
        {36863, 8192, 589808}, {36864, 8192, 589824},
        {4160, 8320, 65536}, /* 32.5 MCPS, 32.5 SPADs */
        {32768, 0, 0}, {65535, 1, UINT32_MAX}
    };
    static const uint16_t mm = 300;
    VL53L0X_Reading reading;
    boot();
    assert(VL53L0X_SetLimitCheckValue(DEV, IGNORE, 65536) == 0);
    assert(VL53L0X_SetLimitCheckEnable(DEV, IGNORE, 1) == 0);
    sensor.samples = &mm;
    sensor.sample_count = 1;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        FixPoint1616_t current;
        int failed = cases[i].expected < 65536;
        sensor.starts = 0;
        sensor.signal = cases[i].signal_q7;
        sensor.sample_spads_q8 = &cases[i].spads_q8;
        assert(VL53L0X_Sample(&ctx, &reading) == (failed ? VL53L0X_INVALID_RANGE : 0));
        assert(status_of(IGNORE) == failed);
        assert(ctx.dev.Data.LastRangeMeasure.RangeStatus == (failed ? 2 : 0));
        assert(VL53L0X_GetLimitCheckCurrent(DEV, IGNORE, &current) == 0);
        assert(current == cases[i].expected);
        assert(VL53L0X_GetLimitCheckCurrent(DEV, FINAL, &current) == 0);
        assert(current == (unsigned)sensor.signal * 512U);
    }
}

static void test_weak_signal(void)
{
    VL53L0X_Reading reading;
    unsigned count = 0;
    for (unsigned cycle = 8; cycle <= 14; cycle += 2) {
        boot();
        assert(VL53L0X_SetVcselPulsePeriod(DEV, VL53L0X_VCSEL_PERIOD_FINAL_RANGE, cycle) == 0);
        assert(VL53L0X_SetLimitCheckValue(DEV, FINAL, 512) == 0);
        for (unsigned us = 20000; us <= 55000; us += 100) {
            assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, us) == 0);
            for (unsigned signal = 1; signal <= 4; ++signal) {
                unsigned previous = 0;
                sensor.signal = (uint16_t)signal;
                for (unsigned light = 75 * signal; light <= 115 * signal; ++light) {
                    sensor.ambient = (uint16_t)light;
                    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
                    assert(ctx.dev.Data.LastRangeMeasure.RangeStatus == 1);
                    assert(ctx.dev.Data.SigmaEstimate >= previous);
                    previous = ctx.dev.Data.SigmaEstimate;
                    ++count;
                }
            }
        }
    }
    assert(count == 567216);
    /* With a custom 25 mm limit, the old wrap at 4,310,177,508
     * used to turn a saturated failure into a valid sample. */
    boot();
    assert(VL53L0X_SetVcselPulsePeriod(DEV, VL53L0X_VCSEL_PERIOD_FINAL_RANGE, 10) == 0);
    assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(DEV, 20000) == 0);
    assert(VL53L0X_SetLimitCheckValue(DEV, FINAL, 512) == 0);
    assert(VL53L0X_SetLimitCheckValue(DEV, SIGMA, 25U << 16) == 0);
    sensor.signal = 1;
    for (sensor.ambient = 104; sensor.ambient <= 106; ++sensor.ambient) {
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(ctx.dev.Data.SigmaEstimate == 42960814U && status_of(SIGMA) == 1);
    }
}

static void test_xtalk_width(void)
{
    /* The range sweep tests fixed-point arithmetic on register values,
     * not the optical range of the module. All cases use 32 SPADs. */
    static const struct {
        uint16_t signal, ambient, threshold, accepted, boundary;
        uint32_t before, after;
    } cases[] = {
        {13, 20, 12, 124, 1079, 3166000, 3169000},
        {16, 16, 16, 267, 1249, 2933000, 2936000},
        {32, 16, 32, 929, 2000, 2097000, 2098000}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        VL53L0X_Reading reading;
        uint32_t previous = 0;
        unsigned accepted = 0;
        boot();
        assert(!VL53L0X_SetXTalkCompensationRateMegaCps(DEV, 104));
        assert(!VL53L0X_SetXTalkCompensationEnable(DEV, 1));
        assert(!VL53L0X_SetLimitCheckValue(DEV, FINAL, cases[i].threshold * 512U));
        sensor.signal = cases[i].signal;
        sensor.ambient = cases[i].ambient;
        for (unsigned r = 0; r <= UINT16_MAX; ++r) {
            sensor.distance_mm = (uint16_t)r;
            int rc = VL53L0X_Sample(&ctx, &reading);
            uint32_t sigma = ctx.dev.Data.SigmaEstimate;
            assert(sigma >= previous);
            assert(rc == (sigma > (18U << 16) ? VL53L0X_INVALID_RANGE : 0));
            if (r >= 30 && r <= 2000 && !rc)
                ++accepted;
            if (r == cases[i].boundary - 1U)
                assert(sigma == cases[i].before);
            if (r == cases[i].boundary)
                assert(sigma == cases[i].after && ctx.range_status == 1);
            previous = sigma;
        }
        assert(previous == 42960814U);
        assert(accepted == cases[i].accepted);
    }

    /* With no return signal, 32 * 48 / 65536 MCPS of crosstalk rounds
     * down to 23 kcps. The correction must not exceed unity. */
    VL53L0X_Reading reading;
    boot();
    assert(!VL53L0X_SetXTalkCompensationRateMegaCps(DEV, 48));
    assert(!VL53L0X_SetXTalkCompensationEnable(DEV, 1));
    sensor.signal = 0;
    sensor.ambient = 0;
    sensor.distance_mm = 0;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
    uint32_t zero_distance = ctx.dev.Data.SigmaEstimate;
    sensor.distance_mm = UINT16_MAX;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
    assert(ctx.dev.Data.SigmaEstimate == zero_distance);
}

static void test_sigma_current(void)
{
    VL53L0X_Reading reading;
    FixPoint1616_t current;
    boot();
    sensor.signal = 32;
    sensor.ambient = 480;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
    assert(!VL53L0X_GetLimitCheckCurrent(DEV, SIGMA, &current) && current == 6878000);
    assert(!VL53L0X_SetLimitCheckEnable(DEV, SIGMA, 0));
    assert(!VL53L0X_GetLimitCheckCurrent(DEV, SIGMA, &current) && !current);
    sensor.signal = 1024;
    sensor.ambient = 0;
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(!ctx.dev.Data.SigmaEstimate && !ctx.dev.Data.LastRangeMeasure.RangeDMaxMilliMeter);
    assert(!VL53L0X_GetLimitCheckCurrent(DEV, SIGMA, &current) && !current);
    assert(!VL53L0X_SetLimitCheckEnable(DEV, SIGMA, 1));
    assert(!VL53L0X_GetLimitCheckCurrent(DEV, SIGMA, &current) && !current);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(!VL53L0X_GetLimitCheckCurrent(DEV, SIGMA, &current) && current == 126000);
}

static void test_dmax_cache(void)
{
    uint16_t range;
    uint8_t enabled;
    FixPoint1616_t rate;
    boot();
    unsigned base = sensor.reads + sensor.writes;
    assert(!VL53L0X_SetDmaxCalParameters(DEV, 0, 0));
    assert(sensor.reads + sensor.writes > base);
    assert(ctx.dev.Data.DeviceSpecificParameters.ReadDataFromDeviceDone == 5);
    base = sensor.reads + sensor.writes;
    sensor.fail_at = base + 1;
    assert(!VL53L0X_SetDmaxCalParameters(DEV, 450, 65536));
    assert(!VL53L0X_SetDmaxCalParameters(DEV, 450, 0));
    assert(!VL53L0X_SetDmaxCalParameters(DEV, 0, 65536));
    assert(!VL53L0X_GetDmaxCalParameters(DEV, &range, &rate));
    assert(range == 400 && rate == ctx.dev.Data.DeviceSpecificParameters.SignalRateMeasFixed400mm);
    assert(sensor.reads + sensor.writes == base);

    /* A genuine failure on a different operation is still sticky. */
    assert(!VL53L0X_SetDmaxCalParameters(DEV, 450, 65536));
    assert(VL53L0X_GetWrapAroundCheckEnable(DEV, &enabled) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(VL53L0X_SetDmaxCalParameters(DEV, 0, 0) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(!VL53L0X_GetDmaxCalParameters(DEV, &range, &rate));
    assert(range == 450 && rate == 65536);
    assert(sensor.reads + sensor.writes == sensor.fail_at);
}

static void test_dmax(void)
{
    VL53L0X_Reading reading;
    VL53L0X_RangingMeasurementData_t raw;
    unsigned previous = UINT16_MAX;
    boot();
    sensor.signal = 32;
    for (sensor.ambient = 128; sensor.ambient < 3800; ++sensor.ambient) {
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        unsigned mm = ctx.dev.Data.LastRangeMeasure.RangeDMaxMilliMeter;
        assert(mm > 0 && mm <= previous);
        if (sensor.ambient == 1755 || sensor.ambient == 1756)
            assert(mm == 38);
        if (sensor.ambient == 2995 || sensor.ambient == 2996)
            assert(mm == 22);
        previous = mm;
    }
    assert(VL53L0X_SetDmaxCalParameters(DEV, UINT16_MAX, UINT32_MAX) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
    assert(ctx.dev.Data.LastRangeMeasure.RangeDMaxMilliMeter == UINT16_MAX);
    /* A reused output must not leak the previous DMax when Sigma is off. */
    assert(VL53L0X_SetLimitCheckEnable(DEV, SIGMA, 0) == 0);
    sensor.invalid = 1;
    memset(&raw, 0xa5, sizeof raw);
    assert(VL53L0X_PerformSingleRangingMeasurement(DEV, &raw) == 0);
    assert(raw.RangeStatus == 2 && raw.RangeDMaxMilliMeter == 0);

    /* A failed NVM read leaves the current calibration untouched. */
    uint16_t range;
    FixPoint1616_t rate;
    assert(VL53L0X_SetDmaxCalParameters(DEV, 450, 65536) == 0);
    ctx.dev.Data.DeviceSpecificParameters.ReadDataFromDeviceDone = 0;
    sensor.fail_at = sensor.reads + sensor.writes + 1;
    assert(VL53L0X_SetDmaxCalParameters(DEV, 0, 0) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(sensor.reads + sensor.writes == sensor.fail_at);
    assert(VL53L0X_GetDmaxCalParameters(DEV, &range, &rate) == 0);
    assert(range == 450 && rate == 65536);
}

static void test_snapshot(void)
{
    VL53L0X_DeviceParameters_t params;
    unsigned transactions = 0;
    for (unsigned fail = 0; fail <= transactions; ++fail) {
        boot();
        memset(&params, 0xa5, sizeof params);
        assert(VL53L0X_GetDeviceParameters(DEV, &params) == 0);
        assert(params.HistogramMode == VL53L0X_HISTOGRAMMODE_DISABLED);
        assert(params.XTalkCompensationRangeMilliMeter == 0);
        params.InterMeasurementPeriodMilliSeconds = 150;
        params.LimitChecksValue[FINAL] = 65536;
        params.LimitChecksValue[MSRC] = params.LimitChecksValue[PRE] = 131072;
        params.LimitChecksEnable[MSRC] = 1;
        params.LimitChecksEnable[PRE] = 0;
        unsigned base = sensor.reads + sensor.writes;
        if (!fail) {
            assert(VL53L0X_SetDeviceParameters(DEV, &params) == 0);
            transactions = sensor.reads + sensor.writes - base;
            assert(transactions > 0);
        } else {
            sensor.fail_at = base + fail;
            assert(VL53L0X_SetDeviceParameters(DEV, &params) == VL53L0X_ERROR_CONTROL_INTERFACE);
            assert(sensor.reads + sensor.writes == sensor.fail_at);
        }
    }
}

int main(void)
{
    test_shared_limits();
    test_encoding();
    test_event_count();
    test_signal_per_spad();
    test_weak_signal();
    test_xtalk_width();
    test_sigma_current();
    test_dmax_cache();
    test_dmax();
    test_snapshot();
    puts("PASS: 196608 crosstalk pulse widths, Sigma lifecycle and cached NVM reads");
    puts("PASS: shared thresholds, per-SPAD limits, snapshots, DMax and 567216 weak-signal cases");
    return 0;
}
