// SPDX-License-Identifier: GPL-3.0-or-later
// Optional real-browser smoke check. Requires Playwright; no physical serial port.
const {chromium} = require('playwright');
const {spawn} = require('node:child_process');
const fs = require('node:fs/promises');
const path = require('node:path');
const assert = require('node:assert/strict');
const root = path.resolve(__dirname, '..');

(async () => {
  const output = path.join(root, 'build/bus-debugger');
  await fs.mkdir(output, {recursive: true});
  const server = spawn(process.env.OPENASC_TEST_PYTHON || 'python3',
    ['tools/bus_debugger.py', '--demo', '--http-port', '0'], {cwd: root, windowsHide: true});
  let browser;
  try {
    const url = await new Promise((resolve, reject) => {
      let text = '';
      const timer = setTimeout(() => reject(new Error('Demo server startup timed out')), 15000);
      server.once('error', error => { clearTimeout(timer); reject(error); });
      server.once('exit', code => { clearTimeout(timer); reject(new Error(`Demo server exited: ${code}`)); });
      server.stdout.on('data', data => {
        text += data;
        const match = text.match(/http:\/\/127\.0\.0\.1:\d+/);
        if (match) { clearTimeout(timer); resolve(match[0]); }
      });
      server.stderr.on('data', data => process.stderr.write(data));
    });
    browser = await chromium.launch({headless: true, ...(process.env.PLAYWRIGHT_CHANNEL ? {channel: process.env.PLAYWRIGHT_CHANNEL} : {})});
    const page = await browser.newPage({viewport: {width: 1600, height: 1000}, acceptDownloads: true});
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    await page.goto(url);
    await page.waitForFunction(() => Number(document.querySelector('#corrupt').textContent) > 0);
    await page.locator('[name=status]').selectOption('corrupt');
    await page.waitForFunction(() => {
      const rows = [...document.querySelectorAll('#records tr')];
      return rows.length && rows.every(row => row.querySelector('.status-pill.corrupt'));
    });
    await page.locator('#records tr').first().click();
    assert.match(await page.locator('#packet').textContent(), /Checksum mismatch/);
    const downloadPromise = page.waitForEvent('download');
    await page.locator('#export').click();
    const download = await downloadPromise;
    const exported = (await fs.readFile(await download.path(), 'utf8')).trim().split('\n').map(JSON.parse);
    assert(exported.length > 0 && exported.every(record => record.status === 'corrupt'));
    await page.locator('#reset').click();
    await page.locator('[name=address]').fill('3');
    await page.locator('[name=exclude]').fill('5');
    await page.waitForFunction(() => {
      const routes = [...document.querySelectorAll('#records .route')].map(e => e.textContent);
      return routes.length && routes.every(route => /(^3 →|→ 3$)/.test(route) && !/(^5 →|→ 5$)/.test(route));
    });
    await page.locator('[name=address]').fill('999');
    await page.locator('#error:not([hidden])').waitFor();
    assert.match(await page.locator('#error').textContent(), /between 0 and 255/);
    await page.locator('#reset').click();
    await page.locator('#error').waitFor({state: 'hidden'});
    await page.waitForFunction(() => document.querySelectorAll('#records tr').length > 5);
    await page.locator('#pause').click();
    const count = await page.locator('#records tr').count();
    const captured = Number((await page.locator('#total').textContent()).replaceAll(',', ''));
    await page.waitForFunction(value => Number(document.querySelector('#total').textContent.replaceAll(',', '')) > value, captured);
    assert.equal(await page.locator('#records tr').count(), count);
    await page.locator('#pause').click();
    await page.locator('#reference').click();
    assert.equal(await page.locator('#reference-rows tr').count(), 59);
    await page.locator('#close-reference').click();
    await page.locator('#records tr').filter({has: page.locator('.status-pill.corrupt')}).first().click();
    await page.screenshot({path: path.join(output, 'preview.png'), fullPage: true});
    await page.setViewportSize({width: 390, height: 844});
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await page.screenshot({path: path.join(output, 'preview-mobile.png'), fullPage: true});

    // Controlled receive rates exercise the display without serial hardware.
    let usage = {state:'active', mode:'demo', observed_seconds:2,
      current_percent:50, current_bytes_per_second:2880, average_percent:25,
      peak_percent:50, session_peak_percent:75,
      history:[{bytes:0,percent:0},{bytes:2880,percent:50}], window_bytes:2880,
      sources:[
        {address:7,name:'North <radio>',bytes:1728,traffic_share_percent:60,current_bytes_per_second:1728,average_bytes_per_second:864,peak_bytes_per_second:1728,average_percent:15},
        {address:3,name:'Main box',bytes:864,traffic_share_percent:30,current_bytes_per_second:864,average_bytes_per_second:432,peak_bytes_per_second:864,average_percent:7.5},
        {address:null,name:'Unattributed',bytes:288,traffic_share_percent:10,current_bytes_per_second:288,average_bytes_per_second:144,peak_bytes_per_second:288,average_percent:2.5}
      ]};
    await page.route('**/api/status', async route => {
      const response = await route.fetch();
      const status = await response.json();
      await route.fulfill({response, json:{...status, utilization:usage}});
    });
    await page.waitForFunction(() => document.querySelector('.usage-current').textContent === '50.0%');
    assert.equal(await page.locator('.usage-average').textContent(), '25.0%');
    assert.equal(await page.locator('.usage-peak').textContent(), '50.0%');
    assert.match(await page.locator('.usage-session').textContent(), /75.0%/);
    assert.equal(await page.locator('.usage-senders-table tbody tr').count(), 3);
    assert.equal(await page.locator('.usage-senders-table tbody tr').first().getAttribute('data-address'), '7');
    assert.match(await page.locator('.usage-senders-table [data-address="7"] .usage-source').textContent(), /North <radio>/);
    assert.equal(await page.locator('.usage-source radio').count(), 0);
    assert.equal(await page.locator('.usage-senders-table [data-address="7"] .usage-source-average').textContent(), '864');
    assert.equal(await page.locator('.usage-senders-table [data-address="7"] .usage-source-load').textContent(), '15.00%');
    assert.match(await page.locator('.usage-senders-table [data-address="unattributed"]').textContent(), /Unattributed.*10.0%/s);
    await page.locator('#reset').click();
    await page.locator('[name=source]').fill('255');
    await page.waitForFunction(() => document.querySelectorAll('#records tr').length === 0);
    assert.equal(await page.locator('.usage-current').textContent(), '50.0%');
    assert.equal(await page.locator('.usage-senders-table tbody tr').count(), 3);
    usage = {...usage, current_percent:200, current_bytes_per_second:11520,
      peak_percent:200, average_percent:100, session_peak_percent:200,
      history:[{bytes:0,percent:0},{bytes:11520,percent:200}]};
    await page.waitForFunction(() => document.querySelector('.usage-current').textContent === '200.0%');
    assert.equal(await page.locator('.usage-warning').isVisible(), true);
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await page.unroute('**/api/status');
    await page.locator('.usage-senders-table a[href="/?source=7"]').click();
    assert.equal(await page.locator('[name=source]').inputValue(), '7');

    await page.waitForFunction(() => document.querySelector('.usage-current').textContent.includes('%'));
    assert.match(await page.locator('.usage-state').textContent(), /DEMO ESTIMATE/);
    assert(await page.locator('.usage-bar').count() > 0);
    assert(await page.locator('.usage-bar').count() <= 60);
    const senderLink = page.locator('.usage-senders-table a[href="/?source=8"]');
    await senderLink.focus();
    const senderRange = await page.locator('.usage-senders-heading>span').textContent();
    await page.waitForFunction(previous => document.querySelector('.usage-senders-heading>span').textContent !== previous, senderRange);
    assert(await senderLink.evaluate(link => link === document.activeElement));
    await page.route('**/api/status', route => route.abort());
    await page.waitForFunction(() => document.querySelector('.usage-state').textContent === 'CONNECTION LOST');
    assert.equal(await page.locator('.usage-current').textContent(), '—');
    assert.equal(await page.locator('.usage-source-current').first().textContent(), '—');
    await page.unroute('**/api/status');
    await page.waitForFunction(() => document.querySelector('.usage-state').textContent === 'DEMO ESTIMATE');

    await page.setViewportSize({width: 1600, height: 1100});
    await page.goto(url + '/station');
    await page.waitForFunction(() => document.querySelector('#rotator-9-0 .heading')?.textContent.includes('287°'));
    assert.equal(await page.locator('.radio-card').count(), 4);
    assert.equal(await page.locator('.rotator-card').count(), 5);
    assert.match(await page.locator('#notice').textContent(), /DEMO.*Synthetic/);
    assert.match(await page.locator('[data-radio="4"] .paths').textContent(), /Tower stack.*South Yagi/s);
    assert.match(await page.locator('[data-radio="3"] .radio-bottom').textContent(), /1[,\s]000 W/);
    assert.match(await page.locator('#rotator-11-1').textContent(), /NOT SEEN/);
    assert.equal(await page.locator('.compass[role=img]').count(), 5);
    assert.equal(await page.locator('#bus-utilization, .usage-senders-table').count(), 0);
    await page.locator('#rotator-8-0 summary').click();
    await page.waitForFunction(() => document.querySelector('#rotator-8-0 details[open]'));
    await page.screenshot({path: path.join(output, 'station-preview.png'), fullPage: true});
    await page.setViewportSize({width: 390, height: 844});
    assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await page.screenshot({path: path.join(output, 'station-mobile.png'), fullPage: true});

    await page.route('**/api/station', route => route.abort());
    await page.waitForFunction(() => document.querySelector('#connection-state').textContent === 'UNAVAILABLE');
    assert.match(await page.locator('[data-radio="3"] .badge').textContent(), /STALE/);
    assert.match(await page.locator('#notice').textContent(), /last known/);
    await page.unroute('**/api/station');
    await page.waitForFunction(() => document.querySelector('#connection-state').textContent === 'DEMO');
    await page.locator('#rotator-8-0 .address').click();
    assert.equal(await page.locator('[name=source]').inputValue(), '8');
    await page.waitForFunction(() => {
      const routes = [...document.querySelectorAll('#records .route')].map(e => e.textContent);
      return routes.length && routes.every(route => route.startsWith('8 →'));
    });
    assert.match(await page.locator('#export').getAttribute('href'), /source=8/);
    assert.deepEqual(errors, []);
    console.log('Browser checks passed: inspector filters/export/pause, aggregate and per-sender usage, attribution labels, address links, keyboard focus, station telemetry, disconnect/recovery, desktop/mobile layout.');
  } finally {
    if (browser) await browser.close();
    server.kill();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
