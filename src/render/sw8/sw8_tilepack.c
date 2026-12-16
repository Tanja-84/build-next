/*
 * sw8_tilepack.c — пакеты тайлов BNTILES (формат — docs/formats/BNTILES.md, M6).
 *
 * Little-endian, побайтно (bn_buf): "BNTILES\0", u32 версия (1), u32 first, u32 count,
 * u32 флаги (0); count заголовков по 8 байт (wlog, hlog, flags u16, xoff, yoff, present,
 * резерв); пиксели присутствующих тайлов подряд, по столбцам, как в наборе; в конце u64 —
 * FNV-1a всего предыдущего (повреждённый файл не загружается).
 *
 * Флаг пакета 1 (BN_TILEPACK_RLE, DEVLOG #056): пиксели каждого тайла — u32 размер и затем по столбцам
 * участки непрозрачных пикселей (u16 начало, u16 длина, байты), столбец кончается u16 0xFFFF; остальное — 255.
 * Кадры оружия и врагов на ¾ прозрачны: пакет втрое-вчетверо меньше (браузер качает его до запуска).
 *
 * Флаг пакета 2 (BN_TILEPACK_LZ, DEVLOG #058): всё после заголовка сжато — u32 исходный размер, затем
 * последовательности: байт-метка (старшие 4 бита — литералов, младшие — длина повтора − 4; 15 — продолжение
 * байтами, пока 255), литералы, u16 смещение повтора (1…65535) и сам повтор (может перекрываться). Последняя
 * последовательность — только литералы (повтора нет). Распаковка проверяет каждую границу.
 *
 * Загрузка «всё или ничего»: сначала полная проверка, потом замена тайлов. Код целочисленный
 * (проверяется sim_purity): одинаковые тайлы — одинаковый кадр на native и wasm.
 */
#include "sw8_tiles.h"
#include "core/bn_hash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK_VERSION 1u
#define HEADER_BYTES 24u
#define ENTRY_BYTES  8u
#define KNOWN_FLAGS  (BN_TILE_ROT5 | BN_TILE_MIRROR | BN_TILE_MASKED | BN_TILE_ROT8 | BN_TILE_HUD)

static const uint8_t k_magic[8] = { 'B', 'N', 'T', 'I', 'L', 'E', 'S', 0 };

/* ошибка: текст в err, выход с −1 (формат — литерал, его проверяет компилятор) */
#define FAIL(...) do { if (err && errlen) snprintf(err, errlen, __VA_ARGS__); return -1; } while (0)

typedef struct { uint8_t wlog, hlog, present; uint16_t flags; int8_t xoff, yoff; } entry;

#define LZ_MIN    4u
#define LZ_RAWMAX (256u << 20)        /* распакованное — не больше 256 МБ (пакет на 4096 тайлов 1024² не нужен) */

/* LZ (BN_TILEPACK_LZ): src[0…n) → out[0…raw). 0 — успех и выход ровно raw байтов. */
static int lz_unpack(const uint8_t *src, size_t n, uint8_t *out, size_t raw)
{
    size_t i = 0, o = 0;
    for (;;) {
        if (i >= n) return -1;
        const uint8_t tok = src[i++];
        size_t lit = tok >> 4;
        if (lit == 15) {
            uint8_t c;
            do { if (i >= n) return -1; c = src[i++]; lit += c; } while (c == 255 && lit <= raw);
        }
        if (lit > n - i || lit > raw - o) return -1;
        memcpy(out + o, src + i, lit);
        i += lit; o += lit;
        if (i == n) return o == raw ? 0 : -1;               /* последняя: без повтора */
        if (n - i < 2) return -1;
        const size_t off = (size_t)src[i] | (size_t)src[i + 1] << 8;
        i += 2;
        size_t len = (size_t)(tok & 15u);
        if (len == 15) {
            uint8_t c;
            do { if (i >= n) return -1; c = src[i++]; len += c; } while (c == 255 && len <= raw);
        }
        len += LZ_MIN;
        if (off == 0 || off > o || len > raw - o) return -1;
        for (size_t k = 0; k < len; ++k) out[o + k] = out[o - off + k];   /* перекрытие — повтор узора */
        o += len;
    }
}

