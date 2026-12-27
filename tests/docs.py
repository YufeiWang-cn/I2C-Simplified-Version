"""Validate project guides and monitor assets offline, including extracted ZIPs."""
import argparse
from html.parser import HTMLParser
import os
from pathlib import Path
import posixpath
import re
import subprocess
from urllib.parse import unquote, urlsplit
import xml.etree.ElementTree as ET

from project import BOARD, IP, RANGING, ROOT, SENSOR, ST, strict_c99

REPO = "https://github.com/YufeiWang-cn/I2C-Simplified-Version"
ORIGINAL = "6403e2daed8b03fa02626516d5ca14ce0f607a9a"
MONITOR = Path("tools/monitor")


def read(path):
    return Path(path).read_text(encoding="utf-8-sig")


def local_path(parent, name):
    """Enforce the spelling GitHub uses, including on case-insensitive hosts."""
    relative = posixpath.normpath(posixpath.join(parent.as_posix(), name))
    assert not relative.startswith(("/", "../")) and "\\" not in name, (parent, name)
    dest = Path()
    for part in Path(relative).parts:
        assert part != ".." and part in os.listdir(dest), (parent, name, part)
        dest /= part
    assert dest.exists() and ROOT in dest.resolve().parents, dest
    return dest


def links(doc, history):
    text = read(doc)
    assert text.count("<details>") == text.count("</details>"), doc
    assert text.count("```") % 2 == 0, doc
    count = 0
    for target in re.findall(r"\]\(([^)]+)\)", text):
        if target.startswith((REPO + "/tree/", REPO + "/blob/")):
            kind, ref, *parts = unquote(urlsplit(target[len(REPO) + 1:]).path).split("/")
            assert re.fullmatch("[0-9a-f]{40}", ref), (doc, target)
            history.add((kind, ref, "/".join(parts)))
        if target.startswith(("https://", "http://")):
            continue
        url = urlsplit(target)
        assert not url.scheme and not url.netloc, (doc, target)
        name, fragment = unquote(url.path), unquote(url.fragment)
        dest = local_path(doc.parent, name) if name else doc
        if fragment:
            body = re.sub(r"```.*?```", "", read(dest), flags=re.S)
            titles = re.findall(r"^#+ (.+)$", body, re.M)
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
            assert local_path(Path(), name).is_file(), (doc, name)
    if "http://127.0.0.1:" in read(doc):
        server, = re.findall(r"^python3 -m http\.server (\d+) --bind 127\.0\.0\.1 "
                             r"--directory (\S+)$", read(doc), re.M)
        port, directory = server
        assert f"(http://127.0.0.1:{port})" in read(doc), doc
        assert local_path(Path(), directory) == MONITOR, (doc, directory)


class Assets(HTMLParser):
    def __init__(self):
        super().__init__()
        self.files = []

    def handle_starttag(self, tag, attrs):
        attr = dict(attrs)
        if tag in ("script", "img") or (tag == "link" and attr.get("rel") == "stylesheet"):
            name = urlsplit(attr["href" if tag == "link" else "src"])
            assert not name.scheme and not name.netloc, name
            path = local_path(MONITOR, unquote(name.path))
            assert path.is_file() and MONITOR in path.parents, path
            self.files.append(path)


def monitor_assets():
    parser = Assets()
    parser.feed(read(local_path(MONITOR, "index.html")))
    parser.close()
    for ext in (".js", ".css"):
        files = [p for p in parser.files if p.suffix == ext]
        assert files and sorted(files) == sorted(MONITOR.glob("*" + ext)), files
    return len(parser.files)


def check_history(history):
    # A tag was moved. Opening its URL succeeds but no longer shows the old paths.
    for doc in ("README.md", "README.en.md", "docs/migration.md"):
        assert f"]({REPO}/tree/{ORIGINAL})" in read(doc), doc
    if history:
        for kind, ref, path in sorted(history | {("tree", ORIGINAL, "examples/vl53l0x")}):
            name = f"{ref}:{path}" if path else f"{ref}^{{tree}}"
            assert subprocess.check_output(["git", "cat-file", "-t", name]).strip() == kind.encode(), name


