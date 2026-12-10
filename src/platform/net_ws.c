/*
 * net_ws.c — сервер WebSocket и HTTP в native-хосте (см. net_ws.h). Протокол без сокетов — src/net/ws.c.
 */
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200112L
#endif
#endif
#include "net_ws.h"
#include "bn_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net/bn_net.h"
#include "net/bn_ws.h"

#if defined(__EMSCRIPTEN__)

bn_wss *bn_wss_open(uint16_t port, const char *root, char *err, size_t errlen)
{
    (void)port; (void)root;
    snprintf(err, errlen, "a browser cannot host a game");
    return NULL;
}
void        bn_wss_close(bn_wss *s) { (void)s; }
void        bn_wss_poll(bn_wss *s) { (void)s; }
size_t      bn_wss_recv(bn_wss *s, int32_t *c, uint8_t *b, size_t cap) { (void)s; (void)c; (void)b; (void)cap; return 0; }
int32_t     bn_wss_lost(bn_wss *s) { (void)s; return -1; }
int         bn_wss_send(bn_wss *s, int32_t c, const uint8_t *d, size_t n) { (void)s; (void)c; (void)d; (void)n; return -1; }
const char *bn_wss_name(const bn_wss *s, int32_t c) { (void)s; (void)c; return "?"; }
int32_t     bn_wss_has_page(const bn_wss *s) { (void)s; return 0; }

#else

#if defined(_WIN32)
#if defined(_MSC_VER)
#pragma warning(push, 3)
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
typedef SOCKET bn_sock;
#define BN_BAD_SOCK INVALID_SOCKET
#define bn_closesock closesocket
#define BN_SEND_FLAGS 0
static int would_block(void) { return WSAGetLastError() == WSAEWOULDBLOCK; }
static void set_nonblock(bn_sock s) { u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); }
#else
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int bn_sock;
#define BN_BAD_SOCK (-1)
#define bn_closesock close
#if defined(MSG_NOSIGNAL)
#define BN_SEND_FLAGS MSG_NOSIGNAL                /* закрытый браузером сокет — не SIGPIPE */
#else
#define BN_SEND_FLAGS 0
#endif
static int would_block(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
static void set_nonblock(bn_sock s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#endif

enum { C_FREE = 0, C_HTTP, C_WS, C_CLOSING };
#define IN_CAP    32768
#define OUT_LIMIT (8u << 20)                       /* больше в очереди — браузер не читает: закрыть */
#define QUEUE     512

typedef struct {
    bn_sock  s;
    int32_t  state;
    uint8_t  in[IN_CAP];
    size_t   in_len;
    uint8_t *out;
    size_t   out_len, out_off, out_cap;
    char     name[32];
    int32_t  lost_reported;
} wconn;

struct bn_wss {
    bn_sock  listen;
    wconn    c[BN_WSS_MAX_CONN];
    char     root[512];
    int32_t  has_page;
    struct { int32_t conn; uint16_t len; uint8_t data[BN_NET_MAX_PACKET]; } q[QUEUE];
    int32_t  qhead, qcount;
    int32_t  lost[BN_WSS_MAX_CONN];
    int32_t  nlost;
};

static void out_append(wconn *c, const void *data, size_t len)
{
    if (c->out_len + len > c->out_cap) {
        size_t cap = c->out_cap ? c->out_cap : 4096;
        while (cap < c->out_len + len) cap *= 2;
        uint8_t *n = (uint8_t *)realloc(c->out, cap);
        if (!n) { c->state = C_CLOSING; return; }
        c->out = n;
        c->out_cap = cap;
    }
    memcpy(c->out + c->out_len, data, len);
    c->out_len += len;
}

static void conn_free(bn_wss *s, int32_t i)
{
    wconn *c = &s->c[i];
    if (c->state == C_WS && !c->lost_reported && s->nlost < BN_WSS_MAX_CONN) s->lost[s->nlost++] = i;
    bn_closesock(c->s);
    free(c->out);
    memset(c, 0, sizeof *c);
    c->state = C_FREE;
}

bn_wss *bn_wss_open(uint16_t port, const char *web_root, char *err, size_t errlen)
{
#if defined(_WIN32)
    static int wsa_ok;
    if (!wsa_ok) {
        WSADATA wd;
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) { snprintf(err, errlen, "WSAStartup failed"); return NULL; }
        wsa_ok = 1;
    }
#endif
    bn_wss *s = (bn_wss *)calloc(1, sizeof *s);
    if (!s) { snprintf(err, errlen, "out of memory"); return NULL; }
    s->listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s->listen == BN_BAD_SOCK) { snprintf(err, errlen, "cannot create a TCP socket"); free(s); return NULL; }
    int one = 1;
    setsockopt(s->listen, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, (int)sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s->listen, (const struct sockaddr *)&a, (int)sizeof a) != 0 || listen(s->listen, 16) != 0) {
        snprintf(err, errlen, "cannot use TCP port %u for browsers (busy or not allowed)", (unsigned)port);
        bn_closesock(s->listen);
        free(s);
        return NULL;
    }
    set_nonblock(s->listen);
    if (web_root && web_root[0]) {
        snprintf(s->root, sizeof s->root, "%s", web_root);
        char p[600];
        snprintf(p, sizeof p, "%s/build_next.html", s->root);
        FILE *f = bn_fopen(p, "rb");
        if (f) { s->has_page = 1; fclose(f); }
    }
    return s;
}

