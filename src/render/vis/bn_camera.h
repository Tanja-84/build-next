/*
 * bn_camera.h — камера и параметры проекции (общие для SW8 и будущего GPU-бэкенда).
 *
 * Система координат мира как в Build: X вправо, Y вниз (на карте), Z вниз, Z ×16 к XY.
 * Угол — BAM (ADR-0004): 0 — вдоль +X, рост по часовой стрелке (на карте с Y вниз).
 * Вперёд = (cos, sin), вправо = (−sin, cos).
 *
 * Проекция зависит от того, как кадр выводится на экран (ADR-0012):
 *   - классический кадр (не шире 16:10: 640×400, 320×200, 640×480) выводится в 4:3, пиксель
 *     непрямоугольный (1:1,2 у 640×400); горизонтальный угол обзора 90° (фокус = W/2),
 *     вертикальный фокус focal_y = focal · 4H / (3W) (spec v2 §4.2);
 *   - широкий кадр (шире 16:10; по умолчанию 426×240 — 16:9, как 1920×1080 / 4,5) выводится с
 *     квадратным пикселем; вертикальный угол обзора тот же, что у 4:3 (tg = 0,75), горизонтальный
 *     шире (Hor+, ≈106° у 16:9): focal = focal_y = 2H/3.
 * Наклон взгляда — Y-shearing: horizon = H/2 + сдвиг. camera.horiz — в «опорных» пикселях кадра
 * 640×400 (как в симуляции, weapons.c), в кадре другой высоты сдвиг масштабируется по focal_y:
 * угол наклона не зависит от разрешения. Тайл-экран («камера в тайл») — квадратный пиксель,
 * обзор 90°, сдвиг без масштаба (bn_view_setup_square).
 *
 * M11.4: угол обзора — настройка игрока (60–120°, по умолчанию 90). Это горизонтальный угол
 * классического кадра 4:3; широкий кадр шире по Hor+, как прежде. Фокус умножается на
 * 1/tg(угол/2) (таблица Q16, без float); при 90° — ровно прежние значения (эталоны те же).
 */
#ifndef BN_CAMERA_H
#define BN_CAMERA_H

#include <stdint.h>
#include "core/bn_angle.h"
#include "world/bn_world.h"

typedef struct {
    bn_coord x, y, z;
    bn_angle ang;
    int32_t  horiz;      /* сдвиг горизонта в опорных пикселях (кадр 640×400): + вниз (взгляд вверх) */
    int32_t  sector;     /* сектор камеры (bn_updatesector*), −1 — вне карты */
} bn_camera;

typedef struct {
    int32_t w, h;
    int32_t cx;          /* центр по X, пиксели */
    int32_t focal;       /* горизонтальный фокус, пиксели (классика: W/2 → 90°; широкий: 2H/3) */
    int64_t focal_y_q16; /* вертикальный фокус, Q16 */
    int32_t horizon;     /* строка горизонта: h/2 + horiz (в пикселях этого кадра) */
    int64_t cos_q30, sin_q30;
    int64_t cos_q16, sin_q16;
} bn_view;

/* Кадр шире 16:10 — широкий: квадратный пиксель, вывод в W:H (ADR-0012). */
static inline int bn_frame_wide(int32_t w, int32_t h)
{
    return (int64_t)w * 10 > (int64_t)h * 16;
}

/* Вертикальный фокус опорного кадра 640×400 (Q16) — единица camera.horiz. */
#define BN_VIEW_REF_FOCAL_Y_Q16 (((int64_t)320 << 16) * 4 * 400 / (3 * 640))

#define BN_FOV_MIN     60
#define BN_FOV_MAX     120
#define BN_FOV_DEFAULT 90
#define BN_FOV_ZOOM_MIN 20     /* DEVLOG #060: прицеливание сужает угол (оптика — до 20°); в настройках — от BN_FOV_MIN */

