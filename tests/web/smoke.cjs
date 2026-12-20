#!/usr/bin/env node
/*
 * smoke.cjs — приёмочный тест web-сборки (M0–M8) в настоящем браузере.
 *
 *   node tests/web/smoke.cjs <build-dir> [seconds=5] [screenshot.png]
 *
 * Поднимает статический HTTP-сервер для <build-dir>, открывает build_next.html в
 * Chromium (Playwright) и проверяет:
 *   - (M2–M4) в 3D-виде клавиша W двигает игрока вперёд; печатается время 3D-кадра
 *     SW8 (кадр 426×240 по умолчанию, ADR-0012; bn_debug_render_us);
 *   - (M4) 10 минут игры двух ботов на карте traps дают ту же свёртку хэшей по тикам,
 *     что native (REPLAY_TRAPS_FNV = BN_REPLAY_TRAPS_FNV в tests/unit/test_replay.c);
 *   - (M5) бот проходит «вертикальный срез» до выхода живым, свёртка хэшей — та же, что
 *     native (SLICE_FNV = BN_SLICE_FNV в tests/unit/test_slice.c);
 *   - (M6) мод ?mod=strider: оболочка скачивает файлы мода, движок (тот же, без пересборки)
 *     загружает сценарий и тайлы, на карте мода — 3 шагохода; горячая перезагрузка (F5,
 *     ?dev=1) перечитывает сценарии, игра продолжается;
 *   - (M14) «Мастерская» ?edit=tutorial: список уроков, урок 2, показ F3 с откатом, F2 — шаг «за вас» и следующий;
 *   - (M7) редактор ?edit=new&macro=slice.journal: «вертикальный срез» собирается в пустой
 *     карте журналом действий интерфейса (edmacro) — та же карта, что native
 *     (EDMACRO_WORLD_FNV = BN_EDMACRO_WORLD_FNV в tests/unit/test_edui.c), без отказов и
 *     ошибок проверки; бот её проходит; Ctrl+S сохраняет в IndexedDB, ?edit=1 загружает её
 *     обратно; Ctrl+E скачивает BNMAP; F9 — игра на этой карте;
 *   - (M8) экскурсия бота по карте порталов (здание с TROR, неевклидовы коридоры, вода) —
 *     та же свёртка, что native (TOUR_PORTALS_FNV = BN_TOUR_PORTALS_FNV в
 *     tests/unit/test_portal.c); в окне ?map=portals&walk=1&takeover=1 бот через будку попадает
 *     в зал L, нажатие W передаёт управление игроку (бот больше не ведёт);
 *   - (M11.1) быстрое сохранение: F6 в игре — сохранение в IndexedDB; страница открыта заново,
 *     F7 — загружено то же состояние (тик и хэш как при сохранении);
 *   - (M11.2) настройки: первый запуск пишет /save/settings.cfg в IndexedDB; F4 запоминает вид;
 *     в файле quick_save = K — страница заново: вид тот же, F6 не сохраняет, K сохраняет;
 *   - (M11.4) настройки меню: угол обзора 100, субтитры — в settings.cfg; VSync в браузере не меняется;
 *   - (M11.3) меню по Esc: игра стоит; настройки (разрешение) меняются; клавиша назначается («вперёд» = K,
 *     запись в settings.cfg); сохранение в ячейку 1 через меню; Esc — назад в игру, тики идут;
 *   - (M11.5) офлайн: первый визит — service worker кэширует страницу, build_next.js и .wasm;
 *     сервер выключен совсем — страница открывается снова и игра идёт; мод, загруженный при первом
 *     визите, тоже есть без сети;
 *   - (DEVLOG #048) из игры — в главное меню: движок останавливается, освобождает WebGL, звук и обработчики и
 *     зовёт Module.onStartMode('title') (#052); второй экземпляр (createBuildNext) в той же вкладке, без
 *     перезагрузки, запускает другую карту и идёт ровно 60 тиков/с, меню по Esc работает;
 *   - (DEVLOG #052) главное меню движка: страница без параметров — Games, Settings…; Games → «Play the level» —
 *     страница переходит на этот режим, уровень идёт; Esc → «Main menu» (первый пункт) — снова главное меню;
 *   - (M9) GPU-бэкенд «Millennium» (WebGL2) против SW8 на тестовых картах: PSNR не ниже
 *     GPU_PSNR_MIN = BN_GPU_PSNR_MIN в src/platform/main_loop.c; с M9.4 — и виды с зеркалами,
 *     порталами, «спиралью» (перекрывающиеся секторы), и маршрут бота через порталы (решает движок);
 *   - (DEVLOG #071) звук — AudioWorklet (не устаревший ScriptProcessorNode SDL3): контекст 44 100 Гц играет, процессор
 *     берёт отсчёты микшера в темпе звуковых часов; провалы выхода — справочно;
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
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.map': 'application/json',
                '.svg': 'image/svg+xml', '.png': 'image/png', '.webmanifest': 'application/manifest+json' };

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
const REPLAY_TRAPS_FNV = '0x2c34e4b34469eb4d';
/* Эталон приёмки M5 — тот же, что BN_SLICE_FNV в tests/unit/test_slice.c. */
const SLICE_FNV = '0xbb313e5e2685a461';
/* Эталон приёмки M7 — тот же, что BN_EDMACRO_WORLD_FNV в tests/unit/test_edui.c. */
const EDMACRO_WORLD_FNV = '0x1ab5614b1cd7180b';
/* Эталон приёмки M8 — тот же, что BN_TOUR_PORTALS_FNV в tests/unit/test_portal.c. */
const TOUR_PORTALS_FNV = '0x13a9f94332a3c90d';
/* M9.2: GPU «Millennium» против SW8 — порог проверяет сам движок (BN_GPU_PSNR_MIN, BN_GPU_SAME_MIN в
   main_loop.c); здесь — тот же порог PSNR для сообщения. */
