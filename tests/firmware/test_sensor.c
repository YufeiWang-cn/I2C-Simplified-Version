/* Link the actual ST core and board adapter. Only the I2C device is modelled. */
#include "vl53l0x.h"
#include "sensor_model.h"
#include "vl53l0x_api.h"
#include "vl53l0x_api_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define BASE ((UINTPTR)SENSOR_BASE)

static unsigned word(unsigned reg)
{
    return (sensor.regs[0][reg] << 8) | sensor.regs[0][reg + 1U];
}

static void boot(void)
{
    sensor_reset();
    assert(VL53L0X_Init(BASE) == 0);
    assert(sensor.page == 0 && sensor.nvm_reads >= 3 && sensor.spad_samples > 0);
    assert(sensor.vhv && sensor.phase && sensor.regs[0][0x0a] == 4);
    assert(sensor.regs[0][1] == 0xe8);
}

static void test_ranging(void)
{
    u16 mm = 9;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_NOT_READY);
    boot();
    unsigned phase = sensor.phase, vhv = sensor.vhv;
    assert(VL53L0X_RefreshReference(BASE) == 0);
    assert(sensor.phase == phase + 1 && sensor.vhv == vhv + 1);
    assert(VL53L0X_ReadSingle(BASE, NULL) == I2C_WYF_INVALID);
    assert(VL53L0X_ReadSingle(BASE + 4, &mm) == VL53L0X_NOT_READY);
    assert(VL53L0X_ReadSingle(BASE, &mm) == 0 && mm == 300);
    assert(sensor.regs[1][0x91] == 0x3c && sensor.regs[0][0x13] == 0);
    sensor.invalid = 1;
    sensor.distance_mm = 600;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300 && VL53L0X_LastRangeStatus() == 2);
    sensor.invalid = 0;
    sensor.range_error = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300 && sensor.regs[0][0x13] == 0);
    sensor.range_error = 0;
    assert(VL53L0X_ReadSingle(BASE, &mm) == 0 && mm == 600);
    sensor.stuck = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    assert(mm == 600 && VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_NOT_READY);
    boot();
    sensor.stuck_start = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    boot();
    sensor.fail_low_byte = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == I2C_WYF_NACK && mm == 600);
    boot();
    sensor.stuck_irq = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_IRQ_STUCK && mm == 600);
}

static void test_factory_calibration(void)
{
    VL53L0X_Profile saved, full;
    boot();
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &full) == VL53L0X_NOT_READY);
    assert(VL53L0X_CalibrateOffset(BASE, 0, &saved) == I2C_WYF_INVALID);
    assert(VL53L0X_CalibrateOffset(BASE, 100, NULL) == I2C_WYF_INVALID);
    sensor.distance_mm = 97;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == 0);
    assert(sensor.starts == 50 && saved.spads == 7 && !saved.aperture);
    assert(saved.offset_um == 3000 && saved.xtalk_q16 == 0 && word(0x28) == 12);

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == 0);
    assert(sensor.spad_samples == 0 && sensor.vhv && sensor.phase);
    assert(word(0x28) == 12 && word(0x20) == 0);
    sensor.distance_mm = 560;
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &full) == 0);
    assert(sensor.starts == 50 && full.xtalk_q16 == 1093 && full.offset_um == 3000);

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &full) == 0);
    assert(word(0x20) == (full.xtalk_q16 >> 3) && word(0x28) == 12);
    sensor.distance_mm = 104;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == 0);
    assert(saved.offset_um == -4000 && !saved.xtalk_q16 && word(0x20) == 0);
    assert(word(0x28) == 4096 - 16);

    /* 50 * 1490 exceeds a 16-bit accumulator. */
    sensor.distance_mm = 1490;
    assert(VL53L0X_CalibrateOffset(BASE, 1500, &saved) == 0);
    assert(saved.offset_um == 10000);
    sensor.distance_mm = 1500;
    assert(VL53L0X_CalibrateXTalk(BASE, 1500, &full) == VL53L0X_CAL_FAILED);
    assert(full.xtalk_q16 == 1093);
    boot();
    sensor.invalid = 1;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == VL53L0X_CAL_FAILED);
    assert(saved.offset_um == 10000);
    saved.spads = 0;
    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == VL53L0X_BAD_PROFILE);
    assert(sensor.reads == 0 && sensor.writes == 0);
}

static void check_offset(VL53L0X_Context *ctx, int32_t expected)
{
    int32_t readback = 1;
    assert(word(0x28) == ((uint16_t)(expected / 250) & 0x0fffU));
    assert(VL53L0X_GetOffsetCalibrationDataMicroMeter(&ctx->dev, &readback) == 0);
    assert(readback == expected);
    assert(ctx->dev.Data.CurrentParameters.RangeOffsetMicroMeters == expected);
}

static void test_offset_precision(void)
{
    /* The first 'higher' shots read base + 1, the rest read base. Only
     * the first 'valid' shots are accepted. Correct a 900 mm test reading
     * after reloading each profile on a freshly reset sensor. */
    static const struct {
        unsigned target, base, higher, valid;
        int32_t offset_um;
        unsigned corrected;
    } cases[] = {
        {100,  99, 25, 50,     500,  901},
        {100, 100, 25, 50,    -500,  900},
        {100,  98, 25, 50,    1500,  902},
        {100, 101, 25, 50,   -1500,  899},
        {100,  99, 35, 40,     250,  900}, /* +125 um tie */
        {100, 100,  5, 40,    -250,  900}, /* -125 um tie */
        {100,  99, 36, 40,       0,  900},
        {100, 100,  4, 40,       0,  900},
        {600,  89,  0, 50,  511000, 1411},
        {100, 612,  0, 50, -512000,  388}
    };
    VL53L0X_Context ctx;
    VL53L0X_Profile saved;
    const VL53L0X_Profile previous = {7, 0, 5000, 1093};
    uint16_t shots[50];
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sensor_reset();
        sensor.apply_offset = 1;
        assert(VL53L0X_Open(&ctx, BASE, &previous) == 0);
        check_offset(&ctx, previous.offset_um);
        assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_TCC, 1) == 0);
        for (unsigned j = 0; j < 50; ++j)
            shots[j] = (uint16_t)(cases[i].base + (j < cases[i].higher));
        sensor.samples = shots;
        sensor.sample_count = 50;
        sensor.invalid_from = cases[i].valid + 1;
        assert(VL53L0X_Offset(&ctx, cases[i].target, &saved) == 0);
        assert(sensor.starts == 50 && (sensor.regs[0][1] & 0x10));
        assert(saved.offset_um == cases[i].offset_um && !saved.xtalk_q16);
        assert(ctx.profile.offset_um == saved.offset_um && !word(0x20));
        check_offset(&ctx, cases[i].offset_um);

        sensor_reset();
        sensor.apply_offset = 1;
        sensor.distance_mm = 900;
        assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
        check_offset(&ctx, cases[i].offset_um);
        VL53L0X_Reading reading;
        assert(VL53L0X_Sample(&ctx, &reading) == 0);
        assert(reading.raw_mm == cases[i].corrected && reading.filtered_mm == reading.raw_mm);
    }

    /* Corrections one step outside the accepted range must fail before
     * writing a clipped offset or publishing a replacement profile. */
    for (int negative = 0; negative <= 1; ++negative) {
        sensor_reset();
        saved = previous;
        assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
        assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_TCC, 1) == 0);
        for (unsigned j = 0; j < 40; ++j)
            shots[j] = negative ? 612 + (j < 10) : 88 + (j < 30);
        sensor.samples = shots;
        sensor.sample_count = 40;
        sensor.invalid_from = 41;
        assert(VL53L0X_Offset(&ctx, negative ? 100 : 600, &saved) == VL53L0X_CAL_FAILED);
        assert(!ctx.ready && ctx.api_status == VL53L0X_ERROR_RANGE_ERROR);
        assert(saved.offset_um == previous.offset_um && saved.xtalk_q16 == previous.xtalk_q16);
        assert(sensor.regs[0][1] & 0x10);
        check_offset(&ctx, 0);
    }

    /* A completed batch can fail the quality gate without a transport
     * fault. The original TCC setting still needs to be restored. */
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_TCC, 1) == 0);
    sensor.invalid = 1;
    assert(VL53L0X_Offset(&ctx, 100, &saved) == VL53L0X_CAL_FAILED);
    assert(sensor.starts == 50 && (sensor.regs[0][1] & 0x10));
    assert(!ctx.ready && saved.offset_um == previous.offset_um);
}

