/*
 * bn_bind.h — переназначение клавиш (M11.2).
 *
 * Действие (BN_CTL_*) — то, что делает игрок: «вперёд», «огонь», «быстрое сохранение». У каждого — до
 * BN_BIND_KEYS клавиш (коды core/bn_keys.h: клавиатура, кнопки мыши, колесо). Приложение каждый кадр
 * берёт у платформы набор нажатых клавиш и получает маску действий (bn_bind_eval). Симуляция про это
 * не знает: ввод в неё по-прежнему приходит структурой bn_input на тик (инвариант 6, ADR-0007), поэтому
 * демо и сеть от привязок не зависят.
 *
 * Esc и F11 не назначаются: Esc отпускает мышь (в браузере — выход из полного экрана), F11 и Alt+Enter —
 * полный экран.
 *
 * Модуль без ОС и файлов: текст настроек — в bn_settings.h.
 */
#ifndef BN_BIND_H
#define BN_BIND_H

#include <stdint.h>
#include "core/bn_keys.h"

enum {
    /* игра: из них собирается bn_input */
    BN_CTL_FORWARD = 0, BN_CTL_BACK, BN_CTL_STRAFE_LEFT, BN_CTL_STRAFE_RIGHT, BN_CTL_TURN_LEFT, BN_CTL_TURN_RIGHT,
    BN_CTL_RUN, BN_CTL_JUMP, BN_CTL_CROUCH, BN_CTL_USE, BN_CTL_FIRE, BN_CTL_JETPACK,
    BN_CTL_WEAPON1, BN_CTL_WEAPON2, BN_CTL_WEAPON3, BN_CTL_WEAPON_NEXT,
    BN_CTL_WEAPON_RELOAD, BN_CTL_KICK,                 /* M15: перезарядка (R), пинок (F) */
    BN_CTL_WEAPON4, BN_CTL_WEAPON5, BN_CTL_WEAPON6,    /* DEVLOG #058: стволы ROOFRUN */
    BN_CTL_WEAPON7, BN_CTL_WEAPON8, BN_CTL_WEAPON9,
    BN_CTL_AIM,                                         /* DEVLOG #060: прицеливание (ПКМ) */
    BN_CTL_MELEE,                                       /* DEVLOG #061: холодное оружие (V) */
    BN_CTL_LOOK_UP, BN_CTL_LOOK_DOWN, BN_CTL_LOOK_CENTER,
    /* приложение: по нажатию */
    BN_CTL_QUICK_SAVE, BN_CTL_QUICK_LOAD, BN_CTL_RESOLUTION, BN_CTL_FPS, BN_CTL_VIEW, BN_CTL_FREE_CAMERA,
    BN_CTL_TILT, BN_CTL_SCANLINES, BN_CTL_RELOAD,
    BN_CTL_COUNT
};
#define BN_CTL_GAME_COUNT (BN_CTL_LOOK_CENTER + 1)     /* действия игры — первые */
#define BN_CTL_BIT(c)     ((uint64_t)1 << (c))
#define BN_CTL_GAME_MASK  (BN_CTL_BIT(BN_CTL_GAME_COUNT) - 1)

#define BN_BIND_KEYS 4

typedef struct {
    uint8_t key[BN_CTL_COUNT][BN_BIND_KEYS];   /* BN_K_*, 0 — пусто; без повторов и пропусков */
} bn_bindings;

/* Имя действия в файле настроек («forward», «quick_save») и описание для меню. */
const char *bn_ctl_name(int32_t ctl);
const char *bn_ctl_title(int32_t ctl);
int32_t     bn_ctl_by_name(const char *name);        /* −1 — нет такого */

/* Клавиши по умолчанию — те, что были до M11.2 (README, HANDBOOK §8.4). */
void        bn_bind_default(bn_bindings *b);
/* Назначить действию клавиши keys[0..n) (n ≤ BN_BIND_KEYS; повторы отбрасываются).
 * 0 — успех; −1 — нет такого действия, лишние клавиши или клавиша, которую назначать нельзя. */
int         bn_bind_set(bn_bindings *b, int32_t ctl, const int32_t *keys, int32_t n);
/* Можно ли назначить клавишу (не Esc, не F11, есть имя). */
int         bn_bind_key_ok(int32_t key);
/* Маска действий (BN_CTL_BIT) по набору нажатых клавиш (BN_KEYSET_WORDS слов). */
uint64_t    bn_bind_eval(const bn_bindings *b, const uint32_t *held);
/* Клавиша назначена двум действиям — первая такая пара (для предупреждения). 1 — нашлась. */
int         bn_bind_conflict(const bn_bindings *b, int32_t *key, int32_t *ctl_a, int32_t *ctl_b);
/* Клавиши действия текстом: «W, UP»; «none» — ни одной. */
void        bn_bind_keys_text(const bn_bindings *b, int32_t ctl, char *out, uint32_t cap);

#endif /* BN_BIND_H */