static int load_body(bn_tileset *ts, uint32_t first, uint32_t count, uint32_t flags, bn_rbuf b, char *err, size_t errlen);

int bn_tileset_load_pack(bn_tileset *ts, const void *data, size_t size, char *err, size_t errlen)
{
    const uint8_t *bytes = (const uint8_t *)data;
    if (err && errlen) err[0] = '\0';
    if (size < HEADER_BYTES + 8 || memcmp(bytes, k_magic, 8) != 0) FAIL("not a BNTILES pack");
    uint64_t want = 0;
    for (int i = 7; i >= 0; --i) want = (want << 8) | bytes[size - 8 + (size_t)i];
    if (bn_hash_bytes(BN_HASH_INIT, bytes, size - 8) != want) FAIL("checksum mismatch: the pack is damaged");
    bn_rbuf b;
    bn_rbuf_init(&b, bytes, size - 8);
    bn_rbuf_skip(&b, 8);
    const uint32_t version = bn_rbuf_u32(&b), first = bn_rbuf_u32(&b), count = bn_rbuf_u32(&b), flags = bn_rbuf_u32(&b);
    if (version != PACK_VERSION) FAIL("unsupported BNTILES version %ld", (long)version);
    if (flags & ~(uint32_t)(BN_TILEPACK_RLE | BN_TILEPACK_LZ)) FAIL("unknown pack flags 0x%lx", (long)flags);
    if (count == 0 || first >= BN_TILES_MAX || count > BN_TILES_MAX - first)
        FAIL("tile range %ld..+%ld is outside 0..4095", (long)first, (long)count);
    if (ts->npacks >= BN_TILE_PACKS_MAX) FAIL("too many packs (max %ld)", (long)BN_TILE_PACKS_MAX);
    if (!(flags & BN_TILEPACK_LZ)) return load_body(ts, first, count, flags, b, err, errlen);
    const uint32_t raw = bn_rbuf_u32(&b);
    if (b.failed || raw > LZ_RAWMAX || raw < count * ENTRY_BYTES) FAIL("bad LZ size");
    uint8_t *buf = (uint8_t *)malloc(raw ? raw : 1);
    if (!buf) FAIL("out of memory");
    const size_t n = bn_rbuf_left(&b);
    if (lz_unpack(bytes + (size - 8 - n), n, buf, raw) != 0) { free(buf); FAIL("bad LZ data: the pack is damaged"); }
    bn_rbuf body;
    bn_rbuf_init(&body, buf, raw);
    const int r = load_body(ts, first, count, flags, body, err, errlen);
    free(buf);
    return r;
}

