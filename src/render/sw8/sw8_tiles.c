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

#define T BN_PAL_TRANSPARENT

static int32_t sq(int32_t v) { return v * v; }
static int32_t in_circle(int32_t u, int32_t v, int32_t cu, int32_t cv, int32_t rad)
{
    return sq(u - cu) + sq(v - cv) <= sq(rad);
}

/* Решётка: прутья 4 px через 16 px, рамка; между прутьями — прозрачно. */
static uint8_t t_grate(int32_t u, int32_t v)
{
    int32_t bu = (u + 2) & 15, bv = (v + 2) & 15;
    if (u < 2 || v < 2 || u > 61 || v > 61) return P(METAL, 6);
    if (bu < 4) return P(METAL, 8 + (bu == 1));
    if (bv < 4) return P(METAL, 7 + (bv == 1));
    return T;
}

/* Стекло: светлая бирюза с бликами и рамкой (рисуется полупрозрачным). */
static uint8_t t_glass(int32_t u, int32_t v)
{
    if (u < 3 || v < 3 || u > 60 || v > 60) return P(METAL, 5);
    int32_t streak = ((u + v) & 31) < 3 || ((u + v + 9) & 63) < 2;
    return streak ? P(TEAL, 15) : P(TEAL, 11 + (int32_t)(hash2((uint32_t)u / 8, (uint32_t)v / 8, 31) & 1));
}

/* Зеркало: серебристый градиент (видно, только если зеркала выключены). */
static uint8_t t_mirror(int32_t u, int32_t v)
{
    (void)u;
    return P(METAL, 11 + v / 22);
}

/* Плакат: срезанные углы, фиолетовый фон, золотая стрелка вверх и «строки текста». */
static uint8_t t_poster(int32_t u, int32_t v)
{
    if (u + v < 8 || (63 - u) + v < 8 || u + (63 - v) < 6 || (63 - u) + (63 - v) < 6) return T;
    if (u < 2 || v < 2 || u > 61 || v > 61) return P(GRAY, 14);
    int32_t head = v >= 8 && v < 26 && (u - 32 < (v - 8)) && (32 - u < (v - 8));
    int32_t shaft = v >= 26 && v < 42 && u >= 26 && u < 38;
    if (head || shaft) return P(GOLD, 13);
    if (v >= 48 && v < 51 && u >= 10 && u < 54) return P(GRAY, 12);
    if (v >= 54 && v < 57 && u >= 10 && u < 40) return P(GRAY, 12);
    return P(PURPLE, 6 + ((u / 4 + v / 4) & 1));
}

/* Коврик: круг с кольцами, вне круга прозрачно; «верх» отмечен золотым треугольником. */
static uint8_t t_rug(int32_t u, int32_t v)
{
    int32_t d2 = sq(u - 32) + sq(v - 32);
    if (d2 > 30 * 30) return T;
    if (v < 14 && v > 6 && (u - 32 < v - 6) && (32 - u < v - 6)) return P(GOLD, 14);
    int32_t ring = 0;
    while ((ring + 1) * (ring + 1) * 36 <= d2) ++ring;
    return (ring & 1) ? P(BRICK, 7) : P(GOLD, 9);
}

/* Фонарь 32×64: светящаяся лампа (fullbright), столб, основание. */
static uint8_t t_lamp(int32_t u, int32_t v)
{
    if (in_circle(u, v, 16, 10, 4)) return (uint8_t)BN_PAL_FULLBRIGHT;            /* белый центр */
    if (in_circle(u, v, 16, 10, 8)) return (uint8_t)(BN_PAL_FULLBRIGHT + 1);      /* тёплый ореол */
    if (v >= 17 && v < 58 && u >= 14 && u < 18) return P(METAL, 7 + (u == 15));
    if (v >= 58 && u >= 8 && u < 24) return P(METAL, 5 + (v & 1));
    return T;
}

/* Бочка 32×64: цилиндр (ярче посередине), обручи, верхняя крышка. */
static uint8_t t_barrel(int32_t u, int32_t v)
{
    if (u < 3 || u > 28 || v < 18) return T;
    if (v < 24) return in_circle(u * 2, v * 6, 32, 126, 26) ? P(ORANGE, 4) : T;
    int32_t lit = 13 - sq(u - 13) / 16;
    if (v == 30 || v == 31 || v == 52 || v == 53) return P(METAL, lit - 3);
    return P(ORANGE, lit - (int32_t)(hash2((uint32_t)u, (uint32_t)v, 33) & 1));
}

/* «Часовой» 64×64, 5 кадров: 0 — анфас, 1 — ¾ анфас (смотрит вправо), 2 — профиль вправо,
 * 3 — ¾ спины, 4 — спина. Красные «глаза» и ствол показывают, куда он смотрит. */
