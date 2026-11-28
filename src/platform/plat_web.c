/*
 * plat_web.c — функции, которые web-оболочка (web/shell.html) и тесты
 * (tests/web/smoke.mjs) вызывают из JS: Module._bn_debug_tps() и т. п.
 * Игровой логики в JS нет.
 */
#include <emscripten/emscripten.h>
#include <stdint.h>
#include "bn_app.h"

/* Прототипы нужны для -Wmissing-prototypes: функции экспортируются только в JS. */
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_tick(void);
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_tps(void);
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_fps(void);
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_frames(void);
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_dropped(void);

EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_tick(void)    { bn_app_stats s; bn_app_get_stats(&s); return s.tick; }
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_tps(void)     { bn_app_stats s; bn_app_get_stats(&s); return s.tps; }
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_fps(void)     { bn_app_stats s; bn_app_get_stats(&s); return s.fps; }
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_frames(void)  { bn_app_stats s; bn_app_get_stats(&s); return s.frames; }
EMSCRIPTEN_KEEPALIVE uint32_t bn_debug_dropped(void) { bn_app_stats s; bn_app_get_stats(&s); return s.dropped; }