/* Таблица тайлов и пиксели (после заголовка; у BN_TILEPACK_LZ — распакованные). */
static int load_body(bn_tileset *ts, uint32_t first, uint32_t count, uint32_t flags, bn_rbuf b, char *err, size_t errlen)
{
    const int rle = (flags & BN_TILEPACK_RLE) != 0;
    if (bn_rbuf_left(&b) < (size_t)count * ENTRY_BYTES) FAIL("truncated tile table");

    entry *e = (entry *)calloc(count, sizeof *e);
    if (!e) FAIL("out of memory");
    size_t total = 0;
    const int32_t end = (int32_t)(first + count), new_count = end > ts->count ? end : ts->count;
    for (uint32_t i = 0; i < count; ++i) {
        e[i].wlog = bn_rbuf_u8(&b);
        e[i].hlog = bn_rbuf_u8(&b);
        e[i].flags = bn_rbuf_u16(&b);
        e[i].xoff = bn_rbuf_i8(&b);
        e[i].yoff = bn_rbuf_i8(&b);
        e[i].present = bn_rbuf_u8(&b);
        const uint8_t reserved = bn_rbuf_u8(&b);
        const long pic = (long)(first + i);
        if (e[i].present > 1 || reserved != 0) { free(e); FAIL("tile %ld: bad entry", pic); }
        if (!e[i].present) continue;
        if (e[i].wlog > BN_TILE_LOG_MAX || e[i].hlog > BN_TILE_LOG_MAX) { free(e); FAIL("tile %ld: side over 1024", pic); }
        const long fl = (long)e[i].flags;
        if (fl & ~(long)KNOWN_FLAGS) { free(e); FAIL("tile %ld: unknown flags 0x%lx", pic, fl); }
        const int32_t frames = (e[i].flags & BN_TILE_ROT8) ? 8 : (e[i].flags & BN_TILE_ROT5) ? 5 : 1;
        if ((int32_t)(first + i) + frames > new_count) { free(e); FAIL("tile %ld: rotation frames run past the last tile", pic); }
        total += (size_t)1 << (e[i].wlog + e[i].hlog);
    }
    if (b.failed || (!rle && bn_rbuf_left(&b) != total)) { free(e); FAIL("pixel data size mismatch"); }
    uint8_t *store = (uint8_t *)malloc(total ? total : 1);
    if (!store) { free(e); FAIL("out of memory"); }
    if (!rle) {
        bn_rbuf_bytes(&b, store, total);
    } else {                                    /* участки по столбцам; всё, что вне них, — прозрачное */
        memset(store, 255, total);
        size_t at = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (!e[i].present) continue;
            const uint32_t w = 1u << e[i].wlog, h = 1u << e[i].hlog, csize = bn_rbuf_u32(&b);
            if (b.failed || bn_rbuf_left(&b) < csize) { free(store); free(e); FAIL("tile %ld: truncated pixels", (long)(first + i)); }
            const size_t left0 = bn_rbuf_left(&b);
            for (uint32_t u = 0; u < w && !b.failed; ++u) {
                uint32_t prev = 0;
                for (;;) {
                    const uint32_t v0 = bn_rbuf_u16(&b);
                    if (b.failed || v0 == 0xFFFFu) break;
                    const uint32_t n = bn_rbuf_u16(&b);
                    if (b.failed || v0 < prev || n == 0 || v0 + n > h) { free(store); free(e); FAIL("tile %ld: bad span", (long)(first + i)); }
                    bn_rbuf_bytes(&b, store + at + ((size_t)u << e[i].hlog) + v0, n);
                    prev = v0 + n;
                }
            }
            if (b.failed || left0 - bn_rbuf_left(&b) != csize) { free(store); free(e); FAIL("tile %ld: pixel size mismatch", (long)(first + i)); }
            at += (size_t)w << e[i].hlog;
        }
        if (bn_rbuf_left(&b) != 0) { free(store); free(e); FAIL("pixel data size mismatch"); }
    }

    /* применить: пропуски — «нет арта» (тайл тестовой буквы F набора до пакета; в пустом наборе — пусто) */
    bn_tile missing;
    memset(&missing, 0, sizeof missing);
    if (ts->count > BN_PIC_TEST_F) missing = ts->tiles[BN_PIC_TEST_F];
    for (int32_t i = ts->count; i < (int32_t)first; ++i) ts->tiles[i] = missing;
    size_t at = 0;
    for (uint32_t i = 0; i < count; ++i) {
        bn_tile *t = &ts->tiles[first + i];
        if (!e[i].present) {
            if ((int32_t)(first + i) >= ts->count) *t = missing;
            continue;
        }
        t->wlog = e[i].wlog;
        t->hlog = e[i].hlog;
        t->flags = e[i].flags;
        t->xoff = e[i].xoff;
        t->yoff = e[i].yoff;
        t->data = store + at;
        at += (size_t)1 << (e[i].wlog + e[i].hlog);
    }
    ts->count = new_count;
    ts->packs[ts->npacks++] = store;
    free(e);
    return 0;
}

int bn_tilepack_write(const bn_tile *tiles, int32_t first, int32_t count, bn_wbuf *out)
{
    return bn_tilepack_write_ex(tiles, first, count, 0, out);
}

