# FPGA I²C Master · VL53L0X ranging v2.0.11

[简体中文](README.md) · [Verification report](docs/verification.md) · [Diagrams](docs/gallery.md) · [Calibration guide](docs/calibration.md) · [Interrupt example](software/apps/irq/README.md) · [Release notes](https://github.com/YufeiWang-cn/I2C-Simplified-Version/releases/tag/v2.0.11)

A Verilog I²C controller with a 32-bit AXI4-Lite interface, a standalone Zynq application and a browser-based serial monitor. Start with one PYNQ-Z1 and a VL53L0X breakout. A second controller on separate pins allows both sensors to keep their power-on address.

| Layer | What it provides |
| --- | --- |
| [RTL](hardware/ip/i2c_wyf/rtl) | One controller per bus, 7-bit target addresses, 8-bit register indices, 1–16 data bytes, repeated START, clock stretching, explicit bus clear and error reporting |
| [Packaged IP](hardware/ip/i2c_wyf/component.xml) | `xilinx.com:user:i2c_wyf:2.0`, 4 KiB register aperture, polling or an active-high completion interrupt, requested SCL rate 1–400 kHz |
| [Firmware](software/apps/ranging) | ST API, initialization, calibration, one or two independent sensors, raw and filtered millimetres |
| [Monitor](tools/monitor) | Local Web Serial dashboard, two channels, demo data, CSV export |

**Validation scope.** The RTL, C driver, ST core with a register model, Tcl command construction and monitor have been tested off-board. The Vivado/Vitis flow and physical ranging still need confirmation on hardware. Rebuild the bitstream, XSA and BSP together when upgrading from v1.

## Repository layout

- [hardware/ip/i2c_wyf](hardware/ip/i2c_wyf) contains the Vivado package, standalone RTL, AXI wrapper and BSP driver. [hardware/boards/pynq-z1](hardware/boards/pynq-z1) contains the project script and pin constraints.
- [software/apps](software/apps) contains separate ranging and IRQ applications. [software/lib/vl53l0x](software/lib/vl53l0x) contains the reusable sensor library. ST sources and licensing stay in [third_party](third_party/vl53l0x).
- [tests](tests) groups hardware, firmware and monitor checks. [tools/monitor](tools/monitor) contains the local serial dashboard.

**What changed in v2.0.11**  Calibration firmware sends `!WYF_CAL` before its first newline. The monitor drops the unfinished fragment on that line and keeps earlier complete samples. When a reset cuts `0,300,300` down to `0,300,3`, the fragment no longer adds a 3 mm reading to the chart or CSV. See the [serial replay](docs/figures/uart-reset.svg).

When recovering the final step, [check the timing budget](docs/figures/final-restore.svg). The driver uses the distance format captured at measurement start, excludes internal calibration shots from normal readback and checks the same VCSEL periods on reads and writes. After changing the reference SPAD count or type, refresh the reference and repeat white-target offset calibration before grey-target crosstalk calibration. The new offset profile records the active SPAD count and type.

**Upgrading from v2.0.10**  The IP interface remains at `2.0` with packaging revision `8`. Reuse the bitstream, XSA and BSP if the hardware configuration is unchanged. Replace the [ST core](third_party/vl53l0x/core), [ranging library](software/lib/vl53l0x) and [ranging application](software/apps/ranging), including both configuration headers. Merge your settings, clean and rebuild the libraries and ELF, then reset the sensor. Export your CSV and save each profile separately before replacing the entire [monitor directory](tools/monitor). Update both the calibration ELF and the monitor. A v2.0.10 startup newline can turn a partial field into a syntactically valid sample. See the [migration guide](docs/migration.md).

Only the [original v2.0 checkout (6403e2d)](https://github.com/YufeiWang-cn/I2C-Simplified-Version/tree/6403e2daed8b03fa02626516d5ca14ce0f607a9a) with `examples/` at the root needs the [path migration table](docs/migration.md). The reorganized v2.0 package already uses the current layout.

## Run without a board

From the repository root on Ubuntu or Debian, with Python 3.8+ and a recent Node.js release, run the following commands.

```bash
sudo apt install python3 gcc iverilog yosys tcl nodejs
python3 tests/run.py
yosys -s tests/hardware/synth.ys
tclsh tests/hardware/vivado_smoke.tcl
tclsh tests/hardware/examples_smoke.tcl
node tests/monitor/protocol.test.js
python3 tests/docs.py
```

Use `python3 tests/run.py --suite rtl` or `--suite firmware` for a single layer. `tests/run.py` reads the synthesis and simulation file sets from the IP package. Add `--vcd` for `build/i2c.vcd` or `--update-figures` to regenerate the four timing diagrams. The Tcl checks use stand-ins for Vivado commands. The [test matrix](docs/verification.md) distinguishes those checks from hardware validation.

## Read the bus

Pass the **unshifted** target address `0x29`. To read the model ID, the controller sends `0x52`, register `0xC0`, a repeated START and `0x53`. A VL53L0X should return `0xEE`. The controller ends the read with NACK and STOP. This last NACK is intentional.

![Simulated model ID read with repeated START](docs/timing/read.svg)

The example write below sends `0x01` to register `0x00`. The target must acknowledge the address, index and data.

![Simulated command write](docs/timing/write.svg)

The [ST platform layer](software/lib/vl53l0x/vl53l0x_platform.c) reads 12 bytes from `0x14` through `0x1F` in one transaction. Each data byte except the last gets a controller ACK. In the simulated frame below, D10 and D11 are `0x01` and `0x2C`, giving 300 mm in big-endian order. Always check ST's range status before accepting a measurement.

![12-byte range result with 14 ACKs and one final NACK](docs/timing/burst.svg)

The block uses 135 SCL data/ACK pulses instead of 432 for twelve independent reads. This is a 68.75% reduction in pulses for that block alone. The sensor still needs its own measurement time. See the [VL53L0X data sheet](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=17).

Use `I2C_WYF_Recover` only on a bus you own. An idle bus completes without pulses. When SDA is stuck low, the controller leaves SDA released for nine full recovery clocks. If SDA is high on the ninth clock, it generates a separate STOP and checks for bus idle. If SDA stays low it reports a line error. If SCL stays low the watchdog times out. See [UM10204 §3.1.16](https://www.nxp.com/docs/en/user-guide/UM10204.pdf#page=19). [NXP China also hosts UM10204 §3.1.16](https://www.nxp.com.cn/docs/en/user-guide/UM10204.pdf#page=19).

![A mid-read reset during 0x40 followed by nine recovery clocks and a separate STOP](docs/timing/clear.svg)

The first high bit in this trace belongs to the data byte `0x40`. SDA goes low again on the next clock. Completing all nine clocks avoids a premature STOP and allows this recovery to finish on the first attempt.

## Wire the PYNQ-Z1

Power down first. The diagram applies **only to breakouts rated for 3.3 V VIN and 3.3 V bus levels**. Check the breakout schematic and silkscreen. A bare sensor needs the supply and I/O arrangement in the [ST data sheet](https://www.st.com/resource/en/datasheet/vl53l0x.pdf#page=5).

![Signal-oriented wiring diagram and optional second bus](docs/figures/wiring.svg)

| Module | SCL | SDA | Constraints |
| --- | --- | --- | --- |
| 0 | Arduino D8 / V17 | D9 / V18 | [i2c.xdc](hardware/boards/pynq-z1/i2c.xdc) |
| 1, optional | D10 / T16 | D11 / R17 | [second.xdc](hardware/boards/pynq-z1/second.xdc) |

- Connect a compatible VIN to 3V3 and share GND. Each bus needs separate SCL and SDA pull-ups. Check for onboard resistors and level shifters. Never drive a PL pin from a 5 V pull-up. Keep XSHUT high at the sensor's allowed logic level. GPIO1 is unused.
- Use the Arduino digital pins above. Keep the two `0x29` modules on separate buses. See the [PYNQ-Z1 pin map](https://github.com/Xilinx/PYNQ/blob/v3.0.1/boards/Pynq-Z1/base/vivado/constraints/base.xdc#L96-L103).
- For JTAG boot, set JP4 to JTAG, leave JP2 open and select JP5 for the actual power source. Connect a data cable to J14 for JTAG and UART. See the [jumper diagram](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=7), [cascaded JTAG instructions](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=8) and [USB UART bridge](https://digilent.com/reference/_media/reference/programmable-logic/pynq-z1/pynq-rm.pdf#page=9).

## Build in Vivado

Use Vivado 2022.2 with Zynq-7000 support and [PYNQ-Z1 board files](https://github.com/cathalmccabe/pynq-z1_board_files). Check that PYNQ-Z1 appears in the Boards list. From the repository root in the Vivado command environment, choose one of these examples.

```bash
vivado -mode batch -source hardware/boards/pynq-z1/create_project.tcl -tclargs project 100000 1
vivado -mode batch -source hardware/boards/pynq-z1/create_project.tcl -tclargs build 400000 2 build/tof_dual
```

The [script](hardware/boards/pynq-z1/create_project.tcl) takes an action, target SCL frequency in Hz, bus count and optional fresh output directory. The default is `build/pynq_z1_<hz>_<buses>`. The script refuses to overwrite an existing directory. Start with one bus at 100 kHz. Verify pull-ups and rise times before switching to Fast-mode.

- `project` creates `tof.xpr`, the block design, wrapper and constraints. Run synthesis and implementation, check I/O, DRC and timing, generate the bitstream, then use **File → Export Hardware → Include bitstream**.
- `build` also runs synthesis and implementation. Before exporting `tof.xsa` with the bitstream, it checks the 100 MHz FCLK0 constraint, clock coverage of PL flip-flops (`FD*`), the presence of constrained setup and hold paths, and negative slack. Review `io.rpt`, `clocks.rpt`, `coverage.rpt`, `timing.rpt` and `drc.rpt` for pin assignments, uncovered endpoints and violations before programming.

![GP0, interconnect, AXI slave, clock, reset and interrupt](docs/figures/vivado.svg)

For manual setup, create a board project for `xc7z020clg400-1`. Apply the PS7 board preset for DDR and FIXED_IO. Enable UART0 on MIO 14/15, M_AXI_GP0 and 100 MHz FCLK_CLK0. Add `hardware/ip/i2c_wyf` as an IP repository. Connect GP0 through AXI Interconnect to each `S00_AXI`. Set each IP's `CLK_HZ` to **100000000** to match the actual fabric clock. The IP default is 125 MHz. Use a common AXI clock and active-low peripheral reset from Processor System Reset driven by FCLK_RESET0_N.

Expose `scl` and `sda` as bidirectional pins, plus `scl_1` and `sda_1` for the second bus. Connect each `irq` through xlconcat to IRQ_F2P when using interrupts. Assign a 4 KiB window per IP. The script uses `0x43C00000` and `0x43C10000`. Validate the design, create the top-level HDL wrapper and add the matching XDC files.

## Build and run in Vitis Classic

1. Create a **Platform Project** from the new XSA. Choose `standalone` on `ps7_cortexa9_0`. Set BSP stdin and stdout to `ps7_uart_0`, then build the platform.
2. Check `XPAR_I2C_WYF_0_S00_AXI_BASEADDR` in `xparameters.h` against Address Editor. Define `I2C_WYF_BASEADDR` in the application's compiler settings if the instance has a different name. Only define `WYF_SECOND_BASEADDR=XPAR_I2C_WYF_1_S00_AXI_BASEADDR` with a verified two-bus XSA.
3. Create an **Empty Application (C)** on that platform. Keep [board_config.h](software/apps/ranging/board_config.h) and [board_value.h](software/apps/ranging/board_value.h) together. Compile [main.c](software/apps/ranging/main.c), all four C files in [the sensor library](software/lib/vl53l0x) and all five in [ST core/src](third_party/vl53l0x/core/src). Add the ranging app directory, sensor library and [core/inc](third_party/vl53l0x/core/inc) to the include path. If the BSP lacks the v2 driver, add [i2c_wyf.c and its header](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src) once. Keep the test stubs out of the application.
4. Use `-std=gnu99`. Define `USE_I2C_2V8` across the application only for boards using 2.8 V **sensor-side** I/O. Leave [board_config.h](software/apps/ranging/board_config.h) in `WYF_RANGE` mode with no profile on first boot. Build the ELF.
5. Cold-start the module. Open the USB serial port at **115200 8N1**, no flow control. Select **Run As → Launch on Hardware**, enable **Program FPGA**, initialize PS/DDR using the platform FSBL or `ps7_init.tcl` and download the ELF to Cortex-A9 #0. Resume if stopped at `main`.
6. Expect lines like the following. Move a diffuse target between two known distances and check the direction and repeatability of the readings. Record raw and invalid samples when assessing accuracy.

```text
sensor=0 ready ID=0xEE recovered=0
sensor,raw_mm,filtered_mm
0,300,300
0,302,301
sensor=0 invalid RangeStatus=2
```

Use a fresh sensor reset for each program restart. After changing hardware, export a new XSA, update the platform hardware specification, rebuild the BSP and application, and program the matching bitstream.

## Monitor and calibrate

```bash
python3 -m http.server 8000 --bind 127.0.0.1 --directory tools/monitor
```

Open [the local page](http://127.0.0.1:8000) in desktop Chrome or Edge with [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API). Choose **演示数据** for simulated samples. To use the board, stop the demo, close any terminal holding the port and select **连接串口**. The graph shows the last 120 samples. An [empty channel](docs/figures/monitor-empty.png) waits for its own data. Expand the log to see messages from both sensors. Pausing freezes the chart, counters and readings. Acquisition and [live status messages](docs/figures/monitor-paused.png) continue. A fault or restart immediately clears the old distance fields. Resume the display to refresh them. Switching channels also resumes the display. **导出 CSV** saves up to 5,000 samples per channel in acquisition order. Export before starting a new session.

Sample-only exports keep the five original columns. When device events are present, CSV adds `event,stage,rc,st,recovered`. The `ready` and `failed` rows keep their position in the stream without consuming a sample number. Even a failed startup with no samples can be exported. A `resume` marker on the first sample after a fault or restart indicates a break in the chart. A duplicate base address or invalid filter configuration only reports a stage, leaving `rc` and `st` blank. An invalid line with status zero is excluded from the samples and CSV.

A new serial session selects the first channel that sends a sample. Clearing the log discards any partial line and resets the counters and distance fields. While connected, unresolved faults stay visible. A [single sensor failure](docs/figures/monitor-fault.png) hides that sensor’s old distance. The other sensor can keep sampling. If the failed channel is not selected, a banner identifies it.

A duplicate AXI base or an invalid filter configuration stops the program. The [startup warning](docs/figures/monitor-startup.png) stays visible with the log collapsed and both old readings disappear. If [two errors occur during startup](docs/figures/monitor-mixed.png), select channel 0 to see its model ID error below the plot while the banner reports channel 1’s filter failure. Each channel needs its own fresh valid sample to display a distance.

When switching from two sensors to one, let the monitor receive the initialization messages and CSV header. It clears the absent channel’s old readings and warnings, keeps the history and marks the next sample after a break with `resume`. If startup messages were missed, export the recording and reconnect before starting the firmware again.

A [target conflict](docs/figures/monitor-conflict.png) or [invalid profile](docs/figures/monitor-invalid.png) during calibration leaves the last valid result intact. A white target requires zero crosstalk. A grey target requires a raw Q16.16 rate of 8–524287. Custom readers should discard the line ending in `!WYF_CAL`, clear the pending target and wait for the next prompt. With older firmware that sends no separator, the monitor can recover a complete prompt after a recognizable sample or profile prefix. Arbitrary noise and incomplete prompts are unsupported. Without a prompt it accepts a valid standalone profile. Verify the sensor before reuse.

When the firmware prints the calibration marker, a white or grey target prompt or a valid profile, the monitor [switches to calibration status](docs/figures/monitor-calibration.png). Even if the prompt is lost, an `offset target` or `xtalk target` failure retires stale distances on both channels. The next samples start new plot segments. Expand the device messages to copy the [latest valid profile](docs/figures/monitor-profile.png). It survives log rotation. Save it before recalibrating, clearing or switching sources. CSV excludes the calibration text.

![Dashboard preview with synthetic data](docs/figures/monitor.png)

Each sensor has a separate context and filter history. The example samples sequentially, then waits `WYF_SAMPLE_GAP_MS` (100 ms by default). The macro accepts integer expressions such as `50+50`. Choose `VL53L0X_FILTER_OFF`, `MEDIAN`, `MEAN`, `EMA` or `KALMAN` using the same prefix for `WYF_FILTER_MODE`. The default is a five-sample median. Invalid readings leave gaps. Five consecutive invalid readings clear only that sensor’s filter history. The next valid reading starts a fresh estimate.

The application checks the IP version and model ID, runs DataInit and StaticInit, manages or restores reference SPADs, then performs VHV and phase calibration. Only the initial ID probe can trigger a single recovery attempt on hardware timeout or line error. A failed sensor is taken out of the loop while the other can keep running.

Initialization rejects invalid NVM reference counts, unsupported VCSEL periods and invalid timeout encodings. Supported periods in PCLK are 12/14/16/18 for pre-range and 8/10/12/14 for final range. Check the stage and ST status in the [troubleshooting table](docs/calibration.md#6-排查失败阶段). Set `WYF_MODE` directly to `WYF_RANGE`, `WYF_OFFSET` or `WYF_XTALK`. A disagreement between the preprocessor branch and the C expression stops compilation.

Use integer expressions that the preprocessor can evaluate. The five filter enum names are supported. Replace casts, `sizeof` and other enums with integer constants. The build compares the C result with a wide evaluation even when both fit. Prefer explicit masks such as `UINT32_MAX >> 30` for compound expressions and non-GCC toolchains and widen operands before multiplication, e.g. `(5000000ULL*1000U)/5000000U`. Overflow in both evaluations can still escape detection.

For offset calibration select `WYF_OFFSET` and position a white target at the configured distance (default 100 mm) before boot. Offsets are rounded to the nearest 250 µm register step, with ties away from zero. Optical accuracy must be measured separately. Save the printed `WYF_PROFILE`. For crosstalk use `WYF_XTALK` with that profile, the final cover and a grey target at the measured `WYF_XTALK_MM`. Save the new profile and return to `WYF_RANGE`. By default, at least 40 of 50 shots must be valid and within ±20 mm of the valid median. Set thresholds when compiling `vl53l0x_api_calibration.c`. For example, `VL53L0X_CAL_TOLERANCE_MM=10+10` gives the same ±20 mm window as the default. Calibrate each sensor separately. Save the second result as `WYF_SECOND_PROFILE`. See the [procedure](docs/calibration.md) and [ST code and license notes](third_party/vl53l0x/README.md).

Grey-target calibration averages the effective SPAD counts in Q8.8 and rounds once. The new `xtalk_q16` rate must be in `8..524287` before it can be written to the Q3.13 register. Zero is reserved for disabling compensation in a saved profile. See the [ST API product brief](https://www.st.com/resource/en/data_brief/stsw-img005.pdf).

The application uses a default linearity gain of 1000. At this gain the sensor applies enabled crosstalk compensation. With a custom gain and compensation enabled, the [software calculation](docs/figures/compensation.svg) uses 64-bit intermediates. A nonpositive residual signal or a result outside the 16-bit range invalidates the sample. The filter skips it.

The [rate diagram](docs/figures/xtalk-rate.svg) shows why the individual rate query and a parameter snapshot may differ. At gain 1000, a Q16.16 input of 1093 maps to 136 in Q3.13. The individual query and Sigma calculation use 1088 in Q16.16. When the register matches the configuration, `VL53L0X_GetDeviceParameters` retains 1093 for later software correction. The setter rejects an invalid enabled hardware rate before changing the mode or timer. The timed continuous mode now reads the unscaled period when the oscillator calibration is zero. This timer is independent of `WYF_SAMPLE_GAP_MS`.

See the [crosstalk pulse-width example](docs/figures/sigma-xtalk.svg) for the fixed-point Sigma calculation. The [timing diagram](docs/figures/timing-budget.svg) shows how two budgets can encode to the same register value. The model reads back 32,908 µs for a 33,000 µs request. A 20,000 µs request reads back as 19,981 µs, below the minimum accepted input. Restore a parameter snapshot to keep a matching request. Sigma uses the decoded durations in both cases. The driver rejects a combined timeout that leaves no time for the final measurement. The decoded PRE and FINAL durations together must round to at least 1 ms. If external changes make the budget impossible to restore, the budget and snapshot queries return −4. Sampling is blocked without starting the sensor. Explicitly enable FINAL through the API to recalculate the timeout from the retained request.

The [VCSEL examples](docs/figures/vcsel.svg) show two independent 33 ms configurations. An unrepresentable change returns `VL53L0X_ERROR_INVALID_PARAMS` without writes. A direct request for a 5 ms final step in the default model yields 4,957 µs after encoding. It also changes the requested total budget to 22,579 µs. A 1 ms request would fall below the 20 ms minimum and is rejected.

When using the ST API directly, apply saved reference SPADs only while idle. Saved counts are 3–12 for non-aperture and 3–32 for aperture. Factory counts of one or two remain valid during initialization. Invalid requests leave the previous map intact. Reset and reinitialize after a failed reference search, programming failure or readback mismatch.

For a nonblocking single shot, wait for readiness, read the result, then clear the interrupt. To cancel, check the return value of `VL53L0X_StopMeasurement`. A timeout while waiting for a shot does not cancel it. A failed stop or a stuck interrupt blocks restart. Reset and reinitialize after a failed stop, failed clear or communication error. A valid final continuous frame remains readable after stopping until you clear its interrupt or begin the next acquisition. The frame keeps its original fractional format. Read it before changing gain, compensation or timing. After calibration, start a new measurement and wait for readiness before reading.

A [phase calibration error](docs/figures/phase-recovery.svg) blocks ranging until successful recalibration. After a phase calibration error, a period change repeats both VHV and phase calibration. Stop continuous acquisition and leave standby before reconfiguration. On the board, stop sampling, reset and initialize the sensor after any calibration failure, including `ST=-6`. When `FINAL_RANGE` is disabled, its timeout query returns −4. `VL53L0X_Sample` returns −14 without publishing a distance. Re-enabling the step recalculates the effective times.

Before applying a batch, the driver checks the timing budget, scaled 32-bit timer, hardware crosstalk rate and signal limits. The MSRC and pre-range switches remain independent. Both thresholds must encode to the same Q9.7 value, even with both switches off. A nonzero hardware signal limit must be at least 1/128 MCPS and below 512 MCPS. Disable the final signal check through its enable flag. After a bus or calibration failure, reset and initialize the sensor before retrying.

## Register reference

All offsets are in bytes. Use aligned 32-bit MMIO and serialize access per IP until completion.

| Offset | Access | Meaning |
| --- | --- | --- |
| `0x00` | R/W | ENABLE, bit 0 rising edge starts a command |
| `0x04` | R/W | RW, 0 write or 1 read |
| `0x08`, `0x0C` | R/W | 7-bit target address and 8-bit register index |
| `0x10` | R/W | Alias of the first TX word |
| `0x14` | R | STATUS bits 0–4 are BUSY, DONE, NACK, BUS_TIMEOUT, LINE_ERROR |
| `0x18` | R/W | LENGTH in bytes, 1–16, reset value 1 |
| `0x1C`, `0x20` | R/W, W1C | IRQ_ENABLE and IRQ_PENDING. Write 1 to acknowledge the pending event |
| `0x24` | W | Write 1 while idle for bus clear |
| `0x28`, `0x2C` | R | First received byte and VERSION (`0x00020000`) |
| `0x40–0x4C`, `0x50–0x5C` | R/W, R | TX and RX banks. The first byte is in bits 7:0 of the first word |

Wait for idle, write ENABLE=0, set parameters and payload, then write ENABLE=1. Check DONE and all error flags before reading. A failed transfer preserves the last successful RX bank. A pending interrupt can indicate success or failure. A software poll timeout leaves the hardware running. Avoid automatic write retries, as the target may have accepted a prefix. Consult [the driver API](hardware/ip/i2c_wyf/drivers/i2c_wyf_v2_0/src/i2c_wyf.h) for polling, asynchronous calls and errors. The [AXI wrapper](hardware/ip/i2c_wyf/rtl/axi/i2c_wyf_v2_0_S00_AXI.v) generates `irq` when an unacknowledged DONE event is pending and interrupts are enabled.

For standalone RTL, compile [i2c_burst_top.v](hardware/ip/i2c_wyf/rtl/i2c_burst_top.v) with `divider.v` and `i2c_master.v` from the same directory. The optional [top.v](hardware/ip/i2c_wyf/rtl/top.v) wrapper keeps its single-byte interface and merges line errors and bus timeouts into bit 3. Both pins require pull-ups. Multi-controller arbitration is outside this design.

Use `1 ≤ length ≤ 16` and `reg_addr + length ≤ 256`. A 16-byte burst from `0xF0` is legal. A two-byte burst from `0xFF` never starts on the bus. Standalone RTL reports `DONE | LINE_ERROR` (`0x12`) at acceptance, stays idle and preserves RX. An AXI start write returns `SLVERR` and the C driver rejects the request with `I2C_WYF_INVALID`. Bus clear ignores the register address and length.
