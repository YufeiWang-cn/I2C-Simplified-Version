/* Vitis MMIO fixture. Numeric offsets and status bits are deliberately
 * independent of the driver header so a stale BSP mapping fails the test. */
#include "i2c_wyf.h"
#include "irq_transfer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static u32 regs[24], outcome;
static unsigned commands, recoveries, writes, rx_reads, busy_reads;
static int drop_tx;
static unsigned drop_tx_write, restore_mask, corrupt_restore_at;
static unsigned snapshot_reads, corrupt_snapshot_at;
static u32 snapshot_flip;
static IrqTransfer *irq_bus;
static unsigned sleeps;
static int complete_while_masked;
#define BASE ((UINTPTR)regs)
#define REG(offset) regs[(offset) / 4U]

static void reset(void)
{
    memset(regs, 0, sizeof regs);
    REG(0x2c) = 0x00020000U;
    REG(0x18) = 1U;
    commands = recoveries = writes = rx_reads = busy_reads = 0;
    outcome = 2U;
    drop_tx = 0;
    drop_tx_write = restore_mask = corrupt_restore_at = 0;
    snapshot_reads = corrupt_snapshot_at = snapshot_flip = 0;
    irq_bus = NULL;
    sleeps = 0;
    complete_while_masked = 0;
}

static void advance_command(void)
{
    if (busy_reads && --busy_reads == 0) {
        REG(0x14) = outcome;
        REG(0x20) = (outcome & 2U) != 0;
    }
}

u32 Xil_In32(UINTPTR address)
{
    UINTPTR offset = address - BASE;
    assert(offset < sizeof regs && offset % 4U == 0U);
    if (offset >= 0x50U)
        ++rx_reads;
    if (offset >= 0x40U && offset < 0x50U && !writes) {
        if (++snapshot_reads == corrupt_snapshot_at)
            return REG(offset) ^ snapshot_flip;
    }
    /* Two four-word patterns and four restore writes must precede verification. */
    if (offset >= 0x40U && offset < 0x50U && writes == 12U) {
        restore_mask |= 1U << ((offset - 0x40U) / 4U);
        if (offset == corrupt_restore_at)
            return REG(offset) ^ 1U;
    }
    if (offset == 0x14U && busy_reads) {
        advance_command();
        return 1U;
    }
    return REG(offset);
}

void Xil_Out32(UINTPTR address, u32 value)
{
    UINTPTR offset = address - BASE;
    assert(offset < sizeof regs && offset % 4U == 0U);
    ++writes;
    if (offset == 0x20U) {
        REG(offset) &= ~(value & 1U);
        return;
    }
    if (offset >= 0x40U && offset < 0x50U) {
        if (!drop_tx && writes != drop_tx_write)
            REG(offset) = value;
        return;
    }
    assert(offset <= 0x0cU || offset == 0x18U || offset == 0x1cU || offset == 0x24U);
    if (offset == 0x24U || (offset == 0U && value == 1U)) {
        assert(!(REG(0x14) & 1U) && value == 1U);
        if (offset == 0x24U) {
            ++recoveries;
        } else {
            assert(REG(0) == 0 && REG(4) <= 1U);
            assert(REG(8) == 0x29U && REG(0x18) >= 1 && REG(0x18) <= 16);
            assert(REG(0x0c) + REG(0x18) <= 256);
            ++commands;
        }
        REG(0x14) = 1U;
        REG(0x20) = 0U;
        busy_reads = 1U;
        if (complete_while_masked) {
            assert(!REG(0x1c));
            advance_command();
            assert(REG(0x20) && irq_bus && !irq_bus->completed);
        }
    }
    REG(offset) = value;
    if (offset == 0x1cU && value && irq_bus && REG(0x20))
        on_i2c_irq(irq_bus);
}

void usleep(unsigned int usec)
{
    assert(usec == 1000 && REG(0x1c) == 1);
    ++sleeps;
    advance_command();
    if (irq_bus && REG(0x20))
        on_i2c_irq(irq_bus);
}

static void test_guards(void)
{
    u8 data = 0xa5;
    reset();
    assert(I2C_WYF_Finish(BASE, NULL, 0) == I2C_WYF_NO_RESULT);
    assert(I2C_WYF_Read8(BASE, 0x29, 0, NULL, 1) == I2C_WYF_INVALID);
    assert(I2C_WYF_Read8(BASE, 0x29, 0, &data, 0) == I2C_WYF_INVALID);
    assert(I2C_WYF_Write8(BASE, 0x80, 0, 0, 1) == I2C_WYF_INVALID);
    assert(I2C_WYF_Write(BASE, 0x29, 0, NULL, 1, 2) == I2C_WYF_INVALID);
    assert(I2C_WYF_StartRead(BASE, 0x29, 0, 0) == I2C_WYF_INVALID);
    assert(I2C_WYF_StartRead(BASE, 0x29, 0, 17) == I2C_WYF_INVALID);
    assert(I2C_WYF_StartWrite(BASE, 0x29, 0, &data, UINT32_MAX) == I2C_WYF_INVALID);
    assert(I2C_WYF_Read(BASE, 0x29, 0xff, &data, 2, 1) == I2C_WYF_INVALID);
    assert(I2C_WYF_Recover(BASE, 0) == I2C_WYF_INVALID);
    REG(0x2c) = 0; /* A previous bitstream must not receive v2 commands. */
    assert(I2C_WYF_StartRead(BASE, 0x29, 0, 1) == I2C_WYF_INCOMPATIBLE);
    assert(I2C_WYF_StartRecover(BASE) == I2C_WYF_INCOMPATIBLE);
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    REG(0x2c) = 0x00020000U;
    REG(0x14) = 1U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0, &data, 2) == I2C_WYF_BUSY);
    assert(I2C_WYF_StartRecover(BASE) == I2C_WYF_BUSY);
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    assert(data == 0xa5 && !writes && !rx_reads);
}