static void test_xtalk_precision(void)
{
    /* Two equal groups of 20 retained shots. Average the Q8.8 counts
     * before rounding the mean to the nearest whole SPAD. */
    static const struct {
        uint16_t first, second;
        uint32_t rate;
    } cases[] = {
        {32 * 256 + 255, 32 * 256 + 255, 1059}, /* 32.996 -> 33 */
        {32 * 256 + 128, 32 * 256 + 128, 1059}, /* 32.500 -> 33 */
        {32 * 256 + 128, 32 * 256 + 126, 1093}, /* 32.496 -> 32 */
        {UINT16_MAX, UINT16_MAX, 137}           /* 255.996 -> 256 */
    };
    const VL53L0X_Profile previous = {7, 0, 500, 0};
    VL53L0X_Context ctx;
    VL53L0X_Profile saved;
    uint16_t shots[50], spads[50];
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &previous) == 0);
        for (unsigned j = 0; j < 50; ++j) {
            shots[j] = j < 40 ? 560 : 300;
            spads[j] = j < 20 ? cases[i].first : j < 40 ? cases[i].second : 256;
        }
        sensor.samples = shots;
        sensor.sample_spads_q8 = spads;
        sensor.sample_count = 50;
        sensor.invalid_from = 47;
        assert(VL53L0X_XTalk(&ctx, 600, &saved) == 0);
        assert(sensor.starts == 50 && saved.xtalk_q16 == cases[i].rate);
        assert(word(0x20) == (saved.xtalk_q16 >> 3));
    }
}

static void test_xtalk_limits(void)
{
    /* Raw Q9.7 signal and distance for a 600 mm target, 32 SPADs.
     * A nonzero Q3.13 register accepts Q16.16 rates 8..524287. */
    static const struct {
        uint16_t signal, distance;
        uint32_t rate;
    } cases[] = {
        {  256, 599,      7},
        {  288, 599,      8},
        {40874, 119, 524287},
        {40206, 111, 524288},
        {39680, 100, 529073}, /* Would wrap to a nonzero register value. */
        { 1024, 600,      0}
    };
    const VL53L0X_Profile previous = {7, 0, 500, 1093};
    VL53L0X_Context ctx;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        VL53L0X_Profile saved = previous;
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &previous) == 0);
        sensor.nonzero_xtalk_writes = 0;
        sensor.signal = cases[i].signal;
        sensor.distance_mm = cases[i].distance;
        int rc = VL53L0X_XTalk(&ctx, 600, &saved);
        assert(sensor.starts == 50 && saved.offset_um == previous.offset_um);
        if (cases[i].rate < 8 || cases[i].rate >= 524288) {
            assert(rc == VL53L0X_CAL_FAILED && !ctx.ready);
            assert(!sensor.nonzero_xtalk_writes && !word(0x20));
            assert(ctx.api_status == VL53L0X_ERROR_RANGE_ERROR);
            assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);
            assert(saved.xtalk_q16 == previous.xtalk_q16);
            assert(ctx.profile.xtalk_q16 == previous.xtalk_q16);
            assert(ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps ==
                   previous.xtalk_q16);
            /* A saved zero explicitly disables crosstalk compensation. */
            saved.xtalk_q16 = cases[i].rate;
            sensor_reset();
            if (saved.xtalk_q16) {
                assert(VL53L0X_Open(&ctx, BASE, &saved) == VL53L0X_BAD_PROFILE);
                assert(!sensor.reads && !sensor.writes);
            } else {
                assert(VL53L0X_Open(&ctx, BASE, &saved) == 0 && !word(0x20));
            }
        } else {
            assert(rc == 0 && ctx.ready && saved.xtalk_q16 == cases[i].rate);
            assert(sensor.nonzero_xtalk_writes == 1);
            assert(word(0x20) == (saved.xtalk_q16 >> 3));
            sensor_reset();
            assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
            assert(word(0x20) == (saved.xtalk_q16 >> 3));
        }
    }

    /* Exercise the ST output directly. Its final register write can still
     * fail after a complete batch of good measurements. */
    unsigned final_write = 0;
    for (int fail = 0; fail <= 1; ++fail) {
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &previous) == 0);
        sensor.distance_mm = 560;
        sensor.signal = 9U << 7;
        sensor.fail_at = final_write;
        FixPoint1616_t rate = UINT32_MAX;
        int rc = VL53L0X_PerformXTalkCalibration(&ctx.dev, 600U << 16, &rate);
        if (!fail) {
            assert(rc == 0 && rate == 1229 && word(0x20) == (rate >> 3));
            final_write = sensor.reads + sensor.writes;
        } else {
            assert(rc == VL53L0X_ERROR_CONTROL_INTERFACE && ctx.dev.io_error == I2C_WYF_NACK);
            assert(rate == UINT32_MAX && !word(0x20));
            assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);
            assert(ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps ==
                   previous.xtalk_q16);
        }
    }
}

static void test_software_xtalk(void)
{
    /* Gain 999 moves compensation out of the sensor. Pair each distance
     * with its effective SPAD count in Q8.8. The four bad shots must not
     * enter the two-sample mean or stop the next measurement. */
    static const uint16_t shots[] = {100, 100, 100, 100, 256, 1200};
    static const uint16_t spads[] = {256, 9 * 256, 8 * 256, 64 * 256, 256, 256};
    static const struct {
        uint16_t signal_q7;
        uint32_t rate_q16;
    } invalid[] = {
        {4 << 7, 32768},  /* 4 - 9 * 0.5 < 0 */
        {4 << 7, 32768},  /* 4 - 8 * 0.5 = 0 */
        {4 << 7, 4 << 16}, /* SPAD product equals 2^32 before scaling */
        {2 << 7, 255 << 9} /* Positive denominator, corrected range 65536 */
    };
    const VL53L0X_FilterConfig cfg = { .mode = VL53L0X_FILTER_MEAN, .window = 2 };
    const VL53L0X_Profile saved = {7, 0, 0, 98304}; /* 1.5 MCPS */
    VL53L0X_Context ctx;
    VL53L0X_Reading reading;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(!word(0x20));
    sensor.samples = shots;
    sensor.sample_spads_q8 = spads;
    sensor.sample_count = sizeof shots / sizeof shots[0];
    sensor.signal = 4 << 7;
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(reading.raw_mm == 160 && reading.filtered_mm == 160);
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        sensor.signal = invalid[i].signal_q7;
        assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, invalid[i].rate_q16) == 0);
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(ctx.ready && ctx.range_status == 2 && !sensor.regs[0][0x13]);
        assert(ctx.dev.Data.LastRangeMeasure.RangeStatus == 2);
        assert(reading.raw_mm == 160 && reading.filtered_mm == 160);
        assert(ctx.history.count == 1 && ctx.history.consecutive_invalid == i + 1);
    }
    sensor.signal = 64 << 7;
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, 8192) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    /* 1199 * (64 << 16) exceeds 32 bits. */
    assert(reading.raw_mm == 1201 && reading.filtered_mm == 681);
    assert(!ctx.history.consecutive_invalid && !ctx.range_status);

    /* A ratio of 257 at 255 mm still fits. Isolate the arithmetic from
     * the sigma limit at this artificial edge of the register format. */
    assert(VL53L0X_SetLimitCheckEnable(&ctx.dev, VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, 0) == 0);
    sensor.distance_mm = 255;
    sensor.signal = 257;
    /* The model defaults to 32 SPADs after the scripted shots. */
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, 4096) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == UINT16_MAX);
}

