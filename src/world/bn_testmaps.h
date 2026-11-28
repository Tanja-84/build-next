/*
 * bn_testmaps.h — синтетические тестовые карты (ADR-0001: в репозитории только свои данные).
 * Генерируются кодом, детерминированно: одинаковы на native и wasm (хэши в tests/unit).
 *
 *   TESTBED — 4 комнаты и 3 коридора-проёма: остров-колонна, наклонный пол, ступень,
 *             небо, спрайты всех трёх типов. Эталонная карта для M1–M3.
 *   OVERLAP — два сектора с одинаковым контуром на разных высотах (неевклидовость,
 *             проверка bn_updatesector_z).
 *   GRID    — param×param комнат-квадратов со смежными стенами (все соседи — порталы),
 *             высоты пола из ГПСЧ. Стресс-тест для поиска сектора и формата.
 */
#ifndef BN_TESTMAPS_H
#define BN_TESTMAPS_H

#include "bn_world.h"

typedef enum {
    BN_TESTMAP_TESTBED = 0,
    BN_TESTMAP_OVERLAP = 1,
    BN_TESTMAP_GRID    = 2
} bn_testmap_id;

/* Построить карту в w (w очищается). param — размер для GRID (2..120), иначе 0.
 * Пересчитывает производные данные. 0 — успех. */
int bn_testmap_build(bn_world *w, bn_testmap_id id, int32_t param);

/* "testbed" | "overlap" | "grid" | "grid:N" → id/param. 0 — успех. */
int bn_testmap_parse(const char *name, bn_testmap_id *id, int32_t *param);

#endif /* BN_TESTMAPS_H */
