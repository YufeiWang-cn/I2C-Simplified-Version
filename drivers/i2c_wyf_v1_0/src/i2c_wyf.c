#include "i2c_wyf.h"
#include <stddef.h>

static int transfer(UINTPTR base, u8 addr7, u8 reg, u8 tx, u8 *rx, u32 polls)
{
    if (addr7 > 0x7FU || polls == 0U)
        return I2C_WYF_INVALID;
    if (I2C_WYF_mReadReg(base, I2C_WYF_STATUS) & I2C_WYF_BUSY_MASK)
        return I2C_WYF_BUSY;

    I2C_WYF_mWriteReg(base, I2C_WYF_ENABLE, 0U);
    I2C_WYF_mWriteReg(base, I2C_WYF_RW, rx != NULL);
    I2C_WYF_mWriteReg(base, I2C_WYF_ADDR, addr7);
    I2C_WYF_mWriteReg(base, I2C_WYF_REG, reg);
    if (rx == NULL)
        I2C_WYF_mWriteReg(base, I2C_WYF_TX, tx);
    I2C_WYF_mWriteReg(base, I2C_WYF_ENABLE, 1U);

    /* A new command clears the previous DONE and error bits in hardware. */
    for (; polls != 0U; --polls) {
        u32 status = I2C_WYF_mReadReg(base, I2C_WYF_STATUS);
        if ((status & (I2C_WYF_BUSY_MASK | I2C_WYF_DONE_MASK)) != I2C_WYF_DONE_MASK)
            continue;
        if (status & I2C_WYF_BUS_TIMEOUT_MASK)
            return I2C_WYF_BUS_TIMEOUT;
        if (status & I2C_WYF_NACK_MASK)
            return I2C_WYF_NACK;
        if (rx != NULL)
            *rx = (u8)I2C_WYF_mReadReg(base, I2C_WYF_RX);
        return I2C_WYF_OK;
    }
    return I2C_WYF_POLL_TIMEOUT;
}

int I2C_WYF_Read8(UINTPTR base, u8 addr7, u8 reg, u8 *value, u32 polls)
{
    if (value == NULL)
        return I2C_WYF_INVALID;
    return transfer(base, addr7, reg, 0U, value, polls);
}

int I2C_WYF_Write8(UINTPTR base, u8 addr7, u8 reg, u8 value, u32 polls)
{
    return transfer(base, addr7, reg, value, NULL, polls);
}
