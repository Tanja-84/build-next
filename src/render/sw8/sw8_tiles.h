/*
 * sw8_tiles.h — набор тайлов (текстур и спрайтов) SW8.
 *
 * Тайл хранится по столбцам, как в ART (BUILD-REFERENCE §4.2): пиксель (u, v) лежит в
 * data[(u << hlog) | v]. Стороны — степени двойки, поэтому повтор считается маской.
 * Индекс 255 — прозрачный (маски, спрайты).
 *
 * Метаданные — аналог picanm Build: смещение точки привязки спрайта (xoff, yoff) и флаги:
 *   BN_TILE_ROT5   — тайл и следующие 4 — кадры «8 направлений» (5 кадров + отражение);
 *   BN_TILE_MIRROR — стена с этим тайлом рисуется как зеркало (как MIRROR в Duke3D);
 *   BN_TILE_MASKED — в тайле есть прозрачные пиксели (справочно).
 *
 * До своего художественного набора (M6, контент-пайплайн) тайлы генерируются процедурно и
 * детерминированно в цветах базовой палитры (sw8_pal.h). Номера закреплены в BN_PIC_*:
 * карты и тесты ссылаются на них.
 */
#ifndef BN_SW8_TILES_H
#define BN_SW8_TILES_H

#include <stdint.h>
#include "sw8_pal.h"

#define BN_TILES_MAX   64

#define BN_TILE_ROT5   (1u << 0)
#define BN_TILE_MIRROR (1u << 1)
#define BN_TILE_MASKED (1u << 2)

/* Номера тайлов тестового набора. */
enum {
    BN_PIC_BRICK = 0, BN_PIC_FLOOR_TILE = 1, BN_PIC_CEIL_PANEL = 2, BN_PIC_MOSS = 3,
    BN_PIC_SKY = 4,                 /* панорама 256×128 */
    BN_PIC_CONCRETE = 5, BN_PIC_PLANKS = 6, BN_PIC_METAL = 7, BN_PIC_TEST_F = 8,
    BN_PIC_TEST_COUNT_M2 = 9
};

typedef struct {
    uint8_t  wlog, hlog;     /* ширина = 1 << wlog, высота = 1 << hlog */
    uint16_t flags;          /* BN_TILE_* */
    int8_t   xoff, yoff;     /* смещение точки привязки спрайта, пиксели тайла */
    uint8_t *data;           /* по столбцам */
} bn_tile;

typedef struct {
    int32_t  count;
    bn_tile  tiles[BN_TILES_MAX];
    uint8_t *storage;
} bn_tileset;

/* Тестовые тайлы (номера BN_PIC_*). 0 — успех. */
int  bn_tileset_make_test(bn_tileset *ts);
void bn_tileset_free(bn_tileset *ts);

static inline const bn_tile *bn_tileset_get(const bn_tileset *ts, int32_t picnum)
{
    return &ts->tiles[(uint32_t)picnum % (uint32_t)ts->count];
}

#endif /* BN_SW8_TILES_H */
