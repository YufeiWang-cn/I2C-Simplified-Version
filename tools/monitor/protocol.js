"use strict";

// Firmware stage names only. Never copy a free-form UART diagnostic into CSV.
const initStages = new Set([
    "reset", "profile", "IP version", "bus recovery", "model ID", "DataInit", "StaticInit",
    "restore SPAD", "SPAD management", "VHV/phase", "single mode", "millimeters",
    "sigma check", "signal check", "sigma limit", "signal limit", "33 ms budget",
    "clear interrupt", "disable xtalk", "restore offset", "restore xtalk", "enable xtalk"
]);
const stages = new Set([
    ...initStages, "configuration", "configuration (duplicate AXI base)", "filter configuration",
    "clear range error", "range interrupt", "ranging disabled", "single range", "measure", "xtalk target", "offset target"
]);

function sensorEvent(line) {
    const ready = /^sensor=([01]) ready(?: ID=0xEE(?: recovered=([01]))?)?$/.exec(line);
    if (ready) {
        const event = {id: +ready[1], state: "ready"};
        if (ready[2] !== undefined) event.recovered = +ready[2];
        return event;
    }

    const failure = /^sensor=([01]) failed at (.+)$/.exec(line);
    if (!failure) return null;
    const event = {id: +failure[1], state: "failed"};
    const codes = /^(.+?) \(rc=(-?\d{1,10}), ST=(-?\d{1,10})\)(?:\. Check setup and reset\.)?$/.exec(failure[2]);
    const stage = codes ? codes[1] : failure[2];
    if (stages.has(stage)) event.stage = stage;
    if (codes) {
        event.rc = +codes[2];
        event.st = +codes[3];
    }
    return event;
}

// Unlike an individual sensor failure, these two startup errors make
// software/apps/ranging/main.c exit before the sampling loop.
function stopsProgram(frame) {
    return frame.state === "failed" && (frame.stage === "configuration (duplicate AXI base)" ||
        frame.stage === "filter configuration");
}

const calibrationStart = "!WYF_CAL";
const rangeStart = "!WYF_RANGE";
const markerLength = Math.max(calibrationStart.length, rangeStart.length);

// Older firmware did not start a calibration run with a marker. A reset could
// join a complete prompt to the beginning of a sample or a saved profile.
// Only recover the prompt, never accept a profile from the middle of a line.
function interruptedOutput(prefix) {
    const text = prefix.replace(/\r$/, "");
    if (/^[01]$/.test(text)) return true;
    if (/^[01],(?:\d{1,5},)?\d{0,5}$/.test(text))
        return text.split(",").every(value => Number(value) <= 65535);
    const header = "#define WYF_PROFILE { ";
    if (header.startsWith(text)) return text.length > 0;
    if (!text.startsWith(header)) return false;
    // The last separator, minus sign or closing brace may be incomplete.
    const fields = text.slice(header.length).replace(/, ?$|, -$| \}?$/, "");
    return /^[1-9]\d?(?:, [01](?:, -?\d{1,6}(?:, \d{1,6})?)?)?$/.test(fields);
}

// Calibration prints a target line and a profile instead of a sampling
// header. Recognize those boundaries without adding synthetic CSV events.
function calibrationStatus(line, pending) {
    if (line === calibrationStart) return {kind: "starting"};
    const target = /(White|Grey) target at ([1-9]\d{0,3}) mm\. Keep still\.$/.exec(line);
    if (target && +target[2] <= 2000 && (!target.index || interruptedOutput(line.slice(0, target.index))))
        return {kind: target[1] === "White" ? "offset" : "xtalk", mm: +target[2]};
    // Mirror valid_profile() in vl53l0x.c. The printed decimal tokens must
    // also be safe to paste as C literals (no zero-prefixed octal values).
    const profile = /^#define WYF_PROFILE \{ ([1-9]\d?), ([01]), (0|-?[1-9]\d{0,5}), (0|[1-9]\d{0,5}) \}$/.exec(line);
    if (profile) {
        const [, spads, aperture, offset, rate] = profile.map(Number);
        if (spads >= 3 && spads <= (aperture ? 32 : 12) &&
            offset >= -512000 && offset <= 511000 && offset % 250 === 0 &&
            (rate === 0 || (rate >= 8 && rate < 524288))) {
            // Offset calibration clears crosstalk. XTalk rejects a zero rate.
            // Keep checking against the same target after a conflicting line.
            // With no pending prompt either kind of saved profile is usable.
            if ((pending?.kind === "offset" && rate !== 0) ||
                (pending?.kind === "xtalk" && rate === 0))
                return {kind: pending.kind, mm: pending.mm, mismatch: true};
            return {kind: "complete"};
        }
    }
    // Warn about damaged results only within a known calibration. An
    // unsolicited invalid line must not dismiss a live sensor failure.
    if ((pending?.kind === "offset" || pending?.kind === "xtalk") &&
        line.startsWith("#define WYF_PROFILE "))
        return {kind: pending.kind, mm: pending.mm, invalid: true};
    return null;
}

