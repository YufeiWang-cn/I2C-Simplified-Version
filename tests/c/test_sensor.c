/* Link the actual ST core and board adapter. Only the I2C device is modelled. */
#include "vl53l0x.h"
#include "sensor_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define BASE ((UINTPTR)0x40000000U)

static unsigned word(unsigned reg)
{
    return (sensor.regs[0][reg] << 8) | sensor.regs[0][reg + 1U];
}

static void boot(void)
{
    sensor_reset();
    assert(VL53L0X_Init(BASE) == 0);
    assert(sensor.page == 0 && sensor.nvm_reads >= 3 && sensor.spad_samples > 0);
    assert(sensor.vhv && sensor.phase && sensor.regs[0][0x0a] == 4);
    assert(sensor.regs[0][1] == 0xe8);
}

static void test_ranging(void)
{
    u16 mm = 9;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_NOT_READY);
    boot();
    unsigned phase = sensor.phase, vhv = sensor.vhv;
    assert(VL53L0X_RefreshReference(BASE) == 0);
    assert(sensor.phase == phase + 1 && sensor.vhv == vhv + 1);
    assert(VL53L0X_ReadSingle(BASE, NULL) == I2C_WYF_INVALID);
    assert(VL53L0X_ReadSingle(BASE + 4, &mm) == VL53L0X_NOT_READY);
    assert(VL53L0X_ReadSingle(BASE, &mm) == 0 && mm == 300);
    assert(sensor.regs[1][0x91] == 0x3c && sensor.regs[0][0x13] == 0);
    sensor.invalid = 1;
    sensor.distance_mm = 600;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300 && VL53L0X_LastRangeStatus() == 2);
    sensor.invalid = 0;
    sensor.range_error = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_INVALID_RANGE);
    assert(mm == 300 && sensor.regs[0][0x13] == 0);
    sensor.range_error = 0;
    assert(VL53L0X_ReadSingle(BASE, &mm) == 0 && mm == 600);
    sensor.stuck = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    assert(mm == 600 && VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_NOT_READY);
    boot();
    sensor.stuck_start = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_TIMEOUT);
    boot();
    sensor.fail_low_byte = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == I2C_WYF_NACK && mm == 600);
    boot();
    sensor.stuck_irq = 1;
    assert(VL53L0X_ReadSingle(BASE, &mm) == VL53L0X_IRQ_STUCK && mm == 600);
}

static void test_factory_calibration(void)
{
    VL53L0X_Profile saved, full;
    boot();
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &full) == VL53L0X_NOT_READY);
    assert(VL53L0X_CalibrateOffset(BASE, 0, &saved) == I2C_WYF_INVALID);
    assert(VL53L0X_CalibrateOffset(BASE, 100, NULL) == I2C_WYF_INVALID);
    sensor.distance_mm = 97;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == 0);
    assert(sensor.starts == 50 && saved.spads == 7 && !saved.aperture);
    assert(saved.offset_um == 3000 && saved.xtalk_q16 == 0 && word(0x28) == 12);

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == 0);
    assert(sensor.spad_samples == 0 && sensor.vhv && sensor.phase);
    assert(word(0x28) == 12 && word(0x20) == 0);
    sensor.distance_mm = 560;
    assert(VL53L0X_CalibrateXTalk(BASE, 600, &full) == 0);
    assert(sensor.starts == 50 && full.xtalk_q16 == 1093 && full.offset_um == 3000);

    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &full) == 0);
    assert(word(0x20) == (full.xtalk_q16 >> 3) && word(0x28) == 12);
    sensor.distance_mm = 104;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == 0);
    assert(saved.offset_um == -4000 && !saved.xtalk_q16 && word(0x20) == 0);
    assert(word(0x28) == 4096 - 16);

    /* 50 * 1490 exceeds a 16-bit accumulator. */
    sensor.distance_mm = 1490;
    assert(VL53L0X_CalibrateOffset(BASE, 1500, &saved) == 0);
    assert(saved.offset_um == 10000);
    sensor.distance_mm = 1500;
    assert(VL53L0X_CalibrateXTalk(BASE, 1500, &full) == VL53L0X_CAL_FAILED);
    assert(full.xtalk_q16 == 1093);
    boot();
    sensor.invalid = 1;
    assert(VL53L0X_CalibrateOffset(BASE, 100, &saved) == VL53L0X_CAL_FAILED);
    assert(saved.offset_um == 10000);
    saved.spads = 0;
    sensor_reset();
    assert(VL53L0X_InitWithProfile(BASE, &saved) == VL53L0X_BAD_PROFILE);
    assert(sensor.reads == 0 && sensor.writes == 0);
}

static void test_init_errors(void)
{
    sensor_reset();
    sensor.regs[0][0xc0] = 0;
    assert(VL53L0X_Init(BASE) == VL53L0X_BAD_ID && !sensor.writes);
    sensor_reset();
    sensor.io_error = I2C_WYF_NACK;
    assert(VL53L0X_Init(BASE) == I2C_WYF_NACK);
    sensor_reset();
    sensor.stuck_nvm = 1;
    assert(VL53L0X_Init(BASE) == VL53L0X_TIMEOUT);
    assert(!strcmp(VL53L0X_LastStep(), "StaticInit"));
    sensor_reset();
    sensor.stuck = 1;
    assert(VL53L0X_Init(BASE) == VL53L0X_TIMEOUT);
    assert(!sensor.starts);
}

int main(void)
{
    test_ranging();
    test_factory_calibration();
    test_init_errors();
    puts("PASS: ST core boot, SPAD, VHV/phase, offset, crosstalk, restore and failures");
    return 0;
}
