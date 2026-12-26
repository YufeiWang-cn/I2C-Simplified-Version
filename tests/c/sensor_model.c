/* Only the transport and delay are mocked. These synthetic register values
 * exercise the ST core's control flow without modelling optical accuracy. */
#include "sensor_model.h"
#include "i2c_wyf.h"
#include "sleep.h"
#include <string.h>

SensorModel sensor;
static int pending;

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

void sensor_reset(void)
{
    memset(&sensor, 0, sizeof sensor);
    pending = 0;
    sensor.distance_mm = 300;
    sensor.regs[0][0xc0] = 0xee; /* Model ID */
    sensor.regs[0][0xc2] = 0x10; /* Revision */
    sensor.regs[1][0x91] = 0x3c; /* Stop variable */
    put16(&sensor.regs[1][0x84], 0x970a); /* Oscillator, Q4.12 MHz */
}

static void read_nvm(void)
{
    uint8_t *page = sensor.regs[7];
    ++sensor.nvm_reads;
    memset(&page[0x90], 0, 4);
    switch (page[0x94]) {
    case 0x6b: page[0x92] = 7; break; /* Seven non-aperture reference SPADs */
    case 0x24:
    case 0x25: memset(&page[0x90], 0xff, 4); break; /* All SPADs usable */
    case 0x7b: page[0x90] = 0x21; break; /* Module revision */
    }
    page[0x83] = !sensor.stuck_nvm;
}

static void start_measurement(void)
{
    uint8_t *r = sensor.regs[0];
    r[0] = sensor.stuck_start ? 1 : 0;
    r[0x13] = r[0x14] = 0;
    pending = 1;
    switch (r[1]) { /* SYSTEM_SEQUENCE_CONFIG */
    case 1:
        ++sensor.vhv;
        r[0xcb] = 0x2a;
        break;
    case 2:
        ++sensor.phase;
        r[0xee] = 0x07;
        break;
    case 0xc0: {
        /* Cross ST's 20 MCPS reference target at seven active SPADs. */
        unsigned count = 0;
        for (unsigned i = 0xb0; i <= 0xb5; ++i)
            for (unsigned bits = r[i]; bits; bits >>= 1)
                count += bits & 1U;
        put16(&sensor.regs[1][0xb6], (uint16_t)(count * 3U * 128U));
        ++sensor.spad_samples;
        break;
    }
    default:
        ++sensor.starts;
        break;
    }
    r[0x14] = (sensor.invalid ? 4 : 11) << 3; /* Signal fail or range complete */
    put16(&r[0x16], 32U << 8);  /* Effective SPAD count, Q8.8 */
    put16(&r[0x1a], 8U << 7);   /* Return signal, Q9.7 MCPS */
    put16(&r[0x1c], 16);        /* Ambient signal, Q9.7 MCPS */
    put16(&r[0x1e], sensor.distance_mm);
}

int I2C_WYF_Read8(UINTPTR base, u8 addr7, u8 reg, u8 *value, u32 polls)
{
    (void)base;
    ++sensor.reads;
    if (!polls || !value) return I2C_WYF_INVALID;
    if (addr7 != 0x29) return I2C_WYF_NACK;
    if (sensor.io_error) return sensor.io_error;
    if (sensor.fail_low_byte && sensor.page == 0 && reg == 0x1f)
        return I2C_WYF_NACK;

    uint8_t *r = sensor.regs[sensor.page];
    *value = reg == 0xff ? sensor.page : r[reg];
    /* First poll sees busy. Subsequent polls see the latched result. */
    if (sensor.page == 0 && (reg == 0x13 || reg == 0x14) && pending && !sensor.stuck) {
        r[0x13] = sensor.range_error ? 0x0c : 4;
        r[0x14] |= 1;
        pending = 0;
    }
    return I2C_WYF_OK;
}

int I2C_WYF_Write8(UINTPTR base, u8 addr7, u8 reg, u8 value, u32 polls)
{
    (void)base;
    ++sensor.writes;
    if (!polls) return I2C_WYF_INVALID;
    if (addr7 != 0x29) return I2C_WYF_NACK;
    if (sensor.io_error) return sensor.io_error;
    if (reg == 0xff) {
        if (value >= 8) return I2C_WYF_INVALID;
        sensor.page = value;
        return I2C_WYF_OK;
    }
    uint8_t *r = sensor.regs[sensor.page];
    r[reg] = value;
    if (sensor.page == 7 && reg == 0x83 && value == 0)
        read_nvm();
    if (sensor.page == 0 && reg == 0 && (value & 1))
        start_measurement();
    if (sensor.page == 0 && reg == 0x0b && (value & 1)) {
        ++sensor.clears;
        if (sensor.stuck_irq) return I2C_WYF_OK;
        r[0x13] = 0;
        r[0x14] &= 0xfe;
    }
    return I2C_WYF_OK;
}

void usleep(unsigned int usec)
{
    sensor.sleep_us += usec;
}
