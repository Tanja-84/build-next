/*
 * sw8_render.h — 3D-вид программного рендера SW8 (M2, ADR-0005, spec v2 §4.1–4.2).
 *
 * Фронтенд bn_vis выдаёт bunches «спереди назад», бэкенд рисует их по колонкам:
 *   - окклюзия: для каждой колонки открытый диапазон строк [umost, dmost];
 *   - глухая стена — текстурированная колонка, после неё колонка закрыта;
 *   - портал — верхняя и нижняя «ступени», окно сужается, сосед сканируется;
 *   - пол и потолок — диапазоны колонок переводятся в горизонтальные строки
 *     с точной перспективой (одна глубина и одна тень на строку);
 *   - наклонные пол и потолок — точная перспектива на каждый пиксель (1/глубина линейна по
 *     экрану), выравнивание по первой стене (BN_PLANE_ALIGN) с растяжением вдоль наклона;
 *   - небо (BN_PLANE_PARALLAX) — цилиндр: тайл 4 раза по кругу, угол колонки точный;
 *   - зеркала (тайл с BN_TILE_MIRROR на глухой стене) — вид отражённой камеры в окно
 *     стены, рекурсия до глубины 2 (зеркало в зеркале);
 *   - второй проход (sw8_masks.c): спрайты и маскированные стены «сзади вперёд».
 * Всё целочисленное: кадр побайтно одинаков на native и wasm (golden-тесты).
 *
 * Привязка текстур по вертикали совпадает с Build (jfbuild/src/engine.c, drawalls(),
 * см. BUILD-REFERENCE §5.4): глухая — к своему потолку, с cstat bit 2 — к своему полу;
 * верхняя ступень — к потолку соседа, с bit 2 — к своему потолку; нижняя — к полу соседа,
 * с bit 2 — к своему потолку. Стена с bit 5 (односторонняя) рисуется глухой (overpicnum).
 *
 */
#ifndef BN_SW8_RENDER_H
#define BN_SW8_RENDER_H

#include <stdint.h>
#include "sw8.h"
#include "sw8_tiles.h"
#include "sw8_pal.h"
#include "render/vis/bn_camera.h"
#include "world/bn_world.h"

#define BN_SW8_MAXW 2048
#define BN_SW8_MAXH 2048

typedef struct {
    int32_t no_clear;       /* не заливать кадр перед рисованием (тест «без дыр») */
    uint8_t clear_color;
} bn_sw8_opts;

typedef struct {
    int32_t sectors;        /* просканировано секторов */
    int32_t bunches;        /* нарисовано bunches */
    int32_t walls;          /* стен-кандидатов в кадре */
    int32_t wall_columns;   /* нарисовано колонок стен (включая ступени) */
    int32_t spans;          /* строк полов и потолков */
    int32_t sprites;        /* нарисовано спрайтов */
    int32_t masks;          /* нарисовано маскированных стен */
    int32_t mirrors;        /* видов в зеркалах (вместе с вложенными) */
    int32_t mirror_depth;   /* наибольшая глубина зеркал в кадре */
    int32_t open_columns;   /* колонок, оставшихся открытыми (0 — кадр закрыт) */
    int32_t overflow;       /* переполнение массивов фронтенда */
} bn_sw8_stats;

typedef struct bn_sw8_renderer bn_sw8_renderer;

/* Тайлы и таблицы палитры должны жить дольше рендерера. NULL при нехватке памяти. */
bn_sw8_renderer *bn_sw8_renderer_create(const bn_tileset *ts, const bn_paldata *pd);
void             bn_sw8_renderer_destroy(bn_sw8_renderer *r);

/* Нарисовать вид из камеры. cam->sector — сектор камеры (−1: кадр только заливается).
 * Размер кадра — до BN_SW8_MAXW × BN_SW8_MAXH. opts и stats могут быть NULL. */
void bn_sw8_render_view(bn_sw8_renderer *r, bn_frame8 *f, const bn_world *w,
                        const bn_camera *cam, const bn_sw8_opts *opts, bn_sw8_stats *stats);

/* «Камера в тайл» (как setviewtotile в Build): вид из cam рисуется в тайл t (пиксель 1:1)
 * и дальше используется как обычная текстура. Вызывать вне bn_sw8_render_view. 0 — успех. */
int bn_sw8_render_to_tile(bn_sw8_renderer *r, bn_tile *t, const bn_world *w, const bn_camera *cam);

/* Камеры наблюдения: спрайт с lotag BN_LOTAG_VIEWCAM — камера (x, y, z, ang), hitag —
 * номер тайла-экрана. Перерисовать все такие тайлы. Возвращает число камер. */
#define BN_LOTAG_VIEWCAM 101
int32_t bn_sw8_update_viewscreens(bn_sw8_renderer *r, bn_tileset *ts, const bn_world *w);

#endif /* BN_SW8_RENDER_H */
