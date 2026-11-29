#!/usr/bin/env node
/*
 * smoke.cjs — приёмочный тест web-сборки (M0–M5) в настоящем браузере.
 *
 *   node tests/web/smoke.cjs <build-dir> [seconds=5] [screenshot.png]
 *
 * Поднимает статический HTTP-сервер для <build-dir>, открывает build_next.html в
 * Chromium (Playwright) и проверяет:
 *   - (M2–M4) в 3D-виде клавиша W двигает игрока вперёд; печатается время 3D-кадра
 *     SW8 640×400 (bn_debug_render_us);
 *   - (M4) 10 минут игры двух ботов на карте traps дают ту же свёртку хэшей по тикам,
 *     что native (REPLAY_TRAPS_FNV = BN_REPLAY_TRAPS_FNV в tests/unit/test_replay.c);
 *   - (M5) бот проходит «вертикальный срез» до выхода живым, свёртка хэшей — та же, что
 *     native (SLICE_FNV = BN_SLICE_FNV в tests/unit/test_slice.c);
 *   - (M6) мод ?mod=strider: оболочка скачивает файлы мода, движок (тот же, без пересборки)
 *     загружает сценарий и тайлы, на карте мода — 3 шагохода; горячая перезагрузка (F5,
 *     ?dev=1) перечитывает сценарии, игра продолжается;
 *   - страница без ошибок JS и WebGL;
 *   - темп симуляции ровно 60 тиков/с: по логам движка (каждое секундное окно) и по
 *     приросту времени симуляции с дробной частью тика за время часов того же кадра.
 *     Счётчик тиков меняется только раз в кадр, поэтому при низком FPS (на CI-раннере с
 *     SwiftShader 20–30 fps) замер «тики / performance.now()» квантуется на ±1 кадр.
 *     Это ошибка замера, а не движка, поэтому основной критерий без квантования;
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

/* Эталон replay M4 — тот же, что BN_REPLAY_TRAPS_FNV в tests/unit/test_replay.c. */
const REPLAY_TRAPS_FNV = '0x553d8a1b24a4db70';
/* Эталон приёмки M5 — тот же, что BN_SLICE_FNV в tests/unit/test_slice.c. */
const SLICE_FNV = '0x7c515728a8aac23a';

