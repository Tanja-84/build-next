/*
 * plat_sdl.c — платформа на SDL3 (лицензия Zlib) для native и web.
 * Native: OpenGL 3.3 core. Web: OpenGL ES 3.0 = WebGL2.
 */
#include "bn_platform.h"
#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED   /* main() свой: SDL не переименовывает его */
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <string.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/em_js.h>
#include <emscripten/html5.h>

/* DEVLOG #069: во весь экран в браузере разворачивает страница (блок с картинкой, кнопка страницы или пункт
 * Fullscreen меню), а SDL3 и при создании окна (ApplyWindowFlags → SDL_SetWindowFullscreen(false)), и при его
 * закрытии (SDL_DestroyWindow) «выходит из полного экрана» — emscripten_exit_fullscreen, даже если полный экран не
 * его окна. Смена режима (новый экземпляр движка на той же странице) выкидывала в окно. На эти два места выход из
 * полного экрана для движка — пустой: полный экран остаётся за страницей. */
EM_JS(void, bn_js_hold_page_fullscreen, (int on), {
    var d = document;
    if (on) {
        if (d.exitFullscreen) d.exitFullscreen = function () { return Promise.resolve(); };
        if (d.webkitExitFullscreen) d.webkitExitFullscreen = function () {};
    } else {
        delete d.exitFullscreen;                         /* снова метод документа (Document.prototype) */
        delete d.webkitExitFullscreen;
    }
})

/* DEVLOG #070: контекст WebGL — с powerPreference: 'high-performance' (ноутбук с двумя видеокартами: браузер берёт
 * мощную — как NvOptimusEnablement у .exe). SDL3 этого поля не задаёт (Emscripten оставляет 'default'), поэтому
 * getContext холстов дополняет его сам; обёртка ставится один раз и держит исходный метод в замыкании (Emscripten
 * может запомнить её у холста — обход Safari, — и она работает и для следующих экземпляров движка на странице). */
EM_JS(void, bn_js_webgl_high_performance, (void), {
    var P = HTMLCanvasElement.prototype;
    if (P.bnHighPerformance) return;
    var orig = P.getContext;
    P.getContext = function (type, attrs) {
        if (type === 'webgl2' || type === 'webgl') {
            var a = {};
            for (var k in (attrs || {})) a[k] = attrs[k];
            if (!a.powerPreference || a.powerPreference === 'default') a.powerPreference = 'high-performance';
            attrs = a;
        }
        return orig.call(this, type, attrs);
    };
    P.bnHighPerformance = true;
})
#endif

#if defined(_WIN32)
/* Ноутбук с двумя видеокартами (NVIDIA Optimus, AMD PowerXpress / Switchable Graphics): драйвер
 * смотрит на эти экспортируемые переменные .exe и запускает его на мощной видеокарте, а не на
 * встроенной. На остальных компьютерах ничего не меняют. */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif

static SDL_Window   *g_win;
static float         g_mouse_fx, g_mouse_fy;   /* дробный остаток движения мыши */
static SDL_GLContext g_gl;
#if !defined(__EMSCRIPTEN__)
static int32_t       g_vsync;                   /* DEVLOG #070: SwapWindow ждёт обновления экрана (SetSwapInterval(1) удался) */
#endif
static int32_t       g_headless;
static int32_t       g_editor;                  /* M7: режим редактора */
static int32_t       g_ptr_x = -1, g_ptr_y = -1;
static float         g_rdrag_fx, g_rdrag_fy;

const char *bn_plat_base_dir(void)
{
#if defined(__EMSCRIPTEN__)
    return "";                                   /* в браузере контент передаёт оболочка (--content) */
#else
    const char *b = SDL_GetBasePath();           /* SDL3: строка принадлежит SDL */
    return b ? b : "";
#endif
}

int32_t bn_plat_is_web(void)
{
#if defined(__EMSCRIPTEN__)
    return 1;
#else
    return 0;
#endif
}

