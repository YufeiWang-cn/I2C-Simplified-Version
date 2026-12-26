"""Render the two checked transactions from pin transitions in nanoseconds."""
from pathlib import Path
import sys

BLUE = "#8bc5ff"
MINT = "#5eead4"
AMBER = "#ffca76"
PURPLE = "#d1b3ff"
INK = "#e9f2ff"
MUTED = "#a3b8d0"


def render(name):
    read = name == "read"
    trace = Path("build", name + ".trace").read_text().splitlines()
    points = [tuple(map(int, row.split())) for row in trace]
    events, samples = [], []
    for (_, old_clk, old_data), (t, clk, data) in zip(points, points[1:]):
        if clk and old_clk and data != old_data:
            events.append((t, "P" if data else ("Sr" if events else "S")))
        if clk and not old_clk:
            samples.append((t, data))

    # SCL also rises once to prepare Sr and once to prepare P.
    if [e for _, e in events] != (["S", "Sr", "P"] if read else ["S", "P"]):
        raise ValueError("Unexpected START or STOP sequence")
    period = samples[1][0] - samples[0][0]
    bits = samples[:18] + samples[19:-1] if read else samples[:-1]
    expected = [0x52, 0xC0, 0x53, 0xEE] if read else [0x52, 0x00, 0x01]
    roles = ["ADDR + W", "REGISTER"] + (["ADDR + R", "MODEL ID"] if read else ["DATA"])
    if len(bits) != 9 * len(expected):
        raise ValueError("Unexpected clock count")

    start, stop = events[0][0], events[-1][0]
    left, right = start - period * 0.6, stop + period * 0.85

    def x(t):
        return 106 + (t - left) * 1214 / (right - left)

    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="1360" height="376" '
           'viewBox="0 0 1360 376" role="img" aria-labelledby="title">',
           f'<title id="title">VL53L0X I2C {name} simulation, SCL and SDA</title>',
           '<rect width="1360" height="376" rx="18" fill="#0c192b"/>',
           '<g font-family="Consolas, DejaVu Sans Mono, monospace">']

    def label(px, py, value, color=INK, size=20, anchor="middle", weight=500):
        svg.append(f'<text x="{px:.1f}" y="{py}" text-anchor="{anchor}" '
                   f'font-size="{size}" font-weight="{weight}" fill="{color}">{value}</text>')

    def line(x1, y1, x2, y2, color="#263b54", width=1):
        svg.append(f'<path d="M{x1:.1f} {y1}L{x2:.1f} {y2}" stroke="{color}" '
                   f'stroke-width="{width}"/>')

    title = "READ   /   MODEL_ID" if read else "WRITE   /   SYSRANGE_START"
    label(32, 45, title, INK, 26, "start", 700)
    label(1324, 44, f"RTL SIM    /    {1e6 / period:.2f} kHz", MUTED, 20, "end")
    line(32, 66, 1328, 66)
    for i, (role, value) in enumerate(zip(roles, expected)):
        byte = bits[9*i:9*i+9]
        actual = sum(bit << (7-j) for j, (_, bit) in enumerate(byte[:8]))
        if actual != value or byte[8][1] != (read and i == 3):
            raise ValueError(f"Unexpected byte/acknowledgement at index {i}")
        l = x(byte[0][0] - period/2)
        r = x(byte[8][0] - period/2)
        color = MINT if read and i == 3 else BLUE
        label((l+r)/2, 103, f"{role}  0x{actual:02X}", color, 20, weight=700)
        line(l+4, 117, r-4, 117, color, 3)
        for j, (t, bit) in enumerate(byte):
            px = x(t + period/4)
            if j == 8:
                w = x(t + period/2) - x(t - period/2)
                svg.append(f'<rect x="{r:.1f}" y="119" width="{w:.1f}" height="183" '
                           'rx="5" fill="#362f53"/>')
                label(px, 103, "N" if bit else "A", PURPLE, 21, weight=700)
            line(x(t), 133, x(t), 257, "#485174" if j == 8 else "#20354b")
            label(px, 292, bit, PURPLE if j == 8 else INK, 19, weight=700)

    for t, symbol in events:
        line(x(t), 117, x(t), 267, AMBER, 1.5)
        label(x(t), 103, symbol, AMBER, 21, weight=700)

    for channel, high, color, title in [(1, 142, BLUE, "SCL"), (2, 218, MINT, "SDA")]:
        label(31, high+25, title, color, 22, "start", 700)
        path = f"M106 {high}"
        for previous, point in zip(points, points[1:]):
            if point[channel] != previous[channel]:
                path += f"H{x(point[0]):.1f}V{high + 37*(1-point[channel])}"
        svg.append(f'<path d="{path}H1320" fill="none" stroke="{color}" '
                   'stroke-width="3" stroke-linejoin="round"/>')
    for t, _ in events:
        svg.append(f'<circle cx="{x(t):.1f}" cy="236.5" r="5" fill="{AMBER}"/>')
    line(32, 317, 1328, 317)
    label(32, 353, "S  START" + ("     Sr  RESTART" if read else "") + "     P  STOP",
          AMBER, 19, "start")
    label(1325, 353, "A  TARGET ACK" + ("     N  MASTER NACK" if read else ""),
          PURPLE, 19, "end")
    return "\n".join(svg + ["</g>", "</svg>", ""])


if __name__ == "__main__":
    for transaction in ("read", "write"):
        out = Path("docs/timing", transaction + ".svg")
        figure = render(transaction)
        if "--check" in sys.argv:
            if out.read_text(encoding="utf-8") != figure:
                sys.exit(f"{out} differs from simulation. Run tests/run.py --update-figures")
        else:
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(figure, encoding="utf-8")
    print("PASS timing: decoded pin traces match both README figures")
