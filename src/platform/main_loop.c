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
 *   --map F                карта: BNMAP или MAP v7/v8 (Build) — только native
 *   --testmap NAME         синтетическая карта: testbed (по умолчанию) | overlap | grid[:N]
 *   --view 3d|map|card     начальный вид: 3D (по умолчанию), карта сверху, тестовый кадр M0
 *   --cam x,y,z,ang,horiz  начальная камера (единицы мира, угол Build 0..2047)
 *   --tilt                 начать с наклоном экрана (как клавиша T)
 * Клавиши: WASD/стрелки — движение и поворот, мышь — обзор (клик — захват), E/пробел и
 * Q/C — вверх/вниз, PgUp/PgDn — наклон взгляда, Home — горизонт, Shift — быстрее;
 * F2 — сканлайны, F3 — вид, T — наклон экрана, F11/Alt+Enter — полный экран,
 * Esc — отпустить мышь / выход.
 * HUD (M3): прицел и панель — через bn_sw8_rotatesprite; экраны камер наблюдения
 * (спрайты lotag 101) перерисовываются каждый кадр перед 3D-видом.
 *
 * Свободная камера (M2) — состояние приложения, не симуляции: она не влияет на хэш sim.
 * Игрок с коллизиями и вводом через bn_input появится в M4. Камера шагает с тиком
 * симуляции (60 Гц, не зависит от FPS), позиция интерполируется по alpha; поворот мышью
 * применяется сразу в кадре, чтобы не было задержки.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bn_platform.h"
#include "bn_app.h"
#include "core/bn_clock.h"
#include "core/bn_fixed.h"
#include "sim/bn_sim.h"
#include "render/palette.h"
#include "render/present.h"
#include "render/sw8/sw8.h"
#include "render/bn_gl.h"
#include "render/sw8/sw8_map2d.h"
#include "render/sw8/sw8_render.h"
#include "render/sw8/sw8_tiles.h"
#include "render/sw8/sw8_pal.h"
#include "render/sw8/sw8_hud.h"
#include "render/vis/bn_camera.h"
#include "world/bn_world.h"
#include "world/bn_geom.h"
#include "world/bn_map_io.h"
#include "world/bn_map_validate.h"
#include "world/bn_testmaps.h"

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
    const char *map_path;
    const char *testmap;
    int32_t     view;           /* VIEW_* */
    int32_t     have_cam;
    long        cam[5];         /* x, y, z, угол Build, horiz */
    int32_t     tilt;           /* --tilt: начать с наклоном экрана */
} bn_args;

enum { VIEW_3D = 0, VIEW_MAP = 1, VIEW_CARD = 2, VIEW_COUNT = 3 };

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
    /* мир (M1) */
    bn_world     *world;
    char          map_label[40];
    int32_t       view;             /* VIEW_* (F3) */
    /* 3D (M2) */
    bn_tileset    tiles;
    bn_paldata   *paldata;          /* базовая палитра и таблицы 3D-вида (M3) */
    int32_t       shown_pal;        /* какая палитра сейчас загружена в present: 0 — тестовая, 1 — базовая */
    bn_sw8_renderer *renderer;
    bn_camera     cam, cam_prev;    /* свободная камера: текущий и прошлый тик */
    uint32_t      keys;
    bn_sw8_stats  rstats;
    uint64_t      render_ns_win;    /* время 3D-рендера за секундное окно */
    uint32_t      render_n_win;
    uint32_t      render_us;        /* среднее время 3D-кадра за прошлую секунду, мкс */
    int32_t       tilt_on;          /* T: наклон экрана */
    uint8_t      *tilt_pixels;      /* кадр 3D-вида до поворота */
    /* статистика */
    uint64_t      run_start_ns;     /* первый вызов часов */
    uint64_t      last_clock_ns;    /* время последнего кадра, учтённого часами */
    int64_t       last_sim_q16;     /* время симуляции на этом кадре: (tick << 16) + alpha */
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
    out->sim_q16  = g.last_sim_q16;
    out->clock_ns = g.last_clock_ns;
    out->view     = g.view;
    out->render_us = g.render_us;
    out->cam_x    = g.cam.x;
    out->cam_y    = g.cam.y;
    out->cam_sector = g.cam.sector;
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

static const bn_palette *view_palette(void);