int bn_plat_init(const bn_plat_config *cfg)
{
    SDL_SetMainReady();
    g_headless = cfg->headless;
    if (g_headless) {
        if (!SDL_Init(0)) { fprintf(stderr, "[bn] SDL_Init(0): %s\n", SDL_GetError()); return 0; }
        return 1;
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "[bn] SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
#if defined(__EMSCRIPTEN__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  #if defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
  #endif
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    /* DEVLOG #070: окну альфа не нужна (вывод пишет альфу 1): в браузере — WebGL alpha: false, холст непрозрачен и
     * не смешивается со страницей при каждом показе (MDN «WebGL best practices»); native — формат без лишнего канала */
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 0);
#if defined(__EMSCRIPTEN__)
    bn_js_webgl_high_performance();
#endif

#if defined(__EMSCRIPTEN__)
    bn_js_hold_page_fullscreen(1);                /* DEVLOG #069: создание окна тоже «выходит из полного экрана» */
#endif
    g_win = SDL_CreateWindow(cfg->title, cfg->width, cfg->height,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                             (cfg->fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
#if defined(__EMSCRIPTEN__)
    bn_js_hold_page_fullscreen(0);
#endif
    if (!g_win) { fprintf(stderr, "[bn] SDL_CreateWindow: %s\n", SDL_GetError()); return 0; }
    g_gl = SDL_GL_CreateContext(g_win);
    if (!g_gl) { fprintf(stderr, "[bn] SDL_GL_CreateContext: %s\n", SDL_GetError()); return 0; }
    SDL_GL_MakeCurrent(g_win, g_gl);
#if !defined(__EMSCRIPTEN__)
    /* На web темп задаёт requestAnimationFrame через emscripten_set_main_loop. */
    if (!SDL_GL_SetSwapInterval(cfg->vsync ? 1 : 0))
        fprintf(stderr, "[bn] SDL_GL_SetSwapInterval: %s\n", SDL_GetError());
    else g_vsync = cfg->vsync ? 1 : 0;
#endif
    return 1;
}

void bn_plat_shutdown(void)
{
    bn_plat_audio_close();
#if defined(__EMSCRIPTEN__)
    bn_js_hold_page_fullscreen(1);
#endif
    if (g_gl)  SDL_GL_DestroyContext(g_gl);
    if (g_win) SDL_DestroyWindow(g_win);
    g_gl = NULL;
    g_win = NULL;
    SDL_Quit();
#if defined(__EMSCRIPTEN__)
    bn_js_hold_page_fullscreen(0);
#endif
}

uint64_t bn_plat_time_ns(void) { return SDL_GetTicksNS(); }

#if defined(__EMSCRIPTEN__)
/* DEVLOG #070: сколько мс назад началось текущее обновление страницы — время кадра requestAnimationFrame
 * (document.timeline.currentTime, общий с performance.now() отсчёт) против «сейчас». Вне кадра или без
 * timeline — 0 (метка «сейчас»). */
EM_JS(double, bn_js_frame_age_ms, (void), {
    var tl = document.timeline, t = tl ? tl.currentTime : null;
    if (typeof t !== 'number' || !isFinite(t)) return 0;
    var age = performance.now() - t;
    return age > 0 && age < 100 ? age : 0;
})
#endif

uint64_t bn_plat_frame_time_ns(void)
{
    const uint64_t now = SDL_GetTicksNS();
#if defined(__EMSCRIPTEN__)
    const uint64_t age = (uint64_t)(bn_js_frame_age_ms() * 1e6);
    return now > age ? now - age : now;
#else
    return now;
#endif
}

uint32_t bn_plat_refresh_rate(uint32_t *den)
{
    *den = 0;
#if !defined(__EMSCRIPTEN__)
    if (!g_win || !g_vsync) return 0;
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_win));
    if (!m) return 0;
    if (m->refresh_rate_numerator > 0 && m->refresh_rate_denominator > 0) {
        *den = (uint32_t)m->refresh_rate_denominator;
        return (uint32_t)m->refresh_rate_numerator;
    }
    if (m->refresh_rate > 0.0f) {
        *den = 1000;
        return (uint32_t)(m->refresh_rate * 1000.0f + 0.5f);
    }
#endif
    return 0;
}
void     bn_plat_sleep_ms(uint32_t ms) { SDL_Delay(ms); }
void     bn_plat_sleep_ns(uint64_t ns) { SDL_DelayPrecise(ns); }

