"""Simulate the packaged IP and run the firmware tests without a board."""
import argparse
import os
import subprocess
import sys

from project import (BUILD, DRIVER, FW_TESTS, HW_TESTS, IRQ, RANGING, ROOT, SENSOR,
                     ST, compiler, rtl_sources, strict_c99)


def check(*args):
    subprocess.run(args, check=True, timeout=180)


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
    for clock in (10_000_000, 100_000_000):
        simulate(rtl, "burst_tb", clock, 400_000)
    check(sys.executable, HW_TESTS / "timing.py", *([] if args.update_figures else ["--check"]))


def firmware_tests():
    cc = strict_c99()

    def run_test(name, *sources):
        exe = BUILD / (name + (".exe" if os.name == "nt" else ""))
        check(*cc, FW_TESTS / (name + ".c"), *sources, "-o", exe)
        check(exe)

    saved = "-DWYF_PROFILE={7,0,-3000,0}"
    dual = ["-DWYF_SECOND_BASEADDR=0x40010000", "-DWYF_SECOND_PROFILE={8,0,500,0}",
            "-DWYF_FILTER_MODE=VL53L0X_FILTER_KALMAN", "-DWYF_SAMPLE_GAP_MS=0"]
    for opts in ([], dual, ["-DWYF_MODE=WYF_OFFSET"],
                 ["-DWYF_MODE=WYF_XTALK", "-DWYF_XTALK_MM=600", saved], [saved]):
        check(*cc, *opts, "-fsyntax-only", RANGING / "main.c")
    run_test("test_driver", f"-I{IRQ}", DRIVER / "i2c_wyf.c", DRIVER / "i2c_wyf_selftest.c")
    run_test("test_platform", SENSOR / "vl53l0x_platform.c")

    # ST's trace macros use GNU variadic syntax. Keep our C99 checks strict.
    objects = []
    for src in sorted((ST / "src").glob("*.c")):
        obj = BUILD / (src.stem + ".o")
        check(*compiler(), "-std=gnu99", "-Wno-unused-parameter", "-c", src, "-o", obj)
        objects.append(obj)
    run_test("test_sensor", FW_TESTS / "sensor_model.c", *sorted(SENSOR.glob("*.c")), *objects)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=["firmware", "rtl", "both"], default="both")
    parser.add_argument("--vcd", action="store_true", help="write build/i2c.vcd")
    parser.add_argument("--update-figures", action="store_true", help="refresh README SVGs")
    args = parser.parse_args()
    if args.suite == "firmware" and (args.vcd or args.update_figures):
        parser.error("waveform options require RTL simulation")
    os.chdir(ROOT)
    BUILD.mkdir(exist_ok=True)
    if args.suite != "rtl":
        firmware_tests()
    if args.suite != "firmware":
        hardware_tests(args)


if __name__ == "__main__":
    main()