def check_revisions(version, history):
    """Keep earlier upgrade instructions tied to the IP they describe."""
    manifest = (IP / "component.xml").as_posix()
    revision = ET.parse(manifest).findtext(".//{*}coreRevision")
    assert revision and f"rev. {revision} " in read("docs/figures/core.svg")
    assert re.search(rf"封装修订号[^`。.]*`{revision}`", read("README.md"))
    assert f"packaging revision `{revision}`" in read("README.en.md")
    guide = read("docs/migration.md")
    sections = guide.split("\n## ")[1:]
    current = sections[0]
    assert current.splitlines()[0].endswith(version)
    assert f"`coreRevision` 为 {revision}" in current
    for tag, expected in (("v2.0.1", "2"), ("v2.0.3", "3"), ("v2.0.4", "4"),
                          ("v2.0.5", "5"), ("v2.0.6", "6"), ("v2.0.7", "7"),
                          ("v2.0.8", "8"), ("v2.0.9", "8"), ("v2.0.10", "8"),
                          ("v2.0.11", "8")):
        section, = [s for s in sections if s.splitlines()[0].endswith(tag)]
        assert re.search(rf"`coreRevision` 为 `?{expected}\b", section), tag
        ref, = re.findall(rf"{re.escape(REPO)}/blob/([0-9a-f]{{40}})/{re.escape(manifest)}\)", section)
        if history:
            xml = subprocess.check_output(["git", "show", f"{ref}:{manifest}"])
            assert ET.fromstring(xml).findtext(".//{*}coreRevision") == expected, tag


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--history", action="store_true",
                        help="also verify archived directories and IP manifests in a full Git checkout")
    args = parser.parse_args()
    os.chdir(ROOT)
    docs = list(Path().glob("*.md"))
    for directory in ("docs", "hardware", "software", "tests", "third_party", "tools"):
        docs.extend(Path(directory).rglob("*.md"))
    history = set()
    count = sum(links(p, history) for p in docs)
    check_history(history if args.history else None)
    assets = monitor_assets()
    for doc in docs:
        example_commands(doc)
    zh, en, gallery = map(read, ("README.md", "README.en.md", "docs/gallery.md"))
    figures = sorted(Path("docs").rglob("*.svg"))
    for path in figures:
        assert ET.parse(path).find("{*}title") is not None, path
        assert path.relative_to("docs").as_posix() in gallery, path
        assert path.as_posix() in zh or path.name == "history.svg", path
    for name in ("write", "read", "burst", "clear"):
        assert "docs/timing/" + name + ".svg" in en, name
    # The release title, download links, hardware diagram and monitor carry
    # the project version. The IP version in component.xml is independent.
    version, = re.findall(r"v\d+\.\d+\.\d+$", zh.splitlines()[0])
    check_revisions(version, args.history)
    for guide in (en, read("docs/calibration.md"), read("docs/verification.md")):
        assert guide.splitlines()[0].endswith(" " + version), guide.splitlines()[0]
    for doc in (zh, en):
        assert f"]({REPO}/releases/tag/{version})" in doc
    for asset in (Path("docs/figures/core.svg"), MONITOR / "index.html"):
        assert version + "<" in read(asset), asset
    for name in ("monitor", "monitor-fault", "monitor-paused", "monitor-empty",
                 "monitor-startup", "monitor-mixed", "monitor-calibration", "monitor-profile",
                 "monitor-conflict", "monitor-invalid"):
        path = Path(f"docs/figures/{name}.png")
        assert path.read_bytes().startswith(b"\x89PNG\r\n\x1a\n"), path
        for doc in (zh, en, gallery):
            assert f"figures/{name}.png" in doc, path
    for doc in (zh, en, gallery, read("docs/calibration.md")):
        assert "figures/xtalk-rate.svg" in doc
        assert "figures/timing-budget.svg" in doc
        assert "figures/vcsel.svg" in doc
        assert "figures/phase-recovery.svg" in doc
        assert "figures/sigma-xtalk.svg" in doc
        assert "figures/final-restore.svg" in doc
        assert "figures/uart-reset.svg" in doc
        assert "figures/monitor-invalid.png" in doc
        assert "figures/monitor-conflict.png" in doc
        assert "figures/monitor-profile.png" in doc
        assert "figures/monitor-calibration.png" in doc
    # Keep boot markers and the startup sequence consistent across firmware,
    # serial tools, screenshots' source page and both quick starts.
    markers = re.findall(r'xil_printf\("(![A-Z_]+)\\r\\n"\);', read(RANGING / "main.c"))
    assert markers == ["!WYF_RANGE", "!WYF_CAL"]
    reset = read("docs/figures/uart-reset.svg")
    for marker, name in zip(markers, ("rangeStart", "calibrationStart")):
        assert f'const {name} = "{marker}"' in read(MONITOR / "protocol.js")
        for path in (MONITOR / "index.html", "tests/monitor/browser.test.cjs"):
            assert marker in read(path), (marker, path)
        assert marker in reset
        for guide in (zh, en, read("docs/calibration.md"), read("docs/migration.md"),
                      read("docs/verification.md")):
            assert marker in guide and "figures/uart-reset.svg" in guide
    example = ["!WYF_RANGE", "sensor=0 ready ID=0xEE recovered=0",
               "sensor,raw_mm,filtered_mm", "0,300,300"]
    for guide in (zh, en, read("docs/calibration.md")):
        assert "\n".join(example) in guide
    diagram = read("docs/figures/serial.svg")
    positions = [diagram.index(f">{s}<") for s in example]
    assert positions == sorted(positions)
    for sample in ("0,300,300", "0,300,3", "1,550,550"):
        assert sample in reset and sample in read("tests/monitor/browser.test.cjs")
    # The two budget sweeps exercise distinct changes with PRE off.
    timing = read("tests/firmware/test_parameters.c")
    restore, shared = timing.split("static void test_shared_clock(void)")
    chart = read("docs/figures/final-restore.svg")
    sweep = r"us = (\d+); us <= (\d+); us \+= (\d+)"
    scan = re.search(sweep, restore)
    assert scan
    lo, hi, step = map(int, scan.groups())
    total = len(range(lo, hi + 1, step))
    blocked = int(re.search(r"assert\(rejected == (\d+)\)", restore).group(1))
    for label in (f"{total} 组均可采样", f"{blocked} 组拦截", f"{total - blocked} 组可采样",
                  f"{lo:,}–{hi:,} µs", f"步长 {step} µs", f"{lo:,}–{lo + (blocked - 1) * step:,} µs"):
        assert label in chart, label
    chart = read("docs/figures/vcsel.svg")
    lo, hi, step = map(int, re.search(sweep, shared).groups())
    cutoff = int(re.search(r"if \(us <= (\d+)\)", shared).group(1))
    blocked = len(range(lo, cutoff + 1, step))
    direct = len(range(lo, hi + 1, step)) - blocked
    for label in (f"{lo:,}–{hi:,} µs", f"步长 {step} µs", f"{direct} 组直接可用",
                  f"{blocked} 组重设预算后恢复"):
        assert label in chart, label
    assert "8–524287" in read(MONITOR / "index.html")
    assert "8–524287" in read(MONITOR / "monitor.js")

    # Check that the values printed in the diagram agree with the
    # actual regression case, including the direction of the decision.
    chart = read("docs/figures/sigma-xtalk.svg")
    case = re.search(r"\{13, 20, 12, 124, (\d+), (\d+), (\d+)\}",
                     read("tests/firmware/test_limits.c"))
    assert case
    distance, before, after = map(int, case.groups())
    for number in (distance - 1, distance, before, after, 18 << 16):
        assert f">{number:,}<" in chart or f"{number:,} mm" in chart or f"（原始值 {number:,}）" in chart
    assert min(before, after) > (18 << 16) and "983,000" in chart
    for guide in (zh, en, read("docs/migration.md")):
        for header in ("board_config.h", "board_value.h"):
            assert f"software/apps/ranging/{header}" in guide
            assert (RANGING / header).is_file()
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
    st_count, = re.findall(r"third_party/vl53l0x/core/src` 下全部 (\d+) 个", zh)
    assert int(st_count) == len(list((ST / "src").glob("*.c")))
    second = "#define WYF_SECOND_BASEADDR XPAR_I2C_WYF_1_S00_AXI_BASEADDR"
    assert second in zh and second in read("docs/calibration.md")
    config = re.sub(r"/\*.*?\*/", "", read(RANGING / "board_config.h"), flags=re.S)
    assert "// " + second in config.splitlines(), "Keep the second bus opt-in on its own line"
    example, = [s for s in re.findall(r"```c\n(.*?)```", zh, re.S) if "run_sensor(" in s]
    subprocess.run([*strict_c99(), "-fsyntax-only", "-x", "c", "-"],
                   input=example.encode(), check=True)
    print(f"PASS: {len(docs)} guides, {count} local links, {len(history)} historical links, "
          f"{assets} monitor assets, {len(figures)} SVGs, UART, XDC and README sample")


if __name__ == "__main__":
    main()
