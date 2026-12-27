/* Run with both literal and expression-valued ST calibration thresholds. */
#include "vl53l0x.h"
#include "sensor_model.h"
#include "vl53l0x_api.h"
#include <assert.h>

static void check_boundary(int xtalk, int delta)
{
    const VL53L0X_Profile original = {7, 0, 500, 1093};
    VL53L0X_Profile saved = original;
    VL53L0X_Context ctx;
    uint16_t shots[50];
    int median = xtalk ? 560 : 100;
    sensor_reset();
    assert(VL53L0X_Open(&ctx, SENSOR_BASE, &original) == 0);

    /* Only the 40th shot can push the retained count from 39 to 40. */
    for (unsigned i = 0; i < 50; ++i)
        shots[i] = i < 39 ? median : i == 39 ? median + delta : 750;
    sensor.samples = shots;
    sensor.sample_count = 50;
    int rc = xtalk ? VL53L0X_XTalk(&ctx, 600, &saved)
                   : VL53L0X_Offset(&ctx, 100, &saved);
    assert(sensor.starts == 50);
    if (delta < -20 || delta > 20) {
        assert(rc == VL53L0X_CAL_FAILED && ctx.api_status == VL53L0X_ERROR_RANGE_ERROR);
        assert(saved.offset_um == original.offset_um && saved.xtalk_q16 == original.xtalk_q16);
    } else if (xtalk) {
        assert(rc == 0 && saved.offset_um == original.offset_um);
        assert(saved.xtalk_q16 == (delta > 0 ? 1079U : 1106U));
    } else {
        assert(rc == 0 && !saved.xtalk_q16);
        assert(saved.offset_um == (delta > 0 ? -500 : 500));
    }
}

int main(void)
{
    for (int xtalk = 0; xtalk <= 1; ++xtalk) {
        check_boundary(xtalk, 20);
        check_boundary(xtalk, -20);
        check_boundary(xtalk, 21);
        check_boundary(xtalk, -21);
    }
    return 0;
}
