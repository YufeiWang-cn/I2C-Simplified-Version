/* Exercise the ST platform layer independently of the sensor and AXI mock. */
#include "vl53l0x_api.h"
#include "i2c_wyf.h"
#include "sleep.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static u8 bank[256];
static unsigned transfers, bursts, fail_at, delays;
#define BASE ((UINTPTR)bank)

static int bus(UINTPTR base, u8 addr7, u32 polls)
{
    assert(base == BASE && addr7 == 0x29U && polls > 0U);
    ++transfers;
    return transfers == fail_at ? I2C_WYF_NACK : I2C_WYF_OK;
}

int I2C_WYF_Read(UINTPTR base, u8 addr7, u8 reg, u8 *data, u32 count, u32 polls)
{
    ++bursts;
    assert(count > 0 && count <= I2C_WYF_MAX_BYTES && count <= 256U - reg);
    for (u32 i = 0; i < count; ++i) {
        int rc = bus(base, addr7, polls);
        if (rc)
            return rc;
        /* Deliberately model partial updates to test the ST adapter. */
        data[i] = bank[reg + i];
    }
    return I2C_WYF_OK;
}

int I2C_WYF_Write(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count, u32 polls)
{
    ++bursts;
    assert(count > 0 && count <= I2C_WYF_MAX_BYTES && count <= 256U - reg);
    for (u32 i = 0; i < count; ++i) {
        int rc = bus(base, addr7, polls);
        if (rc)
            return rc;
        bank[reg + i] = data[i];
    }
    return I2C_WYF_OK;
}

void usleep(unsigned int usec)
{
    assert(usec == 1000U);
    ++delays;
}

static void test_registers(void)
{
    VL53L0X_Dev_t dev = { .base = BASE };
    uint8_t bytes[12], readback[12];
    uint16_t word;
    uint32_t dword;

    assert(VL53L0X_WrDWord(&dev, 0x20, 0x89ABCDEFU) == VL53L0X_ERROR_NONE);
    assert(bank[0x20] == 0x89 && bank[0x21] == 0xAB);
    assert(bank[0x22] == 0xCD && bank[0x23] == 0xEF);
    assert(VL53L0X_RdDWord(&dev, 0x20, &dword) == VL53L0X_ERROR_NONE);
    assert(dword == 0x89ABCDEFU);

    assert(VL53L0X_WrWord(&dev, 0xFE, 0xF123U) == VL53L0X_ERROR_NONE);
    assert(bank[0xFE] == 0xF1 && bank[0xFF] == 0x23);
    assert(VL53L0X_RdWord(&dev, 0xFE, &word) == VL53L0X_ERROR_NONE);
    assert(word == 0xF123U);
    assert(VL53L0X_UpdateByte(&dev, 0xFF, 0xF0, 0x05) == VL53L0X_ERROR_NONE);
    assert(bank[0xFF] == 0x25);

    for (unsigned i = 0; i < sizeof bytes; ++i)
        bytes[i] = (uint8_t)(i + 1U);
    unsigned before = bursts;
    assert(VL53L0X_WriteMulti(&dev, 0x14, bytes, 12) == VL53L0X_ERROR_NONE);
    assert(!memcmp(&bank[0x14], bytes, sizeof bytes));
    assert(VL53L0X_ReadMulti(&dev, 0x14, readback, 12) == VL53L0X_ERROR_NONE);
    assert(!memcmp(bytes, readback, sizeof bytes));
    assert(bursts == before + 2);
    assert(VL53L0X_PollingDelay(&dev) == VL53L0X_ERROR_NONE);
    assert(delays == 1 && dev.io_error == I2C_WYF_OK);
}

static void test_invalid(void)
{
    VL53L0X_Dev_t dev = { .base = BASE };
    unsigned before = transfers;
    uint8_t bytes[I2C_WYF_MAX_BYTES + 1] = {0};

    assert(VL53L0X_ReadMulti(&dev, 0, bytes, sizeof bytes) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_WriteMulti(&dev, 0xFD, bytes, 4) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_ReadMulti(&dev, 1, bytes, UINT32_MAX) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_ReadMulti(&dev, 0, bytes, 0) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_RdDWord(&dev, 0, NULL) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_RdByte(NULL, 0, bytes) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(VL53L0X_WrWord(&dev, 0xFF, 1) == VL53L0X_ERROR_INVALID_PARAMS);
    assert(transfers == before && dev.io_error == I2C_WYF_OK);
}

static void test_first_error(void)
{
    VL53L0X_Dev_t dev = { .base = BASE };
    VL53L0X_Dev_t other = { .base = BASE };
    uint8_t data[4] = {1, 2, 3, 4};
    const uint8_t zeroes[4] = {0};
    uint16_t word = 0xABCD;
    uint32_t dword = UINT32_MAX;

    fail_at = transfers + 3;
    assert(VL53L0X_ReadMulti(&dev, 0x20, data, 4) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(memcmp(data, zeroes, sizeof data) == 0);
    assert(VL53L0X_RdWord(&dev, 0x20, &word) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(VL53L0X_RdDWord(&dev, 0x20, &dword) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(word == 0 && dword == 0);
    assert(VL53L0X_WrByte(&dev, 0x20, 1) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(VL53L0X_PollingDelay(&dev) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(transfers == fail_at && dev.io_error == I2C_WYF_NACK);

    /* A failed multi-write cannot undo bytes already acknowledged. */
    fail_at = transfers + 2;
    assert(VL53L0X_WrDWord(&other, 0x40, 0xAABBCCDDU) == VL53L0X_ERROR_CONTROL_INTERFACE);
    assert(bank[0x40] == 0xAA && bank[0x41] == 0 && bank[0x42] == 0);
    assert(transfers == fail_at && other.io_error == I2C_WYF_NACK);
}

int main(void)
{
    test_registers();
    test_invalid();
    test_first_error();
    puts("PASS: VL53L0X burst transfers, byte order, bounds and first I/O error");
    return 0;
}
