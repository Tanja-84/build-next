/*
 * bn_gpu.h — GPU-бэкенд «Millennium» (M9, ADR-0010, spec v2 §4.4).
 *
 * Рисует тот же кадр, что SW8 — 8-битные индексы палитры (режим палитры): тайлы — атлас R8,
 * тень и перекраска — таблица palookup в шейдере, Z — из таблицы плоскостей. Кадр рисуется в
 * свой кадровый буфер (R8 + глубина) размером с кадр SW8 и читается обратно в bn_frame8, а
 * дальше — тот же путь, что у SW8: HUD, палитра со вспышками, вывод (present).
 *
 * M9.2: полы, потолки, стены и ступени, небо. M9.3: спрайты (лицо, стена, пол, 8 направлений),
 * решётки, полупрозрачность (таблица transluc), «камера в тайл»; кадр можно не читать обратно —
 * present берёт его текстурой (bn_gpu_color_texture). M9.4 (ADR-0011): видимость — от SW8 (режим
 * «только видимость»: владельцы пикселей и виды) — перекрывающиеся секторы, зеркала, стены-порталы,
 * TROR и вода рисуются так же, как у SW8.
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
    int32_t sprites;          /* спрайтов в кадре */
    int32_t translucent;      /* полупрозрачных предметов (рисуются по одному) */
    int32_t views;            /* видов (основной + зеркала и порталы, M9.4) */
} bn_gpu_stats;

/* Тайлы и палитра должны жить дольше бэкенда. NULL — нет GL или ошибка шейдеров. */
bn_gpu *bn_gpu_create(const bn_tileset *ts, const bn_paldata *pd);
void    bn_gpu_destroy(bn_gpu *g);
/* Набор тайлов сменился (пакет мода, F5) — заново собрать атлас перед следующим кадром. */
void    bn_gpu_tiles_changed(bn_gpu *g);
/* Изменились пиксели одного тайла («камера в тайл») — залить только его. */
void    bn_gpu_tile_updated(bn_gpu *g, int32_t picnum);
/* Кадр W×H из камеры в свой кадровый буфер (текстура R8, строки снизу вверх). 0 — успех. */
int      bn_gpu_render(bn_gpu *g, const bn_world *w, const bn_camera *cam, int32_t W, int32_t H, bn_gpu_stats *stats);
/* Текстура кадра (GLuint) — для present без чтения обратно. */
uint32_t bn_gpu_color_texture(const bn_gpu *g);
/* Прочитать последний кадр в f (того же размера). 0 — успех. */
int      bn_gpu_read(bn_gpu *g, bn_frame8 *f);
/* Самопроверка (M9.4, ADR-0011): карта владельцев, развёрнутая GPU из отрезков последнего кадра,
 * против той же карты на CPU (bn_sw8_visibility_owner_map). Число несовпавших пикселей, −1 — ошибка. */
int32_t  bn_gpu_owner_mismatch(bn_gpu *g);
/* bn_gpu_render + bn_gpu_read. */
int      bn_gpu_render_view(bn_gpu *g, bn_frame8 *f, const bn_world *w, const bn_camera *cam, bn_gpu_stats *stats);

#endif /* BN_GPU_H */