/* пиксели тайла участками по столбцам (BN_TILEPACK_RLE) */
static void write_rle(const bn_tile *t, bn_wbuf *out)
{
    const uint32_t w = 1u << t->wlog, h = 1u << t->hlog;
    const size_t at = out->size;
    bn_wbuf_u32(out, 0);                                   /* размер — ниже */
    for (uint32_t u = 0; u < w; ++u) {
        const uint8_t *c = t->data + ((size_t)u << t->hlog);
        for (uint32_t v = 0; v < h;) {
            if (c[v] == 255) { ++v; continue; }
            uint32_t n = 0;
            while (v + n < h && c[v + n] != 255) ++n;
            bn_wbuf_u16(out, (uint16_t)v);
            bn_wbuf_u16(out, (uint16_t)n);
            bn_wbuf_bytes(out, c + v, n);
            v += n;
        }
        bn_wbuf_u16(out, 0xFFFFu);
    }
    if (out->failed) return;
    const uint32_t csize = (uint32_t)(out->size - at - 4);
    for (int k = 0; k < 4; ++k) out->data[at + (size_t)k] = (uint8_t)(csize >> (8 * k));
}

/* LZ (BN_TILEPACK_LZ): жадный поиск самого длинного повтора по цепочкам 4-байтовых хэшей (окно 64 КБ, до 256
 * звеньев) с «ленивым» шагом: если со следующего байта повтор длиннее — этот байт уходит в литералы. */
#define LZ_HBITS 16
#define LZ_WIN   65535u
#define LZ_DEPTH 256

static uint32_t lz_hash(const uint8_t *p) { return ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) * 2654435761u >> (32 - LZ_HBITS); }

static void lz_len(bn_wbuf *out, size_t v)
{
    while (v >= 255) { bn_wbuf_u8(out, 255); v -= 255; }
    bn_wbuf_u8(out, (uint8_t)v);
}

static void lz_seq(bn_wbuf *out, const uint8_t *lit, size_t nlit, size_t off, size_t mlen)
{
    const size_t ml = mlen ? mlen - LZ_MIN : 0;
    bn_wbuf_u8(out, (uint8_t)((nlit < 15 ? nlit : 15) << 4 | (ml < 15 ? ml : 15)));
    if (nlit >= 15) lz_len(out, nlit - 15);
    bn_wbuf_bytes(out, lit, nlit);
    if (!mlen) return;
    bn_wbuf_u8(out, (uint8_t)off);
    bn_wbuf_u8(out, (uint8_t)(off >> 8));
    if (ml >= 15) lz_len(out, ml - 15);
}

/* самый длинный повтор для позиции i (длина, смещение в *off); 0 — нет */
static size_t lz_find(const uint8_t *d, size_t n, size_t i, const int32_t *head, const int32_t *prev, size_t *off)
{
    if (i + LZ_MIN > n) return 0;
    size_t best = 0;
    int32_t c = head[lz_hash(d + i)];
    for (int depth = 0; c >= 0 && depth < LZ_DEPTH; ++depth) {
        const size_t j = (size_t)c;
        if (i - j > LZ_WIN) break;
        if (d[j + best] == d[i + best]) {
            size_t l = 0;
            while (i + l < n && d[j + l] == d[i + l]) ++l;
            if (l > best) { best = l; *off = i - j; if (i + l == n) break; }
        }
        c = prev[j & LZ_WIN];
    }
    return best >= LZ_MIN ? best : 0;
}

static int lz_pack(const uint8_t *d, size_t n, bn_wbuf *out)
{
    int32_t *head = (int32_t *)malloc(sizeof(int32_t) << LZ_HBITS), *prev = (int32_t *)malloc(sizeof(int32_t) * (LZ_WIN + 1));
    if (!head || !prev) { free(head); free(prev); return -1; }
    for (size_t k = 0; k < ((size_t)1 << LZ_HBITS); ++k) head[k] = -1;
    size_t i = 0, lit0 = 0;
#define LZ_INSERT(p) do { if ((p) + LZ_MIN <= n) { const uint32_t h_ = lz_hash(d + (p)); prev[(p) & LZ_WIN] = head[h_]; head[h_] = (int32_t)(p); } } while (0)
    while (i < n) {
        size_t off = 0, off2 = 0;
        const size_t len = lz_find(d, n, i, head, prev, &off);
        if (!len) { LZ_INSERT(i); ++i; continue; }
        LZ_INSERT(i);
        const size_t len2 = lz_find(d, n, i + 1, head, prev, &off2);
        if (len2 > len + 1) { ++i; continue; }               /* ленивый шаг: со следующего байта лучше */
        lz_seq(out, d + lit0, i - lit0, off, len);
        for (size_t k = 1; k < len; ++k) LZ_INSERT(i + k);
        i += len;
        lit0 = i;
    }
#undef LZ_INSERT
    lz_seq(out, d + lit0, n - lit0, 0, 0);                  /* последняя: только литералы (может быть пустой) */
    free(head); free(prev);
    return out->failed ? -1 : 0;
}

