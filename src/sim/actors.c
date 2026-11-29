/*
 * actors.c — актёры: игровое состояние спрайтов (тела игроков, враги, снаряды, эффекты,
 * предметы). Слоты bn_game.actors, связь со спрайтом — bn_game.actor_of[sprite].
 *
 * M5.1: тела игроков и обломки. Враги, снаряды и предметы — M5.3 (тот же каркас).
 */
#include "game_internal.h"
#include "core/bn_fixed.h"
#include "core/bn_hash.h"
#include "world/bn_geom.h"
#include <string.h>

#define Z16(u) ((u) * 16)

int32_t bn_act_alloc(bn_game *g, int32_t sprite, uint8_t kind)
{
    for (int32_t i = 0; i < BN_GAME_MAX_ACTORS; ++i) {
        bn_actor *a = &g->actors[i];
        if (a->sprite >= 0) continue;
        memset(a, 0, sizeof *a);
        a->sprite = sprite;
        a->kind = kind;
        a->owner = -1;
        a->target = -1;
        a->born = g->tick;
        g->actor_of[sprite] = (int16_t)i;
        if (i + 1 > g->nactors_hi) g->nactors_hi = i + 1;
        return i;
    }
    g->overflow++;
    return -1;
}

void bn_act_free_sprite(bn_sim_state *s, int32_t sprite)
{
    bn_game *g = G(s);
    const int32_t a = g->actor_of[sprite];
    if (a >= 0) { g->actors[a].sprite = -1; g->actor_of[sprite] = -1; }
    bn_g_lerp_forget_sprite(g, sprite);
    bn_sprite_delete(s->world, sprite);
}

int bn_act_is_body(uint8_t kind)
{
    return kind == BN_ACT_PLAYER || kind == BN_ACT_TROOPER || kind == BN_ACT_DRONE;
}

/* Новый спрайт с актёром. −1 — нет места. */
static int32_t spawn(bn_sim_state *s, int32_t sector, int16_t stat, uint8_t kind, int32_t picnum,
                     int32_t x, int32_t y, int32_t z)
{
    bn_world *w = s->world;
    if (sector < 0) return -1;
    const int32_t j = bn_sprite_insert(w, sector, stat);
    if (j < 0) { G(s)->overflow++; return -1; }
    bn_sprite *sp = &w->sprites[j];
    sp->x = x; sp->y = y; sp->z = z;
    sp->picnum = picnum;
    sp->xrepeat = sp->yrepeat = 32;
    sp->clipdist = 16;
    sp->owner = -1;
    const int32_t a = bn_act_alloc(G(s), j, kind);
    if (a < 0) { bn_sprite_delete(w, j); return -1; }
    G(s)->actors[a].x_q8 = bn_shl64(x, 8);
    G(s)->actors[a].y_q8 = bn_shl64(y, 8);
    G(s)->actors[a].z_q8 = bn_shl64(z, 8);
    return j;
}

void bn_act_init(bn_sim_state *s)
{
    bn_game *g = G(s);
    bn_world *w = s->world;
    /* тела игроков с прошлого подключения к этому миру (тесты подключают мир повторно) */
    while (w->head_stat[BN_STAT_PLAYER] >= 0) bn_sprite_delete(w, w->head_stat[BN_STAT_PLAYER]);
    /* тела игроков: блокируют и принимают попадания (враги стреляют по ним) */
    for (uint32_t p = 0; p < s->nplayers; ++p) {
        bn_player *pl = &s->players[p];
        const int32_t j = spawn(s, pl->sector, BN_STAT_PLAYER, BN_ACT_PLAYER, BN_PIC_SENTRY,
                                (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), (int32_t)(pl->z_q8 >> 8));
        if (j < 0) { pl->body = -1; continue; }
        bn_sprite *sp = &s->world->sprites[j];
        sp->cstat = BN_SPR_BLOCK | BN_SPR_HITSCAN;
        sp->clipdist = (uint8_t)(s->tuning.radius / 4);
        sp->xrepeat = (uint8_t)(s->tuning.radius / 8);
        sp->yrepeat = (uint8_t)(s->tuning.stand_height / 256);
        sp->ang = pl->ang;
        g->actors[g->actor_of[j]].target = (int32_t)p;
        pl->body = j;
    }
}

