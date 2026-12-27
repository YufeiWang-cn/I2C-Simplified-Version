"use strict";
const assert = require("node:assert/strict");
const {createRecording, calibrationStatus, lineStream, parseFrame, toCsv} = require("../../tools/monitor/protocol.js");
assert.deepEqual(calibrationStatus("White target at 100 mm. Keep still."), {kind:"offset", mm:100});
assert.deepEqual(calibrationStatus("Grey target at 2000 mm. Keep still."), {kind:"xtalk", mm:2000});
assert.deepEqual(calibrationStatus("#define WYF_PROFILE { 7, 0, -500, 1093 }"), {kind:"complete"});
for (const values of ["3, 0, -512000, 0", "12, 0, 511000, 8", "32, 1, 0, 524287"])
    assert.deepEqual(calibrationStatus("#define WYF_PROFILE { " + values + " }"), {kind:"complete"});
for (const values of ["0, 0, 0, 0", "2, 1, 0, 0", "13, 0, 0, 0", "33, 1, 0, 0",
                      "7, 2, 0, 0", "7, 0, -512250, 0", "7, 0, 511250, 0", "7, 0, 249, 0",
                      "7, 0, 0, 1", "7, 0, 0, 7", "7, 0, 0, 524288", "7, 0, 0500, 0"])
    assert.equal(calibrationStatus("#define WYF_PROFILE { " + values + " }"), null);
for (const text of ["White target at 0 mm. Keep still.", "Grey target at 2001 mm. Keep still.",
                    "White target at 100 mm.", "#define WYF_PROFILE { 1, 0, bad, 20 }", "WYF_PROFILE"])
    assert.equal(calibrationStatus(text), null);

// The same standalone profile has different meaning after a target prompt.
const white = calibrationStatus("White target at 100 mm. Keep still.");
const grey = calibrationStatus("Grey target at 600 mm. Keep still.");
const offset = "#define WYF_PROFILE { 7, 0, 500, 0 }";
const xtalk = "#define WYF_PROFILE { 7, 0, 500, 8 }";
for (const [target, good, conflict] of [[white, offset, xtalk], [grey, xtalk, offset]]) {
    const warning = calibrationStatus(conflict, target);
    assert.deepEqual(warning, {...target, mismatch:true});
    assert.deepEqual(calibrationStatus(conflict, warning), warning);
    const complete = calibrationStatus(good, warning);
    assert.deepEqual(complete, {kind:"complete"});
    assert.deepEqual(calibrationStatus(conflict, complete), {kind:"complete"});
    assert.deepEqual(calibrationStatus(conflict, null), {kind:"complete"});
    for (const rate of ["1", "7", "524288", "08", "-1", "1234567"]) {
        const damaged = "#define WYF_PROFILE { 7, 0, 500, " + rate + " }";
        const invalid = calibrationStatus(damaged, target);
        assert.deepEqual(invalid, {...target, invalid:true});
        assert.deepEqual(calibrationStatus(conflict, invalid), warning);
        assert.deepEqual(calibrationStatus(good, invalid), complete);
        assert.equal(calibrationStatus(damaged, complete), null);
    }
}
assert.deepEqual(calibrationStatus("Grey target at 600 mm. Keep still.", white), grey);
assert.deepEqual(calibrationStatus("White target at 100 mm. Keep still.", grey), white);

// A restart can splice a target onto a truncated profile or measurement.
// Recognize old firmware prefixes only when the new prompt is complete.
const whitePrompt = "White target at 100 mm. Keep still.";
const greyPrompt = "Grey target at 600 mm. Keep still.";
const saved = "#define WYF_PROFILE { 7, 0, -500, 1093 }\r";
for (let end = 1; end <= saved.length; ++end)
    assert.deepEqual(calibrationStatus(saved.slice(0, end) + whitePrompt, grey), white);
for (const sample of ["0,300,300\r", "1,200,201\r"]) {
    for (let end = 1; end <= sample.length; ++end)
        assert.deepEqual(calibrationStatus(sample.slice(0, end) + greyPrompt, white), grey);
}
for (const prefix of ["garbage", "2", "00", "x1,20", "2,20", "1,65536", "1,,20", "0,1,1,",
                      "x#", "#deF", "#def ", "#define OTHER "])
    assert.equal(calibrationStatus(prefix + whitePrompt, grey), null);
assert.deepEqual(calibrationStatus("#define WYF_PROFILE { noise " + whitePrompt, grey),
                 {...grey, invalid:true});
