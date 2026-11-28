/*
 * test_render.c — 3D-рендер SW8 (M2, ADR-0005):
 *   - фронтенд bn_vis: bunches, wallfront;
 *   - тайлы и таблица теней: эталонные хэши;
 *   - golden-кадры: 10 камер на testbed / overlap / grid, хэш кадра 640×400 совпадает
 *     побайтно на native и wasm;
 *   - «без дыр»: на случайных камерах внутри карты каждый пиксель закрашен.
 *
 * Эталоны BN_*_FNV меняются только намеренно и с записью в DEVLOG (CLAUDE.md, п. 7).
 */
#include "bn_test.h"
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "core/bn_rng.h"
#include "render/palette.h"
#include "render/sw8/sw8.h"
#include "render/sw8/sw8_render.h"
#include "render/sw8/sw8_tiles.h"
#include "render/vis/bn_vis.h"
#include "world/bn_geom.h"
#include "world/bn_map_builder.h"
#include "world/bn_testmaps.h"
#include "world/bn_world.h"

#define BN_TILES_FNV    UINT64_C(0x60b7de986b80b58a)
#define BN_SHADETAB_FNV UINT64_C(0x1aa13775a1acecf9)

typedef struct {
    bn_testmap_id map;
    int32_t       param;
    int32_t       x, y, z, ang_build, horiz;
    uint64_t      fnv;
} golden_cam;

/* Камеры: x, y, z (z ×16, вниз), угол Build, horiz. Подписи — что должно быть в кадре. */
static const golden_cam k_golden[] = {
    { BN_TESTMAP_TESTBED, 0,   200,  200, -10240,  256,    0, UINT64_C(0x522f122cc0052ee5) }, /* A: колонна «F», пол, потолок */
    { BN_TESTMAP_TESTBED, 0,  1800, 1024, -10240,    0,    0, UINT64_C(0x24d22c109e199c0f) }, /* A → проём AB → B → C */
    { BN_TESTMAP_TESTBED, 0,  3000, 1024,  -8192,    0,    0, UINT64_C(0xb8bc4e4467e5e8e7) }, /* B: наклон, ступень в C */
    { BN_TESTMAP_TESTBED, 0,  3584,  700,  -8192,  512, -100, UINT64_C(0x3eb1ae1d271bc9d5) }, /* B: взгляд вниз на наклон */
    { BN_TESTMAP_TESTBED, 0,  3000, 4300,  -6144, 1700,   80, UINT64_C(0xaff339fcf827582d) }, /* D: небо, взгляд вверх */
    { BN_TESTMAP_TESTBED, 0,  6500, 1024, -11264, 1024,    0, UINT64_C(0xc6f2d907882fd1a5) }, /* C: туман (visibility 16) */
    { BN_TESTMAP_OVERLAP, 0,   512,  512,  -4096,    0,    0, UINT64_C(0x8f5c0d7b79181279) }, /* нижний «этаж» → сосед */
    { BN_TESTMAP_OVERLAP, 0,   512,  512, -20000,    0,    0, UINT64_C(0xbd30dccfa1fae157) }, /* верхний «этаж» (тот же контур) */
    { BN_TESTMAP_GRID,   16, -7680, -7680, -10240,  224,    0, UINT64_C(0xb6645b68a1f4345f) }, /* сетка 16×16 по диагонали */
    { BN_TESTMAP_GRID,   16,     0,   100, -10240, 1100,   40, UINT64_C(0x4b7757ac31710c3a) }, /* сетка, наклон взгляда */
};
#define NGOLDEN ((int32_t)(sizeof k_golden / sizeof k_golden[0]))

static bn_vis       g_vis;           /* ~1 МБ — не на стеке */
static bn_tileset   g_ts;
static bn_shadetab  g_st;
static bn_palette   g_pal;

static uint64_t frame_hash(const bn_frame8 *f)
{
    uint64_t h = BN_HASH_INIT;
    for (int32_t y = 0; y < f->height; ++y)
        h = bn_hash_bytes(h, f->pixels + (size_t)y * (size_t)f->pitch, (size_t)f->width);
    return h;
}

