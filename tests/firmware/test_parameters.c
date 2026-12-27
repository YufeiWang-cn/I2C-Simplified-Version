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

int main(void)
{
    test_period();
    test_batch();
    test_limit_controls();
    puts("PASS: timer scaling, batch preflight and all 256 signal control bytes");
    return 0;
}
