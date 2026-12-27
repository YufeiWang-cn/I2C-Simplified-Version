#include "vl53l0x.h"
#include "vl53l0x_api.h"
#include "vl53l0x_filter.h"
#include "sleep.h"
#include <string.h>

static int failed(VL53L0X_Context *ctx, int rc)
{
    /* A failed access can leave the device on a private register page. */
    ctx->ready = 0;
    return rc;
}

static int check(VL53L0X_Context *ctx, const char *operation, VL53L0X_Error status)
{
    ctx->step = operation;
    ctx->api_status = status;
    if (ctx->dev.io_error)
        return failed(ctx, ctx->dev.io_error);
    switch (status) {
    case VL53L0X_ERROR_NONE: return I2C_WYF_OK;
    case VL53L0X_ERROR_TIME_OUT: return failed(ctx, VL53L0X_TIMEOUT);
    case VL53L0X_ERROR_INTERRUPT_NOT_CLEARED: return failed(ctx, VL53L0X_IRQ_STUCK);
    case VL53L0X_ERROR_REF_SPAD_INIT:
    case VL53L0X_ERROR_RANGE_ERROR: return failed(ctx, VL53L0X_CAL_FAILED);
    default: return failed(ctx, VL53L0X_API_ERROR);
    }
}

/* Stop immediately. In particular, never proceed from failed calibration
 * to a normal measurement with partially programmed settings. */
#define CALL(label, expression) do {                        \
    int result_ = check(ctx, (label), (expression));        \
    if (result_ != I2C_WYF_OK) return result_;              \
} while (0)

static int valid_spads(const VL53L0X_Profile *p)
{
    return p->aperture <= 1 && p->spads >= 3 &&
           p->spads <= (p->aperture ? 32U : 12U);
}

static int valid_profile(const VL53L0X_Profile *p)
{
    /* ST uses a signed 10.2 mm offset and a 3.13 MCPS rate on the device. */
    return valid_spads(p) && p->offset_um >= -512000 && p->offset_um <= 511000 &&
           p->offset_um % 250 == 0 && p->xtalk_q16 < (8U << 16) &&
           (!p->xtalk_q16 || p->xtalk_q16 >= 8U);
}

static int configure_ranging(VL53L0X_Context *ctx)
{
    CALL("single mode", VL53L0X_SetDeviceMode(&ctx->dev, VL53L0X_DEVICEMODE_SINGLE_RANGING));
    CALL("millimeters", VL53L0X_SetRangeFractionEnable(&ctx->dev, 0));
    CALL("sigma check", VL53L0X_SetLimitCheckEnable(&ctx->dev,
         VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, 1));
    CALL("signal check", VL53L0X_SetLimitCheckEnable(&ctx->dev,
         VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE, 1));
    CALL("sigma limit", VL53L0X_SetLimitCheckValue(&ctx->dev,
         VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, 18U << 16));
    CALL("signal limit", VL53L0X_SetLimitCheckValue(&ctx->dev,
         VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE, 1U << 14)); /* 0.25 MCPS */
    CALL("33 ms budget", VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&ctx->dev, 33000U));
    CALL("clear interrupt", VL53L0X_ClearInterruptMask(&ctx->dev, 0));
    wyf_vl53l0x_filter_reset(ctx);
    ctx->ready = 1;
    return I2C_WYF_OK;
}

static int reference(VL53L0X_Context *ctx)
{
    uint8_t vhv, phase;
    CALL("VHV/phase", VL53L0X_PerformRefCalibration(&ctx->dev, &vhv, &phase));
    return I2C_WYF_OK;
}

