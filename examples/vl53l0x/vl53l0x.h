#ifndef WYF_VL53L0X_H
#define WYF_VL53L0X_H

#include <stdint.h>
#include "i2c_wyf.h"

enum {
    VL53L0X_BAD_ID = -10,
    VL53L0X_TIMEOUT = -11,
    VL53L0X_INVALID_RANGE = -12,
    VL53L0X_IRQ_STUCK = -13,
    VL53L0X_NOT_READY = -14,
    VL53L0X_BAD_PROFILE = -15,
    VL53L0X_CAL_FAILED = -16,
    VL53L0X_API_ERROR = -17
};

/* Per sensor and optical assembly. Offset is absolute, not a delta to add
 * to the factory value. A zero rate means compensation is disabled. */
typedef struct {
    uint32_t spads;
    uint8_t aperture;
    int32_t offset_um;
    uint32_t xtalk_q16;   /* MCPS in unsigned Q16.16 */
} VL53L0X_Profile;

/* One sensor at 0x29, serialized callers. Initialize once per hardware reset.
 * NULL selects fresh SPAD management and the sensor's factory offset.
 * VHV and phase are recalibrated on every boot, including profile loads. */
int VL53L0X_Init(UINTPTR base);
int VL53L0X_InitWithProfile(UINTPTR base, const VL53L0X_Profile *saved);
int VL53L0X_RefreshReference(UINTPTR base);
int VL53L0X_ReadSingle(UINTPTR base, u16 *mm);

/* Explicit target-based operations. Save *out only on success. XTalk needs
 * a successful offset calibration, either this boot or via a saved profile. */
int VL53L0X_CalibrateOffset(UINTPTR base, u16 target_mm, VL53L0X_Profile *out);
int VL53L0X_CalibrateXTalk(UINTPTR base, u16 target_mm, VL53L0X_Profile *out);

/* Diagnostics for the last operation. ST and application codes are distinct. */
const char *VL53L0X_LastStep(void);
int VL53L0X_LastApiStatus(void);
int VL53L0X_LastRangeStatus(void);

#endif
