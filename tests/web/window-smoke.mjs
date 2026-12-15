import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';
const url = process.argv[2] ?? 'http://127.0.0.1:8000/platform/web_window.html';
const directory = process.argv[3] ?? 'build-web/artifacts';
await mkdir(directory, { recursive: true });
const browser = await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
const counters = page => page.locator('html').evaluate(el => ({...el.dataset}));
const ready = page => page.waitForFunction(() => document.documentElement.dataset.result === 'running' &&
  +document.documentElement.dataset.frames > 3);
try {
  const page = await browser.newPage({viewport:{width:850,height:800},deviceScaleFactor:2});
  const errors = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.goto(url);
  await ready(page);
  const initial = await counters(page);
  assert.equal(+initial.fbWidth, +initial.cssWidth*2);
  assert.equal(+initial.fbHeight, +initial.cssHeight*2);
  await page.setViewportSize({width:540,height:650});
  await page.waitForFunction(before => {
    const d=document.documentElement.dataset;
    return d.result==='running' && +d.frames>+before.frames && +d.resizes>+before.resizes &&
      +d.cssWidth<+before.cssWidth && +d.fbWidth===2*+d.cssWidth && +d.fbHeight===2*+d.cssHeight;
  },initial);
  await page.locator('#canvas').click({position:{x:50,y:45}});
  await page.keyboard.down('ArrowRight');
  await page.waitForFunction(() => document.documentElement.dataset.held === '1');
  await page.locator('#outside').focus(); // blur must synthesize release
  await page.waitForFunction(() => document.documentElement.dataset.held === '0' &&
     +document.documentElement.dataset.keyReleases > 0);
  await page.keyboard.up('ArrowRight');
  await page.locator('#canvas').click({position:{x:50,y:45}});
  await page.mouse.wheel(0,100);
  await page.waitForFunction(() => +document.documentElement.dataset.scrolls > 0 &&
    +document.documentElement.dataset.mousePresses > 0 && +document.documentElement.dataset.mouseReleases > 0);
  assert.equal((await counters(page)).result,'running');
  await page.screenshot({path:directory+'/web-window-hidpi.png'});
  await page.keyboard.press('Escape');
  await page.waitForFunction(() => document.documentElement.dataset.result==='stopped');
  const stopped=await counters(page);
  await page.waitForTimeout(150);
  assert.equal((await counters(page)).frames,stopped.frames,'frames continued after stop');
  assert.deepEqual(errors,[]);
  await page.close();

  // Deliberate context loss must prevent further rendering and give an explicit
  // recoverable user-facing state rather than leaving a stuck or clipped view.
  const lost=await browser.newPage();
  await lost.goto(url);
  await ready(lost);
  await lost.evaluate(() => {
    const gl=document.getElementById('canvas').getContext('webgl2');
    const ext=gl.getExtension('WEBGL_lose_context');
    if (!ext) throw new Error('test context loss extension unavailable');
    ext.loseContext();
  });
  await lost.waitForFunction(() => document.documentElement.dataset.result==='context-lost');
  const lostCounters=await counters(lost);
  await lost.waitForTimeout(150);
  assert.equal((await counters(lost)).frames,lostCounters.frames);
  await lost.close();
  console.log('Window platform: frames, HiDPI / resize, keyboard focus, mouse, wheel, stop and context loss passed');
} finally { await browser.close(); }