static int probe(VL53L0X_Context *ctx)
{
    uint8_t id;
    UINTPTR base = ctx->dev.base;
    int rc;
    ctx->step = "IP version";
    rc = I2C_WYF_CheckVersion(base);
    if (rc != I2C_WYF_OK)
        return rc;
    usleep(5000U); /* XSHUT must already be high. */
    VL53L0X_Error status = VL53L0X_RdByte(&ctx->dev, VL53L0X_REG_IDENTIFICATION_MODEL_ID, &id);
    if (ctx->dev.io_error == I2C_WYF_BUS_TIMEOUT || ctx->dev.io_error == I2C_WYF_LINE_ERROR) {
        /* Only retry the initial read-only probe, once, on a dedicated bus.
         * A software timeout could still have a command in flight. */
        ctx->step = "bus recovery";
        rc = I2C_WYF_Recover(base, VL53L0X_BUS_POLLS);
        if (rc != I2C_WYF_OK)
            return rc;
        ctx->recovered = 1;
        ctx->dev.io_error = I2C_WYF_OK;
        status = VL53L0X_RdByte(&ctx->dev, VL53L0X_REG_IDENTIFICATION_MODEL_ID, &id);
    }
    CALL("model ID", status);
    if (id != 0xEEU)
        return VL53L0X_BAD_ID;
    return I2C_WYF_OK;
}

int VL53L0X_Open(VL53L0X_Context *ctx, UINTPTR base, const VL53L0X_Profile *saved)
{
    int rc;
    if (!ctx)
        return I2C_WYF_INVALID;
    /* Copy first in case the caller passed &ctx->profile. */
    VL53L0X_Profile restored = {0};
    if (saved)
        restored = *saved;
    memset(ctx, 0, sizeof *ctx);
    ctx->range_status = -1;
    ctx->step = "profile";
    if (saved && !valid_profile(&restored))
        return VL53L0X_BAD_PROFILE;

    ctx->dev.base = base;
    rc = probe(ctx);
    if (rc != I2C_WYF_OK)
        return rc;
    CALL("DataInit", VL53L0X_DataInit(&ctx->dev));
    CALL("StaticInit", VL53L0X_StaticInit(&ctx->dev));

    if (saved) {
        ctx->profile = restored;
        CALL("restore SPAD", VL53L0X_SetReferenceSpads(&ctx->dev,
             ctx->profile.spads, ctx->profile.aperture));
    } else {
        CALL("SPAD management", VL53L0X_PerformRefSpadManagement(&ctx->dev,
             &ctx->profile.spads, &ctx->profile.aperture));
        if (!valid_spads(&ctx->profile))
            return VL53L0X_CAL_FAILED;
    }
    rc = reference(ctx);
    if (rc != I2C_WYF_OK)
        return rc;
    CALL("disable xtalk", VL53L0X_SetXTalkCompensationEnable(&ctx->dev, 0));
    if (saved) {
        CALL("restore offset", VL53L0X_SetOffsetCalibrationDataMicroMeter(&ctx->dev,
             ctx->profile.offset_um));
        ctx->has_offset = 1;
        if (ctx->profile.xtalk_q16) {
            CALL("restore xtalk", VL53L0X_SetXTalkCompensationRateMegaCps(&ctx->dev,
                 ctx->profile.xtalk_q16));
            CALL("enable xtalk", VL53L0X_SetXTalkCompensationEnable(&ctx->dev, 1));
        }
    }
    return configure_ranging(ctx);
}

int VL53L0X_Refresh(VL53L0X_Context *ctx)
{
    if (!ctx)
        return I2C_WYF_INVALID;
    if (!ctx->ready)
        return VL53L0X_NOT_READY;
    if (!ctx->dev.io_error && ctx->dev.Data.PalState != VL53L0X_STATE_IDLE &&
        ctx->dev.Data.PalState != VL53L0X_STATE_ERROR)
        return VL53L0X_NOT_READY;
    return reference(ctx);
}

static int invalid_range(VL53L0X_Context *ctx)
{
    /* A short gap should not discard a good estimate. After a longer
     * dropout, the next reading may belong to a different target. */
    if (++ctx->history.consecutive_invalid >= VL53L0X_FILTER_RESET_AFTER_INVALID)
        wyf_vl53l0x_filter_reset(ctx);
    return VL53L0X_INVALID_RANGE;
}

