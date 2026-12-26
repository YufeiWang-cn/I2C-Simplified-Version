"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const {pathToFileURL} = require("node:url");
const {chromium} = require("playwright");

const root = path.resolve(__dirname, "../..");
const preview = path.join(root, "build/monitor-preview.png");

async function exportCsv(page, filename) {
    const [download] = await Promise.all([page.waitForEvent("download"), page.click("#save")]);
    assert.equal(download.suggestedFilename(), filename);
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

    await page.click("#reset");
    await receive(page, "3,123\r\n0,105,104\n1,200,200\n0,109,108\n", "#raw", "109");
    assert.equal(await page.textContent("#count"), "2");
    await receive(page, "sensor=0 invalid RangeStatus=2\n", "#invalid", "1");
    assert.equal(await page.textContent("#raw"), "—");
    await receive(page, "0,111,110\n0,113,112\n", "#raw", "113");
    assert.deepEqual(await page.evaluate(() => window.paths.slice(-2)), ["MLML", "MLML"]);

    await testSensorRecovery(page);

    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    assert(await page.evaluate(() => window.portClosed));
    const rows = await exportCsv(page, "vl53l0x-samples.csv");
    assert.deepEqual(rows.slice(1), [
        "1,0,105,104,0", "2,1,200,200,0", "3,0,109,108,0", "4,0,,,2", "5,0,111,110,0",
        "6,0,113,112,0", "7,1,,,4", "8,1,201,201,0", "9,0,119,118,0", "10,1,211,211,0"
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
        assert.deepEqual(errors, []);
        console.log("PASS browser: demo, pause, CSV, phone width, serial reset, chart gaps, sensor recovery, reconnect");
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
