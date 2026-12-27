"use strict";

const $ = id => document.getElementById(id);
let recording = createRecording();
const sensorStates = [null, null];
const messages = [];
let sequence = 0;
let paused = false;
let pendingFrame = false;
let selectFirst = false;
let stopDemo = null;
let session = null;
let startupFailure = null;
let calibration = null;
const startupChannels = new Set();

function mode(label, type) {
    $("mode").textContent = label;
    $("mode").dataset.type = type;
    updateNote();
}

function updateAlert(selected, source) {
    const alert = $("alert");
    const other = 1 - selected;
    const failed = sensorStates[other]?.state === "failed";
    alert.hidden = source !== "live" || (!startupFailure && !failed);
    if (alert.hidden) return;

    let title, detail;
    if (startupFailure) {
        title = "测距程序已停止";
        detail = startupFailure.stage === "filter configuration"
            ? `传感器 ${startupFailure.id} 的滤波配置无效。请检查滤波参数，重新编译并启动程序。`
            : "两路传感器的 AXI 基地址重复。请核对 WYF_SECOND_BASEADDR，重新编译并启动程序。";
        if (failed) detail += " " + sensorStates[other].line;
    } else {
        title = `传感器 ${other} 已停止`;
        detail = sensorStates[other].line;
    }
    // Keep the live region quiet while the unaffected channel keeps sampling.
    if ($("alert-title").textContent !== title) $("alert-title").textContent = title;
    if ($("alert-detail").textContent !== detail) $("alert-detail").textContent = detail;
}

function updateNote() {
    const id = Number($("channel").value);
    const sensor = sensorStates[id];
    const rows = recording.channels[id];
    const last = rows[rows.length - 1];
    const source = $("mode").dataset.type;
    const note = $("note");
    updateAlert(id, source);
    $("calibration").hidden = source !== "live" || !calibration;
    note.dataset.state = source === "offline" ? "" : sensor?.state ?? "";
    if (source === "offline") note.textContent = messages[messages.length - 1];
    else if (calibration) {
        note.dataset.state = "calibration";
        note.textContent = "曲线与计数为历史记录，等待测距程序重新启动。";
    }
    else if (sensor?.state === "failed") note.textContent = `传感器 ${id} 已停止 · ${sensor.line}`;
    else if (startupFailure) {
        note.dataset.state = "failed";
        note.textContent = `传感器 ${id} 已停止，等待测距程序重新启动。`;
    }
    else if (sensor?.state === "ready") note.textContent = `传感器 ${id} 已就绪，等待采样。`;
    // The global UART log can contain messages from the other channel.
    else if (source === "live" && (!last || sensor?.state === "waiting"))
        note.textContent = `等待传感器 ${id} 的数据。`;
    else if (source === "live") {
        note.textContent = last.raw === null
            ? `传感器 ${id} 样本无效 · RangeStatus=${last.status}`
            : `传感器 ${id} 正在采样${paused ? "，数值与曲线已暂停刷新" : ""}。`;
    }
    else if (messages.length) note.textContent = messages[messages.length - 1];
}

function log(line) {
    messages.push(line);
    if (messages.length > 10) messages.shift();
    $("log").textContent = messages.join("\n");
    updateNote();
}

function setSensorState(id, sensor) {
    // Keep a failure reason even after newer messages push it out of the log.
    sensorStates[id] = sensor;
    const option = $("channel").options[id];
    option.label = option.textContent + (sensor?.state === "failed" ? " · 已停止" : "");
    // Even when paused a stopped or restarting device has no current reading.
    if (sensor && id === Number($("channel").value)) {
        $("raw").textContent = $("filtered").textContent = "—";
    }
}

function beginProgram() {
    calibration = null;
    startupFailure = null;
    startupChannels.clear();
    recording.beginRun();
    sensorStates.forEach((_, id) => setSensorState(id, {state: "waiting"}));
}

function showCalibration(status, line) {
    beginProgram();
    calibration = status;
    const warning = status.mismatch || status.invalid;
    $("calibration").toggleAttribute("data-warning", !!warning);
    if (status.kind === "starting") {
        $("calibration-title").textContent = "正在初始化校准";
        $("calibration-detail").textContent = "等待设备输出本次校准的标靶和目标距离。";
        return;
    }
    if (warning) {
        $("calibration-title").textContent = status.invalid ? "校准参数无效" : "校准参数与标靶不符";
        const rule = status.kind === "offset"
            ? "白靶偏移校准的串扰率应为 0。" : "灰靶串扰率的 Q16.16 原始值应为 8–524287。";
        $("calibration-detail").textContent = rule + "未更新校准参数，请核对串口记录并重新校准。";
        return;
    }
    const complete = status.kind === "complete";
    if (complete) {
        // Keep the last usable result separate from the rolling UART log.
        $("profile-line").textContent = line;
        $("profile").hidden = false;
    }
    const target = status.kind === "offset" ? "白靶偏移" : "灰靶串扰";
    $("calibration-title").textContent = complete ? "校准完成" : target + "校准中";
    $("calibration-detail").textContent = complete
        ? "请从下方设备消息中另存 WYF_PROFILE，按校准流程重新编译并运行程序。"
        : `目标距离 ${status.mm} mm。请保持标靶和传感器静止，等待设备输出校准结果。`;
}

