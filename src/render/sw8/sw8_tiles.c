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

static uint8_t ramp(int r, int s)
{
    if (s < 0) s = 0;
    if (s > 15) s = 15;
    return (uint8_t)(r * 16 + s);
}

typedef uint8_t (*tile_fn)(int u, int v);

static uint8_t t_brick(int u, int v)
{
    int row = v / 16, off = (row & 1) ? 16 : 0;
    int bu = (u + off) & 31, bv = v & 15;
    if (bu < 2 || bv < 2) return ramp(0, 6 + (int)(hash2((uint32_t)u, (uint32_t)v, 1) & 1));   /* шов */
    int brick = ((u + off) / 32) + row * 3;
    return ramp(1, 8 + (int)(hash2((uint32_t)brick, 0, 2) % 4) + (int)(hash2((uint32_t)u, (uint32_t)v, 3) % 3) - 1);
}

static uint8_t t_floor(int u, int v)
{
    if ((u & 31) == 0 || (v & 31) == 0) return ramp(12, 4);
    int tile = (u / 32) + (v / 32) * 2;
    return ramp(12, 9 + (int)(tile & 1) * 2 + (int)(hash2((uint32_t)u, (uint32_t)v, 4) % 2));
}

static uint8_t t_ceiling(int u, int v)
{
    if ((u & 15) == 0 || (v & 15) == 0) return ramp(14, 6);
    return ramp(14, 10 + (int)(hash2((uint32_t)u, (uint32_t)v, 5) % 2));
}

static uint8_t t_moss(int u, int v)
{
    uint32_t h = hash2((uint32_t)u / 2, (uint32_t)v / 2, 6);
    return ramp(5, 6 + (int)(h % 6));
}

static uint8_t t_sky(int u, int v)
{
    (void)u;
    return ramp(7, 15 - v / 6);
}

static uint8_t t_concrete(int u, int v)
{
    uint32_t h = hash2((uint32_t)u, (uint32_t)v, 7);
    int crack = ((u * 3 + v) % 61) == 0;
    return ramp(0, crack ? 5 : 9 + (int)(h % 3));
}

static uint8_t t_planks(int u, int v)
{
    int plank = u / 16;
    if ((u & 15) == 0) return ramp(12, 3);
    int grain = (int)(hash2((uint32_t)plank, (uint32_t)v / 4, 8) % 3);
    return ramp(11, 7 + grain + (plank & 1));
}

static uint8_t t_metal(int u, int v)
{
    int cu = u & 31, cv = v & 31;
    if ((cu == 4 || cu == 27) && (cv == 4 || cv == 27)) return ramp(14, 15);   /* заклёпки */
    if (cu == 0 || cv == 0) return ramp(14, 5);
    return ramp(14, 9 + ((u + v) & 1));
}

/* Тайл «F»: несимметричный знак — по нему видно отражения и поворот текстуры.
 * Буква F идёт сверху вниз по v и слева направо по u. */
static uint8_t t_letter_f(int u, int v)
{
    int in_stem = u >= 16 && u < 24 && v >= 8 && v < 56;
    int in_top  = u >= 16 && u < 48 && v >= 8 && v < 16;
    int in_mid  = u >= 16 && u < 40 && v >= 28 && v < 36;
    if (in_stem || in_top || in_mid) return BN_TC_WHITE;
    if (u == 0 || v == 0) return ramp(3, 12);                                    /* рамка: левый и верхний край */
    return ramp(8, 6 + ((u / 8 + v / 8) & 1) * 2);
}

int bn_tileset_make_test(bn_tileset *ts)
{
    static const tile_fn fns[] = { t_brick, t_floor, t_ceiling, t_moss, t_sky, t_concrete, t_planks, t_metal, t_letter_f };
    const int n = (int)(sizeof fns / sizeof fns[0]);
    const int wlog = 6, hlog = 6;                                            /* 64×64 */
    memset(ts, 0, sizeof *ts);
    ts->storage = (uint8_t *)malloc((size_t)n << (wlog + hlog));
    if (!ts->storage) return -1;
    for (int i = 0; i < n; ++i) {
        bn_tile *t = &ts->tiles[i];
        t->wlog = (uint8_t)wlog;
        t->hlog = (uint8_t)hlog;
        t->data = ts->storage + ((size_t)i << (wlog + hlog));
        for (int u = 0; u < (1 << wlog); ++u)
            for (int v = 0; v < (1 << hlog); ++v)
                t->data[(u << hlog) | v] = fns[i](u, v);
    }
    ts->count = n;
    return 0;
}

void bn_tileset_free(bn_tileset *ts)
{
    free(ts->storage);
    memset(ts, 0, sizeof *ts);
}

void bn_shadetab_make(bn_shadetab *st, const bn_palette *pal)
{
    for (int s = 0; s < BN_SHADES; ++s) {
        for (int c = 0; c < 256; ++c) {
            if (c >= BN_TC_ACCENT) { st->t[s][c] = (uint8_t)c; continue; }   /* fullbright и 255 (прозрачный) */
            int k = BN_SHADES - s;                                                       /* 32..1 */
            int r = pal->rgb[c][0] * k / BN_SHADES, g = pal->rgb[c][1] * k / BN_SHADES, b = pal->rgb[c][2] * k / BN_SHADES;
            int best = 0;
            int32_t bestd = INT32_MAX;
            for (int j = 0; j < BN_TC_ACCENT; ++j) {        /* только рампы: не уходим в «светящиеся» */
                int dr = pal->rgb[j][0] - r, dg = pal->rgb[j][1] - g, db = pal->rgb[j][2] - b;
                int32_t d = dr * dr * 3 + dg * dg * 4 + db * db * 2;   /* грубый перцептивный вес */
                if (d < bestd) { bestd = d; best = j; }
            }
            st->t[s][c] = (uint8_t)best;
        }
    }
}
