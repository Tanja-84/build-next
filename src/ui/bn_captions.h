/*
 * bn_captions.h — субтитры звуков (M11.4, доступность).
 *
 * Звук игры (событие BN_EV_SOUND) — подпись внизу экрана: «< TROOPER SHOUTS», «EXPLOSION >»,
 * «DOOR MOVING (BEHIND)». Стрелка — с какой стороны от взгляда слушателя источник; рядом с игроком
 * (его выстрелы, подбор) — без стрелки, свои выстрелы не подписываются. Подпись живёт 2 с; тот же
 * звук снова — время заново, без повторов строк. Не больше BN_CAPTIONS строк, новые внизу; нет места —
 * уходит та, что исчезла бы первой.
 *
 * Модуль без ОС: события и слушателя даёт приложение (game_ui.c), время — тиками симуляции.
 */
#ifndef BN_CAPTIONS_H
#define BN_CAPTIONS_H

#include <stdint.h>
#include "core/bn_angle.h"
#include "render/sw8/sw8.h"

#define BN_CAPTIONS       4
#define BN_CAPTION_TICKS  120          /* 2 с */
#define BN_CAPTION_RANGE  12000        /* дальше — не подписывается (тихо) */

typedef struct {
    char     text[48];
    int32_t  ticks;                    /* 0 — строки нет */
    uint32_t seq;                      /* порядок появления: новые внизу */
} bn_caption;

typedef struct {
    bn_caption line[BN_CAPTIONS];
    uint32_t   seq;
} bn_captions;

void bn_captions_clear(bn_captions *c);
/* Тик: подписи стареют. */
void bn_captions_tick(bn_captions *c);
/* Звук snd (BN_SND_*) в (x, y), слушатель в (lx, ly) смотрит под углом ang. */
void bn_captions_sound(bn_captions *c, int32_t snd, int32_t x, int32_t y, int32_t lx, int32_t ly, bn_angle ang);
/* Нарисовать внизу кадра (над полосой состояния), k — масштаб текста; bg — подложка, fg — текст. */
void bn_captions_draw(const bn_captions *c, bn_frame8 *f, int32_t k, uint8_t bg, uint8_t fg);
/* Текст звука («EXPLOSION») или NULL — не подписывается (фоновый гул). */
const char *bn_caption_name(int32_t snd);

#endif /* BN_CAPTIONS_H */