static void dump_sw8_frame(const char *path)
{
    const bn_palette *pal = view_palette();
    size_t n = (size_t)g.frame.width * (size_t)g.frame.height;
    uint8_t *rgb = (uint8_t *)malloc(n * 3u);
    if (!rgb) return;
    for (int32_t y = 0; y < g.frame.height; ++y)
        for (int32_t x = 0; x < g.frame.width; ++x) {
            uint8_t idx = g.frame.pixels[y * g.frame.pitch + x];
            memcpy(rgb + ((size_t)y * (size_t)g.frame.width + (size_t)x) * 3u, pal->rgb[idx], 3);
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

static void fmt_num(char *out, const char *label, int64_t v)
{
    /* "LABEL 123" без printf: SW8-шрифт понимает только заглавные буквы и цифры */
    char tmp[24];
    int n = 0;
    uint64_t u = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    do { tmp[n++] = (char)('0' + (int)(u % 10u)); u /= 10u; } while (u);
    if (v < 0) tmp[n++] = '-';
    size_t l = strlen(label);
    memcpy(out, label, l);
    for (int i = 0; i < n; ++i) out[l + (size_t)i] = tmp[n - 1 - i];
    out[l + (size_t)n] = 0;
}

/* Вид карты сверху: вписанная карта, зонд — свободная камера, подсвечен её сектор. */
static void render_map_view(void)
{
    const bn_world *w = g.world;
    bn_sw8_fill_rect(&g.frame, 0, 0, g.frame.width, g.frame.height, (uint8_t)(14 * 16 + 1));
    bn_map2d_view v;
    bn_map2d_fit(w, &g.frame, 28, &v);
    v.probe_x = g.cam.x;
    v.probe_y = g.cam.y;
    v.show_probe = 1;
    v.highlight_sector = g.cam.sector;
    bn_sw8_map2d(&g.frame, w, &v);

    char line[48];
    bn_sw8_text(&g.frame, 8, 6, 2, BN_TC_WHITE, g.map_label);
    fmt_num(line, "SECTORS ", w->numsectors);
    bn_sw8_text(&g.frame, 8, g.frame.height - 30, 2, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "WALLS ", w->numwalls);
    bn_sw8_text(&g.frame, 150, g.frame.height - 30, 2, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "SPRITES ", w->sprites_used);
    bn_sw8_text(&g.frame, 270, g.frame.height - 30, 2, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "CAMERA SECTOR ", g.cam.sector);
    bn_sw8_text(&g.frame, 8, g.frame.height - 14, 2, (uint8_t)(3 * 16 + 15), line);
    fmt_num(line, "TPS ", g.tps);
    bn_sw8_text(&g.frame, 470, g.frame.height - 14, 2, (uint8_t)(5 * 16 + 15), line);
    fmt_num(line, "FPS ", g.fps);
    bn_sw8_text(&g.frame, 560, g.frame.height - 14, 2, (uint8_t)(7 * 16 + 15), line);
}

/* ---- свободная камера ---- */

#define CAM_MARGIN_Z 256          /* камера не ближе 16 единиц к полу и потолку */

static void cam_clamp_z(bn_camera *c)
{
    bn_coord cz, fz;
    bn_getzsofslope(g.world, c->sector, c->x, c->y, &cz, &fz);
    if (fz - cz <= 2 * CAM_MARGIN_Z) { c->z = (bn_coord)(((int64_t)cz + fz) / 2); return; }
    if (c->z < cz + CAM_MARGIN_Z) c->z = cz + CAM_MARGIN_Z;
    if (c->z > fz - CAM_MARGIN_Z) c->z = fz - CAM_MARGIN_Z;
}

#define CAM_WALL_GAP 8            /* до глухой стены не ближе 8 единиц (ближняя плоскость — 0,25) */

/* Точка ближе r к отрезку стены? Без возведения больших чисел в квадрат. */
static int near_segment(int64_t px, int64_t py, const bn_wall *a, const bn_wall *b, int64_t r)
{
    int64_t ex = (int64_t)b->x - a->x, ey = (int64_t)b->y - a->y;
    int64_t qx = px - a->x, qy = py - a->y;
    int64_t len2 = ex * ex + ey * ey, dot = ex * qx + ey * qy;
    if (len2 == 0 || dot <= 0) return qx * qx + qy * qy < r * r;
    if (dot >= len2) { int64_t rx = px - b->x, ry = py - b->y; return rx * rx + ry * ry < r * r; }
    int64_t cross = ex * qy - ey * qx;
    if (cross < 0) cross = -cross;
    return cross < r * (int64_t)bn_isqrt64((uint64_t)len2);
}

/* Можно ли стоять в (x, y) сектора s: не ближе CAM_WALL_GAP к его глухим стенам. */
static int cam_spot_ok(int32_t s, int64_t x, int64_t y)
{
    const bn_sector *sec = &g.world->sectors[s];
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
        const bn_wall *a = &g.world->walls[i];
        if (a->nextsector >= 0) continue;
        if (near_segment(x, y, a, &g.world->walls[a->point2], CAM_WALL_GAP)) return 0;
    }
    return 1;
}

/* Сдвиг в (nx, ny), если точка внутри карты и не прижата к стене. Высота подстраивается
 * под новый сектор. 0 — сдвиг не выполнен. */
static int cam_try_move(bn_camera *c, int64_t nx, int64_t ny)
{
    if (nx < -BN_COORD_HARD_LIMIT || nx > BN_COORD_HARD_LIMIT || ny < -BN_COORD_HARD_LIMIT || ny > BN_COORD_HARD_LIMIT) return 0;
    int32_t s = bn_updatesector_z(g.world, (bn_coord)nx, (bn_coord)ny, c->z, c->sector);
    if (s < 0) s = bn_updatesector(g.world, (bn_coord)nx, (bn_coord)ny, c->sector);
    if (s < 0 || !cam_spot_ok(s, nx, ny)) return 0;
    c->x = (bn_coord)nx;
    c->y = (bn_coord)ny;
    c->sector = s;
    cam_clamp_z(c);
    return 1;
}

static void cam_tick(uint32_t keys)
{
    bn_camera *c = &g.cam;
    g.cam_prev = *c;
    if (c->sector < 0) return;
    const int32_t speed = (keys & BN_KEY_RUN) ? 40 : 16;     /* единиц за тик: 960 или 2400 в секунду */
    if (keys & BN_KEY_TURN_L) c->ang -= (bn_angle)24 << 21;
    if (keys & BN_KEY_TURN_R) c->ang += (bn_angle)24 << 21;
    int32_t fwd = !!(keys & BN_KEY_FORWARD) - !!(keys & BN_KEY_BACK);
    int32_t side = !!(keys & BN_KEY_RIGHT) - !!(keys & BN_KEY_LEFT);
    if (fwd || side) {
        int64_t cs = bn_cos_lerp(c->ang), sn = bn_sin_lerp(c->ang);
        int64_t dx = ((fwd * cs - side * sn) * speed) >> 30;
        int64_t dy = ((fwd * sn + side * cs) * speed) >> 30;
        /* упёрлись — скольжение вдоль стены по одной из осей */
        if (!cam_try_move(c, (int64_t)c->x + dx, (int64_t)c->y + dy) && !cam_try_move(c, (int64_t)c->x + dx, c->y))
            cam_try_move(c, c->x, (int64_t)c->y + dy);
    }
    int32_t up = !!(keys & BN_KEY_DOWN) - !!(keys & BN_KEY_UP);    /* Z вниз */
    if (up) { c->z += up * speed * 16; cam_clamp_z(c); }
    if (keys & BN_KEY_LOOK_UP) c->horiz += 4;
    if (keys & BN_KEY_LOOK_DOWN) c->horiz -= 4;
    if (keys & BN_KEY_CENTER) c->horiz = 0;
    c->horiz = bn_clamp32(c->horiz, -g.frame.height / 2, g.frame.height / 2);
}

/* Мышь: поворот и наклон сразу в кадре (у обеих копий, чтобы интерполяция не дёргала). */
static void cam_mouse(int32_t dx, int32_t dy)
{
    if (!dx && !dy) return;
    bn_angle da = (bn_angle)((uint32_t)dx * (2u << 21));          /* 2 единицы Build на отсчёт */
    g.cam.ang += da;
    g.cam_prev.ang += da;
    g.cam.horiz = bn_clamp32(g.cam.horiz - dy, -g.frame.height / 2, g.frame.height / 2);
    g.cam_prev.horiz = g.cam.horiz;
}

/* Текст поверх 3D: белый с тёмной тенью, чтобы читался на любой текстуре. */
static void hud_text(int32_t x, int32_t y, const char *str)
{
    bn_sw8_text(&g.frame, x + 1, y + 1, 2, BN_TC_BLACK, str);
    bn_sw8_text(&g.frame, x, y, 2, BN_TC_WHITE, str);
}

static void render_3d_view(void)
{
    /* позиция интерполируется между тиками, угол и горизонт — текущие */
    int64_t a = bn_clock_alpha_q16(&g.clock);
    bn_camera c = g.cam;
    c.x = (bn_coord)(g.cam_prev.x + ((((int64_t)g.cam.x - g.cam_prev.x) * a) >> 16));
    c.y = (bn_coord)(g.cam_prev.y + ((((int64_t)g.cam.y - g.cam_prev.y) * a) >> 16));
    c.z = (bn_coord)(g.cam_prev.z + ((((int64_t)g.cam.z - g.cam_prev.z) * a) >> 16));
    int32_t s = bn_updatesector_z(g.world, c.x, c.y, c.z, g.cam.sector);
    if (s < 0) s = bn_updatesector(g.world, c.x, c.y, g.cam.sector);
    c.sector = s >= 0 ? s : g.cam.sector;

    uint64_t t0 = bn_plat_time_ns();
    bn_sw8_update_viewscreens(g.renderer, &g.tiles, g.world);
    if (g.tilt_on && g.tilt_pixels) {
        /* наклон: вид в отдельный кадр, затем поворот с запасом по масштабу (углы не видны) */
        bn_frame8 tf = { g.tilt_pixels, g.frame.width, g.frame.height, g.frame.width };
        bn_sw8_render_view(g.renderer, &tf, g.world, &c, NULL, &g.rstats);
        int64_t t_q16 = ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock);
        bn_angle osc = (bn_angle)(((uint64_t)t_q16 * UINT64_C(23860929)) >> 16);    /* период 3 с */
        bn_angle tilt = (bn_angle)(((int64_t)bn_sin_lerp(osc) * (int64_t)(BN_ANG_90 / 15)) >> 30);   /* ±6° */
        bn_sw8_fill_rect(&g.frame, 0, 0, g.frame.width, g.frame.height, 0);
        bn_sw8_src src = bn_sw8_src_frame(&tf);
        bn_sw8_rotatesprite(&g.frame, &src, g.paldata, g.frame.width << 15, g.frame.height << 15, 75366, tilt,
                            0, 0, BN_RS_NOSCALE | BN_RS_NOSHADE | BN_RS_NOMASK, NULL);
    } else {
        bn_sw8_render_view(g.renderer, &g.frame, g.world, &c, NULL, &g.rstats);
    }
    g.render_ns_win += bn_plat_time_ns() - t0;
    g.render_n_win++;

    /* HUD: прицел в центре и панель справа внизу (виртуальный экран 320×200) */
    bn_sw8_src cross = bn_sw8_src_tile(&g.tiles.tiles[BN_PIC_CROSSHAIR]);
    bn_sw8_src panel = bn_sw8_src_tile(&g.tiles.tiles[BN_PIC_HUD_PANEL]);
    bn_sw8_rotatesprite(&g.frame, &cross, g.paldata, 160 << 16, 100 << 16, 65536, 0, 0, 0, 0, NULL);
    bn_sw8_rotatesprite(&g.frame, &panel, g.paldata, 252 << 16, 182 << 16, 65536, 0, 0, 0, BN_RS_TRANS | BN_RS_TRANS_REV, NULL);

    char line[48];
    hud_text(6, 6, g.map_label);
    fmt_num(line, "SECTOR ", c.sector);
    hud_text(6, g.frame.height - 16, line);
    fmt_num(line, "FPS ", g.fps);
    hud_text(130, g.frame.height - 16, line);
    fmt_num(line, "RENDER US ", g.render_us);
    hud_text(220, g.frame.height - 16, line);
}

