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
#define I2C_WYF_LENGTH   I2C_WYF_S00_AXI_SLV_REG6_OFFSET
#define I2C_WYF_IRQ_ENABLE  I2C_WYF_S00_AXI_SLV_REG7_OFFSET
#define I2C_WYF_IRQ_PENDING I2C_WYF_S00_AXI_SLV_REG8_OFFSET
#define I2C_WYF_RECOVER  I2C_WYF_S00_AXI_SLV_REG9_OFFSET
#define I2C_WYF_RX       I2C_WYF_S00_AXI_SLV_REG10_OFFSET
#define I2C_WYF_VERSION  I2C_WYF_S00_AXI_SLV_REG11_OFFSET
#define I2C_WYF_TX_BUFFER 0x40U
#define I2C_WYF_RX_BUFFER 0x50U
#define I2C_WYF_MAX_BYTES 16U
#define I2C_WYF_VERSION_VALUE 0x00020000U

#define I2C_WYF_BUSY_MASK        0x01U
#define I2C_WYF_DONE_MASK        0x02U
#define I2C_WYF_NACK_MASK        0x04U
#define I2C_WYF_BUS_TIMEOUT_MASK 0x08U
#define I2C_WYF_LINE_ERROR_MASK  0x10U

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
    I2C_WYF_POLL_TIMEOUT = -5,
    I2C_WYF_LINE_ERROR = -6,
    I2C_WYF_NO_RESULT = -7,
    I2C_WYF_INCOMPATIBLE = -8
};

/*
 * Serialize callers per IP from start through completion. Pass the unshifted
 * 7-bit address. Each request transfers 1..16 bytes without wrapping past
 * register 0xff. The target must support sequential register access.
 * polls limits status reads, not wall time. A software timeout does not
 * abort hardware. Read buffers are updated only on success.
 */
int I2C_WYF_CheckVersion(UINTPTR base);
int I2C_WYF_Read(UINTPTR base, u8 addr7, u8 reg, u8 *data, u32 count, u32 polls);
int I2C_WYF_Write(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count, u32 polls);
int I2C_WYF_Read8(UINTPTR base, u8 addr7, u8 reg, u8 *value, u32 polls);
int I2C_WYF_Write8(UINTPTR base, u8 addr7, u8 reg, u8 value, u32 polls);
int I2C_WYF_Recover(UINTPTR base, u32 polls);

/* Nonblocking operations. StartWrite copies the payload before returning.
 * Pass the original length and destination to Finish for reads, NULL and 0
 * for writes or recovery. Finish returns BUSY until the transfer completes.
 * It does not acknowledge the interrupt or consume the sticky result.
 */
int I2C_WYF_StartRead(UINTPTR base, u8 addr7, u8 reg, u32 count);
int I2C_WYF_StartWrite(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count);
int I2C_WYF_StartRecover(UINTPTR base);
int I2C_WYF_Finish(UINTPTR base, u8 *data, u32 count);

/* Active-high level interrupt. Pending latches success and failure even
 * while masked. Acknowledge before enabling or launching the next request.
 */
void I2C_WYF_SetIrqEnabled(UINTPTR base, int enabled);
int I2C_WYF_IrqPending(UINTPTR base);
void I2C_WYF_IrqAck(UINTPTR base);

/* Checks version and restores the entire TX bank without issuing a command. */
XStatus I2C_WYF_Reg_SelfTest(void *baseaddr_p);

#ifdef __cplusplus
}
#endif
#endif
