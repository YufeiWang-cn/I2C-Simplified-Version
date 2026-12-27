/* Only the transport and delay are mocked. These synthetic register values
 * exercise the ST core's control flow without modelling optical accuracy. */
#include "sensor_model.h"
#include "i2c_wyf.h"
#include "sleep.h"
#include <assert.h>
#include <string.h>

SensorModel sensor, sensor_b;

static SensorModel *device(UINTPTR base)
{
    assert(base == SENSOR_BASE || base == SENSOR_B_BASE);
    return base == SENSOR_BASE ? &sensor : &sensor_b;
}

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void reset_device(SensorModel *s)
{
    memset(s, 0, sizeof *s);
    s->signal = 8U << 7;
    s->ambient = 16;
    s->version = I2C_WYF_VERSION_VALUE;
    s->distance_mm = 300;
    s->nvm_spads = 7; /* Seven non-aperture reference SPADs */
    s->regs[0][0xc0] = 0xee; /* Model ID */
    s->regs[0][0xc2] = 0x10; /* Revision */
    s->regs[1][0x91] = 0x3c; /* Stop variable */
    put16(&s->regs[1][0x84], 0x970a); /* Oscillator, Q4.12 MHz */
}

void sensor_reset(void)
{
    reset_device(&sensor);
    reset_device(&sensor_b);
}

int I2C_WYF_CheckVersion(UINTPTR base)
{
    SensorModel *s = device(base);
    ++s->version_checks;
    return s->version == I2C_WYF_VERSION_VALUE ? I2C_WYF_OK : I2C_WYF_INCOMPATIBLE;
}

int I2C_WYF_Recover(UINTPTR base, u32 polls)
{
    SensorModel *s = device(base);
    assert(polls);
    ++s->recoveries;
    return s->recover_error;
}

static void read_nvm(SensorModel *s)
{
    uint8_t *page = s->regs[7];
    ++s->nvm_reads;
    memset(&page[0x90], 0, 4);
    switch (page[0x94]) {
    case 0x6b: page[0x92] = s->nvm_spads; break;
    case 0x24:
    case 0x25:
        if (!s->spad_exact)
            memset(&page[0x90], 0xff, 4);
        else if (page[0x94] == 0x24)
            page[0x90] = 0x7f; /* Seventh SPAD is the last available. */
        break;
    case 0x7b: page[0x90] = 0x21; break; /* Module revision */
    }
    page[0x83] = !s->stuck_nvm;
}

/* This optional model applies the signed register offset once. Rounding
 * to the nearest mm (ties up) is a test convention, not an optical model. */
static uint16_t apply_offset(uint16_t mm, const uint8_t *regs)
{
    int32_t steps = ((regs[0x28] & 0x0f) << 8) | regs[0x29];
    if (steps >= 2048)
        steps -= 4096;
    int32_t corrected = ((int32_t)mm * 4 + steps + 2) / 4;
    if (corrected < 0)
        return 0;
    return corrected > UINT16_MAX ? UINT16_MAX : (uint16_t)corrected;
}

static void start_measurement(SensorModel *s)
{
    uint8_t *r = s->regs[0];
    uint16_t distance = s->distance_mm;
    uint16_t spads_q8 = 32U << 8;
    int invalid = s->invalid;
    s->start_polls = 0;
    r[0] = 0;
    r[0x13] = r[0x14] = 0;
    s->pending = 1;
    switch (r[1]) { /* SYSTEM_SEQUENCE_CONFIG */
    case 1:
        ++s->vhv;
        r[0xcb] = 0x2a;
        break;
    case 2:
        ++s->phase;
        r[0xee] = 0x07;
        break;
    case 0xc0: {
        /* Cross ST's 20 MCPS reference target at seven active SPADs. */
        unsigned count = 0;
        for (unsigned i = 0xb0; i <= 0xb5; ++i)
            for (unsigned bits = r[i]; bits; bits >>= 1)
                count += bits & 1U;
        uint16_t rate = (uint16_t)(count * 3U * 128U);
        if (s->spad_exact)
            rate = count == 7 ? 2560 : 2400;
        put16(&s->regs[1][0xb6], s->no_reference ? 0 : rate);
        ++s->spad_samples;
        break;
    }
    default:
        if (s->starts < s->sample_count) {
            distance = s->samples[s->starts];
            if (s->sample_spads_q8)
                spads_q8 = s->sample_spads_q8[s->starts];
        }
        if (s->apply_offset)
            distance = apply_offset(distance, r);
        ++s->starts;
        if (s->invalid_from && s->starts >= s->invalid_from)
            invalid = 1;
        break;
    }
    r[0x14] = (invalid ? 4 : 11) << 3; /* Signal fail or range complete */
    put16(&r[0x16], spads_q8);
    put16(&r[0x1a], s->signal);   /* Return signal, Q9.7 MCPS */
    put16(&r[0x1c], s->ambient);  /* Ambient signal, Q9.7 MCPS */
    put16(&r[0x1e], distance);
}

