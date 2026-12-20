#!/usr/bin/env node
// Real loopback HTTP -> HTTPS navigation. The disposable test certificate is
// trusted only by this test context; production must verify the device CA.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const http = require('node:http');
const https = require('node:https');
const { execFileSync } = require('node:child_process');
const { chromium } = require('playwright');
const listen = (server) => new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
const close = (server) =>
  new Promise((resolve) => {
    server.closeAllConnections();
    server.close(resolve);
  });
(async () => {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'betlem-redirect-'));
  let browser, plain, secure;
  try {
    const env = path.join(temp, '.env');
    fs.writeFileSync(env, 'BETLEM_TLS_HOSTS=127.0.0.1\n');
    execFileSync('python3', [
      path.join(__dirname, 'tls_material.py'),
      '--env',
      env,
      '--directory',
      temp,
      '--output',
      path.join(temp, 'tls_credentials.h'),
    ]);
    secure = https.createServer(
      {
        key: fs.readFileSync(path.join(temp, 'server-key.pem')),
        cert: fs.readFileSync(path.join(temp, 'server-cert.pem')),
      },
      (req, res) => {
        res.writeHead(200, { 'Content-Type': 'text/html' });
        res.end('<div id="power-settings">Power</div>');
      },
    );
    await listen(secure);
    const destination = 'https://127.0.0.1:' + secure.address().port;
    plain = http.createServer((req, res) => {
      assert(!req.url.includes('#'), 'Fragments must stay in the browser');
      res.writeHead(302, { Location: destination + req.url, 'Cache-Control': 'no-store' });
      res.end();
    });
    await listen(plain);
    browser = await chromium.launch({ channel: 'chrome', headless: true });
    const page = await browser.newPage({ ignoreHTTPSErrors: true });
    await page.goto('http://127.0.0.1:' + plain.address().port + '/?view=settings#power-settings');
    assert.equal(page.url(), destination + '/?view=settings#power-settings');
    assert.equal(await page.locator('#power-settings').textContent(), 'Power');
    console.log('PASS: real HTTP to HTTPS navigation preserves query and #power-settings');
  } finally {
    if (browser) await browser.close();
    if (plain) await close(plain);
    if (secure) await close(secure);
    fs.rmSync(temp, { recursive: true, force: true });
  }
})().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
