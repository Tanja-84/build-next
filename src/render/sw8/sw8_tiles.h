/*
 * sw8_tiles.h — набор тайлов (текстур) и таблицы теней для SW8.
 *
 * Тайл хранится по столбцам, как в ART (BUILD-REFERENCE §4.2): пиксель (u, v) лежит в
 * data[(u << hlog) | v]. Стороны — степени двойки, поэтому повтор считается маской.
 * Индекс 255 — прозрачный (для масок, M3).
 *
 * До своего художественного набора (M3, tools/palgen и spritebake) тайлы генерируются
 * процедурно и детерминированно: кирпич, плитка, панели, бетон, доски, металл и тестовый
 * тайл «F» для проверки ориентации и отражений.
 *
 * Таблица теней: shade 0 — исходный цвет, 31 — почти чёрный. Индексы 240–254 —
 * «fullbright»: не темнеют, как светящиеся пиксели в Build.
 */
#ifndef BN_SW8_TILES_H
#define BN_SW8_TILES_H

#include <stdint.h>
#include "../palette.h"

#define BN_TILES_MAX   64
#define BN_SHADES      32

typedef struct {
    uint8_t  wlog, hlog;     /* ширина = 1 << wlog, высота = 1 << hlog */
    uint8_t *data;           /* по столбцам */
} bn_tile;

typedef struct {
    int32_t  count;
    bn_tile  tiles[BN_TILES_MAX];
    uint8_t *storage;
} bn_tileset;

typedef struct {
    uint8_t t[BN_SHADES][256];
} bn_shadetab;

/* Тестовые тайлы (номера = picnum по модулю count):
 * 0 кирпич, 1 плитка пола, 2 панели потолка, 3 мох, 4 небо, 5 бетон, 6 доски,
 * 7 металл, 8 тестовый «F» (ориентация). 0 — успех. */
int  bn_tileset_make_test(bn_tileset *ts);
void bn_tileset_free(bn_tileset *ts);

static inline const bn_tile *bn_tileset_get(const bn_tileset *ts, int32_t picnum)
{
    return &ts->tiles[(uint32_t)picnum % (uint32_t)ts->count];
}

/* Таблица теней для палитры: ближайший цвет палитры к rgb·(32−shade)/32. */
void bn_shadetab_make(bn_shadetab *st, const bn_palette *pal);

#endif /* BN_SW8_TILES_H */