static bn_camera make_cam(const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t ang_build, int32_t horiz)
{
    bn_camera c;
    c.x = x; c.y = y; c.z = z;
    c.ang = bn_angle_from_build(ang_build);
    c.horiz = horiz;
    c.sector = bn_updatesector_z(w, x, y, z, -1);
    return c;
}

/* ---- фронтенд ---- */

static void test_vis_room(void)
{
    bn_world *w = bn_world_create();
    BN_CHECK(w != NULL);
    if (!w) return;
    BN_CHECK(bn_mb_begin_sector(w, -16384, 0) == 0);
    BN_CHECK(bn_mb_add_rect(w, 0, 0, 1024, 1024) == 0);
    BN_CHECK(bn_world_rebuild_derived(w) == 0);

    /* взгляд на северо-восток (−45°): видны северная и восточная стены, угол — в центре */
    bn_camera c = make_cam(w, 512, 512, -8192, 1792, 0);
    bn_view v;
    bn_view_setup(&v, &c, 640, 400);
    bn_vis_begin(&g_vis, w, &c, &v);
    bn_vis_scan_sector(&g_vis, c.sector);
    BN_CHECK_EQ_I64(g_vis.nwalls, 2);
    BN_CHECK_EQ_I64(g_vis.alive, 1);
    int32_t b = bn_vis_pick_closest(&g_vis);
    BN_CHECK(b >= 0);
    if (b >= 0) {
        const bn_vis_bunch *bb = &g_vis.bunches[b];
        BN_CHECK_EQ_I64(bb->x1, 0);
        BN_CHECK_EQ_I64(bb->x2, 639);
        const bn_vis_wall *a = &g_vis.walls[bb->first];
        BN_CHECK(a->next >= 0);
        if (a->next >= 0) {
            const bn_vis_wall *n = &g_vis.walls[a->next];
            BN_CHECK_EQ_I64(a->x2 + 1, n->x1);     /* соседние стены без зазора */
            BN_CHECK(a->x2 >= 318 && a->x2 <= 320); /* угол на оси взгляда */
            BN_CHECK_EQ_I64(n->next, -1);
        }
    }
    /* точка столкновения луча центральной колонки — у угла (1024, 0) */
    bn_vis_hit hit;
    bn_vis_column_hit(&g_vis, &g_vis.walls[0], 319, &hit);
    BN_CHECK(hit.px >= 1016 && hit.py <= 8);
    bn_vis_kill(&g_vis, b);
    BN_CHECK_EQ_I64(bn_vis_pick_closest(&g_vis), -1);
    bn_world_destroy(w);
}

static int32_t find_wall(const bn_world *w, bn_coord x1, bn_coord y1, bn_coord x2, bn_coord y2)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if (a->x == x1 && a->y == y1 && b->x == x2 && b->y == y2) return i;
    }
    return -1;
}

static void test_vis_wallfront(void)
{
    bn_world *w = bn_world_create();
    BN_CHECK(w && bn_testmap_build(w, BN_TESTMAP_TESTBED, 0) == 0);
    bn_camera c = make_cam(w, 512, 1024, -10240, 0, 0);
    bn_view v;
    bn_view_setup(&v, &c, 640, 400);
    bn_vis_begin(&g_vis, w, &c, &v);
    /* западная грань колонны (обход острова против часовой) и восточная стена A */
    int32_t pillar = find_wall(w, 768, 768, 768, 1280);
    if (pillar < 0) pillar = find_wall(w, 768, 1280, 768, 768);
    int32_t east = find_wall(w, 2048, 1152, 2048, 2048);
    if (east < 0) east = find_wall(w, 2048, 2048, 2048, 1152);
    BN_CHECK(pillar >= 0 && east >= 0);
    if (pillar >= 0 && east >= 0) {
        BN_CHECK_EQ_I64(bn_vis_wallfront(&g_vis, pillar, east), 1);
        BN_CHECK_EQ_I64(bn_vis_wallfront(&g_vis, east, pillar), 0);
    }
    /* сектор камеры сканируется один раз */
    bn_vis_scan_sector(&g_vis, c.sector);
    int32_t n = g_vis.nwalls;
    bn_vis_scan_sector(&g_vis, c.sector);
    BN_CHECK_EQ_I64(g_vis.nwalls, n);
    BN_CHECK(bn_vis_is_scanned(&g_vis, c.sector));
    bn_world_destroy(w);
}

