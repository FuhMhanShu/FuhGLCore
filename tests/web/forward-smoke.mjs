// W2b: the render module in a real browser. examples/web_forward runs the checks of the native
// gl_smoke_forward test (lit floor, shadow blob from the automatic shadow pass, fog) through
// ForwardRenderer on WebGL 2, then keeps rendering an orbiting view of the scene.
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_forward.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
try{
  const page=await browser.newPage({viewport:{width:900,height:700},deviceScaleFactor:1});
  const errors=[],warnings=[];
  page.on('pageerror',error=>errors.push(error.message));
  page.on('console',message=>{if(/disabled|INVALID|incomplete|Feedback loop/i.test(message.text()))warnings.push(message.text());});
  await page.goto(url);
  await page.waitForFunction(()=>['passed','failed','unsupported'].includes(document.documentElement.dataset.result));
  const data=await page.locator('html').evaluate(el=>({...el.dataset}));
  assert.equal(data.result,'passed',`${await page.locator('#status').textContent()} ${JSON.stringify(data)}`);
  assert.equal(data.api,'WebGL');
  assert.equal(data.glError,'none');
  assert.ok(+data.lit>500,'lit floor');
  assert.ok(+data.darker>150&&+data.darker<+data.lit/4,`shadow blob ${data.darker}`);
  assert.ok(+data.redFar>300&&+data.redFarUnfogged<+data.redFar/4,'fog');
  await page.waitForFunction(()=>+document.documentElement.dataset.frames>40);
  await page.screenshot({path:directory+'/web-forward-running.png'});
  assert.deepEqual(errors,[]);
  assert.deepEqual(warnings,[],'no disabled effects or WebGL errors');
  console.log(`web forward smoke: lit ${data.lit}, shadow ${data.darker}, fog ${data.redFar}`);
}finally{await browser.close();}