/* 1/tg(угол/2) в Q16 для углов BN_FOV_ZOOM_MIN..BN_FOV_MAX (90° — 65536). */
static inline int64_t bn_fov_scale_q16(int32_t fov)
{
    static const int32_t k[BN_FOV_MAX - BN_FOV_ZOOM_MIN + 1] = {
        371673, 353601, 337153, 322120, 308323, 295614, 283868, 272977,
        262851, 253409, 244584, 236315, 228551, 221246, 214359, 207854,
        201699, 195866, 190330, 185068, 180059, 175284, 170727, 166373,
        162207, 158218, 154393, 150722, 147196, 143806, 140542, 137399,
        134369, 131445, 128622, 125893, 123255, 120702, 118230, 115834,
        113512, 111258, 109070, 106945, 104880, 102871, 100917, 99014,
        97161, 95355, 93595, 91878, 90203, 88567, 86969, 85408,
        83882, 82390, 80930, 79502, 78103, 76733, 75391, 74075,
        72785, 71520, 70279, 69061, 67865, 66690, 65536, 64402,
        63287, 62191, 61113, 60053, 59009, 57981, 56970, 55973,
        54991, 54024, 53070, 52130, 51202, 50288, 49385, 48494,
        47615, 46746, 45889, 45042, 44205, 43377, 42560, 41751,
        40951, 40161, 39378, 38604, 37837,
    };
    if (fov < BN_FOV_ZOOM_MIN) fov = BN_FOV_ZOOM_MIN;
    if (fov > BN_FOV_MAX) fov = BN_FOV_MAX;
    return k[fov - BN_FOV_ZOOM_MIN];
}

/* Проекция с углом обзора fov (градусы, 4:3; 0 — по умолчанию 90). */
static inline void bn_view_setup_fov(bn_view *v, const bn_camera *c, int32_t w, int32_t h, int32_t fov)
{
    v->w = w;
    v->h = h;
    v->cx = w / 2;
    if (bn_frame_wide(w, h)) {
        v->focal = (2 * h + 1) / 3;
        v->focal_y_q16 = (int64_t)v->focal << 16;
    } else {
        v->focal = w / 2;
        v->focal_y_q16 = ((int64_t)v->focal << 16) * 4 * h / (3 * (int64_t)w);
    }
    if (fov && fov != BN_FOV_DEFAULT) {
        const int64_t k = bn_fov_scale_q16(fov);
        v->focal = (int32_t)(((int64_t)v->focal * k + 32768) >> 16);
        v->focal_y_q16 = (v->focal_y_q16 * k + 32768) >> 16;
    }
    /* сдвиг горизонта — в опорных пикселях; у 640×400 множитель ровно 1 */
    const int64_t num = (int64_t)c->horiz * v->focal_y_q16;
    const int64_t sh = num >= 0 ? (num + BN_VIEW_REF_FOCAL_Y_Q16 / 2) / BN_VIEW_REF_FOCAL_Y_Q16
                                : -((-num + BN_VIEW_REF_FOCAL_Y_Q16 / 2) / BN_VIEW_REF_FOCAL_Y_Q16);
    v->horizon = h / 2 + (int32_t)sh;
    v->cos_q30 = bn_cos_lerp(c->ang);
    v->sin_q30 = bn_sin_lerp(c->ang);
    v->cos_q16 = v->cos_q30 >> 14;
    v->sin_q16 = v->sin_q30 >> 14;
}

static inline void bn_view_setup(bn_view *v, const bn_camera *c, int32_t w, int32_t h)
{
    bn_view_setup_fov(v, c, w, h, BN_FOV_DEFAULT);
}

/* Квадратный пиксель и обзор 90° по горизонтали — «камера в тайл» (тайл — текстура). */
static inline void bn_view_setup_square(bn_view *v, const bn_camera *c, int32_t w, int32_t h)
{
    v->w = w;
    v->h = h;
    v->cx = w / 2;
    v->focal = w / 2;
    v->focal_y_q16 = (int64_t)v->focal << 16;
    v->horizon = h / 2 + c->horiz;
    v->cos_q30 = bn_cos_lerp(c->ang);
    v->sin_q30 = bn_sin_lerp(c->ang);
    v->cos_q16 = v->cos_q30 >> 14;
    v->sin_q16 = v->sin_q30 >> 14;
}

#endif /* BN_CAMERA_H */
