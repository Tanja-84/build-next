/*
 * grab.c — захват игрока врагом (DEVLOG #059): зомби вцепился в плечи и кусает в шею, игрок отбивается толчками.
 *
 * Механика — по описанию GrabStruggle пака ROOFRUN (ADR-0023; код свой): один захват на игрока, между захватами
 * пауза 6 с; захватить можно только живого игрока на земле и не в воде. Пока держат, ввод принадлежит борьбе: игрок
 * не ходит, не прыгает, не стреляет, не перезаряжает и не меняет оружие, оружие опущено (HUD показывает руки,
 * которые отталкивают). Толчок — нажатие E (USE), огня или пинка; набранные толчки тают, если не толкать (≈ 0,7 в секунду); нужно
 * набрать столько, сколько сказал сценарий (bn.grab). Укус — каждые 0,9 с (первый — на 0,72 с): урон, тряска, вспышка.
 * Держит дольше 6 с — глубокий укус (2,5 урона) и отпускает. Отбился — враг отлетает назад (~1,5 м), игрок — чуть
 * назад; сценарий узнаёт это хуком release(a, shoved).
 *
 * Детерминизм (ADR-0002): целые числа, порядок — по номерам игроков; состояние — в bn_pgame (хэш, сохранения).
 */
#include "game_internal.h"
#include "core/bn_fixed.h"

#define GRAB_GAP     360    /* пауза между захватами одного игрока, тиков (6 с) */
#define GRAB_HOLD    360    /* держит дольше — глубокий укус и отпускает (6 с) */
#define GRAB_BITE     54    /* укус каждые 0,9 с */
#define GRAB_BITE0    43    /* первый — на 0,72 с (0,8 периода) */
#define GRAB_DRAIN     3    /* набранное тает: Q8 за тик (≈ 0,7 толчка в секунду) */
#define GRAB_IDLE     20    /* … если толчков нет дольше 1/3 с */
#define GRAB_REACH   420    /* врага отбросило дальше (взрыв) — отпускает */
#define GRAB_PRESS   (BN_BTN_USE | BN_BTN_FIRE | BN_BTN_KICK)
/* DEVLOG #062: за ногу (ползун, LegGrab пака) — игрок ходит (втрое медленнее, game.c), стреляет и пинает; укус —
 * каждую секунду (первый — на 0,33 с), держит до 10 с, вырваться — пинок по нему или удар от 8 урона; снова — через 1,5 с */
#define LEG_GAP       90
#define LEG_HOLD     600
#define LEG_BITE      60
#define LEG_BITE0     20
#define LEG_REACH    760
#define LEG_SOLID      8

int32_t bn_grab_holder_of(const bn_sim_state *s, int32_t ai)
{
    const bn_game *g = &s->game;
    if (ai < 0 || ai >= BN_GAME_MAX_ACTORS || g->actors[ai].sprite < 0) return -1;
    for (uint32_t p = 0; p < s->nplayers; ++p)
        if (g->pl[p].grab_by == ai + 1 && g->pl[p].grab_spr == g->actors[ai].sprite) return (int32_t)p;
    return -1;
}

int bn_grab_begin(bn_sim_state *s, int32_t ai, int32_t p, int32_t shoves, int32_t bite, int leg)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    const bn_player *pl = &s->players[p];
    const bn_actor *a = &g->actors[ai];
    if (pg->dead || pg->grab_by || (int32_t)(g->tick - pg->grab_free) < 0 || pl->body < 0) return 0;
    if (!(pl->flags & BN_PL_ON_GROUND) || (pl->flags & BN_PL_IN_WATER) || pg->swim) return 0;
    if (!bn_act_is_enemy(a->kind) || a->state == BN_ES_DYING || bn_grab_holder_of(s, ai) >= 0) return 0;
    if (!leg && bn_wpn_block(s, p, a->sprite)) return 0;               /* DEVLOG #061: клинок у лица — не схватить */
    pg->grab_by = ai + 1;
    pg->grab_leg = leg ? 1 : 0;
    pg->grab_spr = a->sprite;
    pg->grab_t = 0;
    pg->grab_need = leg ? 0 : shoves * 256;
    pg->grab_prog = 0;
    pg->grab_bite = bite;
    pg->grab_push = 255;
    if (leg) {                                         /* DEVLOG #062: за ногу — руки и оружие свои */
        pg->quake = bn_max32(pg->quake, 10);
        return 1;
    }
    /* руки — отбиваться: перезарядка, осмотр, пинок, бросок прерываются (магазин — как был к этому тику) */
    pg->action = BN_HA_NONE;
    pg->action_t = 0;
    pg->melee_hit = 0;
    pg->shell_stop = 0;
    pg->shell_pump = 0;
    return 1;
}

