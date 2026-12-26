# ST VL53L0X API core

The files under `core/inc` and `core/src` come from [Zephyr hal_st at 2f47174](https://github.com/zephyrproject-rtos/hal_st/tree/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/api/core). This is the [STSW-IMG005](https://www.st.com/en/embedded-software/stsw-img005.html) C API version 1.0.2, revision 4823. See the [upstream port notes](https://github.com/zephyrproject-rtos/hal_st/blob/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/README) for Zephyr's changes.

Copyright © 2016, STMicroelectronics International N.V. The [BSD-3-Clause notice](LICENSE) is also retained in each file. Include it with binary distributions as required by the license. The separate [board adapter](../../software/lib/vl53l0x) implements the platform hooks for this AXI peripheral. No Zephyr runtime is required.

## Local changes

- Normalize text to UTF-8, LF and remove trailing whitespace.
- In `vl53l0x_api.c`, propagate NVM errors before SPAD setup, bound reset polling, and honor the final read of both the start bit and the interrupt status.
- In `vl53l0x_api_core.c`, use the current hardware status in the sigma estimator. Widen fixed-point signal, ambient and crosstalk conversions to avoid wraparound, including at the former 65.536 MCPS boundary.
- In `vl53l0x_api_calibration.c`, accept an exact reference rate both at the first trial and after adding SPADs. Use wider distance sums and fixed-point intermediates, signed offset subtraction and the quality check below.

## Calibration quality check

Both target-based calibrations request 50 unfiltered shots. An API error aborts the run. The local code computes the median distance among shots with `RangeStatus == 0`, then averages only shots within ±20 mm of that median. Signal and SPAD measurements stay paired with the corresponding distance. Fewer than 40 retained shots produce `VL53L0X_ERROR_RANGE_ERROR`.

These are project defaults for a stationary target. They are independent of the display filter. To change the thresholds, compile `vl53l0x_api_calibration.c` with `-DVL53L0X_CAL_MIN_VALID=40` (1–50) and `-DVL53L0X_CAL_TOLERANCE_MM=20` (0–65535 mm) adjusted for your setup. The check cannot detect a consistently misplaced target.

Compile all five C files as GNU C99 with `core/inc` and `software/lib/vl53l0x` on the include path. Run [the integration tests](../../tests/firmware/test_sensor.c) after updating the core.
