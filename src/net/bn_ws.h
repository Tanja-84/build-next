/*
 * bn_ws.h — WebSocket (RFC 6455) без сокетов (M10.4, ADR-0015): разбор запроса HTTP, ключ
 * рукопожатия (SHA-1 + base64), разбор кадров клиента и заголовки кадров сервера. Чистый код (как
 * всё ядро сети): сокеты — в src/platform/net_ws.c, браузерная сторона — WebSocket самого браузера.
 * Одна датаграмма ядра сети = одно двоичное сообщение WebSocket.
 */
#ifndef BN_WS_H
#define BN_WS_H

#include <stddef.h>
#include <stdint.h>

#define BN_WS_GUID "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

enum { BN_WS_CONT = 0, BN_WS_TEXT = 1, BN_WS_BINARY = 2, BN_WS_CLOSE = 8, BN_WS_PING = 9, BN_WS_PONG = 10 };

typedef struct {
    char    method[8];
    char    path[256];        /* без строки запроса (?…) */
    char    query[256];
    char    key[64];          /* Sec-WebSocket-Key; "" — обычный HTTP */
    int32_t upgrade;          /* Upgrade: websocket */
} bn_ws_request;

typedef struct {
    int32_t  fin, opcode;
    uint8_t *payload;         /* внутри буфера, уже без маски */
    size_t   len;
} bn_ws_frame;

void   bn_sha1(const void *data, size_t len, uint8_t out[20]);
/* base64 (RFC 4648, с «=»): out — не меньше 4·⌈len/3⌉ + 1 байт. Длина строки. */
size_t bn_base64(const uint8_t *in, size_t len, char *out);
/* Sec-WebSocket-Accept = base64(SHA-1(ключ + GUID)): 28 символов и ноль. */
void   bn_ws_accept_key(const char *key, char out[29]);
/* Заголовок запроса HTTP в начале buf. > 0 — его длина (до пустой строки включительно), запрос разобран
 * в out; 0 — пришёл ещё не весь; −1 — не HTTP или слишком длинный. */
int32_t bn_ws_parse_request(const char *buf, size_t len, bn_ws_request *out);
/* Кадр клиента (обязательно с маской) в начале buf. > 0 — длина кадра, полезная нагрузка размаскирована
 * на месте; 0 — пришёл ещё не весь; −1 — ошибка (без маски, длиннее max_payload, биты RSV). */
int64_t bn_ws_parse_frame(uint8_t *buf, size_t len, size_t max_payload, bn_ws_frame *f);
/* Заголовок кадра сервера (FIN, без маски): длина заголовка — 2, 4 или 10 байт. */
size_t bn_ws_frame_header(uint8_t out[10], int32_t opcode, size_t payload_len);

#endif /* BN_WS_H */