/* Конец захвата: shoved — отбился (враг отлетает); hook — сказать сценарию. */
static void grab_end(bn_sim_state *s, int32_t p, int shoved, int hook)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    const int32_t ai = pg->grab_by - 1;
    const int alive = ai >= 0 && g->actors[ai].sprite == pg->grab_spr && bn_act_is_enemy(g->actors[ai].kind) &&
                      g->actors[ai].state != BN_ES_DYING;
    const int leg = pg->grab_leg;
    pg->grab_leg = 0;
    pg->grab_by = 0;
    pg->grab_spr = 0;
    pg->grab_t = 0;
    pg->grab_need = 0;
    pg->grab_prog = 0;
    pg->grab_bite = 0;
    pg->grab_push = 0;
    pg->grab_free = g->tick + (leg ? LEG_GAP : GRAB_GAP);
    if (!alive) return;
    if (shoved && leg) {                               /* DEVLOG #062: сбит с ноги — отлетает по полу, игрок стоит */
        const bn_player *pl = &s->players[p];
        const bn_actor *a = &g->actors[ai];
        int64_t dx = (a->x_q8 - pl->x_q8) >> 8, dy = (a->y_q8 - pl->y_q8) >> 8;
        if (dx == 0 && dy == 0) dx = 1;
        const int64_t d = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy)) + 1, va = 70 * 256;
        bn_act_push(s, ai, dx * va / d, dy * va / d);
    } else if (shoved) {
        bn_player *pl = &s->players[p];
        const bn_actor *a = &g->actors[ai];
        int64_t dx = (a->x_q8 - pl->x_q8) >> 8, dy = (a->y_q8 - pl->y_q8) >> 8;
        if (dx == 0 && dy == 0) dx = 1;
        const int64_t d = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy)) + 1;
        /* враг — назад ~1,5 м (скорость гаснет 13/16 за тик: путь ≈ v · 16 / 3), игрок — 1,5 м/с от него */
        const int64_t va = 110 * 256, vp = 570 * 256 / 60;
        bn_act_push(s, ai, dx * va / d, dy * va / d);
        pl->vx_q8 -= dx * vp / d;
        pl->vy_q8 -= dy * vp / d;
        bn_g_sound_sprite(g, s->world, BN_SND_SHOVE_HIT, a->sprite);
    }
    if (hook) bn_sc_release(s, ai, shoved);
}

void bn_grab_release(bn_sim_state *s, int32_t p, int hook)
{
    if (G(s)->pl[p].grab_by) grab_end(s, p, 0, hook);
}

int bn_grab_tick(bn_sim_state *s, int32_t p, uint32_t pressed)
{
    bn_game *g = G(s);
    bn_pgame *pg = &g->pl[p];
    if (!pg->grab_by) return 0;
    const int32_t ai = pg->grab_by - 1;
    const bn_actor *a = &g->actors[ai];
    if (a->sprite != pg->grab_spr || !bn_act_is_enemy(a->kind) || a->state == BN_ES_DYING) {
        grab_end(s, p, 0, 0);                          /* враг убит или исчез */
        return 0;
    }
    const bn_player *pl = &s->players[p];
    const int64_t dx = (a->x_q8 - pl->x_q8) >> 8, dy = (a->y_q8 - pl->y_q8) >> 8;
    if (dx * dx + dy * dy > (int64_t)(pg->grab_leg ? LEG_REACH : GRAB_REACH) * (pg->grab_leg ? LEG_REACH : GRAB_REACH)) {
        grab_end(s, p, 0, 1);                          /* отбросило (взрыв, толчок другого игрока); ногу вырвал */
        return 0;
    }
    if (pg->grab_leg) {                                /* DEVLOG #062: за ногу — только укусы; ввод — игрока */
        pg->grab_t++;
        if (pg->grab_t >= LEG_HOLD) { grab_end(s, p, 0, 1); return 0; }   /* устал держать — отпускает */
        if (pg->grab_t >= LEG_BITE0 && (pg->grab_t - LEG_BITE0) % LEG_BITE == 0) {
            bn_g_sound_sprite(g, s->world, BN_SND_ZOMBIE_BITE, a->sprite);
            pg->quake = bn_max32(pg->quake, 10);
            bn_g_damage_player(s, p, pg->grab_bite, a->sprite);
        }
        return 0;
    }
    pg->grab_t++;
    if (pg->grab_push < 255) pg->grab_push++;
    if (pressed & GRAB_PRESS) {
        pg->grab_prog += 256;
        pg->grab_push = 0;
        bn_g_sound_at(g, BN_SND_SHOVE, (int32_t)(pl->x_q8 >> 8), (int32_t)(pl->y_q8 >> 8), bn_player_eye_z(pl));
        if (pg->grab_prog >= pg->grab_need) {
            grab_end(s, p, 1, 1);
            return 0;
        }
    } else if (pg->grab_prog > 0 && pg->grab_push > GRAB_IDLE) {
        pg->grab_prog = pg->grab_prog > GRAB_DRAIN ? pg->grab_prog - GRAB_DRAIN : 0;    /* перестал толкать — тает */
    }
    const int deep = pg->grab_t >= GRAB_HOLD;
    if (deep || (pg->grab_t >= GRAB_BITE0 && (pg->grab_t - GRAB_BITE0) % GRAB_BITE == 0)) {
        const int32_t dmg = deep ? pg->grab_bite * 5 / 2 : pg->grab_bite;
        bn_g_sound_sprite(g, s->world, BN_SND_ZOMBIE_BITE, a->sprite);
        pg->quake = bn_max32(pg->quake, deep ? 24 : 12);
        const int32_t sprite = a->sprite;
        bn_g_damage_player(s, p, dmg, sprite);         /* погиб — захват кончился там же */
        if (deep && pg->grab_by) grab_end(s, p, 0, 1);
        return pg->grab_by != 0;
    }
    return 1;
}

/* DEVLOG #062: по врагу пришёлся удар: держит ногу игрока и это пинок (kick) или удар от LEG_SOLID — сбит с ноги. */
void bn_grab_struck(bn_sim_state *s, int32_t ai, int32_t damage, int kick)
{
    const int32_t p = bn_grab_holder_of(s, ai);
    if (p < 0 || !G(s)->pl[p].grab_leg) return;
    if (kick || damage >= LEG_SOLID) grab_end(s, p, 1, 1);
}
