/*
 * weapons.c — здоровье, броня, оружие, предметы и смерть игрока (M5, spec v2 §7 M5).
 *
 * Оружие и предметы описаны в сценариях (M6, ADR-0008; game/scripts/weapons.lua, items.lua):
 * перезарядка, запас, кадры «в руках» — данные описания, а что делает выстрел (луч, снаряд,
 * разброс, урон) и что даёт предмет — хуки fire и pickup. Здесь — общее: выбор оружия
 * (кнопки WEAPON1..3 и «следующее»; кончились патроны — переключение на оружие с патронами),
 * расход патронов, шум выстрела, прицел (угол и наклон взгляда, плюс небольшой вертикальный
 * автоприцел на врага в узком конусе, как в Build-играх с клавиатурным управлением), подбор
 * предметов рядом с игроком.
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

static int32_t nweapons(const bn_sim_state *s) { return bn_scripts_weapon_count(s->scripts); }

void bn_wpn_player_init(const bn_sim_state *s, bn_pgame *pg)
{
    const int32_t ls = pg->last_sector, tl = pg->tp_lock;
    memset(pg, 0, sizeof *pg);
    pg->last_sector = ls;
    pg->tp_lock = tl;
    pg->health = 100;
    pg->weapon = -1;
    pg->shot_t = 255;
    for (int32_t w = 0; w < nweapons(s); ++w) {          /* что есть с начала уровня */
        const bn_weapon_def *d = bn_scripts_weapon(s->scripts, w);
        if (d->start_ammo < 0) continue;
        pg->weapons |= 1u << w;
        pg->ammo[w] = d->start_ammo;
        pg->mag[w] = d->mag < d->start_ammo ? d->mag : d->start_ammo;   /* M15.2: магазин полон */
        if (pg->weapon < 0) pg->weapon = w;
    }
    if (pg->weapon < 0) pg->weapon = 0;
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
        bn_grab_release(s, p, 1);                                      /* DEVLOG #059: мёртвого не держат */
        if (pl->body >= 0) s->world->sprites[pl->body].cstat = 0;   /* сразу: не мешает и не принимает попаданий */
        bn_g_sound_at(g, BN_SND_PLAYER_DIE, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
        bn_g_message(g, BN_MSG_DIED, p);
    } else if (bn_g_rand(s, 0, 2) == 0 || damage >= 10) {
        bn_g_sound_at(g, BN_SND_PLAYER_PAIN, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
    }
}

/* M10 (кооператив): игрок появляется на своём старте с начальным оружием; убитые враги, найденные
 * секреты и ключи остаются за ним. */
static void respawn(bn_sim_state *s, int32_t p)
{
    bn_pgame *pg = &G(s)->pl[p];
    bn_coord x, y;
    int32_t sect;
    bn_sim_start_spot(s, (uint32_t)p, &x, &y, &sect);
    bn_player_spawn(&s->players[p], s->world, &s->tuning, x, y, sect, s->world->start.ang);
    const int32_t kills = pg->kills, secrets = pg->secrets;
    const uint32_t keys = pg->keys;
    bn_wpn_player_init(s, pg);
    pg->kills = kills;
    pg->secrets = secrets;
    pg->keys = keys;
    pg->last_sector = s->players[p].sector;
    bn_act_player_body(s, p);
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
    if (pg->dead > 60 && (pressed & (BN_BTN_USE | BN_BTN_FIRE))) {
        if (s->nplayers > 1) respawn(s, p);        /* M10: на нескольких — заново только он */
        else g->restart = 1;
    }
}

/* ---- предметы ---- */

