/* Host-only BSP. The expected bus transactions are independent of BSP offsets. */
#include "i2c_wyf.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct operation {
    u8 read, reg, data;
    u32 result;
};

static struct operation script[8];
static unsigned count, issued, rx_reads;
static u32 regs[16];
static unsigned busy_polls;
static int drop_tx;
#define BASE ((UINTPTR)regs)

static void reset(void)
{
    assert(issued == count);
    memset(regs, 0, sizeof regs);
    count = issued = rx_reads = busy_polls = 0;
    drop_tx = 0;
}

static void expect(int read, u8 reg, u8 data, u32 status)
{
    assert(count < sizeof script / sizeof script[0]);
    script[count++] = (struct operation){ (u8)read, reg, data, status };
}

static void expect_read(u8 reg, u8 data)  { expect(1, reg, data, 2U); }
static void expect_write(u8 reg, u8 data) { expect(0, reg, data, 2U); }

u32 Xil_In32(UINTPTR address)
{
    UINTPTR offset = address - BASE;
    assert(offset < sizeof regs && offset % 4U == 0U);
    if (offset == 0x14U && busy_polls) {
        --busy_polls;
        return 1U;
    }
    if (offset == 0x28U)
        ++rx_reads;
    return regs[offset / 4U];
}

void Xil_Out32(UINTPTR address, u32 value)
{
    UINTPTR offset = address - BASE;
    assert(offset <= 0x10U && offset % 4U == 0U);
    if (offset == 0x10U && drop_tx)
        return;
    if (offset == 0U && value == 1U) {
        assert(regs[0] == 0U && issued < count);
        const struct operation *op = &script[issued++];
        assert(regs[1] == op->read && regs[2] == 0x29U && regs[3] == op->reg);
        if (op->read)
            regs[10] = op->data;
        else
            assert(regs[4] == op->data);
        busy_polls = 1U;
        regs[5] = op->result;
    }
    regs[offset / 4U] = value;
}

static void test_driver(void)
{
    u8 data = 0xA5U;
    reset();
    assert(I2C_WYF_Read8(BASE, 0x29, 0, NULL, 1) == I2C_WYF_INVALID);
    assert(I2C_WYF_Read8(BASE, 0x29, 0, &data, 0) == I2C_WYF_INVALID);
    assert(I2C_WYF_Write8(BASE, 0x80, 0, 0, 1) == I2C_WYF_INVALID);

    regs[5] = 1U;
    assert(I2C_WYF_Read8(BASE, 0x29, 0, &data, 2) == I2C_WYF_BUSY);
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    regs[5] = 0U;
    regs[0] = 1U;
    regs[4] = 0x67U;
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_SUCCESS);
    assert(regs[0] == 1U && regs[4] == 0x67U);
    drop_tx = 1;
    assert(I2C_WYF_Reg_SelfTest((void *)BASE) == XST_FAILURE);
    drop_tx = 0;

    expect(1, 0xC0, 0, 6U);
    assert(I2C_WYF_Read8(BASE, 0x29, 0xC0, &data, 2) == I2C_WYF_NACK);
    expect(1, 0xC0, 0, 10U);
    assert(I2C_WYF_Read8(BASE, 0x29, 0xC0, &data, 2) == I2C_WYF_BUS_TIMEOUT);
    expect(1, 0xC0, 0, 1U);
    assert(I2C_WYF_Read8(BASE, 0x29, 0xC0, &data, 3) == I2C_WYF_POLL_TIMEOUT);
    assert(I2C_WYF_Write8(BASE, 0x29, 0, 1, 3) == I2C_WYF_BUSY);
    assert(data == 0xA5U && rx_reads == 0U);

    regs[5] = 6U;  /* A previous failure must not poison the next result. */
    expect_read(0xC0, 0xEE);
    assert(I2C_WYF_Read8(BASE, 0x29, 0xC0, &data, 2) == I2C_WYF_OK);
    assert(data == 0xEEU && rx_reads == 1U);
}

int main(void)
{
    test_driver();
    expect_write(0x00, 0x01);
    assert(I2C_WYF_Write8(BASE, 0x29, 0x00, 0x01, 2) == I2C_WYF_OK);
    reset();
    puts("PASS: AXI register driver");
    return 0;
}