void bn_act_player_bodies(bn_sim_state *s)
{
    for (uint32_t p = 0; p < s->nplayers; ++p) bn_act_player_body(s, (int32_t)p);
}

void bn_act_player_body(bn_sim_state *s, int32_t p)
{
    bn_world *w = s->world;
    {
        const bn_player *pl = &s->players[p];
        if (pl->body < 0 || pl->sector < 0) return;
        bn_sprite *sp = &w->sprites[pl->body];
        if (sp->sectnum != pl->sector) bn_sprite_change_sect(w, pl->body, pl->sector);
        sp->x = (bn_coord)(pl->x_q8 >> 8);
        sp->y = (bn_coord)(pl->y_q8 >> 8);
        sp->z = (bn_coord)(pl->z_q8 >> 8);
        sp->ang = pl->ang;
        sp->yrepeat = (uint8_t)(pl->height / 256);
        const int dead = G(s)->pl[p].dead != 0;
        sp->cstat = dead ? 0 : (uint16_t)(BN_SPR_BLOCK | BN_SPR_HITSCAN);
    }
}

int32_t bn_act_bodies(bn_sim_state *s, bn_g_body *out, int32_t max)
{
    (void)s; (void)out; (void)max;
    return 0;                                   /* враги — M5.3 */
}

void bn_act_body_moved(bn_sim_state *s, int32_t actor, int32_t sector)
{
    bn_game *g = G(s);
    bn_actor *a = &g->actors[actor];
    if (a->sprite < 0) return;
    bn_sprite *sp = &s->world->sprites[a->sprite];
    if (sector >= 0 && sector != sp->sectnum) bn_sprite_change_sect(s->world, a->sprite, sector);
    sp->x = (bn_coord)(a->x_q8 >> 8);
    sp->y = (bn_coord)(a->y_q8 >> 8);
    sp->z = (bn_coord)(a->z_q8 >> 8);
}

void bn_act_spawn_debris(bn_sim_state *s, int32_t x, int32_t y, int32_t z, int32_t sector, int32_t n)
{
    bn_game *g = G(s);
    for (int32_t k = 0; k < n; ++k) {
        const int32_t j = spawn(s, sector, BN_STAT_FX, BN_ACT_DEBRIS, BN_PIC_DEBRIS, x, y, z);
        if (j < 0) return;
        bn_actor *a = &g->actors[g->actor_of[j]];
        s->world->sprites[j].xrepeat = s->world->sprites[j].yrepeat = 12;
        const bn_angle ang = (bn_angle)bn_g_rand(s, 0, 65535) << 16;
        const int32_t sp = bn_g_rand(s, 64, 256);           /* единиц/с */
        a->vx_q8 = ((int64_t)bn_cos_lerp(ang) >> 22) * sp / 60;
        a->vy_q8 = ((int64_t)bn_sin_lerp(ang) >> 22) * sp / 60;
        a->vz_q8 = -bn_shl64(Z16(bn_g_rand(s, 200, 500)), 8) / 60;
        a->timer = bn_g_rand(s, 40, 90);
    }
}