void bn_wss_close(bn_wss *s)
{
    if (!s) return;
    for (int32_t i = 0; i < BN_WSS_MAX_CONN; ++i)
        if (s->c[i].state != C_FREE) conn_free(s, i);
    bn_closesock(s->listen);
    free(s);
}

int32_t bn_wss_has_page(const bn_wss *s) { return s && s->has_page; }

/* ---- HTTP: файлы веб-сборки --------------------------------------------- */
static const char *mime_of(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".js"))   return "text/javascript";
    if (!strcmp(dot, ".wasm")) return "application/wasm";
    if (!strcmp(dot, ".txt") || !strcmp(dot, ".lua") || !strcmp(dot, ".journal")) return "text/plain; charset=utf-8";
    if (!strcmp(dot, ".png"))  return "image/png";
    if (!strcmp(dot, ".json")) return "application/json";
    if (!strcmp(dot, ".svg"))  return "image/svg+xml";                       /* M11.5: иконка, манифест PWA */
    if (!strcmp(dot, ".webmanifest")) return "application/manifest+json";
    return "application/octet-stream";
}

static void http_reply(wconn *c, const char *status, const char *type, const char *extra, const void *body, size_t len)
{
    char h[512];
    const int n = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                           "Cache-Control: no-cache\r\nConnection: close\r\n%s\r\n", status, type, len, extra ? extra : "");
    out_append(c, h, (size_t)n);
    if (len) out_append(c, body, len);
    c->state = C_CLOSING;
}

static int path_ok(const char *p)
{
    if (p[0] != '/' || strstr(p, "..") || strchr(p, '\\') || strchr(p, ':')) return 0;
    for (const char *q = p; *q; ++q)
        if ((unsigned char)*q < 32 || *q == '%') return 0;   /* без %-кодирования: файлы сборки — латиница */
    return 1;
}

