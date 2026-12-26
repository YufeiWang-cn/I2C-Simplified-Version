#include "vl53l0x.h"
#include "board_config.h"
#include "sleep.h"
#include "xparameters.h"
#include "xil_printf.h"

#ifndef I2C_WYF_BASEADDR
#define I2C_WYF_BASEADDR XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#endif

static int report_failure(int rc)
{
    xil_printf("VL53L0X failed at %s (rc=%d, ST=%d). Check setup and reset.\r\n",
               VL53L0X_LastStep(), rc, VL53L0X_LastApiStatus());
    return 1;
}

int main(void)
{
    const UINTPTR base = I2C_WYF_BASEADDR;
    int rc;

    xil_printf("VL53L0X boot, mode=%d\r\n", WYF_MODE);
#if defined(WYF_PROFILE) && WYF_MODE != WYF_OFFSET
    static const VL53L0X_Profile saved = WYF_PROFILE;
    rc = VL53L0X_InitWithProfile(base, &saved);
#else
    rc = VL53L0X_Init(base);
#endif
    if (rc != I2C_WYF_OK)
        return report_failure(rc);
    xil_printf("VL53L0X ready, ID=0xEE, SPAD + VHV + phase OK\r\n");

#if WYF_MODE == WYF_RANGE
    for (;;) {
        u16 mm;
        rc = VL53L0X_ReadSingle(base, &mm);
        if (rc == I2C_WYF_OK)
            xil_printf("Distance: %d mm\r\n", (int)mm);
        else if (rc == VL53L0X_INVALID_RANGE)
            xil_printf("Invalid range, RangeStatus=%d\r\n", VL53L0X_LastRangeStatus());
        else
            return report_failure(rc);
        usleep(1000000U);
    }
#else
    VL53L0X_Profile result;
#if WYF_MODE == WYF_OFFSET
    xil_printf("White target at %d mm. Keep still.\r\n", WYF_OFFSET_MM);
    rc = VL53L0X_CalibrateOffset(base, WYF_OFFSET_MM, &result);
#else
    xil_printf("Grey target at %d mm. Keep still.\r\n", WYF_XTALK_MM);
    rc = VL53L0X_CalibrateXTalk(base, WYF_XTALK_MM, &result);
#endif
    if (rc != I2C_WYF_OK)
        return report_failure(rc);
    xil_printf("#define WYF_PROFILE { %d, %d, %d, %d }\r\n",
               (int)result.spads, (int)result.aperture,
               (int)result.offset_um, (int)result.xtalk_q16);
    return 0;
#endif
}