static int give(bn_sim_state *s, int32_t p, int32_t pic)
{
    bn_game *g = G(s);
    const int32_t item = bn_scripts_item_by_pic(s->scripts, pic);
    uint16_t msg = BN_MSG_NONE, snd = BN_SND_PICKUP;
    if (item < 0 || !bn_sc_pickup(s, p, item, &msg, &snd)) return 0;    /* сценарий: нужно ли и что даёт */
    g->pl[p].bonus = 12;
    const bn_player *pl = &s->players[p];
    bn_g_sound_at(g, snd, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
    if (msg != BN_MSG_NONE) bn_g_message(g, msg, p);
    return 1;
}

static void pickups(bn_sim_state *s, int32_t p)
{
    bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8, feet = pl->z_q8 >> 8;
    /* DEVLOG #054: радиус подбора — радиус игрока + 96 (было + 32): предмет берётся, когда игрок
     * наступил на его картинку (спрайт 32×32 при xrepeat 32 — 128 единиц от центра), а не только
     * точно в центр */
    const int64_t r = s->tuning.radius + 96;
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

static int has_ammo(const bn_pgame *pg, int32_t w) { return w >= 0 && w < BN_WPN_MAX && (pg->weapons & (1u << w)) && pg->ammo[w] > 0; }

static void player_sound(bn_sim_state *s, int32_t p, uint16_t snd)
{
    if (snd == BN_SND_NONE) return;
    const bn_player *pl = &s->players[p];
    bn_g_sound_at(G(s), snd, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
}

/* ---- M15 (ADR-0023): действия рук — достать, перезарядить, осмотреть, пнуть, толкнуть ---- */

static void act_begin(bn_pgame *pg, int32_t act)
{
    pg->action = act;
    pg->action_t = 0;
}

/* Оружие в руки по сценарию (подобрал новое): достать, как по клавише; нога или руки заняты — оружие то же сменится,
 * а достанется после удара. */
void bn_wpn_select(bn_sim_state *s, bn_pgame *pg, int32_t w)
{
    if (w == pg->weapon) return;
    pg->weapon = w;
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, w);
    if (pg->action == BN_HA_KICK || pg->action == BN_HA_SHOVE) return;
    if (d && d->equip > 0) {
        act_begin(pg, BN_HA_EQUIP);
        pg->shot_t = 255;
    } else {
        pg->action = BN_HA_NONE;
    }
}

static void select_weapon(bn_sim_state *s, bn_pgame *pg, int32_t w)
{
    if (w == pg->weapon || !(pg->weapons & (1u << w))) return;
    if (pg->action == BN_HA_KICK || pg->action == BN_HA_SHOVE) return;   /* нога или руки заняты */
    pg->weapon = w;
    pg->aim_t = 0;                                                  /* DEVLOG #060: новый ствол — от бедра */
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, w);
    if (d && d->equip > 0) {
        act_begin(pg, BN_HA_EQUIP);
        pg->shot_t = 255;
    } else {
        pg->action = BN_HA_NONE;
        if (pg->fire_timer < 12) pg->fire_timer = 12;
    }
}

/* Сколько входит в магазин сейчас: с патроном в патроннике — на один больше (тактическая перезарядка). */
static int32_t mag_room(const bn_weapon_def *d, int32_t mag) { return d->mag + (d->chamber && mag > 0 ? 1 : 0); }

static int can_reload(const bn_weapon_def *d, const bn_pgame *pg, int32_t w)
{
    return d && d->mag > 0 && pg->ammo[w] > pg->mag[w] && pg->mag[w] < mag_room(d, pg->mag[w]);
}

static void reload_begin(const bn_weapon_def *d, bn_pgame *pg, int32_t w)
{
    if (d && d->shells) {                          /* M15.8: по одному патрону; пустое — в конце накачка */
        pg->shell_stop = 0;
        pg->shell_pump = pg->mag[w] == 0 && d->pump > 0;
        act_begin(pg, BN_HA_SHELL_START);
        return;
    }
    act_begin(pg, pg->mag[w] > 0 ? BN_HA_RELOAD : BN_HA_RELOAD_EMPTY);
}

/* M15.8: ещё патрон в магазин можно (есть место и запас) */
static int shell_room(const bn_weapon_def *d, const bn_pgame *pg, int32_t w)
{
    return pg->mag[w] < mag_room(d, pg->mag[w]) && pg->ammo[w] > pg->mag[w];
}

/* Удар ногой или руками: все тела в конусе перед глазами ближе range (+ радиус цели), видимые с глаз.
 * Урон — как пуля (будит, боль, смерть); враг отлетает от игрока со скоростью push. 1 — кого-то задел. */
static int melee_strike(bn_sim_state *s, int32_t p, const bn_melee_def *m, int32_t kind)
{
    bn_game *g = G(s);
    bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl);
    const int32_t feet = (int32_t)(pl->z_q8 >> 8);
    int32_t hits[4], nh = 0;
    static const int16_t lists[3] = { BN_STAT_ACTOR, BN_STAT_SLEEP, BN_STAT_DECOR };
    for (int32_t li = 0; li < 3; ++li)
        for (int32_t j = w->head_stat[lists[li]]; j >= 0 && nh < 4; j = w->next_stat[j]) {
            const bn_sprite *sp = &w->sprites[j];
            const int32_t ai = g->actor_of[j];
            if (ai < 0 || !(sp->cstat & BN_SPR_HITSCAN)) continue;
            const bn_actor *a = &g->actors[ai];
            const bn_enemy_def *ed = bn_act_def(s, a);
            if (!ed && a->kind != BN_ACT_BARREL) continue;
            if (ed && a->state == BN_ES_DYING) continue;
            const int32_t rad = ed ? ed->radius : 64, hgt = ed ? ed->height : Z16(64);
            const int64_t dx = sp->x - ex, dy = sp->y - ey;
            const int64_t reach = (int64_t)m->range + rad;
            if (dx * dx + dy * dy > reach * reach) continue;
            if (sp->z < feet - Z16(64) || sp->z - hgt > feet + Z16(16)) continue;     /* не на другом этаже */
            const int32_t da = bn_angle_diff(bn_atan2(dy, dx), pl->ang);
            const int64_t d2 = dx * dx + dy * dy;
            if (d2 > (int64_t)rad * rad * 4 && (da > m->cone || da < -m->cone)) continue;   /* вплотную — любой угол */
            const int32_t cz = sp->z - hgt / 2;
            if (!bn_cansee(w, ex, ey, ez, pl->sector, sp->x, sp->y, cz, sp->sectnum)) continue;
            hits[nh++] = j;
        }
    for (int32_t k = 0; k < nh; ++k) {
        const int32_t j = hits[k], ai = g->actor_of[j];
        const bn_sprite *sp = &w->sprites[j];
        const int64_t dx = sp->x - ex, dy = sp->y - ey;
        const int64_t d = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy)) + 1;
        if (ai >= 0 && bn_act_def(s, &g->actors[ai]) && m->push > 0) {
            const int64_t v = (int64_t)m->push * 256 / 60;
            bn_act_push(s, ai, dx * v / d, dy * v / d);
        }
        bn_g_sound_sprite(g, w, m->snd_hit, j);
        /* M15.4: оформление — кровь (у механизма искры) туда, куда бил: пинок — в корпус, толчок — выше */
        const bn_enemy_def *ed = ai >= 0 ? bn_act_def(s, &g->actors[ai]) : NULL;
        const int32_t hgt = ed ? ed->height : Z16(64);
        bn_g_fx(g, BN_FX_MELEE, sp->x - (int32_t)(dx * 24 / d), sp->y - (int32_t)(dy * 24 / d),
                sp->z - hgt * (kind ? 3 : 2) / 4 + (kind ? 0 : hgt / 8), bn_act_material(s, j), BN_SURF_SPRITE, kind, j,
                pl->ang, 0);
        bn_g_damage_sprite(s, j, m->damage, pl->body);
    }
    if (nh) bn_act_noise(s, ex, ey, 1024, p);
    return nh > 0;
}

