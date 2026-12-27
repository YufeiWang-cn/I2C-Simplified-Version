# ST VL53L0X API core

The files under `core/inc` and `core/src` come from [Zephyr hal_st at 2f47174](https://github.com/zephyrproject-rtos/hal_st/tree/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/api/core). This is the [STSW-IMG005](https://www.st.com/en/embedded-software/stsw-img005.html) C API version 1.0.2, revision 4823. See the [upstream port notes](https://github.com/zephyrproject-rtos/hal_st/blob/2f47174e459092f3f25605ddb781ebca5e93be84/sensor/vl53l0x/README) for Zephyr's changes.

Copyright © 2016, STMicroelectronics International N.V. The [BSD-3-Clause notice](LICENSE) is also retained in each file. Include it with binary distributions as required by the license. The separate [board adapter](../../software/lib/vl53l0x) implements the platform hooks for this AXI peripheral. No Zephyr runtime is required.

## Local changes

- Normalize text to UTF-8, LF and remove trailing whitespace.
- In `vl53l0x_api.c`, propagate startup and timing-budget errors, bound reset polling, and honor the final read of both the start bit and the interrupt status. Keep timeout conversions in 64 bits until rounding is complete. Reject an invalid period or timeout before writing the new settings. The reference calibration routines in `vl53l0x_api_calibration.c` preserve the original error while attempting to stop calibration, clear pending interrupts and restore the active sequence. A failed transfer remains latched. Reset and reinitialize after a bus error.
- In `vl53l0x_api_core.c`, use the current hardware status in the sigma estimator. Widen fixed-point signal, ambient and crosstalk conversions to avoid wraparound, including at the former 65.536 MCPS boundary.
- In `vl53l0x_api_calibration.c`, accept an exact reference rate both at the first trial and after adding SPADs. Use wider distance sums and fixed-point intermediates, signed offset subtraction and the quality check below.

## Reference SPADs and timing

- During `StaticInit`, the factory count must be 1–12 for non-aperture SPADs or 1–32 for aperture SPADs. An invalid count returns `VL53L0X_ERROR_REF_SPAD_INIT`. Trying to run reference measurements here would use timing values that have yet to be loaded. The later SPAD search starts at three and rejects a missing reference signal.
- On a cache miss, readback counts only the 44 usable bits in the six-byte map. The first enabled SPAD determines the group. Bits 0–11 are non-aperture and bits 12–43 are aperture. The spare upper nibble of the last byte is ignored during selection and readback.
- The timing code checks VCSEL decoding, shift bounds and 16-bit macro-clock counts before arithmetic. The combined final timeout must exceed the enabled pre-range timeout. Invalid timing, including a zero integration time in the sigma estimator, returns `VL53L0X_ERROR_INVALID_PARAMS` through the ST API. An I²C read error takes precedence over decoding the register. Reads and writes share the supported VCSEL periods (12/14/16/18 PCLK for pre-range, 8/10/12/14 for final range). An unsupported or changed active period observed on readback invalidates cached final timing. With pre-ranging disabled, the PRE clock is still tracked for TCC, MSRC or DSS, with zero pre-range integration. Use the period setter when possible. A raw write alone does not trigger a register scan.
- A single budget query decodes the actual durations and refreshes the Sigma inputs. The driver also decodes a proposed final timeout before accepting it. If quantization would leave zero final clocks, it rejects the request before writing any timing registers. The [timing example](../../docs/figures/timing-budget.svg) shows how two requests yield the same integration times.
- A parameter snapshot preserves a request that matches the current encoding. In the model the minimum request of 20000 µs reads back as 19981 µs. With the final step disabled, a single query reports the active steps' overhead while the snapshot keeps the pending budget. Enabling the final step validates the pending budget first. While disabled, the effective final period and duration are zero. Querying the step timeout returns `VL53L0X_ERROR_INVALID_PARAMS`. Starting a measurement or reading a result returns `VL53L0X_ERROR_INVALID_COMMAND` while the final step is disabled or calibration needs to be repeated. Stop continuous acquisition and leave standby before calibration. After a phase calibration failure, retrying a period change runs both VHV and phase calibration before allowing measurements again. See the [recovery example](../../docs/figures/phase-recovery.svg).
- In timed continuous mode, an oscillator calibration value of zero means the timer stores milliseconds directly. Otherwise the setter multiplies by the calibration value in 64 bits and rejects a result above `UINT32_MAX`. The getter divides by the same factor.

- Calculate the full sequence with the proposed VCSEL period before updating the device. A valid change includes phase calibration. Preserve the active sequence when the hardware was reconfigured outside the API. A direct final timeout request updates the budget and requires an enabled final step and at least 20000 µs in total. See the [period change examples](../../docs/figures/vcsel.svg) and [timing tests](../../tests/firmware/test_timing.c).
- Use a 64-bit intermediate for the signal rate times pulse duration, including rounding and multiplication by 12 before the integer square root. With a 200 ms budget the old product could wrap even for a valid Q9.7 register value.
- On a failed reference SPAD search, treat the SPAD map as unknown even if the sequence register has been restored. Reset and reinitialize. A period change cannot restore the SPAD map. All GPIO modes check the error interrupt before reporting readiness.
- A nonblocking single shot owns its unread result. Read the result and clear the interrupt, or call `VL53L0X_StopMeasurement` to cancel. A polling timeout alone does not cancel the shot. Stop waits for completion and checks interrupt cleanup. A stuck interrupt or stop timeout cannot unlock a pending shot. Reset and reinitialize on failure.
- Continuous and timed continuous modes require a fresh ready indication. After a successful stop, a pending continuous frame remains readable until acknowledged or a new acquisition begins. The last single shot has no effect on that decision. Latch the distance format at start. Reject format changes while running. After stopping, the previous frame keeps its format. Read it before updating any other settings.
- Mark internal reference, SPAD, offset and crosstalk shots as calibration data. Start a new normal measurement before reading a distance. Rebuild all objects using the updated device data structure in `vl53l0x_def.h`.
- Restoring reference SPADs requires IDLE and 3–12 non-aperture or 3–32 aperture SPADs. Factory initialization still accepts one or two. Build the map from the factory good bits before writing. A failed transfer or verification invalidates the mapping and blocks further ranging until reset and initialization.
- A [live timing check](../../docs/figures/final-restore.svg) rejects a budget that cannot reproduce the decoded final clocks. A failed snapshot read leaves the entire output unchanged. The retained request can be used to explicitly enable the final step again. Check the combined decoded PRE and FINAL duration before writing or trusting it. Sigma requires this duration to round to at least one millisecond.
- Keep the [crosstalk pulse-width product and its square](../../docs/figures/sigma-xtalk.svg) wide, including the subsequent sum of squares. A shot without Sigma estimation invalidates the previous estimate. Disabled Sigma queries return zero. DMax calibration requests reuse just the required NVM group and still honor a latched transport error.
- Keep the weak-signal Sigma conversion wide through rounding and saturation. DMax uses wider intermediate products and saturates its 16-bit diagnostic output. Clear it for a valid range or a disabled Sigma check. Propagate calibration read errors before changing the cached DMax settings.

## Parameter writes

- Before any batch write, check the signal thresholds, enabled hardware crosstalk rate, scaled timer and requested budget for the target sequence. A later bus error can leave partially written settings. Reset and reinitialize the device in that case.
- Read the MSRC and pre-range switches from bits 1 and 4 of `0x60`. Both use active-low enables and share a signal threshold. [Parameter tests](../../tests/firmware/test_parameters.c) cover all 256 control bytes, independent toggles and whole-page round trips.
- Program the shared threshold once, even with both switches off. Both entries must have the same Q9.7 encoding. Nonzero hardware limits must fit Q9.7 and cover at least one step. The enabled final signal check requires a nonzero threshold. Disable it explicitly through its switch. MSRC and pre-range report the common no-target indication or a disabled check. [Limit tests](../../tests/firmware/test_limits.c) change the register between capture and restore, and cover contradictory inputs, invalid limits, status and long-budget Sigma.
- Report `RANGE_IGNORE_THRESHOLD` current values in Q16.16 MCPS per effective SPAD using the same conversion as the comparison. Zero effective SPADs yield zero. Parameter snapshots initialize the unused histogram and crosstalk-range fields to zero.

## Offset resolution

The calibration computes the signed difference between the Q16.16 target and the retained shots' mean before rounding. It rounds once to the nearest 250 µm register step, with ties away from zero. For a 100 mm target, 25 readings of 99 mm and 25 of 100 mm yield +500 µm. A correction outside the supported −512000 to +511000 µm interval after rounding fails calibration. A successful write updates the cached offset on both calibration and profile reload.

The offset is absolute. The application reads whole millimeters from the device and does not add the correction again. The optional [sensor model](../../tests/firmware/sensor_model.c) checks the register encoding and application of the correction across a simulated reset. Its rounding convention does not predict optical accuracy.

## Crosstalk compensation

The grey-target calculation keeps the effective SPAD counts in Q8.8 through outlier rejection and accumulation. It rounds their mean once to the nearest whole SPAD, rounding halves up. For example, a mean of 32.5 uses 33 SPADs. The distance ratio and signal product use 64-bit intermediates.

The Q3.13 rate register drops three fractional bits from the Q16.16 result. A new calibration must produce a raw Q16.16 value from 8 through 524287. Outside that interval the ST call returns `VL53L0X_ERROR_RANGE_ERROR` and leaves compensation disabled. A saved profile can still use zero to request disabled compensation.

The driver stages a valid rate while compensation is disabled and writes it once when enabling compensation. A failed write restores the previous cached rate without another bus access. The caller receives the new rate only on success. Reset and reinitialize the device after an I/O failure.

At the default linearity gain of 1000 the device applies enabled compensation. For other gains, the device register is zero and the API uses the cached Q16.16 rate. A parameter query must keep software compensation enabled. Switching back to 1000 restores the enabled hardware rate after a successful write. All paths that enable device compensation check the nonzero Q3.13 range first. Parameter snapshots restore the enable flag together with the rate.

At gain 1000 the individual rate getter reports the hardware value. A Q16.16 request of 1093 reads back as 1088. The Sigma estimator uses this quantized rate per SPAD before multiplication. Software correction uses the full configured rate.

`VL53L0X_GetDeviceParameters` reads the register first. When the register matches the quantized configuration, the snapshot retains the low three bits for a later restore. A different nonzero register value replaces the cached rate. `VL53L0X_SetDeviceParameters` rejects an invalid enabled hardware rate before changing the device mode or period. An I/O error partway through a batch can still leave partial changes.

The software path uses 64-bit products for the rate times the Q8.8 SPAD count and the gain-adjusted distance times the signal rate. A nonpositive residual signal or a result above 65535 in whole- or quarter-millimeter units invalidates an otherwise successful shot with `RangeStatus=2`. The application skips the sample. The result block spans 12 bytes from `0x14` through `0x1F`.

## Calibration quality check

Both target-based calibrations request 50 unfiltered shots. An API error aborts the run. The local code computes the median distance among shots with `RangeStatus == 0`, then averages only shots within ±20 mm of that median. Signal and SPAD measurements stay paired with the corresponding distance. Fewer than 40 retained shots produce `VL53L0X_ERROR_RANGE_ERROR`.

These are project defaults for a stationary target. They are independent of the display filter. To change the thresholds, compile `vl53l0x_api_calibration.c` with `-DVL53L0X_CAL_MIN_VALID=40` (1–50) and `-DVL53L0X_CAL_TOLERANCE_MM=20` (0–65535 mm) adjusted for your setup. Integer constant expressions such as `10+10` work for the tolerance. The [threshold regression](../../tests/firmware/test_calibration_thresholds.c) checks both edges of the inclusion window. The check cannot detect a consistently misplaced target.

Compile all five C files as GNU C99 with `core/inc` and `software/lib/vl53l0x` on the include path. Run [the integration tests](../../tests/firmware/test_sensor.c) after updating the core.
