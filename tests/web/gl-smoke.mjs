// W2a: the fuhgl GL module in a real browser. Checks the detected API family, the GLSL ES 3.00
// conversion, absent compute/SSBO features, the float-render-target probe and the pixels of the
// lit instanced check frame (read back through a framebuffer, the WebGL fallback for glGetTexImage).
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_gl.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
try{
  const page=await browser.newPage({viewport:{width:900,height:700},deviceScaleFactor:1});
  const errors=[],logs=[];
  page.on('pageerror',error=>errors.push(error.message));
  page.on('console',message=>logs.push(message.text()));
  await page.goto(url);
  await page.waitForFunction(()=>['passed','failed','unsupported'].includes(document.documentElement.dataset.result));
  const data=await page.locator('html').evaluate(el=>({...el.dataset}));
  assert.equal(data.result,'passed',`${await page.locator('#status').textContent()} ${JSON.stringify(data)}`);
  assert.equal(data.api,'WebGL');
  assert.equal(data.esVersion,'3.0');
  assert.equal(data.glsl,'300es');
  assert.equal(data.compute,'0','WebGL 2 must not report compute');
  assert.equal(data.ssbo,'0','WebGL 2 must not report SSBOs');
  assert.equal(data.texReadback,'0','glGetTexImage is desktop only');
  assert.equal(data.instancing,'1');
  assert.ok(['rgba16f','fallback-rgba8'].includes(data.floatTarget),`float target ${data.floatTarget}`);
  assert.ok(logs.some(line=>line.startsWith('WebGL 2 (OpenGL ES 3.0)')),'capability report logged');
  // the scene keeps animating after the check frame
  await page.waitForFunction(()=>+document.documentElement.dataset.frames>30);
  await page.screenshot({path:directory+'/web-gl-running.png'});
  assert.deepEqual(errors,[]);
  console.log(`web gl smoke: ${data.api} ES ${data.esVersion}, GLSL ${data.glsl}, float target ${data.floatTarget}, pixels ${data.pixels}`);
}finally{await browser.close();}