(async () => {
  const srv = await serve();
  /* проверки движения и темпа — на testbed (взгляд на восток), игра по умолчанию — slice */
  const url = `http://127.0.0.1:${srv.address().port}/build_next.html?map=testbed`;
  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const page = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const errors = [], logs = [];
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));
  page.on('console', m => { const t = m.text(); logs.push(t); if (m.type() === 'error') errors.push('console: ' + t); });

  await page.goto(url);
  await page.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 0, null, { timeout: 30000 });
  const t0 = await page.evaluate(() => ({ tick: Module._bn_debug_tick(), now: performance.now(),
                                           sim: Module._bn_debug_sim_ticks(), clk: Module._bn_debug_clock_seconds() }));
  await page.waitForTimeout(seconds * 1000);
  const t1 = await page.evaluate(() => ({ tick: Module._bn_debug_tick(), now: performance.now(),
                                           sim: Module._bn_debug_sim_ticks(), clk: Module._bn_debug_clock_seconds(),
                                           tps: Module._bn_debug_tps(), fps: Module._bn_debug_fps(),
                                           dropped: Module._bn_debug_dropped() }));
  /* Ввод (M2): W полсекунды — свободная камера должна сдвинуться вперёд в 3D-виде. */
  const view = await page.evaluate(() => Module._bn_debug_view());
  const c0 = await page.evaluate(() => [Module._bn_debug_cam(0), Module._bn_debug_cam(1), Module._bn_debug_cam(2)]);
  await page.focus('#canvas');
  await page.keyboard.down('KeyW');
  await page.waitForTimeout(500);
  await page.keyboard.up('KeyW');
  await page.waitForTimeout(100);
  const c1 = await page.evaluate(() => [Module._bn_debug_cam(0), Module._bn_debug_cam(1), Module._bn_debug_cam(2)]);
  const renderUs = await page.evaluate(() => Module._bn_debug_render_us());
  /* Приёмка M4 в браузере: 10 минут игры двух ботов на карте traps (36 000 тиков) — та же
   * свёртка хэшей по тикам, что в native и под node (tests/unit/test_replay.c). Replay занимает
   * главный поток (в CI — до ~0,3 с), поэтому посекундные отчёты темпа берём только до него. */
  const logsBeforeReplay = logs.length;
  const replay = await page.evaluate(() => {
    const t0 = performance.now();
    Module._bn_debug_replay_run(36000);
    const hi = Module._bn_debug_replay_hi() >>> 0, lo = Module._bn_debug_replay_lo() >>> 0;
    return { hex: '0x' + hi.toString(16).padStart(8, '0') + lo.toString(16).padStart(8, '0'), ms: performance.now() - t0 };
  });
  /* Приёмка M5: бот проходит «вертикальный срез» (до 6 минут игры) */
  const slice = await page.evaluate(() => {
    const t0 = performance.now();
    Module._bn_debug_slice_run(21600);
    const hi = Module._bn_debug_slice_hi() >>> 0, lo = Module._bn_debug_slice_lo() >>> 0;
    return { hex: '0x' + hi.toString(16).padStart(8, '0') + lo.toString(16).padStart(8, '0'), ms: performance.now() - t0,
             done: Module._bn_debug_slice_done(), ticks: Module._bn_debug_slice_ticks() };
  });
  if (shot) await page.screenshot({ path: shot });
  /* Приёмка M6: мод — новый враг без пересборки движка */
  const modPage = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const modLogs = [];
  modPage.on('pageerror', e => errors.push('mod pageerror: ' + e.message));
  modPage.on('console', m => { const t = m.text(); modLogs.push(t); if (m.type() === 'error') errors.push('mod console: ' + t); });
  await modPage.goto(`http://127.0.0.1:${srv.address().port}/build_next.html?mod=strider&dev=1`);
  await modPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  /* горячая перезагрузка (F5 в режиме разработки): сценарии мода заново из виртуальной ФС */
  await modPage.evaluate(() => Module._bn_debug_reload());
  await modPage.waitForTimeout(300);
  await browser.close();
  srv.close();

  const elapsed = (t1.now - t0.now) / 1000;
  const measured = (t1.tick - t0.tick) / elapsed;              /* справочно: квантуется кадрами */
  const precise = (t1.sim - t0.sim) / (t1.clk - t0.clk);      /* без квантования */
  const engineTps = logs.slice(0, logsBeforeReplay).filter(l => /^\[bn\] t=\d+s/.test(l)).map(l => Number(/tps=(\d+)/.exec(l)[1]));
  console.log(logs.filter(l => l.startsWith('[bn]')).join('\n'));
  console.log(`measured: ${(t1.tick - t0.tick)} ticks in ${elapsed.toFixed(3)} s = ${measured.toFixed(2)} tps (frame-quantized); ` +
              `precise ${precise.toFixed(3)} tps; engine tps=${t1.tps} fps=${t1.fps} dropped=${t1.dropped}`);

  console.log(`view=${view} camera ${c0} -> ${c1}; 3D render ${(renderUs / 1000).toFixed(2)} ms/frame (640x400)`);
  console.log(`replay traps 36000 ticks x 2 bots: ${replay.hex} in ${replay.ms.toFixed(0)} ms (expected ${REPLAY_TRAPS_FNV})`);
  console.log(`slice walkthrough: done ${slice.done} in ${slice.ticks} ticks, ${slice.hex} in ${slice.ms.toFixed(0)} ms (expected ${SLICE_FNV})`);
  console.log(modLogs.filter(l => /^\[(bn|shell)\] (mod|enemies|F5)/.test(l)).join('\n'));
  const fail = [];
  if (!modLogs.some(l => l.includes('[bn] enemies: 15 total, trooper 7, drone 5, strider 3'))) fail.push('mod strider was not loaded in the browser');
  if (!modLogs.some(l => l.includes('[bn] F5: scripts reloaded (game continues)'))) fail.push('hot reload of mod scripts failed in the browser');
  if (slice.done !== 1) fail.push('slice walkthrough did not reach the exit');
  if (slice.hex !== SLICE_FNV) fail.push(`slice hash ${slice.hex} != ${SLICE_FNV} (native)`);
  if (replay.hex !== REPLAY_TRAPS_FNV) fail.push(`replay hash ${replay.hex} != ${REPLAY_TRAPS_FNV} (native)`);
  if (view === 0 && !(c1[0] > c0[0] + 100)) fail.push(`camera did not move forward on W: ${c0} -> ${c1}`);
  if (view === 0 && renderUs === 0) fail.push('3D render time not reported');
  if (errors.length) fail.push('errors:\n  ' + errors.join('\n  '));
  if (Math.abs(precise - 60) > 0.05) fail.push(`precise tps ${precise.toFixed(3)} != 60`);
  /* грубая независимая проверка по performance.now(): допуск — два кадра тиков на интервал */
  const quant = 2 * 60 / Math.max(t1.fps, 1) / elapsed;
  if (Math.abs(measured - 60) > 0.5 + quant) fail.push(`measured tps ${measured.toFixed(2)} != 60 (±${(0.5 + quant).toFixed(2)})`);
  if (engineTps.length < seconds - 1 || engineTps.some(v => v !== 60)) fail.push(`engine per-second tps not all 60: [${engineTps}]`);
  if (t1.dropped !== 0) fail.push(`dropped ticks: ${t1.dropped}`);
  if (fail.length) { console.error('SMOKE FAIL\n' + fail.join('\n')); process.exit(1); }
  console.log('SMOKE PASS');
})().catch(e => { console.error(e); process.exit(1); });
