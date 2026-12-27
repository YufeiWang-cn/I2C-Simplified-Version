#include "i2c_wyf.h"

XStatus I2C_WYF_Reg_SelfTest(void *baseaddr_p)
{
    UINTPTR base = (UINTPTR)baseaddr_p;
    u32 saved[I2C_WYF_MAX_BYTES / 4U];
    XStatus result = XST_SUCCESS;

    if (I2C_WYF_CheckVersion(base) != I2C_WYF_OK ||
        (I2C_WYF_mReadReg(base, I2C_WYF_STATUS) & I2C_WYF_BUSY_MASK))
        return XST_FAILURE;

    /* Verify every saved word before overwriting any of them. A transient
     * read error would otherwise be written back as the "original" value. */
    for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
        saved[i / 4U] = I2C_WYF_mReadReg(base, I2C_WYF_TX_BUFFER + i);
    for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
        if (I2C_WYF_mReadReg(base, I2C_WYF_TX_BUFFER + i) != saved[i / 4U])
            return XST_FAILURE;

    /* Distinct patterns expose aliased words, and both polarities expose
     * stuck bits. Restore even after a failed pattern comparison. */
    for (u32 pass = 0; pass < 2; ++pass) {
        u32 pattern = pass ? 0x5AA55AA5U : 0xA55AA55AU;
        for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
            I2C_WYF_mWriteReg(base, I2C_WYF_TX_BUFFER + i, pattern ^ i);
        for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
            if (I2C_WYF_mReadReg(base, I2C_WYF_TX_BUFFER + i) != (pattern ^ i))
                result = XST_FAILURE;
    }
    for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
        I2C_WYF_mWriteReg(base, I2C_WYF_TX_BUFFER + i, saved[i / 4U]);
    /* Check the whole restored block after the last write, including
     * words that a later aliased write could have changed. */
    for (u32 i = 0; i < I2C_WYF_MAX_BYTES; i += 4U)
        if (I2C_WYF_mReadReg(base, I2C_WYF_TX_BUFFER + i) != saved[i / 4U])
            result = XST_FAILURE;
    return result;
}
