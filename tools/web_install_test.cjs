const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const path = require('node:path');
const docs = path.resolve(__dirname, '../docs');
const { createHash } = require('node:crypto');
const { chromium } = require('playwright');
const base = 'https://example.test/lego-betlem/';
const originalVendor = 'vendor/esptool-js-0.7.1/bundle.mjs';
function image(project = 'lego_betlem', simulation = false) {
  const b = Buffer.alloc(512);
  b[0] = 0xe9;
  b[12] = 9;
  b[23] = 1;
  b.writeUInt32LE(0xabcd5432, 32);
  b.write(project, 80);
  if (simulation) b.write('wokwi-test-only', 180);
  return Buffer.concat([b, createHash('sha256').update(b).digest()]);
}
(async () => {
  const browser = await chromium.launch({ channel: 'chrome', headless: true });
  try {
    const page = await browser.newPage({ viewport: { width: 390, height: 900 } });
    const errors = [];
    page.on('pageerror', (e) => errors.push(e.message));
    await page.addInitScript(() => {
      window.calls = [];
      const port = {
        async open() {
          window.calls.push(['monitor']);
          this.readable = new ReadableStream({
            start(c) {
              c.enqueue(new TextEncoder().encode('Web server ready'));
            },
          });
        },
        async close() {
          window.calls.push(['close']);
        },
      };
      Object.defineProperty(navigator, 'serial', { value: { requestPort: async () => port } });
    });
    let fakeDriver = false;
    await page.route(base + '**', async (r) => {
      const name = new URL(r.request().url()).pathname.slice('/lego-betlem/'.length);
      let body = await fs.readFile(path.join(docs, name));
      if (name === originalVendor && fakeDriver)
        body = `
        export class Transport {async disconnect(){window.calls.push(['disconnect']);}}
        export class ESPLoader {
          chip={CHIP_NAME:'ESP32-S3'};IS_STUB=true;
          async main(){window.calls.push(['main']);}
          async detectFlashSize(){return '8MB';}
          async flashMd5sum(address,length){window.calls.push(['partition',address,length]);return window.badPartition?'wrong':'0df2c2c6687bac883c725683085a576b';}
          async writeFlash(options){const item=options.fileArray[0];window.calls.push(['write',item.address,options.eraseAll,options.calculateMD5Hash(item.data)]);options.reportProgress(0,1,1);}
          async after(mode){window.calls.push(['reset',mode]);}
        }`;
      const ct = name.endsWith('.html')
        ? 'text/html; charset=utf-8'
        : name.endsWith('.css')
          ? 'text/css'
          : 'text/javascript';
      await r.fulfill({ body, contentType: ct });
    });
    await page.goto(base + 'install.html');
    assert(
      await page.evaluate(
        async (url) => typeof (await import(url)).ESPLoader === 'function',
        base + originalVendor,
      ),
    );
    assert.equal(await page.evaluate(() => window.md5('abc')), '900150983cd24fb0d6963f7d28e17f72');
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    fakeDriver = true;
    await page.reload();
    const choose = (buffer) =>
      page
        .locator('#firmware')
        .setInputFiles({ name: 'update.bin', mimeType: 'application/octet-stream', buffer });
    const apply = () => page.locator('#flash').click();
    const expect = async (pattern) => {
      await page.locator('#status').filter({ hasText: pattern }).waitFor();
      await page.waitForFunction(() => !document.getElementById('flash').disabled);
    };
    await choose(image('other'));
    await apply();
    await expect(/samostatný soubor/);
    await choose(image('lego_betlem', true));
    await apply();
    await expect(/simulační firmware/);
    const broken = image();
    broken[100] ^= 1;
    await choose(broken);
    await apply();
    await expect(/kontrolní součet|samostatný soubor/);
    await page.evaluate(() => (window.badPartition = true));
    const valid = image();
    await choose(valid);
    await apply();
    await expect(/Rozložení flash/);
    assert(!(await page.evaluate(() => window.calls.some((c) => c[0] === 'write'))));
    await page.evaluate(() => (window.badPartition = false));
    await apply();
    await expect(/zapsán a zařízení restartováno/);
    const calls = await page.evaluate(() => window.calls);
    assert(calls.some((c) => c[0] === 'partition' && c[1] === 0x8000 && c[2] === 0xc00));
    assert(
      calls.some(
        (c) =>
          c[0] === 'write' &&
          c[1] === 0x10000 &&
          c[2] === false &&
          c[3] === createHash('md5').update(valid).digest('hex'),
      ),
    );
    assert(calls.some((c) => c[0] === 'reset' && c[1] === 'hard_reset'));
    await page.locator('#monitor').click();
    await page.locator('#log').filter({ hasText: 'Web server ready' }).waitFor();
    await page.locator('#stop').click();
    await page.waitForFunction(() => !document.getElementById('monitor').disabled);
    const remote = 'https://dev.kubaandrysek.cz/betlem.bin';
    const remotePage = base + 'install.html?binary=dev.kubaandrysek.cz/betlem.bin';
    let remoteStatus = 404;
    let allowCors = true;
    await page.route(remote, async (route) => {
      await route.fulfill({
        status: remoteStatus,
        headers: {
          'Access-Control-Allow-Origin': allowCors ? 'https://example.test' : 'https://other.example',
        },
        contentType: 'application/octet-stream',
        body: valid,
      });
    });
    await page.goto(remotePage);
    assert.equal(await page.locator('#download').getAttribute('href'), remote);
    const check = () => page.locator('#check').click();
    await check();
    await expect(/HTTP 404/);
    await apply();
    await expect(/HTTP 404/);
    assert(!(await page.evaluate(() => window.calls.some((c) => c[0] === 'write'))));
    remoteStatus = 200;
    allowCors = false;
    await check();
    await expect(/Firmware nelze stáhnout/);
    allowCors = true;
    await check();
    await expect(/Soubor Betléma pro ESP32/);
    const digest = createHash('sha256').update(valid).digest('hex');
    await page.locator('#log').filter({ hasText: digest }).waitFor();
    assert.deepEqual(await page.evaluate(() => window.calls), []);
    await apply();
    await expect(/zapsán a zařízení restartováno/);
    assert(await page.evaluate(() => window.calls.some((c) => c[0] === 'write' && c[1] === 0x10000)));
    await page.goto(base + 'install.html?binary=https://other.example/betlem.bin');
    await page
      .locator('#status')
      .filter({ hasText: /Odkaz musí vést/ })
      .waitFor();
    assert(await page.locator('#flash').isDisabled());
    assert.deepEqual(errors, []);
    console.log(
      'PASS: local dependencies, mobile layout, image validation, partition guard, app-only write/reset, console and disconnect',
    );
  } finally {
    await browser.close();
  }
})().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
