#include "i2c_wyf.h"
#include <stddef.h>

int I2C_WYF_CheckVersion(UINTPTR base)
{
    return I2C_WYF_mReadReg(base, I2C_WYF_VERSION) == I2C_WYF_VERSION_VALUE
        ? I2C_WYF_OK : I2C_WYF_INCOMPATIBLE;
}

static int check_idle(UINTPTR base)
{
    int rc = I2C_WYF_CheckVersion(base);
    if (rc != I2C_WYF_OK)
        return rc;
    return (I2C_WYF_mReadReg(base, I2C_WYF_STATUS) & I2C_WYF_BUSY_MASK)
        ? I2C_WYF_BUSY : I2C_WYF_OK;
}

/* Within each word, the earliest byte on the bus occupies bits 7:0.
 * Avoid casts to u32 pointers: buffers may be unaligned or incomplete. */
static void write_tx(UINTPTR base, const u8 *data, u32 count)
{
    for (u32 i = 0; i < count; i += 4U) {
        u32 word = 0;
        for (u32 j = 0; j < 4U && i + j < count; ++j)
            word |= (u32)data[i + j] << (8U * j);
        I2C_WYF_mWriteReg(base, I2C_WYF_TX_BUFFER + i, word);
    }
}

static void read_rx(UINTPTR base, u8 *data, u32 count)
{
    for (u32 i = 0; i < count; i += 4U) {
        u32 word = I2C_WYF_mReadReg(base, I2C_WYF_RX_BUFFER + i);
        for (u32 j = 0; j < 4U && i + j < count; ++j)
            data[i + j] = (u8)(word >> (8U * j));
    }
}

static int start(UINTPTR base, u8 addr7, u8 reg, const u8 *tx, u32 count)
{
    if (addr7 > 0x7FU || !count || count > I2C_WYF_MAX_BYTES || count > 256U - reg)
        return I2C_WYF_INVALID;
    int rc = check_idle(base);
    if (rc != I2C_WYF_OK)
        return rc;

    I2C_WYF_mWriteReg(base, I2C_WYF_ENABLE, 0U);
    I2C_WYF_mWriteReg(base, I2C_WYF_RW, tx == NULL);
    I2C_WYF_mWriteReg(base, I2C_WYF_ADDR, addr7);
    I2C_WYF_mWriteReg(base, I2C_WYF_REG, reg);
    I2C_WYF_mWriteReg(base, I2C_WYF_LENGTH, count);
    if (tx)
        write_tx(base, tx, count);
    I2C_WYF_mWriteReg(base, I2C_WYF_ENABLE, 1U);
    return I2C_WYF_OK;
}

int I2C_WYF_StartRead(UINTPTR base, u8 addr7, u8 reg, u32 count)
{
    return start(base, addr7, reg, NULL, count);
}

int I2C_WYF_StartWrite(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count)
{
    return data ? start(base, addr7, reg, data, count) : I2C_WYF_INVALID;
}

int I2C_WYF_StartRecover(UINTPTR base)
{
    int rc = check_idle(base);
    if (rc != I2C_WYF_OK)
        return rc;
    I2C_WYF_mWriteReg(base, I2C_WYF_RW, 0U); /* No RX data for this command. */
    I2C_WYF_mWriteReg(base, I2C_WYF_RECOVER, 1U);
    return I2C_WYF_OK;
}

int I2C_WYF_Finish(UINTPTR base, u8 *data, u32 count)
{
    if ((data == NULL) != (count == 0U) || count > I2C_WYF_MAX_BYTES)
        return I2C_WYF_INVALID;
    u32 status = I2C_WYF_mReadReg(base, I2C_WYF_STATUS);
    if (status & I2C_WYF_BUSY_MASK)
        return I2C_WYF_BUSY;
    if (!(status & I2C_WYF_DONE_MASK))
        return I2C_WYF_NO_RESULT;
    if (status & I2C_WYF_BUS_TIMEOUT_MASK)
        return I2C_WYF_BUS_TIMEOUT;
    if (status & I2C_WYF_LINE_ERROR_MASK)
        return I2C_WYF_LINE_ERROR;
    if (status & I2C_WYF_NACK_MASK)
        return I2C_WYF_NACK;

    if ((I2C_WYF_mReadReg(base, I2C_WYF_RW) & 1U) != (data != NULL))
        return I2C_WYF_INVALID;
    if (data) {
        if (count != I2C_WYF_mReadReg(base, I2C_WYF_LENGTH))
            return I2C_WYF_INVALID;
        read_rx(base, data, count);
    }
    return I2C_WYF_OK;
}

static int wait_for_result(UINTPTR base, u8 *data, u32 count, u32 polls)
{
    for (; polls; --polls) {
        int rc = I2C_WYF_Finish(base, data, count);
        if (rc != I2C_WYF_BUSY && rc != I2C_WYF_NO_RESULT)
            return rc;
    }
    return I2C_WYF_POLL_TIMEOUT;
}

int I2C_WYF_Read(UINTPTR base, u8 addr7, u8 reg, u8 *data, u32 count, u32 polls)
{
    if (!data || !polls)
        return I2C_WYF_INVALID;
    int rc = I2C_WYF_StartRead(base, addr7, reg, count);
    return rc == I2C_WYF_OK ? wait_for_result(base, data, count, polls) : rc;
}

int I2C_WYF_Write(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count, u32 polls)
{
    if (!polls)
        return I2C_WYF_INVALID;
    int rc = I2C_WYF_StartWrite(base, addr7, reg, data, count);
    return rc == I2C_WYF_OK ? wait_for_result(base, NULL, 0, polls) : rc;
}

int I2C_WYF_Read8(UINTPTR base, u8 addr7, u8 reg, u8 *value, u32 polls)
{
    return I2C_WYF_Read(base, addr7, reg, value, 1U, polls);
}

int I2C_WYF_Write8(UINTPTR base, u8 addr7, u8 reg, u8 value, u32 polls)
{
    return I2C_WYF_Write(base, addr7, reg, &value, 1U, polls);
}

int I2C_WYF_Recover(UINTPTR base, u32 polls)
{
    if (!polls)
        return I2C_WYF_INVALID;
    int rc = I2C_WYF_StartRecover(base);
    return rc == I2C_WYF_OK ? wait_for_result(base, NULL, 0, polls) : rc;
}

void I2C_WYF_SetIrqEnabled(UINTPTR base, int enabled)
{
    I2C_WYF_mWriteReg(base, I2C_WYF_IRQ_ENABLE, enabled != 0);
}

int I2C_WYF_IrqPending(UINTPTR base)
{
    return (I2C_WYF_mReadReg(base, I2C_WYF_IRQ_PENDING) & 1U) != 0U;
}

void I2C_WYF_IrqAck(UINTPTR base)
{
    I2C_WYF_mWriteReg(base, I2C_WYF_IRQ_PENDING, 1U);
}
