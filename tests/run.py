"""Run from the repository root with Python 3, GCC and Icarus Verilog."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import xml.etree.ElementTree as ET

BUILD = Path("build")
DRIVER = "drivers/i2c_wyf_v1_0/src"
DEMO = "examples/vl53l0x"


def check(*args):
    subprocess.run(args, check=True, timeout=180)


def rtl_sources():
    """Compile the sources listed in the actual Vivado package."""
    ip = ET.parse("component.xml")
    ns = {"s": "http://www.spiritconsortium.org/XMLSchema/SPIRIT/1685-2009"}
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
    cc = [os.environ.get("CC", "gcc"), "-std=c99", "-O2", "-Wall", "-Wextra",
          "-Werror", "-pedantic", "-Itests/c", "-I" + DRIVER, "-I" + DEMO]
    exe = "build/test_driver" + (".exe" if os.name == "nt" else "")
    check(*cc, "-fsyntax-only", DEMO + "/main.c")
    check(*cc, DRIVER + "/i2c_wyf.c", DRIVER + "/i2c_wyf_selftest.c",
          DEMO + "/vl53l0x.c", "tests/c/test_driver.c", "-o", exe)
    check(exe)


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
    simulate(rtl, "i2c_tb", ["-Pi2c_tb.CLK_HZ=10000000", "-Pi2c_tb.I2C_HZ=73000"])
    check(sys.executable, "tests/timing.py", *([] if args.update_figures else ["--check"]))


if __name__ == "__main__":
    main()
