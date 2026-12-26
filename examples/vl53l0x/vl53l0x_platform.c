#include "vl53l0x_platform.h"
#include "i2c_wyf.h"
#include "sleep.h"

#define ADDRESS_7BIT 0x29U
#define BUS_POLLS    1000000U

/* Each byte is an independent I2C register transaction. Use single-shot
 * ranging only, so the result block stays stable between STOP conditions.
 * Validate the entire span up front to avoid wrapping into SYSRANGE_START.
 */
static VL53L0X_Error transfer(VL53L0X_DEV dev, uint8_t reg, uint8_t *data,
                              uint32_t count, int reading)
{
    if (dev == NULL || data == NULL || count == 0U || count > 256U - reg)
        return VL53L0X_ERROR_INVALID_PARAMS;

    for (uint32_t i = 0; i < count && dev->io_error == I2C_WYF_OK; ++i) {
        uint8_t index = (uint8_t)(reg + i);
        if (reading)
            dev->io_error = I2C_WYF_Read8(dev->base, ADDRESS_7BIT, index,
                                          &data[i], BUS_POLLS);
        else
            dev->io_error = I2C_WYF_Write8(dev->base, ADDRESS_7BIT, index,
                                           data[i], BUS_POLLS);
    }

    if (dev->io_error != I2C_WYF_OK) {
        /* The core sometimes consumes read buffers before checking Status. */
        if (reading)
            memset(data, 0, count);
        return VL53L0X_ERROR_CONTROL_INTERFACE;
    }
    return VL53L0X_ERROR_NONE;
}

VL53L0X_Error VL53L0X_WriteMulti(VL53L0X_DEV dev, uint8_t reg,
                                 uint8_t *data, uint32_t count)
{
    return transfer(dev, reg, data, count, 0);
}

VL53L0X_Error VL53L0X_ReadMulti(VL53L0X_DEV dev, uint8_t reg,
                                uint8_t *data, uint32_t count)
{
    return transfer(dev, reg, data, count, 1);
}

VL53L0X_Error VL53L0X_WrByte(VL53L0X_DEV dev, uint8_t reg, uint8_t value)
{
    return VL53L0X_WriteMulti(dev, reg, &value, 1U);
}

VL53L0X_Error VL53L0X_WrWord(VL53L0X_DEV dev, uint8_t reg, uint16_t value)
{
    uint8_t bytes[] = { (uint8_t)(value >> 8), (uint8_t)value };
    return VL53L0X_WriteMulti(dev, reg, bytes, sizeof bytes);
}

VL53L0X_Error VL53L0X_WrDWord(VL53L0X_DEV dev, uint8_t reg, uint32_t value)
{
    uint8_t bytes[] = {
        (uint8_t)(value >> 24), (uint8_t)(value >> 16),
        (uint8_t)(value >> 8), (uint8_t)value
    };
    return VL53L0X_WriteMulti(dev, reg, bytes, sizeof bytes);
}

VL53L0X_Error VL53L0X_RdByte(VL53L0X_DEV dev, uint8_t reg, uint8_t *value)
{
    return VL53L0X_ReadMulti(dev, reg, value, 1U);
}

VL53L0X_Error VL53L0X_RdWord(VL53L0X_DEV dev, uint8_t reg, uint16_t *value)
{
    uint8_t bytes[2] = {0};
    if (value == NULL)
        return VL53L0X_ERROR_INVALID_PARAMS;
    VL53L0X_Error rc = VL53L0X_ReadMulti(dev, reg, bytes, sizeof bytes);
    *value = (uint16_t)(((uint16_t)bytes[0] << 8) | bytes[1]);
    return rc;
}

VL53L0X_Error VL53L0X_RdDWord(VL53L0X_DEV dev, uint8_t reg, uint32_t *value)
{
    uint8_t bytes[4] = {0};
    if (value == NULL)
        return VL53L0X_ERROR_INVALID_PARAMS;
    VL53L0X_Error rc = VL53L0X_ReadMulti(dev, reg, bytes, sizeof bytes);
    *value = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
             ((uint32_t)bytes[2] << 8) | bytes[3];
    return rc;
}

VL53L0X_Error VL53L0X_UpdateByte(VL53L0X_DEV dev, uint8_t reg,
                                uint8_t and_mask, uint8_t or_mask)
{
    uint8_t value;
    VL53L0X_Error rc = VL53L0X_RdByte(dev, reg, &value);
    if (rc != VL53L0X_ERROR_NONE)
        return rc;
    return VL53L0X_WrByte(dev, reg, (value & and_mask) | or_mask);
}

VL53L0X_Error VL53L0X_PollingDelay(VL53L0X_DEV dev)
{
    if (dev == NULL)
        return VL53L0X_ERROR_INVALID_PARAMS;
    if (dev->io_error != I2C_WYF_OK)
        return VL53L0X_ERROR_CONTROL_INTERFACE;
    usleep(1000U);
    return VL53L0X_ERROR_NONE;
}
