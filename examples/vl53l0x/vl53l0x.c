#include "vl53l0x.h"
#include "sleep.h"
#include <stddef.h>

#define ADDRESS     0x29U
#define BUS_POLLS   1000000U
#define READY_POLLS 250U

enum {
    SYSRANGE_START = 0x00,
    SYSTEM_INTERRUPT_CONFIG_GPIO = 0x0A,
    SYSTEM_INTERRUPT_CLEAR = 0x0B,
    RESULT_INTERRUPT_STATUS = 0x13,
    RESULT_RANGE_STATUS = 0x14,
    RANGE_MSB = 0x1E,
    RANGE_LSB = 0x1F,
    MODEL_ID = 0xC0,
    NEW_SAMPLE_READY = 0x04
};

static int read8(UINTPTR base, u8 reg, u8 *value)
{
    return I2C_WYF_Read8(base, ADDRESS, reg, value, BUS_POLLS);
}

static int write8(UINTPTR base, u8 reg, u8 value)
{
    return I2C_WYF_Write8(base, ADDRESS, reg, value, BUS_POLLS);
}

/* Check that the next sample cannot be mistaken for an old interrupt. */
static int clear_irq(UINTPTR base)
{
    u8 flags;
    int rc = write8(base, SYSTEM_INTERRUPT_CLEAR, 1U);
    if (rc == I2C_WYF_OK)
        rc = write8(base, SYSTEM_INTERRUPT_CLEAR, 0U);
    if (rc == I2C_WYF_OK)
        rc = read8(base, RESULT_INTERRUPT_STATUS, &flags);
    if (rc != I2C_WYF_OK)
        return rc;
    return (flags & 0x1FU) ? VL53L0X_IRQ_STUCK : I2C_WYF_OK;
}

int VL53L0X_Init(UINTPTR base)
{
    u8 id;
    int rc = read8(base, MODEL_ID, &id);
    if (rc != I2C_WYF_OK)
        return rc;
    if (id != 0xEEU)
        return VL53L0X_BAD_ID;
    rc = write8(base, SYSTEM_INTERRUPT_CONFIG_GPIO, NEW_SAMPLE_READY);
    return rc == I2C_WYF_OK ? clear_irq(base) : rc;
}

static int wait_for_sample(UINTPTR base)
{
    u8 reg = SYSRANGE_START;
    for (unsigned i = 0; i < READY_POLLS; ++i) {
        u8 value;
        int rc = read8(base, reg, &value);
        if (rc != I2C_WYF_OK)
            return rc;
        if (reg == SYSRANGE_START) {
            /* The device clears START when it accepts the command. */
            if (!(value & 1U))
                reg = RESULT_INTERRUPT_STATUS;
        } else {
            if (value & 0x18U)
                return VL53L0X_INVALID_RANGE;
            if ((value & 7U) == NEW_SAMPLE_READY)
                return I2C_WYF_OK;
        }
        usleep(1000U);
    }
    return VL53L0X_TIMEOUT;
}

int VL53L0X_ReadSingle(UINTPTR base, u16 *mm)
{
    u8 status, high, low;
    int rc, cleared;

    if (mm == NULL)
        return I2C_WYF_INVALID;
    rc = write8(base, SYSRANGE_START, 1U);
    if (rc != I2C_WYF_OK)
        return rc;

    rc = wait_for_sample(base);
    if (rc == I2C_WYF_OK) {
        rc = read8(base, RESULT_RANGE_STATUS, &status);
        /* Raw device status 11 denotes a complete range, unlike ST API status. */
        if (rc == I2C_WYF_OK && ((status & 0x78U) >> 3) != 11U)
            rc = VL53L0X_INVALID_RANGE;
    }
    /* Single-shot holds both bytes stable until the next measurement. */
    if (rc == I2C_WYF_OK)
        rc = read8(base, RANGE_MSB, &high);
    if (rc == I2C_WYF_OK)
        rc = read8(base, RANGE_LSB, &low);
    if (rc != I2C_WYF_OK && rc != VL53L0X_INVALID_RANGE)
        return rc;

    cleared = clear_irq(base);
    if (cleared != I2C_WYF_OK)
        return cleared;
    if (rc == I2C_WYF_OK)
        *mm = (u16)(((u16)high << 8) | low);
    return rc;
}
