/*
 * ws.c — WebSocket без сокетов (см. bn_ws.h). SHA-1 — по FIPS 180-4, base64 — по RFC 4648.
 */
#include "bn_ws.h"
#include <string.h>

/* ---- SHA-1 ---------------------------------------------------------------- */
static uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

static void sha1_block(uint32_t h[5], const uint8_t *p)
{
    uint32_t w[80];
    for (int i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6u; }
        const uint32_t t = rol(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void bn_sha1(const void *data, size_t len, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    const uint8_t *p = (const uint8_t *)data;
    size_t left = len;
    while (left >= 64) { sha1_block(h, p); p += 64; left -= 64; }
    uint8_t tail[128];
    memset(tail, 0, sizeof tail);
    memcpy(tail, p, left);
    tail[left] = 0x80;
    const size_t tl = left < 56 ? 64 : 128;
    const uint64_t bits = (uint64_t)len * 8u;
    for (int i = 0; i < 8; ++i) tail[tl - 1 - i] = (uint8_t)(bits >> (8 * i));
    sha1_block(h, tail);
    if (tl == 128) sha1_block(h, tail + 64);
    for (int i = 0; i < 5; ++i) {
        out[i * 4]     = (uint8_t)(h[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(h[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(h[i] >> 8);
        out[i * 4 + 3] = (uint8_t)h[i];
    }
}

size_t bn_base64(const uint8_t *in, size_t len, char *out)
{
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n = 0;
    for (size_t i = 0; i < len; i += 3) {
        const uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < len ? (uint32_t)in[i + 1] << 8 : 0u) |
                           (i + 2 < len ? (uint32_t)in[i + 2] : 0u);
        out[n++] = t[(v >> 18) & 63];
        out[n++] = t[(v >> 12) & 63];
        out[n++] = i + 1 < len ? t[(v >> 6) & 63] : '=';
        out[n++] = i + 2 < len ? t[v & 63] : '=';
    }
    out[n] = 0;
    return n;
}

void bn_ws_accept_key(const char *key, char out[29])
{
    char buf[128];
    size_t kl = strlen(key);
    if (kl > 64) kl = 64;
    memcpy(buf, key, kl);
    memcpy(buf + kl, BN_WS_GUID, sizeof BN_WS_GUID - 1);
    uint8_t d[20];
    bn_sha1(buf, kl + sizeof BN_WS_GUID - 1, d);
    bn_base64(d, 20, out);
}

/* ---- запрос HTTP -------------------------------------------------------- */
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

/* Строка [s, e) начинается с имени заголовка name (без учёта регистра) и двоеточия: значение без пробелов. */
static int header_value(const char *s, const char *e, const char *name, char *out, size_t cap)
{
    const size_t nl = strlen(name);
    if ((size_t)(e - s) <= nl || s[nl] != ':') return 0;
    for (size_t i = 0; i < nl; ++i) if (lower((unsigned char)s[i]) != lower((unsigned char)name[i])) return 0;
    const char *v = s + nl + 1;
    while (v < e && (*v == ' ' || *v == '\t')) ++v;
    const char *ve = e;
    while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t')) --ve;
    size_t n = (size_t)(ve - v);
    if (n >= cap) n = cap - 1;
    memcpy(out, v, n);
    out[n] = 0;
    return 1;
}

static int contains_ci(const char *hay, const char *needle)
{
    const size_t n = strlen(needle);
    for (const char *p = hay; *p; ++p) {
        size_t i = 0;
        while (i < n && p[i] && lower((unsigned char)p[i]) == lower((unsigned char)needle[i])) ++i;
        if (i == n) return 1;
    }
    return 0;
}

int32_t bn_ws_parse_request(const char *buf, size_t len, bn_ws_request *out)
{
    memset(out, 0, sizeof *out);
    size_t end = 0;
    for (size_t i = 0; i + 3 < len; ++i)
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') { end = i + 4; break; }
    if (!end) return len > 16384 ? -1 : 0;
    /* первая строка: МЕТОД ПУТЬ HTTP/1.x */
    const char *p = buf, *le = (const char *)memchr(buf, '\r', end);
    const char *sp1 = (const char *)memchr(p, ' ', (size_t)(le - p));
    if (!sp1 || (size_t)(sp1 - p) >= sizeof out->method) return -1;
    memcpy(out->method, p, (size_t)(sp1 - p));
    const char *u = sp1 + 1, *sp2 = (const char *)memchr(u, ' ', (size_t)(le - u));
    if (!sp2 || (size_t)(le - sp2) < 9 || memcmp(sp2 + 1, "HTTP/1.", 7) != 0) return -1;
    const char *q = (const char *)memchr(u, '?', (size_t)(sp2 - u));
    const char *pe = q ? q : sp2;
    if ((size_t)(pe - u) >= sizeof out->path || (q && (size_t)(sp2 - q - 1) >= sizeof out->query)) return -1;
    memcpy(out->path, u, (size_t)(pe - u));
    if (q) memcpy(out->query, q + 1, (size_t)(sp2 - q - 1));
    /* заголовки */
    char v[256];
    for (const char *s = le + 2; s < buf + end - 2;) {
        const char *e = (const char *)memchr(s, '\r', (size_t)(buf + end - s));
        if (!e || e == s) break;
        if (header_value(s, e, "upgrade", v, sizeof v) && contains_ci(v, "websocket")) out->upgrade = 1;
        header_value(s, e, "sec-websocket-key", out->key, sizeof out->key);
        s = e + 2;
    }
    return (int32_t)end;
}

/* ---- кадры -------------------------------------------------------------- */
int64_t bn_ws_parse_frame(uint8_t *buf, size_t len, size_t max_payload, bn_ws_frame *f)
{
    if (len < 2) return 0;
    if (buf[0] & 0x70) return -1;                       /* RSV1–3: расширений нет */
    if (!(buf[1] & 0x80)) return -1;                    /* кадр клиента обязан быть с маской */
    f->fin = buf[0] >> 7;
    f->opcode = buf[0] & 0x0F;
    uint64_t n = buf[1] & 0x7F;
    size_t h = 2;
    if (n == 126) {
        if (len < 4) return 0;
        n = (uint64_t)buf[2] << 8 | buf[3];
        h = 4;
    } else if (n == 127) {
        if (len < 10) return 0;
        n = 0;
        for (int i = 0; i < 8; ++i) n = n << 8 | buf[2 + i];
        h = 10;
    }
    if (n > max_payload) return -1;
    if (len < h + 4 + n) return 0;
    const uint8_t *m = buf + h;
    uint8_t *p = buf + h + 4;
    for (size_t i = 0; i < (size_t)n; ++i) p[i] ^= m[i & 3];
    f->payload = p;
    f->len = (size_t)n;
    return (int64_t)(h + 4 + n);
}

size_t bn_ws_frame_header(uint8_t out[10], int32_t opcode, size_t payload_len)
{
    out[0] = (uint8_t)(0x80 | (opcode & 0x0F));
    if (payload_len < 126) { out[1] = (uint8_t)payload_len; return 2; }
    if (payload_len < 65536) {
        out[1] = 126;
        out[2] = (uint8_t)(payload_len >> 8);
        out[3] = (uint8_t)payload_len;
        return 4;
    }
    out[1] = 127;
    const uint64_t n = (uint64_t)payload_len;
    for (int i = 0; i < 8; ++i) out[2 + i] = (uint8_t)(n >> (8 * (7 - i)));
    return 10;
}
