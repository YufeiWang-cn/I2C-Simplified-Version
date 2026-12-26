"""Check local references, generated figures and user-facing examples from the root."""
import os
from pathlib import Path
import re
import subprocess
from urllib.parse import unquote
import xml.etree.ElementTree as ET

from project import BOARD, IRQ, RANGING, ROOT, SENSOR, strict_c99


def read(path):
    return Path(path).read_text(encoding="utf-8-sig")


def links(doc):
    text = read(doc)
    assert text.count("<details>") == text.count("</details>"), doc
    assert text.count("```") % 2 == 0, doc
    count = 0
    for target in re.findall(r"\]\(([^)]+)\)", text):
        if target.startswith(("https://", "http://")):
            continue
        name, _, fragment = unquote(target).partition("#")
        dest = doc.parent / name if name else doc
        assert dest.exists(), (doc, target)
        if fragment:
            titles = re.findall(r"^#+ (.+)$", read(dest), re.M)
            anchors = [re.sub(r"[^\w -]", "", t.lower()).replace(" ", "-") for t in titles]
            assert fragment in anchors, (doc, target)
        count += 1
    return count


def example_commands(doc):
    # Shell commands in the guides are run from the checkout root.
    files = re.findall(r"^(?:python3|node|yosys -s|tclsh|vivado -mode batch -source) (\S+)",
                       read(doc), re.M)
    for name in files:
        if name != "-m":
            assert Path(name).is_file(), (doc, name)


def main():
    os.chdir(ROOT)
    docs = [Path("README.md"), Path("README.en.md"), Path("docs/gallery.md"),
            Path("docs/migration.md"), Path("docs/calibration.md"),
            Path("docs/verification.md"), Path("third_party/vl53l0x/README.md"),
            IRQ / "README.md"]
    count = sum(links(p) for p in docs)
    for doc in docs:
        example_commands(doc)
    zh, en, gallery = map(read, docs[:3])
    figures = sorted(Path("docs").rglob("*.svg"))
    for path in figures:
        assert ET.parse(path).find("{*}title") is not None, path
        assert path.relative_to("docs").as_posix() in gallery, path
        assert path.as_posix() in zh or path.name == "history.svg", path
    for name in ("write", "read", "burst", "clear"):
        assert "docs/timing/" + name + ".svg" in en, name
    for doc in (zh, en, gallery):
        assert "figures/monitor.png" in doc
    uart = "sensor,raw_mm,filtered_mm"
    for doc in (zh, en, read(RANGING / "main.c"), read("docs/figures/serial.svg")):
        assert uart in doc
    for filename, pins in (("i2c", (("V17", "scl"), ("V18", "sda"))),
                           ("second", (("T16", "scl_1"), ("R17", "sda_1")))):
        xdc = read(BOARD / (filename + ".xdc"))
        for pin, port in pins:
            assert f"PACKAGE_PIN {pin} IOSTANDARD LVCMOS33}} [get_ports {{{port}}}]" in xdc
            assert pin in zh and pin in en and pin in read("docs/figures/wiring.svg")

    # A missing source in this list can leave manual Vitis imports unlinked.
    row, = [line for line in zh.splitlines() if line.startswith("|") and
            f"]({SENSOR.as_posix()})" in line and "`vl53l0x.c`" in line]
    sources = re.findall(r"`(\w+\.c)`", row)
    assert set(sources) == {p.name for p in SENSOR.glob("*.c")}, sources
    example, = [s for s in re.findall(r"```c\n(.*?)```", zh, re.S) if "run_sensor(" in s]
    subprocess.run([*strict_c99(), "-fsyntax-only", "-x", "c", "-"],
                   input=example.encode(), check=True)
    print(f"PASS: {count} local links, {len(figures)} SVGs, UART, XDC and README sample")


if __name__ == "__main__":
    main()
