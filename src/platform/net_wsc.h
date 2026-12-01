/*
 * net_wsc.h — клиент WebSocket в браузере (M10.4, ADR-0015): вход в игру native-хоста.
 * Обёртка над WebSocket браузера (emscripten/websocket.h): двоичные сообщения — датаграммы ядра
 * сети, приходят в очередь между кадрами. Вне браузера — заглушка (native входит по UDP).
 */
#ifndef BN_NET_WSC_H
#define BN_NET_WSC_H

#include <stddef.h>
#include <stdint.h>

enum { BN_WSC_NONE = 0, BN_WSC_CONNECTING, BN_WSC_OPEN, BN_WSC_CLOSED };

/* url — ws://хост:порт/net. 0 — соединение начато (откроется позже), иначе текст в err. */
int     bn_wsc_open(const char *url, char *err, size_t errlen);
int32_t bn_wsc_state(void);
size_t  bn_wsc_recv(uint8_t *buf, size_t cap);
int     bn_wsc_send(const uint8_t *data, size_t len);
void    bn_wsc_close(void);

#endif /* BN_NET_WSC_H */
