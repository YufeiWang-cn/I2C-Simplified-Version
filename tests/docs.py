"""Check local references, generated figures and user-facing examples from the root."""
import os
from pathlib import Path
import re
import subprocess
from urllib.parse import unquote
import xml.etree.ElementTree as ET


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


def main():
    docs = [Path(p) for p in ("README.md", "README.en.md", "图片/README.md",
                              "代码备份/README.md", "docs/calibration.md",
                              "docs/verification.md", "third_party/vl53l0x/README.md",
                              "examples/irq/README.md")]
    count = sum(links(p) for p in docs)
    zh, en, gallery = map(read, docs[:3])
    figures = sorted(Path("docs").rglob("*.svg"))
    for path in figures:
        assert ET.parse(path).find("{*}title") is not None, path
        assert path.as_posix() in gallery, path
        assert path.as_posix() in zh or path.name == "history.svg", path
    for name in ("write", "read", "burst", "clear"):
        assert "docs/timing/" + name + ".svg" in en, name
    for doc in (zh, en, gallery):
        assert "docs/figures/monitor.png" in doc
    uart = "sensor,raw_mm,filtered_mm"
    for doc in (zh, en, read("examples/vl53l0x/main.c"), read("docs/figures/serial.svg")):
        assert uart in doc
    for filename, pins in (("i2c", (("V17", "scl"), ("V18", "sda"))),
                           ("second", (("T16", "scl_1"), ("R17", "sda_1")))):
        xdc = read(f"examples/pynq-z1/{filename}.xdc")
        for pin, port in pins:
            assert f"PACKAGE_PIN {pin} IOSTANDARD LVCMOS33}} [get_ports {{{port}}}]" in xdc
            assert pin in zh and pin in en and pin in read("docs/figures/wiring.svg")
    example, = [s for s in re.findall(r"```c\n(.*?)```", zh, re.S) if "run_sensor(" in s]
    subprocess.run([os.environ.get("CC", "gcc"), "-std=c99", "-Wall", "-Wextra", "-Werror",
                    "-pedantic", "-Itests/c", "-Idrivers/i2c_wyf_v2_0/src", "-Iexamples/vl53l0x",
                    "-Ithird_party/vl53l0x/core/inc", "-fsyntax-only", "-x", "c", "-"], input=example.encode(), check=True)
    print(f"PASS: {count} local links, {len(figures)} SVGs, UART, XDC and README sample")


if __name__ == "__main__":
    main()
