"use strict";

// Both sources produce complete UART lines so demo and hardware share a parser.
function startDemo(onLine) {
    let tick = 0;
    const windows = [[], []];

    function generate() {
        windows.forEach((samples, id) => {
            const center = 375 + 112 * Math.sin(tick / 14 + id) + 35 * Math.cos(tick / 7) + id * 200;
            const raw = Math.round(center + 13 * Math.cos(tick * 5.31) + 10 * Math.sin(tick * 2.7));
            samples.push(raw);
            if (samples.length > 5) samples.shift();

            const sorted = [...samples].sort((a, b) => a - b);
            const mid = Math.floor(sorted.length / 2);
            const median = Math.round((sorted[mid] + sorted[sorted.length - 1 - mid]) / 2);
            onLine([id, raw, median].join(","));
        });
        tick++;
    }

    for (let i = 0; i < 120; i++) generate();
    const timer = setInterval(generate, 250);
    return () => clearInterval(timer);
}

// Own the port and its reader for one session. Notify the UI only after the
// port has opened, so cancelling the chooser preserves the previous samples.
async function readSerial(serial, onLine, onReady) {
    const port = await serial.requestPort();
    await port.open({baudRate: 115200});
    let reader;
    let stopped = false;
    try {
        reader = port.readable.getReader();
        const decoder = new TextDecoder();
        const feed = lineStream(onLine);
        onReady({
            discardPartial: feed.discardPartial,
            async stop() {
                stopped = true;
                try {
                    await reader.cancel();
                } catch (_) {
                    // The device may already have disconnected.
                }
            }
        });

        for (;;) {
            const {done, value} = await reader.read();
            if (done) return stopped;
            feed(decoder.decode(value, {stream: true}));
        }
    } finally {
        reader?.releaseLock();
        try {
            await port.close();
        } catch (_) {
            // Unplugging can close the port before cleanup runs.
        }
    }
}
