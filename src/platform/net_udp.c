/*
 * net_udp.c — UDP-транспорт сети (см. net_udp.h).
 */
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200112L
#endif
#endif
#include "net_udp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__EMSCRIPTEN__)

bn_udp *bn_udp_open(uint16_t port, char *err, size_t errlen)
{
    (void)port;
    snprintf(err, errlen, "UDP is not available in the browser (network play there is M10.4, WebSocket)");
    return NULL;
}
void        bn_udp_close(bn_udp *u) { (void)u; }
uint16_t    bn_udp_port(const bn_udp *u) { (void)u; return 0; }
int32_t     bn_udp_connect(bn_udp *u, const char *hp, uint16_t dp, char *err, size_t errlen)
{
    (void)u; (void)hp; (void)dp;
    snprintf(err, errlen, "no UDP in the browser");
    return -1;
}
int         bn_udp_send(bn_udp *u, int32_t c, const uint8_t *d, size_t n) { (void)u; (void)c; (void)d; (void)n; return -1; }
size_t      bn_udp_recv(bn_udp *u, int32_t *c, uint8_t *b, size_t cap) { (void)u; (void)c; (void)b; (void)cap; return 0; }
const char *bn_udp_name(const bn_udp *u, int32_t c) { (void)u; (void)c; return "?"; }
void        bn_udp_set_loss(bn_udp *u, int32_t pm, uint64_t seed) { (void)u; (void)pm; (void)seed; }
void        bn_udp_local_addrs(char *out, size_t cap) { if (cap) out[0] = 0; }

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
static int sock_would_block(void)
{
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK;
}
/* ICMP «порт недоступен» от прошлой отправки (собеседник ещё не открыл сокет) Windows отдаёт
 * ошибкой recvfrom — это не повод останавливать приём. */
static int sock_transient(void)
{
    const int e = WSAGetLastError();
    return e == WSAECONNRESET || e == WSAEMSGSIZE || e == WSAENETRESET;
}
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int bn_sock;
#define BN_BAD_SOCK (-1)
#define bn_closesock close
static int sock_would_block(void) { return errno == EAGAIN || errno == EWOULDBLOCK; }
static int sock_transient(void) { return errno == ECONNREFUSED || errno == EINTR; }
#endif

struct bn_udp {
    bn_sock            s;
    struct sockaddr_in addr[BN_UDP_MAX_CONN];
    char               name[BN_UDP_MAX_CONN][32];
    int32_t            naddr;
    uint16_t           port;
    int32_t            loss_pm;
    uint64_t           rng;
};

static void addr_name(const struct sockaddr_in *a, char *out, size_t cap)
{
    const uint8_t *b = (const uint8_t *)&a->sin_addr;
    snprintf(out, cap, "%u.%u.%u.%u:%u", b[0], b[1], b[2], b[3], (unsigned)ntohs(a->sin_port));
}

static int32_t find_or_add(bn_udp *u, const struct sockaddr_in *a)
{
    for (int32_t i = 0; i < u->naddr; ++i)
        if (u->addr[i].sin_port == a->sin_port && memcmp(&u->addr[i].sin_addr, &a->sin_addr, sizeof a->sin_addr) == 0)
            return i;
    if (u->naddr >= BN_UDP_MAX_CONN) return -1;
    u->addr[u->naddr] = *a;
    addr_name(a, u->name[u->naddr], sizeof u->name[0]);
    return u->naddr++;
}

bn_udp *bn_udp_open(uint16_t port, char *err, size_t errlen)
{
#if defined(_WIN32)
    static int wsa_ok;
    if (!wsa_ok) {
        WSADATA wd;
        if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) { snprintf(err, errlen, "WSAStartup failed"); return NULL; }
        wsa_ok = 1;
    }
#endif
    bn_udp *u = (bn_udp *)calloc(1, sizeof *u);
    if (!u) { snprintf(err, errlen, "out of memory"); return NULL; }
    u->s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (u->s == BN_BAD_SOCK) { snprintf(err, errlen, "cannot create a UDP socket"); free(u); return NULL; }
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(u->s, (const struct sockaddr *)&a, (int)sizeof a) != 0) {
        snprintf(err, errlen, "cannot use UDP port %u (busy or not allowed)", (unsigned)port);
        bn_closesock(u->s);
        free(u);
        return NULL;
    }
    int buf = 1 << 18;
    setsockopt(u->s, SOL_SOCKET, SO_RCVBUF, (const char *)&buf, (int)sizeof buf);
    setsockopt(u->s, SOL_SOCKET, SO_SNDBUF, (const char *)&buf, (int)sizeof buf);
