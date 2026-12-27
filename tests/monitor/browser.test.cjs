"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {pathToFileURL} = require("node:url");
const {chromium} = require("playwright");

const root = path.resolve(__dirname, "../..");
const preview = path.join(root, "build/monitor-preview.png");
const sampleHeader = "sequence,sensor,raw_mm,filtered_mm,range_status";
const eventHeader = sampleHeader + ",event,stage,rc,st,recovered";

async function exportCsv(page, filename, savePath) {
    const [download] = await Promise.all([page.waitForEvent("download"), page.click("#save")]);
    assert.equal(download.suggestedFilename(), filename);
    if (savePath) await download.saveAs(savePath);
    return fs.readFileSync(await download.path(), "utf8").trim().split(/\r?\n/);
}

async function testDemo(page) {
    await page.click("#demo");
    await page.waitForFunction(() => Number(document.querySelector("#count").textContent) >= 120);
    await page.screenshot({path: preview});

    await page.click("#freeze");
    const count = Number(await page.textContent("#count"));
    await page.waitForFunction(n => sequence > 2 * n, count);
    assert.equal(Number(await page.textContent("#count")), count);
    await page.selectOption("#channel", "1");
    await page.waitForFunction(n => Number(document.querySelector("#count").textContent) > n, count);
    const rows = await exportCsv(page, "demo-samples.csv");
    assert.equal(rows[0], sampleHeader);
    assert(rows.length > 2 * count && rows[2].startsWith("2,1,"));
    await page.click("#demo");
    await page.click("#reset");
    await page.waitForFunction(() => document.querySelector("#count").textContent === "0");
}

async function installSerial(page) {
    await page.evaluate(() => {
        let controller;
        const port = {
            async open(options) {
                if (options.baudRate !== 115200) throw Error("Unexpected baud rate");
                window.portClosed = false;
                this.readable = new ReadableStream({start(c) { controller = c; }});
            },
            async close() {
                window.portClosed = true;
            }
        };
        Object.defineProperty(navigator, "serial", {value: {requestPort: async () => port}});
        window.emitChunk = line => controller.enqueue(new TextEncoder().encode(line));
        window.unplug = () => controller.close();

        // Record the actual canvas paths. The final two strokes are the raw
        // and filtered series. M starts a segment, L joins adjacent samples.
        const ctx = document.querySelector("#chart").getContext("2d");
        let path = "";
        window.paths = [];
        for (const method of ["beginPath", "moveTo", "lineTo", "stroke"]) {
            const original = ctx[method].bind(ctx);
            ctx[method] = (...args) => {
                if (method === "beginPath") path = "";
                if (method === "moveTo") path += "M";
                if (method === "lineTo") path += "L";
                if (method === "stroke") window.paths.push(path);
                return original(...args);
            };
        }
    });
}

async function receive(page, text, selector, expected) {
    await page.evaluate(chunk => window.emitChunk(chunk), text);
    await page.waitForFunction(([selector, expected]) =>
        document.querySelector(selector).textContent === expected, [selector, expected]);
}

async function testSerial(page) {
    await installSerial(page);
    assert.equal(await page.inputValue("#channel"), "1");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.evaluate(() => window.emitChunk("0,38"));
    await receive(page, "7,385\r\n0,12", "#filtered", "385");
    assert.equal(await page.inputValue("#channel"), "0");

    // A reconnect or reset can be followed by a fault before the next
    // animation frame. Check the visible state in the same event-loop turn.
    const cleared = await page.evaluate(() => {
        document.querySelector("#reset").click();
        return ["count", "invalid", "raw", "filtered"].map(id =>
            document.getElementById(id).textContent);
    });
    assert.deepEqual(cleared, ["0", "0", "—", "—"]);
    await receive(page, "3,123\r\n0,105,104\n1,200,200\n0,109,108\n", "#raw", "109");
    assert.equal(await page.textContent("#count"), "2");
    await receive(page, "sensor=0 invalid RangeStatus=2\n", "#invalid", "1");
    assert.equal(await page.textContent("#raw"), "—");
    assert.match(await page.textContent("#note"), /RangeStatus=2/);
    await receive(page, "0,111,110\n0,113,112\n", "#raw", "113");
    assert.doesNotMatch(await page.textContent("#note"), /RangeStatus/);
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MLML", "MLML"]);

    await testSensorRecovery(page);

    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    assert(await page.evaluate(() => window.portClosed));
    const rows = await exportCsv(page, "vl53l0x-samples.csv");
    assert.deepEqual(rows, [
        eventHeader,
        "1,0,105,104,0,,,,,", "2,1,200,200,0,,,,,", "3,0,109,108,0,,,,,", "4,0,,,2,,,,,",
        "5,0,111,110,0,,,,,", "6,0,113,112,0,,,,,", ",0,,,,failed,measure,-11,-1,",
        "7,1,,,4,,,,,", "8,1,201,201,0,,,,,", ",0,,,,ready,,,,1", "9,0,119,118,0,resume,,,,",
        ",1,,,,failed,configuration,,,", "10,1,211,211,0,resume,,,,"
    ]);
}