static void fire(bn_sim_state *s, int32_t p);

/* Ход действия за тик: звуки на своих тиках, магазин вставлен — патроны в нём, удар в окне, конец. */
static void action_tick(bn_sim_state *s, int32_t p, bn_pgame *pg, const bn_weapon_def *d)
{
    if (pg->action == BN_HA_NONE) return;
    const int32_t t = pg->action_t++;
    const int32_t w = pg->weapon;
    int32_t len = 1;
    const bn_wsnd *snd = NULL;
    int32_t nsnd = 0;
    switch (pg->action) {
    case BN_HA_EQUIP:
        len = d ? d->equip : 1;
        if (d) { snd = d->snd[BN_WS_EQUIP]; nsnd = d->nsnd[BN_WS_EQUIP]; }
        break;
    case BN_HA_THROW:
        /* M15.8: бросок с замахом — снаряд (fire сценария) на тике throw_at; после — следующая в руку, если есть */
        if (!d || !d->throw_len) { pg->action = BN_HA_NONE; return; }
        if (t == d->throw_at) fire(s, p);
        if (t + 1 < d->throw_len) return;
        if (has_ammo(pg, w) && d->equip > 0) {
            act_begin(pg, BN_HA_EQUIP);
            pg->shot_t = 255;
        } else {
            pg->action = BN_HA_NONE;
        }
        return;
    case BN_HA_SHELL_START:
    case BN_HA_SHELL_INSERT:
    case BN_HA_SHELL_END:
    case BN_HA_PUMP: {
        /* M15.8: заряжание по одному патрону: начало → вставка (патрон в магазине на тике shell_insert_at; ещё есть
         * место, запас и огонь не нажат — снова вставка) → конец → (пустое) накачка */
        if (!d || !d->shells) { pg->action = BN_HA_NONE; return; }
        const int32_t a = pg->action;
        const int32_t ws = a == BN_HA_SHELL_START ? BN_WS_SHELL_START : a == BN_HA_SHELL_INSERT ? BN_WS_SHELL_INSERT
                         : a == BN_HA_SHELL_END ? BN_WS_SHELL_END : BN_WS_PUMP;
        len = a == BN_HA_SHELL_START ? d->shell_start : a == BN_HA_SHELL_INSERT ? d->shell_insert
            : a == BN_HA_SHELL_END ? d->shell_end : d->pump;
        snd = d->snd[ws]; nsnd = d->nsnd[ws];
        if (a == BN_HA_SHELL_INSERT && t == d->shell_insert_at && shell_room(d, pg, w)) pg->mag[w]++;
        for (int32_t k = 0; k < nsnd; ++k) if (snd[k].tick == t) player_sound(s, p, snd[k].snd);
        if (t + 1 < len) return;
        if (a == BN_HA_SHELL_START || a == BN_HA_SHELL_INSERT) {
            const int more = shell_room(d, pg, w) && !pg->shell_stop;
            act_begin(pg, more ? BN_HA_SHELL_INSERT : BN_HA_SHELL_END);
        } else if (a == BN_HA_SHELL_END && pg->shell_pump && d->pump > 0) {
            act_begin(pg, BN_HA_PUMP);
        } else {
            pg->action = BN_HA_NONE;
        }
        return;
    }
    case BN_HA_RELOAD:
    case BN_HA_RELOAD_EMPTY: {
        if (!d || !d->mag) { pg->action = BN_HA_NONE; return; }
        const int empty = pg->action == BN_HA_RELOAD_EMPTY;
        len = empty ? d->reload_empty : d->reload;
        snd = d->snd[empty ? BN_WS_RELOAD_EMPTY : BN_WS_RELOAD]; nsnd = d->nsnd[empty ? BN_WS_RELOAD_EMPTY : BN_WS_RELOAD];
        if (t == (empty ? d->reload_empty_at : d->reload_at)) {
            const int32_t room = mag_room(d, pg->mag[w]);
            pg->mag[w] = pg->ammo[w] < room ? pg->ammo[w] : room;
        }
        break;
    }
    case BN_HA_INSPECT:
        len = d ? d->inspect : 1;
        break;
    case BN_HA_KICK:
    case BN_HA_SHOVE: {
        const bn_melee_def *m = bn_scripts_melee(s->scripts, pg->action == BN_HA_KICK ? BN_MELEE_KICK : BN_MELEE_SHOVE);
        if (!m) { pg->action = BN_HA_NONE; return; }
        len = m->len;
        if (t == 0) player_sound(s, p, m->snd_swing);
        if (t == 0) pg->melee_hit = 0;
        if (t >= m->hit_from && t <= m->hit_to && !pg->melee_hit && melee_strike(s, p, m, pg->action == BN_HA_KICK ? 0 : 1)) pg->melee_hit = 1;
        if (t + 1 >= len && pg->fire_timer < m->cooldown) pg->fire_timer = m->cooldown;
        break;
    }
    default:
        break;
    }
    for (int32_t k = 0; k < nsnd; ++k) if (snd[k].tick == t) player_sound(s, p, snd[k].snd);
    if (t + 1 >= len) pg->action = BN_HA_NONE;
}