/* Указатель захвачен? Native — относительный режим SDL; web — pointer lock браузера
 * (его включает оболочка по клику: requestPointerLock должен идти из обработчика клика). */
static int mouse_captured(void)
{
#if defined(__EMSCRIPTEN__)
    EmscriptenPointerlockChangeEvent pl;
    return emscripten_get_pointerlock_status(&pl) == EMSCRIPTEN_RESULT_SUCCESS && pl.isActive;
#else
    return g_win && SDL_GetWindowRelativeMouseMode(g_win);
#endif
}

static uint32_t held_keys(void)
{
    const bool *k = SDL_GetKeyboardState(NULL);
    uint32_t m = 0;
    if (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP])                 m |= BN_KEY_FORWARD;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN])               m |= BN_KEY_BACK;
    if (k[SDL_SCANCODE_A])                                       m |= BN_KEY_LEFT;
    if (k[SDL_SCANCODE_D])                                       m |= BN_KEY_RIGHT;
    if (k[SDL_SCANCODE_E] || k[SDL_SCANCODE_SPACE])              m |= BN_KEY_UP;
    if (k[SDL_SCANCODE_Q] || k[SDL_SCANCODE_C])                  m |= BN_KEY_DOWN;
    if (k[SDL_SCANCODE_LEFT])                                    m |= BN_KEY_TURN_L;
    if (k[SDL_SCANCODE_RIGHT])                                   m |= BN_KEY_TURN_R;
    if (k[SDL_SCANCODE_PAGEUP])                                  m |= BN_KEY_LOOK_UP;
    if (k[SDL_SCANCODE_PAGEDOWN])                                m |= BN_KEY_LOOK_DOWN;
    if (k[SDL_SCANCODE_LSHIFT] || k[SDL_SCANCODE_RSHIFT])        m |= BN_KEY_RUN;
    if (k[SDL_SCANCODE_HOME])                                    m |= BN_KEY_CENTER;
    if (k[SDL_SCANCODE_SPACE])                                   m |= BN_KEY_SPACE;
    if (k[SDL_SCANCODE_E])                                       m |= BN_KEY_E;
    if (k[SDL_SCANCODE_Q])                                       m |= BN_KEY_Q;
    if (k[SDL_SCANCODE_C])                                       m |= BN_KEY_C;
    if (k[SDL_SCANCODE_J])                                       m |= BN_KEY_J;
    if (k[SDL_SCANCODE_LCTRL] || k[SDL_SCANCODE_RCTRL] || k[SDL_SCANCODE_F]) m |= BN_KEY_FIRE;
    if (mouse_captured() && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK)) m |= BN_KEY_FIRE;
    if (k[SDL_SCANCODE_1])                                       m |= BN_KEY_1;
    if (k[SDL_SCANCODE_2])                                       m |= BN_KEY_2;
    if (k[SDL_SCANCODE_3])                                       m |= BN_KEY_3;
    if (k[SDL_SCANCODE_4])                                       m |= BN_KEY_4;
    if (k[SDL_SCANCODE_5])                                       m |= BN_KEY_5;
    if (k[SDL_SCANCODE_6])                                       m |= BN_KEY_6;
    if (k[SDL_SCANCODE_7])                                       m |= BN_KEY_7;
    if (k[SDL_SCANCODE_8])                                       m |= BN_KEY_8;
    if (k[SDL_SCANCODE_9])                                       m |= BN_KEY_9;
    return m;
}

