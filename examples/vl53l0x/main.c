#include "vl53l0x.h"
#include "sleep.h"
#include "xparameters.h"
#include "xil_printf.h"

#ifndef I2C_WYF_BASEADDR
#define I2C_WYF_BASEADDR XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#endif

int main(void)
{
    const UINTPTR base = I2C_WYF_BASEADDR;
    int rc;

    usleep(5000U);  /* Boot margin after power-up with XSHUT high. */
    rc = VL53L0X_Init(base);
    if (rc != I2C_WYF_OK) {
        xil_printf("VL53L0X init error %d\r\n", rc);
        return 1;
    }

    for (;;) {
        u16 mm;
        rc = VL53L0X_ReadSingle(base, &mm);
        if (rc == I2C_WYF_OK)
            xil_printf("Distance: %d mm\r\n", (int)mm);
        else if (rc == VL53L0X_INVALID_RANGE)
            xil_printf("Invalid range\r\n");
        else {
            xil_printf("VL53L0X read error %d\r\n", rc);
            return 1;
        }
        usleep(1000000U);
    }
}