async function testSensorRecovery(page) {
    const failure = "sensor=0 failed at measure (rc=-11, ST=-1). Check setup and reset.\n";
    const other = "sensor=1 invalid RangeStatus=4\n1,201,201\n";
    await receive(page, failure + other + "diagnostic\n".repeat(10), "#raw", "—");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.match(await page.textContent("#note"), /传感器 0 已停止.*rc=-11/);
    assert.doesNotMatch(await page.textContent("#log"), /failed/);
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= 378));
    await page.selectOption("#channel", "1");
    await page.waitForFunction(() => document.querySelector("#raw").textContent === "201");
    await page.selectOption("#channel", "0");
    await page.waitForSelector("#note[data-state=failed]");
    assert.equal(await page.textContent("#raw"), "—");
    await page.evaluate(() => window.emitChunk("sensor=0 ready ID=0xEE recovered=1\n"));
    await page.waitForSelector("#note[data-state=ready]");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, "0,119,118\n", "#raw", "119");
    assert.equal(await page.textContent("#filtered"), "118");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MLMLM", "MLMLM"]);

    // A resumed stream may start with a sample if we missed the ready line.
    await page.selectOption("#channel", "1");
    await page.evaluate(() => window.emitChunk("sensor=1 failed at configuration\n"));
    await page.waitForSelector("#note[data-state=failed]");
    await receive(page, "1,211,211\n", "#raw", "211");
    assert.equal(await page.getAttribute("#note", "data-state"), "");
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= 378));
}

async function testReconnect(page) {
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.selectOption("#channel", "0");
    await receive(page, "1,220,220\n0,99,99\n", "#raw", "99");
    assert.equal(await page.textContent("#count"), "1");
    await page.evaluate(() => window.unplug());
    await page.waitForSelector("[data-type=offline]");
    assert(await page.evaluate(() => window.portClosed));
    assert.match(await page.textContent("#note"), /串口已断开/);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"),
                     [sampleHeader, "1,1,220,220,0", "2,0,99,99,0"]);
}

async function testTerminalFailure(page) {
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.evaluate(() => window.emitChunk(
        "sensor=0 failed at model ID (rc=-3, ST=-1). Check setup and reset.\n"));
    await page.waitForSelector("#note[data-state=failed]");
    assert.equal(await page.textContent("#count"), "0");
    assert.equal(await page.textContent("#invalid"), "0");
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"),
                     [eventHeader, ",0,,,,failed,model ID,-3,-1,"]);

    await page.click("#reset");
    assert(await page.isDisabled("#save"));
    await page.evaluate(() => window.emitChunk("sensor=0 ready ID=0xEE recovered=1\n"));
    await page.waitForSelector("#note[data-state=ready]");
    await page.evaluate(() => window.unplug());
    await page.waitForSelector("[data-type=offline]");
    assert.match(await page.textContent("#note"), /串口已断开/);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"),
                     [eventHeader, ",0,,,,ready,,,,1"]);
}

