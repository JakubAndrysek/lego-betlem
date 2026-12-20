#!/usr/bin/env node
// Headless browser regression test. Uses only public fake settings; no device or .env.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');
const { execFileSync } = require('node:child_process');
const os = require('node:os');
const fixtureDirectory = fs.mkdtempSync(path.join(os.tmpdir(), 'betlem-csp-'));
let csp;
try {
  const output = path.join(fixtureDirectory, 'web_csp.h');
  execFileSync('python3', [
    path.join(__dirname, 'web_csp.py'),
    '--source',
    path.join(__dirname, '../firmware/main/web/index.html'),
    '--output',
    output,
  ]);
  csp = fs.readFileSync(output, 'utf8').match(/#define WEB_CSP "(.*)"/)[1];
} finally {
  fs.rmSync(fixtureDirectory, { recursive: true, force: true });
}

(async () => {
  const browser = await chromium.launch({ channel: 'chrome', headless: true });
  const page = await browser.newPage({ viewport: { width: 1100, height: 850 } });
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  let settings = {
    simulation_build: true,
    wifi_ssid: 'Public test Wi-Fi',
    wifi_open: false,
    wifi_password_set: true,
    ap_password_set: true,
    bank_mode: 'disabled',
    mock_url: '',
    bank_token_set: false,
    production_armed: false,
    wifi_connected: true,
    ap_active: false,
    ip: '192.0.2.10',
  };
  const config = {
    version: 2,
    operating_start_minute: 960,
    operating_end_minute: 0,
    demo_enabled: false,
    demo_minute: 15,
    demo_duration_s: 20,
    manual_duration_s: 120,
    donation_duration_s: 120,
    max_run_s: 900,
  };
  const lightPins = [4, 5, 6, 7, 8, 9, 10, 11, 1, 2, 12, 15, 16, 17, 18, 21, 38, 47];
  const lights = {
    version: 1,
    enabled: true,
    start_minute: 960,
    end_minute: 0,
    allowed_pins: lightPins,
    channels: lightPins.map((pin, id) => ({
      id,
      pin,
      name: 'Světlo ' + (id + 1),
      enabled: false,
      effect: 'steady',
      brightness: 70,
      min_brightness: 10,
      period_ms: 2000,
      on_ms: 500,
      off_ms: 500,
      delay_s: 0,
      early_off_s: 0,
      fade_in_s: 5,
      fade_out_s: 5,
    })),
  };
  const writes = [];
  let failNext = false;
  let settingsReads = 0;
  await page.route('https://device.test/**', async (route) => {
    const req = route.request();
    const url = new URL(req.url());
    if (url.pathname === '/')
      return route.fulfill({
        contentType: 'text/html',
        headers: { 'Content-Security-Policy': csp },
        body: fs.readFileSync(path.join(__dirname, '../firmware/main/web/index.html'), 'utf8'),
      });
    if (req.method() === 'PUT' && url.pathname === '/api/settings') {
      const data = req.postDataJSON();
      writes.push(data);
      if (failNext) {
        failNext = false;
        return route.fulfill({ status: 500, body: 'test write error' });
      }
      for (const key of ['wifi_ssid', 'wifi_open', 'bank_mode', 'mock_url', 'production_armed'])
        if (key in data) settings[key] = data[key];
      if (data.bank_token) settings.bank_token_set = true;
      if (data.clear_bank_token) settings.bank_token_set = false;
      return route.fulfill({ json: { ok: true, relogin_required: !!data.new_admin_password } });
    }
    // A successful write must not depend on an extra read succeeding.
    if (url.pathname === '/api/settings' && ++settingsReads > 1)
      return route.fulfill({ status: 503, body: 'Settings refresh unavailable' });
    const values = {
      '/api/auth': { authenticated: true, csrf: 'public-browser-test' },
      '/api/settings': settings,
      '/api/config': config,
      '/api/lights': lights,
      '/api/status': {
        running: false,
        remaining_s: 0,
        automation_paused: false,
        source: 'idle',
        next_demo_s: -1,
        dry_run: false,
        relay_active_level: 1,
        bank_state: 'disabled',
        bank_http_status: 0,
        last_poll_age_s: -1,
        donor: '',
        time_valid: true,
        local_time: '11.11.2026 16:30:00',
        daylight_saving: false,
        last_time_sync_age_s: 5,
        wifi_connected: settings.wifi_connected,
        ap_active: settings.ap_active,
        ip: settings.ip,
      },
    };
    return route.fulfill({ json: values[url.pathname] || { ok: true } });
  });
  try {
    await page.goto('https://device.test/');
    await page.locator('#app').waitFor({ state: 'visible' });
    assert.equal(await page.locator('#clock-time').textContent(), '11.11.2026 16:30:00');
    assert.match(await page.locator('#clock-zone').textContent(), /CET.*UTC\+1/);
    await page.evaluate(() => clockStatus({ time_valid: false, wifi_connected: false }));
    assert.match(await page.locator('#clock-time').textContent(), /není synchronizovaný/);
    await page.evaluate(() =>
      clockStatus({
        time_valid: true,
        local_time: '15.07.2026 14:00:00',
        daylight_saving: true,
        wifi_connected: false,
        last_time_sync_age_s: 300,
      }),
    );
    assert.match(await page.locator('#clock-zone').textContent(), /CEST.*UTC\+2/);
    assert.match(await page.locator('#clock-detail').textContent(), /Hodiny běží/);
    assert.equal(await page.locator('#wifi-form').count(), 1, 'Wi-Fi needs its own form');
    assert.equal(await page.locator('#bank-form').count(), 1, 'Bank needs its own form');
    assert.equal(await page.locator('#access-form').count(), 1, 'Admin password needs its own form');
    await page.locator('#wifi-ssid').fill('Unfinished network');
    await page.locator('#bank-mode').selectOption('mock');
    await page.locator('#mock-url').fill('http://192.0.2.1:8081/v1/rest/last/mock-token/transactions.json');
    await page.locator('#save-bank').click();
    await page.locator('#bank-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(writes.length, 1);
    assert.equal(writes[0].bank_mode, 'mock');
    assert(
      !('wifi_ssid' in writes[0]) && !('wifi_password' in writes[0]) && !('new_admin_password' in writes[0]),
    );
    assert.equal(
      await page.locator('#wifi-ssid').inputValue(),
      'Unfinished network',
      'Bank save must preserve Wi-Fi draft',
    );
    // Saving Wi-Fi must ignore incomplete and invalid bank draft fields.
    await page.locator('#bank-mode').selectOption('production');
    await page.locator('#bank-token').fill('Incomplete token draft');
    await page.locator('#save-wifi').click();
    await page.locator('#wifi-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(writes.length, 2);
    assert.equal(writes[1].wifi_ssid, 'Unfinished network');
    assert(
      !('bank_mode' in writes[1]) && !('bank_token' in writes[1]) && !('new_admin_password' in writes[1]),
    );
    assert.equal(await page.locator('#bank-token').inputValue(), 'Incomplete token draft');
    // Hidden mode fields cannot prevent saving disabled/mock mode or send draft secrets.
    await page.locator('#bank-mode').selectOption('disabled');
    await page.locator('#save-bank').click();
    await page.locator('#bank-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(writes.length, 3);
    assert.equal(writes[2].bank_mode, 'disabled');
    assert(!('bank_token' in writes[2]) && !('mock_url' in writes[2]));
    // Failed save keeps draft and allows retry.
    await page.locator('#wifi-ssid').fill('Retry network');
    failNext = true;
    await page.locator('#save-wifi').click();
    await page.locator('#wifi-notice').filter({ hasText: 'nepodařilo' }).waitFor();
    assert.equal(await page.locator('#wifi-ssid').inputValue(), 'Retry network');
    assert.equal(await page.locator('#save-wifi').isEnabled(), true);
    // New password requires confirmation before any API mutation.
    const count = writes.length;
    await page.locator('#new-admin-password').fill('PublicTestOnly123');
    await page.locator('#confirm-admin-password').fill('DifferentTest123');
    await page.locator('#save-access').click();
    assert.equal(writes.length, count);
    assert.equal(await page.locator('#confirm-admin-password').evaluate((el) => el.validity.valid), false);
    await page.setViewportSize({ width: 390, height: 844 });
    assert.equal(
      await page.evaluate(() => document.documentElement.scrollWidth <= window.innerWidth),
      true,
      'Mobile layout must not overflow',
    );
    await page.evaluate(() => window.scrollTo(0, 0));
    await page.screenshot({ path: '/private/tmp/betlem-settings-mobile.png', fullPage: true });
    await page.setViewportSize({ width: 1100, height: 850 });
    await page.screenshot({ path: '/private/tmp/betlem-settings-desktop.png', fullPage: true });
    await page.locator('#confirm-admin-password').fill('PublicTestOnly123');
    await page.locator('#save-access').click();
    await page.locator('#login-panel').waitFor({ state: 'visible' });
    assert.deepEqual(writes.at(-1), { new_admin_password: 'PublicTestOnly123' });
    assert.equal(await page.locator('#ap-url').textContent(), 'https://192.168.4.1');
    await page.evaluate(() => {
      const script = document.createElement('script');
      script.textContent = 'window.untrustedInlineExecuted=true';
      document.body.append(script);
    });
    assert.equal(
      await page.evaluate(() => window.untrustedInlineExecuted),
      undefined,
      'CSP must block an unhashed injected script',
    );
    assert.deepEqual(errors, []);
    console.log(
      'PASS: independent settings saves, draft preservation, mode fields, failed-save retry, password confirmation, mobile layout, HTTPS links and generated CSP',
    );
  } finally {
    await browser.close();
  }
})().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
