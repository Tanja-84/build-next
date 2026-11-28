/*
 * bn_camera.h — камера и параметры проекции (общие для SW8 и будущего GPU-бэкенда).
 *
 * Система координат мира как в Build: X вправо, Y вниз (на карте), Z вниз, Z ×16 к XY.
 * Угол — BAM (ADR-0004): 0 — вдоль +X, рост по часовой стрелке (на карте с Y вниз).
 * Вперёд = (cos, sin), вправо = (−sin, cos).
 *
 * Проекция: горизонтальный угол обзора 90° (фокус = W/2 пикселей). Вертикальный фокус
 * учитывает непрямоугольный пиксель, потому что кадр выводится в 4:3 (spec v2 §4.2):
 * focal_y = focal · 4H / (3W). Для 640×400 и 320×200 пиксель 1:1,2.
 * Наклон взгляда — Y-shearing: horiz сдвигает линию горизонта (как в Build).
 */
#ifndef BN_CAMERA_H
#define BN_CAMERA_H

#include <stdint.h>
#include "core/bn_angle.h"
#include "world/bn_world.h"

typedef struct {
    bn_coord x, y, z;
    bn_angle ang;
    int32_t  horiz;      /* сдвиг горизонта в пикселях: + вниз (взгляд вверх), − вверх */
    int32_t  sector;     /* сектор камеры (bn_updatesector*), −1 — вне карты */
} bn_camera;

typedef struct {
    int32_t w, h;
    int32_t cx;          /* центр по X, пиксели */
    int32_t focal;       /* горизонтальный фокус, пиксели (W/2 → 90°) */
    int64_t focal_y_q16; /* вертикальный фокус, Q16 */
    int32_t horizon;     /* строка горизонта: h/2 + horiz */
    int64_t cos_q30, sin_q30;
    int64_t cos_q16, sin_q16;
} bn_view;

static inline void bn_view_setup(bn_view *v, const bn_camera *c, int32_t w, int32_t h)
{
    v->w = w;
    v->h = h;
    v->cx = w / 2;
    v->focal = w / 2;
    v->focal_y_q16 = ((int64_t)v->focal << 16) * 4 * h / (3 * (int64_t)w);
    v->horizon = h / 2 + c->horiz;
    v->cos_q30 = bn_cos_lerp(c->ang);
    v->sin_q30 = bn_sin_lerp(c->ang);
    v->cos_q16 = v->cos_q30 >> 14;
    v->sin_q16 = v->sin_q30 >> 14;
}

#endif /* BN_CAMERA_H */