for (const text of ["1,20" + greyPrompt.slice(0, -1), "1,20" + greyPrompt + "x",
                    "1,20" + xtalk, "#define WYF_PRO" + offset])
    assert.equal(calibrationStatus(text, grey), null);

const rows = [];
const feed = lineStream(line => rows.push(parseFrame(line)));
feed("0,298,");
feed("300\r\n1,0,0\nsensor=1 invalid RangeStatus=2\n");
feed("x".repeat(513)+"0,5,5\nDistance: 300 mm\n");
assert.deepEqual(rows, [
    {id:0,raw:298,filtered:300,status:0}, {id:1,raw:0,filtered:0,status:0},
    {id:1,raw:null,filtered:null,status:2}, {id:0,raw:300,filtered:300,status:0},
]);
for (const line of ["", "2,1,1", "1,23", "0,65536,1", "0,1,=A2", "sensor,raw_mm,filtered_mm"])
    assert.equal(parseFrame(line),null);
assert.equal(parseFrame("Invalid range, RangeStatus=-1").status,-1);
for (const prefix of ["sensor=0 invalid ", "sensor=1 invalid ", "Invalid range, "]) {
    for (const zero of ["0", "-0", "000"])
        assert.equal(parseFrame(prefix + "RangeStatus=" + zero), null);
}
assert.equal(toCsv([{...rows[2],seq:10}]),"sequence,sensor,raw_mm,filtered_mm,range_status\r\n10,1,,,2\r\n");

assert.deepEqual(parseFrame("sensor=0 failed at measure (rc=-11, ST=-1). Check setup and reset."),
                 {id: 0, state: "failed", stage: "measure", rc: -11, st: -1});
assert.deepEqual(parseFrame("sensor=1 ready ID=0xEE recovered=0"), {id: 1, state: "ready", recovered: 0});
assert.equal(parseFrame("sensor=0 readying"), null);
assert.equal(parseFrame("sensor=2 failed at test"), null);

const lines = [];
const stream = lineStream(line => lines.push(line));
stream("0,12");
stream.discardPartial();
stream("3,123\npartial ");
stream.discardPartial();
stream.discardPartial();
stream("1,1,1\r\n0,2,2\r\n");
stream.discardPartial();
stream("1,3,3\n");
assert.deepEqual(lines, ["0,2,2", "1,3,3"]);

// An interrupted final field may already be a valid number. Sweep every
// byte boundary through CRLF, including an intact final record and a
// completely missing one. Feed the marker itself one byte at a time.
assert.deepEqual(calibrationStatus("!WYF_CAL", grey), {kind:"starting"});
assert.equal(calibrationStatus("!WYF_CALx", grey), null);
function testMarker(marker, nextLine) {
    for (const sample of ["0,300,300\r\n", "1,65535,65535\r\n"]) {
        for (let end = 0; end <= sample.length; ++end) {
            const recording = createRecording();
            const received = [];
            const stream = lineStream(line => {
                received.push(line);
                recording.add(parseFrame(line));
            });
            stream("0,300,3\r\n" + sample.slice(0, end));
            for (const byte of marker + "\r\n") stream(byte);
            stream(nextLine + "\r\n");
            const intact = end === sample.length;
            const kept = intact ? ["0,300,3", sample.trim()] : ["0,300,3"];
            assert.deepEqual(received, [...kept, marker, nextLine]);
            assert.equal(recording.rows().length, kept.length);
            assert.deepEqual(toCsv(recording.rows()).split("\r\n"), [
                "sequence,sensor,raw_mm,filtered_mm,range_status",
                ...kept.map((line, i) => (i + 1) + "," + line + ",0"), ""
            ]);
        }
    }
    for (const partial of [saved, "sensor=0 failed at model", "sensor=0 invalid RangeStatus=2",
                           ...Array.from({length: 12}, (_, i) => "x".repeat(503 + i))]) {
        const received = [];
        const stream = lineStream(line => received.push(line));
        stream(partial + marker + "\r\n" + nextLine + "\r\n");
        assert.deepEqual(received, [marker, nextLine]);
    }
}
testMarker("!WYF_CAL", greyPrompt);
testMarker("!WYF_RANGE", "sensor,raw_mm,filtered_mm");

assert.deepEqual(parseFrame("sensor=0 failed at ranging disabled (rc=-14, ST=-30). Check setup and reset."),
    {id:0, state:"failed", stage:"ranging disabled", rc:-14, st:-30});

