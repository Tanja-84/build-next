/*
 * wfx.c — оформление мира: следы попаданий и кровь (M15.4, DEVLOG #057). Описание — bn_wfx.h.
 *
 * Как у пака ROOFRUN (ImpactFx.cs, GoreFx.cs автора; логика перенесена, код — свой): попадание в камень — облачко
 * пыли цвета поверхности, осколки с отскоком, след пули; в металл — искры и блик; в стекло — блестящие осколки;
 * в воду — всплеск; в тело — брызги и струя по ходу пули, капли (падая, оставляют пятнышки), брызги на стене за
 * телом; пинок — фонтан крови и ошмётки; гибель — растущая лужа. Механизмы (bn.actor{machine}) — искры.
 *
 * Единицы: x, y частиц — Q4 единиц XY; z — Z-единицы (16 на единицу XY), 1 м ≈ 400 единиц XY; 60 тиков в секунду.
 */
#include "bn_wfx.h"
#include "sim/bn_sim.h"
#include "sim/bn_game.h"
#include "world/bn_geom.h"
#include "world/bn_ray.h"
#include "world/bn_pics.h"
#include "core/bn_angle.h"
#include "core/bn_fixed.h"
#include "core/bn_hash.h"
#include <string.h>

enum {
    F_GRAV = 1u << 0,        /* падает */
    F_BOUNCE = 1u << 1,      /* на полу отскакивает и ложится (иначе — ложится сразу) */
    F_DIE_FLOOR = 1u << 2,   /* на полу исчезает (капли, искры) */
    F_SPLAT = 1u << 3,       /* исчезая на полу, оставляет пятнышко крови */
    F_DIR = 1u << 4,         /* кадр «течёт вправо»: зеркалится, если летит на экране влево */
    F_JET = 1u << 5,         /* струя: прямо на камеру или от неё — не видна */
    F_REST = 1u << 6,        /* лежит (без движения) */
    F_FADE = 1u << 7         /* последнюю четверть жизни — полупрозрачная */
};

#define GRAV       18                 /* Z-единиц за тик² (≈ 9,8 м/с²) */
#define HOLE_LIFE  3600               /* след пули — 60 с (у пака HoleLife = 60) */
#define STAIN_LIFE 2700               /* пятно крови — 45 с */

static uint32_t rnd(bn_wfx *fx, uint32_t n)
{
    fx->rng = fx->rng * 1664525u + 1013904223u;
    return n ? (fx->rng >> 8) % n : 0;
}

static int32_t rrange(bn_wfx *fx, int32_t lo, int32_t hi) { return hi <= lo ? lo : lo + (int32_t)rnd(fx, (uint32_t)(hi - lo + 1)); }

/* Жребий тянется только отдельными операторами: не два вызова rnd/rrange (или spread) в аргументах одной функции
 * и не по обе стороны одного «+» — порядок их вычисления в C не задан (gcc на x86-64 считает аргументы справа
 * налево, clang и Emscripten — слева направо), и кадр native разошёлся бы с браузером. */

static int tile_ok(const bn_tileset *ts, int32_t pic)
{
    return ts && pic >= 0 && pic < ts->count && ts->tiles[pic].data && ts->tiles[pic].data != ts->tiles[BN_PIC_TEST_F].data;
}

void bn_wfx_clear(bn_wfx *fx)
{
    fx->nparts = 0;
    fx->nholes = fx->hole_next = 0;
    fx->nstains = fx->stain_next = 0;
}

void bn_wfx_init(bn_wfx *fx, const bn_tileset *ts)
{
    memset(fx, 0, sizeof *fx);
    fx->ts = ts;
    fx->art = tile_ok(ts, BN_PIC_FX_DUST) && tile_ok(ts, BN_PIC_FX_BLOOD) && tile_ok(ts, BN_PIC_FX_END - 1);
    fx->blood = 1;
    fx->rng = 0x2545f491u;
}

/* ---- векторы: направления — Q14 (16384 = 1), Z — в единицах XY (не Z-единицах) ---- */

typedef struct { int32_t x, y, z; } v3;

static v3 v3_norm(int64_t x, int64_t y, int64_t z)
{
    const int64_t l = (int64_t)bn_isqrt64((uint64_t)(x * x + y * y + z * z));
    v3 r = { 0, 0, -16384 };
    if (l <= 0) return r;
    r.x = (int32_t)(x * 16384 / l);
    r.y = (int32_t)(y * 16384 / l);
    r.z = (int32_t)(z * 16384 / l);
    return r;
}

static v3 shot_dir(const bn_event *e)
{
    /* направление выстрела: XY — угол, Z — наклон луча (Z-единиц на 16384 XY → в единицы XY: /16) */
    return v3_norm(bn_cos_lerp(e->ang) >> 16, bn_sin_lerp(e->ang) >> 16, e->vz / 16);
}