static void test_xtalk_gain_switch(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 98304};
    static const uint16_t shots[] = {400, 400, 400, 400, 400};
    static const uint16_t spads[] = {384, 384, 768, 384, 384};
    VL53L0X_Context ctx;
    VL53L0X_RangingMeasurementData_t result = {0};
    VL53L0X_DeviceParameters_t params = {0};
    FixPoint1616_t rate;
    uint8_t enabled;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    assert(VL53L0X_SetRangeFractionEnable(&ctx.dev, 1) == 0);
    /* The model returns quarter-mm register units. Gain 1000 must not
     * correct hardware-compensated data a second time. */
    sensor.samples = shots;
    sensor.sample_spads_q8 = spads;
    sensor.sample_count = sizeof shots / sizeof shots[0];
    sensor.signal = 4 << 7;
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
    assert(!result.RangeStatus && result.RangeMilliMeter == 100);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(VL53L0X_GetXTalkCompensationRateMegaCps(&ctx.dev, &rate) == 0);
    assert(rate == saved.xtalk_q16 && !word(0x20));
    assert(VL53L0X_GetXTalkCompensationEnable(&ctx.dev, &enabled) == 0 && enabled);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &params) == 0);
    assert(params.XTalkCompensationEnable && params.XTalkCompensationRateMegaCps == rate);
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
    /* 400 * 4 / (4 - 1.5 * 1.5) gives 914 quarter-mm units. */
    assert(!result.RangeStatus && result.RangeMilliMeter == 228);
    assert(result.RangeFractionalPart == 128);
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
    assert(result.RangeStatus == 2 && !result.RangeMilliMeter && !result.RangeFractionalPart);
    /* The same shot with a hardware phase failure keeps that status. */
    sensor.regs[0][0x14] = VL53L0X_DEVICEERROR_RANGEPHASECHECK << 3;
    assert(VL53L0X_GetRangingMeasurementData(&ctx.dev, &result) == 0);
    assert(result.RangeStatus == 4);
    assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 0) == 0);
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
    assert(!result.RangeStatus && result.RangeMilliMeter == 100);
    assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 1) == 0);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
    assert(word(0x20) == (saved.xtalk_q16 >> 3));
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
    assert(!result.RangeStatus && result.RangeMilliMeter == 100);

    /* A failed handover must leave the previous gain in effect. */
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, 8U << 16) == 0);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(ctx.dev.Data.LinearityCorrectiveGain == 999 && !word(0x20));
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, saved.xtalk_q16) == 0);
    sensor.io_error = I2C_WYF_NACK;
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(ctx.dev.Data.LinearityCorrectiveGain == 999 && ctx.dev.io_error == I2C_WYF_NACK);
}

static void test_xtalk_register(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 1093};
    VL53L0X_Context ctx;
    VL53L0X_Reading reading;
    FixPoint1616_t rate;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    sensor.signal = 4 << 7;
    sensor.distance_mm = 1200;

    /* A read of the quantized register must not lose the three low
     * bits needed by software when switching back to gain 999. */
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 1383);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
    assert(VL53L0X_GetXTalkCompensationRateMegaCps(&ctx.dev, &rate) == 0);
    assert(rate == 1088 && word(0x20) == 136);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 1383);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
    sensor.regs[0][0x21] = 137; /* An external change must update the cache. */
    assert(VL53L0X_GetXTalkCompensationRateMegaCps(&ctx.dev, &rate) == 0);
    assert(rate == 1096 && ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps == rate);

    /* Reject both a zero and a nonzero wrapped register value. */
    static const uint32_t invalid[] = {7, 524288, 524296};
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        unsigned writes = sensor.writes;
        assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, invalid[i]) ==
               VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && word(0x20) == 137);
        assert(ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps == rate);
        assert(ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);

        assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
        assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, invalid[i]) == 0);
        assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 0) == 0);
        assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
        writes = sensor.writes;
        assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 1) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && !word(0x20));
        assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);
        assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, rate) == 0);
        assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 1) == 0);
    }
    assert(VL53L0X_SetXTalkCompensationRateMegaCps(&ctx.dev, 0) == 0);
    assert(!word(0x20) && !ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);
}

static void test_xtalk_parameter_restore(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 32768};
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t on = {0}, off = {0};
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &on) == 0);
    assert(on.XTalkCompensationEnable && on.XTalkCompensationRateMegaCps == 32768);
    assert(VL53L0X_SetXTalkCompensationEnable(&ctx.dev, 0) == 0);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &off) == 0);
    assert(!off.XTalkCompensationEnable && off.XTalkCompensationRateMegaCps == 32768);
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &on) == 0);
    assert(ctx.dev.Data.CurrentParameters.XTalkCompensationEnable && !word(0x20));
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &off) == 0);
    assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable && !word(0x20));

    /* Restoring disabled settings must never briefly enable the staged
     * rate or write a truncated value even when hardware was enabled. */
    assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &on) == 0);
    assert(word(0x20) == (32768 >> 3));
    off.XTalkCompensationRateMegaCps = 524296;
    sensor.nonzero_xtalk_writes = 0;
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &off) == 0);
    assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable && !word(0x20));
    assert(!sensor.nonzero_xtalk_writes);
    off.XTalkCompensationEnable = 1;
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &off) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(!ctx.dev.Data.CurrentParameters.XTalkCompensationEnable && !word(0x20));
    assert(!sensor.nonzero_xtalk_writes);
}

static void test_xtalk_snapshot(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 1093};
    static const uint16_t shots[] = {4, 100, 4, 100};
    static const uint16_t spads[] = {30 * 256, 30 * 256, 30 * 256, 30 * 256};
    VL53L0X_DeviceParameters_t snapshot = {0};
    VL53L0X_Context ctx;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    sensor.samples = shots;
    sensor.sample_spads_q8 = spads;
    sensor.sample_count = 4;
    for (unsigned pass = 0; pass < 2; ++pass) {
        VL53L0X_Reading reading = {0};
        assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
        /* 1093 * 30 exceeds 0.5 MCPS, but the hardware rate 1088 * 30
         * would leave a positive residual and produce a false 1024 mm. */
        sensor.signal = 64;
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(ctx.range_status == 2 && !reading.raw_mm);
        sensor.signal = 68;
        assert(VL53L0X_Sample(&ctx, &reading) == 0 && reading.raw_mm == 1718);
        assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 1000) == 0);
        if (pass == 0) {
            assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
            assert(snapshot.XTalkCompensationEnable && snapshot.XTalkCompensationRateMegaCps == 1093);
            assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
            assert(word(0x20) == 136);
        }
    }

    /* A snapshot must also notice an external change or disable. */
    sensor.regs[0][0x21] = 137;
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(snapshot.XTalkCompensationEnable && snapshot.XTalkCompensationRateMegaCps == 1096);
    sensor.regs[0][0x21] = 0;
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(!snapshot.XTalkCompensationEnable && snapshot.XTalkCompensationRateMegaCps == 1096);
}

static void test_applied_xtalk_rate(void)
{
    const uint32_t rates[] = {1088, 1093};
    for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; ++i) {
        const VL53L0X_Profile saved = {7, 0, 0, rates[i]};
        VL53L0X_Context ctx;
        VL53L0X_RangingMeasurementData_t result = {0};
        FixPoint1616_t rate;
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
        assert(word(0x20) == 136);
        sensor.distance_mm = 100;
        sensor.signal = 32;
        sensor.ambient = 439;
        /* Identical hardware compensation must give the same Sigma result
         * on either side of a readback, regardless of the three low bits. */
        for (unsigned pass = 0; pass < 2; ++pass) {
            if (pass) {
                assert(VL53L0X_GetXTalkCompensationRateMegaCps(&ctx.dev, &rate) == 0);
                assert(rate == 1088);
            }
            assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &result) == 0);
            assert(result.RangeStatus == 1 && ctx.dev.Data.SigmaEstimate == 1185000);
            assert(VL53L0X_get_total_xtalk_rate(&ctx.dev, &result, &rate) == 0);
            assert(rate == 1088 * 32);
            assert(VL53L0X_get_total_signal_rate(&ctx.dev, &result, &rate) == 0);
            assert(rate == (1U << 14) + 1088 * 32);
        }
        assert(VL53L0X_SetLinearityCorrectiveGain(&ctx.dev, 999) == 0);
        assert(VL53L0X_get_total_xtalk_rate(&ctx.dev, &result, &rate) == 0);
        assert(rate == rates[i] * 32);
        assert(VL53L0X_get_total_signal_rate(&ctx.dev, &result, &rate) == 0);
        assert(rate == (1U << 14) + rates[i] * 32);
    }
}