/* 3D-вид рисуется в базовой палитре (M3), карта и тестовый кадр — в тестовой палитре M0. */
static const bn_palette *view_palette(void)
{
    return (g.view == VIEW_3D && g.renderer) ? &g.paldata->pal : &g.pal;
}

static void sync_palette(void)
{
    int32_t want = view_palette() == &g.pal ? 0 : 1;
    if (g.present && want != g.shown_pal) {
        bn_present_set_palette(g.present, view_palette());
        g.shown_pal = want;
    }
}

static void render_frame(void)
{
    if (g.view == VIEW_3D && g.world && g.renderer) { render_3d_view(); return; }
    if (g.view == VIEW_MAP && g.world) { render_map_view(); return; }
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
    /* Интервал — до последнего кадра, учтённого часами, а не до «сейчас»: иначе в замер
     * попадает работа после цикла (скриншот, запись файла), и тиков «не хватает»
     * (CI 2026-11-28: glReadPixels на llvmpipe+ASan ≈40 мс → diff=-2). */
    uint64_t elapsed = g.last_clock_ns - g.run_start_ns;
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
    if (ev.toggle_view) g.view = (g.view + 1) % VIEW_COUNT;
    if (ev.toggle_tilt) g.tilt_on = !g.tilt_on;
    g.keys = ev.keys;
    cam_mouse(ev.mouse_dx, ev.mouse_dy);
    if (ev.toggle_scanlines && g.present) {
        g.scanlines = g.scanlines ? 0 : 60;
        bn_present_set_scanlines(g.present, g.scanlines);
    }

    uint64_t now = bn_plat_time_ns();
    if (!g.clock.started) { g.run_start_ns = now; g.win_start_ns = now; g.win_start_alpha = 0; }
    int32_t due = bn_clock_steps_due(&g.clock, now);
    g.last_clock_ns = now;
    for (int32_t i = 0; i < due; ++i) {
        /* M0: ввода игрока ещё нет. Пустой ввод проходит через тот же путь, что и в будущем
         * (lockstep: bn_net_exchange → bn_sim_tick). */
        bn_sim_tick(&g.sim, g.inputs);
        cam_tick(g.keys);
        bn_clock_consume(&g.clock);
        g.win_ticks++;
    }
    g.last_sim_q16 = ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock);

    if (!g.args.headless && g.present) {
        int32_t w, h;
        render_frame();
        sync_palette();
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
        g.render_us = g.render_n_win ? (uint32_t)(g.render_ns_win / g.render_n_win / 1000u) : 0;
        g.render_ns_win = 0;
        g.render_n_win = 0;
        printf("[bn] t=%us tick=%u tps=%u fps=%u render_us=%u\n", g.windows, g.sim.tick, g.tps, g.fps, g.render_us);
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

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    while (buf) {
        n += fread(buf + n, 1, cap - n, f);
        if (n < cap) break;
        uint8_t *nb = (uint8_t *)realloc(buf, cap * 2);
        if (!nb) { free(buf); buf = NULL; break; }
        buf = nb;
        cap *= 2;
    }
    fclose(f);
    *size = n;
    return buf;
}

