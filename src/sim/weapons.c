/*
 * weapons.c — здоровье, броня, оружие, предметы и смерть игрока (M5, spec v2 §7 M5).
 *
 * Оружие: пистолет (луч), ракетница (снаряд со взрывом), гранаты (бросок, отскоки, взрыв
 * по таймеру). Выбор — кнопки WEAPON1..3 и «следующее»; кончились патроны — переключение
 * на оружие с патронами. Прицел: угол и наклон взгляда (horiz), плюс небольшой вертикальный
 * автоприцел на врага в узком конусе (как в Build-играх с клавиатурным управлением).
 *
 * Урон: броня берёт на себя половину. Смерть: тело не мешает и не принимает попаданий,
 * камера опускается; через секунду USE или FIRE просит перезапуск уровня (bn_game.restart).
 */
#include "game_internal.h"
#include "core/bn_fixed.h"
#include "world/bn_geom.h"
#include "world/bn_ray.h"
#include <string.h>

#define Z16(u)        ((u) * 16)
#define PER_TICK(u)   ((int64_t)(u) * 256 / 60)

typedef struct { int32_t interval, max_ammo; } weapon_def;
static const weapon_def k_wpn[BN_WPN_COUNT] = {
    { 18, 200 },      /* пистолет: 3,3 выстрела/с */
    { 48, 30 },       /* ракетница */
    { 42, 20 },       /* гранаты */
};

void bn_wpn_player_init(bn_pgame *pg)
{
    const int32_t ls = pg->last_sector, tl = pg->tp_lock;
    memset(pg, 0, sizeof *pg);
    pg->last_sector = ls;
    pg->tp_lock = tl;
    pg->health = 100;
    pg->weapons = 1u << BN_WPN_PISTOL;
    pg->weapon = BN_WPN_PISTOL;
    pg->ammo[BN_WPN_PISTOL] = 48;
}

/* ---- урон и смерть ---- */

void bn_g_damage_player(bn_sim_state *s, int32_t p, int32_t damage, int32_t attacker)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    (void)attacker;
    if (pg->dead || damage <= 0) return;
    const int32_t absorbed = pg->armor > 0 ? (damage / 2 < pg->armor ? damage / 2 : pg->armor) : 0;
    pg->armor -= absorbed;
    pg->health -= damage - absorbed;
    pg->hurt = bn_clamp32(pg->hurt + damage * 2, 0, 40);
    const bn_player *pl = &s->players[p];
    if (pg->health <= 0) {
        pg->health = 0;
        pg->dead = 1;
        if (pl->body >= 0) s->world->sprites[pl->body].cstat = 0;   /* сразу: не мешает и не принимает попаданий */
        bn_g_sound_at(g, BN_SND_PLAYER_DIE, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
        bn_g_message(g, BN_MSG_DIED, p);
    } else if (bn_g_rand(s, 0, 2) == 0 || damage >= 10) {
        bn_g_sound_at(g, BN_SND_PLAYER_PAIN, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
    }
}

void bn_wpn_dead_tick(bn_sim_state *s, int32_t p, const bn_input *in, uint32_t pressed)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    bn_input lie;
    memset(&lie, 0, sizeof lie);
    lie.ang = in->ang;
    lie.buttons = BN_BTN_CROUCH;                   /* камера у пола; тело падает, если в воздухе */
    s->players[p].flags &= ~BN_PL_JETPACK;
    bn_player_tick(&s->players[p], s->world, &s->tuning, &lie);
    bn_act_player_body(s, p);
    pg->dead++;
    if (pg->dead > 60 && (pressed & (BN_BTN_USE | BN_BTN_FIRE))) g->restart = 1;
}

/* ---- предметы ---- */

