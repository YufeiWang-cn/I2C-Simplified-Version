"use strict";

// Render one channel. Sampling, retention and animation timing belong to the UI.
function drawDistanceChart(canvas, rows) {
    const points = rows.slice(-120);
    const values = points.filter(r => r.raw !== null).flatMap(r => [r.raw, r.filtered]);
    const dpr = window.devicePixelRatio || 1;
    const w = canvas.clientWidth;
    const h = canvas.clientHeight;
    canvas.width = w * dpr;
    canvas.height = h * dpr;
    const ctx = canvas.getContext("2d");
    ctx.scale(dpr, dpr);

    const lo = values.length ? Math.min(...values) : 0;
    const hi = values.length ? Math.max(...values) : 1000;
    const step = Math.max(10, Math.ceil((hi - lo) / 40) * 10);
    const base = Math.max(0, Math.floor(lo / step) * step - step);
    const top = base + 6 * step;
    const x = i => 56 + (w - 72) * i / Math.max(1, points.length - 1);
    const y = v => 31 + (h - 68) * (top - v) / (top - base);

    function drawAxes() {
        ctx.font = "13px Consolas, monospace";
        ctx.fillStyle = "#a3b8d0";
        ctx.fillText("mm", 12, 15);
        ctx.textAlign = "right";
        ctx.lineWidth = 1;
        ctx.strokeStyle = "#29415e";
        for (let i = 0; i <= 6; i++) {
            const tick = base + i * step;
            ctx.fillText(tick, 46, y(tick) + 4);
            ctx.beginPath();
            ctx.moveTo(55, y(tick));
            ctx.lineTo(w - 14, y(tick));
            ctx.stroke();
        }

        const marks = Math.min(points.length - 1, w < 500 ? 3 : 6);
        for (let i = 0; i <= marks; i++) {
            const j = Math.round(i * (points.length - 1) / Math.max(1, marks));
            ctx.textAlign = i === marks ? "right" : "center";
            ctx.fillText("#" + points[j].seq, x(j), h - 10);
        }
        if (!values.length) {
            ctx.textAlign = "center";
            ctx.fillText("等待有效样本", w / 2 + 17, h / 2 - 12);
        }
    }

    function drawSeries(field, color, width) {
        ctx.beginPath();
        ctx.lineJoin = "round";
        ctx.strokeStyle = ctx.fillStyle = color;
        ctx.lineWidth = width;
        let connected = false;
        points.forEach((row, i) => {
            if (row[field] === null) {
                connected = false; // Never draw across an invalid measurement.
                return;
            }
            const px = x(i);
            const py = y(row[field]);
            if (connected && !row.breakBefore) {
                ctx.lineTo(px, py);
            } else {
                ctx.moveTo(px, py);
                ctx.fillRect(px - 1.5, py - 1.5, 3, 3);
            }
            connected = true;
        });
        ctx.stroke();

        const last = points[points.length - 1];
        if (last && last[field] !== null) {
            ctx.beginPath();
            ctx.arc(x(points.length - 1), y(last[field]), 4, 0, Math.PI * 2);
            ctx.fill();
        }
    }

    drawAxes();
    drawSeries("raw", "#8bc5ff", 1.5);
    drawSeries("filtered", "#5eead4", 2.7);
}
