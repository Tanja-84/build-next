/*
 * bn_geom.h — геометрические запросы к миру (аналоги inside/updatesector/getzsofslope Build).
 *
 * Правило принадлежности точки (детерминированно и без зазоров):
 *   точка на общей стене двух соседних секторов принадлежит ровно одному из них.
 *   Используется полуоткрытое правило чётности пересечений с целочисленным
 *   векторным произведением (int64), без деления.
 *
 * Порядок поиска в bn_updatesector: подсказка → соседи подсказки через порталы
 * (в порядке стен) → кандидаты из сетки по возрастанию индекса. Если секторы
 * перекрываются (неевклидовы карты), побеждает первый найденный. Сравните:
 * Build при полном переборе возвращает наибольший индекс. Для перекрытий
 * используйте bn_updatesector_z.
 */
#ifndef BN_GEOM_H
#define BN_GEOM_H

#include "bn_world.h"

/* 1 — внутри, 0 — снаружи (в том числе неверный индекс). Острова учитываются. */
int      bn_inside(const bn_world *w, bn_coord x, bn_coord y, int32_t sect);

/* Сектор, содержащий точку (x, y), или -1. hint — предполагаемый сектор (может быть -1). */
int32_t  bn_updatesector(const bn_world *w, bn_coord x, bn_coord y, int32_t hint);

/* То же с учётом Z: точка должна лежать между потолком и полом (включительно). */
int32_t  bn_updatesector_z(const bn_world *w, bn_coord x, bn_coord y, bn_coord z, int32_t hint);

/* Высота плоскости в точке: с наклоном относительно первой стены сектора,
 * z = z0 + heinum·((dx·(y−y0) − dy·(x−x0))) / (|d|·256), как getzsofslope Build. */
bn_coord bn_plane_z_at(const bn_world *w, int32_t sect, const bn_plane *pl, bn_coord x, bn_coord y);
void     bn_getzsofslope(const bn_world *w, int32_t sect, bn_coord x, bn_coord y,
                         bn_coord *ceilz, bn_coord *florz);

/* Сектор стены (через производный массив wall_sect). -1 для неверного индекса. */
int32_t  bn_wall_sector(const bn_world *w, int32_t wall);

/* Пересчитать производные данные: wall_sect, bbox секторов и карты, сетку для
 * bn_updatesector. Вызывать после загрузки и после любой правки геометрии XY.
 * Требует, чтобы wallptr/wallnum/point2 были в границах (это проверяют загрузчики).
 * 0 — успех, -1 — нет памяти или неверные границы. */
int      bn_world_rebuild_derived(bn_world *w);

/* Ориентированная площадь контура (удвоенная, формула шнурка), начиная со стены loop_start. */
int64_t  bn_loop_area2(const bn_world *w, int32_t loop_start, int32_t *loop_len);

#endif /* BN_GEOM_H */