static int g_menu;
#if !defined(__EMSCRIPTEN__)
static int g_menu_recapture;                      /* мышь была захвачена до меню — захватить снова */
#endif

void bn_plat_set_menu(int32_t on)
{
    on = !!on;
    if (g_menu == on) return;
    g_menu = on;
#if defined(__EMSCRIPTEN__)
    if (on) emscripten_exit_pointerlock();             /* снова — щелчком (жест пользователя) */
#else
    if (on) {
        g_menu_recapture = mouse_captured();
        if (g_win && g_menu_recapture) SDL_SetWindowRelativeMouseMode(g_win, false);
    } else if (g_win && g_menu_recapture) {
        SDL_SetWindowRelativeMouseMode(g_win, true);
    }
#endif
}

void bn_plat_set_editor(int32_t on)
{
    g_editor = on;
#if !defined(__EMSCRIPTEN__)
    if (on && g_win && mouse_captured()) SDL_SetWindowRelativeMouseMode(g_win, false);
#endif
}

/* M11.2: физическая клавиша (scancode) → BN_K_* для привязок: WASD остаются на месте при любой
 * раскладке. Цифровой блок не назначается (как до M11.2). */
static int32_t map_scancode(SDL_Scancode sc)
{
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return BN_K_A + (int32_t)(sc - SDL_SCANCODE_A);
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return BN_K_0 + 1 + (int32_t)(sc - SDL_SCANCODE_1);
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return BN_K_F1 + (int32_t)(sc - SDL_SCANCODE_F1);   /* F1..F12 подряд */
    switch (sc) {
    case SDL_SCANCODE_0:            return BN_K_0;
    case SDL_SCANCODE_SPACE:        return BN_K_SPACE;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return BN_K_ENTER;
    case SDL_SCANCODE_ESCAPE:       return BN_K_ESC;
    case SDL_SCANCODE_TAB:          return BN_K_TAB;
    case SDL_SCANCODE_BACKSPACE:    return BN_K_BACKSPACE;
    case SDL_SCANCODE_DELETE:       return BN_K_DELETE;
    case SDL_SCANCODE_INSERT:       return BN_K_INSERT;
    case SDL_SCANCODE_LEFT:         return BN_K_LEFT;
    case SDL_SCANCODE_RIGHT:        return BN_K_RIGHT;
    case SDL_SCANCODE_UP:           return BN_K_UP;
    case SDL_SCANCODE_DOWN:         return BN_K_DOWN;
    case SDL_SCANCODE_PAGEUP:       return BN_K_PGUP;
    case SDL_SCANCODE_PAGEDOWN:     return BN_K_PGDN;
    case SDL_SCANCODE_HOME:         return BN_K_HOME;
    case SDL_SCANCODE_END:          return BN_K_END;
    case SDL_SCANCODE_EQUALS:       return BN_K_PLUS;
    case SDL_SCANCODE_MINUS:        return BN_K_MINUS;
    case SDL_SCANCODE_COMMA:        return BN_K_COMMA;
    case SDL_SCANCODE_PERIOD:       return BN_K_PERIOD;
    case SDL_SCANCODE_SLASH:        return BN_K_SLASH;
    case SDL_SCANCODE_LEFTBRACKET:  return BN_K_LBRACKET;
    case SDL_SCANCODE_RIGHTBRACKET: return BN_K_RBRACKET;
    case SDL_SCANCODE_SEMICOLON:    return BN_K_SEMICOLON;
    case SDL_SCANCODE_APOSTROPHE:   return BN_K_QUOTE;
    case SDL_SCANCODE_GRAVE:        return BN_K_BACKQUOTE;
    case SDL_SCANCODE_BACKSLASH:    return BN_K_BACKSLASH;
    case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return BN_K_SHIFT;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL:   return BN_K_CTRL;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT:     return BN_K_ALT;
    default:                        return BN_K_NONE;
    }
}