static void test_selftest(void)
{
    u32 saved[24];
    reset();
    REG(0) = REG(0x1c) = REG(0x20) = 1U;
    REG(0x14) = 6U;
    for (unsigned i = 0x40; i < 0x50; i += 4)
        REG(i) = 0x12345600U + i;
    memcpy(saved, regs, sizeof saved);
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_SUCCESS);
    assert(restore_mask == 0xfU && !memcmp(saved, regs, sizeof saved));
    drop_tx = 1;
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    assert(!memcmp(saved, regs, sizeof saved) && !commands && !recoveries);

    /* A bad snapshot cannot be detected by checking restoration against
     * that same snapshot. Flip each bit in each of the two TX reads. */
    for (unsigned n = 1; n <= 8; ++n) {
        for (unsigned bit = 0; bit < 32; ++bit) {
            reset();
            memcpy(regs, saved, sizeof saved);
            corrupt_snapshot_at = n;
            snapshot_flip = 1U << bit;
            assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
            assert(snapshot_reads >= n && !writes && !memcmp(saved, regs, sizeof saved));
        }
    }

    /* Drop one write at a time. Even a failed pattern comparison must
     * still restore and verify all words, including those after a fault. */
    for (unsigned n = 12; n > 0; --n) {
        reset();
        memcpy(regs, saved, sizeof saved);
        drop_tx_write = n;
        assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
        assert(writes == 12 && restore_mask == 0xfU && !commands && !recoveries);
        if (n > 8) {
            unsigned index = 0x40U / 4U + n - 9U;
            assert(regs[index] != saved[index]);
            regs[index] = saved[index]; /* Exclude only the lost restore. */
        }
        assert(!memcmp(saved, regs, sizeof saved));
    }
    reset();
    memcpy(regs, saved, sizeof saved);
    corrupt_restore_at = 0x40U;
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    assert(restore_mask == 0xfU && !memcmp(saved, regs, sizeof saved));
}

static void test_payload(void)
{
    const u8 tx[] = {0, 0x01,0x02,0x03,0x84, 0x11,0x12,0x13,0x94,
                         0x21,0x22,0x23,0xa4, 0x31,0x32,0x33,0xb4};
    u8 rx[18];
    reset();
    assert(I2C_WYF_Write(BASE, 0x29, 0xf0, tx + 1, 16, 2) == 0);
    assert(REG(4) == 0 && REG(0x0c) == 0xf0 && REG(0x18) == 16);
    assert(REG(0x40) == 0x84030201U && REG(0x44) == 0x94131211U);
    assert(REG(0x48) == 0xa4232221U && REG(0x4c) == 0xb4333231U);
    assert(I2C_WYF_Write(BASE, 0x29, 0x50, tx + 1, 5, 2) == 0);
    assert(REG(0x18) == 5 && REG(0x44) == 0x11);
    assert(I2C_WYF_Write8(BASE, 0x29, 0xff, 0xab, 2) == 0);
    assert(REG(0x18) == 1 && REG(0x40) == 0xab);
    REG(0x50) = 0x84030201U;
    REG(0x54) = 0x94131211U;
    REG(0x58) = 0xa4232221U;
    REG(0x5c) = 0xb4333231U;
    for (u32 n = 1; n <= 16; ++n) {
        memset(rx, 0xcc, sizeof rx);
        rx_reads = 0;
        assert(I2C_WYF_Read(BASE, 0x29, 0x14, rx + 1, n, 2) == 0);
        assert(REG(4) == 1 && REG(0x0c) == 0x14 && REG(0x18) == n);
        assert(!memcmp(tx + 1, rx + 1, n) && rx_reads == (n + 3U) / 4U);
        assert(rx[0] == 0xcc && rx[n + 1] == 0xcc);
    }
    assert(commands == 19);
}

