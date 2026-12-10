/*
 * edui_help_ru.h — справка редактора по F1 по-русски (DEVLOG #051), её включает «Мастерская» (ADR-0022).
 */
#ifndef BN_EDUI_HELP_RU_H
#define BN_EDUI_HELP_RU_H

#include <stdint.h>
#include "render/sw8/sw8.h"

/* Нарисовать справку на весь кадр: mode3d — клавиши вида изнутри, иначе плана; tutorial — с клавишами уроков.
 * Возвращает число записей, которые не поместились (0 — всё видно). */
int32_t bn_edhelp_ru_draw(bn_frame8 *f, int32_t mode3d, int32_t tutorial);
/* Для тестов: всего строк справки; unknown — символов без глифа шрифта 5×7, long_keys — клавиш шире колонки. */
int32_t bn_edhelp_ru_check(int32_t *unknown, int32_t *long_keys);

#endif /* BN_EDUI_HELP_RU_H */