static void http_serve(bn_wss *s, wconn *c, const bn_ws_request *r)
{
    static const char nf[] = "not found\n";
    if (strcmp(r->method, "GET") != 0) { http_reply(c, "405 Method Not Allowed", "text/plain", NULL, nf, 0); return; }
    if (!strcmp(r->path, "/")) {                       /* страница игры сразу с входом к этому хосту */
        http_reply(c, "302 Found", "text/plain", "Location: /build_next.html?join=auto\r\n", NULL, 0);
        return;
    }
    if (!s->root[0] || !path_ok(r->path)) { http_reply(c, "404 Not Found", "text/plain", NULL, nf, sizeof nf - 1); return; }
    char p[900];
    snprintf(p, sizeof p, "%s%s", s->root, r->path);
    FILE *f = bn_fopen(p, "rb");
    if (!f) { http_reply(c, "404 Not Found", "text/plain", NULL, nf, sizeof nf - 1); return; }
    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *body = sz > 0 && sz < (64L << 20) ? (uint8_t *)malloc((size_t)sz) : NULL;
    if (body && fread(body, 1, (size_t)sz, f) == (size_t)sz) http_reply(c, "200 OK", mime_of(p), NULL, body, (size_t)sz);
    else http_reply(c, "404 Not Found", "text/plain", NULL, nf, sizeof nf - 1);
    free(body);
    fclose(f);
}

/* ---- WebSocket ---------------------------------------------------------- */
static void ws_handshake(wconn *c, const bn_ws_request *r)
{
    char acc[29], h[256];
    bn_ws_accept_key(r->key, acc);
    const int n = snprintf(h, sizeof h, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           "Sec-WebSocket-Accept: %s\r\n\r\n", acc);
    out_append(c, h, (size_t)n);
    c->state = C_WS;
}

static void ws_send_frame(wconn *c, int32_t opcode, const void *data, size_t len)
{
    uint8_t hd[10];
    const size_t hl = bn_ws_frame_header(hd, opcode, len);
    out_append(c, hd, hl);
    if (len) out_append(c, data, len);
}

static void ws_frames(bn_wss *s, int32_t i)
{
    wconn *c = &s->c[i];
    size_t off = 0;
    while (c->state == C_WS) {
        bn_ws_frame f;
        const int64_t n = bn_ws_parse_frame(c->in + off, c->in_len - off, 4096, &f);
        if (n == 0) break;
        if (n < 0) { c->state = C_CLOSING; break; }
        off += (size_t)n;
        if (f.opcode == BN_WS_BINARY && f.fin && f.len <= BN_NET_MAX_PACKET) {
            if (s->qcount < QUEUE) {
                const int32_t k = (s->qhead + s->qcount++) % QUEUE;
                s->q[k].conn = i;
                s->q[k].len = (uint16_t)f.len;
                memcpy(s->q[k].data, f.payload, f.len);
            }
        } else if (f.opcode == BN_WS_PING) {
            ws_send_frame(c, BN_WS_PONG, f.payload, f.len);
        } else if (f.opcode == BN_WS_CLOSE) {
            ws_send_frame(c, BN_WS_CLOSE, NULL, 0);
            if (!c->lost_reported && s->nlost < BN_WSS_MAX_CONN) s->lost[s->nlost++] = i;
            c->lost_reported = 1;
            c->state = C_CLOSING;
        }                                                  /* текст и части сообщений — не наши */
    }
    memmove(c->in, c->in + off, c->in_len - off);
    c->in_len -= off;
}

static void conn_read(bn_wss *s, int32_t i)
{
    wconn *c = &s->c[i];
    for (;;) {
        if (c->state != C_HTTP && c->state != C_WS) return;
        if (c->in_len == IN_CAP) { c->state = C_CLOSING; return; }
        const int r = (int)recv(c->s, (char *)c->in + c->in_len, (int)(IN_CAP - c->in_len), 0);
        if (r == 0) { conn_free(s, i); return; }       /* закрыто */
        if (r < 0) { if (!would_block()) conn_free(s, i); break; }
        c->in_len += (size_t)r;
        if (c->state == C_HTTP) {
            bn_ws_request req;
            const int32_t n = bn_ws_parse_request((const char *)c->in, c->in_len, &req);
            if (n < 0) { c->state = C_CLOSING; return; }
            if (n == 0) continue;
            memmove(c->in, c->in + n, c->in_len - (size_t)n);
            c->in_len -= (size_t)n;
            if (req.upgrade && req.key[0]) ws_handshake(c, &req);
            else { http_serve(s, c, &req); return; }
        }
        if (c->state == C_WS) ws_frames(s, i);
    }
}