async function testPausedRecovery(page) {
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, "0,100,98\n", "#raw", "100");
    await page.click("#freeze");
    const strokes = await page.evaluate(() => window.paths.length);
    async function expectActive(chunk, seq) {
        await page.evaluate(text => window.emitChunk(text), chunk);
        await page.waitForFunction(n => sequence >= n, seq);
        assert.match(await page.textContent("#note"), /传感器 0 正在采样.*暂停刷新/);
        assert.equal(await page.getAttribute("#note", "data-state"), "");
        assert.doesNotMatch(await page.getAttribute("#channel option:first-child", "label") || "", /已停止/);
    }

    await page.evaluate(() => window.emitChunk("sensor=0 invalid RangeStatus=2\n"));
    await page.waitForFunction(() => document.querySelector("#note").textContent.includes("RangeStatus=2"));
    await expectActive("0,110,108\n", 3);
    assert.equal(await page.textContent("#raw"), "100");
    assert.equal(await page.textContent("#filtered"), "98");

    await page.evaluate(() => window.emitChunk("sensor=0 failed at model ID (rc=-3, ST=-1)\n1,310,310\n"));
    await page.waitForSelector("#note[data-state=failed]");
    assert.equal(await page.textContent("#raw"), "—");
    await expectActive("0,120,119\n", 5);
    await page.evaluate(() => window.emitChunk("sensor=0 ready ID=0xEE recovered=1\n"));
    await page.waitForSelector("#note[data-state=ready]");
    await expectActive("sensor=0 invalid RangeStatus=0\nInvalid range, RangeStatus=0\n0,130,129\n", 6);

    // Keep stale pre-fault readings hidden. Only the note and recording advance.
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.equal(await page.textContent("#count"), "1");
    assert.equal(await page.textContent("#invalid"), "0");
    assert.equal(await page.evaluate(() => window.paths.length), strokes);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, "1,0,100,98,0,,,,,", "2,0,,,2,,,,,", "3,0,110,108,0,,,,,",
        ",0,,,,failed,model ID,-3,-1,", "4,1,310,310,0,,,,,", "5,0,120,119,0,resume,,,,",
        ",0,,,,ready,,,,1", "6,0,130,129,0,resume,,,,"
    ]);
    await page.click("#freeze");
    assert.doesNotMatch(await page.textContent("#note"), /暂停刷新/);
    assert.equal(await page.textContent("#raw"), "130");
    assert.equal(await page.textContent("#filtered"), "129");
    assert.equal(await page.textContent("#count"), "4");
    assert.equal(await page.textContent("#invalid"), "1");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MMMM", "MMMM"]);
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testEmptyChannel(page) {
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.selectOption("#channel", "1");
    // Diagnostics belong in the log. They cannot identify an active sensor.
    await page.evaluate(() => window.emitChunk("sensor=1 invalid RangeStatus=0\nunknown frame\n"));
    await page.waitForFunction(() => document.getElementById("log").textContent.includes("unknown frame"));
    assert.match(await page.textContent("#log"), /sensor=1 invalid RangeStatus=0/);
    assert.equal(await page.textContent("#note"), "等待传感器 1 的数据。");
    assert(await page.isDisabled("#save"));

    await page.selectOption("#channel", "0");
    await page.evaluate(() => window.emitChunk("sensor=1 failed at single range (rc=-3, ST=-20)\n"));
    await page.waitForFunction(() => document.getElementById("channel").options[1].label.includes("已停止"));
    await page.waitForSelector("#alert");
    assert.match(await page.textContent("#alert"), /传感器 1 已停止/);
    assert.match(await page.textContent("#alert"), /single range/);
    assert.equal(await page.textContent("#note"), "等待传感器 0 的数据。");
    await page.click("#freeze");
    await page.evaluate(() => window.emitChunk("1,352,352\n"));
    await page.waitForFunction(() => sequence === 1);
    assert(await page.isHidden("#alert"));
    assert.match(await page.textContent("#log"), /sensor=1 failed/);
    assert.equal(await page.textContent("#note"), "等待传感器 0 的数据。");
    assert.equal(await page.getAttribute("#note", "data-state"), "");
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#count"), "0");
    assert.equal(await page.getAttribute("#freeze", "aria-pressed"), "true");

    // A manual switch resumes the display and renders the selected channel.
    await page.selectOption("#channel", "1");
    assert.equal(await page.getAttribute("#freeze", "aria-pressed"), "false");
    assert.equal(await page.textContent("#raw"), "352");
    assert.equal(await page.textContent("#note"), "传感器 1 正在采样。");
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",1,,,,failed,single range,-3,-20,", "1,1,352,352,0,resume,,,,"
    ]);
    await page.selectOption("#channel", "0");
    await page.evaluate(() => window.emitChunk("sensor=1 invalid RangeStatus=2\n"));
    await page.waitForFunction(() => sequence === 2);
    assert.equal(await page.textContent("#note"), "等待传感器 0 的数据。");
    assert.equal(await page.textContent("#invalid"), "0");
    await page.selectOption("#channel", "1");
    assert.match(await page.textContent("#note"), /传感器 1 样本无效.*RangeStatus=2/);
    assert.equal(await page.textContent("#invalid"), "1");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testStartupFaults(page) {
    const duplicate = "sensor=1 failed at configuration (duplicate AXI base)\r\n";
    await page.selectOption("#channel", "0");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.evaluate(text => window.emitChunk(text), duplicate);
    await page.waitForSelector("#alert");
    assert.match(await page.textContent("#alert"), /测距程序已停止/);
    assert.match(await page.textContent("#alert"), /AXI 基地址重复/);
    assert.match(await page.textContent("#note"), /传感器 0 已停止/);
    assert(await page.evaluate(() => !document.querySelector("details").open &&
        document.documentElement.scrollWidth <= 378));
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",1,,,,failed,configuration (duplicate AXI base),,,"
    ]);

    // Clearing the recording cannot restart a halted board.
    await page.click("#reset");
    assert(await page.isVisible("#alert"));
    assert(await page.isDisabled("#save"));
    await receive(page, "0,111,111\n1,222,222\n", "#raw", "111");
    assert(await page.isHidden("#alert"));
    await page.click("#freeze");
    await page.evaluate(() => window.emitChunk("sensor=1 failed at filter configuration\n"));
    await page.waitForSelector("#alert");
    assert.match(await page.textContent("#alert"), /传感器 1.*滤波/);
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.equal(await page.textContent("#count"), "1");
    await page.selectOption("#channel", "1");
    assert.equal(await page.textContent("#raw"), "—");
    assert.match(await page.textContent("#note"), /已停止/);
    await page.evaluate(() => window.emitChunk("sensor=0 ready ID=0xEE recovered=0\n"));
    await page.waitForSelector("#alert", {state:"hidden"});
    assert.equal(await page.textContent("#note"), "等待传感器 1 的数据。");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, "1,260,261\nDistance: 125 mm\n", "#raw", "260");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MM", "MM"]);
    await page.selectOption("#channel", "0");
    assert.equal(await page.textContent("#raw"), "125");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MM", "MM"]);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, "1,0,111,111,0,,,,,", "2,1,222,222,0,,,,,",
        ",1,,,,failed,filter configuration,,,", ",0,,,,ready,,,,0",
        "3,1,260,261,0,resume,,,,", "4,0,125,125,0,resume,,,,"
    ]);

    await page.selectOption("#channel", "1");
    await page.evaluate(text => window.emitChunk(text), duplicate);
    await page.waitForSelector("#alert");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    assert(await page.isHidden("#alert"));
    await page.evaluate(() => window.emitChunk("sensor=0 failed at model ID (rc=-3, ST=-20)\n"));
    await page.waitForSelector("#alert");
    assert.match(await page.textContent("#alert"), /传感器 0 已停止/);
    assert.equal(await page.textContent("#note"), "等待传感器 1 的数据。");
    await receive(page, "1,340,340\n", "#raw", "340");
    assert(await page.isVisible("#alert"));
    await page.evaluate(() => window.emitChunk("sensor=0 ready ID=0xEE recovered=0\n"));
    await page.waitForSelector("#alert", {state:"hidden"});
    assert.equal(await page.textContent("#raw"), "340");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testRestartChannels(page) {
    const ready0 = "sensor=0 ready ID=0xEE recovered=0\r\n";
    const ready1 = "sensor=1 ready ID=0xEE recovered=0\r\n";
    const failed0 = "sensor=0 failed at model ID (rc=-3, ST=-20). Check setup and reset.\r\n";
    const failed1 = failed0.replace("sensor=0", "sensor=1");
    const header = "sensor,raw_mm,filtered_mm\r\n";
    const filter = "sensor=1 failed at filter configuration\r\n";
    await page.selectOption("#channel", "0");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");

    // The first bus can NACK before the other aborts the entire app.
    await page.evaluate(text => window.emitChunk(text), failed0 + filter);
    await page.waitForSelector("#alert");
    assert.match(await page.textContent("#alert"), /测距程序已停止.*传感器 1 的滤波/s);
    assert.match(await page.textContent("#note"), /传感器 0 已停止.*model ID.*rc=-3, ST=-20/);
    assert(await page.evaluate(() => !document.querySelector("details").open));
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",0,,,,failed,model ID,-3,-20,", ",1,,,,failed,filter configuration,,,"
    ]);
    await page.selectOption("#channel", "1");
    assert.match(await page.textContent("#alert"), /model ID.*rc=-3/);
    assert.match(await page.textContent("#note"), /传感器 1 已停止/);
    await page.click("#reset");
    await page.selectOption("#channel", "0");
    assert.match(await page.textContent("#note"), /model ID/);
    assert(await page.isDisabled("#save"));

    await receive(page, ready0 + ready1 + header + "0,111,111\n1,222,222\n", "#raw", "111");
    assert(await page.isHidden("#alert"));
    await page.selectOption("#channel", "1");
    await page.click("#freeze");
    // A standalone ready must not stop its peer. The header confirms
    // that the new firmware only initialized channel 0.
    await page.evaluate(text => window.emitChunk(text), ready0 + "sensor,raw_mm,");
    await page.waitForFunction(() => recording.rows().length === 5);
    assert.equal(await page.textContent("#raw"), "222");
    await page.evaluate(() => window.emitChunk("filtered_mm\r\n0,112,112\n"));
    await page.waitForFunction(() => sequence === 3);
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.equal(await page.textContent("#note"), "等待传感器 1 的数据。");
    assert.equal(await page.textContent("#count"), "1");
    assert.equal(await page.getAttribute("#freeze", "aria-pressed"), "true");
    await page.click("#freeze");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, "1,260,261\n", "#raw", "260");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MM", "MM"]);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",0,,,,ready,,,,0", ",1,,,,ready,,,,0",
        "1,0,111,111,0,,,,,", "2,1,222,222,0,,,,,", ",0,,,,ready,,,,0",
        "3,0,112,112,0,resume,,,,", "4,1,260,261,0,resume,,,,"
    ]);

    // Keep an initialization failure from the current run but remove
    // it after a complete single-channel boot, even if the UI is paused.
    await page.selectOption("#channel", "0");
    await receive(page, ready0 + failed1 + header + "0,120,120\n", "#raw", "120");
    assert.match(await page.textContent("#alert"), /传感器 1 已停止/);
    await page.click("#freeze");
    await page.evaluate(text => window.emitChunk(text), ready0 + header + "0,130,130\n");
    await page.waitForFunction(() => sequence === 6);
    assert(await page.isHidden("#alert"));
    assert.doesNotMatch(await page.getAttribute("#channel option:last-child", "label"), /已停止/);
    await page.selectOption("#channel", "1");
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#count"), "2");
    await receive(page, failed0 + ready1 + header + "1,320,320\n", "#raw", "320");
    assert.match(await page.textContent("#alert"), /传感器 0 已停止/);

    // A later filter failure cannot revive an earlier run's diagnostic.
    await page.evaluate(text => window.emitChunk(text), filter);
    await page.waitForFunction(() => document.getElementById("alert").textContent.includes("滤波"));
    await page.selectOption("#channel", "0");
    assert.doesNotMatch(await page.textContent("#note"), /model ID/);

    // A single-bus firmware that cannot open sensor 0 never prints a
    // header. A runtime failure on that same bus must not retire sensor 1.
    await page.selectOption("#channel", "1");
    await receive(page, ready0 + ready1 + header + "0,170,170\n1,380,380\n", "#raw", "380");
    await page.evaluate(() => window.emitChunk("sensor=0 failed at single range (rc=-3, ST=-20)\n"));
    await page.waitForSelector("#alert");
    assert.equal(await page.textContent("#raw"), "380");
    await page.evaluate(text => window.emitChunk(text), failed0);
    await page.waitForFunction(() => document.getElementById("alert").textContent.includes("model ID"));
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#note"), "等待传感器 1 的数据。");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testRangeBoundary(page) {
    const marker = "!WYF_RANGE\r\n";
    const ready = "sensor=0 ready ID=0xEE recovered=0\r\n";
    const header = "sensor,raw_mm,filtered_mm\r\n";
    const failure = "sensor=0 failed at model ID (rc=-3, ST=-20). Check setup and reset.\r\n";
    const profile = "#define WYF_PROFILE { 7, 0, 500, 1093 }";
    const dual = marker + ready + ready.replace("sensor=0", "sensor=1") + header;
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, profile + "\r\n", "#calibration-title", "校准完成");
    await receive(page, dual + "0,300,300\r\n1,550,550\r\n", "#raw", "300");
    await page.selectOption("#channel", "1");
    assert.equal(await page.textContent("#raw"), "550");

    // A cut sample plus a split marker must retire both old readings before
    // any initialization output, even while the selected display is paused.
    await page.click("#freeze");
    await page.evaluate(chunk => window.emitChunk(chunk), "0,300,3" + marker.slice(0, 5));
    await receive(page, marker.slice(5), "#note", "等待传感器 1 的数据。");
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.equal(await page.textContent("#count"), "1");
    await page.selectOption("#channel", "0");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, ready + header + "0,600,600\r\n", "#raw", "600");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MM", "MM"]);
    await page.selectOption("#channel", "1");
    assert.equal(await page.textContent("#raw"), "—");

    // A single-bus startup can fail without a header. Keep the error and
    // history in CSV, but neither a phantom 3 mm sample nor the marker.
    await receive(page, dual + "0,300,300\r\n1,550,550\r\n", "#raw", "550");
    await page.evaluate(text => window.emitChunk(text), "0,300,3" + marker + failure);
    await page.waitForSelector("#alert");
    assert.equal(await page.textContent("#alert-detail"), failure.trim());
    assert.equal(await page.textContent("#raw"), "—");
    await page.selectOption("#channel", "0");
    assert.equal(await page.textContent("#raw"), "—");
    assert.match(await page.textContent("#note"), /model ID/);
    await page.selectOption("#channel", "1");
    assert(await page.isVisible("#alert"));
    await receive(page, marker, "#note", "等待传感器 1 的数据。");
    await page.waitForSelector("#alert", {state:"hidden"});
    assert(await page.isHidden("#alert"));
    assert.equal(await page.textContent("#profile-line"), profile);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",0,,,,ready,,,,0", ",1,,,,ready,,,,0",
        "1,0,300,300,0,,,,,", "2,1,550,550,0,,,,,", ",0,,,,ready,,,,0",
        "3,0,600,600,0,resume,,,,", ",0,,,,ready,,,,0", ",1,,,,ready,,,,0",
        "4,0,300,300,0,resume,,,,", "5,1,550,550,0,resume,,,,", ",0,,,,failed,model ID,-3,-20,"
    ]);
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testCalibrationSwitch(page) {
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    const dual = "sensor=0 ready ID=0xEE recovered=0\r\nsensor=1 ready ID=0xEE recovered=0\r\n" +
        "sensor,raw_mm,filtered_mm\r\n0,100,100\r\n1,200,200\r\n";
    await receive(page, dual, "#raw", "100");
    await page.selectOption("#channel", "1");
    await page.click("#freeze");
    await page.evaluate(() => {
        window.emitChunk("White target at 100 mm. Keep ");
        window.emitChunk("still.\r\n");
    });
    await page.waitForSelector("#calibration");
    assert.match(await page.textContent("#calibration"), /白靶偏移校准中.*100 mm/s);
    assert.equal(await page.textContent("#count"), "1");
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.getAttribute("#freeze", "aria-pressed"), "true");
    await page.selectOption("#channel", "0");
    assert.equal(await page.textContent("#filtered"), "—");
    assert.match(await page.textContent("#note"), /历史记录/);
    await receive(page, "#define WYF_PROFILE { 7, 0, 500, 0 }\r\n", "#calibration-title", "校准完成");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, "0,111,111\r\n1,222,222\r\n", "#raw", "111");
    assert(await page.isHidden("#calibration"));
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MM", "MM"]);
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, ",0,,,,ready,,,,0", ",1,,,,ready,,,,0", "1,0,100,100,0,,,,,", "2,1,200,200,0,,,,,",
        "3,0,111,111,0,resume,,,,", "4,1,222,222,0,resume,,,,"
    ]);

    // The target or the final profile alone must retire stale readings.
    await page.evaluate(() => window.emitChunk("sensor=1 failed at filter configuration\n"));
    await page.waitForSelector("#alert");
    const invalid = "#define WYF_PROFILE { 0, 0, 0, 0 }";
    await page.evaluate(line => window.emitChunk(line + "\r\n"), invalid);
    await page.waitForFunction(line => document.getElementById("log").textContent.includes(line), invalid);
    assert(await page.isVisible("#alert"));
    assert(await page.isHidden("#calibration"));
    assert.equal(await page.textContent("#profile-line"), "#define WYF_PROFILE { 7, 0, 500, 0 }");
    await receive(page, "Grey target at 600 mm. Keep still.\r\n", "#calibration-title", "灰靶串扰校准中");
    assert(await page.isHidden("#alert"));
    await page.click("#reset");
    assert(await page.isVisible("#calibration"));
    assert(await page.isDisabled("#save"));
    await page.evaluate(() => window.emitChunk("sensor=0 failed at xtalk target (rc=-16, ST=-6)\r\n"));
    await page.waitForSelector("#note[data-state=failed]");
    assert.match(await page.textContent("#note"), /xtalk target/);
    assert(await page.isHidden("#calibration"));
    await receive(page, dual, "#raw", "100");
    const profile = "#define WYF_PROFILE { 7, 0, -250, 1093 }";
    await page.evaluate(line => window.emitChunk(line + "\r\n"), profile);
    await page.waitForSelector("#calibration");
    assert.equal(await page.textContent("#raw"), "—");
    assert.equal(await page.textContent("#calibration-title"), "校准完成");
    await page.evaluate(() => window.emitChunk("diagnostic\n".repeat(10)));
    await page.waitForFunction(() => !document.getElementById("log").textContent.includes("WYF_PROFILE"));
    await page.click("summary");
    assert(await page.isVisible("#profile-line"));
    assert.equal(await page.textContent("#profile-line"), profile);
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= 378));
    await page.click("#reset");
    assert(await page.isHidden("#calibration"));
    assert(await page.isHidden("#profile"));
    assert.equal(await page.textContent("#profile-line"), "");
    assert(await page.isDisabled("#save"));
    await page.click("summary");

    // Both a spliced prompt and a lost prompt can precede a failure.
    await page.selectOption("#channel", "1");
    for (const stage of ["offset target", "xtalk target"]) {
        await receive(page, dual, "#raw", "200");
        const partial = stage === "offset target" ? "1,20White target at 100 mm. Keep still.\r\n" : "";
        const failure = "sensor=0 failed at " + stage + " (rc=-16, ST=-6). Check setup and reset.\r\n";
        await receive(page, partial + failure, "#raw", "—");
        await page.waitForSelector("#alert");
        assert(await page.isHidden("#calibration"));
        assert.equal(await page.textContent("#filtered"), "—");
        assert.match(await page.textContent("#note"), /等待传感器 1/);
        assert.equal(await page.textContent("#alert-detail"), failure.trim());
        await receive(page, "1,210,210\r\n", "#raw", "210");
        const lines = await exportCsv(page, "vl53l0x-samples.csv");
        assert.equal(lines.at(-2), ",0,,,,failed," + stage + ",-16,-6,");
        assert.match(lines.at(-1), /^\d+,1,210,210,0,resume,,,,/);
        assert(await page.evaluate(() => window.paths.slice(-2).every(path => path.endsWith("MM"))));
    }
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    assert(await page.isHidden("#calibration"));
}

