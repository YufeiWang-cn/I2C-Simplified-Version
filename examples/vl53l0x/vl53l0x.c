#include "vl53l0x.h"
#include "vl53l0x_api.h"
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
    memset(&ctx->history, 0, sizeof ctx->history);
    ctx->ready = 1;
    return I2C_WYF_OK;
}

static int reference(VL53L0X_Context *ctx)
{
    uint8_t vhv, phase;
    CALL("VHV/phase", VL53L0X_PerformRefCalibration(&ctx->dev, &vhv, &phase));
    return I2C_WYF_OK;
}

int VL53L0X_Open(VL53L0X_Context *ctx, UINTPTR base, const VL53L0X_Profile *saved)
{
    uint8_t id;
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
    return reference(ctx);
}

int VL53L0X_SetFilter(VL53L0X_Context *ctx, const VL53L0X_FilterConfig *config)
{
    if (!ctx || !config)
        return I2C_WYF_INVALID;
    if (!ctx->ready)
        return VL53L0X_NOT_READY;
    switch (config->mode) {
    case VL53L0X_FILTER_OFF:
        break;
    case VL53L0X_FILTER_MEDIAN:
    case VL53L0X_FILTER_MEAN:
        if (!config->window || config->window > VL53L0X_MAX_WINDOW ||
            (config->mode == VL53L0X_FILTER_MEDIAN && !(config->window & 1U)))
            return I2C_WYF_INVALID;
        break;
    case VL53L0X_FILTER_EMA:
        if (!config->alpha_permille || config->alpha_permille > 1000U)
            return I2C_WYF_INVALID;
        break;
    case VL53L0X_FILTER_KALMAN:
        if (!config->process_mm2 || !config->noise_mm2)
            return I2C_WYF_INVALID;
        break;
    default:
        return I2C_WYF_INVALID;
    }
    ctx->filter = *config;
    memset(&ctx->history, 0, sizeof ctx->history);
    return I2C_WYF_OK;
}

/* Warm up with only the valid observations received so far. The two
 * central samples of an even-sized partial window are averaged. */
static u16 window_filter(VL53L0X_Context *ctx, u16 mm)
{
    uint16_t sorted[VL53L0X_MAX_WINDOW];
    unsigned size = ctx->filter.window;
    ctx->history.window[ctx->history.next] = mm;
    ctx->history.next = (ctx->history.next + 1U) % size;
    if (ctx->history.count < size)
        ++ctx->history.count;
    unsigned n = ctx->history.count;
    if (ctx->filter.mode == VL53L0X_FILTER_MEAN) {
        uint32_t sum = 0;
        for (unsigned i = 0; i < n; ++i)
            sum += ctx->history.window[i];
        return (u16)((sum + n / 2U) / n);
    }
    for (unsigned i = 0; i < n; ++i) {
        u16 value = ctx->history.window[i];
        unsigned j = i;
        while (j > 0 && sorted[j - 1] > value) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = value;
    }
    return (u16)((sorted[(n - 1U) / 2U] + sorted[n / 2U] + 1U) / 2U);
}

/* Both recursive filters store the estimate in Q16.16 mm, preserving
 * small changes even when successive integer outputs look identical. */
static u16 filter_distance(VL53L0X_Context *ctx, u16 mm)
{
    const VL53L0X_FilterConfig *cfg = &ctx->filter;
    if (cfg->mode == VL53L0X_FILTER_OFF)
        return mm;
    if (cfg->mode == VL53L0X_FILTER_MEDIAN || cfg->mode == VL53L0X_FILTER_MEAN)
        return window_filter(ctx, mm);

    uint32_t measurement = (uint32_t)mm << 16;
    if (!ctx->history.count) {
        ctx->history.count = 1;
        ctx->history.estimate_q16 = measurement;
        ctx->history.variance_q16 = (uint32_t)cfg->noise_mm2 << 16;
        return mm;
    }

    uint64_t weight = cfg->alpha_permille, scale = 1000U;
    if (cfg->mode == VL53L0X_FILTER_KALMAN) {
        /* Scalar random walk with H = 1. K = (P+Q)/(P+Q+R), P' = K*R. */
        scale = 65536U;
        uint64_t predicted = ctx->history.variance_q16 + scale * cfg->process_mm2;
        uint64_t total = predicted + scale * cfg->noise_mm2;
        weight = (predicted * scale + total / 2U) / total;
        ctx->history.variance_q16 = (uint32_t)(weight * cfg->noise_mm2);
    }
    uint64_t sum = weight * measurement + (scale - weight) * ctx->history.estimate_q16;
    ctx->history.estimate_q16 = (uint32_t)((sum + scale / 2U) / scale);
    return (u16)((ctx->history.estimate_q16 + 0x8000U) >> 16);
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
    if (status == VL53L0X_ERROR_RANGE_ERROR && !ctx->dev.io_error) {
        /* ST returns early on an error interrupt, before clearing it. */
        CALL("clear range error", VL53L0X_ClearInterruptMask(&ctx->dev, 0));
        ctx->step = "range interrupt";
        ctx->api_status = status;
        return VL53L0X_INVALID_RANGE;
    }
    CALL("single range", status);
    ctx->range_status = result.RangeStatus;
    if (ctx->range_status != 0)
        return VL53L0X_INVALID_RANGE;
    out->raw_mm = result.RangeMilliMeter;
    out->filtered_mm = filter_distance(ctx, result.RangeMilliMeter);
    return I2C_WYF_OK;
}

static int calibrate(VL53L0X_Context *ctx, u16 mm, VL53L0X_Profile *out, int xtalk)
{
    int rc;
    if (!ctx || !out || !mm || mm > 2000U)
        return I2C_WYF_INVALID;
    if (!ctx->ready || (xtalk && !ctx->has_offset))
        return VL53L0X_NOT_READY;

    VL53L0X_Profile next = ctx->profile;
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

/* Single-sensor compatibility API. */
static VL53L0X_Context primary = { .step = "reset", .range_status = -1 };

const char *VL53L0X_LastStep(void) { return primary.step; }
int VL53L0X_LastApiStatus(void) { return primary.api_status; }
int VL53L0X_LastRangeStatus(void) { return primary.range_status; }

int VL53L0X_InitWithProfile(UINTPTR base, const VL53L0X_Profile *saved)
{
    return VL53L0X_Open(&primary, base, saved);
}

int VL53L0X_Init(UINTPTR base)
{
    return VL53L0X_Open(&primary, base, NULL);
}

int VL53L0X_RefreshReference(UINTPTR base)
{
    if (primary.dev.base != base)
        return VL53L0X_NOT_READY;
    return VL53L0X_Refresh(&primary);
}

int VL53L0X_ReadSingle(UINTPTR base, u16 *mm)
{
    VL53L0X_Reading reading;
    if (!mm)
        return I2C_WYF_INVALID;
    if (primary.dev.base != base)
        return VL53L0X_NOT_READY;
    int rc = VL53L0X_Sample(&primary, &reading);
    if (rc == I2C_WYF_OK)
        *mm = reading.raw_mm;
    return rc;
}

int VL53L0X_CalibrateOffset(UINTPTR base, u16 target_mm, VL53L0X_Profile *out)
{
    if (primary.dev.base != base)
        return VL53L0X_NOT_READY;
    return VL53L0X_Offset(&primary, target_mm, out);
}

int VL53L0X_CalibrateXTalk(UINTPTR base, u16 target_mm, VL53L0X_Profile *out)
{
    if (primary.dev.base != base)
        return VL53L0X_NOT_READY;
    return VL53L0X_XTalk(&primary, target_mm, out);
}