static void conn_flush(bn_wss *s, int32_t i)
{
    wconn *c = &s->c[i];
    while (c->out_off < c->out_len) {
        const int w = (int)send(c->s, (const char *)c->out + c->out_off, (int)(c->out_len - c->out_off), BN_SEND_FLAGS);
        if (w <= 0) { if (w < 0 && !would_block()) { conn_free(s, i); return; } break; }
        c->out_off += (size_t)w;
    }
    if (c->out_off == c->out_len) { c->out_off = c->out_len = 0; }
    else if (c->out_off > (1u << 16)) {               /* сдвинуть отправленное, чтобы буфер не рос */
        memmove(c->out, c->out + c->out_off, c->out_len - c->out_off);
        c->out_len -= c->out_off;
        c->out_off = 0;
    }
    if (c->out_len - c->out_off > OUT_LIMIT) { conn_free(s, i); return; }
    if (c->state == C_CLOSING && c->out_off == c->out_len) conn_free(s, i);
}

void bn_wss_poll(bn_wss *s)
{
    if (!s) return;
    for (int guard = 0; guard < BN_WSS_MAX_CONN; ++guard) {
        struct sockaddr_in a;
        socklen_t al = (socklen_t)sizeof a;
        const bn_sock ns = accept(s->listen, (struct sockaddr *)&a, &al);
        if (ns == BN_BAD_SOCK) break;
        int32_t slot = -1;
        for (int32_t i = 0; i < BN_WSS_MAX_CONN && slot < 0; ++i) if (s->c[i].state == C_FREE) slot = i;
        if (slot < 0) { bn_closesock(ns); continue; }
        set_nonblock(ns);
        int one = 1;
        setsockopt(ns, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, (int)sizeof one);   /* без задержки Нейгла */
#if defined(SO_NOSIGPIPE)
        setsockopt(ns, SOL_SOCKET, SO_NOSIGPIPE, (const char *)&one, (int)sizeof one);
#endif
        wconn *c = &s->c[slot];
        memset(c, 0, sizeof *c);
        c->s = ns;
        c->state = C_HTTP;
        const uint8_t *b = (const uint8_t *)&a.sin_addr;
        snprintf(c->name, sizeof c->name, "%u.%u.%u.%u:%u", b[0], b[1], b[2], b[3], (unsigned)ntohs(a.sin_port));
    }
    for (int32_t i = 0; i < BN_WSS_MAX_CONN; ++i) {
        if (s->c[i].state == C_HTTP || s->c[i].state == C_WS) conn_read(s, i);
        if (s->c[i].state != C_FREE) conn_flush(s, i);
    }
}

size_t bn_wss_recv(bn_wss *s, int32_t *conn, uint8_t *buf, size_t cap)
{
    if (!s || !s->qcount) return 0;
    const int32_t k = s->qhead;
    s->qhead = (s->qhead + 1) % QUEUE;
    s->qcount--;
    const size_t n = s->q[k].len < cap ? s->q[k].len : cap;
    memcpy(buf, s->q[k].data, n);
    *conn = s->q[k].conn;
    return n;
}

int32_t bn_wss_lost(bn_wss *s)
{
    if (!s || !s->nlost) return -1;
    const int32_t c = s->lost[0];
    memmove(s->lost, s->lost + 1, (size_t)(s->nlost - 1) * sizeof s->lost[0]);
    s->nlost--;
    return c;
}

int bn_wss_send(bn_wss *s, int32_t conn, const uint8_t *data, size_t len)
{
    if (!s || conn < 0 || conn >= BN_WSS_MAX_CONN || s->c[conn].state != C_WS) return -1;
    ws_send_frame(&s->c[conn], BN_WS_BINARY, data, len);
    conn_flush(s, conn);
    return 0;
}

const char *bn_wss_name(const bn_wss *s, int32_t conn)
{
    return s && conn >= 0 && conn < BN_WSS_MAX_CONN ? s->c[conn].name : "?";
}

#endif
