/*
 * test_wfx.c — оформление мира M15.4 (src/fx, DEVLOG #057): события BN_EV_FX из симуляции (выстрел в стену —
 * материал, поверхность, направление), частицы и следы вне симуляции: без кадров пака — искры, как раньше;
 * рецепты по материалам и крови; кольцо следов пуль; сброс при скачке тиков; своё тело не забрызгивается;
 * спрайты-добавки кадра. Эталон BN_WFX_FNV одинаков на native и wasm (код целочисленный, жребий свой).
 */
#include "bn_test.h"
#include <stdio.h>
#include <string.h>
#include "core/bn_hash.h"
#include "fx/bn_wfx.h"
#include "render/sw8/sw8_tiles.h"
#include "sim/bn_sim.h"
#include "world/bn_geom.h"
#include "world/bn_pics.h"
#include "world/bn_ray.h"
#include "world/bn_testmaps.h"

/* Эталон: меняется только намеренно (запись в DEVLOG). */
#define BN_WFX_FNV UINT64_C(0x4acd027df51d3628)
#define BN_WFX_BOOM_FNV UINT64_C(0x1f2bcfe622ffa644)   /* M15.8 (DEVLOG #058): взрыв */

static bn_world *g_w;
static bn_sim_state g_sim;
static bn_tileset g_ts;
static bn_wfx g_fx;
static bn_xsprites g_xs;
static uint8_t g_pix[64];

static void start(void)
{
    BN_CHECK(bn_testmap_build(g_w, BN_TESTMAP_TESTBED, 0) == 0);
    bn_sim_init(&g_sim, 11, 1);
    bn_sim_attach_world(&g_sim, g_w, NULL);
}

static void tick(uint32_t buttons)
{
    bn_input in[BN_MAX_PLAYERS];
    memset(in, 0, sizeof in);
    in[0].ang = (uint16_t)(g_sim.players[0].ang >> 16);
    in[0].buttons = buttons;
    bn_sim_tick(&g_sim, in);
}

/* кадры first…end−1 — тайлы 8×8 (в наборе — пакет поверх процедурного) */
static void add_pack(int32_t first, int32_t end)
{
    static bn_tile t[BN_PIC_FX_END - BN_PIC_FX_DUST];
    memset(g_pix, 17, sizeof g_pix);
    for (int32_t i = 0; i < end - first; ++i) {
        memset(&t[i], 0, sizeof t[i]);
        t[i].wlog = t[i].hlog = 3;
        t[i].data = g_pix;
    }
    bn_wbuf b;
    bn_wbuf_init(&b);
    char err[256] = "";
    BN_CHECK(bn_tilepack_write_ex(t, first, end - first, BN_TILEPACK_RLE, &b) == 0);
    BN_CHECK(bn_tileset_load_pack(&g_ts, b.data, b.size, err, sizeof err) == 0);
    if (err[0]) printf("  %s\n", err);
    bn_wbuf_free(&b);
}

/* кадры оформления: 2400…2551 */
static void add_fx_art(void) { add_pack(BN_PIC_FX_DUST, BN_PIC_FX_END); }

static bn_event fx_event(uint16_t id, int32_t x, int32_t y, int32_t z, uint8_t mat, uint8_t surf, int32_t where)
{
    bn_event e;
    memset(&e, 0, sizeof e);
    e.type = BN_EV_FX;
    e.id = id;
    e.x = x; e.y = y; e.z = z;
    e.mat = mat;
    e.surf = surf;
    e.where = where;
    e.sprite = -1;
    e.player = -1;
    e.ang = g_sim.players[0].ang;
    return e;
}

