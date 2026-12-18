// W2c: deferred renderer, post chain, point-light and cascaded shadows in a real browser.
// examples/web_deferred runs the checks of the native gl_smoke_deferred_fx and gl_smoke_csm tests.
// Any WebGL error in the console fails the test: WebGL drops draws (e.g. on a framebuffer/texture
// feedback loop) that desktop GL would execute, and the image checks alone can miss that.
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_deferred.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
try{
  const page=await browser.newPage({viewport:{width:900,height:700},deviceScaleFactor:1});
  const errors=[],warnings=[];
  page.on('pageerror',error=>errors.push(error.message));
  page.on('console',message=>{if(/disabled|INVALID|incomplete|Feedback loop|create failed/i.test(message.text()))warnings.push(message.text());});
  await page.goto(url);
  await page.waitForFunction(()=>['passed','failed','unsupported'].includes(document.documentElement.dataset.result),null,{timeout:120000});
  const data=await page.locator('html').evaluate(el=>({...el.dataset}));
  assert.equal(data.result,'passed',`${await page.locator('#status').textContent()} ${JSON.stringify(data)}`);
  assert.equal(data.api,'WebGL');
  assert.equal(data.glError,'none');
  assert.ok(+data.deferredLit>300,'deferred scene lit');
  assert.ok(+data.ssao>20&&+data.bloom>20&&+data.rays>150&&+data.parallax>50,'post effects');
  assert.ok(+data.pointShadow>20&&+data.pointShadow<+data.deferredLit/4,`point shadow ${data.pointShadow}`);
  assert.ok(+data.csmNear>100&&+data.csmFar>15,'cascades');
  await page.waitForFunction(()=>+document.documentElement.dataset.frames>30,null,{timeout:120000});
  await page.screenshot({path:directory+'/web-deferred-running.png'});
  assert.deepEqual(errors,[]);
  assert.deepEqual(warnings,[],'no WebGL errors, feedback loops or disabled effects');
  console.log(`web deferred smoke: ssao ${data.ssao}, bloom ${data.bloom}, rays ${data.rays}, point ${data.pointShadow}, csm ${data.csmNear}/${data.csmFar}`);
}finally{await browser.close();}
