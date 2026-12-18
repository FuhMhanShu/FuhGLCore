// W3: downstream consumer of the installed web SDK (tests/package, built with
// fuhgl_add_web_executable() and the SDK's default page) renders a lit box in a real browser.
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/consumer/fuhgl_consumer.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
try{
  const page=await browser.newPage({viewport:{width:800,height:500},deviceScaleFactor:1});
  const errors=[],warnings=[];
  page.on('pageerror',error=>errors.push(error.message));
  page.on('console',message=>{if(/disabled|INVALID|incomplete|Feedback loop|failed/i.test(message.text())&&!/Failed to load resource/.test(message.text()))warnings.push(message.text());});
  await page.goto(url);
  await page.waitForFunction(()=>['passed','failed','unsupported'].includes(document.documentElement.dataset.result),null,{timeout:60000});
  const data=await page.locator('html').evaluate(el=>({...el.dataset}));
  assert.equal(data.result,'passed',`${await page.locator('#status').textContent()} ${JSON.stringify(data)}`);
  assert.equal(await page.title(),'FuhGLCore web SDK consumer','title from fuhgl_add_web_executable(TITLE)');
  assert.ok(+data.brightest>120,'lit box');
  await page.screenshot({path:directory+'/web-sdk-consumer.png'});
  assert.deepEqual(errors,[]);
  assert.deepEqual(warnings,[]);
  console.log(`web consumer smoke: brightest red ${data.brightest}`);
}finally{await browser.close();}
