"""Simulate the packaged IP and run the firmware tests without a board."""
import argparse
import os
import subprocess
import sys

from project import (BUILD, DRIVER, FW_TESTS, HW_TESTS, IP, IRQ, RANGING, ROOT, SENSOR,
                     ST, compiler, rtl_sources, strict_c99)


def check(*args):
    subprocess.run(args, check=True, timeout=180)


def expect_failure(message, *args):
    """Reject a false PASS as well as a failure for an unrelated reason."""
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=30)
    if result.returncode <= 0 or message.encode() not in result.stdout:
        raise RuntimeError(f"Expected failure containing {message!r}: {result!r}")


def simulate(rtl, bench, clock=None, rate=None, flags=()):
    output = BUILD / (bench + ".vvp")
    params = []
    if clock is not None:
        params.append(f"-P{bench}.CLK_HZ={clock}")
    if rate is not None:
        params.append(f"-P{bench}.I2C_HZ={rate}")
    check("iverilog", "-g2012", "-Wall", f"-I{HW_TESTS}", "-s", bench, "-o", output,
          *params, *rtl, HW_TESTS / (bench + ".sv"))
    check("vvp", output, *flags)


def hardware_tests(args):
    rtl = rtl_sources()
    simulate(rtl, "axi_tb")
    # Only the default clocks should contribute to the README traces.
    simulate(rtl, "i2c_tb", flags=["+trace"] + (["+vcd"] if args.vcd else []))
    for clock, rate in ((100_000_000, 100_000), (10_000_000, 73_000),
                        (75_000_000, 100_000), (100_000_000, 400_000)):
        simulate(rtl, "i2c_tb", clock, rate)
    simulate(rtl, "burst_tb", flags=["+trace"])
    for clock, rate in ((100_000_000, 100_000), (10_000_000, 400_000),
                        (100_000_000, 400_000)):
        simulate(rtl, "burst_tb", clock, rate)
    check(sys.executable, HW_TESTS / "timing.py", *([] if args.update_figures else ["--check"]))

    bench = "i2c_wyf_v2_0_tb"
    output = BUILD / "bfm.vvp"
    source = IP / "example_designs/bfm_design" / (bench + ".v")
    check("iverilog", "-g2012", "-Wall", "-s", bench, "-o", output, *rtl, source)
    check("vvp", output)
    expect_failure("AXI readback mismatch", "vvp", output, "+inject_x")
    print("PASS: AXI example rejects unknown readback bits")


