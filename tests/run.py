"""Run from the repository root with Python 3, GCC and Icarus Verilog."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

BUILD = Path("build")
DRIVER = "drivers/i2c_wyf_v2_0/src"
DEMO = "examples/vl53l0x"
ST = "third_party/vl53l0x/core"


def check(*args):
    subprocess.run(args, check=True, timeout=180)


def rtl_sources():
    """Compile the sources listed in the actual Vivado package."""
    ip = ET.parse("component.xml")
    ns = {"s": "http://www.spiritconsortium.org/XMLSchema/SPIRIT/1685-2009"}
    root = ip.getroot()
    if root.findtext("s:version", namespaces=ns) != "2.0":
        raise ValueError("Expected IP version 2.0")
    for params in ("s:parameters/s:parameter", "s:model/s:modelParameters/s:modelParameter"):
        values = {p.findtext("s:name", namespaces=ns): p.findtext("s:value", namespaces=ns)
                  for p in root.findall(params, ns)}
        if values["C_S00_AXI_ADDR_WIDTH"] != "12" or values["C_S00_AXI_DATA_WIDTH"] != "32":
            raise ValueError("Package must fully decode 4 KiB on a 32-bit AXI port")
    block = root.find("s:memoryMaps/s:memoryMap/s:addressBlock", ns)
    offsets = {p.findtext("s:name", namespaces=ns): p.findtext("s:value", namespaces=ns)
               for p in block.findall("s:parameters/s:parameter", ns)}
    if (block.findtext("s:range", namespaces=ns) != "4096" or
            offsets.get("OFFSET_BASE_PARAM") != "C_S00_AXI_BASEADDR" or
            offsets.get("OFFSET_HIGH_PARAM") != "C_S00_AXI_HIGHADDR"):
        raise ValueError("Address block must bind the BSP base and high address parameters")
    pins = {p.findtext("s:name", namespaces=ns): p.findtext("s:wire/s:direction", namespaces=ns)
            for p in root.findall("s:model/s:ports/s:port", ns)}
    if any(pins[k] != d for k, d in (("scl", "inout"), ("sda", "inout"), ("irq", "out"))):
        raise ValueError("Wrong I/O directions")
    groups = {}
    for group in ip.findall("s:fileSets/s:fileSet", ns):
        files = [node.text for node in group.findall("s:file/s:name", ns)]
        for name in files:
            if not Path(name).is_file():
                raise FileNotFoundError(name)
        groups[group.findtext("s:name", namespaces=ns)] = files
    rtl = groups["xilinx_verilogsynthesis_view_fileset"]
    if rtl != groups["xilinx_verilogbehavioralsimulation_view_fileset"]:
        raise ValueError("Synthesis and simulation source lists differ")
    return rtl


def simulate(rtl, bench, params=(), flags=()):
    output = "build/" + bench + ".vvp"
    check("iverilog", "-g2012", "-Wall", "-Itests", "-s", bench, "-o", output,
          *params, *rtl, "tests/" + bench + ".sv")
    check("vvp", output, *flags)


def host_tests():
    common = [os.environ.get("CC", "gcc"), "-O2", "-Wall", "-Wextra",
              "-Itests/c", "-I" + DRIVER, "-I" + DEMO, "-I" + ST + "/inc"]
    cc = common + ["-std=c99", "-Werror", "-pedantic"]

    def run_test(name, *sources):
        exe = "build/" + name + (".exe" if os.name == "nt" else "")
        check(*cc, "tests/c/" + name + ".c", *sources, "-o", exe)
        check(exe)

    saved = "-DWYF_PROFILE={7,0,-3000,0}"
    dual = ["-DWYF_SECOND_BASEADDR=0x40010000", "-DWYF_SECOND_PROFILE={8,0,500,0}",
            "-DWYF_FILTER_MODE=VL53L0X_FILTER_KALMAN", "-DWYF_SAMPLE_GAP_MS=0"]
    for opts in ([], dual, ["-DWYF_MODE=WYF_OFFSET"],
                 ["-DWYF_MODE=WYF_XTALK", "-DWYF_XTALK_MM=600", saved], [saved]):
        check(*cc, *opts, "-fsyntax-only", DEMO + "/main.c")
    run_test("test_driver", DRIVER + "/i2c_wyf.c", DRIVER + "/i2c_wyf_selftest.c")
    platform = DEMO + "/vl53l0x_platform.c"
    run_test("test_platform", platform)

    # ST's trace macros use GNU variadic syntax. Keep our C99 checks strict.
    objects = []
    for src in sorted(Path(ST, "src").glob("*.c")):
        obj = BUILD / (src.stem + ".o")
        check(*common, "-std=gnu99", "-Wno-unused-parameter", "-c", src, "-o", obj)
        objects.append(obj)
    run_test("test_sensor", "tests/c/sensor_model.c", platform,
             DEMO + "/vl53l0x.c", *objects)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vcd", action="store_true", help="write build/i2c.vcd")
    parser.add_argument("--update-figures", action="store_true", help="refresh README SVGs")
    args = parser.parse_args()
    BUILD.mkdir(exist_ok=True)
    rtl = rtl_sources()
    host_tests()
    simulate(rtl, "axi_tb")
    simulate(rtl, "i2c_tb", flags=["+trace"] + (["+vcd"] if args.vcd else []))
    # PYNQ-Z1 walkthrough: PS FCLK_CLK0 drives the AXI bus at 100 MHz.
    simulate(rtl, "i2c_tb", ["-Pi2c_tb.CLK_HZ=100000000"])
    simulate(rtl, "i2c_tb", ["-Pi2c_tb.CLK_HZ=10000000", "-Pi2c_tb.I2C_HZ=73000"])
    simulate(rtl, "i2c_tb", ["-Pi2c_tb.CLK_HZ=75000000"])
    simulate(rtl, "i2c_tb", ["-Pi2c_tb.CLK_HZ=100000000", "-Pi2c_tb.I2C_HZ=400000"])
    simulate(rtl, "burst_tb", flags=["+trace"])
    for clock in (10000000, 100000000):
        simulate(rtl, "burst_tb", [f"-Pburst_tb.CLK_HZ={clock}", "-Pburst_tb.I2C_HZ=400000"])
    check(sys.executable, "tests/timing.py", *([] if args.update_figures else ["--check"]))


if __name__ == "__main__":
    main()
