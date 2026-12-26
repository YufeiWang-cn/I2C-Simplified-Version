/* Host-only BSP. The expected bus transactions are independent of BSP offsets. */
#include "vl53l0x.h"
#include "sleep.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct operation {
    u8 read, reg, data;
    u32 result;
};

static struct operation script[300];
static unsigned count, issued, waits, rx_reads;
static u32 regs[16];
static unsigned busy_polls;
static int drop_tx;
#define BASE ((UINTPTR)regs)

static void reset(void)
{
    assert(issued == count);
    memset(regs, 0, sizeof regs);
    count = issued = waits = rx_reads = busy_polls = 0;
    drop_tx = 0;
}

static void expect(int read, u8 reg, u8 data, u32 status)
{
    assert(count < sizeof script / sizeof script[0]);
    script[count++] = (struct operation){ (u8)read, reg, data, status };
}

static void expect_read(u8 reg, u8 data)  { expect(1, reg, data, 2U); }
static void expect_write(u8 reg, u8 data) { expect(0, reg, data, 2U); }

void usleep(unsigned int usec)
{
    assert(usec == 1000U);
    ++waits;
}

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

static void expect_clear(u8 remaining)
{
    expect_write(0x0B, 1);
    expect_write(0x0B, 0);
    expect_read(0x13, remaining);
}

static void expect_sample(u8 status)
{
    expect_write(0x00, 1);
    expect_read(0x00, 1);
    expect_read(0x00, 0);
    expect_read(0x13, 0);
    expect_read(0x13, 4);
    expect_read(0x14, status);
}

static void test_sensor(void)
{
    u16 mm = 0;
    reset();
    expect_read(0xC0, 0x00);
    assert(VL53L0X_Init(BASE) == VL53L0X_BAD_ID);
    expect_read(0xC0, 0xEE);
    expect_write(0x0A, 4);
    expect_clear(0);
    assert(VL53L0X_Init(BASE) == I2C_WYF_OK);
    assert(VL53L0X_ReadSingle(BASE, NULL) == I2C_WYF_INVALID);

    expect_sample(0x59);
    expect_read(0x1E, 1);
    expect_read(0x1F, 0x2C);
    expect_clear(0);
    assert(VL53L0X_ReadSingle(BASE, &mm) == I2C_WYF_OK);
    assert(mm == 300U && waits == 3U);

    expect_sample(0x21);
    expect_clear(0);
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300U);

    /* A simultaneous interrupt error takes priority over new sample ready. */
    expect_write(0x00, 1);
    expect_read(0x00, 0);
    expect_read(0x13, 0x0C);
    expect_clear(0);
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300U);

    expect_sample(0x59);
    expect_read(0x1E, 0x02);
    expect(1, 0x1F, 0, 6U);
    assert(VL53L0X_ReadSingle(BASE, &mm) == I2C_WYF_NACK);
    assert(mm == 300U);

    reset();
    expect_sample(0x59);
    expect_read(0x1E, 0x02);
    expect_read(0x1F, 0x01);
    expect_clear(4);
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_IRQ_STUCK);
    assert(mm == 300U);

    reset();
    expect_write(0x00, 1);
    expect_read(0x00, 0);
    for (unsigned i = 1; i < 250; ++i)
        expect_read(0x13, 0);
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    assert(mm == 300U && waits == 250U);

    reset();
    expect_write(0x00, 1);
    for (unsigned i = 0; i < 250; ++i)
        expect_read(0x00, 1);
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    assert(mm == 300U && waits == 250U);
    reset();
}

int main(void)
{
    test_driver();
    test_sensor();
    puts("PASS: AXI register driver and VL53L0X single-shot demo");
    return 0;
}