/* Нормаль поверхности попадания навстречу выстрелу. */
static v3 surf_normal(const bn_world *w, const bn_event *e, v3 d)
{
    v3 n = { -d.x, -d.y, -d.z };
    if (e->surf == BN_SURF_FLOOR) { n.x = n.y = 0; n.z = -16384; }
    else if (e->surf == BN_SURF_CEIL) { n.x = n.y = 0; n.z = 16384; }
    else if (e->surf == BN_SURF_WALL && e->where >= 0 && e->where < w->numwalls) {
        const bn_wall *a = &w->walls[e->where], *b = &w->walls[a->point2];
        n = v3_norm((int64_t)b->y - a->y, -((int64_t)b->x - a->x), 0);
        if ((int64_t)n.x * d.x + (int64_t)n.y * d.y > 0) { n.x = -n.x; n.y = -n.y; }
    }
    return n;
}

static v3 reflect(v3 d, v3 n)
{
    const int64_t k = ((int64_t)d.x * n.x + (int64_t)d.y * n.y + (int64_t)d.z * n.z) >> 14;
    return v3_norm(d.x - ((2 * k * n.x) >> 14), d.y - ((2 * k * n.y) >> 14), d.z - ((2 * k * n.z) >> 14));
}

/* Направление разлёта: a·u + b·v + разброс j (все — доли 16384). */
static v3 spread(bn_wfx *fx, v3 u, int32_t a, v3 v, int32_t b, int32_t j)
{
    const int64_t x = (int64_t)u.x * a + (int64_t)v.x * b + (int64_t)rrange(fx, -j, j) * 16384;
    const int64_t y = (int64_t)u.y * a + (int64_t)v.y * b + (int64_t)rrange(fx, -j, j) * 16384;
    const int64_t z = (int64_t)u.z * a + (int64_t)v.z * b + (int64_t)rrange(fx, -j, j) * 16384;
    return v3_norm(x >> 14, y >> 14, z >> 14);
}

/* ---- частицы ---- */

static int32_t tile_h(const bn_wfx *fx, int32_t pic)
{
    return fx->ts && pic >= 0 && pic < fx->ts->count ? 1 << fx->ts->tiles[pic].hlog : 16;
}

static bn_wfx_part *part_new(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, int32_t pic,
                             uint8_t rep)
{
    if (fx->nparts >= BN_WFX_PARTS) { fx->dropped++; return NULL; }
    const int32_t s = bn_updatesector(w, x, y, sect);
    if (s < 0) return NULL;
    bn_wfx_part *p = &fx->parts[fx->nparts++];
    memset(p, 0, sizeof *p);
    p->x = x * 16;
    p->y = y * 16;
    p->z = z;
    p->sect = s;
    p->pic = pic;
    p->rep = p->rep_to = rep;
    p->frames = p->fticks = 1;
    p->life = 30;
    p->cstat = BN_SPR_CENTER;
    p->shade = w->sectors[s].floor.shade;
    p->hh = tile_h(fx, pic) * rep * 2;            /* полвысоты: высота кадра — th·rep·4 Z */
    return p;
}

/* скорость: направление d (Q14) × speed единиц XY за тик → единицы частицы */
static void part_vel(bn_wfx_part *p, v3 d, int32_t speed)
{
    p->vx = (int32_t)(((int64_t)d.x * speed) >> 10);           /* Q4: ×16 / 16384 */
    p->vy = (int32_t)(((int64_t)d.y * speed) >> 10);
    p->vz = (int32_t)(((int64_t)d.z * speed) >> 10);           /* Z-единиц: ×16 / 16384 */
}

/* ---- следы (кольца): след пули, пятно крови ---- */

static bn_wfx_part *decal_new(bn_wfx_part *ring, int32_t cap, int32_t *n, int32_t *next)
{
    bn_wfx_part *p = &ring[*next];
    *next = (*next + 1) % cap;
    if (*n < cap) ++*n;
    memset(p, 0, sizeof *p);
    p->frames = p->fticks = 1;
    p->flags = F_REST | F_FADE;
    return p;
}

/* Поверхность, на которой след не держится: двигается (двери, лифты, вода — сектор с тегом), наклон, решётка. */
static int sector_moves(const bn_world *w, int32_t s)
{
    return s < 0 || s >= w->numsectors || w->sectors[s].lotag != 0;
}

static int wall_holds(const bn_world *w, int32_t wall)
{
    if (wall < 0 || wall >= w->numwalls) return 0;
    const bn_wall *wl = &w->walls[wall];
    if (wl->cstat & BN_WALL_MASKED) return 0;
    if (sector_moves(w, bn_wall_sector(w, wall))) return 0;
    if (wl->nextsector >= 0 && sector_moves(w, wl->nextsector)) return 0;
    return 1;
}

static int plane_holds(const bn_world *w, int32_t s, int ceil)
{
    if (sector_moves(w, s)) return 0;
    const bn_plane *pl = ceil ? &w->sectors[s].ceiling : &w->sectors[s].floor;
    return !(pl->stat & (BN_PLANE_SLOPED | BN_PLANE_PARALLAX)) && pl->picnum != BN_PIC_WATER;
}