// The firmware reports samples and sensor state changes on separate lines.
function parseFrame(line) {
    let m = /^([01]),(\d{1,5}),(\d{1,5})$/.exec(line);
    if (m && +m[2] <= 65535 && +m[3] <= 65535)
        return {id: +m[1], raw: +m[2], filtered: +m[3], status: 0};
    m = /^Distance:\s*(\d{1,5})\s*mm$/.exec(line);
    if (m && +m[1] <= 65535)
        return {id: 0, raw: +m[1], filtered: +m[1], status: 0};
    m = /^(?:sensor=([01]) invalid |Invalid range, )RangeStatus=(-?\d{1,3})$/.exec(line);
    // Both UART formats reserve zero for valid samples with distances.
    if (m && +m[2] !== 0)
        return {id: +(m[1] || 0), raw: null, filtered: null, status: +m[2]};
    return sensorEvent(line);
}

function lineStream(accept) {
    let buffer = "", discard = false;
    function feed(text) {
        for (const ch of text) {
            if (ch === "\n") {
                // A reset may have interrupted any line, even one whose
                // current digits look complete. Forward only the boot marker.
                const line = buffer.trim();
                if (line.endsWith(rangeStart)) accept(rangeStart);
                else if (line.endsWith(calibrationStart)) accept(calibrationStart);
                else if (!discard && line) accept(line);
                buffer = "";
                discard = false;
            } else {
                if (buffer.length >= 512) {
                    // Bound memory but keep possible marker prefixes.
                    discard = true;
                    buffer = buffer.slice(-markerLength);
                }
                buffer += ch;
            }
        }
    }
    // A suffix can itself look like a sample. Skip it up to the next LF.
    feed.discardPartial = () => {
        if (buffer.length) discard = true;
        buffer = "";
    };
    return feed;
}

function createRecording() {
    const limit = 5000;
    const channels = [[], []];
    const events = [[], []];
    const interrupted = [false, false];
    let order = 0, sequence = 0;

    function add(frame) {
        if (!frame) return null;
        const row = {...frame, order: ++order};
        const {id, state} = row;
        const samples = channels[id];
        const history = events[id];
        if (state) {
            // Keep a terminal failure even if this sensor never sends a sample.
            if (stopsProgram(row)) interrupted.fill(true);
            else if (state === "failed" || samples.length) interrupted[id] = true;
            history.push(row);
            if (history.length > limit) history.shift();
        } else {
            row.seq = ++sequence;
            row.breakBefore = interrupted[id];
            interrupted[id] = false;
            samples.push(row);
            if (samples.length > limit) {
                const removed = samples.shift();
                // Keep events between the dropped sample and the first retained one.
                while (history.length && history[0].order < removed.order) history.shift();
            }
        }
        return row;
    }

    function rows() {
        return [...channels, ...events].flat().sort((a, b) => a.order - b.order);
    }
    // A firmware header starts a new run, even for a channel omitted
    // this time. Keep its samples, but never join a later shot to them.
    function beginRun() {
        channels.forEach((samples, id) => {
            if (samples.length) interrupted[id] = true;
        });
    }
    return {add, channels, rows, beginRun};
}

function toCsv(rows) {
    const extended = rows.some(r => r.state || r.breakBefore);
    const header = "sequence,sensor,raw_mm,filtered_mm,range_status" +
        (extended ? ",event,stage,rc,st,recovered" : "");
    const lines = rows.map(r => {
        const fields = [r.seq, r.id, r.raw, r.filtered, r.status];
        if (extended) fields.push(r.state || (r.breakBefore ? "resume" : ""),
                                  r.stage, r.rc, r.st, r.recovered);
        return fields.join(",");
    });
    return [header, ...lines].join("\r\n") + "\r\n";
}
if (typeof module !== "undefined") module.exports = {lineStream, calibrationStatus, parseFrame, createRecording, toCsv};
