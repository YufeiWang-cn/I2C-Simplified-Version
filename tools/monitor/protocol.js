"use strict";
// The firmware reports samples and sensor state changes on separate lines.
function parseFrame(line) {
    let m = /^([01]),(\d{1,5}),(\d{1,5})$/.exec(line);
    if (m && +m[2] <= 65535 && +m[3] <= 65535)
        return {id: +m[1], raw: +m[2], filtered: +m[3], status: 0};
    m = /^Distance:\s*(\d{1,5})\s*mm$/.exec(line);
    if (m && +m[1] <= 65535)
        return {id: 0, raw: +m[1], filtered: +m[1], status: 0};
    m = /^(?:sensor=([01]) invalid |Invalid range, )RangeStatus=(-?\d{1,3})$/.exec(line);
    if (m) return {id: +(m[1] || 0), raw: null, filtered: null, status: +m[2]};
    m = /^sensor=([01]) (failed|ready)\b/.exec(line);
    if (m) return {id: +m[1], state: m[2]};
    return null;
}

function lineStream(accept) {
    let buffer = "", discard = false;
    function feed(text) {
        for (const ch of text) {
            if (ch === "\n") {
                if (!discard && buffer.trim()) accept(buffer.trim());
                buffer = "";
                discard = false;
            } else if (buffer.length >= 512) {
                discard = true;
            } else if (!discard) buffer += ch;
        }
    }
    // A suffix can itself look like a sample. Skip it up to the next LF.
    feed.discardPartial = () => {
        if (buffer.length) discard = true;
        buffer = "";
    };
    return feed;
}

function toCsv(rows) {
    const lines = rows.map(r => [r.seq, r.id, r.raw, r.filtered, r.status].join(","));
    return ["sequence,sensor,raw_mm,filtered_mm,range_status", ...lines].join("\r\n") + "\r\n";
}
if (typeof module !== "undefined") module.exports = {lineStream, parseFrame, toCsv};
