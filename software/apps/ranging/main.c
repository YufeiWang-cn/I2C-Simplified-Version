#include "vl53l0x.h"
#include "board_config.h"
#include "sleep.h"
#include "xparameters.h"
#include "xil_printf.h"

#ifndef I2C_WYF_BASEADDR
#define I2C_WYF_BASEADDR XPAR_I2C_WYF_0_S00_AXI_BASEADDR
#endif

#if defined(WYF_PROFILE) && (WYF_MODE) != WYF_OFFSET
static const VL53L0X_Profile saved = WYF_PROFILE;
#define PRIMARY_PROFILE (&saved)
#else
#define PRIMARY_PROFILE NULL
#endif

static int report_failure(int index, const VL53L0X_Context *ctx, int rc)
{
    xil_printf("sensor=%d failed at %s (rc=%d, ST=%d). Check setup and reset.\r\n",
               index, ctx->step, rc, ctx->api_status);
    return 1;
}

#if (WYF_MODE) == WYF_RANGE

static const VL53L0X_FilterConfig filter = {
    WYF_FILTER_MODE, WYF_FILTER_WINDOW, WYF_EMA_PERMILLE,
    WYF_KALMAN_Q_MM2, WYF_KALMAN_R_MM2
};

#if defined(WYF_SECOND_BASEADDR) && defined(WYF_SECOND_PROFILE)
static const VL53L0X_Profile second_saved = WYF_SECOND_PROFILE;
#define SECOND_PROFILE (&second_saved)
#else
#define SECOND_PROFILE NULL
#endif

static const struct {
    UINTPTR base;
    const VL53L0X_Profile *saved;
} buses[] = {
    { I2C_WYF_BASEADDR, PRIMARY_PROFILE },
#ifdef WYF_SECOND_BASEADDR
    { WYF_SECOND_BASEADDR, SECOND_PROFILE },
#endif
};

enum { SENSOR_COUNT = sizeof buses / sizeof buses[0] };
static VL53L0X_Context sensors[SENSOR_COUNT];

int main(void)
{
    int active = 0;
    /* Terminate any interrupted UART line before even the first failure. */
    xil_printf("!WYF_RANGE\r\n");
#ifdef WYF_SECOND_BASEADDR
    if (buses[0].base == buses[1].base) {
        xil_printf("sensor=1 failed at configuration (duplicate AXI base)\r\n");
        return 1;
    }
#endif
    for (int i = 0; i < SENSOR_COUNT; ++i) {
        VL53L0X_Context *ctx = &sensors[i];
        int rc = VL53L0X_Open(ctx, buses[i].base, buses[i].saved);
        if (rc != I2C_WYF_OK) {
            report_failure(i, ctx, rc);
            continue;
        }
        if (VL53L0X_SetFilter(ctx, &filter) != I2C_WYF_OK) {
            xil_printf("sensor=%d failed at filter configuration\r\n", i);
            return 1;
        }
        ++active;
        xil_printf("sensor=%d ready ID=0xEE recovered=%d\r\n", i, (int)ctx->recovered);
    }
    if (!active)
        return 1;
    xil_printf("sensor,raw_mm,filtered_mm\r\n");
    while (active) {
        /* Sample sequentially so the two emitters do not fire together. */
        for (int i = 0; i < SENSOR_COUNT; ++i) {
            VL53L0X_Context *ctx = &sensors[i];
            VL53L0X_Reading sample;
            if (!ctx->ready)
                continue;
            int rc = VL53L0X_Sample(ctx, &sample);
            if (rc == I2C_WYF_OK)
                xil_printf("%d,%d,%d\r\n", i, (int)sample.raw_mm, (int)sample.filtered_mm);
            else if (rc == VL53L0X_INVALID_RANGE)
                xil_printf("sensor=%d invalid RangeStatus=%d\r\n", i, ctx->range_status);
            else {
                report_failure(i, ctx, rc);
                /* The library can leave a recoverable context ready.
                 * This demo retires a failed channel until the next boot. */
                ctx->ready = 0;
                --active;
            }
        }
        if (active && (WYF_SAMPLE_GAP_MS) != 0)
            usleep((WYF_SAMPLE_GAP_MS) * 1000U);
    }
    return 1;
}

#else

int main(void)
{
    static VL53L0X_Context ctx;
    VL53L0X_Profile result;
    int rc;
    /* A bare newline could turn a truncated distance into a valid sample.
     * Mark the old line as interrupted before any prompt or failure. */
    xil_printf("!WYF_CAL\r\n");
    rc = VL53L0X_Open(&ctx, I2C_WYF_BASEADDR, PRIMARY_PROFILE);
    if (rc != I2C_WYF_OK)
        return report_failure(0, &ctx, rc);
#if (WYF_MODE) == WYF_OFFSET
    xil_printf("White target at %d mm. Keep still.\r\n", (int)(WYF_OFFSET_MM));
    rc = VL53L0X_Offset(&ctx, WYF_OFFSET_MM, &result);
#else
    xil_printf("Grey target at %d mm. Keep still.\r\n", (int)(WYF_XTALK_MM));
    rc = VL53L0X_XTalk(&ctx, WYF_XTALK_MM, &result);
#endif
    if (rc != I2C_WYF_OK)
        return report_failure(0, &ctx, rc);
    xil_printf("#define WYF_PROFILE { %d, %d, %d, %d }\r\n",
               (int)result.spads, (int)result.aperture,
               (int)result.offset_um, (int)result.xtalk_q16);
    return 0;
}

#endif
