#!/usr/bin/env node
// Public, isolated browser fixtures; no device, bank requests or private settings.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch({ channel: 'chrome', headless: true });
  const page = await browser.newPage();
  const writes = [],
    errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  let config = {
    version: 2,
    manual_duration_s: 120,
    donation_duration_s: 180,
    max_run_s: 900,
    demo_enabled: false,
    demo_minute: 15,
    demo_duration_s: 120,
    operating_start_minute: 960,
    operating_end_minute: 0,
  };
  const pins = [4, 5, 6, 7, 8, 9, 10, 11, 1, 2, 12, 15, 16, 17, 18, 21, 38, 47];
  const lights = {
    version: 1,
    enabled: true,
    start_minute: 1020,
    end_minute: 60,
    allowed_pins: pins,
    channels: pins.map((pin, id) => ({
      id,
      pin,
      name: 'Světlo ' + id,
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
  const status = {
    running: false,
    remaining_s: 0,
    automation_paused: true,
    source: 'idle',
    preview_active: false,
    next_demo_s: -1,
    operating_active: false,
    time_valid: true,
    local_time: '03.12.2026 10:00:00',
    last_time_sync_age_s: 2,
    wifi_connected: true,
    ap_active: true,
    ap_remaining_s: 900,
    ap_client_connected: false,
    ip: '192.0.2.10',
    bank_state: 'disabled',
    last_poll_age_s: -1,
  };
  await page.route('http://device.test/**', async (route) => {
    const req = route.request(),
      p = new URL(req.url()).pathname;
    if (p === '/')
      return route.fulfill({
        contentType: 'text/html',
        body: fs.readFileSync(path.join(__dirname, '../firmware/main/web/index.html'), 'utf8'),
      });
    if (req.method() !== 'GET') {
      const body = req.postDataJSON();
      writes.push({ p, body });
      assert.equal(req.headers()['x-csrf-token'], 'test');
      if (p === '/api/config') config = body;
      return route.fulfill({ json: p === '/api/config' ? config : { ok: true } });
    }
    const values = {
      '/api/auth': { authenticated: true, csrf: 'test' },
      '/api/config': config,
      '/api/lights': lights,
      '/api/status': status,
      '/api/settings': {
        wifi_ssid: 'Public network',
        wifi_open: false,
        wifi_password_set: true,
        bank_mode: 'disabled',
        mock_url: '',
        wifi_connected: true,
        ...status,
      },
    };
    assert(p in values, 'Unexpected GET ' + p);
    return route.fulfill({ json: values[p] });
  });
  try {
    await page.goto('http://device.test/');
    await page.locator('#app').waitFor({ state: 'visible' });
    assert.equal(await page.locator('#operating-start').count(), 1, 'Power needs its own operating window');
    assert.equal(await page.locator('#operating-start').inputValue(), '16:00');
    assert.equal(await page.locator('#lights-start').inputValue(), '17:00');
    assert.equal(await page.locator('#wifi-address').getAttribute('target'), '_blank');
    assert.match(await page.locator('#wifi-address').getAttribute('rel'), /noopener/);
    assert.match(await page.locator('#network-detail').textContent(), /15 min/);
    await page.evaluate(() =>
      networkStatus({
        wifi_connected: true,
        ap_active: true,
        ap_client_connected: true,
        ap_remaining_s: 0,
        ip: '192.0.2.10',
      }),
    );
    assert.match(await page.locator('#network-detail').textContent(), /připojen.*klient/i);
    await page.evaluate(() =>
      networkStatus({
        wifi_connected: false,
        ap_active: true,
        ap_client_connected: false,
        ap_remaining_s: 0,
        ip: '',
      }),
    );
    assert.match(await page.locator('#network-detail').textContent(), /nepřipojené místní Wi-Fi/);
    assert.doesNotMatch(await page.locator('#network-detail').textContent(), /do vypnutí/);
    await page.locator('#manual_duration_s').fill('37');
    await page.locator('#preview-manual').click();
    await page.locator('#power-test-notice').filter({ hasText: '37 s' }).waitFor();
    assert.deepEqual(writes.at(-1), { p: '/api/preview', body: { duration_s: 37 } });
    await page.locator('#demo_duration_s').fill('42');
    await page.locator('#preview-hourly').click();
    await page.locator('#power-test-notice').filter({ hasText: '42 s' }).waitFor();
    await page.locator('#donation_duration_s').fill('53');
    await page.locator('#preview-donation').click();
    await page.locator('#power-test-notice').filter({ hasText: '53 s' }).waitFor();
    await page.locator('#preview-bank').click();
    await page.locator('#bank-test-notice').filter({ hasText: '53 s' }).waitFor();
    assert(
      writes.every((w) => w.p === '/api/preview'),
      'Draft tests must never save or change automation',
    );
    await page.locator('#manual_duration_s').fill('901');
    const before = writes.length;
    await page.locator('#preview-manual').click();
    assert.equal(writes.length, before, 'Preview must use saved safety maximum');
    await page.locator('#manual_duration_s').fill('37');
    await page.locator('#demo_minute').fill('23');
    await page.locator('#operating-start').fill('22:30');
    await page.locator('#operating-end').fill('03:15');
    await page.locator('#demo_enabled').check();
    await page.locator('#save-power').click();
    await page.locator('#power-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.deepEqual(writes.at(-1), {
      p: '/api/config',
      body: {
        version: 2,
        demo_enabled: true,
        demo_minute: 23,
        demo_duration_s: 42,
        manual_duration_s: 37,
        donation_duration_s: 53,
        max_run_s: 900,
        operating_start_minute: 1350,
        operating_end_minute: 195,
      },
    });
    assert.equal(await page.locator('#lights-start').inputValue(), '17:00');
    await page.locator('#operating-end').fill('22:30');
    await page.locator('#save-power').click();
    await page.locator('#power-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.match(await page.locator('#operating-preview').textContent(), /24 hodin/);
    const count = writes.length;
    await page.locator('#test-wifi').click();
    await page.locator('#wifi-notice').filter({ hasText: 'obnoven' }).waitFor();
    assert.equal(writes.length, count);
    assert.deepEqual(errors, []);
    console.log(
      'PASS: hourly payload, separate operating/LED windows, draft duration previews, saved safety maximum, 24-hour window, AP lifetime, real-IP new tab and read-only Wi-Fi test',
    );
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