def ranging_tests(cc, objects):
    """Rebuild the real app with the profile printed by its calibration mode."""
    def run_app(name, *options, app_options=()):
        obj = BUILD / (name + ".o")
        exe = BUILD / (name + (".exe" if os.name == "nt" else ""))
        check(*cc, *options, *app_options, "-Dmain=ranging_main", "-Dusleep=app_delay",
              "-c", RANGING / "main.c", "-o", obj)
        check(*cc, *options, f"-I{RANGING}", FW_TESTS / "test_ranging_app.c",
              obj, *objects, "-o", exe)
        # Windows text-mode stdout may expand the firmware's CRLF to CRCRLF.
        return subprocess.check_output([exe], timeout=15).replace(b"\r\r\n", b"\r\n")

    header = BUILD / "saved_profile.h"
    calibration_start = b"!WYF_CAL\r\n"
    range_start = b"!WYF_RANGE\r\n"

    def save_profile(output, prompt, expected):
        # A board reset can interrupt a UART line. Check the leading marker
        # as well as the complete prompt and the profile used for the next boot.
        if output != calibration_start + prompt + b"\r\n" + expected + b"\r\n":
            raise RuntimeError(f"Unexpected calibration: {output!r}")
        header.write_bytes(output.splitlines()[-1] + b"\n")

    save_profile(run_app("app_offset", "-DWYF_MODE=WYF_OFFSET"),
                 b"White target at 100 mm. Keep still.",
                 b"#define WYF_PROFILE { 7, 0, 500, 0 }")
    save_profile(run_app("app_xtalk", "-include", header, "-DWYF_MODE=WYF_XTALK",
                         "-DWYF_XTALK_MM=600"),
                 b"Grey target at 600 mm. Keep still.",
                 b"#define WYF_PROFILE { 7, 0, 500, 1093 }")
    failure = b"sensor=0 failed at model ID (rc=-3, ST=-20). Check setup and reset.\r\n"
    for mode, marker in (("WYF_OFFSET", calibration_start), ("WYF_RANGE", range_start)):
        failed = run_app("app_failure_" + mode, "-DWYF_MODE=" + mode, "-DTEST_PROBE_FAILURE")
        if failed != marker + failure:
            raise RuntimeError(f"Unexpected {mode} startup failure: {failed!r}")
    print("PASS: UART markers before calibration, ranging and early initialization failures")
    dual = ["-include", header, "-DWYF_SECOND_BASEADDR=0x40010000U"]
    # Match the two terminal messages handled by the serial monitor.
    duplicate = run_app("app_duplicate", "-DTEST_DUPLICATE_BASE",
                        "-DWYF_SECOND_BASEADDR=XPAR_I2C_WYF_0_S00_AXI_BASEADDR")
    if duplicate != range_start + b"sensor=1 failed at configuration (duplicate AXI base)\r\n":
        raise RuntimeError(f"Unexpected duplicate address report: {duplicate!r}")
    invalid_filter = run_app("app_filter", *dual, "-DTEST_INVALID_FILTER", "-DWYF_FILTER_WINDOW=4")
    if invalid_filter != range_start + b"sensor=0 failed at filter configuration\r\n":
        raise RuntimeError(f"Unexpected median filter report: {invalid_filter!r}")
    mixed = run_app("app_mixed", *dual, "-DTEST_MIXED_STARTUP", "-DWYF_FILTER_WINDOW=4")
    if mixed != range_start + failure + b"sensor=1 failed at filter configuration\r\n":
        raise RuntimeError(f"Unexpected mixed startup diagnostics: {mixed!r}")
    print("PASS: duplicate AXI base, invalid median window and concurrent startup faults")
    disabled = run_app("app_disabled", *dual, "-DTEST_DISABLED_CHANNEL",
                       app_options=("-DVL53L0X_Sample=sample_with_disabled_channel",))
    if (not disabled.startswith(range_start) or
            disabled.count(b"sensor=0 failed at ranging disabled (rc=-14, ST=-30)") != 1 or
            disabled.splitlines().count(b"1,300,300") != 13):
        raise RuntimeError(f"Unexpected disabled channel diagnostics: {disabled!r}")
    print("PASS: disabled ranging retires only the affected channel")
    trace = run_app("app_range", *dual)
    # The fixture checks the delay passed to usleep each round. The default
    # and a compound macro must both yield 100000 us and identical UART data.
    if run_app("app_gap", *dual, "-DWYF_SAMPLE_GAP_MS=50+50") != trace:
        raise RuntimeError("Equivalent sampling gaps changed the UART trace")
    lines = trace.decode("ascii").splitlines()
    expected = ["!WYF_RANGE", "sensor=0 ready ID=0xEE recovered=1", "sensor=1 ready ID=0xEE recovered=0",
                "sensor,raw_mm,filtered_mm"]
    lane_one = "1,300,300"
    expected += ["0,100,100", lane_one] * 5
    expected += ["sensor=0 invalid RangeStatus=2", lane_one] * 5
    failure = " failed at single range (rc=-3, ST=-20). Check setup and reset."
    expected += ["0,900,900", lane_one, "sensor=0" + failure, lane_one, lane_one,
                 "sensor=1" + failure]
    if lines != expected:
        raise RuntimeError(f"Unexpected dual-sensor UART output: {lines!r}")
    (BUILD / "ranging-uart.log").write_bytes(trace)
    print("PASS: sampling interval (100 and 50+50 ms), offset -> crosstalk -> cold boot -> dual ranging -> UART fault trace")


