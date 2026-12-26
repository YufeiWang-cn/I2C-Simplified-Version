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

async function testSerial(page) {
    await page.evaluate(() => {
        let controller;
        const port = {
            async open(options) {
                if (options.baudRate !== 115200) throw Error("Unexpected baud rate");
            },
            async close() {
                window.portClosed = true;
            },
            readable: new ReadableStream({start(c) { controller = c; }})
        };
        Object.defineProperty(navigator, "serial", {value: {requestPort: async () => port}});
        window.emitChunk = line => controller.enqueue(new TextEncoder().encode(line));
    });

    await page.selectOption("#channel", "1");
    await page.click("#connect");
    await page.waitForSelector("[data-type=live]");
    await page.evaluate(() => {
        window.emitChunk("1,38");
        window.emitChunk("7,385\r\n0,100,100\r\n");
    });
    await page.waitForFunction(() => document.querySelector("#filtered").textContent === "385");
    await page.evaluate(() => window.emitChunk("sensor=1 invalid RangeStatus=2\n"));
    await page.waitForFunction(() => document.querySelector("#invalid").textContent === "1");
    assert.equal(await page.textContent("#raw"), "—");

    await page.click("#connect");
    await page.waitForSelector("[data-type=offline]");
    assert(await page.evaluate(() => window.portClosed));
    const rows = await exportCsv(page, "vl53l0x-samples.csv");
    assert.deepEqual(rows.slice(1), ["1,1,387,385,0", "2,0,100,100,0", "3,1,,,2"]);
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
        assert.deepEqual(errors, []);
        console.log("PASS browser: demo, pause/resume, CSV, phone width, synthetic serial stream, disconnect");
    } finally {
        await browser.close();
    }
}

main().catch(error => {
    console.error(error);
    process.exitCode = 1;
});