/* обломок: летит по баллистике, на полу останавливается, исчезает по таймеру */
static void debris_tick(bn_sim_state *s, int32_t ai)
{
    bn_game *g = G(s);
    bn_world *w = s->world;
    bn_actor *a = &g->actors[ai];
    const int32_t j = a->sprite;
    if (--a->timer <= 0) { bn_act_free_sprite(s, j); return; }
    const int32_t sect = w->sprites[j].sectnum;
    a->vz_q8 += bn_shl64(Z16(2400), 8) / 3600;
    int64_t nx = a->x_q8 + a->vx_q8, ny = a->y_q8 + a->vy_q8, nz = a->z_q8 + a->vz_q8;
    int32_t ns = bn_updatesector(w, (bn_coord)(nx >> 8), (bn_coord)(ny >> 8), sect);
    if (ns < 0) { nx = a->x_q8; ny = a->y_q8; ns = sect; a->vx_q8 = -a->vx_q8 / 2; a->vy_q8 = -a->vy_q8 / 2; }
    bn_coord cz, fz;
    bn_getzsofslope(w, ns, (bn_coord)(nx >> 8), (bn_coord)(ny >> 8), &cz, &fz);
    if (nz >= bn_shl64(fz, 8)) { nz = bn_shl64(fz, 8); a->vx_q8 = a->vy_q8 = a->vz_q8 = 0; }
    if (nz < bn_shl64(cz, 8)) { nz = bn_shl64(cz, 8); a->vz_q8 = 0; }
    a->x_q8 = nx; a->y_q8 = ny; a->z_q8 = nz;
    bn_act_body_moved(s, ai, ns);
}

void bn_act_tick(bn_sim_state *s)
{
    bn_game *g = G(s);
    for (int32_t i = 0; i < g->nactors_hi; ++i) {
        const bn_actor *a = &g->actors[i];
        if (a->sprite < 0) continue;
        switch (a->kind) {
        case BN_ACT_DEBRIS: debris_tick(s, i); break;
        default: break;
        }
    }
}

void bn_act_lerp_begin(bn_sim_state *s)
{
    bn_game *g = G(s);
    const bn_world *w = s->world;
    for (int32_t i = 0; i < g->nactors_hi; ++i) {
        const bn_actor *a = &g->actors[i];
        if (a->sprite < 0 || a->kind == BN_ACT_ITEM || a->kind == BN_ACT_CORPSE || a->kind == BN_ACT_LAMP) continue;
        const bn_sprite *sp = &w->sprites[a->sprite];
        bn_g_lerp_add(g, BN_LERP_SPRX, a->sprite, sp->x);
        bn_g_lerp_add(g, BN_LERP_SPRY, a->sprite, sp->y);
        bn_g_lerp_add(g, BN_LERP_SPRZ, a->sprite, sp->z);
    }
}

uint64_t bn_act_hash(uint64_t h, const bn_game *g)
{
    h = bn_hash_u32(h, (uint32_t)g->nactors_hi);
    for (int32_t i = 0; i < g->nactors_hi; ++i) {
        const bn_actor *a = &g->actors[i];
        if (a->sprite < 0) continue;
        h = bn_hash_u32(h, (uint32_t)i);
        h = bn_hash_u32(h, (uint32_t)a->sprite);
        h = bn_hash_u32(h, (uint32_t)a->kind | ((uint32_t)a->state << 8) | ((uint32_t)a->flags << 16));
        h = bn_hash_u32(h, (uint32_t)a->health);
        h = bn_hash_u32(h, (uint32_t)a->timer);
        h = bn_hash_u32(h, (uint32_t)a->timer2);
        h = bn_hash_u32(h, (uint32_t)a->owner);
        h = bn_hash_u32(h, (uint32_t)a->target);
        h = bn_hash_u64(h, (uint64_t)a->x_q8);
        h = bn_hash_u64(h, (uint64_t)a->y_q8);
        h = bn_hash_u64(h, (uint64_t)a->z_q8);
        h = bn_hash_u64(h, (uint64_t)a->vx_q8);
        h = bn_hash_u64(h, (uint64_t)a->vy_q8);
        h = bn_hash_u64(h, (uint64_t)a->vz_q8);
        h = bn_hash_u32(h, a->born);
    }
    return h;
}
