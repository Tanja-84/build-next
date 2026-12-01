/*
 * net_ws.h — сервер WebSocket в native-хосте (M10.4, ADR-0015): браузеры входят в игру хоста.
 *
 * TCP-порт тот же, что UDP (по умолчанию 27660). На нём же — простой HTTP: файлы веб-сборки из
 * web_root (build_next.html, .js, .wasm, mods/…), «/» — переход на страницу игры с ?join=auto. Так в
 * локальной сети браузер открывает http://адрес-хоста:27660/ и сразу входит в игру: страница по
 * http:// может открыть ws:// (со страницы https:// — только wss://, это позже).
 * Одно двоичное сообщение WebSocket = одна датаграмма ядра сети. Только native (POSIX и Winsock).
 */
#ifndef BN_NET_WS_H
#define BN_NET_WS_H

#include <stddef.h>
#include <stdint.h>

#define BN_WSS_MAX_CONN 16

typedef struct bn_wss bn_wss;

/* Слушать TCP-порт port; web_root — каталог веб-сборки (NULL или "" — без страниц, только WebSocket). */
bn_wss     *bn_wss_open(uint16_t port, const char *web_root, char *err, size_t errlen);
void        bn_wss_close(bn_wss *s);
/* Приём соединений, чтение, рукопожатия, ответы HTTP, отправка накопленного — раз в кадр. */
void        bn_wss_poll(bn_wss *s);
/* Следующая датаграмма от браузера: длина и номер соединения; 0 — нет. */
size_t      bn_wss_recv(bn_wss *s, int32_t *conn, uint8_t *buf, size_t cap);
/* Соединение WebSocket закрылось (вкладку закрыли): номер; −1 — таких нет. */
int32_t     bn_wss_lost(bn_wss *s);
/* Датаграмма браузеру conn. 0 — поставлена в очередь, < 0 — соединения нет. */
int         bn_wss_send(bn_wss *s, int32_t conn, const uint8_t *data, size_t len);
const char *bn_wss_name(const bn_wss *s, int32_t conn);
int32_t     bn_wss_has_page(const bn_wss *s);    /* в web_root есть build_next.html */

#endif /* BN_NET_WS_H */