static void test_intermeasurement_period(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 0};
    for (unsigned osc = 0; osc <= 2; osc += 2) {
        VL53L0X_Context ctx;
        VL53L0X_DeviceParameters_t snapshot = {0};
        uint32_t period = 456;
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
        sensor.regs[0][VL53L0X_REG_OSC_CALIBRATE_VAL] = 0;
        sensor.regs[0][VL53L0X_REG_OSC_CALIBRATE_VAL + 1] = (uint8_t)osc;
        assert(VL53L0X_SetInterMeasurementPeriodMilliSeconds(&ctx.dev, 123) == 0);
        assert(VL53L0X_GetInterMeasurementPeriodMilliSeconds(&ctx.dev, &period) == 0);
        assert(period == 123 && ctx.dev.Data.CurrentParameters.InterMeasurementPeriodMilliSeconds == 123);
        snapshot.InterMeasurementPeriodMilliSeconds = 789;
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(snapshot.InterMeasurementPeriodMilliSeconds == 123);
        assert(VL53L0X_SetInterMeasurementPeriodMilliSeconds(&ctx.dev, 0) == 0);
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(!word(4) && word(6) == (osc ? 246U : 123U));
    }
}

static void test_budget_snapshot(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 0};
    const uint32_t requests[] = {33000, 32908};
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t snapshot = {0};
    VL53L0X_Reading reading = {0};
    uint32_t actual;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    sensor.distance_mm = 100;
    sensor.signal = 32;
    /* Same register values must put samples on the same side of the
     * 18 mm Sigma threshold, even before a query or a snapshot restore. */
    for (unsigned i = 0; i < sizeof requests / sizeof requests[0]; ++i) {
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, requests[i]) == 0);
        for (unsigned pass = 0; pass < 2; ++pass) {
            assert(word(0x51) == 0x0096 && word(0x71) == 0x028a);
            assert(ctx.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs == 8061);
            assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 15329);
            sensor.ambient = 70;
            assert(VL53L0X_Sample(&ctx, &reading) == 0);
            assert(reading.raw_mm == 100 && ctx.dev.Data.SigmaEstimate == 1169000);
            sensor.ambient = 71;
            assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
            assert(ctx.range_status == 1 && ctx.dev.Data.SigmaEstimate == 1182000);
            assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
            assert(actual == 32908);
            assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
            assert(snapshot.MeasurementTimingBudgetMicroSeconds == requests[i]);
            assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
        }
    }

    /* A snapshot must update the live estimator if hardware has changed. */
    ++sensor.regs[0][0x72];
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == 33060);
    assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 15481);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(reading.raw_mm == 100 && ctx.dev.Data.SigmaEstimate == 1173000);
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == actual);
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(word(0x71) == 0x028b);

    /* A direct query must refresh both parts of the combined timeout. */
    sensor.regs[0][0x52] = 0x97;
    sensor.regs[0][0x72] = 0x8a;
    assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
    assert(actual == 32923);
    assert(ctx.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs == 8114);
    assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 15291);

    /* Both an external write and a 20 ms API request produce 0x00d5. */
    sensor.regs[0][0x52] = 0x96;
    sensor.regs[0][0x71] = 0;
    sensor.regs[0][0x72] = 0xd5;
    for (unsigned pass = 0; pass < 2; ++pass) {
        if (pass)
            assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 20000) == 0);
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
        assert(actual == 19981 && word(0x71) == 0x00d5);
        assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 2402);
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
        assert(ctx.range_status == 1 && ctx.dev.Data.SigmaEstimate == 1907000);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, actual) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(snapshot.MeasurementTimingBudgetMicroSeconds == 20000);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 33000) == 0);
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(word(0x71) == 0x00d5);
    }
    /* A shorter external setting has no equivalent legal request. */
    sensor.regs[0][0x72] = 0xd4;
    snapshot.MeasurementTimingBudgetMicroSeconds = 123;
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == 123);
    assert(ctx.dev.Data.CurrentParameters.MeasurementTimingBudgetMicroSeconds == 20000);
    assert(!ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs);
    unsigned starts = sensor.starts;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_NOT_READY && ctx.ready);
    assert(sensor.starts == starts);
    assert(VL53L0X_SetWrapAroundCheckEnable(&ctx.dev, 1) == 0);
    assert(word(0x71) == 0x00d5);
}

static void test_quantized_sequence(void)
{
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t snapshot = {0};
    uint32_t actual;
    const FixPoint1616_t too_long[] = {1534198, 1540096}; /* 23.41, 23.50 ms */
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    for (unsigned i = 0; i < sizeof too_long / sizeof too_long[0]; ++i) {
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
        assert(actual == 32908);
        /* The last final clock would be lost in the encoded mantissa.
         * The attempted PRE_RANGE change must roll back completely. */
        assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE,
                                             too_long[i]) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(word(0x51) == 0x0096 && word(0x71) == 0x028a);
        assert(ctx.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs == 8061);
        assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 15329);
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(snapshot.MeasurementTimingBudgetMicroSeconds == 33000);
    }
    /* The nearby 23.40 ms request still leaves four final clocks. */
    assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE, 1533542) == 0);
    assert(word(0x51) == 0x01da && word(0x71) == 0x01dc);
    assert(ctx.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs == 23329);
    assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 153);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == 33000);
}

static void test_inactive_steps(void)
{
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t snapshot = {0};
    uint32_t actual;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    for (unsigned pass = 0; pass < 2; ++pass) {
        if (pass)
            assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE, 0) == 0);
        else
            assert(VL53L0X_SetWrapAroundCheckEnable(&ctx.dev, 0) == 0);
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
        assert(actual == 17029 && sensor.regs[0][1] == 0x68);
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(!snapshot.WrapAroundCheckEnable && snapshot.MeasurementTimingBudgetMicroSeconds == 33000);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 20000) == 0);
        assert(word(0x71) == 0x028a);
        assert(ctx.dev.Data.CurrentParameters.MeasurementTimingBudgetMicroSeconds == 20000);
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
        assert(word(0x71) == 0x028a && sensor.regs[0][1] == 0x68);
        assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE, 1) == 0);
        assert(VL53L0X_GetMeasurementTimingBudgetMicroSeconds(&ctx.dev, &actual) == 0);
        assert(actual == 32908 && word(0x71) == 0x028a);
    }
    assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE, 0) == 0);
    assert(ctx.dev.Data.DeviceSpecificParameters.PreRangeTimeoutMicroSecs == 0);
    assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 24137);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(snapshot.MeasurementTimingBudgetMicroSeconds == 33000);
    assert(VL53L0X_SetDeviceParameters(&ctx.dev, &snapshot) == 0);
    assert(word(0x71) == 0x029e);
}

static VL53L0X_Error final_enable(VL53L0X_Context *ctx, int wrap, uint8_t enabled)
{
    if (wrap)
        return VL53L0X_SetWrapAroundCheckEnable(&ctx->dev, enabled);
    return VL53L0X_SetSequenceStepEnable(&ctx->dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE, enabled);
}

static void test_final_reactivation(void)
{
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t request = {0};
    for (int wrap = 0; wrap <= 1; ++wrap) {
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
        unsigned writes = sensor.writes;
        sensor.fail_at = sensor.reads + writes + 1;
        assert(final_enable(&ctx, wrap, 0) == VL53L0X_ERROR_CONTROL_INTERFACE);
        assert(sensor.writes == writes && sensor.regs[0][1] == 0xe8);
        assert(ctx.dev.io_error == I2C_WYF_NACK);

        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
        assert(final_enable(&ctx, wrap, 0) == 0);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 20000) == 0);
        assert(word(0x71) == 0x028a && sensor.regs[0][1] == 0x68);
        unsigned start_reads = sensor.reads;
        assert(final_enable(&ctx, wrap, 1) == 0);
        unsigned timing_reads = sensor.reads - start_reads;
        assert(timing_reads > 0);
        assert(word(0x71) == 0x00d5 && sensor.regs[0][1] == 0xe8);
        assert(ctx.dev.Data.CurrentParameters.WrapAroundCheckEnable == 1);
        assert(ctx.dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs == 2402);

        /* The pre-range fits by itself but leaves no representable final
         * timeout. Reject the old budget before setting bit 7. A batch
         * with enough time must use its own budget on the first attempt. */
        assert(final_enable(&ctx, wrap, 0) == 0);
        assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 33000) == 0);
        assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE, 1534198) == 0);
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &request) == 0);
        writes = sensor.writes;
        assert(final_enable(&ctx, wrap, 1) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && sensor.regs[0][1] == 0x68 && word(0x71) == 0x00d5);
        assert(!ctx.dev.Data.CurrentParameters.WrapAroundCheckEnable);
        request.WrapAroundCheckEnable = 1;
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &request) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.writes == writes && sensor.regs[0][1] == 0x68);
        request.MeasurementTimingBudgetMicroSeconds = 35000;
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &request) == 0);
        assert(sensor.regs[0][1] == 0xe8 && word(0x71) > word(0x51));
        assert(VL53L0X_GetDeviceParameters(&ctx.dev, &request) == 0);
        assert(request.WrapAroundCheckEnable && request.MeasurementTimingBudgetMicroSeconds == 35000);

        /* Fail each preflight read and the first write. The enable bit
         * must stay low until the staged final timeout has been loaded. */
        for (unsigned nth = 1; nth <= timing_reads + 1; ++nth) {
            sensor_reset();
            assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
            assert(final_enable(&ctx, wrap, 0) == 0);
            assert(VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx.dev, 20000) == 0);
            writes = sensor.writes;
            sensor.fail_at = sensor.reads + writes + nth;
            assert(final_enable(&ctx, wrap, 1) == VL53L0X_ERROR_CONTROL_INTERFACE);
            assert(ctx.dev.io_error == I2C_WYF_NACK);
            assert(sensor.writes == writes + (nth > timing_reads));
            assert(sensor.regs[0][1] == 0x68 && word(0x71) == 0x028a);
            assert(!ctx.dev.Data.CurrentParameters.WrapAroundCheckEnable);
        }
    }
}

