import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_app.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const expectState=(page,expected)=>page.waitForFunction(check=>Object.entries(check).every(([key,value])=>document.documentElement.dataset[key]===String(value)),expected);
const snapshot=page=>page.locator('html').evaluate(el=>({...el.dataset}));
const ready=page=>page.waitForFunction(()=>document.documentElement.dataset.result==='running'&&
  document.documentElement.dataset.mainReturned==='1'&&+document.documentElement.dataset.renders>3);
const active=page=>page.evaluate(()=>({active:Module._fuhgl_demo_app_active(),open:Module._fuhgl_demo_app_open()}));
try{
  const page=await browser.newPage({viewport:{width:900,height:780},deviceScaleFactor:1});
  const errors=[];
  page.on('pageerror',error=>errors.push(error.message));
  await page.goto(url);await ready(page);
  await expectState(page,{starts:1,input:1,host:1,resource:1});
  assert.deepEqual(await active(page),{active:1,open:1});
  assert.equal(await page.evaluate(()=>Module._fuhgl_demo_app_start(0,0,0)),1,'duplicate start');
  const first=await snapshot(page);
  assert.ok(+first.delta>0&&+first.delta<=.25);
  await page.locator('#fuhgl-text').fill('Browser App · Grüße 世界');
  await page.screenshot({path:directory+'/web-app-running.png'});
  await page.locator('#stop').click();
  await expectState(page,{result:'stopped',shutdowns:1,reason:0,contextAtShutdown:1,cleaned:1,input:0,host:0,resource:0});
  assert.deepEqual(await active(page),{active:0,open:0});
  const stopped=await snapshot(page);
  await page.waitForTimeout(120);
  assert.equal((await snapshot(page)).renders,stopped.renders);

  // The actual browser keeps processing frames and DOM work at a 15 FPS cap.
  // Deadline/cap arithmetic is tested deterministically in the native unit test.
  await page.locator('#slow').click();
  await expectState(page,{result:'running',starts:2,input:1,host:1});
  await page.waitForFunction(()=>Math.abs(+document.documentElement.dataset.delta-.02)<1e-6);
  const pacingStart=await page.evaluate(()=>({time:performance.now(),renders:+document.documentElement.dataset.renders}));
  await page.waitForTimeout(500);
  const pacingEnd=await page.evaluate(()=>({time:performance.now(),renders:+document.documentElement.dataset.renders}));
  assert.ok(pacingEnd.renders>pacingStart.renders);
  assert.ok(pacingEnd.renders-pacingStart.renders<=(pacingEnd.time-pacingStart.time)*15/1000+2,'browser cap exceeded');
  await expectState(page,{starts:2});
  // Stop from inside update must not render or present a partial extra frame.
  const before=await page.evaluate(()=>{
    const d=document.documentElement.dataset;
    const counts={updates:+d.updates,renders:+d.renders};
    Module._fuhgl_demo_app_stop_in(1);
    return counts;
  });
  await expectState(page,{result:'stopped',shutdowns:2,reason:0,cleaned:1,input:0,host:0});
  const after=await snapshot(page);
  assert.equal(+after.updates,before.updates+1);
  assert.equal(+after.renders,before.renders);
  assert.equal(await page.evaluate(()=>Module._fuhgl_demo_app_start(0,0,1)),1);
  await expectState(page,{result:'init-failed',starts:3,shutdowns:3,reason:2,cleaned:1,input:0,host:0});
  assert.deepEqual(await active(page),{active:0,open:0});

  await page.locator('#start').click();
  await expectState(page,{result:'running',starts:4});
  await page.waitForFunction(()=>+document.documentElement.dataset.delta>0);
  await page.evaluate(()=>Module._fuhgl_demo_app_stop_in(2));
  await expectState(page,{result:'stopped',shutdowns:4,reason:0,cleaned:1});
  await page.locator('#start').click();
  await expectState(page,{result:'running',starts:5});
  await page.evaluate(()=>Module._fuhgl_demo_app_destroy());
  await expectState(page,{result:'destroyed',shutdowns:4,input:0,host:0,resource:0});
  const destroyed=await snapshot(page);await page.waitForTimeout(120);
  assert.equal((await snapshot(page)).renders,destroyed.renders);
  assert.deepEqual(errors,[]);
  await page.close();

  // Actual WebGL context loss is delivered even when rendering is capped.
  const lost=await browser.newPage();
  lost.on('pageerror',error=>errors.push(error.message));
  await lost.goto(url);await ready(lost);
  await lost.locator('#stop').click();
  await expectState(lost,{result:'stopped'});
  assert.equal(await lost.evaluate(()=>Module._fuhgl_demo_app_start(1,0,0)),0);
  await expectState(lost,{result:'running',starts:2});
  await lost.evaluate(()=>document.getElementById('canvas').getContext('webgl2').getExtension('WEBGL_lose_context').loseContext());
  await expectState(lost,{result:'context-lost',shutdowns:2,reason:1,contextAtShutdown:0,input:0,host:0});
  assert.deepEqual(await active(lost),{active:0,open:0});
  const end=await snapshot(lost);await lost.waitForTimeout(120);assert.equal((await snapshot(lost)).renders,end.renders);
  await lost.close();

  const unavailable=await browser.newPage();
  await unavailable.addInitScript(()=>{
    const get=HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext=function(type,...args){return type==='webgl2'?null:get.call(this,type,...args);};
  });
  await unavailable.goto(url);
  await expectState(unavailable,{result:'unsupported',mainReturned:1});
  assert.deepEqual(await active(unavailable),{active:0,open:0});
  await unavailable.close();
  assert.deepEqual(errors,[]);
  console.log('W1b.3 App: non-blocking startup, real render, frame cap, update/render stop, init failure, restart, destruction, context loss and unsupported browser passed');
}finally{await browser.close();}
