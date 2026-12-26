#include "vl53l0x.h"
#include "vl53l0x_api.h"
#include "sleep.h"
#include <string.h>

/* The original board interface has one sensor. ST stores the stop variable,
 * timing parameters, limit checks and SPAD map in this persistent context. */
static VL53L0X_Dev_t dev;
static VL53L0X_Profile profile;
static int ready, has_offset;
static const char *step = "reset";
static int api_status, range_status = -1;

const char *VL53L0X_LastStep(void) { return step; }
int VL53L0X_LastApiStatus(void) { return api_status; }
int VL53L0X_LastRangeStatus(void) { return range_status; }

static int failed(int rc)
{
    /* A failed access can leave the device on a private register page. */
    ready = 0;
    return rc;
}

static int check(const char *operation, VL53L0X_Error status)
{
    step = operation;
    api_status = status;
    if (dev.io_error)
        return failed(dev.io_error);
    switch (status) {
    case VL53L0X_ERROR_NONE: return I2C_WYF_OK;
    case VL53L0X_ERROR_TIME_OUT: return failed(VL53L0X_TIMEOUT);
    case VL53L0X_ERROR_INTERRUPT_NOT_CLEARED: return failed(VL53L0X_IRQ_STUCK);
    case VL53L0X_ERROR_REF_SPAD_INIT:
    case VL53L0X_ERROR_RANGE_ERROR: return failed(VL53L0X_CAL_FAILED);
    default: return failed(VL53L0X_API_ERROR);
    }
}

/* Stop immediately. In particular, never proceed from failed calibration
 * to a normal measurement with partially programmed settings. */
#define CALL(label, expression) do {                        \
    int result_ = check((label), (expression));             \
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

static int configure_ranging(void)
{
    CALL("single mode", VL53L0X_SetDeviceMode(&dev, VL53L0X_DEVICEMODE_SINGLE_RANGING));
    CALL("millimeters", VL53L0X_SetRangeFractionEnable(&dev, 0));
    CALL("sigma check", VL53L0X_SetLimitCheckEnable(&dev,
         VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, 1));
    CALL("signal check", VL53L0X_SetLimitCheckEnable(&dev,
         VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE, 1));
    CALL("sigma limit", VL53L0X_SetLimitCheckValue(&dev,
         VL53L0X_CHECKENABLE_SIGMA_FINAL_RANGE, 18U << 16));
    CALL("signal limit", VL53L0X_SetLimitCheckValue(&dev,
         VL53L0X_CHECKENABLE_SIGNAL_RATE_FINAL_RANGE, 1U << 14)); /* 0.25 MCPS */
    CALL("33 ms budget", VL53L0X_SetMeasurementTimingBudgetMicroSeconds(&dev, 33000U));
    CALL("clear interrupt", VL53L0X_ClearInterruptMask(&dev, 0));
    ready = 1;
    return I2C_WYF_OK;
}

static int reference(void)
{
    uint8_t vhv, phase;
    CALL("VHV/phase", VL53L0X_PerformRefCalibration(&dev, &vhv, &phase));
    return I2C_WYF_OK;
}

