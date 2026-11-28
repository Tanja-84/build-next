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

typedef struct {
    int32_t quit;
    int32_t toggle_fullscreen;
    int32_t toggle_scanlines;
    int32_t toggle_view;        /* F3: вид карты ↔ тестовый кадр */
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