/* выстрел игрока в стену: событие BN_EV_FX с материалом и стеной; без кадров — искры (как до M15.4) */
static void test_sim_events(void)
{
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    start();
    bn_wfx_init(&g_fx, &g_ts);
    BN_CHECK_EQ_I64(g_fx.art, 0);
    int32_t fx_events = 0, walls = 0, sprites_before = 0, sprites_after = 0;
    for (int32_t j = 0; j < BN_MAXSPRITES; ++j) sprites_before += bn_sprite_is_used(g_w, j);
    for (int32_t i = 0; i < 40; ++i) {
        tick(i < 2 ? BN_BTN_FIRE : 0u);
        for (int32_t k = 0; k < g_sim.game.nevents; ++k) {
            const bn_event *e = &g_sim.game.events[k];
            if (e->type != BN_EV_FX) continue;
            fx_events++;
            BN_CHECK_EQ_I64(e->id, BN_FX_BULLET);
            BN_CHECK(e->mat < BN_MAT_COUNT);
            if (e->surf == BN_SURF_WALL) { walls++; BN_CHECK(e->where >= 0 && e->where < g_w->numwalls); }
        }
        bn_wfx_tick(&g_fx, &g_sim, g_sim.players[0].body);
        if (i == 1) {
            BN_CHECK(g_fx.nparts >= 1);
            for (int32_t k = 0; k < g_fx.nparts; ++k) BN_CHECK_EQ_I64(g_fx.parts[k].pic, BN_PIC_PUFF);
        }
    }
    for (int32_t j = 0; j < BN_MAXSPRITES; ++j) sprites_after += bn_sprite_is_used(g_w, j);
    BN_CHECK_EQ_I64(fx_events, 1);                   /* один выстрел — темп оружия */
    BN_CHECK_EQ_I64(walls, 1);
    BN_CHECK_EQ_I64(sprites_after, sprites_before);  /* M15.4: искры — не спрайты мира */
    BN_CHECK_EQ_I64(g_fx.nparts, 0);                 /* искры живут 10 тиков */
    BN_CHECK_EQ_I64(g_fx.nholes, 0);
    bn_tileset_free(&g_ts);
}

static uint64_t g_fold;