static int32_t map_mouse_button(uint8_t b)
{
    switch (b) {
    case SDL_BUTTON_LEFT:   return BN_K_MOUSE1;
    case SDL_BUTTON_RIGHT:  return BN_K_MOUSE2;
    case SDL_BUTTON_MIDDLE: return BN_K_MOUSE3;
    case SDL_BUTTON_X1:     return BN_K_MOUSE4;
    case SDL_BUTTON_X2:     return BN_K_MOUSE5;
    default:                return BN_K_NONE;
    }
}

/* Нажатые клавиши для привязок: состояние клавиатуры и мыши сейчас плюс нажатое за кадр (latch). */
static void held_set(uint32_t *held, const uint32_t *latch)
{
    int n = 0;
    const bool *k = SDL_GetKeyboardState(&n);
    for (int sc = 0; sc < n; ++sc)
        if (k[sc]) bn_keyset_add(held, map_scancode((SDL_Scancode)sc));
    if (mouse_captured() || g_menu) {
        const SDL_MouseButtonFlags m = SDL_GetMouseState(NULL, NULL);
        for (uint8_t b = 1; b <= 5; ++b)
            if (m & SDL_BUTTON_MASK(b)) bn_keyset_add(held, map_mouse_button(b));
    }
    for (int w = 0; w < BN_KEYSET_WORDS; ++w) held[w] |= latch[w];
}

/* Клавиша SDL → BN_K_* (по символу клавиши, с учётом раскладки; цифровой блок — как цифры). */
static int32_t map_key(SDL_Keycode k)
{
    if (k >= SDLK_A && k <= SDLK_Z) return BN_K_A + (int32_t)(k - SDLK_A);
    if (k >= SDLK_0 && k <= SDLK_9) return BN_K_0 + (int32_t)(k - SDLK_0);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9) return BN_K_0 + 1 + (int32_t)(k - SDLK_KP_1);
    if (k >= SDLK_F1 && k <= SDLK_F10) return BN_K_F1 + (int32_t)(k - SDLK_F1);
    switch (k) {
    case SDLK_KP_0:         return BN_K_0;
    case SDLK_SPACE:        return BN_K_SPACE;
    case SDLK_RETURN: case SDLK_KP_ENTER: return BN_K_ENTER;
    case SDLK_ESCAPE:       return BN_K_ESC;
    case SDLK_TAB:          return BN_K_TAB;
    case SDLK_BACKSPACE:    return BN_K_BACKSPACE;
    case SDLK_DELETE:       return BN_K_DELETE;
    case SDLK_INSERT:       return BN_K_INSERT;
    case SDLK_LEFT:         return BN_K_LEFT;
    case SDLK_RIGHT:        return BN_K_RIGHT;
    case SDLK_UP:           return BN_K_UP;
    case SDLK_DOWN:         return BN_K_DOWN;
    case SDLK_PAGEUP:       return BN_K_PGUP;
    case SDLK_PAGEDOWN:     return BN_K_PGDN;
    case SDLK_HOME:         return BN_K_HOME;
    case SDLK_END:          return BN_K_END;
    case SDLK_EQUALS: case SDLK_PLUS: case SDLK_KP_PLUS: return BN_K_PLUS;
    case SDLK_MINUS: case SDLK_KP_MINUS: return BN_K_MINUS;
    case SDLK_COMMA:        return BN_K_COMMA;
    case SDLK_PERIOD:       return BN_K_PERIOD;
    case SDLK_SLASH:        return BN_K_SLASH;
    case SDLK_LEFTBRACKET:  return BN_K_LBRACKET;
    case SDLK_RIGHTBRACKET: return BN_K_RBRACKET;
    case SDLK_SEMICOLON:    return BN_K_SEMICOLON;
    case SDLK_APOSTROPHE:   return BN_K_QUOTE;
    default:                return BN_K_NONE;
    }
}

