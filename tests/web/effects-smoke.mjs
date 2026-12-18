// W2d: image-based lighting, TAA, depth of field and volumetric fog in a real browser.
// examples/web_effects runs the checks of the native gl_smoke_pbr, gl_smoke_taa, gl_smoke_dof and
// gl_smoke_volfog tests and measures a GL call through the loader's function table.
// Any WebGL error in the console fails the test (dropped draws are invisible to some image checks).
import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_effects.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
try{
  const page=await browser.newPage({viewport:{width:900,height:760},deviceScaleFactor:1});
  const errors=[],warnings=[];
  page.on('pageerror',error=>errors.push(error.message));
  page.on('console',message=>{if(/disabled|INVALID|incomplete|Feedback loop|create failed|bake failed/i.test(message.text()))warnings.push(message.text());});
  await page.goto(url);
  await page.waitForFunction(()=>['passed','failed','unsupported'].includes(document.documentElement.dataset.result),null,{timeout:180000});
  const data=await page.locator('html').evaluate(el=>({...el.dataset}));
  assert.equal(data.result,'passed',`${await page.locator('#status').textContent()} ${JSON.stringify(data)}`);
  assert.equal(data.api,'WebGL');
  assert.equal(data.glError,'none');
  assert.ok(+data.pbrDielectric>60&&+data.pbrDielectricEnv>+data.pbrDielectric+30,'PBR + IBL');
  assert.ok(+data.pbrMetallic>240&&+data.pbrDeferred>40,'deferred PBR G-buffer');
  assert.ok(+data.taaRaw>0.001&&+data.taaAcc<+data.taaRaw*0.5,'TAA jitter and accumulation');
  assert.ok(+data.dofFarOn<+data.dofFarOff*0.7,'DoF blurs the far box');
  assert.ok(+data.fogFar>0.02&&+data.fogShaftOn<+data.fogShaftOff*0.75,'volumetric fog + light shaft');
  assert.equal(data.fogNaN,'0');
  assert.ok(+data.callNs>=0&&+data.directNs>=0,'call cost measured');
  await page.waitForFunction(()=>+document.documentElement.dataset.frames>30,null,{timeout:120000});
  await page.screenshot({path:directory+'/web-effects-running.png'});
  assert.deepEqual(errors,[]);
  assert.deepEqual(warnings,[],'no WebGL errors, feedback loops or disabled effects');
  console.log(`web effects smoke: pbr ${data.pbrDielectric}/${data.pbrMetal}/${data.pbrRoughMetal}/${data.pbrDielectricEnv} deferred ${data.pbrDeferred} metallic ${data.pbrMetallic}, taa raw ${data.taaRaw} acc ${data.taaAcc}, dof far ${data.dofFarOff}->${data.dofFarOn}, fog far ${data.fogFar} shaft ${data.fogShaftOff}->${data.fogShaftOn}, call ${data.callNs} ns vs direct ${data.directNs} ns`);
}finally{await browser.close();}