/* След на стене: спрайт-стена лицом к стрелку, на 2 единицы перед стеной. */
static void wall_decal(bn_wfx *fx, const bn_world *w, int stain, int32_t x, int32_t y, int32_t z, int32_t sect, v3 n,
                       int32_t pic, uint8_t rep, uint16_t life)
{
    const int32_t px = x + (int32_t)(((int64_t)n.x * 2) >> 14), py = y + (int32_t)(((int64_t)n.y * 2) >> 14);
    const int32_t s = bn_updatesector(w, px, py, sect);
    if (s < 0) return;
    bn_wfx_part *p = stain ? decal_new(fx->stains, BN_WFX_STAINS, &fx->nstains, &fx->stain_next)
                           : decal_new(fx->holes, BN_WFX_HOLES, &fx->nholes, &fx->hole_next);
    p->x = px * 16;
    p->y = py * 16;
    p->z = z;
    p->sect = s;
    p->pic = pic;
    p->rep = p->rep_to = rep;
    p->life = life;
    p->ang = bn_atan2(n.y, n.x);
    p->cstat = BN_SPR_TYPE_WALL | BN_SPR_CENTER | BN_SPR_ONESIDED;
    p->shade = w->sectors[s].floor.shade;
}

/* След на полу (или потолке): спрайт-пол на 1 единицу над плоскостью. rep_to > rep — растёт (лужа). */
static bn_wfx_part *plane_decal(bn_wfx *fx, const bn_world *w, int stain, int ceil, int32_t x, int32_t y, int32_t sect,
                                int32_t pic, uint8_t rep, uint8_t rep_to, uint16_t life)
{
    const int32_t s = bn_updatesector(w, x, y, sect);
    if (s < 0 || !plane_holds(w, s, ceil)) return NULL;
    bn_coord cz, fz;
    bn_getzsofslope(w, s, x, y, &cz, &fz);
    bn_wfx_part *p = stain ? decal_new(fx->stains, BN_WFX_STAINS, &fx->nstains, &fx->stain_next)
                           : decal_new(fx->holes, BN_WFX_HOLES, &fx->nholes, &fx->hole_next);
    p->x = x * 16;
    p->y = y * 16;
    p->z = ceil ? cz + 16 : fz - 16;
    p->sect = s;
    p->pic = pic;
    p->rep = rep;
    p->rep_to = rep_to;
    p->life = life;
    p->ang = (uint32_t)rnd(fx, 65536) << 16;
    p->cstat = (uint16_t)(BN_SPR_TYPE_FLOOR | (ceil ? 0 : BN_SPR_ONESIDED));
    p->shade = ceil ? w->sectors[s].ceiling.shade : w->sectors[s].floor.shade;
    return p;
}

/* ---- рецепты ---- */

static const uint8_t k_dust_tint[BN_MAT_COUNT] = { 0, 1, 2, 3, 0, 3, 2, 0, 2 };   /* по BN_MAT_* */

static void sparks(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, v3 r, v3 n, int32_t cnt)
{
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t pic = BN_PIC_FX_SPARK + rrange(fx, 0, 3);
        const uint8_t rep = (uint8_t)rrange(fx, 3, 5);
        bn_wfx_part *p = part_new(fx, w, x, y, z, sect, pic, rep);
        if (!p) return;
        const v3 dir = spread(fx, r, 10000, n, 6000, 6000);
        part_vel(p, dir, rrange(fx, 7, 16));
        p->life = (uint16_t)rrange(fx, 8, 20);
        p->flags = F_GRAV | F_DIE_FLOOR;
        p->shade = -16;
    }
    bn_wfx_part *g = part_new(fx, w, x, y, z, sect, BN_PIC_FX_GLINT, 10);
    if (g) { g->frames = 3; g->fticks = 2; g->life = 6; g->shade = -16; }
}

static void chips(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, uint8_t mat, v3 r, v3 n,
                  int32_t cnt)
{
    for (int32_t i = 0; i < cnt; ++i) {
        const uint8_t rep = (uint8_t)(mat == BN_MAT_GLASS || mat == BN_MAT_METAL ? rrange(fx, 7, 10) : rrange(fx, 10, 14));
        const int32_t pic = BN_PIC_FX_CHIP + mat * 4 + rrange(fx, 0, 3);
        bn_wfx_part *p = part_new(fx, w, x, y, z, sect, pic, rep);
        if (!p) return;
        const v3 dir = spread(fx, r, 8000, n, 8000, 8000);
        part_vel(p, dir, rrange(fx, 3, 9));
        p->life = (uint16_t)rrange(fx, 50, 100);
        p->flags = F_GRAV | F_BOUNCE | F_FADE;
    }
}

static void dust(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, uint8_t mat, v3 n)
{
    bn_wfx_part *p = part_new(fx, w, x + (int32_t)(((int64_t)n.x * 6) >> 14), y + (int32_t)(((int64_t)n.y * 6) >> 14), z,
                              sect, BN_PIC_FX_DUST + k_dust_tint[mat] * 6, (uint8_t)rrange(fx, 20, 28));
    if (!p) return;
    part_vel(p, n, 1);
    p->vz -= 6;                                     /* чуть вверх */
    p->frames = 6;
    p->fticks = 5;
    p->life = 30;
    p->cstat |= BN_SPR_TRANS;
    if (rnd(fx, 2)) p->cstat |= BN_SPR_XFLIP;
}

