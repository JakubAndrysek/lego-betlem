#!/usr/bin/env node
// Isolated browser regression: public fixtures only; no hardware or private configuration.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch({ channel: 'chrome', headless: true });
  const page = await browser.newPage({ viewport: { width: 1100, height: 850 } });
  const errors = [],
    writes = [],
    previews = [],
    otherWrites = [];
  page.on('pageerror', (e) => errors.push(e.message));
  const pins = [4, 5, 6, 7, 8, 9, 10, 11, 1, 2, 12, 15, 16, 17, 18, 21, 38, 47];
  let lights = {
    version: 1,
    enabled: true,
    start_minute: 960,
    end_minute: 0,
    allowed_pins: pins,
    channels: pins.map((pin, id) => ({
      id,
      pin,
      name: 'Svetlo ' + (id + 1),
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
  const config = {
    version: 2,
    operating_start_minute: 960,
    operating_end_minute: 0,
    manual_duration_s: 120,
    donation_duration_s: 120,
    max_run_s: 900,
    demo_enabled: false,
    demo_minute: 15,
    demo_duration_s: 20,
  };
  const settings = {
    wifi_ssid: 'Public network',
    wifi_open: false,
    wifi_password_set: true,
    bank_mode: 'disabled',
    mock_url: '',
    bank_token_set: false,
    production_armed: false,
    wifi_connected: true,
  };
  let preview = -2;
  await page.route('http://device.test/**', async (route) => {
    const req = route.request(),
      p = new URL(req.url()).pathname,
      method = req.method();
    if (p === '/')
      return route.fulfill({
        contentType: 'text/html',
        body: fs.readFileSync(path.join(__dirname, '../firmware/main/web/index.html'), 'utf8'),
      });
    if (method !== 'GET') {
      assert.equal(req.headers()['x-csrf-token'], 'public-test');
      const body = req.postDataJSON();
      if (p === '/api/lights' && method === 'PUT') {
        writes.push(body);
        lights = { ...body, allowed_pins: pins };
        return route.fulfill({ json: lights });
      }
      if (p === '/api/lights/preview') {
        previews.push({ body, config: structuredClone(lights) });
        preview = body.channel_id;
        return route.fulfill({ json: { ok: true } });
      }
      if (p === '/api/lights/preview/stop') {
        preview = -2;
        return route.fulfill({ json: { ok: true } });
      }
      otherWrites.push({ p, body });
      return route.fulfill({ json: { ok: true } });
    }
    const status = {
      running: false,
      remaining_s: 0,
      next_demo_s: -1,
      bank_state: 'disabled',
      last_poll_age_s: -1,
      time_valid: true,
      local_time: '11.11.2026 16:30:00',
      last_time_sync_age_s: 1,
      wifi_connected: true,
      lighting: {
        enabled: true,
        clock_valid: true,
        schedule_active: true,
        preview_remaining_s: preview === -2 ? 0 : 10,
        preview_channel: preview,
        channels: pins.map((pin, id) => ({ id, pin, brightness: id === 0 ? 42 : 0 })),
      },
    };
    const values = {
      '/api/auth': { authenticated: true, csrf: 'public-test' },
      '/api/config': config,
      '/api/settings': settings,
      '/api/lights': lights,
      '/api/status': status,
    };
    assert(p in values, 'Unexpected GET ' + p);
    return route.fulfill({ json: values[p] });
  });
  try {
    await page.goto('http://device.test/');
    await page.locator('#app').waitFor({ state: 'visible' });
    assert.equal(await page.locator('.light-channel').count(), 18);
    assert.equal(await page.locator('.light-channel[open]').count(), 0);
    await page.locator('#preview-lights').click();
    assert.equal(previews.at(-1).body.channel_id, -1);
    await page.locator('#light-0 summary').first().click();
    await page.locator('#light-0-preview').click();
    assert.equal(previews.at(-1).body.channel_id, 0, 'Disabled channel can be previewed');
    await page.locator('#wifi-ssid').fill('Network draft');
    await page.locator('#light-0-name').fill('Hvězda');
    assert.equal(await page.locator('#preview-lights').isDisabled(), true);
    assert.equal(await page.locator('#light-0-preview').isDisabled(), true);
    await page.locator('#light-0-pin').selectOption('5');
    assert.equal(await page.locator('#light-1-pin').inputValue(), '4');
    await page.locator('#light-0-effect').selectOption('blink');
    assert.equal(await page.locator('#light-0-on_ms').isVisible(), true);
    assert.equal(await page.locator('#light-0-period_ms').isVisible(), false);
    await page.locator('#light-0-effect').selectOption('breathe');
    assert.equal(await page.locator('#light-0-period_ms').isVisible(), true);
    assert.equal(await page.locator('#light-0-min_brightness').isVisible(), true);
    await page.locator('#light-0-effect').selectOption('candle');
    assert.equal(await page.locator('#light-0-min_brightness').isVisible(), true);
    await page.locator('#light-0-enabled').check();
    await page.locator('#save-lights').click();
    await page.locator('#lights-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(writes.length, 1);
    assert.equal(writes[0].channels.length, 18);
    assert.equal(new Set(writes[0].channels.map((c) => c.pin)).size, 18);
    assert.equal(writes[0].channels[0].name, 'Hvězda');
    assert.equal(writes[0].end_minute, 0);
    assert.equal(await page.locator('#wifi-ssid').inputValue(), 'Network draft');
    await page.locator('#preview-lights').click();
    assert.deepEqual(previews.at(-1).body, { channel_id: -1, duration_s: 10 });
    assert.equal(previews.at(-1).config.channels[0].name, 'Hvězda');
    await page.locator('#stop-lights-preview').click();
    // All config fields, including inactive effect fields, must satisfy the API contract.
    const savedCount = writes.length;
    await page.locator('#light-0-effect').selectOption('breathe');
    await page.locator('#light-0-period_ms').fill('100');
    await page.locator('#light-0-effect').selectOption('steady');
    await page.locator('#save-lights').click();
    assert.equal(writes.length, savedCount, 'Hidden effect parameters must still be validated');
    await page.locator('#light-0-effect').selectOption('breathe');
    await page.locator('#light-0-period_ms').fill('2000');
    await page.locator('#light-0-name').fill('ě'.repeat(20));
    await page.locator('#save-lights').click();
    assert.equal(writes.length, savedCount, 'Name is limited by UTF-8 bytes');
    await page.locator('#light-0-name').fill('Hvězda');
    await page.locator('#lights-end').fill('16:00');
    await page.locator('#save-lights').click();
    assert.equal(writes.length, savedCount, 'Equal schedule times rejected');
    await page.locator('#lights-end').fill('00:00');
    await page.locator('#light-0-name').fill('Unfinished light');
    await page.locator('#save-wifi').click();
    await page.locator('#wifi-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(await page.locator('#light-0-name').inputValue(), 'Unfinished light');
    await page.evaluate(() =>
      lightingStatus({
        clock_valid: false,
        schedule_active: false,
        preview_remaining_s: 0,
        preview_channel: -2,
        channels: [{ id: 0, pin: 5, brightness: 42 }],
      }),
    );
    assert.match(await page.locator('#lights-status').textContent(), /čas/i);
    assert.match(await page.locator('#light-0-output').textContent(), /42/);
    assert.equal(await page.locator('#light-0-name').inputValue(), 'Unfinished light');
    await page.setViewportSize({ width: 390, height: 844 });
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
    await page.locator('#light-0-effect').selectOption('blink');
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
    await page.locator('#light-0-effect').selectOption('steady');
    await page.locator('#light-0-brightness').fill('5');
    await page.locator('#save-lights').click();
    await page.locator('#lights-notice').filter({ hasText: 'Uloženo' }).waitFor();
    assert.equal(writes.at(-1).channels[0].brightness, 5);
    assert.equal(
      writes.at(-1).channels[0].min_brightness,
      5,
      'Hidden minimum must not block low steady brightness',
    );
    assert(!otherWrites.some((w) => ['/api/run', '/api/stop', '/api/resume'].includes(w.p)));
    assert.deepEqual(errors, []);
    console.log(
      'PASS: 18 lighting channels, saved preview/dirty gate, pin swaps, conditional effects, isolated drafts, live output, mobile layout',
    );
  } finally {
    await browser.close();
  }
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
});