/* Автоповтор нужен клавишам «больше / меньше», а не действиям вроде SPACE или DELETE. */
static int repeats(int32_t key)
{
    switch (key) {
    case BN_K_LEFT: case BN_K_RIGHT: case BN_K_UP: case BN_K_DOWN: case BN_K_PGUP: case BN_K_PGDN:
    case BN_K_PLUS: case BN_K_MINUS: case BN_K_LBRACKET: case BN_K_RBRACKET: case BN_K_COMMA:
    case BN_K_PERIOD: case BN_K_SEMICOLON: case BN_K_QUOTE: case BN_K_BACKSPACE:
        return 1;
    default:
        return 0;
    }
}

/* Координаты окна (логические) → пиксели drawable. */
static void to_pixels(float x, float y, int32_t *px, int32_t *py)
{
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(g_win, &ww, &wh);
    SDL_GetWindowSizeInPixels(g_win, &pw, &ph);
    *px = ww > 0 ? (int32_t)(x * (float)pw / (float)ww) : (int32_t)x;
    *py = wh > 0 ? (int32_t)(y * (float)ph / (float)wh) : (int32_t)y;
}

void bn_plat_poll(bn_plat_events *ev)
{
    memset(ev, 0, sizeof *ev);
    if (g_headless) return;
    uint32_t latch[BN_KEYSET_WORDS] = { 0 };
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            ev->quit = 1;
            break;
        case SDL_EVENT_KEY_DOWN: {
            if (!e.key.repeat) bn_keyset_add(latch, map_scancode(e.key.scancode));
            const int32_t key = map_key(e.key.key);
            if (key && ev->nkeys < BN_PLAT_MAX_KEYQ && (!e.key.repeat || repeats(key))) {
                uint32_t m = 0;
                if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) m |= BN_KM_CTRL;
                if (e.key.mod & SDL_KMOD_SHIFT) m |= BN_KM_SHIFT;
                if (e.key.mod & SDL_KMOD_ALT) m |= BN_KM_ALT;
                ev->keyq[ev->nkeys].key = key;
                ev->keyq[ev->nkeys].phys = map_scancode(e.key.scancode);
                ev->keyq[ev->nkeys].mods = m;
                ev->nkeys++;
            }
            if (e.key.repeat) break;
            if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))
                ev->toggle_fullscreen = 1;
            if (g_editor) {                 /* остальное в редакторе — его клавиши */
                if (e.key.key == SDLK_F8) ev->toggle_fps = 1;          /* в игре F8 — по привязкам */
                break;
            }
            /* M11.3: Esc открывает меню игры (приложение по очереди нажатий; меню отпускает мышь);
             * выход — пунктом меню или закрытием окна. В браузере Esc ещё и у браузера (pointer lock). */
            /* F2, F3, F5, T, N и остальное в игре — по привязкам приложения (M11.2) */
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const int down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (down && !g_editor && (mouse_captured() || g_menu)) bn_keyset_add(latch, map_mouse_button(e.button.button));
#if !defined(__EMSCRIPTEN__)
            if (down && !g_editor && !g_menu && e.button.button == SDL_BUTTON_LEFT && g_win && !mouse_captured())
                SDL_SetWindowRelativeMouseMode(g_win, true);