async function testCalibrationMismatch(page) {
    const white = "White target at 100 mm. Keep still.\r\n";
    const grey = "Grey target at 600 mm. Keep still.\r\n";
    const offset = "#define WYF_PROFILE { 7, 0, 500, 0 }\r\n";
    const xtalk = "#define WYF_PROFILE { 7, 0, 500, 1093 }\r\n";
    const warning = "#calibration[data-warning]";
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, grey + xtalk, "#profile-line", xtalk.trim());
    await page.click("#freeze");

    // A lost digit can leave a well-formed offset result during XTalk.
    await page.evaluate(text => window.emitChunk(text), grey + offset + offset);
    await page.waitForSelector(warning);
    assert.match(await page.textContent(warning), /校准参数与标靶不符.*灰靶.*8–524287/s);
    assert.equal(await page.textContent("#profile-line"), xtalk.trim());
    assert.equal(await page.textContent("#raw"), "—");
    assert(await page.isDisabled("#save"));
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= 378));

    // An invalid raw rate must be visible with the log collapsed. Preserve
    // both the previous profile and the target check until a usable result.
    for (const rate of ["7", "524288"]) {
        await receive(page, grey + xtalk.replace("1093", rate), "#calibration-title", "校准参数无效");
        assert.match(await page.textContent(warning), /灰靶.*8–524287.*未更新/);
        assert.equal(await page.textContent("#profile-line"), xtalk.trim());
        assert(await page.isDisabled("#save"));
        await receive(page, offset, "#calibration-title", "校准参数与标靶不符");
    }

    // A new prompt supersedes the earlier one. A matching result resolves
    // the warning, but a conflicting result must never replace the last one.
    await receive(page, white + xtalk, "#calibration-detail",
                  "白靶偏移校准的串扰率应为 0。未更新校准参数，请核对串口记录并重新校准。");
    assert(await page.isVisible(warning));
    await receive(page, offset, "#profile-line", offset.trim());
    assert.equal(await page.textContent("#calibration-title"), "校准完成");
    assert.equal(await page.getAttribute("#calibration", "data-warning"), null);
    await page.evaluate(text => window.emitChunk(text), white + xtalk);
    await page.waitForSelector(warning);
    assert.equal(await page.textContent("#profile-line"), offset.trim());
    await receive(page, grey, "#calibration-title", "灰靶串扰校准中");
    await receive(page, xtalk, "#profile-line", xtalk.trim());
    assert(await page.isDisabled("#save"));

    // Even a lone sampling header ends the previous calibration context.
    await page.evaluate(text => window.emitChunk(text), grey + offset);
    await page.waitForSelector(warning);
    await page.evaluate(() => window.emitChunk("sensor,raw_mm,filtered_mm\r\n"));
    await page.waitForSelector("#calibration", {state:"hidden"});
    await receive(page, offset, "#profile-line", offset.trim());
    assert.equal(await page.textContent("#calibration-title"), "校准完成");

    // Clearing the log preserves a live target check, reconnecting ends it.
    await receive(page, white, "#calibration-title", "白靶偏移校准中");
    await page.click("#reset");
    await page.evaluate(text => window.emitChunk(text), xtalk);
    await page.waitForSelector(warning);
    assert.equal(await page.textContent("#profile-line"), "");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, xtalk, "#profile-line", xtalk.trim());
    assert(await page.isHidden(warning));
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testCalibrationRestart(page) {
    const white = "White target at 100 mm. Keep still.\r\n";
    const grey = "Grey target at 600 mm. Keep still.\r\n";
    const offset = "#define WYF_PROFILE { 7, 0, 500, 0 }\r\n";
    const xtalk = "#define WYF_PROFILE { 7, 0, 500, 1093 }\r\n";
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, "1,200,200\r\n", "#raw", "200");
    await receive(page, grey + xtalk, "#profile-line", xtalk.trim());

    // Older firmware can restart in the middle of its profile line. The
    // next complete white prompt must replace the interrupted grey one.
    await receive(page, grey + "#define WYF_PRO", "#calibration-title", "灰靶串扰校准中");
    const fragment = "White tar";
    await page.evaluate(text => window.emitChunk(text), fragment);
    await receive(page, white.slice(fragment.length) + offset, "#profile-line", offset.trim());
    assert.equal(await page.textContent("#calibration-title"), "校准完成");
    assert.equal(await page.getAttribute("#calibration", "data-warning"), null);

    // Also recover the target when a distance line is interrupted. A zero
    // rate after this grey prompt cannot be a legitimate standalone result.
    await receive(page, "1,201,201\r\n", "#raw", "201");
    await receive(page, "1,20" + grey + offset, "#calibration-title", "校准参数与标靶不符");
    assert.equal(await page.textContent("#raw"), "—");
    assert.match(await page.textContent("#calibration-detail"), /灰靶.*8–524287/);
    await receive(page, xtalk, "#profile-line", xtalk.trim());

    // Keep supporting the v2.0.10 blank separator after interrupted text.
    await receive(page, grey + "diagnostic\r\n" + white + offset, "#profile-line", offset.trim());
    await receive(page, "1,202,202\r\n", "#raw", "202");
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, "1,1,200,200,0,,,,,", "2,1,201,201,0,resume,,,,", "3,1,202,202,0,resume,,,,"
    ]);
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testCalibrationBoundary(page) {
    const marker = "!WYF_CAL\r\n";
    const white = "White target at 100 mm. Keep still.\r\n";
    const grey = "Grey target at 600 mm. Keep still.\r\n";
    const offset = "#define WYF_PROFILE { 7, 0, 500, 0 }\r\n";
    const xtalk = "#define WYF_PROFILE { 7, 0, 500, 1093 }\r\n";
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await receive(page, "0,300,300\r\n0,300,3", "#raw", "300");
    await page.evaluate(chunk => window.emitChunk(chunk), marker.slice(0, 3));
    await receive(page, marker.slice(3), "#calibration-title", "正在初始化校准");
    assert.equal(await page.textContent("#filtered"), "—");
    await receive(page, grey + xtalk, "#profile-line", xtalk.trim());
    assert.equal(await page.textContent("#count"), "1");
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        sampleHeader, "1,0,300,300,0"
    ]);

    // The marker cancels the previous target even if the new prompt is
    // lost. It must leave the last good profile and completed samples alone.
    await receive(page, white, "#calibration-title", "白靶偏移校准中");
    await receive(page, "#define WYF_PRO" + marker, "#calibration-title", "正在初始化校准");
    assert.equal(await page.textContent("#profile-line"), xtalk.trim());
    await receive(page, xtalk, "#calibration-title", "校准完成");
    await receive(page, "0,300,3\r\n", "#filtered", "3");
    await receive(page, marker, "#calibration-title", "正在初始化校准");
    const failure = "sensor=0 failed at model ID (rc=-3, ST=-20). Check setup and reset.\r\n";
    await page.evaluate(text => window.emitChunk(text), failure);
    await page.waitForSelector("#note[data-state=failed]");
    assert(await page.isHidden("#calibration"));
    assert.equal(await page.textContent("#count"), "2");
    assert.deepEqual(await exportCsv(page, "vl53l0x-samples.csv"), [
        eventHeader, "1,0,300,300,0,,,,,", "2,0,300,3,0,resume,,,,", ",0,,,,failed,model ID,-3,-20,"
    ]);

    // Older builds without a marker can leave even a one-byte prefix.
    await receive(page, grey + "#def" + white + offset, "#profile-line", offset.trim());
    await receive(page, white + "0" + grey + xtalk, "#profile-line", xtalk.trim());
    assert.equal(await page.textContent("#calibration-title"), "校准完成");
    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
}

