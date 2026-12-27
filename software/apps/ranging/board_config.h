#ifndef WYF_BOARD_CONFIG_H
#define WYF_BOARD_CONFIG_H

/* Change only for a controlled calibration run. Always cold boot the sensor. */
#define WYF_RANGE  0
#define WYF_OFFSET 1
#define WYF_XTALK  2

#ifndef WYF_MODE
#define WYF_MODE WYF_RANGE
#endif

/* A misspelled identifier evaluates to 0 in #if, accidentally selecting
 * ranging. Require the selected mode to be a C integer constant as well. */
enum { WYF_SELECTED_MODE = WYF_MODE };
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

#if (WYF_MODE) == WYF_XTALK
#ifndef WYF_PROFILE
#error "Run offset calibration and supply WYF_PROFILE first"
#endif
#if (WYF_XTALK_MM) <= 0 || (WYF_XTALK_MM) > 2000
#error "Set WYF_XTALK_MM to the measured grey target distance"
#endif
#elif (WYF_MODE) == WYF_OFFSET
#if (WYF_OFFSET_MM) <= 0 || (WYF_OFFSET_MM) > 2000
#error "Invalid white target distance"
#endif
#elif (WYF_MODE) == WYF_RANGE
#if (WYF_SAMPLE_GAP_MS) < 0 || (WYF_SAMPLE_GAP_MS) > 4294967
#error "WYF_SAMPLE_GAP_MS does not fit a 32-bit microsecond delay"
#endif
#if (WYF_FILTER_WINDOW) < 1 || (WYF_FILTER_WINDOW) > 15
#error "WYF_FILTER_WINDOW must be in [1, 15]"
#endif
#if (WYF_EMA_PERMILLE) < 1 || (WYF_EMA_PERMILLE) > 1000
#error "WYF_EMA_PERMILLE must be in [1, 1000]"
#endif
#if (WYF_KALMAN_Q_MM2) < 1 || (WYF_KALMAN_Q_MM2) > 65535 || \
    (WYF_KALMAN_R_MM2) < 1 || (WYF_KALMAN_R_MM2) > 65535
#error "Kalman variances must be in [1, 65535] square millimeters"
#endif
#else
#error "Unknown WYF_MODE"
#endif

#endif
