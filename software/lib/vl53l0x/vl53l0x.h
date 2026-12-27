#ifndef WYF_VL53L0X_H
#define WYF_VL53L0X_H

#include <stdint.h>
#include "i2c_wyf.h"
#include "vl53l0x_platform.h"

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

typedef enum {
    VL53L0X_FILTER_OFF,
    VL53L0X_FILTER_MEDIAN,
    VL53L0X_FILTER_MEAN,
    VL53L0X_FILTER_EMA,
    VL53L0X_FILTER_KALMAN
} VL53L0X_FilterMode;

#define VL53L0X_MAX_WINDOW 15U
#define VL53L0X_FILTER_RESET_AFTER_INVALID 5U

typedef struct {
    VL53L0X_FilterMode mode;
    uint8_t window;           /* Median (odd) or moving mean, 1..15 */
    uint16_t alpha_permille;  /* EMA weight of newest sample, 1..1000 */
    uint16_t process_mm2;     /* Kalman Q per sample, 1..65535 */
    uint16_t noise_mm2;       /* Kalman R per observation, 1..65535 */
} VL53L0X_FilterConfig;

typedef struct {
    uint16_t raw_mm, filtered_mm;
} VL53L0X_Reading;

/* Allocate one context per independent AXI I2C bus, each with a single
 * VL53L0X at address 0x29. Serialize calls. Only Open initializes a context.
 * The diagnostic fields describe the last hardware operation. */
typedef struct {
    VL53L0X_Dev_t dev;
    VL53L0X_Profile profile;
    const char *step;
    int api_status, range_status;
    uint8_t ready, has_offset, recovered;
    VL53L0X_FilterConfig filter;
    struct {
        uint16_t window[VL53L0X_MAX_WINDOW];
        uint8_t count, next, consecutive_invalid;
        uint32_t estimate_q16, variance_q16;
    } history;
} VL53L0X_Context;

/* A NULL profile runs fresh SPAD management. Filter is initially OFF.
 * SetFilter resets the history. Sample only publishes valid measurements.
 * Five consecutive invalid ranges clear this sensor's filter history.
 * A disabled final step or a failed calibration returns VL53L0X_NOT_READY
 * without changing the output. Re-enable the step or reinitialize first. */
int VL53L0X_Open(VL53L0X_Context *ctx, UINTPTR base, const VL53L0X_Profile *saved);
int VL53L0X_SetFilter(VL53L0X_Context *ctx, const VL53L0X_FilterConfig *config);
int VL53L0X_Sample(VL53L0X_Context *ctx, VL53L0X_Reading *out);
int VL53L0X_Refresh(VL53L0X_Context *ctx);
int VL53L0X_Offset(VL53L0X_Context *ctx, u16 target_mm, VL53L0X_Profile *out);
int VL53L0X_XTalk(VL53L0X_Context *ctx, u16 target_mm, VL53L0X_Profile *out);

/* Compatibility API for one sensor. Initialize once per hardware reset.
 * NULL selects fresh SPAD management and the sensor's factory offset.
 * VHV and phase are recalibrated on every boot, including profile loads. */
int VL53L0X_Init(UINTPTR base);
int VL53L0X_InitWithProfile(UINTPTR base, const VL53L0X_Profile *saved);
int VL53L0X_RefreshReference(UINTPTR base);
int VL53L0X_ReadSingle(UINTPTR base, u16 *mm);

/* Explicit target-based operations. Save *out only on success. XTalk needs
 * a successful offset calibration with the active SPAD count and type.
 * After changing either, refresh the reference and repeat Offset before
 * XTalk. Offset publishes the active count and type only on success. */
int VL53L0X_CalibrateOffset(UINTPTR base, u16 target_mm, VL53L0X_Profile *out);
int VL53L0X_CalibrateXTalk(UINTPTR base, u16 target_mm, VL53L0X_Profile *out);

/* Diagnostics for the last operation. ST and application codes are distinct. */
const char *VL53L0X_LastStep(void);
int VL53L0X_LastApiStatus(void);
int VL53L0X_LastRangeStatus(void);

#endif