async function testFirmwareTrace(page, filename) {
    await page.selectOption("#channel", "0");
    const trace = fs.readFileSync(filename, "ascii");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.evaluate(text => {
        for (let i = 0; i < text.length; i += 17)
            window.emitChunk(text.slice(i, i + 17));
    }, trace);
    await page.waitForSelector("#note[data-state=failed]");
    // Error notices are immediate. Counters update on the next animation frame.
    await page.waitForFunction(() => document.querySelector("#invalid").textContent === "5");
    assert.equal(await page.textContent("#count"), "6");
    await page.selectOption("#channel", "1");
    await page.waitForFunction(() => document.querySelector("#count").textContent === "13");
    await page.waitForSelector("#note[data-state=failed]");
    assert.equal(await page.textContent("#invalid"), "0");
    const rows = await exportCsv(page, "vl53l0x-samples.csv", path.join(root, "build/ranging-monitor.csv"));
    const expected = [eventHeader, ",0,,,,ready,,,,1", ",1,,,,ready,,,,0"];
    for (let i = 1; i <= 11; ++i) {
        const values = i <= 5 ? "100,100,0" : i <= 10 ? ",,2" : "900,900,0";
        expected.push(`${2 * i - 1},0,${values},,,,,`, `${2 * i},1,300,300,0,,,,,`);
    }
    expected.push(",0,,,,failed,single range,-3,-20,", "23,1,300,300,0,,,,,",
                  "24,1,300,300,0,,,,,", ",1,,,,failed,single range,-3,-20,");
    assert.deepEqual(rows, expected);
    console.log("PASS browser: firmware UART -> 24 samples + 4 sensor events in CSV");
}

