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
    assert.deepEqual(errors, []);
    console.log('Browser checks passed: filters, corrupt details, export, pause, command reference, desktop/mobile layout.');
  } finally {
    if (browser) await browser.close();
    server.kill();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
