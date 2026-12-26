const { chromium }=require('playwright');
const { pathToFileURL }=require('url');
const assert=require('node:assert/strict');
(async()=>{
 require('node:fs').mkdirSync('build', {recursive:true});
 const browser=await chromium.launch({executablePath:process.env.CHROME_BIN || undefined,headless:true,args:['--disable-background-networking']});
 try{
 const page=await browser.newPage({viewport:{width:1210,height:845},reducedMotion:'reduce'});
 const errors=[];page.on('pageerror',err=>errors.push(err.message));
 await page.route('https://**/*',route=>route.abort());
 await page.goto(pathToFileURL(process.cwd()+'/tools/monitor/index.html').href);
 await page.click('#demo'); await page.waitForFunction(()=>Number(document.querySelector('#count').textContent)>=120);
 await page.screenshot({path:'build/monitor-preview.png'});
 await page.click('#freeze');const n=await page.textContent('#count');
 await page.waitForFunction(()=>sequence>=244);
 assert.equal(n,await page.textContent('#count'));
 await page.selectOption('#channel','1');
 const [dl]=await Promise.all([page.waitForEvent('download'),page.click('#save')]);
 assert.equal(dl.suggestedFilename(),'demo-samples.csv');
 const rows=require('fs').readFileSync(await dl.path(),'utf8').trim().split('\n');
 assert(rows.length>=241 && rows[2].startsWith('2,1,'));
 await page.click('#demo');
 await page.click('#reset');
 await page.setViewportSize({width:378,height:775});await page.waitForFunction(()=>document.querySelector('#count').textContent==='0');
 assert(await page.evaluate(()=>document.documentElement.scrollWidth<=378));
 await page.evaluate(()=>{
   let controller;
   const port={open:async (opts)=>{if(opts.baudRate!==115200)throw Error('wrong rate')},close:async()=>{},
     readable:new ReadableStream({start(c){controller=c;}})};
   Object.defineProperty(navigator,'serial',{value:{requestPort:async()=>port}});
   window.emitChunk=line=>controller.enqueue(new TextEncoder().encode(line));
 });
 await page.click('#connect');
 await page.waitForSelector('[data-type=live]');
 await page.evaluate(()=>{window.emitChunk('1,38');window.emitChunk('7,385\r\n0,100,100\r\n');});
 await page.waitForFunction(()=>document.querySelector('#filtered').textContent==='385');
 await page.evaluate(()=>window.emitChunk('sensor=1 invalid RangeStatus=2\n'));
 await page.waitForFunction(()=>document.querySelector('#invalid').textContent==='1');
 assert.equal(await page.textContent('#raw'),'—');
 await page.click('#connect');await page.waitForSelector('[data-type=offline]');
 assert.deepEqual(errors,[]);
 console.log('PASS browser: demo, pause/resume, CSV, phone width, synthetic serial stream, disconnect');
 }finally{await browser.close()}
})().catch(err=>{console.error(err);process.exit(1)});
