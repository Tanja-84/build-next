#include "sw8_tiles.h"
#include <stdlib.h>
#include <string.h>

/* Детерминированный «шум»: хэш координат (без ГПСЧ с состоянием). */
static uint32_t hash2(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 0x9E3779B1u ^ (y + 0x7F4A7C15u) * 0x85EBCA77u ^ seed * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}

/* Гладкий периодический шум 0..255: решётка с шагом cell, период period по u. */
static int32_t smooth_noise(int32_t u, int32_t cell, int32_t period, uint32_t seed)
{
    int32_t i0 = u / cell, f = u % cell;
    int32_t n = period / cell;
    int32_t a = (int32_t)(hash2((uint32_t)(i0 % n), 0, seed) & 255u);
    int32_t b = (int32_t)(hash2((uint32_t)((i0 + 1) % n), 0, seed) & 255u);
    return a + (b - a) * f / cell;
}

#define P(ramp, s) bn_pal_index(BN_RAMP_##ramp, (s))

typedef uint8_t (*tile_fn)(int32_t u, int32_t v);

static uint8_t t_brick(int32_t u, int32_t v)
{
    int32_t row = v / 16, off = (row & 1) ? 16 : 0;
    int32_t bu = (u + off) & 31, bv = v & 15;
    if (bu < 2 || bv < 2) return P(CONCRETE, 7 + (int32_t)(hash2((uint32_t)u, (uint32_t)v, 1) & 1));   /* шов */
    int32_t brick = ((u + off) / 32) + row * 3;
    return P(BRICK, 8 + (int32_t)(hash2((uint32_t)brick, 0, 2) % 4) + (int32_t)(hash2((uint32_t)u, (uint32_t)v, 3) % 3) - 1);
}

static uint8_t t_floor(int32_t u, int32_t v)
{
    if ((u & 31) == 0 || (v & 31) == 0) return P(WOOD, 3);
    int32_t tile = (u / 32) + (v / 32) * 2;
    return P(WOOD, 8 + (tile & 1) * 2 + (int32_t)(hash2((uint32_t)u, (uint32_t)v, 4) % 2));
}

static uint8_t t_ceiling(int32_t u, int32_t v)
{
    if ((u & 15) == 0 || (v & 15) == 0) return P(STEEL, 5);
    return P(STEEL, 10 + (int32_t)(hash2((uint32_t)u, (uint32_t)v, 5) % 2));
}

static uint8_t t_moss(int32_t u, int32_t v)
{
    uint32_t h = hash2((uint32_t)u / 2, (uint32_t)v / 2, 6);
    return P(GREEN, 6 + (int32_t)(h % 6));
}

/* Небо 256×128: строка 64 — горизонт. Сверху вниз: глубокая синева → светлая дымка,
 * облака, силуэт гор (период 256 по u, без шва), ниже горизонта — тёмная дымка. */
static uint8_t t_sky(int32_t u, int32_t v)
{
    int32_t ridge = 40 + smooth_noise(u, 32, 256, 21) / 16 + smooth_noise(u, 8, 256, 22) / 48;
    if (v >= 64) return P(STEEL, 3 - (v - 64) / 24);
    if (v >= ridge) return P(PURPLE, 3 + (int32_t)((hash2((uint32_t)u / 3, (uint32_t)v / 3, 23) & 1)) + (v - ridge) / 10);
    int32_t cloud = smooth_noise(u, 32, 256, 24) + smooth_noise(u, 16, 256, 25) / 2 - (v - 24) * (v - 24) / 4;
    if (v > 10 && v < 38 && cloud > 230) return P(GRAY, 13 + (cloud > 270));
    return P(SKY, 6 + v / 8);
}

static uint8_t t_concrete(int32_t u, int32_t v)
{
    uint32_t h = hash2((uint32_t)u, (uint32_t)v, 7);
    int32_t crack = ((u * 3 + v) % 61) == 0;
    return P(CONCRETE, crack ? 5 : 9 + (int32_t)(h % 3));
}

static uint8_t t_planks(int32_t u, int32_t v)
{
    int32_t plank = u / 16;
    if ((u & 15) == 0) return P(WOOD, 2);
    int32_t grain = (int32_t)(hash2((uint32_t)plank, (uint32_t)v / 4, 8) % 3);
    return P(WOOD, 7 + grain + (plank & 1));
}

static uint8_t t_metal(int32_t u, int32_t v)
{
    int32_t cu = u & 31, cv = v & 31;
    if ((cu == 4 || cu == 27) && (cv == 4 || cv == 27)) return P(METAL, 15);   /* заклёпки */
    if (cu == 0 || cv == 0) return P(METAL, 5);
    return P(METAL, 9 + ((u + v) & 1));
}

/* Тайл «F»: несимметричный знак — по нему видно отражения и поворот текстуры.
 * Буква F идёт сверху вниз по v и слева направо по u. */
static uint8_t t_letter_f(int32_t u, int32_t v)
{
    int32_t in_stem = u >= 16 && u < 24 && v >= 8 && v < 56;
    int32_t in_top  = u >= 16 && u < 48 && v >= 8 && v < 16;
    int32_t in_mid  = u >= 16 && u < 40 && v >= 28 && v < 36;
    if (in_stem || in_top || in_mid) return P(GRAY, 15);
    if (u == 0 || v == 0) return P(GOLD, 12);                                    /* рамка: левый и верхний край */
    return P(STEEL, 6 + ((u / 8 + v / 8) & 1) * 2);
}

typedef struct {
    tile_fn  fn;
    uint8_t  wlog, hlog;
    uint16_t flags;
    int8_t   xoff, yoff;
} tile_def;

static const tile_def k_tiles[] = {
    { t_brick,    6, 6, 0, 0, 0 },
    { t_floor,    6, 6, 0, 0, 0 },
    { t_ceiling,  6, 6, 0, 0, 0 },
    { t_moss,     6, 6, 0, 0, 0 },
    { t_sky,      8, 7, 0, 0, 0 },
    { t_concrete, 6, 6, 0, 0, 0 },
    { t_planks,   6, 6, 0, 0, 0 },
    { t_metal,    6, 6, 0, 0, 0 },
    { t_letter_f, 6, 6, 0, 0, 0 },
};

int bn_tileset_make_test(bn_tileset *ts)
{
    const int32_t n = (int32_t)(sizeof k_tiles / sizeof k_tiles[0]);
    size_t total = 0;
    for (int32_t i = 0; i < n; ++i) total += (size_t)1 << (k_tiles[i].wlog + k_tiles[i].hlog);
    memset(ts, 0, sizeof *ts);
    ts->storage = (uint8_t *)malloc(total);
    if (!ts->storage) return -1;
    size_t at = 0;
    for (int32_t i = 0; i < n; ++i) {
        const tile_def *d = &k_tiles[i];
        bn_tile *t = &ts->tiles[i];
        t->wlog = d->wlog;
        t->hlog = d->hlog;
        t->flags = d->flags;
        t->xoff = d->xoff;
        t->yoff = d->yoff;
        t->data = ts->storage + at;
        at += (size_t)1 << (d->wlog + d->hlog);
        for (int32_t u = 0; u < (1 << d->wlog); ++u)
            for (int32_t v = 0; v < (1 << d->hlog); ++v)
                t->data[(u << d->hlog) | v] = d->fn(u, v);
    }
    ts->count = n;
    return 0;
}

void bn_tileset_free(bn_tileset *ts)
{
    free(ts->storage);
    memset(ts, 0, sizeof *ts);
}
