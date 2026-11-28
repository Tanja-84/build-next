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
#include "core/bn_angle.h"

#define BN_TILES_MAX   64

#define BN_TILE_ROT5   (1u << 0)
#define BN_TILE_MIRROR (1u << 1)
#define BN_TILE_MASKED (1u << 2)

/* Номера тайлов тестового набора. */
enum {
    BN_PIC_BRICK = 0, BN_PIC_FLOOR_TILE = 1, BN_PIC_CEIL_PANEL = 2, BN_PIC_MOSS = 3,
    BN_PIC_SKY = 4,                 /* панорама 256×128 */
    BN_PIC_CONCRETE = 5, BN_PIC_PLANKS = 6, BN_PIC_METAL = 7, BN_PIC_TEST_F = 8,
    /* M3: маски и спрайты */
    BN_PIC_GRATE = 9,               /* решётка: маскированная стена с дырами */
    BN_PIC_GLASS = 10,              /* стекло: для прозрачной маскированной стены */
    BN_PIC_MIRROR = 11,             /* зеркало (BN_TILE_MIRROR) */
    BN_PIC_POSTER = 12,             /* плакат: спрайт-стена */
    BN_PIC_RUG = 13,                /* коврик: спрайт-пол */
    BN_PIC_LAMP = 14,               /* фонарь 32×64, светящаяся лампа */
    BN_PIC_BARREL = 15,             /* бочка 32×64 */
    BN_PIC_SENTRY = 16,             /* «часовой»: 16..20 — 5 кадров на 8 направлений (ROT5) */
    BN_PIC_TREE = 21,               /* дерево 64×128 */
    BN_PIC_CROSSHAIR = 22,          /* прицел 16×16 (HUD) */
    BN_PIC_VIEWSCREEN = 23,         /* экран 128×128: сюда рисует камера (M3) */
    BN_PIC_HUD_PANEL = 24,          /* панель HUD 128×32 */
    BN_PIC_COUNT = 25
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
/* Кадр «8 направлений» для тайла ROT5: угол от спрайта к камере view и направление
 * спрайта ang → номер кадра 0..4 (0 — анфас, 2 — профиль, 4 — спина), *flip — отразить. */
static inline int32_t bn_tile_rot_frame(bn_angle view, bn_angle ang, int *flip)
{
    uint32_t k = ((uint32_t)(view - ang) + 0x10000000u) >> 29;
    *flip = k > 4;
    return (int32_t)(k > 4 ? 8 - k : k);
}
void bn_tileset_free(bn_tileset *ts);

static inline const bn_tile *bn_tileset_get(const bn_tileset *ts, int32_t picnum)
{
    return &ts->tiles[(uint32_t)picnum % (uint32_t)ts->count];
}

#endif /* BN_SW8_TILES_H */