static int read_byte(SensorModel *s, u8 reg, u8 *value)
{
    if (s->fail_low_byte && s->page == 0 && reg == 0x1f)
        return I2C_WYF_NACK;

    uint8_t *r = s->regs[s->page];
    *value = reg == 0xff ? s->page : r[reg];
    if (s->page == 0 && s->corrupt_reg && s->corrupt_reg == reg)
        *value = s->corrupt_value;
    if (s->page == 0 && reg == 0 && s->pending) {
        ++s->start_polls;
        if (s->stuck_start || s->start_polls <= s->start_busy)
            *value = 1;
    }
    /* First poll sees busy. Subsequent polls see the latched result. */
    if (s->page == 0 && (reg == 0x13 || reg == 0x14) && s->pending && !s->stuck) {
        r[0x13] = s->range_error ? 0x0c : 4;
        r[0x14] |= 1;
        s->pending = 0;
    }
    return I2C_WYF_OK;
}

static int write_byte(SensorModel *s, u8 reg, u8 value)
{
    if (reg == 0xff) {
        if (value >= 8) return I2C_WYF_INVALID;
        s->page = value;
        return I2C_WYF_OK;
    }
    uint8_t *r = s->regs[s->page];
    r[reg] = value;
    if (s->page == 7 && reg == 0x83 && value == 0)
        read_nvm(s);
    if (s->page == 0 && reg == 0) {
        if (value & 1)
            start_measurement(s);
        else if (!value)
            s->pending = 0;
    }
    if (s->page == 0 && reg == 0x0b && (value & 3)) {
        ++s->clears;
        if (s->stuck_irq) return I2C_WYF_OK;
        if (value & 1) {
            r[0x13] &= 0xf8;
            r[0x14] &= 0xfe;
        }
        if (value & 2)
            r[0x13] &= 0xe7;
    }
    return I2C_WYF_OK;
}

static int transaction(SensorModel *s, u8 addr7, u8 reg, u32 count, u32 polls)
{
    assert(polls && addr7 == 0x29);
    assert(count > 0 && count <= I2C_WYF_MAX_BYTES && count <= 256U - reg);
    if (s->fail_at && s->reads + s->writes == s->fail_at)
        return I2C_WYF_NACK;
    if (s->reads == 1 && s->writes == 0 && s->probe_error)
        return s->probe_error;
    return s->io_error;
}

int I2C_WYF_Read(UINTPTR base, u8 addr7, u8 reg, u8 *data, u32 count, u32 polls)
{
    SensorModel *s = device(base);
    u8 bytes[I2C_WYF_MAX_BYTES];
    ++s->reads;
    int rc = transaction(s, addr7, reg, count, polls);
    if (rc)
        return rc;
    if (s->page == 0 && reg == 0x14 && count == 12)
        ++s->result_bursts;
    for (u32 i = 0; i < count; ++i) {
        rc = read_byte(s, (u8)(reg + i), &bytes[i]);
        if (rc)
            return rc;
    }
    memcpy(data, bytes, count);
    return I2C_WYF_OK;
}

int I2C_WYF_Write(UINTPTR base, u8 addr7, u8 reg, const u8 *data, u32 count, u32 polls)
{
    SensorModel *s = device(base);
    ++s->writes;
    int rc = transaction(s, addr7, reg, count, polls);
    if (rc)
        return rc;
    if (s->page == 0 && reg == 0x20 && count == 2 && (data[0] || data[1]))
        ++s->nonzero_xtalk_writes;
    for (u32 i = 0; i < count; ++i) {
        rc = write_byte(s, (u8)(reg + i), data[i]);
        if (rc)
            return rc;
    }
    return I2C_WYF_OK;
}

void usleep(unsigned int usec)
{
    (void)usec;
}
