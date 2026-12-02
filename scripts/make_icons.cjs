#!/usr/bin/env node
/*
 * make_icons.cjs — PNG-иконки PWA (M11.5) из web/icon.svg: web/icon-192.png и web/icon-512.png.
 * Запускать после правки icon.svg (PNG лежат в репозитории, сборке Playwright не нужен):
 *   NODE_PATH=$(npm root -g) node scripts/make_icons.cjs
 */
'use strict';
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

(async () => {
  const web = path.join(__dirname, '..', 'web');
  const svg = fs.readFileSync(path.join(web, 'icon.svg'), 'utf8');
  const browser = await chromium.launch();
  for (const n of [192, 512]) {
    const page = await browser.newPage({ viewport: { width: n, height: n }, deviceScaleFactor: 1 });
    await page.setContent(`<html><body style="margin:0;background:transparent">` +
      `<img src="data:image/svg+xml;base64,${Buffer.from(svg).toString('base64')}" width="${n}" height="${n}" style="display:block"></body></html>`);
    await page.waitForFunction(() => document.images[0].complete);
    const out = path.join(web, `icon-${n}.png`);
    await page.screenshot({ path: out, omitBackground: true });
    console.log(`${out}: ${fs.statSync(out).size} bytes`);
    await page.close();
  }
  await browser.close();
})().catch(e => { console.error(e); process.exit(1); });