/* ---- тайлы и тени ---- */

static void test_tiles(void)
{
    uint64_t h = BN_HASH_INIT;
    int has255 = 0;
    for (int32_t i = 0; i < g_ts.count; ++i) {
        const bn_tile *t = &g_ts.tiles[i];
        size_t n = (size_t)1 << (t->wlog + t->hlog);
        h = bn_hash_u32(h, t->wlog);
        h = bn_hash_u32(h, t->hlog);
        h = bn_hash_bytes(h, t->data, n);
        for (size_t k = 0; k < n; ++k) has255 |= t->data[k] == BN_COLOR_TRANSPARENT;
    }
    printf("tiles FNV-1a64 = 0x%016llx\n", (unsigned long long)h);
    BN_CHECK_EQ_U64(h, BN_TILES_FNV);
    BN_CHECK(!has255);                      /* 255 — маркер дыр в test_no_holes */
    uint64_t hs = bn_hash_bytes(BN_HASH_INIT, g_st.t, sizeof g_st.t);
    printf("shadetab FNV-1a64 = 0x%016llx\n", (unsigned long long)hs);
    BN_CHECK_EQ_U64(hs, BN_SHADETAB_FNV);
    /* тень 0 — тождество, fullbright не темнеет, 255 остаётся прозрачным */
    for (int i = 0; i < 240; ++i) BN_CHECK_EQ_I64(g_st.t[0][i], i);
    for (int s = 0; s < BN_SHADES; ++s) {
        BN_CHECK_EQ_I64(g_st.t[s][245], 245);
        BN_CHECK_EQ_I64(g_st.t[s][255], 255);
        BN_CHECK(g_st.t[s][17] != 255);
    }
}

/* ---- golden-кадры ---- */

static void test_golden(bn_sw8_renderer *r, bn_frame8 *f)
{
    bn_world *w = bn_world_create();
    BN_CHECK(w != NULL);
    if (!w) return;
    for (int32_t i = 0; i < NGOLDEN; ++i) {
        const golden_cam *g = &k_golden[i];
        BN_CHECK(bn_testmap_build(w, g->map, g->param) == 0);
        bn_camera c = make_cam(w, g->x, g->y, g->z, g->ang_build, g->horiz);
        BN_CHECK(c.sector >= 0);
        bn_sw8_stats st;
        bn_sw8_render_view(r, f, w, &c, NULL, &st);
        uint64_t h = frame_hash(f);
        printf("golden %d: sector=%d sectors=%d bunches=%d spans=%d FNV=0x%016llx\n", (int)i, (int)c.sector,
               (int)st.sectors, (int)st.bunches, (int)st.spans, (unsigned long long)h);
        BN_CHECK_EQ_I64(st.open_columns, 0);
        BN_CHECK_EQ_I64(st.overflow, 0);
        BN_CHECK_EQ_U64(h, g->fnv);
    }
    /* верхний «этаж» overlap: виден только свой сектор (рёбра не связаны) */
    BN_CHECK(bn_testmap_build(w, BN_TESTMAP_OVERLAP, 0) == 0);
    bn_camera up = make_cam(w, 512, 512, -20000, 0, 0);
    bn_camera lo = make_cam(w, 512, 512, -4096, 0, 0);
    BN_CHECK_EQ_I64(up.sector, 1);
    BN_CHECK_EQ_I64(lo.sector, 0);
    bn_sw8_stats su, sl;
    bn_sw8_render_view(r, f, w, &up, NULL, &su);
    bn_sw8_render_view(r, f, w, &lo, NULL, &sl);
    BN_CHECK_EQ_I64(su.sectors, 1);
    BN_CHECK_EQ_I64(sl.sectors, 2);
    bn_world_destroy(w);
}

/* ---- «без дыр» ---- */

static int64_t dist2_to_segment(int64_t px, int64_t py, int64_t ax, int64_t ay, int64_t bx, int64_t by)
{
    int64_t ex = bx - ax, ey = by - ay, qx = px - ax, qy = py - ay;
    int64_t len2 = ex * ex + ey * ey, dot = ex * qx + ey * qy;
    if (len2 == 0 || dot <= 0) return qx * qx + qy * qy;
    if (dot >= len2) { int64_t rx = px - bx, ry = py - by; return rx * rx + ry * ry; }
    int64_t cross = ex * qy - ey * qx;
    return (cross / len2) * cross + ((cross % len2) * cross) / len2;   /* cross² / len2 без переполнения */
}