static void test_invalid_batch(void)
{
    const VL53L0X_Profile saved = {7, 0, 0, 1093};
    const uint32_t invalid[] = {0, 7, 524288, 524296};
    VL53L0X_Context ctx;
    VL53L0X_DeviceParameters_t request = {0};
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    assert(VL53L0X_GetDeviceParameters(&ctx.dev, &request) == 0);
    request.DeviceMode = VL53L0X_DEVICEMODE_CONTINUOUS_TIMED_RANGING;
    request.InterMeasurementPeriodMilliSeconds = 123;
    request.XTalkCompensationEnable = 1;
    unsigned reads = sensor.reads, writes = sensor.writes;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        request.XTalkCompensationRateMegaCps = invalid[i];
        assert(VL53L0X_SetDeviceParameters(&ctx.dev, &request) == VL53L0X_ERROR_INVALID_PARAMS);
        assert(sensor.reads == reads && sensor.writes == writes);
        assert(ctx.dev.Data.CurrentParameters.DeviceMode == VL53L0X_DEVICEMODE_SINGLE_RANGING);
        assert(!ctx.dev.Data.CurrentParameters.InterMeasurementPeriodMilliSeconds);
        assert(ctx.dev.Data.CurrentParameters.XTalkCompensationRateMegaCps == saved.xtalk_q16);
        assert(ctx.dev.Data.CurrentParameters.XTalkCompensationEnable);
        assert(!word(4) && !word(6) && word(0x20) == 136);
    }
}

static void test_init_errors(void)
{
    sensor_reset();
    sensor.regs[0][0xc0] = 0;
    assert(VL53L0X_Init(BASE) == VL53L0X_BAD_ID && !sensor.writes);
    sensor_reset();
    sensor.io_error = I2C_WYF_NACK;
    assert(VL53L0X_Init(BASE) == I2C_WYF_NACK);
    sensor_reset();
    sensor.stuck_nvm = 1;
    assert(VL53L0X_Init(BASE) == VL53L0X_TIMEOUT);
    assert(!strcmp(VL53L0X_LastStep(), "StaticInit"));
    sensor_reset();
    sensor.stuck = 1;
    assert(VL53L0X_Init(BASE) == VL53L0X_TIMEOUT);
    assert(!sensor.starts);
}

static void test_calibration_quality(void)
{
    VL53L0X_Profile saved = {7, 0, 1000, 0};
    static const uint16_t spikes[] = {850, 1500, 500, 301, 320, 1867};
    static const uint16_t split[] = {
        210, 210, 210, 210, 210, 210, 210, 210, 210, 210, 210
    };

    boot();
    sensor.distance_mm = 97;
    sensor.invalid_from = 2;  /* Only the first measurement is valid. */
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == VL53L0X_CAL_FAILED);
    assert(sensor.starts == 50 && saved.offset_um == 1000);
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == VL53L0X_NOT_READY);

    boot();
    sensor.distance_mm = 97;
    sensor.samples = spikes;
    sensor.sample_count = 6;
    sensor.invalid_from = 47; /* 40 inliers, six spikes and four invalid shots. */
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == 0);
    assert(saved.offset_um == 3000 && word(0x28) == 12);

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == 0);
    sensor.distance_mm = 560;
    sensor.samples = spikes;
    sensor.sample_count = 6;
    sensor.invalid_from = 47;
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &saved) == 0);
    assert(saved.xtalk_q16 == 1093 && word(0x20) == (1093 >> 3));

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == 0);
    sensor.distance_mm = 560;
    sensor.invalid_from = 40; /* 39 valid samples cannot produce a profile. */
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &saved) == VL53L0X_CAL_FAILED);
    assert(saved.xtalk_q16 == 1093 && saved.offset_um == 3000);

    boot();
    sensor.distance_mm = 97;
    sensor.samples = split;
    sensor.sample_count = 11; /* 50 valid but only 39 agree with the median. */
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == VL53L0X_CAL_FAILED);
    assert(saved.xtalk_q16 == 1093 && saved.offset_um == 3000);
}

static void test_reference_and_poll_limits(void)
{
    VL53L0X_Context ctx;
    VL53L0X_Reading reading;
    sensor_reset();
    sensor.spad_exact = 1;
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    assert(sensor.spad_samples == 5 && ctx.profile.spads == 7);
    sensor.start_busy = VL53L0X_DEFAULT_MAX_LOOP - 1;
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    assert(sensor.start_polls == VL53L0X_DEFAULT_MAX_LOOP);
    sensor.start_busy = VL53L0X_DEFAULT_MAX_LOOP;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_TIMEOUT);
    assert(sensor.start_polls == VL53L0X_DEFAULT_MAX_LOOP);
}

static void test_spad_map(void)
{
    VL53L0X_Context ctx;
    /* NVM bit 7 selects the aperture group. Counts of one or two remain
     * valid factory inputs even though fresh SPAD management starts at 3. */
    static const uint8_t good[] = {1, 2, 12, 0x81, 0x82, 0xa0};
    static const uint8_t bad[] = {0, 13, 0x80, 0xa1, 0xff};
    for (unsigned i = 0; i < sizeof bad; ++i) {
        sensor_reset();
        sensor.nvm_spads = bad[i];
        assert(VL53L0X_Open(&ctx, BASE, NULL) == VL53L0X_CAL_FAILED);
        assert(!ctx.ready && ctx.api_status == VL53L0X_ERROR_REF_SPAD_INIT);
        assert(!sensor.vhv && !sensor.spad_samples && !sensor.starts);
    }
    sensor_reset();
    sensor.no_reference = 1;
    assert(VL53L0X_Open(&ctx, BASE, NULL) == VL53L0X_CAL_FAILED);
    assert(!ctx.ready && ctx.api_status == VL53L0X_ERROR_REF_SPAD_INIT);
    assert(sensor.spad_samples && !sensor.starts);

    for (unsigned i = 0; i < sizeof good; ++i) {
        sensor_reset();
        sensor.nvm_spads = good[i];
        assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
        assert(ctx.profile.spads == 7 && !ctx.profile.aperture);
    }

    /* Uncached readback covers bits 0..43. The aperture group starts at
     * bit 12, and the high nibble of the last byte must be ignored. */
    static const struct { uint8_t reg, mask, count, aperture; } maps[] = {
        {0xb0, 0x70, 3, 0}, {0xb1, 0x08, 1, 0}, {0xb1, 0x10, 1, 1},
        {0xb5, 0x0a, 2, 1}, {0xb5, 0x0f, 4, 1}, {0xb5, 0xff, 4, 1},
        {0xb5, 0xf0, 0, 0}
    };
    for (unsigned i = 0; i < sizeof maps / sizeof maps[0]; ++i) {
        uint32_t count = 99;
        uint8_t aperture = 99;
        VL53L0X_SETDEVICESPECIFICPARAMETER(&ctx.dev, RefSpadsInitialised, 0);
        memset(&sensor.regs[0][0xb0], 0, 6);
        sensor.regs[0][maps[i].reg] = maps[i].mask;
        assert(VL53L0X_GetReferenceSpads(&ctx.dev, &count, &aperture) == 0);
        assert(count == maps[i].count && aperture == maps[i].aperture);
        unsigned reads = sensor.reads;
        count = aperture = 99;
        assert(VL53L0X_GetReferenceSpads(&ctx.dev, &count, &aperture) == 0);
        assert(sensor.reads == reads);
        assert(count == maps[i].count && aperture == maps[i].aperture);
    }
}