/* брызги крови по ходу удара (кадр «течёт вправо») и струи */
static void blood_spray(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, v3 d, uint32_t ang,
                        uint8_t rep, int32_t jets, int32_t drops)
{
    bn_wfx_part *p = part_new(fx, w, x, y, z, sect, BN_PIC_FX_SPLASH + rrange(fx, 0, 3) * 4, rep);
    if (p) { p->frames = 4; p->fticks = 3; p->life = 12; p->ang = ang; p->flags = F_DIR; part_vel(p, d, 1); }
    for (int32_t i = 0; i < jets; ++i) {
        const uint32_t ja = ang + (uint32_t)rrange(fx, -25, 25) * 11930465u;           /* ±25° (градус — 2³²/360) */
        v3 jd = v3_norm(bn_cos_lerp(ja) >> 16, bn_sin_lerp(ja) >> 16, d.z);
        const int32_t pic = BN_PIC_FX_JET + rrange(fx, 0, 7);
        const uint8_t rep_j = (uint8_t)rrange(fx, 10, 14);
        bn_wfx_part *j = part_new(fx, w, x + (int32_t)(((int64_t)jd.x * 12) >> 14), y + (int32_t)(((int64_t)jd.y * 12) >> 14), z,
                                  sect, pic, rep_j);
        if (!j) break;
        part_vel(j, jd, rrange(fx, 4, 7));
        j->vz -= 8;
        j->ang = ja;
        j->life = (uint16_t)rrange(fx, 12, 18);
        j->flags = F_DIR | F_JET | F_GRAV | F_DIE_FLOOR | F_FADE;
    }
    const v3 up = { 0, 0, -16384 };
    for (int32_t i = 0; i < drops; ++i) {
        const int32_t pic = BN_PIC_FX_DROP + rrange(fx, 0, 7);
        const uint8_t rep_q = (uint8_t)rrange(fx, 7, 11);
        bn_wfx_part *q = part_new(fx, w, x, y, z, sect, pic, rep_q);
        if (!q) break;
        const v3 dir = spread(fx, d, 12000, up, 5000, 7000);
        part_vel(q, dir, rrange(fx, 2, 7));
        q->life = 120;
        q->flags = F_GRAV | F_DIE_FLOOR | (rnd(fx, 3) == 0 ? F_SPLAT : 0);
    }
}

static void chunks(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, v3 d, int32_t cnt)
{
    const v3 up = { 0, 0, -16384 };
    for (int32_t i = 0; i < cnt; ++i) {
        const int32_t pic = BN_PIC_FX_CHUNK + rrange(fx, 0, 15);
        const uint8_t rep = (uint8_t)rrange(fx, 7, 10);
        bn_wfx_part *p = part_new(fx, w, x, y, z, sect, pic, rep);
        if (!p) return;
        const v3 dir = spread(fx, d, 11000, up, 7000, 6000);
        part_vel(p, dir, rrange(fx, 3, 8));
        p->life = (uint16_t)rrange(fx, 180, 240);                  /* лежат ~3,5 с (у пака — так же) */
        p->flags = F_GRAV | F_BOUNCE | F_FADE | F_SPLAT;
        if (rnd(fx, 2)) p->cstat |= BN_SPR_XFLIP;
    }
}

/* брызги на стене за телом (луч по ходу удара) или пятно на полу впереди */
static void blood_behind(bn_wfx *fx, const bn_world *w, int32_t x, int32_t y, int32_t z, int32_t sect, v3 d, int32_t big)
{
    bn_rayhit h;
    const int32_t vz = d.z * 16 + 1200;                            /* чуть вниз */
    bn_hitscan(w, x, y, z, sect, d.x, d.y, vz, 0, big ? 420 : 300, &h);
    if (h.type == BN_HIT_WALL && !h.sky && wall_holds(w, h.wall)) {
        const bn_wall *a = &w->walls[h.wall], *b = &w->walls[a->point2];
        v3 n = v3_norm((int64_t)b->y - a->y, -((int64_t)b->x - a->x), 0);
        if ((int64_t)n.x * d.x + (int64_t)n.y * d.y > 0) { n.x = -n.x; n.y = -n.y; }
        const int32_t pic = BN_PIC_FX_BLOOD + rrange(fx, 0, 3);
        const uint8_t rep = (uint8_t)(big ? rrange(fx, 12, 18) : rrange(fx, 7, 11));
        wall_decal(fx, w, 1, h.x, h.y, h.z, h.sector, n, pic, rep, STAIN_LIFE);
        return;
    }
    if (h.type == BN_HIT_SECTOR && h.plane == BN_PLANE_FLOOR && !h.sky) {
        const int32_t pic = BN_PIC_FX_BLOOD + (big ? 0 : 4) + rrange(fx, 0, 3);
        const uint8_t rep_to = (uint8_t)(big ? rrange(fx, 12, 16) : 8);
        plane_decal(fx, w, 1, 0, h.x, h.y, h.sector, pic, (uint8_t)(big ? 10 : 8), rep_to, STAIN_LIFE);
    }
}