/* с кадрами: рецепты, кольцо следов, кровь, гибель, своё тело, сброс, кадр */
static void test_recipes(void)
{
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    add_fx_art();
    start();
    bn_wfx_init(&g_fx, &g_ts);
    BN_CHECK_EQ_I64(g_fx.art, 1);
    const bn_player *p = &g_sim.players[0];
    const int32_t ex = (int32_t)(p->x_q8 >> 8), ey = (int32_t)(p->y_q8 >> 8), ez = bn_player_eye_z(p);
    bn_rayhit h;
    BN_CHECK(bn_hitscan(g_w, ex, ey, ez, p->sector, bn_cos_lerp(p->ang) >> 16, bn_sin_lerp(p->ang) >> 16, 0, 0, 0, &h) == BN_HIT_WALL);
    const int32_t sect = p->sector;
    g_fold = BN_HASH_INIT;
    tick(0);
    bn_wfx_tick(&g_fx, &g_sim, p->body);
    /* по материалу на стену: у каждого — частицы и след */
    for (uint8_t m = 0; m < 7; ++m) {
        const bn_event e = fx_event(BN_FX_BULLET, h.x, h.y, h.z, m, BN_SURF_WALL, h.wall);
        const int32_t n0 = g_fx.nholes;
        bn_wfx_event(&g_fx, g_w, &e);
        BN_CHECK_EQ_I64(g_fx.nholes, n0 + 1);
        BN_CHECK_EQ_I64(g_fx.holes[n0].pic / 2, (BN_PIC_FX_HOLE + m * 2) / 2);
        BN_CHECK_EQ_I64(g_fx.holes[n0].cstat & BN_SPR_TYPE_MASK, BN_SPR_TYPE_WALL);
    }
    BN_CHECK(g_fx.nparts > 7);
    int32_t sparks = 0;
    for (int32_t k = 0; k < g_fx.nparts; ++k) sparks += g_fx.parts[k].pic >= BN_PIC_FX_SPARK && g_fx.parts[k].pic < BN_PIC_FX_SPARK + 4;
    BN_CHECK(sparks >= 6);                                           /* металл — искры */
    /* кровь: брызги, капли; гибель — лужа на полу, растёт */
    bn_coord cz, fz;
    bn_getzsofslope(g_w, sect, ex + 200, ey, &cz, &fz);
    const bn_event hit = fx_event(BN_FX_BULLET, ex + 200, ey, fz - 400 * 16, BN_MAT_FLESH, BN_SURF_SPRITE, sect);
    bn_wfx_event(&g_fx, g_w, &hit);
    const bn_event kick = fx_event(BN_FX_MELEE, ex + 200, ey, fz - 300 * 16, BN_MAT_FLESH, BN_SURF_SPRITE, 0);
    bn_wfx_event(&g_fx, g_w, &kick);
    int32_t chunks = 0;
    for (int32_t k = 0; k < g_fx.nparts; ++k) chunks += g_fx.parts[k].pic >= BN_PIC_FX_CHUNK && g_fx.parts[k].pic < BN_PIC_FX_CHUNK + 16;
    BN_CHECK(chunks >= 2);
    const int32_t s0 = g_fx.nstains;
    const bn_event die = fx_event(BN_FX_DEATH, ex + 200, ey, fz, BN_MAT_FLESH, BN_SURF_SPRITE, sect);
    bn_wfx_event(&g_fx, g_w, &die);
    BN_CHECK(g_fx.nstains > s0);
    const bn_wfx_part *pool = &g_fx.stains[s0];
    BN_CHECK_EQ_I64(pool->cstat & BN_SPR_TYPE_MASK, BN_SPR_TYPE_FLOOR);
    const uint8_t rep0 = pool->rep;
    BN_CHECK(pool->rep_to > rep0);
    /* частицы летят, падают и гаснут; лужа растёт; капли оставляют пятнышки */
    for (int32_t i = 0; i < 300; ++i) {
        tick(0);
        bn_wfx_tick(&g_fx, &g_sim, p->body);
        if (i % 30 == 0) g_fold = bn_hash_bytes(g_fold, &(uint64_t){ bn_wfx_hash(&g_fx) }, 8);
    }
    BN_CHECK(g_fx.stains[s0].rep > rep0);
    BN_CHECK(g_fx.nstains > s0 + 1);
    BN_CHECK_EQ_I64(g_fx.nparts, 0);
    BN_CHECK_EQ_I64(g_fx.nholes, 7);
    /* кадр: следы и пятна — спрайты-добавки в своих секторах */
    bn_camera cam = { ex, ey, ez, p->ang, 0, p->sector };
    bn_wfx_build(&g_fx, g_w, &cam, 0, &g_xs);
    BN_CHECK_EQ_I64(g_xs.n, g_fx.nholes + g_fx.nstains);
    int32_t linked = 0;
    for (int32_t s = 0; s < g_w->numsectors; ++s)
        for (int32_t k = g_xs.head[s]; k >= 0; k = g_xs.next[k]) { linked++; BN_CHECK_EQ_I64(g_xs.spr[k].sectnum, s); }
    BN_CHECK_EQ_I64(linked, g_xs.n);
    /* кольцо следов: 200 попаданий — не больше BN_WFX_HOLES, новые вытесняют старые */
    for (int32_t i = 0; i < 200; ++i) {
        const bn_event e = fx_event(BN_FX_BULLET, h.x, h.y, h.z, BN_MAT_CONCRETE, BN_SURF_WALL, h.wall);
        bn_wfx_event(&g_fx, g_w, &e);
    }
    BN_CHECK_EQ_I64(g_fx.nholes, BN_WFX_HOLES);
    BN_CHECK(g_fx.dropped > 0);                     /* частиц больше BN_WFX_PARTS — лишние не родились */
    BN_CHECK(g_fx.nparts <= BN_WFX_PARTS);
    g_fold = bn_hash_bytes(g_fold, &(uint64_t){ bn_wfx_hash(&g_fx) }, 8);
    /* своё тело: попадание в него не рисуется */
    tick(0);
    bn_event self = fx_event(BN_FX_BULLET, ex, ey, ez, BN_MAT_FLESH, BN_SURF_SPRITE, sect);
    self.sprite = p->body;
    g_sim.game.events[0] = self;
    g_sim.game.nevents = 1;
    const uint32_t ev0 = g_fx.events;
    bn_wfx_tick(&g_fx, &g_sim, p->body);
    BN_CHECK_EQ_I64(g_fx.events, ev0);
    /* скачок тиков (загрузка, перезапуск) — всё стёрто */
    g_sim.tick += 10;
    g_sim.game.nevents = 0;
    bn_wfx_tick(&g_fx, &g_sim, p->body);
    BN_CHECK_EQ_I64(g_fx.nparts + g_fx.nholes + g_fx.nstains, 0);
    printf("wfx fold 0x%016llx\n", (unsigned long long)g_fold);
    BN_CHECK_EQ_I64(g_fold, BN_WFX_FNV);
    bn_tileset_free(&g_ts);
}

/* M15.8 (DEVLOG #058): взрыв у пола — остывающий шар, клубы дыма, искры, обломки, копоть на полу; в воздухе — без
 * копоти; без кадров взрыва (старый пакет) — только искры и обломки. */