int bn_tilepack_write_ex(const bn_tile *tiles, int32_t first, int32_t count, uint32_t flags, bn_wbuf *out)
{
    if (first < 0 || count <= 0 || first >= BN_TILES_MAX || count > BN_TILES_MAX - first) return -1;
    if (flags & ~(uint32_t)(BN_TILEPACK_RLE | BN_TILEPACK_LZ)) return -1;
    if (flags & BN_TILEPACK_LZ) {                           /* тело без LZ — во временный буфер, затем сжатое */
        bn_wbuf plain;
        bn_wbuf_init(&plain);
        if (bn_tilepack_write_ex(tiles, first, count, flags & ~(uint32_t)BN_TILEPACK_LZ, &plain) != 0) { bn_wbuf_free(&plain); return -1; }
        const size_t body = plain.size - HEADER_BYTES - 8;
        const size_t start = out->size;
        bn_wbuf_bytes(out, k_magic, 8);
        bn_wbuf_u32(out, PACK_VERSION);
        bn_wbuf_u32(out, (uint32_t)first);
        bn_wbuf_u32(out, (uint32_t)count);
        bn_wbuf_u32(out, flags);
        bn_wbuf_u32(out, (uint32_t)body);
        const int r = body <= LZ_RAWMAX ? lz_pack(plain.data + HEADER_BYTES, body, out) : -1;
        bn_wbuf_free(&plain);
        if (r != 0 || out->failed) return -1;
        const uint64_t h = bn_hash_bytes(BN_HASH_INIT, out->data + start, out->size - start);
        bn_wbuf_u32(out, (uint32_t)h);
        bn_wbuf_u32(out, (uint32_t)(h >> 32));
        return out->failed ? -1 : 0;
    }
    const size_t start = out->size;
    bn_wbuf_bytes(out, k_magic, 8);
    bn_wbuf_u32(out, PACK_VERSION);
    bn_wbuf_u32(out, (uint32_t)first);
    bn_wbuf_u32(out, (uint32_t)count);
    bn_wbuf_u32(out, flags);
    for (int32_t i = 0; i < count; ++i) {
        const bn_tile *t = &tiles[i];
        const int present = t->data != NULL;
        if (present && (t->wlog > BN_TILE_LOG_MAX || t->hlog > BN_TILE_LOG_MAX || (t->flags & ~KNOWN_FLAGS))) return -1;
        bn_wbuf_u8(out, present ? t->wlog : 0);
        bn_wbuf_u8(out, present ? t->hlog : 0);
        bn_wbuf_u16(out, present ? t->flags : 0);
        bn_wbuf_u8(out, (uint8_t)(present ? t->xoff : 0));
        bn_wbuf_u8(out, (uint8_t)(present ? t->yoff : 0));
        bn_wbuf_u8(out, (uint8_t)present);
        bn_wbuf_u8(out, 0);
    }
    for (int32_t i = 0; i < count; ++i) {
        if (!tiles[i].data) continue;
        if (flags & BN_TILEPACK_RLE) write_rle(&tiles[i], out);
        else bn_wbuf_bytes(out, tiles[i].data, (size_t)1 << (tiles[i].wlog + tiles[i].hlog));
    }
    if (out->failed) return -1;
    const uint64_t h = bn_hash_bytes(BN_HASH_INIT, out->data + start, out->size - start);
    bn_wbuf_u32(out, (uint32_t)h);
    bn_wbuf_u32(out, (uint32_t)(h >> 32));
    return out->failed ? -1 : 0;
}