/* M15.8: взрыв (Explosion_Grenade пака: огненный шар, дым, искры, обломки, копоть; логика своя). Огненный шар первых
 * 0,4 с — спрайт симуляции (77…80); здесь — что после: шар остывает в дым, клубы дыма поднимаются, искры и обломки
 * разлетаются, на полу под взрывом (если он у пола) — пятно копоти. Размеры — от радиуса взрыва. */
static void explosion(bn_wfx *fx, const bn_world *w, const bn_event *e, int32_t sect)
{
    const int32_t r = e->vz > 64 ? e->vz : 64;
    const int32_t x = e->x, y = e->y, z = e->z;
    if (tile_ok(fx->ts, BN_PIC_FX2_END - 1)) {
        /* тайл 64 точки × rep/4 = 16·rep единиц: шар — с радиус, дым — 0,6…0,8 радиуса */
        const uint8_t rep_ball = (uint8_t)bn_clamp32(r / 14, 16, 96);
        bn_wfx_part *b = part_new(fx, w, x, y, z - 512, sect, BN_PIC_FX_FIREBALL, rep_ball);
        if (b) { b->frames = 8; b->fticks = 9; b->life = 72; b->vz = -5; b->cstat |= BN_SPR_TRANS; }
        for (int32_t k = 0; k < 3; ++k) {
            const int32_t dx = rrange(fx, -r / 4, r / 4);
            const int32_t dy = rrange(fx, -r / 4, r / 4);
            const int32_t rr = rrange(fx, r * 6 / 10, r * 8 / 10);
            bn_wfx_part *p = part_new(fx, w, x + dx, y + dy, z - 256, sect, BN_PIC_FX_SMOKE, (uint8_t)bn_clamp32(rr / 16, 12, 80));
            if (!p) break;
            p->frames = 8;
            p->fticks = (uint8_t)rrange(fx, 11, 15);
            p->life = (uint16_t)(p->fticks * 8 + 8);
            p->vz = -rrange(fx, 6, 11);
            p->cstat |= BN_SPR_TRANS;
            if (rnd(fx, 2)) p->cstat |= BN_SPR_XFLIP;
        }
        /* копоть: взрыв у пола (не выше 96 единиц) */
        bn_coord cz, fz;
        bn_getzsofslope(w, sect, x, y, &cz, &fz);
        if (fz - z < 96 * 16) {
            const int32_t pic = BN_PIC_FX_SCORCH + rrange(fx, 0, 3);
            const uint8_t rep = (uint8_t)bn_clamp32(r / 20, 12, 64);
            plane_decal(fx, w, 1, 0, x, y, sect, pic, rep, rep, STAIN_LIFE);
        }
    }
    /* искры во все стороны (больше вверх) и обломки */
    const v3 up = { 0, 0, -16384 };
    for (int32_t i = 0; i < 24; ++i) {
        const int32_t pic = BN_PIC_FX_SPARK + rrange(fx, 0, 3);
        const uint8_t rep = (uint8_t)rrange(fx, 4, 7);
        bn_wfx_part *p = part_new(fx, w, x, y, z - 128, sect, pic, rep);
        if (!p) break;
        const v3 dir = spread(fx, up, 6000, up, 0, 16000);
        part_vel(p, dir, rrange(fx, 12, 30));
        p->life = (uint16_t)rrange(fx, 20, 60);
        p->flags = F_GRAV | F_DIE_FLOOR;
        p->shade = -16;
    }
    for (int32_t i = 0; i < 8; ++i) {
        const uint8_t rep = (uint8_t)rrange(fx, 10, 16);
        const int32_t pic = BN_PIC_FX_CHIP + BN_MAT_CONCRETE * 4 + rrange(fx, 0, 3);
        bn_wfx_part *p = part_new(fx, w, x, y, z - 128, sect, pic, rep);
        if (!p) break;
        const v3 dir = spread(fx, up, 9000, up, 0, 14000);
        part_vel(p, dir, rrange(fx, 8, 18));
        p->life = (uint16_t)rrange(fx, 80, 140);
        p->flags = F_GRAV | F_BOUNCE | F_FADE;
    }
}

/* без кадров пака — как до M15.4: искры BN_PIC_PUFF на 10 тиков, на 8 единиц ближе к стрелку */
static void puff(bn_wfx *fx, const bn_world *w, const bn_event *e, int32_t sect, v3 d)
{
    bn_wfx_part *p = part_new(fx, w, e->x - (int32_t)(((int64_t)d.x * 8) >> 14), e->y - (int32_t)(((int64_t)d.y * 8) >> 14),
                              e->z - (int32_t)(((int64_t)d.z * 128) >> 14), sect, BN_PIC_PUFF, 10);
    if (p) { p->life = 10; p->shade = -16; }
}