static void test_spad_profiles(void)
{
    const VL53L0X_Profile old = {7, 0, 500, 1093};
    static const struct { unsigned count, aperture; } maps[] = {
        {8, 0}, {7, 1}, {8, 1}
    };
    for (unsigned i = 0; i < sizeof maps / sizeof maps[0]; ++i) {
        VL53L0X_Context ctx;
        VL53L0X_Profile out = {3, 0, 250, 8};
        uint8_t expected[6];
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &old) == 0);
        assert(VL53L0X_SetReferenceSpads(&ctx.dev, maps[i].count, maps[i].aperture) == 0);
        assert(VL53L0X_Refresh(&ctx) == 0);
        memcpy(expected, &sensor.regs[0][0xb0], sizeof expected);

        /* The prior offset belongs to 7 non-aperture SPADs. Reject without
         * touching compensation, taking a shot or replacing either profile. */
        sensor.distance_mm = 560;
        unsigned io = sensor.reads + sensor.writes;
        assert(VL53L0X_XTalk(&ctx, 600, &out) == VL53L0X_NOT_READY);
        assert(sensor.reads + sensor.writes == io && !sensor.starts);
        assert(out.spads == 3 && !out.aperture && out.offset_um == 250 && out.xtalk_q16 == 8);
        assert(ctx.profile.spads == 7 && !ctx.profile.aperture &&
               ctx.profile.offset_um == 500 && ctx.profile.xtalk_q16 == 1093);

        sensor.distance_mm = 97;
        assert(VL53L0X_Offset(&ctx, 100, &out) == 0);
        assert(out.spads == maps[i].count && out.aperture == maps[i].aperture);
        assert(out.offset_um == 3000 && !out.xtalk_q16);
        sensor.distance_mm = 560;
        assert(VL53L0X_XTalk(&ctx, 600, &out) == 0);
        assert(out.spads == maps[i].count && out.aperture == maps[i].aperture);
        assert(out.offset_um == 3000 && out.xtalk_q16 == 1093);
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &out) == 0);
        assert(!memcmp(expected, &sensor.regs[0][0xb0], sizeof expected));
        assert(word(0x28) == 12 && word(0x20) == (1093 >> 3));
    }
    puts("PASS: SPAD count, type and combined changes require a fresh offset and survive reboot");
}

static void test_restore_spads(void)
{
    VL53L0X_Context ctx;
    VL53L0X_Profile original = {7, 0, 0, 0};
    VL53L0X_Reading reading = {123, 456};
    VL53L0X_DEV dev = &ctx.dev;
    uint8_t before[6], aperture;
    uint32_t count;
    static const struct { uint32_t count; uint8_t aperture; } bad[] = {
        {0, 0}, {0, 1}, {1, 0}, {2, 1}, {13, 0}, {33, 1}, {UINT32_MAX, 0}, {7, 2}
    };

    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &original) == 0);
    unsigned io = sensor.reads + sensor.writes;
    memcpy(before, &sensor.regs[0][0xb0], sizeof before);
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        assert(VL53L0X_SetReferenceSpads(dev, bad[i].count, bad[i].aperture) ==
               VL53L0X_ERROR_INVALID_PARAMS);

    /* A sparse good map may not contain enough SPADs of the requested type.
     * Even with the reserved high bits set it has only 31 aperture SPADs. */
    dev->Data.SpadData.RefGoodSpadMap[5] = 0xf7;
    assert(VL53L0X_SetReferenceSpads(dev, 32, 1) == VL53L0X_ERROR_REF_SPAD_INIT);
    assert(VL53L0X_GetReferenceSpads(dev, &count, &aperture) == 0);
    assert(count == 7 && aperture == 0 && dev->Data.PalState == VL53L0X_STATE_IDLE);
    assert(sensor.reads + sensor.writes == io);
    assert(!memcmp(before, &sensor.regs[0][0xb0], sizeof before));
    assert(!memcmp(before, dev->Data.SpadData.RefSpadEnables, sizeof before));

    dev->Data.SpadData.RefGoodSpadMap[5] = 0xff;
    for (unsigned group = 0; group < 2; ++group) {
        for (unsigned n = 3; n <= (group ? 32U : 12U); ++n) {
            assert(VL53L0X_SetReferenceSpads(dev, n, group) == 0);
            assert(VL53L0X_GetReferenceSpads(dev, &count, &aperture) == 0);
            assert(count == n && aperture == group);
            for (unsigned i = 0; i < 48; ++i) {
                unsigned start = group ? 12 : 0;
                unsigned bit = (sensor.regs[0][0xb0 + i / 8] >> (i % 8)) & 1;
                assert(bit == (i >= start && i < start + n));
            }
        }
    }
    assert(VL53L0X_Sample(&ctx, &reading) == 0);

    /* Fault each programming transfer, then each byte of the verification
     * read. An untrusted map must not be re-cached by a getter. */
    for (unsigned fault = 1; fault <= 13; ++fault) {
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, &original) == 0);
        io = sensor.reads + sensor.writes;
        if (fault <= 7) {
            sensor.fail_at = io + fault;
            assert(VL53L0X_SetReferenceSpads(dev, 8, 0) == VL53L0X_ERROR_CONTROL_INTERFACE);
            assert(dev->io_error == I2C_WYF_NACK && sensor.reads + sensor.writes == io + fault);
        } else {
            sensor.corrupt_reg = 0xb0 + fault - 8;
            sensor.corrupt_value = 1;
            assert(VL53L0X_SetReferenceSpads(dev, 8, 0) == VL53L0X_ERROR_REF_SPAD_INIT);
            assert(sensor.regs[0][0xb0] == 0xff && sensor.reads + sensor.writes == io + 7);
            sensor.corrupt_reg = 0;
        }
        assert(dev->Data.PalState == VL53L0X_STATE_UNKNOWN);
        io = sensor.reads + sensor.writes;
        count = aperture = 99;
        int blocked = fault <= 7 ? VL53L0X_ERROR_CONTROL_INTERFACE : VL53L0X_ERROR_INVALID_COMMAND;
        assert(VL53L0X_GetReferenceSpads(dev, &count, &aperture) == blocked);
        assert(count == 99 && aperture == 99 && !dev->Data.DeviceSpecificParameters.RefSpadsInitialised);
        assert(VL53L0X_SetReferenceSpads(dev, 7, 0) == blocked);
        assert(VL53L0X_StartMeasurement(dev) == blocked);
        assert(VL53L0X_Sample(&ctx, &reading) ==
               (fault <= 7 ? I2C_WYF_NACK : VL53L0X_NOT_READY));
        assert(sensor.reads + sensor.writes == io);
    }
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &original) == 0);
    assert(VL53L0X_Sample(&ctx, &reading) == 0);
    puts("PASS: 40 manual SPAD maps, preflight, 7 I/O faults and 6 readback mismatches");
}

