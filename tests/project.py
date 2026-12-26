"""Repository paths and build inputs shared by the test and documentation checks."""
import os
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path("build")
IP = Path("hardware/ip/i2c_wyf")
BOARD = Path("hardware/boards/pynq-z1")
DRIVER = IP / "drivers/i2c_wyf_v2_0/src"
RANGING = Path("software/apps/ranging")
IRQ = Path("software/apps/irq")
SENSOR = Path("software/lib/vl53l0x")
ST = Path("third_party/vl53l0x/core")
HW_TESTS = Path("tests/hardware")
FW_TESTS = Path("tests/firmware")


def compiler():
    includes = (FW_TESTS / "stubs", DRIVER, SENSOR, ST / "inc")
    return [os.environ.get("CC", "gcc"), "-O2", "-Wall", "-Wextra",
            *(f"-I{path}" for path in includes)]


def strict_c99():
    return compiler() + ["-std=c99", "-Werror", "-pedantic"]


def rtl_sources():
    """Compile the sources listed in the actual Vivado package."""
    ip = ET.parse(IP / "component.xml")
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
        files = [IP / node.text for node in group.findall("s:file/s:name", ns)]
        for path in files:
            if IP.resolve() not in path.resolve().parents:
                raise ValueError(f"Package input is outside the IP directory: {path}")
            if not path.is_file():
                raise FileNotFoundError(path)
        groups[group.findtext("s:name", namespaces=ns)] = files
    rtl = groups["xilinx_verilogsynthesis_view_fileset"]
    if rtl != groups["xilinx_verilogbehavioralsimulation_view_fileset"]:
        raise ValueError("Synthesis and simulation source lists differ")
    if len(rtl) != len(set(rtl)) or set(rtl) != set((IP / "rtl").rglob("*.v")):
        raise ValueError("Every Verilog source must appear exactly once in both file sets")
    return rtl