static void on_event(bn_wfx *fx, const bn_world *w, const bn_event *e)
{
    const v3 d = shot_dir(e);
    int32_t sect = -1;
    if (e->sprite >= 0 && e->sprite < BN_MAXSPRITES) sect = w->sprites[e->sprite].sectnum;
    else if (e->surf == BN_SURF_WALL) sect = bn_wall_sector(w, e->where);
    else sect = e->where;
    if (e->sprite < 0 && e->surf == BN_SURF_SPRITE) sect = bn_updatesector(w, e->x, e->y, sect >= 0 && sect < w->numsectors ? sect : -1);
    if (sect < 0 || sect >= w->numsectors) return;
    if (!fx->art) {
        if (e->id == BN_FX_BULLET || e->id == BN_FX_HEADSHOT) puff(fx, w, e, sect, d);
        return;
    }
    const v3 n = surf_normal(w, e, d);
    const uint8_t mat = e->mat < BN_MAT_COUNT ? e->mat : BN_MAT_CONCRETE;
    /* точка — на 4 единицы перед поверхностью, чтобы частицы не родились за стеной */
    const int32_t x = e->x + (int32_t)(((int64_t)n.x * 4) >> 14), y = e->y + (int32_t)(((int64_t)n.y * 4) >> 14);
    const int32_t z = e->z + (int32_t)(((int64_t)n.z * 64) >> 14);
    switch (e->id) {
    case BN_FX_BULLET:
        if (mat == BN_MAT_FLESH) {
            if (!fx->blood) break;
            const uint8_t rep = (uint8_t)rrange(fx, 14, 19);
            const int32_t jets = (int32_t)rnd(fx, 2) + 1, drops = rrange(fx, 4, 8);
            blood_spray(fx, w, x, y, z, sect, d, e->ang, rep, jets, drops);
            if (rnd(fx, 2) == 0) blood_behind(fx, w, x, y, z, sect, d, 0);
            break;
        }
        if (mat == BN_MAT_WATER) {
            bn_wfx_part *p = part_new(fx, w, x, y, e->z - 32, sect, BN_PIC_FX_WATER, (uint8_t)rrange(fx, 14, 18));
            if (p) { p->frames = 4; p->fticks = 4; p->life = 16; p->cstat |= BN_SPR_TRANS; p->vz = -10; }
            break;
        }
        {
            const v3 r = reflect(d, n);
            if (mat == BN_MAT_METAL) {
                sparks(fx, w, x, y, z, sect, r, n, rrange(fx, 6, 11));
                chips(fx, w, x, y, z, sect, mat, r, n, rrange(fx, 0, 2));
            } else {
                dust(fx, w, x, y, z, sect, mat, n);
                chips(fx, w, x, y, z, sect, mat, r, n, mat == BN_MAT_GLASS ? rrange(fx, 5, 8) : rrange(fx, 3, 6));
                if (mat == BN_MAT_GLASS || rnd(fx, 3) == 0) {
                    bn_wfx_part *g = part_new(fx, w, x, y, z, sect, BN_PIC_FX_GLINT, 8);
                    if (g) { g->frames = 3; g->fticks = 2; g->life = 6; g->shade = -16; }
                }
            }
            if (e->surf == BN_SURF_SPRITE) break;
            const int32_t hole = BN_PIC_FX_HOLE + (mat < 7 ? mat : 0) * 2 + rrange(fx, 0, 1);
            const uint8_t rep = (uint8_t)(mat == BN_MAT_GLASS ? rrange(fx, 20, 24) : rrange(fx, 15, 19));
            if (e->surf == BN_SURF_WALL && wall_holds(w, e->where)) wall_decal(fx, w, 0, e->x, e->y, e->z, sect, n, hole, rep, HOLE_LIFE);
            else if (e->surf == BN_SURF_FLOOR || e->surf == BN_SURF_CEIL)
                plane_decal(fx, w, 0, e->surf == BN_SURF_CEIL, e->x, e->y, sect, hole, rep, rep, HOLE_LIFE);
        }
        break;
    case BN_FX_HEADSHOT:                                /* DEVLOG #060: в голову — фонтан, ошмётки, брызги за спину */
        if (mat != BN_MAT_FLESH) { sparks(fx, w, x, y, z, sect, d, n, rrange(fx, 8, 12)); break; }
        if (!fx->blood) break;
        blood_spray(fx, w, x, y, z, sect, d, e->ang, (uint8_t)rrange(fx, 18, 23), rrange(fx, 2, 3), rrange(fx, 9, 14));
        chunks(fx, w, x, y, z, sect, d, rrange(fx, 1, 3));
        blood_behind(fx, w, x, y, z, sect, d, 1);
        break;
    case BN_FX_MELEE:
        if (mat != BN_MAT_FLESH) { sparks(fx, w, x, y, z, sect, d, n, rrange(fx, 8, 12)); break; }
        if (!fx->blood) break;
        {
            /* where: 0 — пинок, 1 — толчок, 2 — клинок (DEVLOG #061: рубленая рана — больше струй и капель) */
            const uint8_t rep = (uint8_t)rrange(fx, 18, 24);
            const int32_t jets = e->where == 2 ? rrange(fx, 3, 4) : e->where == 0 ? rrange(fx, 2, 3) : 1;
            const int32_t drops = e->where == 2 ? rrange(fx, 14, 20) : e->where == 0 ? rrange(fx, 10, 16) : rrange(fx, 5, 8);
            blood_spray(fx, w, x, y, z, sect, d, e->ang, rep, jets, drops);
        }
        if (e->where != 1) chunks(fx, w, x, y, z, sect, d, e->where == 2 ? rrange(fx, 1, 3) : rrange(fx, 2, 4));
        blood_behind(fx, w, x, y, z, sect, d, e->where != 1);
        break;
    case BN_FX_EXPLOSION:
        explosion(fx, w, e, sect);
        break;
    case BN_FX_DEATH:
        if (mat != BN_MAT_FLESH) { sparks(fx, w, e->x, e->y, e->z - 2048, sect, d, n, rrange(fx, 12, 16)); break; }
        if (!fx->blood) break;
        {
            /* лужа под телом растёт ~1,5 с; чуть по ходу удара — тело падает туда */
            const int32_t px = e->x + (int32_t)(((int64_t)d.x * 48) >> 14), py = e->y + (int32_t)(((int64_t)d.y * 48) >> 14);
            const int32_t pic = BN_PIC_FX_BLOOD + rrange(fx, 0, 3);
            const uint8_t rep_to = (uint8_t)rrange(fx, 16, 22);
            bn_wfx_part *p = plane_decal(fx, w, 1, 0, px, py, sect, pic, 4, rep_to, STAIN_LIFE);
            if (p) p->flags &= (uint8_t)~F_REST;                    /* растёт: rep → rep_to */
            blood_spray(fx, w, e->x, e->y, e->z - 4096, sect, d, e->ang, 16, 1, rrange(fx, 4, 7));
        }
        break;
    default:
        break;
    }
}

