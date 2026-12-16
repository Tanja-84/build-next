/*
 * net_ws.cjs — приёмка M10.4: native ↔ браузер в одной игре.
 *
 *   node tests/web/net_ws.cjs <native build_next> <каталог веб-сборки> [секунд=20] [порт=27690] [потери клиента, ‰]
 *
 * Приёмка M10.5 — тот же сценарий на 30 минут: секунд = 1800, потери native-клиента 100 (10 %).
 *
 * Native-хост (--host 4) отдаёт страницу игры по HTTP и принимает браузеры по WebSocket на том же
 * номере порта; native-клиент входит по UDP; два Chromium открывают страницу с хоста
 * (/build_next.html?join=auto&netbot=1). Все игроки — боты. Проверяется:
 *   - «/» хоста — переход на страницу игры с ?join=auto;
 *   - игра началась у всех четырёх, тики идут;
 *   - хост сверил хэши без расхождений (браузеры считают игру бит в бит, как native);
 *   - закрытая вкладка — хост сразу отключает игрока (без остановки игры);
 *   - ошибок на страницах нет.
 * Код выхода 0 — всё так.
 */
'use strict';
const { chromium } = require('playwright');
const { spawn } = require('child_process');
const fs = require('fs');
const path = require('path');
const os = require('os');
const http = require('http');

const app = path.resolve(process.argv[2]);
const web = path.resolve(process.argv[3]);
const secs = +(process.argv[4] || 20);
const port = +(process.argv[5] || 27690);
const loss = +(process.argv[6] || 0);
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'bn-netws-'));
const hostLog = path.join(tmp, 'host.log'), clientLog = path.join(tmp, 'client.log');
const sleep = ms => new Promise(r => setTimeout(r, ms));
let fail = 0;
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fail = 1; };

function run(args, log) {
  const p = spawn(app, args.concat(['--log', log]), { stdio: 'ignore' });
  p.done = new Promise(r => p.on('exit', code => r(code)));
  return p;
}

function get(urlPath) {
  return new Promise((resolve, reject) => {
    http.get({ host: '127.0.0.1', port, path: urlPath }, res => { res.resume(); resolve(res); }).on('error', reject);
  });
}

(async () => {
  const host = run(['--headless', '--seconds', String(secs + 10), '--host', '4', '--port', String(port),
                    '--net-bot', '--web-root', web], hostLog);
  await sleep(700);
  const client = run(['--headless', '--seconds', String(secs + 6), '--join', '127.0.0.1:' + port, '--net-bot',
                      '--net-loss', String(loss)], clientLog);
  /* хост отвечает, когда загрузил карту и контент: под ASan это ~0,7 с и дольше — ждём с повторами (DEVLOG #056) */
  let root = null;
  for (let i = 0; i < 100 && !root; ++i) {
    try { root = await get('/'); } catch (e) { if (i === 99) throw e; await sleep(100); }
  }
  check(root.statusCode === 302 && /build_next\.html\?join=auto/.test(root.headers.location || ''), 'GET / -> ' + root.statusCode + ' ' + root.headers.location);
  const bad = await get('/../CMakeLists.txt');
  check(bad.statusCode === 404, 'GET /../ -> ' + bad.statusCode);

  const browser = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader',
    '--disable-background-timer-throttling', '--disable-renderer-backgrounding', '--disable-backgrounding-occluded-windows'] });
  const pages = [], logs = [[], []];
  for (let i = 0; i < 2; ++i) {
    const ctx = await browser.newContext({ viewport: { width: 640, height: 400 } });
    const pg = await ctx.newPage();
    pg.on('console', m => logs[i].push(m.text()));
    pg.on('pageerror', e => logs[i].push('PAGEERROR ' + e));
    await pg.goto(`http://127.0.0.1:${port}/build_next.html?join=auto&netbot=1`);
    pages.push(pg);
  }
  await sleep(secs * 1000);
  for (let i = 0; i < 2; ++i) {
    const tick = await pages[i].evaluate(() => Module._bn_debug_net_tick());   /* перезапуск уровня его не сбрасывает */
    const started = logs[i].some(t => /net: game started, player [1-3] of 4/.test(t));
    const errs = logs[i].filter(t => /PAGEERROR|desync YES|FAILED|Uncaught/.test(t));
    check(started, `browser ${i + 1}: game started (${(logs[i].find(t => /game started/.test(t)) || 'no').trim()})`);
    check(tick > 60 * (secs - 8), `browser ${i + 1}: tick ${tick}`);
    check(errs.length === 0, `browser ${i + 1}: no errors ${errs.join(' | ')}`);
  }
  await pages[1].context().close();                       /* вкладка закрыта — хост отключает игрока сразу */
  await sleep(1500);
  await browser.close();
  const hostCode = await host.done, clientCode = await client.done;
  const hl = fs.readFileSync(hostLog, 'utf8'), cl = fs.readFileSync(clientLog, 'utf8');
  console.log(hl.split('\n').filter(l => /\[bn\] net/.test(l)).join('\n'));
  console.log(cl.split('\n').filter(l => /\[bn\] net/.test(l)).join('\n'));
  check(hostCode === 0 && clientCode === 0, `exit codes: host ${hostCode}, native client ${clientCode}`);
  const m = /ticks \d+, host checks ok (\d+), desync none/.exec(hl);     /* итог, не строка «minute N» */
  check(m && +m[1] >= 3 * (secs - 8), 'host: hash checks without desync: ' + (m ? m[1] : 'none'));
  check(/net: player \d (left the game|lost)/.test(hl), 'host: the closed tab dropped its player');
  check(/game started, player [1-3] of 4/.test(cl), 'native client (UDP) played');
  console.log(fail ? 'NET WS FAIL' : 'NET WS PASS');
  process.exit(fail);
})().catch(e => { console.error(e); process.exit(1); });