int VL53L0X_Sample(VL53L0X_Context *ctx, VL53L0X_Reading *out)
{
    VL53L0X_RangingMeasurementData_t result = {0};
    VL53L0X_Error status;
    if (!ctx || !out)
        return I2C_WYF_INVALID;
    if (!ctx->ready)
        return VL53L0X_NOT_READY;
    ctx->range_status = -1;
    status = VL53L0X_PerformSingleRangingMeasurement(&ctx->dev, &result);
    if (status == VL53L0X_ERROR_INVALID_COMMAND && !ctx->dev.io_error) {
        /* Re-enabling the final step or recalibrating can restore readiness. */
        ctx->step = "ranging disabled";
        ctx->api_status = status;
        return VL53L0X_NOT_READY;
    }
    if (status == VL53L0X_ERROR_RANGE_ERROR && !ctx->dev.io_error) {
        /* ST returns early on an error interrupt, before clearing it. */
        CALL("clear range error", VL53L0X_ClearInterruptMask(&ctx->dev, 0));
        ctx->step = "range interrupt";
        ctx->api_status = status;
        return invalid_range(ctx);
    }
    CALL("single range", status);
    ctx->range_status = result.RangeStatus;
    if (ctx->range_status != 0)
        return invalid_range(ctx);
    ctx->history.consecutive_invalid = 0;
    out->raw_mm = result.RangeMilliMeter;
    out->filtered_mm = wyf_vl53l0x_filter_update(ctx, result.RangeMilliMeter);
    return I2C_WYF_OK;
}

static int calibrate(VL53L0X_Context *ctx, u16 mm, VL53L0X_Profile *out, int xtalk)
{
    int rc;
    if (!ctx || !out || !mm || mm > 2000U)
        return I2C_WYF_INVALID;
    if (!ctx->ready || (xtalk && !ctx->has_offset))
        return VL53L0X_NOT_READY;
    /* Avoid disabling the saved compensation when target measurements
     * cannot start. A latched transport error still takes precedence. */
    if (!ctx->dev.io_error && (ctx->dev.Data.PalState != VL53L0X_STATE_IDLE ||
        !(ctx->dev.Data.SequenceConfig & 0x80) ||
        !ctx->dev.Data.DeviceSpecificParameters.FinalRangeTimeoutMicroSecs))
        return VL53L0X_NOT_READY;

    /* A direct SetReferenceSpads or SPAD search can change the active map
     * independently of the last exported profile. Never pair that map with
     * an offset measured on a different group or count. */
    VL53L0X_Profile next = ctx->profile;
    CALL("SPAD management", VL53L0X_GetReferenceSpads(&ctx->dev,
         &next.spads, &next.aperture));
    if (!valid_spads(&next))
        return failed(ctx, VL53L0X_CAL_FAILED);
    if (xtalk && (next.spads != ctx->profile.spads ||
                  next.aperture != ctx->profile.aperture))
        return VL53L0X_NOT_READY;

    /* Replacing an offset always invalidates a previous crosstalk result. */
    CALL("disable xtalk", VL53L0X_SetXTalkCompensationEnable(&ctx->dev, 0));
    next.xtalk_q16 = 0;
    if (xtalk) {
        CALL("xtalk target", VL53L0X_PerformXTalkCalibration(&ctx->dev,
             (FixPoint1616_t)mm << 16, &next.xtalk_q16));
        if (!next.xtalk_q16)
            return failed(ctx, VL53L0X_CAL_FAILED);
    } else {
        CALL("offset target", VL53L0X_PerformOffsetCalibration(&ctx->dev,
             (FixPoint1616_t)mm << 16, &next.offset_um));
    }
    if (!valid_profile(&next))
        return failed(ctx, VL53L0X_CAL_FAILED);
    rc = configure_ranging(ctx);
    if (rc != I2C_WYF_OK)
        return rc;
    ctx->has_offset = 1;
    ctx->profile = next;
    *out = next;
    return I2C_WYF_OK;
}

int VL53L0X_Offset(VL53L0X_Context *ctx, u16 target_mm, VL53L0X_Profile *out)
{
    return calibrate(ctx, target_mm, out, 0);
}

int VL53L0X_XTalk(VL53L0X_Context *ctx, u16 target_mm, VL53L0X_Profile *out)
{
    return calibrate(ctx, target_mm, out, 1);
}