static void test_invalid_timing(void)
{
    VL53L0X_Context ctx;
    VL53L0X_Reading reading = {123, 456};
    static const uint8_t bad[][2] = {
        {0x50, 0x7f}, {0x50, 0xff}, {0x70, 0x7f}, {0x70, 0xff},
        {0x51, 0xff}, {0x71, 0xff}, {0x71, 0x20}, {0x71, 0x10},
        {0x51, 0x0f}
    };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        sensor_reset();
        sensor.corrupt_reg = bad[i][0];
        sensor.corrupt_value = bad[i][1];
        assert(VL53L0X_Open(&ctx, BASE, NULL) == VL53L0X_API_ERROR);
        assert(!ctx.ready && ctx.api_status == VL53L0X_ERROR_INVALID_PARAMS);
        assert(!sensor.vhv && !sensor.spad_samples && !sensor.starts);
    }
    assert(VL53L0X_decode_timeout(0xff01) == 0);
    assert(VL53L0X_decode_timeout(0x2001) == 0);
    assert(VL53L0X_decode_timeout(0x1f02) == 0);
    assert(VL53L0X_decode_timeout(0x1f01) == 0x80000001U);
    assert(VL53L0X_decode_timeout(0x00ff) == 256);
    assert(VL53L0X_calc_timeout_mclks(&ctx.dev, 100, 0) == 0);

    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    /* A rejected timeout must not become a success when the previous
     * value is restored. The nominal timing budget is 33 ms. */
    unsigned old_pre = word(0x51);
    assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE,
                                         50U << 16) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(word(0x51) == old_pre);
    assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_MSRC,
                                         0) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_SetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE,
                                         UINT32_MAX) == VL53L0X_ERROR_INVALID_PARAMS);
    FixPoint1616_t timeout = 9;
    sensor.regs[0][0x71] = sensor.regs[0][0x72] = 0; /* Final <= pre */
    assert(VL53L0X_GetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_FINAL_RANGE,
                                         &timeout) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(timeout == 9);
    sensor.corrupt_reg = 0x51;
    sensor.corrupt_value = 0xff;
    assert(VL53L0X_SetSequenceStepEnable(&ctx.dev, VL53L0X_SEQUENCESTEP_TCC,
                                        1) == VL53L0X_ERROR_INVALID_PARAMS);
    sensor.io_error = I2C_WYF_NACK;
    assert(VL53L0X_GetSequenceStepTimeout(&ctx.dev, VL53L0X_SEQUENCESTEP_PRE_RANGE,
                                         &timeout) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(ctx.dev.io_error == I2C_WYF_NACK && timeout == 9);

    /* Power-on sequence steps may already be enabled. Check a set of
     * valid pre-tuning values and reject corrupt timings before reconfiguration. */
    for (int fail = 0; fail <= 1; ++fail) {
        sensor_reset();
        sensor.regs[0][0x01] = 0xf8;
        sensor.regs[0][0x50] = 6;
        sensor.regs[0][0x52] = 150;
        sensor.regs[0][0x70] = 4;
        sensor.regs[0][0x71] = fail ? 0xff : 1;
        sensor.regs[0][0x72] = 254;
        int rc = VL53L0X_Open(&ctx, BASE, NULL);
        if (fail) {
            assert(rc == VL53L0X_API_ERROR && !ctx.ready && !sensor.nvm_reads);
            assert(ctx.api_status == VL53L0X_ERROR_INVALID_PARAMS);
        } else {
            assert(rc == 0 && ctx.ready);
        }
    }

    /* A timing error from the sigma estimator must reach the caller even
     * when all later register reads and limit checks would succeed. */
    for (int zero_period = 0; zero_period <= 1; ++zero_period) {
        sensor_reset();
        assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
        if (zero_period) {
            VL53L0X_SETDEVICESPECIFICPARAMETER(&ctx.dev, FinalRangeVcselPulsePeriod, 0);
        } else {
            VL53L0X_SETDEVICESPECIFICPARAMETER(&ctx.dev, PreRangeTimeoutMicroSecs, 80);
            VL53L0X_SETDEVICESPECIFICPARAMETER(&ctx.dev, FinalRangeTimeoutMicroSecs, 80);
        }
        assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_API_ERROR);
        assert(!ctx.ready && ctx.api_status == VL53L0X_ERROR_INVALID_PARAMS);
        assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    }
}

static void test_sigma(void)
{
    VL53L0X_Context ctx;
    VL53L0X_Profile saved = {7, 0, 0, 1093};
    VL53L0X_RangingMeasurementData_t fresh = {0}, reused = { .RangeStatus = 2 };
    sensor_reset();
    assert(VL53L0X_Open(&ctx, BASE, &saved) == 0);
    sensor.distance_mm = 500;
    sensor.signal = 32;
    sensor.ambient = 441;
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &fresh) == 0);
    uint32_t sigma = ctx.dev.Data.SigmaEstimate;
    assert(VL53L0X_PerformSingleRangingMeasurement(&ctx.dev, &reused) == 0);
    assert(sigma == ctx.dev.Data.SigmaEstimate && fresh.RangeStatus == 1);
    assert(reused.RangeStatus == fresh.RangeStatus);

    boot();
    sensor.signal = 32;
    u16 mm = 59;
    /* Q9.7 rates bracketing the old 32-bit MCPS-to-kcps overflow. */
    for (unsigned ambient = 8388; ambient <= 8390; ++ambient) {
        sensor.ambient = (uint16_t)ambient;
        assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
        assert(mm == 59 && VL53L0X_LastRangeStatus() == 1);
    }
    sensor.ambient = UINT16_MAX;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 59 && VL53L0X_LastRangeStatus() == 1);
}

static void test_recovery(void)
{
    VL53L0X_Context ctx;
    VL53L0X_Reading reading = {123, 456};
    sensor_reset();
    sensor.version = 0;
    assert(VL53L0X_Open(&ctx, BASE, NULL) == I2C_WYF_INCOMPATIBLE);
    assert(sensor.version_checks == 1 && !sensor.reads && !sensor.writes);
    assert(!sensor.recoveries && !ctx.ready);

    sensor_reset();
    sensor.probe_error = I2C_WYF_BUS_TIMEOUT;
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    assert(ctx.recovered && sensor.recoveries == 1);
    sensor.io_error = I2C_WYF_LINE_ERROR;
    assert(VL53L0X_Sample(&ctx, &reading) == I2C_WYF_LINE_ERROR);
    assert(sensor.recoveries == 1 && !ctx.ready);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);

    sensor_reset();
    sensor.io_error = I2C_WYF_LINE_ERROR;
    assert(VL53L0X_Init(BASE) == I2C_WYF_LINE_ERROR);
    assert(sensor.reads == 2 && !sensor.writes && sensor.recoveries == 1);

    sensor_reset();
    sensor.probe_error = I2C_WYF_LINE_ERROR;
    sensor.recover_error = I2C_WYF_BUS_TIMEOUT;
    assert(VL53L0X_Init(BASE) == I2C_WYF_BUS_TIMEOUT);
    assert(sensor.reads == 1 && !sensor.writes && sensor.recoveries == 1);
    assert(!strcmp(VL53L0X_LastStep(), "bus recovery"));

    sensor_reset();
    sensor.probe_error = I2C_WYF_POLL_TIMEOUT;
    assert(VL53L0X_Init(BASE) == I2C_WYF_POLL_TIMEOUT);
    assert(sensor.reads == 1 && !sensor.writes && !sensor.recoveries);
    sensor_reset();
    sensor.probe_error = I2C_WYF_NACK;
    assert(VL53L0X_Init(BASE) == I2C_WYF_NACK);
    assert(sensor.reads == 1 && !sensor.writes && !sensor.recoveries);
}

static u16 measure(VL53L0X_Context *ctx, SensorModel *s, u16 mm)
{
    VL53L0X_Reading reading;
    unsigned bursts = s->result_bursts;
    s->distance_mm = mm;
    assert(VL53L0X_Sample(ctx, &reading) == I2C_WYF_OK);
    assert(s->result_bursts == bursts + 1U && reading.raw_mm == mm);
    return reading.filtered_mm;
}