/* Загрузить карту (файл или синтетическую), проверить валидатором. */
static int load_world(void)
{
    g.world = bn_world_create();
    if (!g.world) { fprintf(stderr, "[bn] out of memory (world)\n"); return 0; }
    const char *label;
    if (g.args.map_path) {
        size_t size = 0;
        uint8_t *data = read_file(g.args.map_path, &size);
        if (!data) { fprintf(stderr, "[bn] cannot read %s\n", g.args.map_path); return 0; }
        bn_mapio_info info;
        bn_mapio_status st = bn_map_read_any(g.world, data, size, &info);
        free(data);
        if (st != BN_MAPIO_OK) {
            fprintf(stderr, "[bn] %s: %s (%s)\n", g.args.map_path, bn_mapio_status_name(st), info.message);
            return 0;
        }
        label = strrchr(g.args.map_path, '/');
        label = label ? label + 1 : g.args.map_path;
    } else {
        bn_testmap_id id;
        int32_t param;
        label = g.args.testmap ? g.args.testmap : "testbed";
        if (bn_testmap_parse(label, &id, &param) || bn_testmap_build(g.world, id, param)) {
            fprintf(stderr, "[bn] unknown test map: %s\n", label);
            return 0;
        }
    }
    size_t k = 0;
    for (; label[k] && k + 1 < sizeof g.map_label; ++k) {
        char c = label[k];
        g.map_label[k] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    g.map_label[k] = 0;

    bn_val_report r;
    bn_map_validate(g.world, &r);
    printf("[bn] map %s: sectors=%d walls=%d sprites=%d, validate: %d error(s) %d warning(s)\n", label,
           (int)g.world->numsectors, (int)g.world->numwalls, (int)g.world->sprites_used, (int)r.errors, (int)r.warnings);
    for (int32_t i = 0; i < r.stored && i < 5; ++i)
        printf("[bn]   %s %s\n", r.issues[i].level == BN_VAL_ERROR ? "ERROR" : "warn ", r.issues[i].msg);
#if !defined(NDEBUG)
    /* debug-сборка: карта с ошибками инвариантов не загружается (HANDBOOK §6) */
    if (r.errors) { fprintf(stderr, "[bn] map has invariant errors (debug build refuses it)\n"); return 0; }
#endif
    return 1;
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
        else if (!strcmp(s, "--map") && v)          { a->map_path = v; ++i; }
        else if (!strcmp(s, "--testmap") && v)      { a->testmap = v; ++i; }
        else if (!strcmp(s, "--view") && v) {
            if (!strcmp(v, "3d")) a->view = VIEW_3D;
            else if (!strcmp(v, "map")) a->view = VIEW_MAP;
            else if (!strcmp(v, "card")) a->view = VIEW_CARD;
            else return 0;
            ++i;
        }
        else if (!strcmp(s, "--tilt"))                a->tilt = 1;
        else if (!strcmp(s, "--cam") && v) {
            if (sscanf(v, "%ld,%ld,%ld,%ld,%ld", &a->cam[0], &a->cam[1], &a->cam[2], &a->cam[3], &a->cam[4]) != 5) return 0;
            a->have_cam = 1;
            ++i;
        }
        else if (!strcmp(s, "--size") && v)         { if (sscanf(v, "%dx%d", &a->win_w, &a->win_h) != 2) return 0; ++i; }
        else { fprintf(stderr, "[bn] unknown or incomplete argument: %s\n", s); return 0; }
    }
    if (a->screenshot && !a->seconds) { fprintf(stderr, "[bn] --screenshot requires --seconds\n"); return 0; }
    return 1;
}

