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

int main(void)
{
    test_shared_limits();
    test_encoding();
    test_event_count();
    puts("PASS: shared thresholds, signal limit bounds, no-target status and long-budget Sigma");
    return 0;
}
