#include "vl53l0x_filter.h"
#include <string.h>

void wyf_vl53l0x_filter_reset(VL53L0X_Context *ctx)
{
    memset(&ctx->history, 0, sizeof ctx->history);
}

int VL53L0X_SetFilter(VL53L0X_Context *ctx, const VL53L0X_FilterConfig *config)
{
    if (!ctx || !config)
        return I2C_WYF_INVALID;
    if (!ctx->ready)
        return VL53L0X_NOT_READY;
    switch (config->mode) {
    case VL53L0X_FILTER_OFF:
        break;
    case VL53L0X_FILTER_MEDIAN:
    case VL53L0X_FILTER_MEAN:
        if (!config->window || config->window > VL53L0X_MAX_WINDOW ||
            (config->mode == VL53L0X_FILTER_MEDIAN && !(config->window & 1U)))
            return I2C_WYF_INVALID;
        break;
    case VL53L0X_FILTER_EMA:
        if (!config->alpha_permille || config->alpha_permille > 1000U)
            return I2C_WYF_INVALID;
        break;
    case VL53L0X_FILTER_KALMAN:
        if (!config->process_mm2 || !config->noise_mm2)
            return I2C_WYF_INVALID;
        break;
    default:
        return I2C_WYF_INVALID;
    }
    ctx->filter = *config;
    wyf_vl53l0x_filter_reset(ctx);
    return I2C_WYF_OK;
}

/* Warm up with only the valid observations received so far. The two
 * central samples of an even-sized partial window are averaged. */
static u16 window_filter(VL53L0X_Context *ctx, u16 mm)
{
    uint16_t sorted[VL53L0X_MAX_WINDOW];
    unsigned size = ctx->filter.window;
    ctx->history.window[ctx->history.next] = mm;
    ctx->history.next = (ctx->history.next + 1U) % size;
    if (ctx->history.count < size)
        ++ctx->history.count;
    unsigned n = ctx->history.count;
    if (ctx->filter.mode == VL53L0X_FILTER_MEAN) {
        uint32_t sum = 0;
        for (unsigned i = 0; i < n; ++i)
            sum += ctx->history.window[i];
        return (u16)((sum + n / 2U) / n);
    }
    for (unsigned i = 0; i < n; ++i) {
        u16 value = ctx->history.window[i];
        unsigned j = i;
        while (j > 0 && sorted[j - 1] > value) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = value;
    }
    return (u16)((sorted[(n - 1U) / 2U] + sorted[n / 2U] + 1U) / 2U);
}

/* Both recursive filters store the estimate in Q16.16 mm, preserving
 * small changes even when successive integer outputs look identical. */
u16 wyf_vl53l0x_filter_update(VL53L0X_Context *ctx, u16 mm)
{
    const VL53L0X_FilterConfig *cfg = &ctx->filter;
    if (cfg->mode == VL53L0X_FILTER_OFF)
        return mm;
    if (cfg->mode == VL53L0X_FILTER_MEDIAN || cfg->mode == VL53L0X_FILTER_MEAN)
        return window_filter(ctx, mm);

    uint32_t measurement = (uint32_t)mm << 16;
    if (!ctx->history.count) {
        ctx->history.count = 1;
        ctx->history.estimate_q16 = measurement;
        ctx->history.variance_q16 = (uint32_t)cfg->noise_mm2 << 16;
        return mm;
    }

    uint64_t weight = cfg->alpha_permille, scale = 1000U;
    if (cfg->mode == VL53L0X_FILTER_KALMAN) {
        /* Scalar random walk with H = 1. K = (P+Q)/(P+Q+R), P' = K*R. */
        scale = 65536U;
        uint64_t predicted = ctx->history.variance_q16 + scale * cfg->process_mm2;
        uint64_t total = predicted + scale * cfg->noise_mm2;
        weight = (predicted * scale + total / 2U) / total;
        ctx->history.variance_q16 = (uint32_t)(weight * cfg->noise_mm2);
    }
    uint64_t sum = weight * measurement + (scale - weight) * ctx->history.estimate_q16;
    ctx->history.estimate_q16 = (uint32_t)((sum + scale / 2U) / scale);
    return (u16)((ctx->history.estimate_q16 + 0x8000U) >> 16);
}
