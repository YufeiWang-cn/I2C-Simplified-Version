"use strict";

const $ = id => document.getElementById(id);
const channels = [[], []];
const messages = [];
let sequence = 0;
let paused = false;
let pendingFrame = false;
let stopDemo = null;
let stopSerial = null;

function mode(label, type) {
    $("mode").textContent = label;
    $("mode").dataset.type = type;
}

function log(line) {
    messages.push(line);
    if (messages.length > 10) messages.shift();
    $("log").textContent = messages.join("\n");
    $("note").textContent = line;
}

function accept(line) {
    const sample = parseFrame(line);
    if (!sample) return log(line);

    const rows = channels[sample.id];
    sample.seq = ++sequence;
    rows.push(sample);
    if (rows.length > 5000) rows.shift();
    if (sample.raw === null) log(line);
    $("save").disabled = false;
    schedule();
}

// Pausing freezes display updates while both channels continue recording.
function schedule() {
    if (paused || pendingFrame) return;
    pendingFrame = true;
    requestAnimationFrame(() => {
        pendingFrame = false;
        if (!paused) render();
    });
}

function render() {
    const rows = channels[Number($("channel").value)];
    const last = rows[rows.length - 1];
    const valid = rows.reduce((n, row) => n + (row.raw !== null), 0);
    $("raw").textContent = last?.raw ?? "—";
    $("filtered").textContent = last?.filtered ?? "—";
    $("count").textContent = valid;
    $("invalid").textContent = rows.length - valid;
    drawDistanceChart($("chart"), rows);
}

function pause(value) {
    paused = value;
    $("freeze").textContent = paused ? "继续显示" : "暂停显示";
    $("freeze").setAttribute("aria-pressed", String(paused));
    if (!paused) schedule();
}

function reset() {
    channels.forEach(rows => rows.length = 0);
    messages.length = 0;
    sequence = 0;
    $("save").disabled = true;
    pause(false);
    log("等待数据。无效样本会在曲线上留出断点。");
}

function exportSamples() {
    const rows = channels.flat().sort((a, b) => a.seq - b.seq);
    const source = $("mode").dataset.type === "demo" ? "demo" : "vl53l0x";
    const link = document.createElement("a");
    link.href = URL.createObjectURL(new Blob([toCsv(rows)], {type: "text/csv;charset=utf-8"}));
    link.download = source + "-samples.csv";
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 1000);
}

function toggleDemo() {
    if (stopDemo) {
        stopDemo();
        stopDemo = null;
        mode("演示已停止", "demo");
        $("connect").disabled = false;
        $("demo").textContent = "演示数据";
        return;
    }

    reset();
    stopDemo = startDemo(accept);
    mode("演示数据", "demo");
    $("connect").disabled = true;
    $("demo").textContent = "停止演示";
    log("模拟双路数据 · 5 点中值滤波 · 未连接真实设备");
}

function serialReady(stop) {
    reset();
    stopSerial = stop;
    mode("串口已连接", "live");
    $("connect").textContent = "断开串口";
    $("connect").disabled = false;
}

async function toggleSerial() {
    if (stopSerial) {
        $("connect").disabled = true;
        await stopSerial();
        return;
    }
    if (!navigator.serial) {
        log("此页面无法访问串口。请从 localhost 使用 Chrome 或 Edge 打开。");
        return;
    }

    $("demo").disabled = $("connect").disabled = true;
    try {
        const stopped = await readSerial(navigator.serial, accept, serialReady);
        log(stopped ? "采集已停止，数据可导出。" : "串口已断开，可重新连接。");
    } catch (error) {
        if (error.name !== "NotFoundError") log("串口错误 · " + error.message);
    } finally {
        if (stopSerial) mode("未连接", "offline");
        stopSerial = null;
        $("connect").textContent = "连接串口";
        $("demo").disabled = $("connect").disabled = false;
    }
}

$("channel").onchange = () => pause(false);
$("freeze").onclick = () => pause(!paused);
$("reset").onclick = reset;
$("save").onclick = exportSamples;
$("demo").onclick = toggleDemo;
$("connect").onclick = toggleSerial;
window.addEventListener("resize", schedule);
schedule();