static int give(bn_sim_state *s, int32_t p, int32_t pic)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    uint16_t msg = BN_MSG_NONE, snd = BN_SND_PICKUP;
    switch (pic) {
    case BN_PIC_HEALTH:
        if (pg->health >= 100) return 0;
        pg->health = bn_clamp32(pg->health + 25, 0, 100); msg = BN_MSG_HEALTH; break;
    case BN_PIC_MEDKIT:
        if (pg->health >= 100) return 0;
        pg->health = bn_clamp32(pg->health + 50, 0, 100); msg = BN_MSG_MEDKIT; break;
    case BN_PIC_ARMOR:
        if (pg->armor >= 100) return 0;
        pg->armor = bn_clamp32(pg->armor + 50, 0, 100); msg = BN_MSG_ARMOR; break;
    case BN_PIC_AMMO_PISTOL:
        if (pg->ammo[BN_WPN_PISTOL] >= k_wpn[BN_WPN_PISTOL].max_ammo) return 0;
        pg->ammo[BN_WPN_PISTOL] = bn_clamp32(pg->ammo[BN_WPN_PISTOL] + 20, 0, k_wpn[BN_WPN_PISTOL].max_ammo); msg = BN_MSG_AMMO_PISTOL; break;
    case BN_PIC_AMMO_ROCKETS:
        if (pg->ammo[BN_WPN_LAUNCHER] >= k_wpn[BN_WPN_LAUNCHER].max_ammo) return 0;
        pg->ammo[BN_WPN_LAUNCHER] = bn_clamp32(pg->ammo[BN_WPN_LAUNCHER] + 5, 0, k_wpn[BN_WPN_LAUNCHER].max_ammo); msg = BN_MSG_AMMO_ROCKETS; break;
    case BN_PIC_AMMO_GRENADES:
        if (pg->ammo[BN_WPN_GRENADE] >= k_wpn[BN_WPN_GRENADE].max_ammo) return 0;
        pg->ammo[BN_WPN_GRENADE] = bn_clamp32(pg->ammo[BN_WPN_GRENADE] + 3, 0, k_wpn[BN_WPN_GRENADE].max_ammo);
        pg->weapons |= 1u << BN_WPN_GRENADE; msg = BN_MSG_AMMO_GRENADES; break;
    case BN_PIC_WEAPON_LAUNCHER: {
        const int fresh = !(pg->weapons & (1u << BN_WPN_LAUNCHER));
        pg->weapons |= 1u << BN_WPN_LAUNCHER;
        pg->ammo[BN_WPN_LAUNCHER] = bn_clamp32(pg->ammo[BN_WPN_LAUNCHER] + 6, 0, k_wpn[BN_WPN_LAUNCHER].max_ammo);
        if (fresh) { pg->weapon = BN_WPN_LAUNCHER; pg->fire_timer = 20; }
        msg = BN_MSG_LAUNCHER; snd = BN_SND_PICKUP_WEAPON; break;
    }
    case BN_PIC_WEAPON_GRENADES: {
        const int fresh = !(pg->weapons & (1u << BN_WPN_GRENADE));
        pg->weapons |= 1u << BN_WPN_GRENADE;
        pg->ammo[BN_WPN_GRENADE] = bn_clamp32(pg->ammo[BN_WPN_GRENADE] + 5, 0, k_wpn[BN_WPN_GRENADE].max_ammo);
        if (fresh) { pg->weapon = BN_WPN_GRENADE; pg->fire_timer = 20; }
        msg = BN_MSG_GRENADES; snd = BN_SND_PICKUP_WEAPON; break;
    }
    case BN_PIC_KEY_RED:  pg->keys |= BN_KEY_RED;  msg = BN_MSG_KEY_RED;  snd = BN_SND_PICKUP_KEY; break;
    case BN_PIC_KEY_BLUE: pg->keys |= BN_KEY_BLUE; msg = BN_MSG_KEY_BLUE; snd = BN_SND_PICKUP_KEY; break;
    default: return 0;
    }
    pg->bonus = 12;
    const bn_player *pl = &s->players[p];
    bn_g_sound_at(g, snd, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
    bn_g_message(g, msg, p);
    return 1;
}

static void pickups(bn_sim_state *s, int32_t p)
{
    bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8, feet = pl->z_q8 >> 8;
    const int64_t r = s->tuning.radius + 32;
    for (int32_t j = w->head_stat[BN_STAT_ITEM]; j >= 0;) {
        const int32_t next = w->next_stat[j];
        const bn_sprite *sp = &w->sprites[j];
        const int64_t dx = sp->x - px, dy = sp->y - py;
        if (dx * dx + dy * dy <= r * r && sp->z >= feet - pl->height - Z16(32) && sp->z <= feet + Z16(64) && give(s, p, sp->picnum))
            bn_act_free_sprite(s, j);
        j = next;
    }
}

/* ---- стрельба ---- */

static int has_ammo(const bn_pgame *pg, int32_t w) { return (pg->weapons & (1u << w)) && pg->ammo[w] > 0; }

static void select_weapon(bn_pgame *pg, int32_t w)
{
    if (w == pg->weapon || !(pg->weapons & (1u << w))) return;
    pg->weapon = w;
    if (pg->fire_timer < 12) pg->fire_timer = 12;
}

/* Наклон прицела: Z на 16384 единиц XY. horiz — сдвиг горизонта в пикселях кадра 640×400
 * (фокус ≈ 320 пикселей). Автоприцел — по высоте на ближайшего врага в конусе ±4°. */
