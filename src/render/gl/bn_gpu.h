/*
 * bn_gpu.h — GPU-бэкенд «Millennium» (M9, ADR-0010, spec v2 §4.4).
 *
 * Рисует тот же кадр, что SW8 — 8-битные индексы палитры (режим палитры): тайлы — атлас R8,
 * тень и перекраска — таблица palookup в шейдере, Z — из таблицы плоскостей. Кадр рисуется в
 * свой кадровый буфер (R8 + глубина) размером с кадр SW8 и читается обратно в bn_frame8, а
 * дальше — тот же путь, что у SW8: HUD, палитра со вспышками, вывод (present).
 *
 * M9.2: полы, потолки, стены и ступени, небо; все секторы карты с буфером глубины (для
 * обычных карт это то же, что окна фронтенда). Спрайты и маски — M9.3, перекрывающиеся секторы,
 * зеркала и порталы через стенсил — M9.4.
 *
 * Нужен текущий контекст OpenGL 3.3 core или WebGL2. Float — только здесь (ADR-0010).
 */
#ifndef BN_GPU_H
#define BN_GPU_H

#include <stdint.h>
#include "render/vis/bn_camera.h"
#include "render/sw8/sw8.h"
#include "render/sw8/sw8_tiles.h"
#include "render/sw8/sw8_pal.h"
#include "world/bn_world.h"

typedef struct bn_gpu bn_gpu;

typedef struct {
    int32_t draws;            /* вызовов отрисовки за кадр */
    int32_t triangles;        /* треугольников отправлено (до отсечения в шейдере) */
    int32_t rebuilt;          /* секторов перестроено (сдвиг точек, новая карта) */
} bn_gpu_stats;

/* Тайлы и палитра должны жить дольше бэкенда. NULL — нет GL или ошибка шейдеров. */
bn_gpu *bn_gpu_create(const bn_tileset *ts, const bn_paldata *pd);
void    bn_gpu_destroy(bn_gpu *g);
/* Тайлы изменились (пакет мода, «камера в тайл») — заново загрузить атлас. */
void    bn_gpu_tiles_changed(bn_gpu *g);
/* Кадр из камеры в f (индексы палитры). 0 — успех. */
int     bn_gpu_render_view(bn_gpu *g, bn_frame8 *f, const bn_world *w, const bn_camera *cam, bn_gpu_stats *stats);

#endif /* BN_GPU_H */
