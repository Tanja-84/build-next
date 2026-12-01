/*
 * net_wsc.c — клиент WebSocket в браузере (см. net_wsc.h).
 */
#include "net_wsc.h"
#include <stdio.h>
#include <string.h>
#include "net/bn_net.h"

#if defined(__EMSCRIPTEN__)
#include <stdbool.h>
#include <emscripten/websocket.h>

#define QUEUE 512
static EMSCRIPTEN_WEBSOCKET_T g_ws;
static int32_t g_state;
static struct { uint16_t len; uint8_t data[BN_NET_MAX_PACKET]; } g_q[QUEUE];
static int32_t g_head, g_count;

static bool on_open(int type, const EmscriptenWebSocketOpenEvent *e, void *u)
{
    (void)type; (void)e; (void)u;
    g_state = BN_WSC_OPEN;
    return true;
}

static bool on_message(int type, const EmscriptenWebSocketMessageEvent *e, void *u)
{
    (void)type; (void)u;
    if (e->isText || e->numBytes == 0 || e->numBytes > BN_NET_MAX_PACKET || g_count >= QUEUE) return true;
    const int32_t k = (g_head + g_count++) % QUEUE;
    g_q[k].len = (uint16_t)e->numBytes;
    memcpy(g_q[k].data, e->data, e->numBytes);
    return true;
}

static bool on_close(int type, const EmscriptenWebSocketCloseEvent *e, void *u)
{
    (void)type; (void)e; (void)u;
    g_state = BN_WSC_CLOSED;
    return true;
}

static bool on_error(int type, const EmscriptenWebSocketErrorEvent *e, void *u)
{
    (void)type; (void)e; (void)u;
    g_state = BN_WSC_CLOSED;
    return true;
}

int bn_wsc_open(const char *url, char *err, size_t errlen)
{
    if (!emscripten_websocket_is_supported()) { snprintf(err, errlen, "no WebSocket in this browser"); return -1; }
    EmscriptenWebSocketCreateAttributes a;
    emscripten_websocket_init_create_attributes(&a);
    a.url = url;
    a.protocols = NULL;
    a.createOnMainThread = true;
    g_ws = emscripten_websocket_new(&a);
    if (g_ws <= 0) { snprintf(err, errlen, "cannot open %s", url); return -1; }
    g_state = BN_WSC_CONNECTING;
    g_head = g_count = 0;
    emscripten_websocket_set_onopen_callback(g_ws, NULL, on_open);
    emscripten_websocket_set_onmessage_callback(g_ws, NULL, on_message);
    emscripten_websocket_set_onclose_callback(g_ws, NULL, on_close);
    emscripten_websocket_set_onerror_callback(g_ws, NULL, on_error);
    return 0;
}

int32_t bn_wsc_state(void) { return g_state; }

size_t bn_wsc_recv(uint8_t *buf, size_t cap)
{
    if (!g_count) return 0;
    const int32_t k = g_head;
    g_head = (g_head + 1) % QUEUE;
    g_count--;
    const size_t n = g_q[k].len < cap ? g_q[k].len : cap;
    memcpy(buf, g_q[k].data, n);
    return n;
}

int bn_wsc_send(const uint8_t *data, size_t len)
{
    if (g_state != BN_WSC_OPEN) return -1;            /* ещё не открыт — как потерянная датаграмма */
    return emscripten_websocket_send_binary(g_ws, (void *)data, (uint32_t)len) == EMSCRIPTEN_RESULT_SUCCESS ? 0 : -1;
}

void bn_wsc_close(void)
{
    if (g_ws > 0) {
        emscripten_websocket_close(g_ws, 1000, "bye");
        emscripten_websocket_delete(g_ws);
    }
    g_ws = 0;
    g_state = BN_WSC_CLOSED;
}

#else

int bn_wsc_open(const char *url, char *err, size_t errlen)
{
    (void)url;
    snprintf(err, errlen, "WebSocket join is for the browser; native joins over UDP (--join ADDRESS)");
    return -1;
}
int32_t bn_wsc_state(void) { return BN_WSC_NONE; }
size_t  bn_wsc_recv(uint8_t *buf, size_t cap) { (void)buf; (void)cap; return 0; }
int     bn_wsc_send(const uint8_t *data, size_t len) { (void)data; (void)len; return -1; }
void    bn_wsc_close(void) {}

#endif
