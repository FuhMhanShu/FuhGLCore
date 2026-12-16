import assert from 'node:assert/strict';
import { mkdir, readFile } from 'node:fs/promises';
import { chromium } from 'playwright';
const url=process.argv[2]??'http://127.0.0.1:8000/platform/web_host.html';
const directory=process.argv[3]??'build-web/artifacts';
await mkdir(directory,{recursive:true});
const browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const ready=page=>page.waitForFunction(()=>document.documentElement.dataset.result==='running'&&+document.documentElement.dataset.frames>3);
const expectState=(page,expected)=>page.waitForFunction(check=>Object.entries(check).every(([key,value])=>document.documentElement.dataset[key]===String(value)),expected);
const snapshot=page=>page.locator('html').evaluate(el=>({...el.dataset}));
const fingerprint=bytes=>{let hash=2166136261;for(const byte of bytes)hash=Math.imul(hash^byte,16777619);return hash>>>0;};
const text='Grüße 世界 🎮 é';
const textBytes=Buffer.from(text,'utf8');
try{
  const context=await browser.newContext({viewport:{width:900,height:900},acceptDownloads:true});
  await context.grantPermissions(['clipboard-read','clipboard-write'],{origin:new URL(url).origin});
  const page=await context.newPage();
  const errors=[];
  page.on('pageerror',error=>errors.push(error.message));
  await page.goto(url);await ready(page);
  const input=page.locator('#fuhgl-text');
  await input.fill(text);
  await expectState(page,{textSize:textBytes.length,textHash:fingerprint(textBytes),composing:0});
  // Controlled DOM IME events; browser/native IME hardware is a separate gate.
  await input.evaluate(el=>el.dispatchEvent(new CompositionEvent('compositionstart',{data:'中'})));
  await input.fill('中文');
  await expectState(page,{composing:1,textSize:6,textHash:fingerprint(Buffer.from('中文'))});
  await input.evaluate(el=>el.dispatchEvent(new CompositionEvent('compositionend',{data:'中文'})));
  await expectState(page,{composing:0});
  await input.fill('é'.repeat(32769));
  await expectState(page,{tooLarge:1,textSize:0});
  await input.fill(text);
  await expectState(page,{tooLarge:0,textHash:fingerprint(textBytes)});

  // Genuine Chromium Clipboard API with origin permissions, not a fixture.
  await page.locator('#copy').click();
  await expectState(page,{operation:1,operationStatus:0,results:1});
  await input.fill('');
  await expectState(page,{textSize:0});
  await page.locator('#paste').click();
  await expectState(page,{operation:0,operationStatus:0,results:2,resultHash:fingerprint(textBytes),textHash:fingerprint(textBytes)});
  assert.equal(await input.inputValue(),text);
  const textDownload=page.waitForEvent('download');
  await page.locator('#download-text').click();
  const note=await textDownload;
  assert.equal(note.suggestedFilename(),'fuhgl-note.txt');
  assert.deepEqual(await readFile(await note.path()),textBytes);
  await expectState(page,{operation:3,operationStatus:0,results:3});

  // Real file picker via browser automation, with binary bytes including NUL.
  const binary=Buffer.from([0,255,128,42,10,0,9,13,0,192]);
  const chooserPromise=page.waitForEvent('filechooser');
  await page.locator('#import').click();
  const chooser=await chooserPromise;
  await chooser.setFiles({name:'Level 世界.bin',mimeType:'application/octet-stream',buffer:binary});
  await expectState(page,{operation:2,operationStatus:0,results:4,filename:'Level 世界.bin',resultSize:binary.length,resultHash:fingerprint(binary),hasImported:1});
  await page.screenshot({path:directory+'/web-host-text-file.png'});
  const roundTrip=page.waitForEvent('download');
  await page.locator('#download-file').click();
  const out=await roundTrip;
  assert.equal(out.suggestedFilename(),'fuhgl-roundtrip.bin');
  assert.deepEqual(await readFile(await out.path()),binary);
  await expectState(page,{operation:3,operationStatus:0,results:5});
  const cancelPromise=page.waitForEvent('filechooser');
  await page.locator('#import').click();
  await cancelPromise;
  await page.evaluate(()=>document.querySelector('input[type=file]').dispatchEvent(new Event('cancel')));
  await expectState(page,{operation:2,operationStatus:1,results:6,busy:0});
  const oversizePromise=page.waitForEvent('filechooser');
  await page.locator('#import').click();
  const oversized=await oversizePromise;
  await oversized.setFiles({name:'oversized.bin',mimeType:'application/octet-stream',buffer:Buffer.alloc(16*1024*1024+1)});
  await expectState(page,{operation:2,operationStatus:4,results:7,busy:0});
  assert.equal(await page.locator('input[type=file]').count(),0);
  await page.locator('#stop').click();await expectState(page,{result:'stopped'});
  const stopped=await snapshot(page);await page.waitForTimeout(150);
  assert.equal((await snapshot(page)).frames,stopped.frames);
  assert.deepEqual(errors,[]);
  await context.close();

  // Deterministic API denial, unavailable service, oversized clipboard and
  // stale promise identity after teardown/restart, independent of permissions.
  const fixture=await browser.newPage();
  fixture.on('pageerror',error=>errors.push(error.message));
  await fixture.addInitScript(()=>{
    window.mode='deny';
    const clipboard={
      readText(){
        if(window.mode==='deny')return Promise.reject(new DOMException('Denied','NotAllowedError'));
        if(window.mode==='oversize')return Promise.resolve('é'.repeat(32769));
        return new Promise(resolve=>{window.finishRead=resolve;});
      },
      writeText(){return Promise.reject(new DOMException('Denied','NotAllowedError'));}
    };
    Object.defineProperty(navigator,'clipboard',{configurable:true,get:()=>window.mode==='unavailable'?undefined:clipboard});
  });
  await fixture.goto(url);await ready(fixture);
  await fixture.locator('#paste').click();
  await expectState(fixture,{operation:0,operationStatus:3,results:1});
  await fixture.evaluate(()=>{window.mode='unavailable';});
  await fixture.locator('#paste').click();
  await expectState(fixture,{operation:0,operationStatus:2,results:2});
  await fixture.evaluate(()=>{window.mode='oversize';});
  await fixture.locator('#paste').click();
  await expectState(fixture,{operation:0,operationStatus:4,results:3});
  await fixture.evaluate(()=>{window.mode='pending';});
  await fixture.locator('#paste').click();
  await expectState(fixture,{busy:1});
  assert.equal(await fixture.evaluate(()=>Module._fuhgl_demo_host_read()),0,'second request while pending must be refused');
  await fixture.locator('#restart').click();
  await expectState(fixture,{busy:0});
  await fixture.evaluate(()=>window.finishRead('stale result'));
  await fixture.waitForTimeout(150);
  assert.equal((await snapshot(fixture)).results,'3');
  assert.equal(await fixture.locator('#fuhgl-text').inputValue(),'');
  await fixture.evaluate(()=>{window.mode='deny';});
  await fixture.locator('#paste').click();
  await expectState(fixture,{operationStatus:3,results:4});
  await fixture.locator('#stop').click();
  await expectState(fixture,{result:'stopped'});
  assert.deepEqual(errors,[]);
  await fixture.close();
  console.log('W1b.2 host: UTF-8/IME events, real clipboard, binary file round-trip, cancel/limit, denial, busy and stale promise passed');
}finally{await browser.close();}