def firmware_tests(sanitize):
    # Also instrument ST objects, where raw sensor registers enter the arithmetic.
    flags = (["-fsanitize=integer-divide-by-zero,shift-exponent",
              "-fno-sanitize-recover=all"] if sanitize else [])
    if sanitize and os.name == "nt":
        # MinGW often ships without libubsan. Trap at the offending operation.
        flags.append("-fsanitize-undefined-trap-on-error")
    cc = strict_c99() + flags

    def run_test(name, *sources, suffix=""):
        exe = BUILD / (name + suffix + (".exe" if os.name == "nt" else ""))
        check(*cc, FW_TESTS / (name + ".c"), *sources, "-o", exe)
        check(exe)

    saved = "-DWYF_PROFILE={7,0,-3000,0}"
    dual = ["-DWYF_SECOND_BASEADDR=0x40010000", "-DWYF_SECOND_PROFILE={8,0,500,0}",
            "-DWYF_FILTER_MODE=VL53L0X_FILTER_KALMAN", "-DWYF_SAMPLE_GAP_MS=0"]
    # In a preprocessor condition both filter enum constants become zero.
    # In the compiled application these expressions take the second branch.
    mean = "-DWYF_FILTER_MODE=VL53L0X_FILTER_MEAN"
    median = "WYF_FILTER_MODE==VL53L0X_FILTER_MEDIAN"
    valid = [
        ["-DWYF_FILTER_WINDOW=(~0U>>30)", "-DWYF_FILTER_MODE=(~0U>>30)",
         "-DWYF_SAMPLE_GAP_MS=~0U/0x1000000U"],
        ["-DWYF_FILTER_WINDOW=(UINT32_MAX>>30)", "-DWYF_SAMPLE_GAP_MS=255"],
        ["-DWYF_FILTER_WINDOW=((UINT32_MAX>>30)&5U)"],
        ["-DWYF_MODE=WYF_OFFSET", "-DWYF_OFFSET_MM=(5000000ULL*1000U)/5000000U"],
        ["-DWYF_MODE=WYF_XTALK", saved, "-DWYF_XTALK_MM=(5000000ULL*1000U)/5000000U"],
        ["-DWYF_SAMPLE_GAP_MS=(5000000ULL*1000U)/2000U"],
        [], dual, ["-DWYF_MODE=WYF_OFFSET"],
        ["-DWYF_MODE=WYF_XTALK", "-DWYF_XTALK_MM=600", saved], [saved],
        ["-DWYF_MODE=WYF_RANGE|0", "-DWYF_FILTER_WINDOW=4|1", "-DWYF_EMA_PERMILLE=248|2",
         "-DWYF_KALMAN_Q_MM2=4|0", "-DWYF_KALMAN_R_MM2=24|1"],
        ["-DWYF_MODE=WYF_OFFSET|0", "-DWYF_OFFSET_MM=96|4"],
        ["-DWYF_MODE=WYF_XTALK|0", "-DWYF_XTALK_MM=512|88", saved],
        [mean, f"-DWYF_FILTER_WINDOW={median}?0:4", f"-DWYF_SAMPLE_GAP_MS={median}?5000000:100"],
        ["-DWYF_SAMPLE_GAP_MS=4294967", "-DWYF_FILTER_WINDOW=15", "-DWYF_EMA_PERMILLE=1000",
         "-DWYF_KALMAN_Q_MM2=65535", "-DWYF_KALMAN_R_MM2=65535"],
        ["-DWYF_FILTER_MODE=VL53L0X_FILTER_OFF", "-DWYF_SAMPLE_GAP_MS=(5000000ULL*1000)/5000"],
        ["-DWYF_FILTER_MODE=VL53L0X_FILTER_EMA", "-DWYF_EMA_PERMILLE=1000U/4"],
        [mean, "-DWYF_MODE=WYF_OFFSET", f"-DWYF_OFFSET_MM={median}?3000:100"],
        [mean, "-DWYF_MODE=WYF_XTALK", f"-DWYF_XTALK_MM={median}?3000:600", saved],
    ]
    for opts in valid:
        check(*cc, *opts, "-fsyntax-only", RANGING / "main.c")
    invalid = [
        (["-DWYF_MODE=WYF_OFFEST"], "WYF_OFFEST"),
        (["-DWYF_MODE=3"], "Unknown WYF_MODE"),
        (["-DWYF_SAMPLE_GAP_MS=-1"], "WYF_SAMPLE_GAP_MS_out_of_range"),
        (["-DWYF_SAMPLE_GAP_MS=4294967+1"], "WYF_SAMPLE_GAP_MS_out_of_range"),
        (["-DWYF_MODE=WYF_OFFSET", "-DWYF_OFFSET_MM=0"], "WYF_OFFSET_MM_out_of_range"),
        (["-DWYF_MODE=WYF_XTALK", "-DWYF_XTALK_MM=600"], "supply WYF_PROFILE"),
        (["-DWYF_MODE=WYF_XTALK", saved], "WYF_XTALK_MM_out_of_range"),
        (["-DWYF_FILTER_WINDOW=0&15"], "WYF_FILTER_WINDOW_out_of_range"),
        (["-DWYF_EMA_PERMILLE=0&255"], "WYF_EMA_PERMILLE_out_of_range"),
        (["-DWYF_KALMAN_Q_MM2=0&7"], "WYF_KALMAN_Q_MM2_out_of_range"),
        (["-DWYF_KALMAN_R_MM2=0&7"], "WYF_KALMAN_R_MM2_out_of_range"),
        (["-DWYF_MODE=WYF_OFFSET", "-DWYF_OFFSET_MM=0&100"], "WYF_OFFSET_MM_out_of_range"),
        (["-DWYF_MODE=WYF_XTALK", "-DWYF_XTALK_MM=0&600", saved], "WYF_XTALK_MM_out_of_range"),
        ([mean, f"-DWYF_MODE={median}?WYF_OFFSET:WYF_RANGE"], "WYF_MODE_mismatch"),
        ([mean, f"-DWYF_MODE={median}?WYF_RANGE:WYF_XTALK"], "WYF_MODE_mismatch"),
        (["-DWYF_FILTER_MODE=1.5"], "WYF_FILTER_MODE"),
        (["-DWYF_FILTER_MODE=-1"], "WYF_FILTER_MODE_out_of_range"),
        (["-DWYF_FILTER_MODE=VL53L0X_FILTER_KALMAN+1"], "WYF_FILTER_MODE_out_of_range"),
        (["-DWYF_SAMPLE_GAP_MS=(5000000U*1000U)/1000U"], "WYF_SAMPLE_GAP_MS_out_of_range"),
        (["-DWYF_SAMPLE_GAP_MS=4294967295U+101U"], "WYF_SAMPLE_GAP_MS_out_of_range"),
    ]
    # The wide quotient looks like ~0U >> 30 but comes from overflow.
    invalid.append((["-DWYF_FILTER_WINDOW=((4000000000U*65536U*65536U)-1000000000U)/1000000000U"],
                    "WYF_FILTER_WINDOW_out_of_range_wide"))
    invalid.append((["-DWYF_FILTER_WINDOW=((~0U>>30)&5U)"], "WYF_FILTER_WINDOW_out_of_range_wide"))
    # After division both results can satisfy their own range checks.
    # Require the preprocessor and application to agree on the actual value.
    for macro, divisor, extra in [
        ("WYF_FILTER_MODE", 1250000000, []), ("WYF_FILTER_WINDOW", 500000000, []),
        ("WYF_EMA_PERMILLE", 5000000, []), ("WYF_KALMAN_Q_MM2", 5000000, []),
        ("WYF_KALMAN_R_MM2", 5000000, []), ("WYF_SAMPLE_GAP_MS", 2000, []),
        ("WYF_OFFSET_MM", 5000000, ["-DWYF_MODE=WYF_OFFSET"]),
        ("WYF_XTALK_MM", 5000000, ["-DWYF_MODE=WYF_XTALK", saved])
    ]:
        invalid.append(([f"-D{macro}=(5000000U*1000U)/{divisor}U", *extra],
                        macro + "_out_of_range_wide"))
    # UINT32 arithmetic wraps to legal values before a final widening cast.
    # Require the wide check to run in every configuration that consumes them.
    for macro, value, extra in [
        ("WYF_FILTER_MODE", 2, []), ("WYF_FILTER_WINDOW", 5, []), ("WYF_EMA_PERMILLE", 250, []),
        ("WYF_KALMAN_Q_MM2", 4, []), ("WYF_KALMAN_R_MM2", 25, []),
        ("WYF_OFFSET_MM", 100, ["-DWYF_MODE=WYF_OFFSET"]),
        ("WYF_XTALK_MM", 600, ["-DWYF_MODE=WYF_XTALK", saved])
    ]:
        invalid.append(([f"-D{macro}=65536U*65536U+{value}U", *extra], macro + "_out_of_range"))
    for macro, good, bad in [
        ("WYF_FILTER_WINDOW", 5, 0), ("WYF_FILTER_WINDOW", 5, 16),
        ("WYF_SAMPLE_GAP_MS", 100, 5000000), ("WYF_EMA_PERMILLE", 250, 1001),
        ("WYF_KALMAN_Q_MM2", 4, 65536), ("WYF_KALMAN_R_MM2", 25, -1),
        ("WYF_OFFSET_MM", 100, 2001), ("WYF_XTALK_MM", 600, 0)
    ]:
        opts = [mean, f"-D{macro}={median}?{good}:{bad}"]
        if macro == "WYF_OFFSET_MM":
            opts.append("-DWYF_MODE=WYF_OFFSET")
        if macro == "WYF_XTALK_MM":
            opts.extend(["-DWYF_MODE=WYF_XTALK", saved])
        invalid.append((opts, macro + "_out_of_range"))
    for opts, message in invalid:
        expect_failure(message, *cc, *opts, "-fsyntax-only", RANGING / "main.c")
    print(f"PASS: {len(valid)} valid and {len(invalid)} invalid board configurations")
    run_test("test_driver", f"-I{IRQ}", DRIVER / "i2c_wyf.c", DRIVER / "i2c_wyf_selftest.c")
    run_test("test_platform", SENSOR / "vl53l0x_platform.c")

    # ST's trace macros use GNU variadic syntax. Keep our C99 checks strict.
    objects = []
    st_cc = [*compiler(), *flags, "-std=gnu99", "-Wno-unused-parameter"]
    for src in sorted((ST / "src").glob("*.c")):
        obj = BUILD / (src.stem + ".o")
        check(*st_cc, "-c", src, "-o", obj)
        objects.append(obj)
    for src in [FW_TESTS / "sensor_model.c", *sorted(SENSOR.glob("*.c"))]:
        obj = BUILD / (src.stem + ".o")
        check(*cc, "-c", src, "-o", obj)
        objects.append(obj)
    run_test("test_sensor", *objects)
    run_test("test_parameters", *objects)
    run_test("test_limits", *objects)
    run_test("test_timing", *objects)
    # Apply overrides to the translation unit that actually filters shots.
    calibration = ST / "src/vl53l0x_api_calibration.c"
    variant = BUILD / "calibration_expr.o"
    run_test("test_calibration_thresholds", *objects)
    check(*st_cc, "-DVL53L0X_CAL_TOLERANCE_MM=10+10", "-DVL53L0X_CAL_MIN_VALID=32|8",
          "-c", calibration, "-o", variant)
    # Separate outputs avoid reopening a just-executed binary on Windows.
    run_test("test_calibration_thresholds",
             *(variant if obj.stem == calibration.stem else obj for obj in objects),
             suffix="_expr")
    for name, value in (("MIN_VALID", "1-1"), ("MIN_VALID", "50+1"),
                        ("TOLERANCE_MM", "0-1"), ("TOLERANCE_MM", "65535+1")):
        macro = "VL53L0X_CAL_" + name
        expect_failure(macro + " must be", *st_cc, f"-D{macro}={value}",
                       "-fsyntax-only", calibration)
    print("PASS: offset and crosstalk at +/-20 and +/-21 mm, threshold expressions and bounds")
    ranging_tests(cc, objects)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=["firmware", "rtl", "both"], default="both")
    parser.add_argument("--vcd", action="store_true", help="write build/i2c.vcd")
    parser.add_argument("--sanitize", action="store_true",
                        help="instrument firmware division and shift counts (GCC)")
    parser.add_argument("--update-figures", action="store_true", help="refresh README SVGs")
    args = parser.parse_args()
    if args.suite == "firmware" and (args.vcd or args.update_figures):
        parser.error("waveform options require RTL simulation")
    if args.suite == "rtl" and args.sanitize:
        parser.error("--sanitize requires the firmware suite")
    os.chdir(ROOT)
    BUILD.mkdir(exist_ok=True)
    if args.suite != "rtl":
        firmware_tests(args.sanitize)
    if args.suite != "firmware":
        hardware_tests(args)


if __name__ == "__main__":
    main()
