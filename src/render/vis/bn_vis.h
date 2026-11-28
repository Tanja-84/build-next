/*
 * bn_vis.h — фронтенд видимости (spec v2 §4.1, ADR-0005): общий для SW8 и будущего
 * GPU-бэкенда. Алгоритм в духе Build (BUILD-REFERENCE §5.2–5.3), реализация своя:
 *
 *   1. bn_vis_scan_sector(s): стены сектора, обращённые к камере, переводятся в
 *      пространство камеры, отсекаются ближней плоскостью, проецируются в столбцы
 *      экрана. Соседние видимые стены одного контура склеиваются в bunch — цепочку,
 *      монотонную по X.
 *   2. bn_vis_pick_closest(): из живых bunches выбирается ближайший к камере (попарный
 *      тест «кто спереди» на пересекающихся по X участках + перепроверка).
 *   3. Бэкенд рисует bunch. Проходя через портал с открытыми столбцами, он вызывает
 *      bn_vis_scan_sector(сосед) (ленивый обход, как scansector из drawalls в Build).
 *
 * Пространство камеры — Q8 (1/256 единицы): f — вперёд, r — вправо. Всё целочисленное,
 * поэтому порядок и кадр детерминированы (native = wasm).
 */
#ifndef BN_VIS_H
#define BN_VIS_H

#include <stdint.h>
#include "bn_camera.h"
#include "world/bn_world.h"

#define BN_VIS_Q          8                 /* дробные биты пространства камеры */
#define BN_VIS_NEAR       (1 << (BN_VIS_Q - 2))   /* ближняя плоскость: 0,25 единицы */
#define BN_VIS_MAXWALLS   16384
#define BN_VIS_MAXBUNCHES 8192

typedef struct {
    int32_t wall, sector;
    int32_t x1, x2;           /* занятые столбцы экрана [x1, x2] */
    int64_t f1, r1, f2, r2;   /* концы стены в пространстве камеры, Q8 (без отсечения) */
    int32_t next;             /* следующая стена bunch или −1 */
} bn_vis_wall;

typedef struct {
    int32_t first, last;      /* индексы в walls[] */
    int32_t x1, x2;
    int32_t alive;
} bn_vis_bunch;

typedef struct {
    const bn_world  *w;
    const bn_camera *cam;
    const bn_view   *view;
    bn_vis_wall      walls[BN_VIS_MAXWALLS];
    int32_t          nwalls;
    bn_vis_bunch     bunches[BN_VIS_MAXBUNCHES];
    int32_t          nbunches, alive;
    int32_t          live[BN_VIS_MAXBUNCHES];      /* плотный список живых bunches (порядок — по созданию, */
    int32_t          live_pos[BN_VIS_MAXBUNCHES];  /*  удаление сдвигом: перебор детерминирован) */
    uint8_t          scanned[(BN_MAXSECTORS + 7) / 8];
    int32_t          sectors_scanned;
    int32_t          overflow;           /* не хватило места: часть стен пропущена */
} bn_vis;

/* Пересечение луча столбца с линией стены. */
typedef struct {
    int32_t  t_q16;            /* параметр вдоль стены от начала (0) к концу (65536) */
    int64_t  depth_q8;         /* глубина вдоль взгляда, Q8, ≥ BN_VIS_NEAR */
    bn_coord px, py;           /* точка на стене в мире */
} bn_vis_hit;

void    bn_vis_begin(bn_vis *v, const bn_world *w, const bn_camera *cam, const bn_view *view);
void    bn_vis_scan_sector(bn_vis *v, int32_t sector);
int     bn_vis_is_scanned(const bn_vis *v, int32_t sector);
int32_t bn_vis_pick_closest(bn_vis *v);     /* индекс живого bunch или −1 */
void    bn_vis_kill(bn_vis *v, int32_t bunch);
void    bn_vis_column_hit(const bn_vis *v, const bn_vis_wall *vw, int32_t x, bn_vis_hit *hit);

/* Для тестов: 1 — стена a спереди b, 0 — b спереди a (концы — индексы стен мира). */
int     bn_vis_wallfront(const bn_vis *v, int32_t wall_a, int32_t wall_b);

#endif /* BN_VIS_H */
