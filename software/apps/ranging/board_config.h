#ifndef WYF_BOARD_CONFIG_H
#define WYF_BOARD_CONFIG_H

#include <stdint.h>
#include "vl53l0x.h"

/* Change only for a controlled calibration run. Always cold boot the sensor. */
#define WYF_RANGE  0
#define WYF_OFFSET 1
#define WYF_XTALK  2

#ifndef WYF_MODE
#define WYF_MODE WYF_RANGE
#endif

#ifndef WYF_OFFSET_MM
#define WYF_OFFSET_MM 100
#endif
#ifndef WYF_XTALK_MM
#define WYF_XTALK_MM 0  /* Must come from measurements with the final cover. */
#endif

/* Ranging only. This delay follows a full pass over the active sensors.
 * The sampling period also includes measuring, I2C and UART time. */
#ifndef WYF_SAMPLE_GAP_MS
#define WYF_SAMPLE_GAP_MS 100
#endif
#ifndef WYF_FILTER_MODE
#define WYF_FILTER_MODE VL53L0X_FILTER_MEDIAN
#endif
#ifndef WYF_FILTER_WINDOW
#define WYF_FILTER_WINDOW 5  /* Median needs an odd window. */
#endif
#ifndef WYF_EMA_PERMILLE
#define WYF_EMA_PERMILLE 250
#endif
#ifndef WYF_KALMAN_Q_MM2
#define WYF_KALMAN_Q_MM2 4
#endif
#ifndef WYF_KALMAN_R_MM2
#define WYF_KALMAN_R_MM2 25
#endif

/* Optional second AXI IP on separate SCL/SDA pins. Both devices use 0x29.
 * To calibrate sensor 1, use its base as I2C_WYF_BASEADDR in a dedicated
 * calibration run and store its result separately as WYF_SECOND_PROFILE.
 */
// #define WYF_SECOND_BASEADDR XPAR_I2C_WYF_1_S00_AXI_BASEADDR

/* Paste the single #define WYF_PROFILE line printed by the calibration run
 * below. Replace it after crosstalk calibration. Never share between units. */

/* The preprocessor treats C enum names as zero, so prove that its mode
 * selection matches the C expression before building.
 * Validate the other settings in C, before narrowing or scaling. File-scope
 * array bounds are compile-time assertions on C99 toolchains. OR with zero
 * requires integer operands, so a float cannot silently lose its fraction. */
enum { WYF_SELECTED_MODE = (WYF_MODE) };
#define WYF_CHECK_RANGE(name, low, high) \
    typedef char name##_out_of_range[ \
        ((uintmax_t)((name) | 0) - (low) <= (high) - (low)) ? 1 : -1]

#if (WYF_MODE) == WYF_XTALK
#define WYF_BUILD_MODE WYF_XTALK
#ifndef WYF_PROFILE
#error "Run offset calibration and supply WYF_PROFILE first"
#endif
WYF_CHECK_RANGE(WYF_XTALK_MM, 1, 2000);
#elif (WYF_MODE) == WYF_OFFSET
#define WYF_BUILD_MODE WYF_OFFSET
WYF_CHECK_RANGE(WYF_OFFSET_MM, 1, 2000);
#elif (WYF_MODE) == WYF_RANGE
#define WYF_BUILD_MODE WYF_RANGE
WYF_CHECK_RANGE(WYF_FILTER_MODE, 0, VL53L0X_FILTER_KALMAN);
WYF_CHECK_RANGE(WYF_SAMPLE_GAP_MS, 0, UINT32_MAX / 1000U);
WYF_CHECK_RANGE(WYF_FILTER_WINDOW, 1, 15);
WYF_CHECK_RANGE(WYF_EMA_PERMILLE, 1, 1000);
WYF_CHECK_RANGE(WYF_KALMAN_Q_MM2, 1, 65535);
WYF_CHECK_RANGE(WYF_KALMAN_R_MM2, 1, 65535);
#else
#error "Unknown WYF_MODE"
#endif

typedef char WYF_MODE_mismatch[(WYF_SELECTED_MODE == WYF_BUILD_MODE) ? 1 : -1];
#undef WYF_CHECK_RANGE

/* Compare the application value with a wide evaluation too, even when
 * both results would fit. Mirror filter enum names only for this check. */
enum {
    WYF_C_OFF = VL53L0X_FILTER_OFF, WYF_C_MEDIAN = VL53L0X_FILTER_MEDIAN,
    WYF_C_MEAN = VL53L0X_FILTER_MEAN, WYF_C_EMA = VL53L0X_FILTER_EMA,
    WYF_C_KALMAN = VL53L0X_FILTER_KALMAN
};
#define VL53L0X_FILTER_OFF 0
#define VL53L0X_FILTER_MEDIAN 1
#define VL53L0X_FILTER_MEAN 2
#define VL53L0X_FILTER_EMA 3
#define VL53L0X_FILTER_KALMAN 4
typedef char WYF_filter_enum_changed[
    (VL53L0X_FILTER_OFF == WYF_C_OFF && VL53L0X_FILTER_MEDIAN == WYF_C_MEDIAN &&
     VL53L0X_FILTER_MEAN == WYF_C_MEAN && VL53L0X_FILTER_EMA == WYF_C_EMA &&
     VL53L0X_FILTER_KALMAN == WYF_C_KALMAN) ? 1 : -1];

#if WYF_BUILD_MODE == WYF_XTALK
#define WYF_INPUT WYF_XTALK_MM
#define WYF_DIAGNOSTIC WYF_XTALK_MM_out_of_range_wide
#include "board_value.h"
#elif WYF_BUILD_MODE == WYF_OFFSET
#define WYF_INPUT WYF_OFFSET_MM
#define WYF_DIAGNOSTIC WYF_OFFSET_MM_out_of_range_wide
#include "board_value.h"
#elif WYF_BUILD_MODE == WYF_RANGE
#define WYF_INPUT WYF_FILTER_MODE
#define WYF_DIAGNOSTIC WYF_FILTER_MODE_out_of_range_wide
#include "board_value.h"
#define WYF_INPUT WYF_SAMPLE_GAP_MS
#define WYF_DIAGNOSTIC WYF_SAMPLE_GAP_MS_out_of_range_wide
#include "board_value.h"
#define WYF_INPUT WYF_FILTER_WINDOW
#define WYF_DIAGNOSTIC WYF_FILTER_WINDOW_out_of_range_wide
#include "board_value.h"
#define WYF_INPUT WYF_EMA_PERMILLE
#define WYF_DIAGNOSTIC WYF_EMA_PERMILLE_out_of_range_wide
#include "board_value.h"
#define WYF_INPUT WYF_KALMAN_Q_MM2
#define WYF_DIAGNOSTIC WYF_KALMAN_Q_MM2_out_of_range_wide
#include "board_value.h"
#define WYF_INPUT WYF_KALMAN_R_MM2
#define WYF_DIAGNOSTIC WYF_KALMAN_R_MM2_out_of_range_wide
#include "board_value.h"
#endif

#undef VL53L0X_FILTER_OFF
#undef VL53L0X_FILTER_MEDIAN
#undef VL53L0X_FILTER_MEAN
#undef VL53L0X_FILTER_EMA
#undef VL53L0X_FILTER_KALMAN
#undef WYF_BUILD_MODE

#endif
