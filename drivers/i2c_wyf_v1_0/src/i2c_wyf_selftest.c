#include "i2c_wyf.h"

XStatus I2C_WYF_Reg_SelfTest(void *baseaddr_p)
{
    UINTPTR base = (UINTPTR)baseaddr_p;
    u32 saved, pattern, readback;

    if (I2C_WYF_mReadReg(base, I2C_WYF_STATUS) & I2C_WYF_BUSY_MASK)
        return XST_FAILURE;

    /* Leave ENABLE untouched. Restoring a saved 1 could launch a command. */
    saved = I2C_WYF_mReadReg(base, I2C_WYF_TX);
    pattern = saved ^ 0xFFU;
    I2C_WYF_mWriteReg(base, I2C_WYF_TX, pattern);
    readback = I2C_WYF_mReadReg(base, I2C_WYF_TX);
    I2C_WYF_mWriteReg(base, I2C_WYF_TX, saved);

    return readback == pattern ? XST_SUCCESS : XST_FAILURE;
}