static void test_filters(void)
{
    VL53L0X_Context ctx;
    VL53L0X_FilterConfig cfg = { .mode = VL53L0X_FILTER_MEDIAN, .window = 3 };
    VL53L0X_Reading reading = {123, 456};
    sensor_reset();
    assert(VL53L0X_Open(NULL, BASE, NULL) == I2C_WYF_INVALID);
    assert(VL53L0X_Open(&ctx, BASE, NULL) == 0);
    assert(VL53L0X_SetFilter(&ctx, NULL) == I2C_WYF_INVALID);
    assert(VL53L0X_Sample(&ctx, NULL) == I2C_WYF_INVALID);
    assert(measure(&ctx, &sensor, 301) == 301);
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(measure(&ctx, &sensor, 100) == 100);
    assert(measure(&ctx, &sensor, 101) == 101);
    sensor.invalid = 1;
    assert(VL53L0X_Sample(&ctx, &reading) == VL53L0X_INVALID_RANGE);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(ctx.history.count == 2);
    sensor.invalid = 0;
    cfg.window = 2;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == I2C_WYF_INVALID);
    assert(measure(&ctx, &sensor, 1200) == 101); /* History preserved. */
    assert(measure(&ctx, &sensor, 105) == 105);

    cfg.mode = VL53L0X_FILTER_MEAN;
    cfg.window = VL53L0X_MAX_WINDOW + 1;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == I2C_WYF_INVALID);
    cfg.window = 2;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(measure(&ctx, &sensor, 50) == 50);
    assert(measure(&ctx, &sensor, 100) == 75);
    assert(measure(&ctx, &sensor, 200) == 150);

    cfg.mode = VL53L0X_FILTER_EMA;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == I2C_WYF_INVALID);
    cfg.alpha_permille = 250;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(measure(&ctx, &sensor, 200) == 200);
    assert(measure(&ctx, &sensor, 100) == 175);
    assert(measure(&ctx, &sensor, 100) == 156);

    cfg.mode = VL53L0X_FILTER_KALMAN;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == I2C_WYF_INVALID);
    cfg.process_mm2 = cfg.noise_mm2 = 4;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(measure(&ctx, &sensor, 100) == 100);
    assert(measure(&ctx, &sensor, 400) == 300); /* K = 2/3 */
    assert(measure(&ctx, &sensor, 100) == 175); /* K = 5/8 */
    cfg.process_mm2 = cfg.noise_mm2 = UINT16_MAX;
    assert(VL53L0X_SetFilter(&ctx, &cfg) == 0);
    assert(measure(&ctx, &sensor, 100) == 100);
    assert(measure(&ctx, &sensor, 400) == 300);

    VL53L0X_Profile saved;
    sensor.distance_mm = 98;
    assert(VL53L0X_Offset(&ctx, 100, &saved) == 0);
    assert(saved.offset_um == 2000 && ctx.history.count == 0);
    assert(measure(&ctx, &sensor, 500) == 500);
}

static void invalid_sample(VL53L0X_Context *ctx, int interrupt)
{
    VL53L0X_Reading reading = {123, 456};
    sensor.invalid = !interrupt;
    sensor.range_error = interrupt;
    assert(VL53L0X_Sample(ctx, &reading) == VL53L0X_INVALID_RANGE);
    assert(ctx->ready && ctx->range_status == (interrupt ? -1 : 2));
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(sensor.regs[0][0x13] == 0);
    sensor.invalid = sensor.range_error = 0;
}

static void test_filter_recovery(void)
{
    static const VL53L0X_FilterConfig filters[] = {
        { .mode = VL53L0X_FILTER_OFF },
        { .mode = VL53L0X_FILTER_MEDIAN, .window = 5 },
        { .mode = VL53L0X_FILTER_MEAN, .window = 5 },
        { .mode = VL53L0X_FILTER_EMA, .alpha_permille = 250 },
        { .mode = VL53L0X_FILTER_KALMAN, .process_mm2 = 4, .noise_mm2 = 25 }
    };
    VL53L0X_Context a, b;
    sensor_reset();
    assert(VL53L0X_Open(&a, BASE, NULL) == 0);
    assert(VL53L0X_Open(&b, SENSOR_B_BASE, NULL) == 0);
    assert(VL53L0X_SetFilter(&b, &filters[1]) == 0);
    for (unsigned j = 0; j < 5; ++j)
        assert(measure(&b, &sensor_b, 600) == 600);
    for (unsigned i = 0; i < sizeof filters / sizeof filters[0]; ++i) {
        assert(VL53L0X_SetFilter(&a, &filters[i]) == 0);
        for (unsigned j = 0; j < 5; ++j)
            assert(measure(&a, &sensor, 100) == 100);
        unsigned count = a.history.count;
        for (unsigned j = 0; j < 4; ++j)
            invalid_sample(&a, j & 1);
        assert(a.history.count == count && a.history.consecutive_invalid == 4);
        u16 filtered = measure(&a, &sensor, 200);
        assert(filters[i].mode == VL53L0X_FILTER_OFF ? filtered == 200 : filtered < 200);
        assert(!a.history.consecutive_invalid);

        /* The two kinds of invalid sample share the same streak. */
        for (unsigned j = 0; j < 4; ++j)
            invalid_sample(&a, !(j & 1));
        assert(a.history.count == count);
        invalid_sample(&a, i & 1);
        assert(!a.history.count && !a.history.estimate_q16 && !a.history.variance_q16);
        assert(measure(&a, &sensor, 900) == 900);
        assert(a.filter.mode == filters[i].mode);
        assert(b.history.count == 5 && !b.history.consecutive_invalid);
    }
    assert(measure(&b, &sensor_b, 1000) == 600);
}

static void test_two_buses(void)
{
    VL53L0X_Context a, b;
    VL53L0X_Profile saved = {7, 0, 1000, 0};
    VL53L0X_FilterConfig cfg = { .mode = VL53L0X_FILTER_MEAN, .window = 3 };
    VL53L0X_Reading reading = {123, 456};
    sensor_reset();
    assert(VL53L0X_Open(&a, BASE, NULL) == 0);
    assert(VL53L0X_Open(&b, SENSOR_B_BASE, &saved) == 0);
    assert(sensor.spad_samples && !sensor_b.spad_samples);
    assert(VL53L0X_SetFilter(&a, &cfg) == 0);
    assert(VL53L0X_SetFilter(&b, &cfg) == 0);
    assert(measure(&a, &sensor, 100) == 100);
    assert(measure(&b, &sensor_b, 600) == 600);
    assert(measure(&a, &sensor, 200) == 150);
    assert(measure(&b, &sensor_b, 900) == 750);

    sensor.fail_low_byte = 1;
    assert(VL53L0X_Sample(&a, &reading) == I2C_WYF_NACK);
    assert(reading.raw_mm == 123 && reading.filtered_mm == 456);
    assert(!a.ready && b.ready && a.history.count == 2);
    assert(VL53L0X_Sample(&a, &reading) == VL53L0X_NOT_READY);
    assert(VL53L0X_Refresh(&b) == 0);
    assert(measure(&b, &sensor_b, 300) == 600);
    sensor_b.distance_mm = 560;
    assert(VL53L0X_XTalk(&b, 600, &saved) == 0);
    assert(saved.xtalk_q16 == 1093 && b.history.count == 0);
}

/* Cover every burst in a complete boot to calibrated measurement sequence.
 * The failing request must be the last one issued, including late failures
 * after enough samples would already have been available for calibration. */
static int run_chain(unsigned fail_at)
{
    VL53L0X_Profile saved = {0};
    u16 mm = 42;
    sensor_reset();
    sensor.fail_at = fail_at;
    int rc = VL53L0X_Init(BASE);
    if (!rc)
        rc = VL53L0X_RefreshReference(BASE);
    if (!rc) {
        sensor.distance_mm = 97;
        rc = VL53L0X_CalibrateOffset(BASE, 100, &saved);
        if (rc)
            assert(saved.spads == 0);
    }
    if (!rc) {
        sensor.distance_mm = 560;
        rc = VL53L0X_CalibrateXTalk(BASE, 600, &saved);
        if (rc)
            assert(saved.xtalk_q16 == 0 && saved.offset_um == 3000);
    }
    if (!rc) {
        rc = VL53L0X_ReadSingle(BASE, &mm);
        if (rc)
            assert(mm == 42);
    }
    return rc;
}

static void test_each_nack(void)
{
    assert(run_chain(0) == 0);
    unsigned total = sensor.reads + sensor.writes;
    for (unsigned i = 1; i <= total; ++i) {
        assert(run_chain(i) == I2C_WYF_NACK);
        assert(sensor.reads + sensor.writes == i && !sensor.recoveries);
    }
    printf("PASS: %u injected transaction failures through calibration and ranging\n", total);
}

int main(void)
{
    test_ranging();
    test_factory_calibration();
    test_offset_precision();
    test_xtalk_precision();
    test_xtalk_limits();
    test_software_xtalk();
    test_xtalk_gain_switch();
    test_xtalk_register();
    test_xtalk_parameter_restore();
    test_xtalk_snapshot();
    test_applied_xtalk_rate();
    test_intermeasurement_period();
    test_budget_snapshot();
    test_quantized_sequence();
    test_inactive_steps();
    test_final_reactivation();
    test_invalid_batch();
    test_init_errors();
    test_calibration_quality();
    test_reference_and_poll_limits();
    test_spad_map();
    test_restore_spads();
    test_spad_profiles();
    test_invalid_timing();
    test_sigma();
    test_recovery();
    test_filters();
    test_filter_recovery();
    test_two_buses();
    test_each_nack();
    puts("PASS: ST reference, offset and crosstalk calibration, sigma, recovery, filters and dual buses");
    return 0;
}
