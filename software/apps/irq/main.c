/* Standalone Zynq-7000 application. Connect irq to the PS IRQ_F2P input.
 * Override these macros if the generated xparameters.h uses other names. */
#include "irq_transfer.h"
#include "xil_exception.h"
#include "xil_printf.h"
#include "xparameters.h"
#include "xscugic.h"

#ifndef I2C_WYF_BASEADDR
#define I2C_WYF_BASEADDR XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#endif
#ifndef I2C_WYF_IRQ_ID
#define I2C_WYF_IRQ_ID XPAR_FABRIC_I2C_WYF_0_IRQ_INTR
#endif
#ifndef I2C_WYF_GIC_ID
#ifdef XPAR_SCUGIC_0_DEVICE_ID
#define I2C_WYF_GIC_ID XPAR_SCUGIC_0_DEVICE_ID
#else
#define I2C_WYF_GIC_ID XPAR_SCUGIC_SINGLE_DEVICE_ID
#endif
#endif

static XScuGic gic;
static IrqTransfer bus = { I2C_WYF_BASEADDR, 0 };

static void dispatch_irq(void *context)
{
    XScuGic_InterruptHandler(context);
}

static int connect_irq(void)
{
    XScuGic_Config *cfg = XScuGic_LookupConfig(I2C_WYF_GIC_ID);
    if (!cfg || XScuGic_CfgInitialize(&gic, cfg, cfg->CpuBaseAddress) != XST_SUCCESS)
        return XST_FAILURE;
    XScuGic_SetPriorityTriggerType(&gic, I2C_WYF_IRQ_ID, 0xa0U, 0x01U);
    if (XScuGic_Connect(&gic, I2C_WYF_IRQ_ID, on_i2c_irq, &bus) != XST_SUCCESS)
        return XST_FAILURE;
    Xil_ExceptionInit();
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT, dispatch_irq, &gic);
    XScuGic_Enable(&gic, I2C_WYF_IRQ_ID);
    Xil_ExceptionEnable();
    return XST_SUCCESS;
}

int main(void)
{
    u8 id[3];
    if (I2C_WYF_CheckVersion(bus.base) != I2C_WYF_OK) {
        xil_printf("Expected i2c_wyf v2.0\r\n");
        return XST_FAILURE;
    }
    I2C_WYF_SetIrqEnabled(bus.base, 0);
    I2C_WYF_IrqAck(bus.base);
    if (connect_irq() != XST_SUCCESS) {
        xil_printf("GIC setup failed\r\n");
        return XST_FAILURE;
    }
    usleep(5000U);
    int rc = transfer_irq(&bus, 0x29, 0xc0, NULL, id, sizeof id, 100U);
    XScuGic_Disable(&gic, I2C_WYF_IRQ_ID);
    if (rc == I2C_WYF_POLL_TIMEOUT) {
        /* Read both before printing. Leave any late completion pending. */
        u32 status = I2C_WYF_mReadReg(bus.base, I2C_WYF_STATUS);
        int pending = I2C_WYF_IrqPending(bus.base);
        xil_printf("I2C IRQ timeout, rc=%d STATUS=0x%x IRQ_PENDING=%d\r\n",
                   rc, (unsigned)status, pending);
        return XST_FAILURE;
    }
    if (rc != I2C_WYF_OK) {
        xil_printf("I2C interrupt transfer failed, rc=%d\r\n", rc);
        return XST_FAILURE;
    }
    xil_printf("VL53L0X ID 0x%x, revision 0x%x\r\n", (unsigned)id[0], (unsigned)id[2]);
    return id[0] == 0xee ? XST_SUCCESS : XST_FAILURE;
}
