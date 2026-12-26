"use strict";
const assert = require("node:assert/strict");
const {lineStream, parseFrame, toCsv} = require("../../tools/monitor/protocol.js");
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
assert.equal(toCsv([{...rows[2],seq:10}]),"sequence,sensor,raw_mm,filtered_mm,range_status\r\n10,1,,,2\r\n");
console.log("PASS: serial framing, two devices, invalid samples, legacy output and CSV export");