void bn_wfx_event(bn_wfx *fx, const bn_world *w, const bn_event *e)
{
    if (fx->world != (const void *)w) { bn_wfx_clear(fx); fx->world = w; }
    fx->events++;
    on_event(fx, w, e);
}

/* ---- тик ---- */

static void part_die(bn_wfx *fx, int32_t i) { fx->parts[i] = fx->parts[--fx->nparts]; }

static void step(bn_wfx *fx, const bn_world *w, int32_t i)
{
    bn_wfx_part *p = &fx->parts[i];
    if (p->flags & F_GRAV) p->vz += GRAV;
    int32_t nx = p->x + p->vx, ny = p->y + p->vy, nz = p->z + p->vz;
    int32_t s = p->sect;
    if (nx >> 4 != p->x >> 4 || ny >> 4 != p->y >> 4) {
        s = bn_updatesector(w, nx >> 4, ny >> 4, p->sect);
        if (s < 0) {                                                /* в стену: осколок отскакивает и падает */
            if (!(p->flags & F_BOUNCE)) { part_die(fx, i); return; }
            nx = p->x; ny = p->y; s = p->sect;
            p->vx = -p->vx / 3; p->vy = -p->vy / 3;
        }
    }
    bn_coord cz, fz;
    bn_getzsofslope(w, s, nx >> 4, ny >> 4, &cz, &fz);
    if (nz < cz + p->hh) { nz = cz + p->hh; if (p->vz < 0) p->vz = -p->vz / 2; }
    if (nz > fz - p->hh) {
        nz = fz - p->hh;
        const int water = w->sectors[s].floor.picnum == BN_PIC_WATER || w->sectors[s].lotag == BN_ST_WATER_SURFACE;
        if ((p->flags & F_DIE_FLOOR) || water) {
            if ((p->flags & F_SPLAT) && !water) {
                const int32_t pic = BN_PIC_FX_BLOOD + 4 + rrange(fx, 0, 3);
                const uint8_t rep = (uint8_t)rrange(fx, 4, 7);
                plane_decal(fx, w, 1, 0, nx >> 4, ny >> 4, s, pic, rep, 0, STAIN_LIFE / 2);
            }
            part_die(fx, i);
            return;
        }
        if ((p->flags & F_BOUNCE) && p->vz > GRAV * 5) {
            p->vz = -p->vz * 3 / 10;
            p->vx = p->vx * 6 / 10;
            p->vy = p->vy * 6 / 10;
        } else {
            p->vx = p->vy = p->vz = 0;
            if (p->flags & F_SPLAT) {
                const int32_t pic = BN_PIC_FX_BLOOD + 4 + rrange(fx, 0, 3);
                const uint8_t rep = (uint8_t)rrange(fx, 5, 8);
                plane_decal(fx, w, 1, 0, nx >> 4, ny >> 4, s, pic, rep, 0, STAIN_LIFE / 2);
                p->flags &= (uint8_t)~F_SPLAT;
            }
            p->flags |= F_REST;
        }
    }
    p->x = nx; p->y = ny; p->z = nz; p->sect = s;
}

static void age_ring(bn_wfx_part *ring, int32_t n)
{
    for (int32_t i = 0; i < n; ++i) {
        bn_wfx_part *p = &ring[i];
        if (p->age < p->life) p->age++;
        if (p->rep_to > p->rep && (p->age & 3) == 0) p->rep++;      /* лужа растёт */
    }
}