int VL53L0X_InitWithProfile(UINTPTR base, const VL53L0X_Profile *saved)
{
    uint8_t id;
    int rc;
    ready = has_offset = api_status = 0;
    range_status = -1;
    step = "profile";
    if (saved && !valid_profile(saved))
        return VL53L0X_BAD_PROFILE;

    memset(&dev, 0, sizeof dev);
    memset(&profile, 0, sizeof profile);
    dev.base = base;
    usleep(5000U); /* XSHUT must already be high. */
    CALL("model ID", VL53L0X_RdByte(&dev, VL53L0X_REG_IDENTIFICATION_MODEL_ID, &id));
    if (id != 0xEEU)
        return VL53L0X_BAD_ID;
    CALL("DataInit", VL53L0X_DataInit(&dev));
    CALL("StaticInit", VL53L0X_StaticInit(&dev));

    if (saved) {
        profile = *saved;
        CALL("restore SPAD", VL53L0X_SetReferenceSpads(&dev, profile.spads, profile.aperture));
    } else {
        CALL("SPAD management", VL53L0X_PerformRefSpadManagement(&dev,
             &profile.spads, &profile.aperture));
        if (!valid_spads(&profile))
            return VL53L0X_CAL_FAILED;
    }
    rc = reference();
    if (rc != I2C_WYF_OK)
        return rc;
    CALL("disable xtalk", VL53L0X_SetXTalkCompensationEnable(&dev, 0));
    if (saved) {
        CALL("restore offset", VL53L0X_SetOffsetCalibrationDataMicroMeter(&dev,
             profile.offset_um));
        has_offset = 1;
        if (profile.xtalk_q16) {
            CALL("restore xtalk", VL53L0X_SetXTalkCompensationRateMegaCps(&dev,
                 profile.xtalk_q16));
            CALL("enable xtalk", VL53L0X_SetXTalkCompensationEnable(&dev, 1));
        }
    }
    return configure_ranging();
}

int VL53L0X_Init(UINTPTR base)
{
    return VL53L0X_InitWithProfile(base, NULL);
}

int VL53L0X_RefreshReference(UINTPTR base)
{
    if (!ready || dev.base != base)
        return VL53L0X_NOT_READY;
    return reference();
}

int VL53L0X_ReadSingle(UINTPTR base, u16 *mm)
{
    VL53L0X_RangingMeasurementData_t result = {0};
    VL53L0X_Error status;
    if (!mm)
        return I2C_WYF_INVALID;
    if (!ready || dev.base != base)
        return VL53L0X_NOT_READY;
    range_status = -1;
    status = VL53L0X_PerformSingleRangingMeasurement(&dev, &result);
    if (status == VL53L0X_ERROR_RANGE_ERROR && !dev.io_error) {
        /* ST returns early on an error interrupt, before clearing it. */
        CALL("clear range error", VL53L0X_ClearInterruptMask(&dev, 0));
        step = "range interrupt";
        api_status = status;
        return VL53L0X_INVALID_RANGE;
    }
    CALL("single range", status);
    range_status = result.RangeStatus;
    if (range_status != 0)
        return VL53L0X_INVALID_RANGE;
    *mm = result.RangeMilliMeter;
    return I2C_WYF_OK;
}

static int calibrate(UINTPTR base, u16 mm, VL53L0X_Profile *out, int xtalk)
{
    VL53L0X_Profile next = profile;
    int rc;
    if (!out || !mm || mm > 2000U)
        return I2C_WYF_INVALID;
    if (!ready || base != dev.base || (xtalk && !has_offset))
        return VL53L0X_NOT_READY;

    /* Replacing an offset always invalidates a previous crosstalk result. */
    CALL("disable xtalk", VL53L0X_SetXTalkCompensationEnable(&dev, 0));
    next.xtalk_q16 = 0;
    if (xtalk) {
        CALL("xtalk target", VL53L0X_PerformXTalkCalibration(&dev,
             (FixPoint1616_t)mm << 16, &next.xtalk_q16));
        if (!next.xtalk_q16)
            return failed(VL53L0X_CAL_FAILED);
    } else {
        CALL("offset target", VL53L0X_PerformOffsetCalibration(&dev,
             (FixPoint1616_t)mm << 16, &next.offset_um));
    }
    if (!valid_profile(&next))
        return failed(VL53L0X_CAL_FAILED);
    rc = configure_ranging();
    if (rc != I2C_WYF_OK)
        return rc;
    has_offset = 1;
    profile = next;
    *out = next;
    return I2C_WYF_OK;
}

int VL53L0X_CalibrateOffset(UINTPTR base, u16 target_mm, VL53L0X_Profile *out)
{
    return calibrate(base, target_mm, out, 0);
}

int VL53L0X_CalibrateXTalk(UINTPTR base, u16 target_mm, VL53L0X_Profile *out)
{
    return calibrate(base, target_mm, out, 1);
}
