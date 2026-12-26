"use strict";

const $ = id => document.getElementById(id);
const chart = $("chart");
const channels = [[], []];
let sequence = 0, paused = false, demoTimer = null;
let reader = null, port = null, closing = false, pendingFrame = false;
let messages = [];
const live = () => channels[Number($("channel").value)];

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

function schedule() {
    if (paused || pendingFrame) return;
    pendingFrame = true;
    requestAnimationFrame(() => { pendingFrame = false; if (!paused) render(); });
}

function render() {
    const rows = live();
    const last = rows[rows.length-1];
    const valid = rows.reduce((n,r) => n + (r.raw !== null), 0);
    $("raw").textContent = last?.raw ?? "—";
    $("filtered").textContent = last?.filtered ?? "—";
    $("count").textContent = valid;
    $("invalid").textContent = rows.length-valid;
    const points = rows.slice(-120);
    const values = points.filter(r => r.raw !== null).flatMap(r => [r.raw,r.filtered]);
    const dpr = window.devicePixelRatio || 1;
    const w = chart.clientWidth, h = chart.clientHeight;
    chart.width = w*dpr;
    chart.height = h*dpr;
    const ctx = chart.getContext("2d");
    ctx.scale(dpr,dpr);
    const lo = values.length ? Math.min(...values) : 0;
    const hi = values.length ? Math.max(...values) : 1000;
    const step = Math.max(10, Math.ceil((hi-lo)/40)*10);
    const base = Math.max(0, Math.floor(lo/step)*step - step);
    const top = base + 6*step;
    const x = i => 56 + (w-72)*i/Math.max(1,points.length-1);
    const y = v => 31 + (h-68)*(top-v)/(top-base);
    ctx.font = "13px Consolas, monospace";
    ctx.fillStyle = "#a3b8d0";
    ctx.fillText("mm",12,15);
    ctx.textAlign = "right";
    ctx.lineWidth = 1;
    ctx.strokeStyle = "#29415e";
    for (let i=0; i<=6; i++) {
        const tick = base+i*step;
        ctx.fillText(tick,46,y(tick)+4);
        ctx.beginPath();
        ctx.moveTo(55,y(tick));
        ctx.lineTo(w-14,y(tick));
        ctx.stroke();
    }
    const marks = Math.min(points.length-1, w < 500 ? 3 : 6);
    for (let i=0; i<=marks; i++) {
        const j = Math.round(i*(points.length-1)/Math.max(1,marks));
        ctx.textAlign = i === marks ? "right" : "center";
        ctx.fillText("#"+points[j].seq,x(j),h-10);
    }
    if (!values.length) {
        ctx.textAlign = "center";
        ctx.fillText("等待有效样本",w/2+17,h/2-12);
    }
    for (const [field,color,width] of [["raw","#8bc5ff",1.5],["filtered","#5eead4",2.7]]) {
        ctx.beginPath();
        ctx.lineJoin = "round";
        ctx.strokeStyle = ctx.fillStyle = color;
        ctx.lineWidth = width;
        let pen = false;
        points.forEach((row,i) => {
            if (row[field] === null) { pen=false; return; }
            const px=x(i), py=y(row[field]);
            if (pen) ctx.lineTo(px,py);
            else { ctx.moveTo(px,py); ctx.fillRect(px-1.5,py-1.5,3,3); }
            pen=true;
        });
        ctx.stroke();
        if (last && last[field] !== null) {
            ctx.beginPath();
            ctx.arc(x(points.length-1),y(last[field]),4,0,Math.PI*2);
            ctx.fill();
        }
    }
}

function pause(value) {
    paused = value;
    $("freeze").textContent = paused ? "继续显示" : "暂停显示";
    $("freeze").setAttribute("aria-pressed", String(paused));
    if (!paused) schedule();
}
function reset() {
    channels.forEach(rows => rows.length=0);
    messages = [];
    sequence = 0;
    $("save").disabled = true;
    pause(false);
    log("等待数据。无效样本会在曲线上留出断点。");
}
$("channel").onchange = () => pause(false);
$("freeze").onclick = () => pause(!paused);
$("reset").onclick = reset;
$("save").onclick = () => {
    const rows = channels.flat().sort((a,b) => a.seq-b.seq);
    const a = document.createElement("a");
    a.href = URL.createObjectURL(new Blob([toCsv(rows)], {type:"text/csv;charset=utf-8"}));
    a.download = ($("mode").dataset.type === "demo" ? "demo" : "vl53l0x")+"-samples.csv";
    a.click();
    setTimeout(() => URL.revokeObjectURL(a.href),1000);
};
$("demo").onclick = () => {
    if (demoTimer !== null) {
        clearInterval(demoTimer);
        demoTimer = null;
        mode("演示已停止","demo");
        $("connect").disabled=false;
        $("demo").textContent="演示数据";
        return;
    }
    reset();
    let tick=0;
    const windows=[[],[]];
    function generate() {
        for (let id=0;id<2;id++) {
            const center = 375 + 112*Math.sin(tick/14+id) + 35*Math.cos(tick/7) + id*200;
            const raw = Math.round(center+13*Math.cos(tick*5.31)+10*Math.sin(tick*2.7));
            const samples=windows[id];
            samples.push(raw);
            if (samples.length>5) samples.shift();
            const sorted=[...samples].sort((a,b)=>a-b);
            const mid = Math.floor(sorted.length / 2);
            const median = Math.round((sorted[mid] + sorted[sorted.length-1-mid]) / 2);
            accept([id,raw,median].join(","));
        }
        tick++;
    }
    for (let i=0;i<120;i++) generate();
    demoTimer=setInterval(generate,250);
    mode("演示数据","demo");
    $("connect").disabled=true;
    $("demo").textContent="停止演示";
    log("模拟双路数据 · 5 点中值滤波 · 未连接真实设备");
};

$("connect").onclick = async () => {
    if (reader) {
        closing=true;
        $("connect").disabled=true;
        try { await reader.cancel(); } catch (_) { /* unplugged */ }
        return;
    }
    if (!navigator.serial) {
        log("此页面无法访问串口。请从 localhost 使用 Chrome 或 Edge 打开。");
        return;
    }
    $("demo").disabled=$("connect").disabled=true;
    try {
        port=await navigator.serial.requestPort();
        await port.open({baudRate:115200});
        reader=port.readable.getReader();
        const decoder=new TextDecoder();
        const feed=lineStream(accept);
        reset();
        closing=false;
        mode("串口已连接","live");
        $("connect").textContent="断开串口";
        $("connect").disabled=false;
        for (;;) {
            const {done,value}=await reader.read();
            if (done) break;
            feed(decoder.decode(value,{stream:true}));
        }
        log(closing ? "采集已停止，数据可导出。" : "串口已断开，可重新连接。");
    } catch (e) {
        if (e.name!=="NotFoundError") log("串口错误 · "+e.message);
    } finally {
        if (reader) reader.releaseLock();
        reader=null;
        if (port) { try { await port.close(); } catch (_) { /* open failed */ } }
        port=null;
        if ($("mode").dataset.type==="live") mode("未连接","offline");
        $("connect").textContent="连接串口";
        $("demo").disabled=$("connect").disabled=false;
    }
};
window.addEventListener("resize",schedule);
schedule();
