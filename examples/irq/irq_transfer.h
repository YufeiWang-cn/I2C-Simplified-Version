#ifndef WYF_IRQ_TRANSFER_H
#define WYF_IRQ_TRANSFER_H

#include "i2c_wyf.h"
#include "sleep.h"
#include <stddef.h>

/* Single Cortex-A9, one request at a time. This example owns the IP's IRQ. */
typedef struct {
    UINTPTR base;
    volatile int completed;
} IrqTransfer;

static inline void on_i2c_irq(void *context)
{
    IrqTransfer *bus = context;
    if ((I2C_WYF_mReadReg(bus->base, I2C_WYF_IRQ_ENABLE) & 1U) &&
        I2C_WYF_IrqPending(bus->base)) {
        I2C_WYF_IrqAck(bus->base);
        /* Flush the W1C write before the GIC performs end-of-interrupt. */
        (void)I2C_WYF_IrqPending(bus->base);
        bus->completed = 1;
    }
}

/* Set exactly one of tx and rx. The controller starts masked. A completion
 * between START and unmasking remains pending and asserts the level IRQ. */
static inline int transfer_irq(IrqTransfer *bus, u8 addr7, u8 reg,
                               const u8 *tx, u8 *rx, u32 count, u32 wait_ms)
{
    if (!bus || (!tx && !rx) || (tx && rx) || !wait_ms)
        return I2C_WYF_INVALID;
    bus->completed = 0;
    int rc = rx ? I2C_WYF_StartRead(bus->base, addr7, reg, count)
                : I2C_WYF_StartWrite(bus->base, addr7, reg, tx, count);
    if (rc != I2C_WYF_OK)
        return rc;
    I2C_WYF_SetIrqEnabled(bus->base, 1);
    while (!bus->completed && wait_ms) {
        /* Other bounded foreground work can run here. */
        usleep(1000U);
        --wait_ms;
    }
    I2C_WYF_SetIrqEnabled(bus->base, 0);
    if (!bus->completed)
        return I2C_WYF_POLL_TIMEOUT; /* Does not abort an active transfer. */
    return I2C_WYF_Finish(bus->base, rx, rx ? count : 0U);
}

#endif