async function main() {
    fs.mkdirSync(path.dirname(preview), {recursive: true});
    const browser = await chromium.launch({
        executablePath: process.env.CHROME_BIN || undefined,
        headless: true,
        args: ["--disable-background-networking"]
    });
    try {
        const page = await browser.newPage({viewport: {width: 1210, height: 845}, reducedMotion: "reduce"});
        const errors = [];
        page.on("pageerror", error => errors.push(error.message));
        await page.route(/^https?:/, route => route.abort());
        await page.goto(pathToFileURL(path.join(root, "tools/monitor/index.html")).href);
        await testDemo(page);
        await page.setViewportSize({width: 378, height: 775});
        assert(await page.evaluate(() => document.documentElement.scrollWidth <= 378));
        await testSerial(page);
        await testReconnect(page);
        await testTerminalFailure(page);
        await testPausedRecovery(page);
        await testEmptyChannel(page);
        await testStartupFaults(page);
        await testRestartChannels(page);
        await testRangeBoundary(page);
        await testCalibrationSwitch(page);
        await testCalibrationMismatch(page);
        await testCalibrationRestart(page);
        await testCalibrationBoundary(page);
        console.log("PASS browser: interrupted sample, intact sample, ranging and calibration markers, early fault and legacy prefixes");
        if (process.argv[2]) await testFirmwareTrace(page, process.argv[2]);
        assert.deepEqual(errors, []);
        console.log("PASS browser: demo, pause, CSV, phone width, serial reset, chart gaps, sensor recovery, empty channel, startup faults, mixed errors, channel restarts, calibration switches, target mismatch, invalid rates, interrupted prompts, reconnect");
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
