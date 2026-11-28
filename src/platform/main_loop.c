/*
 * main_loop.c — точка входа и цикл кадра (ADR-0003, spec v2 §3.4).
 *
 *   bn_frame(): события → шаги симуляции по фиксированному часу (60 Гц) →
 *               SW8-кадр → present (палитра в шейдере) → swap.
 * Native: цикл while. Web: emscripten_set_main_loop (requestAnimationFrame).
 *
 * Аргументы командной строки (native):
 *   --headless             без окна и GL (CI)
 *   --seconds N            выйти через N секунд
 *   --expect-tps T         при выходе проверить, что темп симуляции ровно T тиков/с
 *   --dump-frame F.ppm     записать последний SW8-кадр (палитра на CPU)
 *   --screenshot F.ppm     записать то, что реально вывел GL (проверка present)
 *   --size WxH             размер окна (по умолчанию 960x720)
 *   --no-vsync             без вертикальной синхронизации
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bn_platform.h"
#include "bn_app.h"
#include "core/bn_clock.h"
#include "sim/bn_sim.h"
#include "render/palette.h"
#include "render/present.h"
#include "render/sw8/sw8.h"
#include "render/bn_gl.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif

#define NS_PER_SEC UINT64_C(1000000000)

typedef struct {
    int32_t     headless;
    uint32_t    seconds;        /* 0 — без ограничения */
    uint32_t    expect_tps;     /* 0 — без проверки */
    const char *dump_frame;
    const char *screenshot;
    int32_t     win_w, win_h;
    int32_t     vsync;
} bn_args;

static struct {
    bn_args       args;
    bn_clock      clock;
    bn_sim_state  sim;
    bn_input      inputs[BN_MAX_PLAYERS];
    bn_palette    pal;
    bn_frame8     frame;
    bn_present   *present;
    int32_t       running;
    int32_t       scanlines;
    int32_t       fullscreen;
    /* статистика */
    uint64_t      run_start_ns;     /* первый вызов часов */
    uint64_t      win_start_ns;     /* начало текущего секундного окна */
    int32_t       win_start_alpha;  /* доля тика на начале окна, Q16 */
    uint32_t      win_ticks, win_frames;
    uint32_t      tps, fps, frames;
    uint32_t      tps_min, tps_max, windows;
    int32_t       exit_code;
} g;

void bn_app_get_stats(bn_app_stats *out)
{
    out->tick     = g.sim.tick;
    out->tps      = g.tps;
    out->fps      = g.fps;
    out->frames   = g.frames;
    out->dropped  = g.clock.dropped;
    out->sim_hash = bn_sim_hash(&g.sim);
}

static uint32_t rate_rounded(uint32_t count, uint64_t elapsed_ns)
{
    if (elapsed_ns == 0) return 0;
    return (uint32_t)(((uint64_t)count * NS_PER_SEC + elapsed_ns / 2) / elapsed_ns);
}

static int write_ppm(const char *path, const uint8_t *rgb, int32_t w, int32_t h, int32_t flip_y)
{
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "[bn] cannot write %s\n", path); return 0; }
    fprintf(f, "P6\n%d %d\n255\n", (int)w, (int)h);
    for (int32_t y = 0; y < h; ++y) {
        int32_t row = flip_y ? (h - 1 - y) : y;
        fwrite(rgb + (size_t)row * (size_t)w * 3u, 1, (size_t)w * 3u, f);
    }
    fclose(f);
    printf("[bn] wrote %s (%dx%d)\n", path, (int)w, (int)h);
    return 1;
}

static void dump_sw8_frame(const char *path)
{
    size_t n = (size_t)g.frame.width * (size_t)g.frame.height;
    uint8_t *rgb = (uint8_t *)malloc(n * 3u);
    if (!rgb) return;
    for (int32_t y = 0; y < g.frame.height; ++y)
        for (int32_t x = 0; x < g.frame.width; ++x) {
            uint8_t idx = g.frame.pixels[y * g.frame.pitch + x];
            memcpy(rgb + ((size_t)y * (size_t)g.frame.width + (size_t)x) * 3u, g.pal.rgb[idx], 3);
        }
    write_ppm(path, rgb, g.frame.width, g.frame.height, 0);
    free(rgb);
}

static void screenshot_gl(const char *path)
{
    int32_t w, h;
    bn_plat_drawable_size(&w, &h);
    uint8_t *rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3u);
    if (!rgb) return;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    write_ppm(path, rgb, w, h, 1);
    free(rgb);
}

