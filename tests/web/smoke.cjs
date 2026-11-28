#!/usr/bin/env node
/*
 * smoke.cjs — приёмочный тест web-сборки (M0) в настоящем браузере.
 *
 *   node tests/web/smoke.cjs <build-dir> [seconds=5] [screenshot.png]
 *
 * Поднимает статический HTTP-сервер для <build-dir>, открывает build_next.html в
 * Chromium (Playwright) и проверяет:
 *   - страница без ошибок JS и WebGL;
 *   - темп симуляции ровно 60 тиков/с (по логам движка и по Module._bn_debug_tick);
 *   - защита от «спирали смерти» не сработала (dropped == 0).
 * Нужен пакет playwright с установленным Chromium (npx playwright install chromium).
 */
'use strict';
const http = require('http');
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const dir = path.resolve(process.argv[2] || 'build/web-release');
const seconds = Number(process.argv[3] || 5);
const shot = process.argv[4];
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.map': 'application/json' };

function serve() {
  return new Promise(resolve => {
    const srv = http.createServer((req, res) => {
      const rel = decodeURIComponent(new URL(req.url, 'http://x').pathname).replace(/^\/+/, '');
      const file = path.join(dir, rel || 'build_next.html');
      if (!file.startsWith(dir) || !fs.existsSync(file)) { res.writeHead(404); res.end(); return; }
      res.writeHead(200, {
        'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream',
        // Заголовки для будущих сборок с потоками (spec v2 §5.4); M0 работает и без них
        'Cross-Origin-Opener-Policy': 'same-origin',
        'Cross-Origin-Embedder-Policy': 'require-corp'
      });
      fs.createReadStream(file).pipe(res);
    });
    srv.listen(0, '127.0.0.1', () => resolve(srv));
  });
}

(async () => {
  const srv = await serve();
  const url = `http://127.0.0.1:${srv.address().port}/build_next.html`;
  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const page = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const errors = [], logs = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { const t = m.text(); logs.push(t); if (m.type() === 'error') errors.push('console: ' + t); });

  await page.goto(url);
  await page.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 0, null, { timeout: 30000 });
  const t0 = await page.evaluate(() => ({ tick: Module._bn_debug_tick(), now: performance.now() }));
  await page.waitForTimeout(seconds * 1000);
  const t1 = await page.evaluate(() => ({ tick: Module._bn_debug_tick(), now: performance.now(),
                                           tps: Module._bn_debug_tps(), fps: Module._bn_debug_fps(),
                                           dropped: Module._bn_debug_dropped() }));
  if (shot) await page.screenshot({ path: shot });
  await browser.close();
  srv.close();

  const elapsed = (t1.now - t0.now) / 1000;
  const measured = (t1.tick - t0.tick) / elapsed;
  const engineTps = logs.filter(l => /^\[bn\] t=\d+s/.test(l)).map(l => Number(/tps=(\d+)/.exec(l)[1]));
  console.log(logs.filter(l => l.startsWith('[bn]')).join('\n'));
  console.log(`measured: ${(t1.tick - t0.tick)} ticks in ${elapsed.toFixed(3)} s = ${measured.toFixed(2)} tps; ` +
              `engine tps=${t1.tps} fps=${t1.fps} dropped=${t1.dropped}`);

  const fail = [];
  if (errors.length) fail.push('errors:\n  ' + errors.join('\n  '));
  if (Math.abs(measured - 60) > 0.5) fail.push(`measured tps ${measured.toFixed(2)} != 60`);
  if (engineTps.length < seconds - 1 || engineTps.some(v => v !== 60)) fail.push(`engine per-second tps not all 60: [${engineTps}]`);
  if (t1.dropped !== 0) fail.push(`dropped ticks: ${t1.dropped}`);
  if (fail.length) { console.error('SMOKE FAIL\n' + fail.join('\n')); process.exit(1); }
  console.log('SMOKE PASS');
})().catch(e => { console.error(e); process.exit(1); });