function accept(line) {
    // Drop stale readings and diagnostics immediately. Initialization can
    // fail before the header, or only one previously active bus may return.
    if (line === rangeStart) {
        beginProgram();
        return log(line);
    }
    const status = calibrationStatus(line, calibration);
    if (status) {
        showCalibration(status, line);
        return log(line);
    }
    // ranging/main.c emits startup results in sensor order, then this
    // header if at least one sensor started. A lone ready or runtime
    // failure without a header must not erase the other sensor's data.
    // A header also ends a pending calibration if its ready lines were lost.
    if (line === "sensor,raw_mm,filtered_mm" && (startupChannels.size || calibration)) {
        calibration = null;
        recording.beginRun();
        sensorStates.forEach((_, id) => {
            if (!startupChannels.has(id)) setSensorState(id, {state: "waiting"});
        });
        startupChannels.clear();
        return log(line);
    }
    const sample = recording.add(parseFrame(line));
    if (!sample) return log(line);
    // A restart may splice the target prompt onto a partial measurement.
    // These failures alone prove that the dual-channel run has ended.
    if (sample.stage === "offset target" || sample.stage === "xtalk target")
        beginProgram();
    calibration = null;
    $("save").disabled = false;
    if (stopsProgram(sample)) {
        startupFailure = sample;
        // A filter failure on sensor 1 can follow sensor 0 failing to
        // open in this same startup. Keep that independent diagnosis.
        const keepFirst = sample.stage === "filter configuration" && sample.id === 1 &&
            startupChannels.has(0) && !startupChannels.has(1) && sensorStates[0]?.state === "failed";
        if (!keepFirst) setSensorState(0, {state: "waiting"});
        setSensorState(1, {state: "waiting"});
        startupChannels.clear();
        return log(line);
    }
    startupFailure = null;
    if (sample.state === "ready" || initStages.has(sample.stage)) {
        // The firmware opens sensor 0 first. If it fails in a single-bus
        // build there is no header, so retire the previous sensor 1 now.
        if (sample.id === 0 && sample.state === "failed") {
            recording.beginRun();
            setSensorState(1, {state: "waiting"});
        }
        if (sample.id === 0 || startupChannels.has(sample.id)) startupChannels.clear();
        startupChannels.add(sample.id);
    } else {
        startupChannels.clear();
    }
    if (sample.state) {
        setSensorState(sample.id, {state: sample.state, line});
        return log(line);
    }

    if (selectFirst) {
        $("channel").value = String(sample.id);
        selectFirst = false;
    }
    if (sensorStates[sample.id]) setSensorState(sample.id, null);
    sequence = sample.seq;
    if (sample.raw === null) log(line);
    // Events update the note immediately via log(). Valid samples must also
    // clear stale alerts while the chart and statistics remain frozen.
    else if (paused) updateNote();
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
    const id = Number($("channel").value);
    const rows = recording.channels[id];
    const last = sensorStates[id] ? null : rows[rows.length - 1];
    const valid = rows.reduce((n, row) => n + (row.raw !== null), 0);
    $("raw").textContent = last?.raw ?? "—";
    $("filtered").textContent = last?.filtered ?? "—";
    $("count").textContent = valid;
    $("invalid").textContent = rows.length - valid;
    updateNote();
    drawDistanceChart($("chart"), rows);
}

function pause(value) {
    paused = value;
    $("freeze").textContent = paused ? "继续显示" : "暂停显示";
    $("freeze").setAttribute("aria-pressed", String(paused));
    // Reset and channel changes must replace the previous readings before
    // a ready/failure message can arrive, even between animation frames.
    if (paused) updateNote();
    else render();
}

function reset() {
    session?.discardPartial();
    $("profile-line").textContent = "";
    $("profile").hidden = true;
    if (calibration?.kind === "complete") calibration = null;
    if (!session) {
        calibration = null;
        startupFailure = null;
        startupChannels.clear();
        sensorStates.forEach((_, id) => setSensorState(id, null));
    }
    recording = createRecording();
    messages.length = 0;
    sequence = 0;
    $("save").disabled = true;
    log("等待数据。无效样本会在曲线上留出断点。");
    pause(false);
}

function exportSamples() {
    const rows = recording.rows();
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
    selectFirst = true;
    stopDemo = startDemo(accept);
    mode("演示数据", "demo");
    $("connect").disabled = true;
    $("demo").textContent = "停止演示";
    log("模拟双路数据 · 5 点中值滤波 · 未连接真实设备");
}

function serialReady(connection) {
    reset();
    selectFirst = true;
    session = connection;
    mode("串口已连接", "live");
    $("connect").textContent = "断开串口";
    $("connect").disabled = false;
}

async function toggleSerial() {
    if (session) {
        $("connect").disabled = true;
        await session.stop();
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
        if (session || error.name !== "NotFoundError") log("串口错误 · " + error.message);
    } finally {
        if (session) mode("未连接", "offline");
        session = null;
        $("connect").textContent = "连接串口";
        $("demo").disabled = $("connect").disabled = false;
    }
}

$("channel").onchange = () => {
    selectFirst = false;
    pause(false);
};
$("freeze").onclick = () => pause(!paused);
$("reset").onclick = reset;
$("save").onclick = exportSamples;
$("demo").onclick = toggleDemo;
$("connect").onclick = toggleSerial;
window.addEventListener("resize", schedule);
schedule();
