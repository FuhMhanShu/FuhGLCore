import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url = process.argv[2] ?? 'http://127.0.0.1:8000/platform/web_input.html';
const directory = process.argv[3] ?? 'build-web/artifacts';
await mkdir(directory, { recursive: true });
const browser = await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const ready = page => page.waitForFunction(() => document.documentElement.dataset.result === 'running' && +document.documentElement.dataset.frames > 3);
const dataset = page => page.locator('html').evaluate(el => ({...el.dataset}));
const expectState = (page, expected) => page.waitForFunction(check => Object.entries(check).every(([key,value]) => document.documentElement.dataset[key] === String(value)), expected);
try {
  // Browser-protocol touch input (not a physical touchscreen) and a controlled
  // Standard Gamepad API fixture exercise the real WASM adapter and rendering.
  const touch = await browser.newPage({viewport:{width:900,height:780},hasTouch:true,deviceScaleFactor:1});
  const errors = [];
  touch.on('pageerror', error => errors.push(error.message));
  await touch.addInitScript(() => {
    window.testPad = null;
    Object.defineProperty(navigator,'getGamepads',{configurable:true,value:()=>[null,window.testPad]});
  });
  await touch.goto(url);
  await ready(touch);
  await touch.locator('#canvas').focus();
  await touch.evaluate(() => { window.testPad={connected:true,index:1,mapping:'standard',
    axes:[.6,-.4,0,0],buttons:Array.from({length:17},(_,i)=>({value:i===0?.75:0}))}; });
  await expectState(touch,{gamepad:1,axisX:.6,axisY:-.4,button:.75});
  const cdp = await touch.context().newCDPSession(touch);
  const box = await touch.locator('#canvas').boundingBox();
  assert.ok(box);
  const a={x:box.x+100,y:box.y+100,id:1}, b={x:box.x+260,y:box.y+170,id:2};
  await cdp.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[a,b]});
  await expectState(touch,{contacts:2,begins:2});
  await cdp.send('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{...a,x:a.x+35},b]});
  await touch.waitForFunction(() => +document.documentElement.dataset.moves > 0 &&
    Math.abs(+document.documentElement.dataset.touchX-135) < 3);
  await touch.screenshot({path:directory+'/web-input-multitouch.png'});
  await cdp.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
  await expectState(touch,{contacts:0,ends:2});
  await touch.evaluate(() => { window.testPad=null; });
  await expectState(touch,{gamepad:0,axisX:0,button:0});
  await cdp.send('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[a]});
  await expectState(touch,{contacts:1});
  await touch.locator('#outside').focus();
  await expectState(touch,{contacts:0,cancels:1});
  await cdp.send('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
  await touch.evaluate(() => { window.testPad={connected:true,index:1,mapping:'standard',
    axes:[1,0,0,0],buttons:Array.from({length:17},()=>({value:1}))}; });
  await expectState(touch,{gamepad:0});
  await touch.locator('#canvas').focus();
  await expectState(touch,{gamepad:1,axisX:1});
  await touch.locator('#stop').click();
  await expectState(touch,{result:'stopped'});
  const stopped=await dataset(touch);
  await touch.waitForTimeout(150);
  assert.equal((await dataset(touch)).frames,stopped.frames);
  assert.equal(await touch.locator('#canvas').evaluate(canvas=>canvas.style.touchAction),'');
  assert.deepEqual(errors,[]);
  await touch.close();

  // Actual trusted browser click asks Chromium for pointer lock. Some CI
  // environments deny it; that is an explicit unsupported outcome, never a
  // fabricated locked state. In that case also exercise the bridge with the
  // controlled lock/motion fixture below.
  const pointer = await browser.newPage({viewport:{width:900,height:760}});
  pointer.on('pageerror', error => errors.push(error.message));
  await pointer.goto(url);
  await ready(pointer);
  await pointer.locator('#lock').click();
  await pointer.waitForFunction(() => ['0','3','4'].includes(document.documentElement.dataset.lock));
  const result = await dataset(pointer);
  if (result.lock === '3') {
    assert.equal(await pointer.evaluate(()=>document.pointerLockElement?.id),'canvas');
    // Headless Chromium grants lock but CDP mouse.move does not provide
    // hardware-relative deltas. Inject an explicit DOM event while the real
    // browser lock is active; physical mouse acceptance is a separate gate.
    await pointer.evaluate(() => {
      document.dispatchEvent(new MouseEvent('mousemove',{movementX:32,movementY:-12}));
    });
    await expectState(pointer,{dx:+result.dx+32,dy:+result.dy-12});
    await pointer.screenshot({path:directory+'/web-input-pointer-lock.png'});
    await pointer.evaluate(()=>document.exitPointerLock());
    await expectState(pointer,{lock:1});
    console.log('Chromium pointer lock granted and exited; injected DOM relative motion passed');
  } else console.log('Chromium denied/unavailable pointer lock; explicit fallback verified');
  await pointer.close();

  // Deterministic API denial and a simulated lock state exercise both branches
  // even when a headless browser cannot grant pointer lock.
  const fixture = await browser.newPage();
  fixture.on('pageerror', error => errors.push(error.message));
  await fixture.addInitScript(() => {
    let locked=null;
    Object.defineProperty(document,'pointerLockElement',{configurable:true,get:()=>locked});
    HTMLCanvasElement.prototype.requestPointerLock=function(){
      if(window.denyLock) return Promise.reject(new Error('denied'));
      locked=this; document.dispatchEvent(new Event('pointerlockchange')); return Promise.resolve();
    };
    document.exitPointerLock=()=>{locked=null;document.dispatchEvent(new Event('pointerlockchange'));};
    window.denyLock=true;
  });
  await fixture.goto(url);
  await ready(fixture);
  await fixture.locator('#lock').click();
  await expectState(fixture,{lock:4});
  await fixture.evaluate(()=>{window.denyLock=false;});
  await fixture.locator('#lock').click();
  await expectState(fixture,{lock:3});
  await fixture.evaluate(()=>{
    document.dispatchEvent(new MouseEvent('mousemove',{movementX:12,movementY:-7}));
    document.dispatchEvent(new MouseEvent('mousemove',{movementX:3,movementY:2}));
  });
  await expectState(fixture,{dx:15,dy:-5});
  await fixture.locator('#outside').focus();
  await expectState(fixture,{lock:1});
  await fixture.locator('#stop').click();
  await expectState(fixture,{result:'stopped'});
  assert.deepEqual(errors,[]);
  await fixture.close();
  console.log('W1b input: multi-touch, cancellation, gamepad fixture, lock state, motion, denial and cleanup passed');
} finally { await browser.close(); }
