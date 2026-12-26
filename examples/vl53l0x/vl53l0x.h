#ifndef WYF_VL53L0X_H
#define WYF_VL53L0X_H

#include "i2c_wyf.h"

enum {
    VL53L0X_BAD_ID = -10,
    VL53L0X_TIMEOUT = -11,
    VL53L0X_INVALID_RANGE = -12,
    VL53L0X_IRQ_STUCK = -13
};

/* Minimal register demo for an idle sensor at 0x29, integer millimeters.
 * Init checks identity and configures data-ready, without ST tuning/calibration.
 * Call it once after boot and before ReadSingle. After a transport error or
 * timeout, recover the bus/sensor before starting a new measurement.
 */
int VL53L0X_Init(UINTPTR base);
int VL53L0X_ReadSingle(UINTPTR base, u16 *mm);

#endif