static int far_from_walls(const bn_world *w, bn_coord x, bn_coord y, int64_t min_d)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if (dist2_to_segment(x, y, a->x, a->y, b->x, b->y) < min_d * min_d) return 0;
    }
    return 1;
}

static void no_holes_on(bn_sw8_renderer *r, bn_frame8 *f, bn_testmap_id id, int32_t param, int32_t count, uint64_t seed)
{
    bn_world *w = bn_world_create();
    BN_CHECK(w && bn_testmap_build(w, id, param) == 0);
    if (!w) return;
    bn_rng rng;
    bn_rng_seed(&rng, seed, 11u);
    bn_sw8_opts opts;
    opts.no_clear = 1;
    opts.clear_color = 0;
    int32_t done = 0, bad = 0, tries = 0;
    const bn_bbox *bb = &w->map_bbox;
    while (done < count && tries < count * 50) {
        ++tries;
        bn_coord x = (bn_coord)bn_rng_range(&rng, bb->x0, bb->x1);
        bn_coord y = (bn_coord)bn_rng_range(&rng, bb->y0, bb->y1);
        int32_t s = bn_updatesector(w, x, y, -1);
        if (s < 0 || !far_from_walls(w, x, y, 4)) continue;
        bn_coord cz, fz;
        bn_getzsofslope(w, s, x, y, &cz, &fz);
        if (fz - cz < 1024) continue;
        bn_camera c;
        c.x = x; c.y = y;
        c.z = (bn_coord)bn_rng_range(&rng, cz + 256, fz - 256);
        c.ang = bn_rng_u32(&rng);
        c.horiz = (int32_t)bn_rng_range(&rng, -150, 150);
        c.sector = s;
        memset(f->pixels, BN_COLOR_TRANSPARENT, (size_t)f->pitch * (size_t)f->height);
        bn_sw8_stats st;
        bn_sw8_render_view(r, f, w, &c, &opts, &st);
        int32_t holes = 0;
        for (int32_t k = 0; k < f->pitch * f->height; ++k) holes += f->pixels[k] == BN_COLOR_TRANSPARENT;
        if (holes || st.open_columns) {
            if (bad < 5)
                fprintf(stderr, "holes=%d open=%d at cam %d,%d,%d ang=%u horiz=%d sector=%d\n", (int)holes,
                        (int)st.open_columns, (int)c.x, (int)c.y, (int)c.z, (unsigned)(c.ang >> 21), (int)c.horiz, (int)s);
            ++bad;
        }
        ++done;
    }
    printf("no-holes: map %d: %d cameras, %d with holes\n", (int)id, (int)done, (int)bad);
    BN_CHECK_EQ_I64(done, count);
    BN_CHECK_EQ_I64(bad, 0);
    bn_world_destroy(w);
}

int main(void)
{
    bn_palette_make_test(&g_pal);
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    bn_shadetab_make(&g_st, &g_pal);
    bn_sw8_renderer *r = bn_sw8_renderer_create(&g_ts, &g_st);
    BN_CHECK(r != NULL);
    bn_frame8 f;
    f.width = BN_SW8_DEFAULT_W;
    f.height = BN_SW8_DEFAULT_H;
    f.pitch = BN_SW8_DEFAULT_W;
    f.pixels = (uint8_t *)calloc((size_t)f.pitch * (size_t)f.height, 1);
    BN_CHECK(f.pixels != NULL);
    if (!r || !f.pixels) BN_TEST_MAIN_END();

    BN_RUN(test_vis_room);
    BN_RUN(test_vis_wallfront);
    BN_RUN(test_tiles);
    test_golden(r, &f);
    no_holes_on(r, &f, BN_TESTMAP_TESTBED, 0, 300, 1);
    no_holes_on(r, &f, BN_TESTMAP_GRID, 12, 200, 2);
    no_holes_on(r, &f, BN_TESTMAP_OVERLAP, 0, 100, 3);

    bn_sw8_renderer_destroy(r);
    bn_tileset_free(&g_ts);
    free(f.pixels);
    BN_TEST_MAIN_END();
}