static void render_frame(void)
{
    bn_testcard_params tp;
    tp.tick      = g.sim.tick;
    tp.alpha_q16 = bn_clock_alpha_q16(&g.clock);
    tp.tps       = g.tps;
    tp.fps       = g.fps;
    tp.build_id  = (uint32_t)bn_plat_is_web();
    bn_sw8_testcard(&g.frame, &tp);
}

static void finish(void)
{
    uint64_t now = bn_plat_time_ns();
    uint64_t elapsed = now - g.run_start_ns;
    /* Ожидаемое число шагов за прошедшее время; отклонение больше 1 — ошибка часов. */
    uint64_t expect_ticks = elapsed * BN_SIM_HZ / NS_PER_SEC;
    int64_t  diff = (int64_t)g.sim.tick - (int64_t)expect_ticks;
    uint32_t avg_tps = rate_rounded(g.sim.tick, elapsed);
    printf("[bn] done: ticks=%u elapsed_ms=%llu expected_ticks=%llu diff=%lld avg_tps=%u "
           "tps_range=[%u..%u] frames=%u dropped=%u hash=0x%016llx\n",
           g.sim.tick, (unsigned long long)(elapsed / 1000000u), (unsigned long long)expect_ticks,
           (long long)diff, avg_tps, g.tps_min, g.tps_max, g.frames, g.clock.dropped,
           (unsigned long long)bn_sim_hash(&g.sim));
    if (g.args.expect_tps) {
        int ok = avg_tps == g.args.expect_tps && diff >= -1 && diff <= 1 && g.clock.dropped == 0;
        printf("[bn] expect-tps %u: %s\n", g.args.expect_tps, ok ? "PASS" : "FAIL");
        if (!ok) g.exit_code = 1;
    }
    if (g.args.dump_frame) { render_frame(); dump_sw8_frame(g.args.dump_frame); }
}

static void bn_frame(void)
{
    bn_plat_events ev;
    bn_plat_poll(&ev);
    if (ev.quit) g.running = 0;
    if (ev.toggle_fullscreen) { g.fullscreen = !g.fullscreen; bn_plat_set_fullscreen(g.fullscreen); }
    if (ev.toggle_scanlines && g.present) {
        g.scanlines = g.scanlines ? 0 : 60;
        bn_present_set_scanlines(g.present, g.scanlines);
    }

    uint64_t now = bn_plat_time_ns();
    if (!g.clock.started) { g.run_start_ns = now; g.win_start_ns = now; g.win_start_alpha = 0; }
    int32_t due = bn_clock_steps_due(&g.clock, now);
    for (int32_t i = 0; i < due; ++i) {
        /* M0: ввода игрока ещё нет. Пустой ввод проходит через тот же путь, что и в будущем
         * (lockstep: bn_net_exchange → bn_sim_tick). */
        bn_sim_tick(&g.sim, g.inputs);
        bn_clock_consume(&g.clock);
        g.win_ticks++;
    }

    if (!g.args.headless && g.present) {
        int32_t w, h;
        render_frame();
        bn_plat_drawable_size(&w, &h);
        bn_present_frame(g.present, &g.frame, w, h);
        if (g.args.screenshot && g.args.seconds && now - g.run_start_ns >= (uint64_t)g.args.seconds * NS_PER_SEC)
            screenshot_gl(g.args.screenshot);
        bn_plat_swap();
    }
    g.frames++;
    g.win_frames++;

    /* секундное окно статистики */
    if (now - g.win_start_ns >= NS_PER_SEC) {
        uint64_t el = now - g.win_start_ns;
        /* Темп симуляции = прирост времени симуляции (целые тики + изменение доли alpha)
         * за реальное время окна. Без учёта alpha граница окна, попавшая между двумя
         * тиками, давала бы 59/61 при точных 60. */
        int32_t  alpha = bn_clock_alpha_q16(&g.clock);
        int64_t  sim_q16 = ((int64_t)g.win_ticks << 16) + alpha - g.win_start_alpha;
        g.tps = sim_q16 <= 0 ? 0 : (uint32_t)(((uint64_t)sim_q16 * NS_PER_SEC + (el << 15)) / (el << 16));
        g.win_start_alpha = alpha;
        g.fps = rate_rounded(g.win_frames, el);
        if (g.windows == 0 || g.tps < g.tps_min) g.tps_min = g.tps;
        if (g.windows == 0 || g.tps > g.tps_max) g.tps_max = g.tps;
        g.windows++;
        printf("[bn] t=%us tick=%u tps=%u fps=%u\n", g.windows, g.sim.tick, g.tps, g.fps);
        g.win_ticks = g.win_frames = 0;
        g.win_start_ns = now;
    }

    if (g.args.seconds && now - g.run_start_ns >= (uint64_t)g.args.seconds * NS_PER_SEC)
        g.running = 0;

#if defined(__EMSCRIPTEN__)
    if (!g.running) {
        finish();
        emscripten_cancel_main_loop();
    }
#endif
}

