# ST VL53L0X API core

The files under `core/inc` and `core/src` come from [Zephyr hal_st at 2f47174](https://github.com/zephyrproject-rtos/hal_st/tree/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/api/core). This is the [STSW-IMG005](https://www.st.com/en/embedded-software/stsw-img005.html) C API version 1.0.2, revision 4823. See the [upstream port notes](https://github.com/zephyrproject-rtos/hal_st/blob/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/README) for Zephyr's changes.

Copyright © 2016, STMicroelectronics International N.V. The [BSD-3-Clause notice](LICENSE) is also retained in each file. Include it with binary distributions as required by the license. The separate [board adapter](../../examples/vl53l0x) implements the platform hooks for this AXI peripheral. No Zephyr runtime is required.

## Local changes

- Normalize text to UTF-8, LF and remove trailing whitespace.
- In `vl53l0x_api.c`, propagate NVM errors before SPAD setup, bound reset polling, and check the final interrupt readback even on the last retry.
- In `vl53l0x_api_calibration.c`, widen 50-sample distance sums and fixed-point intermediates, use signed offset subtraction, preserve sample acquisition failures, and handle an exact match to the initial SPAD reference target.

Compile all five C files as GNU C99 with `core/inc` and `examples/vl53l0x` on the include path. Run [the integration tests](../../tests/c/test_sensor.c) after updating the core.
