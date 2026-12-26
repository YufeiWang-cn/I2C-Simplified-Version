#ifndef I2C_WYF_H
#define I2C_WYF_H

#include "xil_types.h"
#include "xil_io.h"
#include "xstatus.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Preserve the register names from the original Vivado BSP. */
#define I2C_WYF_S00_AXI_SLV_REG0_OFFSET 0U
#define I2C_WYF_S00_AXI_SLV_REG1_OFFSET 4U
#define I2C_WYF_S00_AXI_SLV_REG2_OFFSET 8U
#define I2C_WYF_S00_AXI_SLV_REG3_OFFSET 12U
#define I2C_WYF_S00_AXI_SLV_REG4_OFFSET 16U
#define I2C_WYF_S00_AXI_SLV_REG5_OFFSET 20U
#define I2C_WYF_S00_AXI_SLV_REG6_OFFSET 24U
#define I2C_WYF_S00_AXI_SLV_REG7_OFFSET 28U
#define I2C_WYF_S00_AXI_SLV_REG8_OFFSET 32U
#define I2C_WYF_S00_AXI_SLV_REG9_OFFSET 36U
#define I2C_WYF_S00_AXI_SLV_REG10_OFFSET 40U
#define I2C_WYF_S00_AXI_SLV_REG11_OFFSET 44U
#define I2C_WYF_S00_AXI_SLV_REG12_OFFSET 48U
#define I2C_WYF_S00_AXI_SLV_REG13_OFFSET 52U
#define I2C_WYF_S00_AXI_SLV_REG14_OFFSET 56U
#define I2C_WYF_S00_AXI_SLV_REG15_OFFSET 60U

#define I2C_WYF_ENABLE   I2C_WYF_S00_AXI_SLV_REG0_OFFSET
#define I2C_WYF_RW       I2C_WYF_S00_AXI_SLV_REG1_OFFSET
#define I2C_WYF_ADDR     I2C_WYF_S00_AXI_SLV_REG2_OFFSET
#define I2C_WYF_REG      I2C_WYF_S00_AXI_SLV_REG3_OFFSET
#define I2C_WYF_TX       I2C_WYF_S00_AXI_SLV_REG4_OFFSET
#define I2C_WYF_STATUS   I2C_WYF_S00_AXI_SLV_REG5_OFFSET
#define I2C_WYF_RX       I2C_WYF_S00_AXI_SLV_REG10_OFFSET

#define I2C_WYF_BUSY_MASK        0x01U
#define I2C_WYF_DONE_MASK        0x02U
#define I2C_WYF_NACK_MASK        0x04U
#define I2C_WYF_BUS_TIMEOUT_MASK 0x08U

#define I2C_WYF_mWriteReg(base, offset, data) \
    Xil_Out32((UINTPTR)(base) + (offset), (u32)(data))
#define I2C_WYF_mReadReg(base, offset) \
    Xil_In32((UINTPTR)(base) + (offset))

enum {
    I2C_WYF_OK = 0,
    I2C_WYF_INVALID = -1,
    I2C_WYF_BUSY = -2,
    I2C_WYF_NACK = -3,
    I2C_WYF_BUS_TIMEOUT = -4,
    I2C_WYF_POLL_TIMEOUT = -5
};

/*
 * Serialize callers per IP instance. Use the unshifted 7-bit address.
 * polls limits status reads after launch, not wall time. A software poll
 * timeout does not abort hardware. Read8 updates *value only on success.
 */
int I2C_WYF_Read8(UINTPTR base, u8 addr7, u8 reg, u8 *value, u32 polls);
int I2C_WYF_Write8(UINTPTR base, u8 addr7, u8 reg, u8 value, u32 polls);

/* Tests TX register readback only, without starting an I2C transaction. */
XStatus I2C_WYF_Reg_SelfTest(void *baseaddr_p);

#ifdef __cplusplus
}
#endif
#endif