#if defined(_WIN32)
    u_long nb = 1;
    ioctlsocket(u->s, FIONBIO, &nb);
#else
    fcntl(u->s, F_SETFL, fcntl(u->s, F_GETFL, 0) | O_NONBLOCK);
#endif
    struct sockaddr_in got;
    socklen_t gl = (socklen_t)sizeof got;
    u->port = getsockname(u->s, (struct sockaddr *)&got, &gl) == 0 ? ntohs(got.sin_port) : port;
    return u;
}

void bn_udp_close(bn_udp *u)
{
    if (!u) return;
    bn_closesock(u->s);
    free(u);
}

uint16_t bn_udp_port(const bn_udp *u) { return u ? u->port : 0; }

int32_t bn_udp_connect(bn_udp *u, const char *hostport, uint16_t default_port, char *err, size_t errlen)
{
    char host[256], port[16];
    snprintf(host, sizeof host, "%s", hostport);
    snprintf(port, sizeof port, "%u", (unsigned)default_port);
    char *colon = strrchr(host, ':');
    if (colon) {
        *colon = 0;
        snprintf(port, sizeof port, "%s", colon + 1);
    }
    if (!host[0]) snprintf(host, sizeof host, "127.0.0.1");
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, port, &hints, &res) != 0 || !res) {
        snprintf(err, errlen, "cannot find the address %s (port %s)", host, port);
        return -1;
    }
    struct sockaddr_in a;
    memcpy(&a, res->ai_addr, sizeof a);
    freeaddrinfo(res);
    const int32_t c = find_or_add(u, &a);
    if (c < 0) snprintf(err, errlen, "too many addresses");
    return c;
}

static uint32_t rnd(bn_udp *u)
{
    u->rng = u->rng * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
    return (uint32_t)(u->rng >> 33);
}

int bn_udp_send(bn_udp *u, int32_t conn, const uint8_t *data, size_t len)
{
    if (!u || conn < 0 || conn >= u->naddr) return -1;
    if (u->loss_pm > 0 && (int32_t)(rnd(u) % 1000u) < u->loss_pm) return 0;
    const int r = (int)sendto(u->s, (const char *)data, (int)len, 0, (const struct sockaddr *)&u->addr[conn],
                              (int)sizeof u->addr[conn]);
    return r < 0 && !sock_would_block() ? -1 : 0;
}

size_t bn_udp_recv(bn_udp *u, int32_t *conn, uint8_t *buf, size_t cap)
{
    if (!u) return 0;
    for (int guard = 0; guard < 4096; ++guard) {
        struct sockaddr_in a;
        socklen_t al = (socklen_t)sizeof a;
        const int r = (int)recvfrom(u->s, (char *)buf, (int)cap, 0, (struct sockaddr *)&a, &al);
        if (r < 0) {
            if (sock_transient()) continue;
            return 0;                                      /* нет данных (или ошибка) */
        }
        if (r == 0 || a.sin_family != AF_INET) continue;
        if (u->loss_pm > 0 && (int32_t)(rnd(u) % 1000u) < u->loss_pm) continue;
        const int32_t c = find_or_add(u, &a);
        if (c < 0) continue;
        *conn = c;
        return (size_t)r;
    }
    return 0;
}

const char *bn_udp_name(const bn_udp *u, int32_t conn)
{
    return u && conn >= 0 && conn < u->naddr ? u->name[conn] : "?";
}

void bn_udp_set_loss(bn_udp *u, int32_t loss_pm, uint64_t seed)
{
    if (!u) return;
    u->loss_pm = loss_pm;
    u->rng = seed | 1u;
}

void bn_udp_local_addrs(char *out, size_t cap)
{
    if (!cap) return;
    out[0] = 0;
    char host[256];
    if (gethostname(host, (int)sizeof host) != 0) return;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0) return;
    size_t n = 0;
    for (struct addrinfo *p = res; p; p = p->ai_next) {
        const struct sockaddr_in *a = (const struct sockaddr_in *)(const void *)p->ai_addr;
        const uint8_t *b = (const uint8_t *)&a->sin_addr;
        if (b[0] == 127) continue;                          /* 127.x — только этот компьютер */
        char one[24];
        snprintf(one, sizeof one, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        if (strstr(out, one)) continue;
        const int w = snprintf(out + n, cap - n, "%s%s", n ? ", " : "", one);
        if (w < 0 || (size_t)w >= cap - n) break;
        n += (size_t)w;
    }
    freeaddrinfo(res);
}

#endif