#endif
            const int32_t b = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
            if (b && ev->nbuttons < BN_PLAT_MAX_BTNQ) {
                int32_t px, py;
                to_pixels(e.button.x, e.button.y, &px, &py);
                ev->btnq[ev->nbuttons].button = b;
                ev->btnq[ev->nbuttons].down = down;
                ev->btnq[ev->nbuttons].x = px;
                ev->btnq[ev->nbuttons].y = py;
                ev->nbuttons++;
                g_ptr_x = px;
                g_ptr_y = py;
            }
            break;
        }
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            g_ptr_x = g_ptr_y = -1;
            break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            ev->display_changed = 1;                 /* DEVLOG #070 */
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            ev->wheel += e.wheel.y > 0 ? 1 : (e.wheel.y < 0 ? -1 : 0);
            if (e.wheel.y > 0) bn_keyset_add(latch, BN_K_WHEEL_UP);
            if (e.wheel.y < 0) bn_keyset_add(latch, BN_K_WHEEL_DOWN);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (mouse_captured()) {
                g_mouse_fx += e.motion.xrel;
                g_mouse_fy += e.motion.yrel;
            } else {
                to_pixels(e.motion.x, e.motion.y, &g_ptr_x, &g_ptr_y);
                if (e.motion.state & SDL_BUTTON_RMASK) {
                    g_rdrag_fx += e.motion.xrel;
                    g_rdrag_fy += e.motion.yrel;
                }
            }
            break;
        default:
            break;
        }
    }
    ev->keys = held_keys();
    held_set(ev->held, latch);
    ev->ptr_x = g_ptr_x;
    ev->ptr_y = g_ptr_y;
    ev->rdrag_dx = (int32_t)g_rdrag_fx;
    ev->rdrag_dy = (int32_t)g_rdrag_fy;
    g_rdrag_fx -= (float)ev->rdrag_dx;
    g_rdrag_fy -= (float)ev->rdrag_dy;
    ev->mouse_captured = mouse_captured();
    ev->mouse_dx = (int32_t)g_mouse_fx;
    ev->mouse_dy = (int32_t)g_mouse_fy;
    g_mouse_fx -= (float)ev->mouse_dx;
    g_mouse_fy -= (float)ev->mouse_dy;
}

void bn_plat_drawable_size(int32_t *w, int32_t *h)
{
    int iw = 0, ih = 0;
    if (g_win) SDL_GetWindowSizeInPixels(g_win, &iw, &ih);
    *w = iw;
    *h = ih;
}

void bn_plat_swap(void)
{
    if (g_win) SDL_GL_SwapWindow(g_win);
}

void bn_plat_set_fullscreen(int32_t on)
{
    if (!g_win) return;
    SDL_SetWindowFullscreen(g_win, on ? true : false);
}

void bn_plat_set_vsync(int32_t on)
{
#if !defined(__EMSCRIPTEN__)
    g_vsync = 0;
    if (g_win && !SDL_GL_SetSwapInterval(on ? 1 : 0))
        fprintf(stderr, "[bn] SDL_GL_SetSwapInterval: %s\n", SDL_GetError());
    else if (g_win) g_vsync = on ? 1 : 0;
#else
    (void)on;
#endif
}

void *bn_plat_gl_getproc(const char *name)
{
    SDL_FunctionPointer fp = SDL_GL_GetProcAddress(name);
    void *p;
    memcpy(&p, &fp, sizeof p);   /* function pointer → void*: см. bn_gl.c */
    return p;
}

/* ---- звук ---- */

static SDL_AudioStream *g_audio;

int bn_plat_audio_open(int32_t rate)
{
    if (g_headless || g_audio) return g_audio != NULL;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { fprintf(stderr, "[bn] audio: %s\n", SDL_GetError()); return 0; }
    SDL_AudioSpec spec;
    spec.format = SDL_AUDIO_S16;
    spec.channels = 2;
    spec.freq = rate;
    g_audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!g_audio) { fprintf(stderr, "[bn] audio: %s\n", SDL_GetError()); return 0; }
    SDL_ResumeAudioStreamDevice(g_audio);
    return 1;
}

void bn_plat_audio_close(void)
{
    if (g_audio) SDL_DestroyAudioStream(g_audio);
    g_audio = NULL;
}

int32_t bn_plat_audio_queued(void)
{
    return g_audio ? SDL_GetAudioStreamQueued(g_audio) / 4 : 0;
}

void bn_plat_audio_put(const int16_t *frames, int32_t n)
{
    if (g_audio && n > 0) SDL_PutAudioStreamData(g_audio, frames, n * 4);
}
