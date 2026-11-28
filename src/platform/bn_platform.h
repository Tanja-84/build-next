/*
 * bn_platform.h — граница между движком и ОС или браузером.
 * Реализация: plat_sdl.c (SDL3, native и web). Код за этой границей не знает про SDL.
 */
#ifndef BN_PLATFORM_H
#define BN_PLATFORM_H

#include <stdint.h>

typedef struct {
    const char *title;
    int32_t     width, height;   /* размер окна в логических пикселях */
    int32_t     headless;        /* без окна и GL: только часы (тесты, CI) */
    int32_t     vsync;
} bn_plat_config;

/* Удерживаемые клавиши (bn_plat_events.keys). Раскладка — в plat_sdl.c. */
enum {
    BN_KEY_FORWARD   = 1u << 0,   /* W, ↑ */
    BN_KEY_BACK      = 1u << 1,   /* S, ↓ */
    BN_KEY_LEFT      = 1u << 2,   /* A — шаг влево */
    BN_KEY_RIGHT     = 1u << 3,   /* D — шаг вправо */
    BN_KEY_UP        = 1u << 4,   /* E, пробел — вверх */
    BN_KEY_DOWN      = 1u << 5,   /* Q, C — вниз */
    BN_KEY_TURN_L    = 1u << 6,   /* ← */
    BN_KEY_TURN_R    = 1u << 7,   /* → */
    BN_KEY_LOOK_UP   = 1u << 8,   /* PgUp */
    BN_KEY_LOOK_DOWN = 1u << 9,   /* PgDn */
    BN_KEY_RUN       = 1u << 10,  /* Shift */
    BN_KEY_CENTER    = 1u << 11   /* Home — горизонт по центру */
};

typedef struct {
    int32_t  quit;
    int32_t  toggle_fullscreen;
    int32_t  toggle_scanlines;
    int32_t  toggle_view;       /* F3: 3D → карта → тестовый кадр */
    int32_t  toggle_tilt;       /* T: наклон экрана (демонстрация rotatesprite) */
    uint32_t keys;              /* BN_KEY_*: что удерживается сейчас */
    int32_t  mouse_dx, mouse_dy;/* движение мыши за кадр, только когда указатель захвачен */
    int32_t  mouse_captured;    /* native: клик в окне, Esc — отпустить; web: pointer lock */
} bn_plat_events;

int      bn_plat_init(const bn_plat_config *cfg);
void     bn_plat_shutdown(void);
uint64_t bn_plat_time_ns(void);           /* монотонные часы */
void     bn_plat_sleep_ms(uint32_t ms);
void     bn_plat_poll(bn_plat_events *ev);
void     bn_plat_drawable_size(int32_t *w, int32_t *h);
void     bn_plat_swap(void);
void     bn_plat_set_fullscreen(int32_t on);
void    *bn_plat_gl_getproc(const char *name);
int32_t  bn_plat_is_web(void);

#endif /* BN_PLATFORM_H */
