#ifndef WYF_VL53L0X_FILTER_H
#define WYF_VL53L0X_FILTER_H

#include "vl53l0x.h"

/* Internal helpers. Reconfiguration clears history without changing the
 * selected filter. Only valid ST measurements reach the update step. */
void wyf_vl53l0x_filter_reset(VL53L0X_Context *ctx);
u16 wyf_vl53l0x_filter_update(VL53L0X_Context *ctx, u16 mm);

#endif
