/*
 * bn_keys.h — коды клавиш и модификаторы. Общие для платформы (plat_sdl.c переводит в них коды ОС и
 * браузера), интерфейса редактора (editor/bn_edui.h: очередь нажатий, журнал действий) и
 * переназначения клавиш игры (config/bn_bind.h, M11.2).
 *
 * Номера кодов не меняются: новые — только перед BN_K_COUNT. Имена (bn_key_name) — для журнала
 * редактора и файла настроек.
 */
#ifndef BN_KEYS_H
#define BN_KEYS_H

#include <stdint.h>

enum {
    BN_K_NONE = 0,
    BN_K_A = 1, BN_K_Z = 26,                 /* A..Z — подряд */
    BN_K_0 = 27, BN_K_9 = 36,                /* 0..9 — подряд */
    BN_K_SPACE = 40, BN_K_ENTER, BN_K_ESC, BN_K_TAB, BN_K_BACKSPACE, BN_K_DELETE, BN_K_INSERT,
    BN_K_LEFT, BN_K_RIGHT, BN_K_UP, BN_K_DOWN, BN_K_PGUP, BN_K_PGDN, BN_K_HOME, BN_K_END,
    BN_K_PLUS, BN_K_MINUS, BN_K_COMMA, BN_K_PERIOD, BN_K_SLASH, BN_K_LBRACKET, BN_K_RBRACKET,
    BN_K_SEMICOLON, BN_K_QUOTE,
    BN_K_F1, BN_K_F2, BN_K_F3, BN_K_F4, BN_K_F5, BN_K_F6, BN_K_F7, BN_K_F8, BN_K_F9, BN_K_F10,
    /* M11.2: для переназначения (в очередь нажатий редактора не попадают); F11 — сразу за F10 */
    BN_K_F11, BN_K_F12,
    BN_K_SHIFT, BN_K_CTRL, BN_K_ALT,         /* левая и правая — одна клавиша */
    BN_K_BACKQUOTE, BN_K_BACKSLASH,
    BN_K_MOUSE1, BN_K_MOUSE2, BN_K_MOUSE3, BN_K_MOUSE4, BN_K_MOUSE5,   /* левая, правая, средняя, боковые */
    BN_K_WHEEL_UP, BN_K_WHEEL_DOWN,          /* колесо: «нажата» на кадр, в который повернули */
    BN_K_COUNT
};

#define BN_KM_CTRL  1u      /* на macOS — и Cmd */
#define BN_KM_SHIFT 2u
#define BN_KM_ALT   4u

/* Набор нажатых клавиш — по биту на код. */
#define BN_KEYSET_WORDS ((BN_K_COUNT + 31) / 32)
static inline int  bn_keyset_has(const uint32_t *set, int32_t k) { return k > 0 && k < BN_K_COUNT && ((set[k >> 5] >> (k & 31)) & 1u); }
static inline void bn_keyset_add(uint32_t *set, int32_t k) { if (k > 0 && k < BN_K_COUNT) set[k >> 5] |= 1u << (k & 31); }

/* Имя клавиши: A..Z, 0..9, SPACE, ENTER, …, F12, SHIFT, MOUSE1, WHEELUP; "?" — нет имени. */
const char *bn_key_name(int32_t key);
/* Код по имени (без учёта регистра); BN_K_NONE — нет такой. */
int32_t     bn_key_by_name(const char *name);

#endif /* BN_KEYS_H */