function testEvents() {
    const recording = createRecording();
    const add = line => recording.add(parseFrame(line));
    add("sensor=0 ready ID=0xEE recovered=0");
    add("0,100,100");
    add("sensor=0 failed at single range (rc=-11, ST=-7). Check setup and reset.");
    add("sensor=1 failed at configuration (duplicate AXI base)");
    add("sensor=0 ready ID=0xEE recovered=1");
    add("sensor=0 invalid RangeStatus=2");
    add("0,105,104");
    add("sensor=0 failed at VHV/phase (rc=-13, ST=0). Check setup and reset.");
    assert.deepEqual(toCsv(recording.rows()).split("\r\n"), [
        "sequence,sensor,raw_mm,filtered_mm,range_status,event,stage,rc,st,recovered",
        ",0,,,,ready,,,,0",
        "1,0,100,100,0,,,,,",
        ",0,,,,failed,single range,-11,-7,",
        ",1,,,,failed,configuration (duplicate AXI base),,,",
        ",0,,,,ready,,,,1",
        "2,0,,,2,resume,,,,",
        "3,0,105,104,0,,,,,",
        ",0,,,,failed,VHV/phase,-13,0,",
        ""
    ]);

    // Unknown UART text, punctuation and spreadsheet formulas stay out of the CSV.
    add("=SUM(1,2)");
    add("sensor=1 failed at =SUM(1,2) (rc=-6, ST=0). Check setup and reset.");
    add("sensor=0 ready ID=0xEE recovered=@foo");
    add("sensor=0 failed at +bad,1,2");
    assert.deepEqual(toCsv(recording.rows()).trim().split("\r\n").slice(-2), [
        ",1,,,,failed,,-6,0,", ",0,,,,failed,,,,"
    ]);
}

function testRetention() {
    const recording = createRecording();
    const add = line => recording.add(parseFrame(line));
    add("sensor=1 failed at filter configuration");
    add("0,1,1");
    add("sensor=0 failed at model ID (rc=-3, ST=0)");
    for (let i = 0; i < 5000; ++i) add("0,2,2");
    assert.deepEqual(recording.channels.map(rows => rows.length), [5000, 0]);
    assert.deepEqual(recording.rows().slice(0, 3).map(row => row.stage || row.seq),
                     ["filter configuration", "model ID", 2]);
    assert.equal(recording.channels[0][0].breakBefore, true);
    add("0,3,3");
    assert.deepEqual(recording.rows().slice(0, 2).map(row => row.stage || row.seq),
                     ["filter configuration", 3]);
    assert.equal(recording.channels[0][0].breakBefore, false);
    assert.equal(recording.rows().length, 5001);

    // A disconnected sensor's event stream must not grow without a bound.
    for (let i = 0; i < 5000; ++i) add("sensor=1 failed at configuration");
    assert.equal(recording.rows().length, 10000);
}

function testProgramStop() {
    for (const stage of ["configuration (duplicate AXI base)", "filter configuration"]) {
        const recording = createRecording();
        const add = line => recording.add(parseFrame(line));
        add("0,100,100");
        add("1,300,300");
        add("sensor=1 failed at " + stage);
        assert.equal(add("sensor=0 invalid RangeStatus=0"), null);
        assert.equal(add("Distance: 101 mm").breakBefore, true);
        assert.equal(add("1,301,301").breakBefore, true);
        assert.equal(add("0,102,102").breakBefore, false);
        assert.deepEqual(toCsv(recording.rows()).trim().split("\r\n").slice(-4), [
            ",1,,,,failed," + stage + ",,,",
            "3,0,101,101,0,resume,,,,", "4,1,301,301,0,resume,,,,", "5,0,102,102,0,,,,,"
        ]);
    }
    const recording = createRecording();
    recording.add(parseFrame("sensor=1 failed at configuration"));
    assert.equal(recording.add(parseFrame("0,102,102")).breakBefore, false);
}

function testRunBoundary() {
    const recording = createRecording();
    const add = line => recording.add(parseFrame(line));
    add("sensor=0 ready ID=0xEE recovered=0");
    recording.beginRun();
    assert.equal(add("0,150,150").breakBefore, false);
    assert.equal(add("1,300,300").breakBefore, false);
    add("sensor=0 ready ID=0xEE recovered=0");
    recording.beginRun();
    assert.equal(add("Distance: 151 mm").breakBefore, true);
    assert.equal(add("1,310,310").breakBefore, true);
    assert.equal(add("1,311,310").breakBefore, false);
    assert.equal(recording.rows().length, 7);
}

testEvents();
testRetention();
testRunBoundary();
testProgramStop();
console.log("PASS: serial framing, ranging and calibration markers, sample truncation, invalid profiles, event CSV, recovery and retention");
