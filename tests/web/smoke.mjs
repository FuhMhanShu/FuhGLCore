import assert from 'node:assert/strict';
import { mkdir } from 'node:fs/promises';
import { chromium } from 'playwright';

const url = process.argv[2] ?? 'http://127.0.0.1:8000/web_triangle.html';
const artifactDirectory = process.argv[3] ?? 'build-web/artifacts';
await mkdir(artifactDirectory, { recursive: true });

const browser = await chromium.launch({
  headless: true,
  args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader']
});
try {
  const page = await browser.newPage({ viewport: { width: 900, height: 800 } });
  const errors = [];
  page.on('pageerror', error => errors.push(error.message));
  const wasmResponse = page.waitForResponse(response =>
    response.url().endsWith('/web_triangle.wasm') && response.ok());
  await page.goto(url);
  await wasmResponse;
  await page.waitForFunction(() => document.documentElement.dataset.result !== 'loading');
  assert.equal(await page.locator('html').getAttribute('data-result'), 'passed',
    await page.locator('#status').innerText());
  assert.deepEqual(errors, [], 'JavaScript runtime errors');
  const caps = JSON.parse(await page.locator('#capabilities').innerText());
  assert.ok(caps.maxDrawBuffers >= 4 && caps.maxColorAttachments >= 4);
  assert.ok(caps.maxTextureSize >= 2048);
  assert.equal(caps.compute, false);
  assert.equal(caps.shaderStorage, false);
  assert.equal(typeof caps.floatColorBuffer, 'boolean');
  await page.screenshot({ path: artifactDirectory + '/webgl2-triangle.png' });
  await page.close();

  // Simulate an unsupported device. The page must show an explicit error
  // instead of pretending success or falling back to an incompatible GL API.
  const unsupported = await browser.newPage();
  await unsupported.addInitScript(() => {
    const original = HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext = function(type, ...rest) {
      if (type === 'webgl2' || type === 'webgl' || type === 'experimental-webgl') return null;
      return original.call(this, type, ...rest);
    };
  });
  await unsupported.goto(url);
  await unsupported.waitForFunction(() => document.documentElement.dataset.result !== 'loading');
  assert.equal(await unsupported.locator('html').getAttribute('data-result'), 'unsupported',
    await unsupported.locator('#status').innerText());
  assert.match(await unsupported.locator('#status').innerText(), /WebGL 2 is unavailable/);
  console.log('Browser WebAssembly, GPU pixel checks, capabilities and unsupported-device path passed');
} finally {
  await browser.close();
}