const GPU_PSNR_MIN = 35;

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
  /* DEVLOG #071: звук после жеста (нажатие W) — 2 с: сыграно данных (done) и тишины (under) у процессора AudioWorklet */
  const audioNow = () => page.evaluate(() => {
    const A = Module.bnAudio;
    return A ? { done: A.done, under: A.under, now: performance.now(), state: A.state, ctx: A.ctx.state, rate: A.ctx.sampleRate } : null;
  });
  const au0 = await audioNow();
  await page.waitForTimeout(2000);
  const au1 = await audioNow();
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
  /* Приёмка M8: экскурсия бота по карте порталов — тот же хэш, что на native */
  const tour = await page.evaluate(() => {
    const t0 = performance.now();
    Module._bn_debug_portals_run(21600);
    const hi = Module._bn_debug_portals_hi() >>> 0, lo = Module._bn_debug_portals_lo() >>> 0;
    return { hex: '0x' + hi.toString(16).padStart(8, '0') + lo.toString(16).padStart(8, '0'), ms: performance.now() - t0,
             done: Module._bn_debug_portals_done(), ticks: Module._bn_debug_portals_ticks() };
  });
  /* Приёмка M9.2: GPU «Millennium» (WebGL2) против SW8 на тестовых картах по PSNR */
  const gpu = await page.evaluate(() => {
    const t0 = performance.now();
    const rc = Module._bn_debug_gpu_check();
    return { rc, psnr: Module._bn_debug_gpu_min_psnr() / 100, views: Module._bn_debug_gpu_views(), ms: performance.now() - t0 };
  });
  if (shot) await page.screenshot({ path: shot });
  /* M8 в окне: ?map=portals&walk=1&takeover=1 — бот входит в будку и оказывается в зале L
     (сектор 22/23); нажатие W — управление игроку: бот больше не ведёт, без клавиш игрок стоит */
  const ptPage = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const ptLogs = [];
  ptPage.on('pageerror', e => errors.push('portals pageerror: ' + e.message));
  ptPage.on('console', m => { ptLogs.push(m.text()); if (m.type() === 'error') errors.push('portals console: ' + m.text()); });
  await ptPage.goto(`http://127.0.0.1:${srv.address().port}/build_next.html?map=portals&walk=1&takeover=1`);
  await ptPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 240, null, { timeout: 30000 });
  const ptSector = await ptPage.evaluate(() => Module._bn_debug_cam(2));
  const posOf = () => ptPage.evaluate(() => [Module._bn_debug_cam(0), Module._bn_debug_cam(1), Module._bn_debug_tick()]);
  await ptPage.keyboard.down('w');
  await ptPage.waitForTimeout(400);
  await ptPage.keyboard.up('w');
  await ptPage.waitForTimeout(300);
  const take0 = await posOf();
  await ptPage.waitForTimeout(1000);
  const take1 = await posOf();
  const took = ptLogs.find(l => l.startsWith('[bn] takeover:')) || null;
  await ptPage.close();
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
  /* Ждать строку журнала (CI-раннер бывает медленным: фиксированные паузы давали ложные FAIL). */
  const waitLog = async (logs, test, ms = 10000) => {
    for (let t = 0; t < ms; t += 100) {
      const hit = logs.find(test);
      if (hit) return hit;
      await new Promise(r => setTimeout(r, 100));
    }
    return null;
  };
  /* M11.1: F6 — сохранение в IndexedDB, страница заново, F7 — то же состояние */
  const svCtx = await browser.newContext({ viewport: { width: 1024, height: 860 } });
  const svPage = await svCtx.newPage();
  const svLogs = [];
  svPage.on('pageerror', e => errors.push('save pageerror: ' + e.message));
  svPage.on('console', m => { svLogs.push(m.text()); if (m.type() === 'error') errors.push('save console: ' + m.text()); });
  const svUrl = `http://127.0.0.1:${srv.address().port}/build_next.html?map=slice`;
  await svPage.goto(svUrl);
  await svPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 90, null, { timeout: 30000 });
  await svPage.focus('#canvas');
  await svPage.keyboard.down('w');
  await svPage.waitForTimeout(500);
  await svPage.keyboard.up('w');
  const stored = svPage.evaluate(() => new Promise(r => { Module.onGameSaved = r; }));
  await svPage.keyboard.press('F6');
  const sv = { stored: await Promise.race([stored, new Promise(r => setTimeout(() => r('timeout'), 10000))]) };
  sv.save = svLogs.find(l => l.startsWith('[bn] save: tick')) || null;
  await svPage.goto(svUrl);
  await svPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  await svPage.focus('#canvas');
  await svPage.keyboard.press('F7');
  sv.load = await waitLog(svLogs, l => l.startsWith('[bn] load:'));
  sv.found = svLogs.some(l => l.startsWith('[shell] saved game in IndexedDB'));
  await svCtx.close();
  /* M11.2: настройки в IndexedDB, F4 запоминается, переназначенная клавиша сохраняет игру */
  const stCtx = await browser.newContext({ viewport: { width: 1024, height: 860 } });
  const stPage = await stCtx.newPage();
  const stLogs = [];
  stPage.on('pageerror', e => errors.push('settings pageerror: ' + e.message));
  stPage.on('console', m => { stLogs.push(m.text()); if (m.type() === 'error') errors.push('settings console: ' + m.text()); });
  await stPage.goto(svUrl);
  await stPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  const st = { first: stLogs.find(l => l.startsWith('[bn] settings: /save/settings.cfg not found')) || null };
  /* DEVLOG #068: в браузере по умолчанию — true color 1278×720 (версия настроек 3), но WebGL на процессоре (SwiftShader
     здесь) — классика: строка «drawn by the processor» и renderer = classic в файле */
  st.cfg0 = await stPage.evaluate(() => new TextDecoder().decode(Module.FS.readFile('/save/settings.cfg')));
  st.soft = stLogs.find(l => l.startsWith('[bn] settings: WebGL is drawn by the processor')) || null;
  st.device = stLogs.find(l => l.startsWith('[bn] WebGL device:')) || null;
  await stPage.focus('#canvas');
  const f4saved = stPage.evaluate(() => new Promise(r => { Module.onSettingsSaved = r; }));
  await stPage.keyboard.press('F4');
  st.f4 = await Promise.race([f4saved, new Promise(r => setTimeout(() => r('timeout'), 10000))]);
  st.renderer = stLogs.find(l => l.startsWith('[bn] renderer:')) || null;
  st.edited = await stPage.evaluate(() => new Promise(r => {
    const FS = Module.FS, t = new TextDecoder().decode(FS.readFile('/save/settings.cfg'));
    /* DEVLOG #069: и файл прошлой версии с субтитрами (3, subtitles = 1) — браузер выключит их один раз */
    FS.writeFile('/save/settings.cfg', t.replace(/^bind quick_save .*$/m, 'bind quick_save = K').replace(/^version = \d+/m, 'version = 3')
                                        .replace(/^subtitles = \d/m, 'subtitles = 1'));
    FS.syncfs(false, err => r(!err));
  }));
  await stPage.goto(svUrl);
  await stPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  st.loaded = stLogs.find(l => l.startsWith('[bn] settings: /save/settings.cfg, renderer')) || null;
  st.subsOff = stLogs.find(l => l.startsWith('[bn] settings: version 3 -> 4: subtitles for sounds are off')) || null;
  st.cfg1 = await stPage.evaluate(() => new TextDecoder().decode(Module.FS.readFile('/save/settings.cfg')));
  await stPage.focus('#canvas');
  const savesBefore = () => stLogs.filter(l => l.startsWith('[bn] save: tick')).length;
  await stPage.keyboard.press('F6');
  await stPage.waitForTimeout(1500);                       /* отказ виден только отсутствием строки */
  st.f6saves = savesBefore();
  await stPage.keyboard.press('k');
  await waitLog(stLogs, l => l.startsWith('[bn] save: tick'));
  st.ksaves = savesBefore();
  await stCtx.close();
  /* M11.3: меню по Esc — пауза, настройки, клавиша, ячейка сохранения, назад в игру */
  const mnCtx = await browser.newContext({ viewport: { width: 1024, height: 860 } });
  const mnPage = await mnCtx.newPage();
  const mnLogs = [];
  mnPage.on('pageerror', e => errors.push('menu pageerror: ' + e.message));
  mnPage.on('console', m => { mnLogs.push(m.text()); if (m.type() === 'error') errors.push('menu console: ' + m.text()); });
  await mnPage.goto(svUrl);
  await mnPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 60, null, { timeout: 30000 });
  await mnPage.focus('#canvas');
  const tick = () => mnPage.evaluate(() => Module._bn_debug_tick());
  const press = async (...keys) => { for (const k of keys) { await mnPage.keyboard.press(k); await mnPage.waitForTimeout(120); } };
  await press('Escape');
  const mn = { open: await mnPage.evaluate(() => Module._bn_web_menu_open()) };
  const p0 = await tick();
  await mnPage.waitForTimeout(600);
  mn.paused = (await tick()) === p0;
  await press('ArrowDown', 'ArrowDown', 'ArrowDown', 'Enter', 'ArrowRight');                     /* настройки: разрешение */
  await press('ArrowDown', 'Enter');                                       /* DEVLOG #051: «Limit FPS to 60» — и в браузере: выкл. */
  mn.fpsOff = !!(await waitLog(mnLogs, l => /\[bn\] fps limit: off/.test(l), 3000));
  await press('Enter');                                                                       /* … и снова вкл. */
  mn.fpsOn = !!(await waitLog(mnLogs, l => /\[bn\] fps limit: 60/.test(l), 3000));
  await press('ArrowDown', 'ArrowDown', 'ArrowDown', 'ArrowDown', 'ArrowRight', 'ArrowRight');  /* M11.4: обзор 100 */
  await press('ArrowDown', 'Enter', 'Escape');                                                /* субтитры */
  await press('ArrowDown', 'Enter', 'Enter', 'k', 'Escape');                                  /* клавиши: «вперёд» = K */
  /* settings.cfg — когда движок обработал последние нажатия (на медленном раннере кадр может прийти позже чтения) */
  for (let t = 0; t < 5000; t += 100) {
    mn.cfg = await mnPage.evaluate(() => new TextDecoder().decode(Module.FS.readFile('/save/settings.cfg')));
    if (/bind forward += K /.test(mn.cfg) && /fov = 100 /.test(mn.cfg) && /subtitles = 1 /.test(mn.cfg)) break;
    await mnPage.waitForTimeout(100);
  }
  await press('Home', 'ArrowDown', 'ArrowDown', 'Enter', 'Enter');               /* сохранить в ячейку 1 (#052: 1-й — Main menu) */
  mn.saved = await waitLog(mnLogs, l => /\[bn\] save: tick \d+ -> \/save\/slot1\.bnsave/.test(l));
  mn.closedAfterSave = !(await mnPage.evaluate(() => Module._bn_web_menu_open()));
  const r0 = await tick();
  await mnPage.waitForTimeout(1500);                       /* true color под SwiftShader — мало кадров */
  mn.resumed = (await tick()) > r0;
  mn.renderer = mnLogs.find(l => l.startsWith('[bn] renderer:')) || null;
  await mnCtx.close();
  /* Приёмка M7: «срез» собирается в редакторе в браузере по журналу действий */
  const edLogs = [];
  const edCtx = await browser.newContext({ viewport: { width: 1024, height: 860 }, acceptDownloads: true });
  const edPage = await edCtx.newPage();
  edPage.on('pageerror', e => errors.push('editor pageerror: ' + e.message));
  edPage.on('console', m => { const t = m.text(); edLogs.push(t); if (m.type() === 'error') errors.push('editor console: ' + t); });
  const edBase = `http://127.0.0.1:${srv.address().port}/build_next.html`;
  await edPage.goto(edBase + '?edit=new&macro=slice.journal');
  await edPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_edit_state && Module._bn_debug_edit_state() === 1, null, { timeout: 60000 });
  const editState = () => edPage.evaluate(() => {
    Module._bn_debug_edit_state();
    const hi = Module._bn_debug_edit_hash_hi() >>> 0, lo = Module._bn_debug_edit_hash_lo() >>> 0;
    return { hex: '0x' + hi.toString(16).padStart(8, '0') + lo.toString(16).padStart(8, '0'),
             bad: Module._bn_debug_edit_bad(), refusals: Module._bn_debug_edit_refusals() };
  });
  const ed = await editState();
  ed.walk = await edPage.evaluate(() => ({ done: Module._bn_debug_edit_walk(21600), ticks: Module._bn_debug_edit_walk_ticks() }));
  await edPage.focus('#canvas');
  const saved = edPage.evaluate(() => new Promise(r => { Module.onEditorSaved = r; }));
  await edPage.keyboard.press('Control+s');
  ed.saved = await Promise.race([saved, new Promise(r => setTimeout(() => r('timeout'), 10000))]);
  const download = edPage.waitForEvent('download', { timeout: 10000 }).catch(() => null);
  await edPage.keyboard.press('Control+e');
  const dl = await download;
  ed.download = dl ? dl.suggestedFilename() : null;
  await edPage.goto(edBase + '?edit=1');
  await edPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_edit_state && Module._bn_debug_edit_state() === 1, null, { timeout: 60000 });
  ed.reloaded = (await editState()).hex;
  await edPage.focus('#canvas');
  await edPage.keyboard.press('F9');
  await edPage.waitForTimeout(1000);
  ed.playTicks = await edPage.evaluate(() => Module._bn_debug_tick());

  /* DEVLOG #048: из игры — в главное меню страницы и в другой режим без перезагрузки */
  const mm = {};
  const mmPage = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const mmLogs = [];
  mmPage.on('pageerror', e => errors.push('main menu pageerror: ' + e.message));
  mmPage.on('console', m => { mmLogs.push(m.text()); if (m.type() === 'error') errors.push('main menu console: ' + m.text()); });
  await mmPage.goto(`http://127.0.0.1:${srv.address().port}/build_next.html?map=testbed`);
  await mmPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  mm.called = await mmPage.evaluate(() => new Promise(r => {
    Module.onStartMode = id => r(id === 'title');           /* DEVLOG #052: в главное меню движка */
    Module._bn_web_main_menu();
    setTimeout(() => r(false), 5000);
  }));
  mm.stopped = await waitLog(mmLogs, l => l.startsWith('[bn] main menu: engine stopped'), 5000);
  mm.frozen = await mmPage.evaluate(() => new Promise(r => { const t = Module._bn_debug_frames(); setTimeout(() => r(Module._bn_debug_frames() === t), 500); }));
  await mmPage.evaluate(() => {
    window.Module = { canvas: document.getElementById('canvas'), arguments: ['--testmap', 'portals', '--host-menu'],
                      print: t => console.log(t), printErr: t => console.error(t) };
    createBuildNext(window.Module);
  }).catch(e => errors.push('main menu: second instance: ' + e.message));
  await mmPage.waitForFunction(() => Module._bn_debug_tick && Module._bn_debug_tick() > 120, null, { timeout: 30000 }).catch(() => {});
  mm.second = await mmPage.evaluate(() => (Module._bn_debug_tick ? Module._bn_debug_tick() : 0));
  mm.secondTps = await mmPage.evaluate(() => (Module._bn_debug_tps ? Module._bn_debug_tps() : 0));
  mm.map = mmLogs.find(l => l.startsWith('[bn] map portals:')) || null;
  await mmPage.focus('#canvas');
  await mmPage.keyboard.press('Escape');
  await mmPage.waitForTimeout(300);
  mm.menuOpen = await mmPage.evaluate(() => Module._bn_web_menu_open());
  await mmPage.close();
  /* DEVLOG #052: главное меню движка — страница без параметров; Games → «Play the level»; Esc → «Main menu» */
  const ti = {};
  const tiPage = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const tiLogs = [];
  tiPage.on('pageerror', e => errors.push('title pageerror: ' + e.message));
  tiPage.on('console', m => { tiLogs.push(m.text()); if (m.type() === 'error') errors.push('title console: ' + m.text()); });
  await tiPage.goto(`http://127.0.0.1:${srv.address().port}/build_next.html`);
  ti.title = await waitLog(tiLogs, l => l.startsWith('[bn] menu: open (main menu)'), 30000);
  await tiPage.waitForFunction(() => Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 }).catch(() => {});
  ti.open = await tiPage.evaluate(() => Module._bn_web_menu_open());
  const tiT0 = await tiPage.evaluate(() => Module._bn_debug_tick());
  await tiPage.waitForTimeout(500);
  ti.orbits = (await tiPage.evaluate(() => Module._bn_debug_tick())) > tiT0;   /* за главным меню сцена идёт */
  if (shot) await tiPage.screenshot({ path: shot.replace(/\.png$/, '') + '-title.png' });
  await tiPage.focus('#canvas');
  const tiPress = async (...keys) => { for (const k of keys) { await tiPage.keyboard.press(k); await tiPage.waitForTimeout(250); } };
  await tiPress('Enter');                                                        /* Games */
  if (shot) await tiPage.screenshot({ path: shot.replace(/\.png$/, '') + '-games.png' });
  const nav = tiPage.waitForURL(/mode=strider/, { timeout: 15000 }).then(() => true, () => false);
  await tiPress('Enter');                                                        /* DEVLOG #066: PLAY THE LEVEL STRIDER */
  ti.nav = await nav;
  ti.url = tiPage.url();
  ti.map = await waitLog(tiLogs, l => l.startsWith('[bn] map strider_slice.bnmap:'), 30000);
  await tiPage.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 60, null, { timeout: 30000 }).catch(() => {});
  ti.plays = await tiPage.evaluate(() => (Module._bn_debug_tick ? Module._bn_debug_tick() : 0));
  await tiPage.focus('#canvas');
  await tiPress('Escape');
  ti.pause = await tiPage.evaluate(() => Module._bn_web_menu_open());
  const back = tiPage.waitForURL(u => !/mode=/.test(String(u)), { timeout: 15000 }).then(() => true, () => false);
  await tiPress('Home', 'Enter');                                                /* Main menu */
  ti.back = await back;
  const before = tiLogs.length;
  ti.title2 = await waitLog(tiLogs, (l, i) => l.startsWith('[bn] menu: open (main menu)') && i >= before, 30000);
  await tiPage.close();
  /* M14 (ADR-0022): «Мастерская» — список уроков, цифра и Enter — урок 2, F3 — показ и откат, F2 — следующий шаг */
  const tu = {};
  const tuPage = await browser.newPage({ viewport: { width: 1024, height: 860 } });
  const tuLogs = [];
  tuPage.on('pageerror', e => errors.push('tutorial pageerror: ' + e.message));
  tuPage.on('console', m => { tuLogs.push(m.text()); if (m.type() === 'error') errors.push('tutorial console: ' + m.text()); });
  await tuPage.goto(`http://127.0.0.1:${srv.address().port}/build_next.html?edit=tutorial`);
  tu.ready = await waitLog(tuLogs, l => /^\[bn\] tutorial: \d+ lessons/.test(l), 60000);
  await tuPage.focus('#canvas');
  await tuPage.keyboard.press('2');
  await tuPage.keyboard.press('Enter');
  tu.lesson = await waitLog(tuLogs, l => l.startsWith('[bn] tutorial: lesson 2 "'), 5000);
  await tuPage.keyboard.press('F3');
  tu.show = await waitLog(tuLogs, l => l.startsWith('[bn] tutorial: show lesson 2 step 1'), 5000);
  tu.back = await waitLog(tuLogs, l => l.startsWith('[bn] tutorial: show done, the map is back (0 undo steps)'), 30000);
  await tuPage.keyboard.press('F2');                         /* шаг не сделан — редактор делает его за вас */
  tu.next = await waitLog(tuLogs, l => l.startsWith('[bn] tutorial: lesson 2 step 2:'), 30000);
  tu.forYou = !!tuLogs.find(l => l.startsWith('[bn] tutorial: done for you, lesson 2 step 1'));
  await tuPage.close();
  /* M11.5: офлайн — первый визит со своим сервером, потом сервер выключен совсем, страница заново */
  const off = {};
  const offSrv = await serve();
  const offBase = `http://127.0.0.1:${offSrv.address().port}/build_next.html`;
  const offCtx = await browser.newContext({ viewport: { width: 1024, height: 860 } });
  const offLogs = [];
  const watch = (pg, tag) => {
    pg.on('pageerror', e => errors.push(tag + ' pageerror: ' + e.message));
    pg.on('console', m => { offLogs.push(m.text()); if (m.type() === 'error') errors.push(tag + ' console: ' + m.text()); });
  };
  const off1 = await offCtx.newPage();
  watch(off1, 'offline (1st visit)');
  await off1.goto(offBase + '?mod=strider');
  off.ready = await waitLog(offLogs, l => l.startsWith('[shell] offline: ready'), 30000);
  await off1.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 30, null, { timeout: 30000 });
  off.badge = await off1.evaluate(() => { const e = document.getElementById('offline'); return e.hidden ? null : e.textContent; });
  await off1.close();
  offSrv.closeAllConnections();
  await new Promise(r => offSrv.close(r));
  const off2 = await offCtx.newPage();
  watch(off2, 'offline (no server)');
  offLogs.length = 0;
  const offResp = await off2.goto(offBase + '?map=portals&walk=1').catch(e => e);
  off.fromSW = !!(offResp && offResp.fromServiceWorker && offResp.fromServiceWorker());
  off.ticks = await off2.waitForFunction(() => typeof Module !== 'undefined' && Module._bn_debug_tick && Module._bn_debug_tick() > 120,
                                         null, { timeout: 30000 }).then(() => off2.evaluate(() => Module._bn_debug_tick()), () => 0);
  const off3 = await offCtx.newPage();
  watch(off3, 'offline mod');
  await off3.goto(offBase + '?mod=strider');
  off.mod = await waitLog(offLogs, l => l.includes('[bn] enemies: 22 total, trooper 7, drone 5, zombie 1, runner 1, sprinter 1, soldier 1, brute 1, crawler 2, strider 3'), 30000);
  await offCtx.close();
  await browser.close();
  srv.close();

  const elapsed = (t1.now - t0.now) / 1000;
  const measured = (t1.tick - t0.tick) / elapsed;              /* справочно: квантуется кадрами */
  const precise = (t1.sim - t0.sim) / (t1.clk - t0.clk);      /* без квантования */
  const engineTps = logs.slice(0, logsBeforeReplay).filter(l => /^\[bn\] t=\d+s/.test(l)).map(l => Number(/tps=(\d+)/.exec(l)[1]));
  console.log(logs.filter(l => l.startsWith('[bn]')).join('\n'));
  console.log(`measured: ${(t1.tick - t0.tick)} ticks in ${elapsed.toFixed(3)} s = ${measured.toFixed(2)} tps (frame-quantized); ` +
              `precise ${precise.toFixed(3)} tps; engine tps=${t1.tps} fps=${t1.fps} dropped=${t1.dropped}`);

  console.log(`view=${view} camera ${c0} -> ${c1}; 3D render ${(renderUs / 1000).toFixed(2)} ms/frame (SW8 426x240)`);
  const auSec = au0 && au1 ? (au1.now - au0.now) / 1000 : 0;
  const auPlayed = auSec ? (au1.done - au0.done) / auSec : 0, auOut = auSec ? (au1.done + au1.under - au0.done - au0.under) / auSec : 0;
  console.log(`audio: ${au1 ? `AudioWorklet ${au1.ctx}, ${au1.rate} Hz, played ${auPlayed.toFixed(0)} frames/s, output ` +
              `${auOut.toFixed(0)} frames/s, underruns ${au1.under - au0.under} frames in ${auSec.toFixed(1)} s` : 'no AudioWorklet'}`);
  console.log(`replay traps 36000 ticks x 2 bots: ${replay.hex} in ${replay.ms.toFixed(0)} ms (expected ${REPLAY_TRAPS_FNV})`);
  console.log(`slice walkthrough: done ${slice.done} in ${slice.ticks} ticks, ${slice.hex} in ${slice.ms.toFixed(0)} ms (expected ${SLICE_FNV})`);
  console.log(`portals tour: done ${tour.done} in ${tour.ticks} ticks, ${tour.hex} in ${tour.ms.toFixed(0)} ms (expected ${TOUR_PORTALS_FNV}); ` +
              `in the window after the booth: sector ${ptSector}`);
  console.log(`takeover: ${took}; then without keys ${take0} -> ${take1}`);
  console.log(`gpu check (WebGL2): ${gpu.views} views, PSNR min ${gpu.psnr.toFixed(1)} dB (threshold ${GPU_PSNR_MIN}) in ${gpu.ms.toFixed(0)} ms`);
  console.log(modLogs.filter(l => /^\[(bn|shell)\] (mod|enemies|F5)/.test(l)).join('\n'));
  console.log(edLogs.filter(l => /^\[(bn|shell)\] editor/.test(l)).join('\n'));
  console.log(`editor: slice from the journal ${ed.hex} (expected ${EDMACRO_WORLD_FNV}), bad ${ed.bad}, refusals ${ed.refusals}; ` +
              `walkthrough done ${ed.walk.done} in ${ed.walk.ticks} ticks; IndexedDB save ${ed.saved}, reload ${ed.reloaded}; ` +
              `export ${ed.download}; F9 play ticks ${ed.playTicks}`);
  console.log(`save: ${sv.save}; IndexedDB ${sv.stored}; page reopened, found ${sv.found}; ${sv.load}`);
  console.log(`settings: first run ${!!st.first} (${st.device}; ${(st.cfg0 || '').match(/renderer = \w+/)}), F4 stored ${st.f4} (${st.renderer}), edited ${st.edited}; reopened: ${st.loaded}, ${st.subsOff}; ` +
              `saves after F6 ${st.f6saves}, after K ${st.ksaves}`);
  mn.acc = /fov = 100 /.test(mn.cfg) && /subtitles = 1 /.test(mn.cfg) && /fps_limit = 1 /.test(mn.cfg);
  console.log(`menu: open ${mn.open}, paused ${mn.paused}, ${mn.renderer}, forward=K ${/bind forward += K /.test(mn.cfg)}, ` +
              `fov 100 + subtitles on + fps limit back on ${mn.acc}, fps limit off/on in a browser ${mn.fpsOff}/${mn.fpsOn}, ` +
              `saved ${!!mn.saved}, closed after save ${mn.closedAfterSave}, game goes on ${mn.resumed}`);
  console.log(`offline: first visit ${off.ready}, badge ${off.badge}; server stopped: page from service worker ${off.fromSW}, ` +
              `ticks ${off.ticks}; mod without network ${!!off.mod}`);
  console.log(`engine main menu: ${!!ti.title}, open ${ti.open}, scene goes on ${ti.orbits}; Games - PLAY THE LEVEL STRIDER: page ` +
              `${ti.nav} (${ti.url}), ${ti.map}, tick ${ti.plays}; Esc ${ti.pause}, Main menu: page ${ti.back}, ${!!ti.title2}`);
  console.log(`main menu: onStartMode('title') ${mm.called}, ${mm.stopped}, frames frozen ${mm.frozen}; second instance in the same tab: ` +
              `tick ${mm.second}, tps ${mm.secondTps}, ${mm.map}, Esc menu ${mm.menuOpen}`);
  console.log(`tutorial: ${tu.ready}; ${tu.lesson}; ${tu.show}; ${tu.back}; ${tu.next}; done for you ${tu.forYou}`);
  const fail = [];
  if (!tu.ready || !tu.lesson || !tu.show || !tu.back || !tu.next || !tu.forYou)
    fail.push(`tutorial: lessons list, show (F3) with undo, or next step (F2) did not work (${tu.ready}, ${tu.lesson}, ${tu.show}, ${tu.back}, ${tu.next})`);
  if (!ti.title || ti.open !== 1 || !ti.orbits) fail.push(`engine main menu: not shown on a page without parameters (${!!ti.title}, ${ti.open}, ${ti.orbits})`);
  if (!ti.nav || !ti.map || !(ti.plays > 60) || ti.pause !== 1 || !ti.back || !ti.title2)
    fail.push(`engine main menu: Games - PLAY THE LEVEL STRIDER - Esc - Main menu failed (${ti.nav}, ${!!ti.map}, ${ti.plays}, ${ti.pause}, ${ti.back}, ${!!ti.title2})`);
  if (mm.called !== true || !mm.stopped || mm.frozen !== true) fail.push(`main menu: the engine did not stop for the page menu (${mm.called}, ${mm.stopped}, ${mm.frozen})`);
  if (!(mm.second > 120) || mm.secondTps !== 60 || !mm.map || mm.menuOpen !== 1)
    fail.push(`main menu: a second engine in the same tab did not start another map (tick ${mm.second}, tps ${mm.secondTps}, ${mm.map}, menu ${mm.menuOpen})`);
  if (!off.ready || !off.badge) fail.push(`offline: the first visit did not cache the game (${off.ready}, ${off.badge})`);
  if (!off.fromSW || !(off.ticks > 120)) fail.push(`offline: no game without the server (${off.fromSW}, ${off.ticks})`);
  if (!off.mod) fail.push('offline: the mod loaded on the first visit is not available without the network');
  if (mn.open !== 1 || !mn.paused) fail.push(`menu: Esc did not open it or the game did not pause (${mn.open}, ${mn.paused})`);
  if (!/true color/.test(mn.renderer || '') || !/renderer = truecolor/.test(mn.cfg) || !/bind forward += K /.test(mn.cfg))
    fail.push(`menu: settings or key binding not applied (${mn.renderer})`);
  if (!mn.acc) fail.push('menu: field of view / subtitles not stored, or the fps limit not back on');
  if (!mn.fpsOff || !mn.fpsOn) fail.push(`menu: Limit FPS to 60 did not switch in a browser (${mn.fpsOff}/${mn.fpsOn})`);
  if (!mn.saved || !mn.closedAfterSave || !mn.resumed) fail.push(`menu: slot save or return to the game failed (${mn.saved})`);
  /* DEVLOG #068: true color (на программном WebGL — classic); DEVLOG #069: субтитры выключены, файл — версии 4 */
  if (!st.first || !/version = 4/.test(st.cfg0 || '') || !st.soft || !/renderer = classic/.test(st.cfg0 || '') || !/subtitles = 0/.test(st.cfg0 || ''))
    fail.push(`settings: browser defaults (true color; WebGL on the processor - classic; no subtitles) wrong (${st.first}, ${st.device}, ${st.soft}, ${(st.cfg0 || '').match(/(renderer|subtitles) = \w+/g)})`);
  if (st.f4 !== true || !/true color/.test(st.renderer || '')) fail.push(`settings: F4 not stored (${st.f4}, ${st.renderer})`);
  if (st.edited !== true || !/renderer truecolor, 0 warning/.test(st.loaded || '')) fail.push(`settings: not restored after reopening (${st.loaded})`);
  if (!st.subsOff || !/subtitles = 0/.test(st.cfg1 || '') || !/version = 4/.test(st.cfg1 || '') || !/renderer = truecolor/.test(st.cfg1 || ''))
    fail.push(`settings: version 3 with subtitles = 1 not moved to 4 with subtitles off (${st.subsOff}, ${(st.cfg1 || '').match(/(version|renderer|subtitles) = \w+/g)})`);
  if (st.f6saves !== 0 || st.ksaves !== 1) fail.push(`settings: rebinding quick_save to K failed (F6 ${st.f6saves}, K ${st.ksaves})`);
  const svM = /save: tick (\d+) .*sim hash (0x[0-9a-f]+)/.exec(sv.save || '');
  if (sv.stored !== true || !svM) fail.push(`save: F6 did not save to IndexedDB (${sv.stored}, ${sv.save})`);
  else if (!sv.found || !(sv.load || '').includes(`tick ${svM[1]}, 1 player(s), sim hash ${svM[2]}`))
    fail.push(`save: F7 after reopening the page did not load the saved state (${sv.load})`);
  if (!modLogs.some(l => l.includes('[bn] enemies: 22 total, trooper 7, drone 5, zombie 1, runner 1, sprinter 1, soldier 1, brute 1, crawler 2, strider 3'))) fail.push('mod strider was not loaded in the browser');
  if (!modLogs.some(l => l.includes('[bn] F5: scripts reloaded (game continues)'))) fail.push('hot reload of mod scripts failed in the browser');
  if (slice.done !== 1) fail.push('slice walkthrough did not reach the exit');
  if (ed.hex !== EDMACRO_WORLD_FNV) fail.push(`editor: map from the journal ${ed.hex} != ${EDMACRO_WORLD_FNV} (native)`);
  if (ed.bad !== 0 || ed.refusals !== 0) fail.push(`editor: ${ed.bad} bad line(s) or check problem(s), ${ed.refusals} refusal(s)`);
  if (ed.walk.done !== 1) fail.push('editor: the bot did not pass the map built in the editor');
  if (ed.saved !== true) fail.push(`editor: IndexedDB save failed (${ed.saved})`);
  if (ed.reloaded !== ed.hex) fail.push(`editor: map reloaded from IndexedDB differs: ${ed.reloaded}`);
  if (!ed.download || !/\.bnmap$/.test(ed.download)) fail.push('editor: export did not download a .bnmap');
  if (!(ed.playTicks > 0)) fail.push('editor: F9 did not start the game');
  if (tour.done !== 1) fail.push('portals tour: the bot did not finish the route');
  if (tour.hex !== TOUR_PORTALS_FNV) fail.push(`portals tour hash ${tour.hex} != ${TOUR_PORTALS_FNV} (native)`);
  if (ptSector !== 22 && ptSector !== 23) fail.push(`portals window: the bot is not in the hall behind the booth (sector ${ptSector})`);
  if (!took || !took.includes('key')) fail.push('takeover: a key press did not give control to the player');
  if (gpu.rc !== 0 || gpu.views < 30 || gpu.psnr < GPU_PSNR_MIN) fail.push(`gpu check: rc ${gpu.rc}, ${gpu.views} views, min PSNR ${gpu.psnr} dB`);
  if (take0[0] !== take1[0] || take0[1] !== take1[1] || !(take1[2] > take0[2] + 30))
    fail.push(`takeover: the player moved without keys (${take0} -> ${take1}) or the game stopped`);
  if (slice.hex !== SLICE_FNV) fail.push(`slice hash ${slice.hex} != ${SLICE_FNV} (native)`);
  if (replay.hex !== REPLAY_TRAPS_FNV) fail.push(`replay hash ${replay.hex} != ${REPLAY_TRAPS_FNV} (native)`);
  if (view === 0 && !(c1[0] > c0[0] + 100)) fail.push(`camera did not move forward on W: ${c0} -> ${c1}`);
  if (view === 0 && renderUs === 0) fail.push('3D render time not reported');
  /* DEVLOG #071: звук — свой вывод AudioWorklet; выход идёт в темпе часов (±20 %), микшер успевает его кормить (≥ ½) */
  if (!logs.some(l => l.startsWith('[bn] audio: AudioWorklet (Web Audio thread), 44100 Hz')) || logs.some(l => /ScriptProcessorNode/.test(l)))
    fail.push('audio: not the AudioWorklet output (ScriptProcessorNode or no audio)');
  else if (!au1 || au1.state !== 1 || au1.ctx !== 'running' || au1.rate !== 44100 || Math.abs(auOut - 44100) > 0.2 * 44100 || auPlayed < 0.5 * 44100)
    fail.push(`audio: the AudioWorklet does not play the mixer (${JSON.stringify(au1)}, played ${auPlayed.toFixed(0)}/s, output ${auOut.toFixed(0)}/s)`);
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