static int parse_args(int argc, char **argv, bn_args *a)
{
    memset(a, 0, sizeof *a);
    a->win_w = 960;
    a->win_h = 720;
    a->vsync = 1;
    for (int i = 1; i < argc; ++i) {
        const char *s = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if      (!strcmp(s, "--headless"))            a->headless = 1;
        else if (!strcmp(s, "--no-vsync"))            a->vsync = 0;
        else if (!strcmp(s, "--seconds") && v)      { a->seconds = (uint32_t)strtoul(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--expect-tps") && v)   { a->expect_tps = (uint32_t)strtoul(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--dump-frame") && v)   { a->dump_frame = v; ++i; }
        else if (!strcmp(s, "--screenshot") && v)   { a->screenshot = v; ++i; }
        else if (!strcmp(s, "--size") && v)         { if (sscanf(v, "%dx%d", &a->win_w, &a->win_h) != 2) return 0; ++i; }
        else { fprintf(stderr, "[bn] unknown or incomplete argument: %s\n", s); return 0; }
    }
    if (a->screenshot && !a->seconds) { fprintf(stderr, "[bn] --screenshot requires --seconds\n"); return 0; }
    return 1;
}

int main(int argc, char **argv)
{
    if (!parse_args(argc, argv, &g.args)) return 2;

    bn_plat_config cfg = { "Build-Next M0", g.args.win_w, g.args.win_h, g.args.headless, g.args.vsync };
    if (!bn_plat_init(&cfg)) return 1;

    bn_clock_init(&g.clock, BN_SIM_HZ, BN_MAX_STEPS_PER_FRAME);
    bn_sim_init(&g.sim, UINT64_C(0xB0175EED), 1);
    memset(g.inputs, 0, sizeof g.inputs);

    bn_palette_make_test(&g.pal);
    g.frame.width  = BN_SW8_DEFAULT_W;
    g.frame.height = BN_SW8_DEFAULT_H;
    g.frame.pitch  = BN_SW8_DEFAULT_W;
    g.frame.pixels = (uint8_t *)calloc((size_t)g.frame.pitch * (size_t)g.frame.height, 1);
    if (!g.frame.pixels) return 1;

    if (!g.args.headless) {
        const char *missing = NULL;
        if (!bn_gl_load(bn_plat_gl_getproc, &missing)) {
            fprintf(stderr, "[bn] OpenGL function not available: %s\n", missing ? missing : "?");
            return 1;
        }
        printf("[bn] GL: %s | %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
        g.present = bn_present_create(g.frame.width, g.frame.height);
        if (!g.present) return 1;
        bn_present_set_palette(g.present, &g.pal);

        /* Прогрев: драйверы (и WebGL) компилируют шейдеры и выделяют текстуры при
         * первой отрисовке. Это может занять сотни миллисекунд, и без прогрева часы
         * засчитали бы паузу как отставание и отбросили тики. Часы стартуют после прогрева. */
        for (int i = 0; i < 2; ++i) {
            int32_t w, h;
            render_frame();
            bn_plat_drawable_size(&w, &h);
            bn_present_frame(g.present, &g.frame, w, h);
            bn_plat_swap();
        }
    }
    printf("[bn] Build-Next M0: sim %d Hz, clock %d Hz, SW8 %dx%d, %s\n",
           BN_SIM_HZ, BN_CLOCK_HZ, (int)g.frame.width, (int)g.frame.height,
           g.args.headless ? "headless" : (bn_plat_is_web() ? "WebGL2" : "OpenGL 3.3"));

    g.running = 1;
#if defined(__EMSCRIPTEN__)
    emscripten_set_main_loop(bn_frame, 0, 1);   /* не возвращается */
#else
    while (g.running) {
        bn_frame();
        if (g.args.headless) bn_plat_sleep_ms(1);
    }
    finish();
    bn_present_destroy(g.present);
    free(g.frame.pixels);
    bn_plat_shutdown();
#endif
    return g.exit_code;
}