static uint8_t sentry(int32_t frame, int32_t u, int32_t v)
{
    static const int32_t half_w[5] = { 16, 14, 10, 14, 16 };      /* полуширина корпуса */
    const int32_t hw = half_w[frame];
    const int32_t body = v >= 22 && v < 60 && u >= 32 - hw && u < 32 + hw;
    const int32_t head = in_circle(u, v, 32, 14, 9);
    const int32_t legs = v >= 56 && ((u >= 24 && u < 30) || (u >= 34 && u < 40));
    if (frame <= 2) {                                               /* лицо видно */
        static const int32_t eye_l[3] = { 27, 31, 37 }, eye_r[3] = { 37, 39, 99 };
        if (in_circle(u, v, eye_l[frame], 13, 2) || in_circle(u, v, eye_r[frame], 13, 2))
            return (uint8_t)(BN_PAL_FULLBRIGHT + 3);
        if (frame >= 1 && v >= 32 && v < 37 && u >= 32 + hw - 2 && u < 32 + hw + 4 * frame + 6) return P(METAL, 4);
    } else if (body && u >= 26 - (frame == 3) * 4 && u < 38 - (frame == 3) * 4 && v >= 26 && v < 46) {
        return P(KHAKI, 5);                                         /* ранец */
    }
    if (frame == 0 && in_circle(u, v, 32, 38, 3)) return (uint8_t)(BN_PAL_FULLBRIGHT + 9);   /* огонёк на груди */
    if (head) return P(STEEL, 10 - (u > 34) * 2);
    if (body) return P(STEEL, 9 - (u > 32 + hw / 2) * 2 + (v < 25));
    if (legs) return P(STEEL, 5);
    return T;
}
static uint8_t t_sentry0(int32_t u, int32_t v) { return sentry(0, u, v); }
static uint8_t t_sentry1(int32_t u, int32_t v) { return sentry(1, u, v); }
static uint8_t t_sentry2(int32_t u, int32_t v) { return sentry(2, u, v); }
static uint8_t t_sentry3(int32_t u, int32_t v) { return sentry(3, u, v); }
static uint8_t t_sentry4(int32_t u, int32_t v) { return sentry(4, u, v); }

/* Дерево 64×128: крона из кругов с «шумом» освещения, ствол. */
static uint8_t t_tree(int32_t u, int32_t v)
{
    if (v >= 84 && u >= 28 && u < 36) return P(WOOD, 4 + (u == 30) + (int32_t)(hash2(0, (uint32_t)v / 3, 34) & 1));
    int32_t crown = in_circle(u, v, 32, 54, 28) || in_circle(u, v, 18, 68, 15) || in_circle(u, v, 46, 68, 15) ||
                    in_circle(u, v, 32, 28, 20);
    if (!crown) return T;
    int32_t light = 9 - (u + v) / 32 + (int32_t)(hash2((uint32_t)u / 3, (uint32_t)v / 3, 35) % 3);
    return P(GREEN, light);
}

/* Прицел 16×16: светящийся крест с пустым центром. */
static uint8_t t_crosshair(int32_t u, int32_t v)
{
    int32_t on = ((u == 7 || u == 8) && (v < 6 || v > 9)) || ((v == 7 || v == 8) && (u < 6 || u > 9));
    return on ? (uint8_t)BN_PAL_FULLBRIGHT : T;
}

/* Экран 128×128 «нет сигнала»: цветные полосы и шум (камера перезаписывает его). */
static uint8_t t_viewscreen(int32_t u, int32_t v)
{
    if (v < 80) {
        static const int32_t bars[8] = { BN_RAMP_GRAY, BN_RAMP_GOLD, BN_RAMP_TEAL, BN_RAMP_GREEN,
                                         BN_RAMP_PURPLE, BN_RAMP_BRICK, BN_RAMP_SKY, BN_RAMP_EARTH };
        return bn_pal_index(bars[u / 16], 13);
    }
    return P(GRAY, 3 + (int32_t)(hash2((uint32_t)u, (uint32_t)v, 36) % 10));
}

/* Панель HUD 128×32: тёмная плашка с рамкой и тремя индикаторами. */
static uint8_t t_hud_panel(int32_t u, int32_t v)
{
    if (u < 2 || v < 2 || u > 125 || v > 29) return P(METAL, 12);
    if (v >= 10 && v < 22 && u >= 8 && u < 40) return (uint8_t)(BN_PAL_FULLBRIGHT + 4);
    if (v >= 10 && v < 22 && u >= 48 && u < 80) return (uint8_t)(BN_PAL_FULLBRIGHT + 10);
    if (v >= 10 && v < 22 && u >= 88 && u < 120) return (uint8_t)(BN_PAL_FULLBRIGHT + 5);
    return P(EARTH, 3);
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
    { t_grate,       6, 6, BN_TILE_MASKED, 0, 0 },
    { t_glass,       6, 6, 0, 0, 0 },
    { t_mirror,      6, 6, BN_TILE_MIRROR, 0, 0 },
    { t_poster,      6, 6, BN_TILE_MASKED, 0, 0 },
    { t_rug,         6, 6, BN_TILE_MASKED, 0, 0 },
    { t_lamp,        5, 6, BN_TILE_MASKED, 0, 0 },
    { t_barrel,      5, 6, BN_TILE_MASKED, 0, 0 },
    { t_sentry0,     6, 6, BN_TILE_MASKED | BN_TILE_ROT5, 0, 0 },
    { t_sentry1,     6, 6, BN_TILE_MASKED, 0, 0 },
    { t_sentry2,     6, 6, BN_TILE_MASKED, 0, 0 },
    { t_sentry3,     6, 6, BN_TILE_MASKED, 0, 0 },
    { t_sentry4,     6, 6, BN_TILE_MASKED, 0, 0 },
    { t_tree,        6, 7, BN_TILE_MASKED, 0, 0 },
    { t_crosshair,   4, 4, BN_TILE_MASKED, 0, 0 },
    { t_viewscreen,  7, 7, 0, 0, 0 },
    { t_hud_panel,   7, 5, 0, 0, 0 },
};

int bn_tileset_make_test(bn_tileset *ts)
{
    const int32_t n = (int32_t)(sizeof k_tiles / sizeof k_tiles[0]);
    _Static_assert(sizeof k_tiles / sizeof k_tiles[0] == BN_PIC_COUNT, "k_tiles и BN_PIC_* расходятся");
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