static int32_t aim_slope(bn_sim_state *s, int32_t p, int32_t ex, int32_t ey, int32_t ez)
{
    bn_game *g = G(s);
    bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    int32_t vz = (int32_t)(-(int64_t)pl->horiz * 16 * 16384 / 320);
    int64_t best = (int64_t)1 << 62;
    for (int32_t pass = 0; pass < 2; ++pass)
    for (int32_t j = w->head_stat[pass ? BN_STAT_DECOR : BN_STAT_ACTOR]; j >= 0; j = w->next_stat[j]) {
        const bn_sprite *sp = &w->sprites[j];
        if (!(sp->cstat & BN_SPR_HITSCAN)) continue;
        if (pass) {                                   /* бочки и фонари — тоже цели */
            const int32_t ai = g->actor_of[j];
            if (ai < 0 || (g->actors[ai].kind != BN_ACT_BARREL && g->actors[ai].kind != BN_ACT_LAMP)) continue;
        }
        const int64_t dx = sp->x - ex, dy = sp->y - ey, d2 = dx * dx + dy * dy;
        if (d2 > (int64_t)8192 * 8192 || d2 >= best) continue;
        const int32_t da = bn_angle_diff(bn_atan2(dy, dx), pl->ang);
        if (da > (int32_t)(BN_ANG_90 / 22) || da < -(int32_t)(BN_ANG_90 / 22)) continue;
        const int32_t cz = sp->z - (int32_t)sp->yrepeat * 128;
        if (!bn_cansee(w, ex, ey, ez, pl->sector, sp->x, sp->y, cz, sp->sectnum)) continue;
        best = d2;
        const int64_t d = (int64_t)bn_isqrt64((uint64_t)d2) + 1;
        vz = (int32_t)bn_muldiv64((int64_t)cz - ez, 16384, d);
    }
    (void)g;
    return vz;
}

static void fire(bn_sim_state *s, int32_t p)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    const bn_player *pl = &s->players[p];
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl) + Z16(8);
    const int32_t vz = aim_slope(s, p, ex, ey, ez);
    pg->ammo[pg->weapon]--;
    pg->fire_timer = k_wpn[pg->weapon].interval;
    pg->fire_anim = 8;
    bn_act_noise(s, ex, ey, 3072, p);
    switch (pg->weapon) {
    case BN_WPN_PISTOL: {
        const bn_angle ang = pl->ang + (bn_angle)(bn_g_rand(s, -2, 2) * (1 << 22));
        bn_g_sound_at(g, BN_SND_PISTOL, ex, ey, ez);
        /* порядок вычисления аргументов функции в C не задан: случайные числа — по одному
         * в отдельных операторах, иначе native (справа налево) и wasm (слева направо) расходятся */
        const int32_t jitter = bn_g_rand(s, -48, 48);
        const int32_t damage = bn_g_rand(s, 9, 14);
        bn_g_shoot_hitscan(s, pl->body, ex, ey, ez, pl->sector, ang, vz + jitter, damage);
        break;
    }
    case BN_WPN_LAUNCHER: {
        const int64_t speed = PER_TICK(1400);
        const int64_t cx = (int64_t)bn_cos_lerp(pl->ang) >> 16, cy = (int64_t)bn_sin_lerp(pl->ang) >> 16;   /* 16384 */
        bn_g_sound_at(g, BN_SND_LAUNCHER, ex, ey, ez);
        bn_act_spawn_projectile(s, BN_ACT_ROCKET, pl->body, ex, ey, ez, pl->sector,
                                cx * speed / 16384, cy * speed / 16384, (int64_t)vz * speed / 16384);
        break;
    }
    default: {
        const int64_t speed = PER_TICK(720);
        const int64_t cx = (int64_t)bn_cos_lerp(pl->ang) >> 16, cy = (int64_t)bn_sin_lerp(pl->ang) >> 16;
        bn_g_sound_at(g, BN_SND_THROW, ex, ey, ez);
        bn_act_spawn_projectile(s, BN_ACT_GRENADE, pl->body, ex, ey, ez, pl->sector,
                                cx * speed / 16384 + pl->vx_q8, cy * speed / 16384 + pl->vy_q8,
                                (int64_t)vz * speed / 16384 - PER_TICK(Z16(280)));
        break;
    }
    }
}

void bn_wpn_player_tick(bn_sim_state *s, int32_t p, const bn_input *in, uint32_t pressed)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    pickups(s, p);
    if (pg->fire_timer > 0) pg->fire_timer--;
    if (pg->fire_anim > 0) pg->fire_anim--;
    if (pressed & BN_BTN_WEAPON1) select_weapon(pg, BN_WPN_PISTOL);
    if (pressed & BN_BTN_WEAPON2) select_weapon(pg, BN_WPN_LAUNCHER);
    if (pressed & BN_BTN_WEAPON3) select_weapon(pg, BN_WPN_GRENADE);
    if (pressed & BN_BTN_WEAPON_NEXT)
        for (int32_t k = 1; k < BN_WPN_COUNT; ++k) {
            const int32_t w = (pg->weapon + k) % BN_WPN_COUNT;
            if (pg->weapons & (1u << w)) { select_weapon(pg, w); break; }
        }
    if (!(in->buttons & BN_BTN_FIRE) || pg->fire_timer > 0) return;
    if (!has_ammo(pg, pg->weapon)) {
        if (pressed & BN_BTN_FIRE) {
            const bn_player *pl = &s->players[p];
            bn_g_sound_at(g, BN_SND_EMPTY, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
            bn_g_message(g, BN_MSG_NO_AMMO, p);
        }
        for (int32_t w = 0; w < BN_WPN_COUNT; ++w) if (has_ammo(pg, w)) { select_weapon(pg, w); break; }
        return;
    }
    fire(s, p);
}