static void test_completion(void)
{
    u8 data[2] = {0xa5, 0x5a};
    reset();
    I2C_WYF_SetIrqEnabled(BASE, 1);
    assert(REG(0x1c) == 1);
    REG(0x50) = 0x2c01U;
    assert(I2C_WYF_StartRead(BASE, 0x29, 0x1e, 2) == 0);
    assert(!I2C_WYF_IrqPending(BASE));
    assert(I2C_WYF_Finish(BASE, data, 2) == I2C_WYF_BUSY);
    assert(I2C_WYF_IrqPending(BASE));
    I2C_WYF_IrqAck(BASE);
    assert(!I2C_WYF_IrqPending(BASE));
    assert(I2C_WYF_Finish(BASE, NULL, 0) == I2C_WYF_INVALID);
    assert(I2C_WYF_Finish(BASE, data, 1) == I2C_WYF_INVALID);
    assert(I2C_WYF_Finish(BASE, data, 0) == I2C_WYF_INVALID && !rx_reads);
    assert(I2C_WYF_Finish(BASE, data, 2) == 0 && data[0] == 1 && data[1] == 0x2c);
    assert(I2C_WYF_StartWrite(BASE, 0x29, 0x50, data, 2) == 0);
    assert(I2C_WYF_Finish(BASE, NULL, 0) == I2C_WYF_BUSY);
    assert(I2C_WYF_Finish(BASE, data, 2) == I2C_WYF_INVALID);
    assert(I2C_WYF_Finish(BASE, NULL, 0) == 0);
    I2C_WYF_SetIrqEnabled(BASE, 0);
    assert(!REG(0x1c) && I2C_WYF_IrqPending(BASE));
}

static void test_errors(void)
{
    u8 data = 0xa5;
    reset();
    outcome = 6U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0xc0, &data, 2) == I2C_WYF_NACK);
    outcome = 10U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0xc0, &data, 2) == I2C_WYF_BUS_TIMEOUT);
    outcome = 18U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0xc0, &data, 2) == I2C_WYF_LINE_ERROR);
    assert(!recoveries && I2C_WYF_Recover(BASE, 2) == I2C_WYF_LINE_ERROR);
    outcome = 2U;
    assert(I2C_WYF_Recover(BASE, 2) == 0 && recoveries == 2);
    outcome = 1U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0xc0, &data, 3) == I2C_WYF_POLL_TIMEOUT);
    assert(I2C_WYF_Write8(BASE, 0x29, 0, 1, 3) == I2C_WYF_BUSY);
    assert(data == 0xa5 && !rx_reads && commands == 4);
    REG(0x14) = 6U;
    REG(0x50) = 0xee;
    outcome = 2U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0xc0, &data, 2) == 0);
    assert(data == 0xee && rx_reads == 1);
}

static void test_irq_demo(void)
{
    IrqTransfer bus = { BASE, 0 };
    u8 data[3] = {0};
    reset();
    irq_bus = &bus;
    on_i2c_irq(&bus); /* A spurious interrupt must not complete the request. */
    assert(!bus.completed);
    assert(transfer_irq(&bus, 0x29, 0xc0, data, data, 3, 5) == I2C_WYF_INVALID);
    REG(0x50) = 0x10aaee;
    complete_while_masked = 1;
    assert(transfer_irq(&bus, 0x29, 0xc0, NULL, data, 3, 5) == 0);
    assert(!sleeps && data[0] == 0xee && data[1] == 0xaa && data[2] == 0x10);
    assert(!REG(0x1c) && !REG(0x20));
    complete_while_masked = 0;
    assert(transfer_irq(&bus, 0x29, 0x50, data, NULL, 3, 5) == 0);
    assert(sleeps == 1 && REG(0x40) == 0x10aaee && !REG(0x20));
    outcome = 6;
    assert(transfer_irq(&bus, 0x29, 0xc0, NULL, data, 3, 5) == I2C_WYF_NACK);
    irq_bus = NULL; /* GIC misconfigured: completion remains pending. */
    outcome = 2;
    memset(data, 0xa5, sizeof data);
    assert(transfer_irq(&bus, 0x29, 0xc0, NULL, data, 3, 5) == I2C_WYF_POLL_TIMEOUT);
    assert(sleeps == 7 && !REG(0x1c) && REG(0x14) == 2 && REG(0x20));
    assert(data[0] == 0xa5 && rx_reads == 1 && commands == 4);
    on_i2c_irq(&bus); /* Delayed GIC delivery while masked must not ACK. */
    assert(!bus.completed && REG(0x20));

    irq_bus = &bus;
    outcome = 1; /* A new START drops old pending. This transfer stays busy. */
    assert(transfer_irq(&bus, 0x29, 0xc0, NULL, data, 3, 5) == I2C_WYF_POLL_TIMEOUT);
    assert(sleeps == 12 && !REG(0x1c) && REG(0x14) == 1 && !REG(0x20));
    assert(transfer_irq(&bus, 0x29, 0xc0, NULL, data, 3, 5) == I2C_WYF_BUSY);
    assert(data[0] == 0xa5 && rx_reads == 1 && commands == 5 && !recoveries);
}

int main(void)
{
    test_guards();
    test_selftest();
    test_payload();
    test_completion();
    test_errors();
    test_irq_demo();
    puts("PASS: AXI driver bounds, 1..16 bytes, TX snapshot and restore, asynchronous completion, IRQ and recovery");
    return 0;
}
