#ifndef WYF_VL53L0X_PLATFORM_H
#define WYF_VL53L0X_PLATFORM_H

#include <string.h>
#include "vl53l0x_def.h"
#include "xil_types.h"

#define VL53L0X_BUS_POLLS 1000000U

#ifdef __cplusplus
extern "C" {
#endif

/* ST's core directly accesses Dev->Data. Zero-initialize the whole context
 * and set base before use. After an I/O failure, recover the sensor and
 * reinitialize the context before issuing any further commands.
 */
typedef struct {
    VL53L0X_DevData_t Data;
    UINTPTR base;
    int io_error;  /* First I2C_WYF failure, retained even if ST overwrites Status. */
} VL53L0X_Dev_t;
typedef VL53L0X_Dev_t *VL53L0X_DEV;

#define PALDevDataGet(dev, field) ((dev)->Data.field)
#define PALDevDataSet(dev, field, value) ((dev)->Data.field = (value))

/* Hooks expected by STSW-IMG005 1.0.2. */
#define _LOG_FUNCTION_START(...) ((void)0)
#define _LOG_FUNCTION_END(...) ((void)0)
#define _LOG_FUNCTION_END_FMT(...) ((void)0)

static inline void VL53L0X_COPYSTRING(char *dest, const char *src)
{
    size_t i = 0;
    while (i + 1U < VL53L0X_MAX_STRING_LENGTH && src[i] != '\0') {
        dest[i] = src[i];
        ++i;
    }
    dest[i] = '\0';
}

VL53L0X_Error VL53L0X_WriteMulti(VL53L0X_DEV dev, uint8_t reg,
                                 uint8_t *data, uint32_t count);
VL53L0X_Error VL53L0X_ReadMulti(VL53L0X_DEV dev, uint8_t reg,
                                uint8_t *data, uint32_t count);
VL53L0X_Error VL53L0X_WrByte(VL53L0X_DEV dev, uint8_t reg, uint8_t value);
VL53L0X_Error VL53L0X_WrWord(VL53L0X_DEV dev, uint8_t reg, uint16_t value);
VL53L0X_Error VL53L0X_WrDWord(VL53L0X_DEV dev, uint8_t reg, uint32_t value);
VL53L0X_Error VL53L0X_RdByte(VL53L0X_DEV dev, uint8_t reg, uint8_t *value);
VL53L0X_Error VL53L0X_RdWord(VL53L0X_DEV dev, uint8_t reg, uint16_t *value);
VL53L0X_Error VL53L0X_RdDWord(VL53L0X_DEV dev, uint8_t reg, uint32_t *value);
VL53L0X_Error VL53L0X_UpdateByte(VL53L0X_DEV dev, uint8_t reg,
                                uint8_t and_mask, uint8_t or_mask);
VL53L0X_Error VL53L0X_PollingDelay(VL53L0X_DEV dev);

#ifdef __cplusplus
}
#endif
#endif
