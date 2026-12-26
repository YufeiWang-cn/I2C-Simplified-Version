#ifndef WYF_BOARD_CONFIG_H
#define WYF_BOARD_CONFIG_H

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

/* Paste the single #define WYF_PROFILE line printed by the calibration run
 * below. Replace it after crosstalk calibration. Never share between units. */

#if WYF_MODE == WYF_XTALK
#ifndef WYF_PROFILE
#error "Run offset calibration and supply WYF_PROFILE first"
#endif
#if WYF_XTALK_MM <= 0 || WYF_XTALK_MM > 2000
#error "Set WYF_XTALK_MM to the measured grey target distance"
#endif
#elif WYF_MODE == WYF_OFFSET
#if WYF_OFFSET_MM <= 0 || WYF_OFFSET_MM > 2000
#error "Invalid white target distance"
#endif
#elif WYF_MODE != WYF_RANGE
#error "Unknown WYF_MODE"
#endif

#endif