int main(int argc, char **argv)
{
    if (!parse_args(argc, argv, &g.args)) return 2;

    bn_plat_config cfg = { "Build-Next M3", g.args.win_w, g.args.win_h, g.args.headless, g.args.vsync };
    if (!bn_plat_init(&cfg)) return 1;

    bn_clock_init(&g.clock, BN_SIM_HZ, BN_MAX_STEPS_PER_FRAME);
    bn_sim_init(&g.sim, UINT64_C(0xB0175EED), 1);
    memset(g.inputs, 0, sizeof g.inputs);

    if (!load_world()) return 1;
    g.view = g.args.view;
    g.tilt_on = g.args.tilt;
    bn_palette_make_test(&g.pal);
    g.paldata = (bn_paldata *)malloc(sizeof *g.paldata);
    if (!g.paldata) return 1;
    bn_pal_make_base(g.paldata);
    if (bn_tileset_make_test(&g.tiles)) return 1;
    g.renderer = bn_sw8_renderer_create(&g.tiles, g.paldata);
    if (!g.renderer) return 1;
    g.tilt_pixels = (uint8_t *)malloc((size_t)BN_SW8_DEFAULT_W * BN_SW8_DEFAULT_H);
    memset(&g.cam, 0, sizeof g.cam);
    if (g.args.have_cam) {
        g.cam.x = (bn_coord)g.args.cam[0];
        g.cam.y = (bn_coord)g.args.cam[1];
        g.cam.z = (bn_coord)g.args.cam[2];
        g.cam.ang = bn_angle_from_build((int32_t)g.args.cam[3]);
        g.cam.horiz = (int32_t)g.args.cam[4];
        g.cam.sector = bn_updatesector_z(g.world, g.cam.x, g.cam.y, g.cam.z, -1);
        if (g.cam.sector < 0) { fprintf(stderr, "[bn] --cam is outside the map\n"); return 2; }
    } else {
        g.cam.x = g.world->start.x;
        g.cam.y = g.world->start.y;
        g.cam.z = g.world->start.z;
        g.cam.ang = g.world->start.ang;
        g.cam.sector = g.world->start.sector >= 0 ? g.world->start.sector
                                                  : bn_updatesector(g.world, g.cam.x, g.cam.y, -1);
    }
    g.cam_prev = g.cam;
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
        g.shown_pal = -1;

        /* Прогрев: драйверы (и WebGL) компилируют шейдеры и выделяют текстуры при
         * первой отрисовке. Это может занять сотни миллисекунд, и без прогрева часы
         * засчитали бы паузу как отставание и отбросили тики. Часы стартуют после прогрева. */
        for (int i = 0; i < 2; ++i) {
            int32_t w, h;
            render_frame();
            sync_palette();
            bn_plat_drawable_size(&w, &h);
            bn_present_frame(g.present, &g.frame, w, h);
            bn_plat_swap();
        }
    }
    printf("[bn] Build-Next M3: sim %d Hz, clock %d Hz, SW8 %dx%d, %s\n",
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
    bn_sw8_renderer_destroy(g.renderer);
    bn_tileset_free(&g.tiles);
    free(g.paldata);
    free(g.tilt_pixels);
    bn_world_destroy(g.world);
    free(g.frame.pixels);
    bn_plat_shutdown();
#endif
    return g.exit_code;
}