static void test_explosion(void)
{
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    add_fx_art();
    add_pack(BN_PIC_FX_FIREBALL, BN_PIC_FX2_END);
    start();
    bn_wfx_init(&g_fx, &g_ts);
    const bn_player *p = &g_sim.players[0];
    const int32_t x = (int32_t)(p->x_q8 >> 8) + 64, y = (int32_t)(p->y_q8 >> 8), sect = p->sector;
    bn_coord cz, fz;
    bn_getzsofslope(g_w, sect, x, y, &cz, &fz);
    tick(0);
    bn_wfx_tick(&g_fx, &g_sim, p->body);
    bn_event e = fx_event(BN_FX_EXPLOSION, x, y, fz - 16 * 16, BN_MAT_CONCRETE, BN_SURF_NONE, sect);
    e.vz = 640;
    bn_wfx_event(&g_fx, g_w, &e);
    int32_t ball = 0, smoke = 0, sparks = 0, chips = 0;
    for (int32_t k = 0; k < g_fx.nparts; ++k) {
        const int32_t pic = g_fx.parts[k].pic;
        ball += pic == BN_PIC_FX_FIREBALL;
        smoke += pic == BN_PIC_FX_SMOKE;
        sparks += pic >= BN_PIC_FX_SPARK && pic < BN_PIC_FX_SPARK + 4;
        chips += pic >= BN_PIC_FX_CHIP && pic < BN_PIC_FX_CHIP + 4;
    }
    printf("explosion: ball %d smoke %d sparks %d chips %d stains %d\n", (int)ball, (int)smoke, (int)sparks, (int)chips,
           (int)g_fx.nstains);
    BN_CHECK_EQ_I64(ball, 1);
    BN_CHECK_EQ_I64(smoke, 3);
    BN_CHECK_EQ_I64(sparks, 24);
    BN_CHECK_EQ_I64(chips, 8);
    BN_CHECK_EQ_I64(g_fx.nstains, 1);
    BN_CHECK(g_fx.stains[0].pic >= BN_PIC_FX_SCORCH && g_fx.stains[0].pic < BN_PIC_FX_SCORCH + 4);
    BN_CHECK_EQ_I64(g_fx.stains[0].cstat & BN_SPR_TYPE_MASK, BN_SPR_TYPE_FLOOR);
    uint64_t fold = BN_HASH_INIT;
    for (int32_t i = 0; i < 200; ++i) {
        tick(0);
        bn_wfx_tick(&g_fx, &g_sim, p->body);
        if (i % 20 == 0) fold = bn_hash_bytes(fold, &(uint64_t){ bn_wfx_hash(&g_fx) }, 8);
    }
    BN_CHECK_EQ_I64(g_fx.nparts, 0);                 /* всё догорело и упало */
    BN_CHECK_EQ_I64(g_fx.nstains, 1);                /* копоть осталась */
    /* в воздухе (выше 96 единиц над полом) — без копоти */
    e.z = fz - 200 * 16;
    bn_wfx_event(&g_fx, g_w, &e);
    BN_CHECK_EQ_I64(g_fx.nstains, 1);
    fold = bn_hash_bytes(fold, &(uint64_t){ bn_wfx_hash(&g_fx) }, 8);
    printf("explosion fold 0x%016llx\n", (unsigned long long)fold);
    BN_CHECK_EQ_U64(fold, BN_WFX_BOOM_FNV);
    bn_tileset_free(&g_ts);
    /* старый пакет без кадров взрыва: шара, дыма и копоти нет, искры и обломки — есть */
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    add_fx_art();
    bn_wfx_init(&g_fx, &g_ts);
    tick(0);
    bn_wfx_tick(&g_fx, &g_sim, p->body);
    e.z = fz - 16 * 16;
    bn_wfx_event(&g_fx, g_w, &e);
    BN_CHECK_EQ_I64(g_fx.nparts, 32);
    BN_CHECK_EQ_I64(g_fx.nstains, 0);
    bn_tileset_free(&g_ts);
}

int main(void)
{
    g_w = bn_world_create();
    BN_CHECK(g_w != NULL);
    if (!g_w) BN_TEST_MAIN_END();
    BN_RUN(test_sim_events);
    BN_RUN(test_recipes);
    BN_RUN(test_explosion);
    bn_world_destroy(g_w);
    BN_TEST_MAIN_END();
}