/* Наклон прицела: Z на 16384 единиц XY. horiz — сдвиг горизонта в пикселях кадра 640×400
 * (фокус ≈ 320 пикселей). Автоприцел — по высоте на ближайшего врага в конусе ±4°; если свой прицел и так
 * попадает в его рост (DEVLOG #060: в голову, в ноги), наклон остаётся свой. */
static int32_t aim_slope(bn_sim_state *s, int32_t p, int32_t ex, int32_t ey, int32_t ez)
{
    bn_game *g = G(s);
    bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int32_t own = (int32_t)(-(int64_t)pl->horiz * 16 * 16384 / 320);
    int32_t vz = own;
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
        const int64_t zat = ez + bn_muldiv64(own, d, 16384), half = (int64_t)sp->yrepeat * 128;
        vz = zat >= cz - half && zat <= cz + half ? own : (int32_t)bn_muldiv64((int64_t)cz - ez, 16384, d);
    }
    (void)g;
    return vz;
}

static void fire(bn_sim_state *s, int32_t p)
{
    bn_pgame *pg = &G(s)->pl[p];
    const bn_player *pl = &s->players[p];
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, pg->weapon);
    if (!d) return;
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl) + Z16(8);
    const int32_t vz = aim_slope(s, p, ex, ey, ez);
    pg->ammo[pg->weapon]--;
    if (d->mag > 0) pg->mag[pg->weapon]--;
    pg->fire_timer = d->interval;
    pg->fire_anim = 8;
    pg->shot_t = 0;
    pg->shots++;
    bn_act_noise(s, ex, ey, 3072, p);
    bn_sc_fire(s, p, pl->ang, vz);                         /* сценарий: луч, снаряд, разброс, урон */
}