void bn_wfx_tick(bn_wfx *fx, const bn_sim_state *s, int32_t self_sprite)
{
    const bn_world *w = s->world;
    if (!w) { bn_wfx_clear(fx); fx->world = NULL; return; }
    if (fx->world != (const void *)w || s->tick != fx->tick + 1) bn_wfx_clear(fx);
    fx->world = w;
    fx->tick = s->tick;
    for (int32_t i = 0; i < fx->nparts;) {
        bn_wfx_part *p = &fx->parts[i];
        if (++p->age >= p->life || p->sect < 0 || p->sect >= w->numsectors) { part_die(fx, i); continue; }
        if (!(p->flags & F_REST)) {
            const int32_t n0 = fx->nparts;
            step(fx, w, i);
            if (fx->nparts < n0) continue;                          /* погибла: на месте i — последняя, ещё не сдвинутая */
        }
        ++i;
    }
    age_ring(fx->holes, fx->nholes);
    age_ring(fx->stains, fx->nstains);
    const bn_game *g = &s->game;
    for (int32_t i = 0; i < g->nevents; ++i) {
        const bn_event *e = &g->events[i];
        if (e->type != BN_EV_FX) continue;
        if (self_sprite >= 0 && e->sprite == self_sprite && e->id != BN_FX_DEATH) continue;
        fx->events++;
        on_event(fx, w, e);
    }
}

/* ---- кадр ---- */

static void emit(bn_xsprites *out, const bn_wfx_part *p, int32_t alpha_q16, const bn_camera *cam)
{
    if (out->n >= BN_XSPR_MAX || p->age >= p->life) return;
    int32_t pic = p->pic;
    if (p->frames > 1) { const int32_t f = p->age / (p->fticks ? p->fticks : 1); pic += f < p->frames ? f : p->frames - 1; }
    uint16_t cstat = p->cstat;
    if (p->flags & F_DIR) {
        /* куда летит на экране: вправо камеры (−sin a, cos a) — кадр как есть, влево — зеркально */
        const int64_t lat = (-(int64_t)bn_cos_lerp(p->ang) * bn_sin_lerp(cam->ang) + (int64_t)bn_sin_lerp(p->ang) * bn_cos_lerp(cam->ang)) >> 30;
        if ((p->flags & F_JET) && (lat < 0 ? -lat : lat) < 429496730) return;   /* |sin| < 0,4 */
        if (lat < 0) cstat ^= BN_SPR_XFLIP;
    }
    if ((p->flags & F_FADE) && p->age * 4 >= p->life * 3) cstat |= BN_SPR_TRANS;
    if ((p->flags & F_FADE) && p->age * 8 >= p->life * 7) cstat |= BN_SPR_TRANS_REV;
    if ((cstat & BN_SPR_TRANS) && p->frames > 1 && p->age * 2 >= p->life) cstat |= BN_SPR_TRANS_REV;
    bn_sprite *sp = &out->spr[out->n++];
    memset(sp, 0, sizeof *sp);
    const int32_t a = (p->flags & F_REST) ? 0 : alpha_q16;
    sp->x = (bn_coord)((p->x + (int32_t)(((int64_t)p->vx * a) >> 16)) >> 4);
    sp->y = (bn_coord)((p->y + (int32_t)(((int64_t)p->vy * a) >> 16)) >> 4);
    sp->z = (bn_coord)(p->z + (int32_t)(((int64_t)p->vz * a) >> 16));
    sp->sectnum = p->sect;
    sp->picnum = pic;
    sp->cstat = cstat;
    sp->shade = p->shade;
    sp->xrepeat = sp->yrepeat = p->rep;
    sp->ang = p->ang;
    sp->owner = -1;
}

void bn_wfx_build(const bn_wfx *fx, const bn_world *w, const bn_camera *cam, int32_t alpha_q16, bn_xsprites *out)
{
    out->n = 0;
    if (w && fx->world == (const void *)w) {
        for (int32_t i = 0; i < fx->nstains; ++i) emit(out, &fx->stains[i], 0, cam);
        for (int32_t i = 0; i < fx->nholes; ++i) emit(out, &fx->holes[i], 0, cam);
        for (int32_t i = 0; i < fx->nparts; ++i) emit(out, &fx->parts[i], alpha_q16, cam);
    }
    bn_xspr_link(out, w ? w->numsectors : 0);
}

static uint64_t hash_ring(uint64_t h, const bn_wfx_part *p, int32_t n)
{
    for (int32_t i = 0; i < n; ++i) {
        const int32_t v[12] = { p[i].x, p[i].y, p[i].z, p[i].vx, p[i].vy, p[i].vz, p[i].sect, p[i].pic, (int32_t)p[i].ang,
                                p[i].age | p[i].life << 16, p[i].cstat | p[i].rep << 16 | p[i].rep_to << 24, p[i].flags };
        h = bn_hash_bytes(h, v, sizeof v);
    }
    return h;
}

uint64_t bn_wfx_hash(const bn_wfx *fx)
{
    uint64_t h = BN_HASH_INIT;
    h = hash_ring(h, fx->parts, fx->nparts);
    h = hash_ring(h, fx->holes, fx->nholes);
    h = hash_ring(h, fx->stains, fx->nstains);
    return h;
}
