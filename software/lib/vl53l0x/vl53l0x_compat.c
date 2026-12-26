#include "vl53l0x.h"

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