void bn_wpn_player_tick(bn_sim_state *s, int32_t p, const bn_input *in, uint32_t pressed)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    pickups(s, p);
    if (pg->fire_timer > 0) pg->fire_timer--;
    if (pg->fire_anim > 0) pg->fire_anim--;
    if (pg->shot_t < 255) pg->shot_t++;
    /* клавиши 1…9 — слоты 0…8 (M15.8: 4…9 — стволы пака) */
    static const uint32_t k_slot_btn[9] = { BN_BTN_WEAPON1, BN_BTN_WEAPON2, BN_BTN_WEAPON3, BN_BTN_WEAPON4, BN_BTN_WEAPON5,
                                            BN_BTN_WEAPON6, BN_BTN_WEAPON7, BN_BTN_WEAPON8, BN_BTN_WEAPON9 };
    for (int32_t k = 0; k < 9; ++k)
        if (pressed & k_slot_btn[k]) select_weapon(s, pg, k);
    const int32_t nw = nweapons(s);
    if ((pressed & BN_BTN_WEAPON_NEXT) && nw > 0)
        for (int32_t k = 1; k < nw; ++k) {
            const int32_t w = (pg->weapon + k) % nw;
            if (pg->weapons & (1u << w)) { select_weapon(s, pg, w); break; }
        }
    const int32_t wi = pg->weapon;
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, wi);
    if (d && d->mag > 0 && wi >= 0 && wi < BN_WPN_MAX) {             /* сценарий мог отнять патроны (bn.set_ammo) */
        if (pg->mag[wi] > pg->ammo[wi]) pg->mag[wi] = pg->ammo[wi];
        if (pg->mag[wi] < 0) pg->mag[wi] = 0;
    }
    action_tick(s, p, pg, d);
    /* DEVLOG #060: прицеливание (ПКМ) — у оружия с aim, когда руки свободны; отпустил — от глаза вдвое быстрее */
    if (d && d->aim_time > 0 && pg->action == BN_HA_NONE && (in->buttons & BN_BTN_AIM)) {
        if (pg->aim_t < d->aim_time) pg->aim_t++;
    } else if (pg->aim_t > 0) {
        pg->aim_t = pg->aim_t > 2 ? pg->aim_t - 2 : 0;
    }
    if (d && pg->aim_t > d->aim_time) pg->aim_t = d->aim_time;
    /* M15.8: звуки выстрела по тикам после него (накачка дробовика, затвор) — пока в руках то же оружие */
    if (d && pg->shot_t > 0 && pg->shot_t < 255)
        for (int32_t k = 0; k < d->nsnd[BN_WS_FIRE]; ++k)
            if (d->snd[BN_WS_FIRE][k].tick == pg->shot_t) player_sound(s, p, d->snd[BN_WS_FIRE][k].snd);

    /* M15.3: пинок — в любой момент, кроме другого удара (перезарядку и осмотр прерывает) */
    const bn_melee_def *kick = bn_scripts_melee(s->scripts, BN_MELEE_KICK);
    if ((pressed & BN_BTN_KICK) && kick && pg->action != BN_HA_KICK && pg->action != BN_HA_SHOVE && pg->fire_timer <= 0) {
        act_begin(pg, BN_HA_KICK);
        action_tick(s, p, pg, d);
        return;
    }
    if (pg->action == BN_HA_KICK || pg->action == BN_HA_SHOVE || pg->action == BN_HA_EQUIP) return;
    const int has_mag = d && d->mag > 0;
    /* M15.2: R — перезарядить; магазин полон (или патронов нет) — осмотреть */
    if ((pressed & BN_BTN_RELOAD) && pg->action == BN_HA_NONE && d) {
        if (can_reload(d, pg, wi)) reload_begin(d, pg, wi);
        else if (d->inspect > 0 && pg->ammo[wi] > 0) act_begin(pg, BN_HA_INSPECT);
    }
    /* магазин опустел, а патроны есть — перезарядка сама, когда отыграла отдача последнего выстрела */
    if (has_mag && pg->action == BN_HA_NONE && pg->mag[wi] == 0 && pg->ammo[wi] > 0 && pg->shot_t >= (d->shells ? d->interval : 18))
        reload_begin(d, pg, wi);
    if (!(in->buttons & BN_BTN_FIRE)) return;
    if (pg->action == BN_HA_INSPECT) pg->action = BN_HA_NONE;         /* огонь прерывает осмотр */
    if ((pg->action == BN_HA_SHELL_START || pg->action == BN_HA_SHELL_INSERT) && pg->mag[wi] > 0)
        pg->shell_stop = 1;                                            /* M15.8: дозарядить этот патрон и стрелять */
    if (pg->action != BN_HA_NONE || pg->fire_timer > 0) return;
    if (has_mag && pg->mag[wi] > 0) { fire(s, p); return; }
    if (has_mag && pg->ammo[wi] > 0) {                                /* пусто в магазине: щелчок и перезарядка */
        if (pressed & BN_BTN_FIRE) player_sound(s, p, d->snd_dry ? d->snd_dry : BN_SND_EMPTY);
        reload_begin(d, pg, wi);
        return;
    }
    if (!has_mag && has_ammo(pg, wi)) {
        if (d->throw_len) act_begin(pg, BN_HA_THROW);                 /* M15.8: замах, снаряд — позже */
        else fire(s, p);
        return;
    }
    /* патронов нет: другое оружие с патронами; нет ни у одного — толчок руками (M15.3) */
    for (int32_t w = 0; w < nw; ++w) if (has_ammo(pg, w)) { select_weapon(s, pg, w); return; }
    const bn_melee_def *shove = bn_scripts_melee(s->scripts, BN_MELEE_SHOVE);
    if (shove && (pressed & BN_BTN_FIRE)) {
        act_begin(pg, BN_HA_SHOVE);
        action_tick(s, p, pg, d);
        return;
    }
    if (pressed & BN_BTN_FIRE) {
        player_sound(s, p, BN_SND_EMPTY);
        bn_g_message(g, BN_MSG_NO_AMMO, p);
    }
}
