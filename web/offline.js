/*
 * offline.js — офлайн-режим страницы игры (M11.5, DEVLOG #040). Подключается и в web/shell.html, и
 * на странице демо: <script src="offline.js"></script> плюс sw.js рядом (cmake/BnWebOffline.cmake).
 *
 * Регистрирует sw.js: он кэширует страницу, build_next.js и .wasm (проверка по SHA-256), и после
 * первого визита игра открывается без сети. Только https:// и localhost: на странице с хоста
 * локальной сети (http://адрес:27660) браузер service worker не даёт — игра просто без офлайна.
 * Значок — элемент #offline, если он есть на странице: «офлайн ✓» или «новая версия — обновите
 * страницу». ?offline=0 — убрать service worker и его кэш (отладка).
 */
(function () {
  'use strict';
  var sw = navigator.serviceWorker, el = document.getElementById('offline');
  if (!sw || !window.isSecureContext) return;
  function badge(text, title, cls) {
    if (!el) return;
    el.textContent = text;
    el.title = title || '';
    el.className = cls || '';
    el.hidden = false;
  }
  if (new URLSearchParams(location.search).get('offline') === '0') {
    sw.getRegistrations().then(function (rs) { return Promise.all(rs.map(function (r) { return r.unregister(); })); })
      .then(function () { return caches.keys(); })
      .then(function (ks) { return Promise.all(ks.filter(function (k) { return k.indexOf('bn-') === 0; }).map(function (k) { return caches.delete(k); })); })
      .then(function () { console.log('[shell] offline: service worker and its cache removed'); });
    return;
  }
  var had = !!sw.controller, version = null, files = 0;
  function ready(extra) {
    badge('офлайн ✓', 'игра сохранена в браузере и откроется без сети (версия ' + version + ')');
    console.log('[shell] offline: ready, version ' + version + ', ' + files + ' files cached' + extra);
  }
  sw.addEventListener('message', function (e) {
    var d = e.data || {};
    if (d.bn === 'runtime') { ready(', ' + d.files + ' more loaded by this page'); return; }
    if (d.bn !== 'offline') return;
    if (version && version !== d.version) {
      badge('новая версия — обновите страницу', 'версия ' + d.version + ' уже в браузере', 'update');
      console.log('[shell] offline: new version ' + d.version + ' cached, reload to use it');
      return;
    }
    if (version) return;
    version = d.version;
    files = d.files;
    if (had) { ready(''); return; }
    /* первый визит: моды и журналы скачаны до установки — пусть service worker их тоже сохранит */
    var urls = performance.getEntriesByType('resource').map(function (r) { return r.name; })
      .filter(function (u) { return u.indexOf(location.origin + '/') === 0; });
    e.source.postMessage({ bn: 'cache', urls: urls });
  });
  sw.startMessages();
  if (had) sw.controller.postMessage({ bn: 'hello' });                /* ответ — версия в кэше */
  sw.register('sw.js').then(function () {
    if (!had) console.log('[shell] offline: caching the game for offline play');
  }, function (e) { console.log('[shell] offline: not available (' + e.message + ')'); });
})();
