// W3: download size and frame time of the reference scenes (recorded, not a pass/fail gate).
// Sizes come from the built files (raw and gzip -9); frame time is the mean/95th percentile of
// requestAnimationFrame intervals over 3 s after warm-up. In CI Chromium renders with SwiftShader
// (CPU), so frame times are an upper bound, not a GPU measurement.
import { readFile, writeFile, mkdir } from 'node:fs/promises';
import { gzipSync } from 'node:zlib';
import { chromium } from 'playwright';
const root=process.argv[2]??'build-web';
const base=process.argv[3]??'http://127.0.0.1:8000';
const out=process.argv[4]??'build-web/artifacts';
const pages=['platform/web_app','platform/web_gl','platform/web_forward','platform/web_deferred','platform/web_effects','consumer/fuhgl_consumer'];
await mkdir(out,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const rows=[];
try{
  for(const name of pages){
    const size={};
    for(const ext of ['wasm','js']){
      const bytes=await readFile(`${root}/${name}.${ext}`);
      size[ext]={raw:bytes.length,gzip:gzipSync(bytes,{level:9}).length};
    }
    const page=await browser.newPage({viewport:{width:900,height:700},deviceScaleFactor:1});
    const t0=Date.now();
    await page.goto(`${base}/${name}.html`);
    await page.waitForFunction(()=>['passed','running','failed','unsupported'].includes(document.documentElement.dataset.result),null,{timeout:180000});
    const startupMs=Date.now()-t0;
    const frame=await page.evaluate(()=>new Promise(resolve=>{
      const intervals=[];let last=0,warm=0;
      const step=t=>{if(warm<30){warm++;last=t;requestAnimationFrame(step);return;}
        intervals.push(t-last);last=t;
        if(intervals.reduce((a,b)=>a+b,0)<3000)requestAnimationFrame(step);
        else{intervals.sort((a,b)=>a-b);resolve({mean:intervals.reduce((a,b)=>a+b,0)/intervals.length,p95:intervals[Math.floor(intervals.length*0.95)],frames:intervals.length});}};
      requestAnimationFrame(step);}));
    const canvas=await page.evaluate(()=>{const c=document.querySelector('canvas');return `${c.width}x${c.height}`;});
    const heap=await page.evaluate(()=>performance.memory?performance.memory.usedJSHeapSize:0);
    rows.push({name,result:await page.evaluate(()=>document.documentElement.dataset.result),size,startupMs,canvas,frameMs:frame,jsHeap:heap});
    await page.close();
  }
}finally{await browser.close();}
await writeFile(`${out}/web-measurements.json`,JSON.stringify(rows,null,2));
const kb=n=>(n/1024).toFixed(0);
console.log('| page | wasm KiB (gzip) | js KiB (gzip) | startup ms | canvas | frame ms mean / p95 |');
console.log('| --- | --- | --- | --- | --- | --- |');
for(const r of rows)console.log(`| ${r.name} | ${kb(r.size.wasm.raw)} (${kb(r.size.wasm.gzip)}) | ${kb(r.size.js.raw)} (${kb(r.size.js.gzip)}) | ${r.startupMs} | ${r.canvas} | ${r.frameMs.mean.toFixed(1)} / ${r.frameMs.p95.toFixed(1)} |`);
