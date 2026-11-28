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

static SDL_Window   *g_win;
static SDL_GLContext g_gl;
static int32_t       g_headless;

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

    g_win = SDL_CreateWindow(cfg->title, cfg->width, cfg->height,
                             SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!g_win) { fprintf(stderr, "[bn] SDL_CreateWindow: %s\n", SDL_GetError()); return 0; }
    g_gl = SDL_GL_CreateContext(g_win);
    if (!g_gl) { fprintf(stderr, "[bn] SDL_GL_CreateContext: %s\n", SDL_GetError()); return 0; }
    SDL_GL_MakeCurrent(g_win, g_gl);
#if !defined(__EMSCRIPTEN__)
    /* На web темп задаёт requestAnimationFrame через emscripten_set_main_loop. */
    if (!SDL_GL_SetSwapInterval(cfg->vsync ? 1 : 0))
        fprintf(stderr, "[bn] SDL_GL_SetSwapInterval: %s\n", SDL_GetError());
#endif
    return 1;
}

void bn_plat_shutdown(void)
{
    if (g_gl)  SDL_GL_DestroyContext(g_gl);
    if (g_win) SDL_DestroyWindow(g_win);
    g_gl = NULL;
    g_win = NULL;
    SDL_Quit();
}

uint64_t bn_plat_time_ns(void) { return SDL_GetTicksNS(); }
void     bn_plat_sleep_ms(uint32_t ms) { SDL_Delay(ms); }

void bn_plat_poll(bn_plat_events *ev)
{
    memset(ev, 0, sizeof *ev);
    if (g_headless) return;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
            ev->quit = 1;
            break;
        case SDL_EVENT_KEY_DOWN:
            if (e.key.repeat) break;
            /* Esc на web принадлежит браузеру (выход из fullscreen/pointer lock), поэтому
             * выход по Esc только на native. */
            if (e.key.key == SDLK_ESCAPE && !bn_plat_is_web()) ev->quit = 1;
            if (e.key.key == SDLK_F11 || (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT)))
                ev->toggle_fullscreen = 1;
            if (e.key.key == SDLK_F2) ev->toggle_scanlines = 1;
            if (e.key.key == SDLK_F3) ev->toggle_view = 1;
            break;
        default:
            break;
        }
    }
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

void *bn_plat_gl_getproc(const char *name)
{
    SDL_FunctionPointer fp = SDL_GL_GetProcAddress(name);
    void *p;
    memcpy(&p, &fp, sizeof p);   /* function pointer → void*: см. bn_gl.c */
    return p;
}
