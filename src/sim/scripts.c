/*
 * scripts.c — связка симуляции со сценариями (bn_scripts.h, ADR-0008).
 *
 * Сценарий видит актёра и игрока через «виды» — userdata с метатаблицей: чтение и запись
 * полей идут прямо в данные движка (bn_actor, спрайт, bn_pgame) с проверкой имени, типа и
 * диапазона. Опечатка в имени поля — ошибка, а не тихое новое поле; своих таблиц состояния у
 * сценария нет (ADR-0008, п. 3).
 *
 * Службы движка (bn.move, bn.fall, bn.shoot, …) работают только во время хука: симуляция, в
 * которой идёт вызов, — sc->cur. При загрузке доступны регистрация описаний (bn.actor,
 * bn.weapon, bn.item), константы (bn.pic, bn.snd, bn.msg, bn.state, bn.proj, bn.key) и
 * целочисленная математика.
 *
 * Ошибка в хуке не роняет игру: она детерминирована (одинакова на всех платформах), хук
 * прерывается, счётчик ошибок растёт, текст уходит в журнал (первые LOG_ERRORS).
 */
#include "bn_scripts.h"
#include "game_internal.h"
#include "core/bn_hash.h"
#include "script/bn_vm.h"
#include "lua.h"
#include "lauxlib.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define Z16(u)      ((u) * 16)
#define MAX_DEPTH   16           /* вложенность хуков (think → выстрел → pain другого врага …) */
#define LOG_ERRORS  16

_Static_assert(BN_MAX_WEAPON_DEFS <= BN_WPN_MAX, "bn_pgame.ammo must hold every weapon slot");
_Static_assert(BN_ACT_ENEMY0 + BN_MAX_ENEMY_DEFS <= 256, "enemy kinds must fit bn_actor.kind");

struct bn_scripts {
    bn_vm         *vm;
    bn_sim_state  *cur;          /* симуляция, в которой идёт хук; NULL — загрузка */
    int32_t        cur_actor;    /* M8: актёр, чей хук идёт (−1 — не актёр): bn.player — в его пространстве */
    int32_t        depth;
    int32_t        nenemies, nweapons, nitems;
    bn_enemy_def   enemies[BN_MAX_ENEMY_DEFS];
    bn_weapon_def  weapons[BN_MAX_WEAPON_DEFS];
    bn_item_def    items[BN_MAX_ITEM_DEFS];
    int32_t        has_melee;                 /* M15.3: bn.melee описан */
    bn_melee_def   melee[BN_MELEE_COUNT];
    int32_t        has_body;                  /* M15.7: bn.body описан */
    bn_body_def    body;
    uint64_t       hash;
    uint32_t       errors;
    char           err[256];
};

/* ---- константы для сценариев ---- */

typedef struct { const char *name; int32_t v; } named;

#define PIC(n) { #n, BN_PIC_##n }
static const named k_pics[] = {
    PIC(BRICK), PIC(FLOOR_TILE), PIC(CEIL_PANEL), PIC(MOSS), PIC(SKY), PIC(CONCRETE), PIC(PLANKS), PIC(METAL),
    PIC(TEST_F), PIC(GRATE), PIC(GLASS), PIC(MIRROR), PIC(POSTER), PIC(RUG), PIC(LAMP), PIC(BARREL), PIC(SENTRY),
    PIC(TREE), PIC(CROSSHAIR), PIC(VIEWSCREEN), PIC(HUD_PANEL), PIC(EFFECTOR), PIC(LOCATOR), PIC(SWITCH_OFF),
    PIC(SWITCH_ON), PIC(DOOR), PIC(DOOR_RED), PIC(DOOR_BLUE), PIC(CRACK), PIC(RUBBLE), PIC(WATER), PIC(CONVEYOR),
    PIC(TELEPAD), PIC(EXIT), PIC(LAMP_BROKEN), PIC(HAZARD), PIC(TROOPER_WALK_A), PIC(TROOPER_WALK_B),
    PIC(TROOPER_FIRE), PIC(TROOPER_PAIN), PIC(TROOPER_DIE), PIC(DRONE), PIC(DRONE_FIRE), PIC(DRONE_DIE), PIC(PUFF),
    PIC(ROCKET), PIC(PLASMA), PIC(GRENADE), PIC(EXPLOSION), PIC(DEBRIS), PIC(HEALTH), PIC(MEDKIT), PIC(ARMOR),
    PIC(AMMO_PISTOL), PIC(AMMO_ROCKETS), PIC(AMMO_GRENADES), PIC(WEAPON_LAUNCHER), PIC(WEAPON_GRENADES),
    PIC(KEY_RED), PIC(KEY_BLUE), PIC(VIEW_PISTOL), PIC(VIEW_PISTOL_FIRE), PIC(VIEW_LAUNCHER),
    PIC(VIEW_LAUNCHER_FIRE), PIC(VIEW_GRENADE), PIC(VIEW_GRENADE_THROW), PIC(PORTAL), PIC(COUNT), PIC(HUD_PISTOL), PIC(HUD_KICK),
    PIC(HUD_SHOVE), PIC(ZOMBIE), PIC(ZOMBIE_EXT), PIC(ZOMBIE_RUNNER), PIC(ZOMBIE_SPRINTER), PIC(ZOMBIE_SOLDIER),
    PIC(ZOMBIE_BRUTE), PIC(HERO), PIC(HUD_AIM_PISTOL), PIC(HUD_AIM_SMG), PIC(HUD_AIM_AR), PIC(HUD_AIM_KR),
    PIC(HUD_AIM_SNIPER), PIC(HUD_AIM_P19), PIC(HUD_AIM_SHOTGUN),
    PIC(HUD_MACHETE), PIC(HUD_AXE), PIC(ITEM_MACHETE), PIC(ITEM_AXE), PIC(ZOMBIE_CRAWLER), PIC(HUD_SMG), PIC(HUD_AR), PIC(HUD_KR), PIC(HUD_SNIPER), PIC(HUD_P19), PIC(HUD_SHOTGUN),
    PIC(HUD_GRENADE), PIC(ITEM_SHOTGUN), PIC(ITEM_SMG), PIC(ITEM_AR), PIC(ITEM_KR), PIC(ITEM_SNIPER), PIC(ITEM_P19),
    PIC(AMMO_SHELLS), PIC(AMMO_SMG), PIC(AMMO_AR), PIC(AMMO_KR), PIC(AMMO_SNIPER), PIC(AMMO_P19), { NULL, 0 }
};
#define SND(n) { #n, BN_SND_##n }
static const named k_snds[] = {
    SND(NONE), SND(PISTOL), SND(LAUNCHER), SND(THROW), SND(EXPLOSION), SND(RICOCHET), SND(BOUNCE), SND(DOOR_MOVE),
    SND(DOOR_STOP), SND(LIFT_MOVE), SND(SWITCH), SND(LOCKED), SND(PICKUP), SND(PICKUP_WEAPON), SND(PICKUP_KEY),
    SND(PLAYER_PAIN), SND(PLAYER_DIE), SND(SPLASH), SND(TELEPORT), SND(SECRET), SND(LEVEL_DONE), SND(TROOPER_ALERT),
    SND(TROOPER_PAIN), SND(TROOPER_DIE), SND(TROOPER_SHOT), SND(DRONE_ALERT), SND(DRONE_DIE), SND(DRONE_SHOT),
    SND(PLASMA_HIT), SND(GLASS), SND(QUAKE), SND(DEMOLISH), SND(TRAIN), SND(EMPTY), SND(HUM), SND(STARTER), SND(TUBE_ON),
    SND(STEP), SND(STEP2), SND(STEP_METAL), SND(STEP_METAL2), SND(STEP_WOOD), SND(STEP_WOOD2), SND(STEP_WATER),
    SND(STEP_WATER2), SND(LAND), SND(PISTOL2), SND(PISTOL3), SND(PISTOL4), SND(PISTOL_TAIL_IN), SND(PISTOL_TAIL_OUT),
    SND(RIFLE2), SND(RIFLE3), SND(RIFLE4), SND(RIFLE5), SND(RIFLE_TAIL_IN), SND(RIFLE_TAIL_IN2), SND(RIFLE_TAIL_OUT),
    SND(RIFLE_TAIL_OUT2), SND(SHELL), SND(SHELL2), SND(SHELL3), SND(SHELL4), SND(SHELL_METAL), SND(SHELL_METAL2),
    SND(SHELL_METAL3), SND(IMPACT), SND(IMPACT2), SND(IMPACT3), SND(IMPACT_METAL), SND(IMPACT_METAL2),
    SND(IMPACT_METAL3), SND(IMPACT_WOOD), SND(IMPACT_WOOD2), SND(IMPACT_WATER), SND(IMPACT_WATER2), SND(IMPACT_FLESH),
    SND(IMPACT_FLESH2), SND(IMPACT_FLESH3), SND(IMPACT_GLASS), SND(RICOCHET2), SND(RICOCHET3), SND(WHIZ), SND(WHIZ2),
    SND(WHIZ3), SND(PISTOL5), SND(PISTOL6), SND(MAG_OUT), SND(MAG_IN), SND(MAG_DROP), SND(SLIDE), SND(SLIDE_RACK),
    SND(DRY), SND(EQUIP), SND(KICK), SND(KICK_HIT), SND(SHOVE), SND(SHOVE_HIT), SND(ZOMBIE_IDLE), SND(ZOMBIE_IDLE2),
    SND(ZOMBIE_ALERT), SND(ZOMBIE_ALERT2), SND(ZOMBIE_ATTACK), SND(ZOMBIE_ATTACK2), SND(ZOMBIE_PAIN), SND(ZOMBIE_PAIN2),
    SND(ZOMBIE_DIE), SND(ZOMBIE_DIE2), SND(ZOMBIE_BITE),
    SND(GUN_SMG), SND(GUN_SMG2), SND(GUN_SMG3), SND(GUN_AR), SND(GUN_AR2), SND(GUN_AR3), SND(GUN_KR),
    SND(GUN_KR2), SND(GUN_KR3), SND(GUN_SNIPER), SND(GUN_SNIPER2), SND(GUN_SHOTGUN), SND(GUN_SHOTGUN2), SND(GUN_P19),
    SND(GUN_P19_2), SND(RMAG_OUT), SND(RMAG_IN), SND(RBOLT), SND(RBOLT2), SND(REQUIP), SND(BATT_OUT),
    SND(BATT_IN), SND(SMG_ARM), SND(SMG_CHARGE), SND(PUMP_BACK), SND(PUMP_FWD), SND(SHELL_IN), SND(SG_DRY), SND(GRENADE_PIN),
    SND(RUNNER_IDLE), SND(RUNNER_IDLE2), SND(RUNNER_ALERT), SND(RUNNER_ALERT2), SND(RUNNER_ATTACK), SND(RUNNER_ATTACK2), SND(RUNNER_PAIN), SND(RUNNER_PAIN2), SND(RUNNER_DIE), SND(RUNNER_DIE2),
    SND(SPRINTER_IDLE), SND(SPRINTER_IDLE2), SND(SPRINTER_ALERT), SND(SPRINTER_ALERT2), SND(SPRINTER_ATTACK), SND(SPRINTER_ATTACK2), SND(SPRINTER_PAIN), SND(SPRINTER_PAIN2), SND(SPRINTER_DIE), SND(SPRINTER_DIE2),
    SND(SOLDIER_IDLE), SND(SOLDIER_IDLE2), SND(SOLDIER_ALERT), SND(SOLDIER_ALERT2), SND(SOLDIER_ATTACK), SND(SOLDIER_ATTACK2), SND(SOLDIER_PAIN), SND(SOLDIER_PAIN2), SND(SOLDIER_DIE), SND(SOLDIER_DIE2),
    SND(BRUTE_IDLE), SND(BRUTE_IDLE2), SND(BRUTE_ALERT), SND(BRUTE_ALERT2), SND(BRUTE_ATTACK), SND(BRUTE_ATTACK2), SND(BRUTE_PAIN), SND(BRUTE_PAIN2), SND(BRUTE_DIE), SND(BRUTE_DIE2),
    SND(BLADE_SWING), SND(BLADE_SWING2), SND(BLADE_SWING3), SND(BLADE_SWING4), SND(BLADE_HEAVY), SND(MACHETE_HIT), SND(MACHETE_HIT2), SND(MACHETE_HIT3), SND(MACHETE_HIT4), SND(AXE_HIT), SND(AXE_HIT2), SND(AXE_HIT3), SND(AXE_HIT4), SND(BLOCK), SND(BLOCK2),
    SND(CRAWLER_IDLE), SND(CRAWLER_IDLE2), SND(CRAWLER_ALERT), SND(CRAWLER_ALERT2), SND(CRAWLER_ATTACK), SND(CRAWLER_ATTACK2), SND(CRAWLER_PAIN), SND(CRAWLER_PAIN2), SND(CRAWLER_DIE), SND(CRAWLER_DIE2),
    { NULL, 0 }
};
#define MSG(n) { #n, BN_MSG_##n }
static const named k_msgs[] = {
    MSG(NONE), MSG(LOCKED_RED), MSG(LOCKED_BLUE), MSG(KEY_RED), MSG(KEY_BLUE), MSG(HEALTH), MSG(MEDKIT), MSG(ARMOR),
    MSG(AMMO_PISTOL), MSG(AMMO_ROCKETS), MSG(AMMO_GRENADES), MSG(LAUNCHER), MSG(GRENADES), MSG(SECRET),
    MSG(LEVEL_DONE), MSG(DIED), MSG(NO_AMMO), MSG(TELEPORT_ON), MSG(SHOTGUN), MSG(SMG), MSG(AR), MSG(KR), MSG(SNIPER),
    MSG(P19), MSG(AMMO_SHELLS), MSG(AMMO_SMG), MSG(AMMO_AR), MSG(AMMO_KR), MSG(AMMO_SNIPER), MSG(AMMO_P19), MSG(MACHETE), MSG(AXE), { NULL, 0 }
};
static const named k_states[] = {
    { "SLEEP", BN_ES_SLEEP }, { "CHASE", BN_ES_CHASE }, { "ATTACK", BN_ES_ATTACK }, { "PAIN", BN_ES_PAIN },
    { "DYING", BN_ES_DYING }, { NULL, 0 }
};
static const named k_projs[] = { { "ROCKET", BN_ACT_ROCKET }, { "PLASMA", BN_ACT_PLASMA }, { "GRENADE", BN_ACT_GRENADE }, { NULL, 0 } };
static const named k_keys[] = { { "RED", (int32_t)BN_KEY_RED }, { "BLUE", (int32_t)BN_KEY_BLUE }, { NULL, 0 } };

/* ---- общее ---- */

static bn_scripts *sc_of(lua_State *L) { return (bn_scripts *)bn_vm_user(L); }

/* Ошибка с местом вызова в сценарии (уровень 1: Lua-функция, вызвавшая функцию движка). */
static int fail(lua_State *L, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    luaL_where(L, 1);
    lua_pushvfstring(L, fmt, ap);
    va_end(ap);
    lua_concat(L, 2);
    return lua_error(L);
}

static bn_sim_state *cur_sim(lua_State *L)
{
    bn_sim_state *s = sc_of(L)->cur;
    if (!s) fail(L, "engine services work only inside hooks, not while loading scripts");
    return s;
}

static lua_Integer arg_range(lua_State *L, int i, lua_Integer lo, lua_Integer hi)
{
    const lua_Integer v = luaL_checkinteger(L, i);
    if (v < lo || v > hi) luaL_argerror(L, i, lua_pushfstring(L, "%I out of range [%I, %I]", v, lo, hi));
    return v;
}
static int32_t arg_i32(lua_State *L, int i) { return (int32_t)arg_range(L, i, INT32_MIN, INT32_MAX); }
static bn_angle arg_ang(lua_State *L, int i) { return (bn_angle)(uint32_t)arg_range(L, i, INT32_MIN, UINT32_MAX); }

/* ---- виды: актёр и игрок ---- */

static const char k_actor_mt[] = "bn.actor", k_player_mt[] = "bn.player";
typedef struct { int32_t index, sprite; } view_t;

static void push_actor(lua_State *L, int32_t ai, int32_t sprite)
{
    view_t *v = (view_t *)lua_newuserdatauv(L, sizeof *v, 0);
    v->index = ai;
    v->sprite = sprite;
    luaL_setmetatable(L, k_actor_mt);
}

static void push_player(lua_State *L, int32_t p)
{
    view_t *v = (view_t *)lua_newuserdatauv(L, sizeof *v, 0);
    v->index = p;
    v->sprite = -1;
    luaL_setmetatable(L, k_player_mt);
}

static bn_actor *to_actor(lua_State *L, const view_t *v, bn_sim_state *s)
{
    bn_actor *a = &s->game.actors[v->index];
    if (a->sprite != v->sprite) fail(L, "actor %d no longer exists", (int)v->index);
    return a;
}

static bn_actor *check_actor(lua_State *L, int idx, bn_sim_state **ps, int32_t *pai)
{
    const view_t *v = (const view_t *)luaL_checkudata(L, idx, k_actor_mt);
    bn_sim_state *s = cur_sim(L);
    bn_actor *a = to_actor(L, v, s);
    if (ps) *ps = s;
    if (pai) *pai = v->index;
    return a;
}

static int32_t check_player(lua_State *L, int idx, bn_sim_state **ps)
{
    const view_t *v = (const view_t *)luaL_checkudata(L, idx, k_player_mt);
    bn_sim_state *s = cur_sim(L);
    if (v->index < 0 || v->index >= (int32_t)s->nplayers) fail(L, "player %d does not exist", (int)v->index);
    *ps = s;
    return v->index;
}

static int32_t arg_player_no(lua_State *L, int i, const bn_sim_state *s)
{
    return (int32_t)arg_range(L, i, 0, (lua_Integer)s->nplayers - 1);
}

static int field_id(lua_State *L, const char *const *names, int n, const char *what)
{
    const char *k = luaL_checkstring(L, 2);
    for (int i = 0; i < n; ++i) if (strcmp(k, names[i]) == 0) return i;
    return fail(L, "%s has no field '%s'", what, k);
}

static lua_Integer value_range(lua_State *L, const char *field, lua_Integer lo, lua_Integer hi)
{
    if (!lua_isinteger(L, 3)) return fail(L, "field '%s' takes an integer, got %s", field, luaL_typename(L, 3));
    const lua_Integer v = lua_tointeger(L, 3);
    if (v < lo || v > hi) return fail(L, "field '%s': %I out of range [%I, %I]", field, v, lo, hi);
    return v;
}

/* поля актёра: до AF_STATE — только чтение */
enum { AF_ID, AF_DEF, AF_SPRITE, AF_X, AF_Y, AF_Z, AF_SECTOR,
       AF_STATE, AF_TIMER, AF_TIMER2, AF_COOLDOWN, AF_UNSEEN, AF_WANDER, AF_WANDER_ANG, AF_GX, AF_GY,
       AF_FLAGS, AF_TARGET, AF_HEALTH, AF_PIC, AF_TIMER3, AF_MODE, AF_ANG, AF_COUNT };
static const char *const k_afield[AF_COUNT] = {
    "id", "def", "sprite", "x", "y", "z", "sector",
    "state", "timer", "timer2", "cooldown", "unseen", "wander", "wander_ang", "gx", "gy",
    "flags", "target", "health", "pic", "timer3", "mode", "ang"
};

static int actor_index(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    const bn_actor *a = check_actor(L, 1, &s, &ai);
    const bn_sprite *sp = &s->world->sprites[a->sprite];
    lua_Integer v = 0;
    switch (field_id(L, k_afield, AF_COUNT, "actor")) {
    case AF_ID:         v = ai; break;
    case AF_DEF:        v = bn_act_is_enemy(a->kind) ? (lua_Integer)a->kind - BN_ACT_ENEMY0 : -1; break;
    case AF_SPRITE:     v = a->sprite; break;
    case AF_X:          v = sp->x; break;
    case AF_Y:          v = sp->y; break;
    case AF_Z:          v = sp->z; break;
    case AF_SECTOR:     v = sp->sectnum; break;
    case AF_STATE:      v = a->state; break;
    case AF_TIMER:      v = a->timer; break;
    case AF_TIMER2:     v = a->timer2; break;
    case AF_COOLDOWN:   v = a->cooldown; break;
    case AF_UNSEEN:     v = a->unseen; break;
    case AF_WANDER:     v = a->wander; break;
    case AF_WANDER_ANG: v = a->wander_ang; break;
    case AF_GX:         v = a->gx; break;
    case AF_GY:         v = a->gy; break;
    case AF_FLAGS:      v = a->flags; break;
    case AF_TARGET:     v = a->target; break;
    case AF_HEALTH:     v = a->health; break;
    case AF_PIC:        v = sp->picnum; break;
    case AF_TIMER3:     v = a->timer3; break;
    case AF_MODE:       v = a->mode; break;
    default:            v = sp->ang; break;
    }
    lua_pushinteger(L, v);
    return 1;
}

static int actor_newindex(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    bn_actor *a = check_actor(L, 1, &s, &ai);
    bn_sprite *sp = &s->world->sprites[a->sprite];
    const int f = field_id(L, k_afield, AF_COUNT, "actor");
    const char *name = k_afield[f];
    if (f < AF_STATE) return fail(L, "actor field '%s' is read-only", name);
    switch (f) {
    case AF_STATE:
        if (a->state == BN_ES_DYING) return fail(L, "a dying actor's state cannot change");
        /* гибель — только от урона; SLEEP и бодрствование переносят спрайт в нужный список */
        bn_act_set_state(s, ai, (uint8_t)value_range(L, name, BN_ES_SLEEP, BN_ES_PAIN));
        break;
    case AF_TIMER:      a->timer = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_TIMER2:     a->timer2 = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_COOLDOWN:   a->cooldown = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_UNSEEN:     a->unseen = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_WANDER:     a->wander = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_WANDER_ANG: a->wander_ang = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_GX:         a->gx = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_GY:         a->gy = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_FLAGS:      a->flags = (uint16_t)value_range(L, name, 0, 0xFFFF); break;
    case AF_TARGET:     a->target = (int32_t)value_range(L, name, -1, (lua_Integer)s->nplayers - 1); break;
    case AF_HEALTH:     a->health = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_PIC:        sp->picnum = (int32_t)value_range(L, name, 0, 32767); break;
    case AF_TIMER3:     a->timer3 = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    case AF_MODE:       a->mode = (int32_t)value_range(L, name, INT32_MIN, INT32_MAX); break;
    default:            sp->ang = (bn_angle)(uint32_t)value_range(L, name, INT32_MIN, UINT32_MAX); break;
    }
    return 0;
}

/* поля игрока: до PF_HEALTH — только чтение */
enum { PF_ID, PF_X, PF_Y, PF_Z, PF_EYE, PF_HEIGHT, PF_SECTOR, PF_ANG, PF_VX, PF_VY, PF_DEAD,
       PF_HEALTH, PF_ARMOR, PF_WEAPONS, PF_WEAPON, PF_FIRE_TIMER, PF_KEYS, PF_COUNT };
static const char *const k_pfield[PF_COUNT] = {
    "id", "x", "y", "z", "eye", "height", "sector", "ang", "vx", "vy", "dead",
    "health", "armor", "weapons", "weapon", "fire_timer", "keys"
};

static int player_index(lua_State *L)
{
    bn_sim_state *s;
    const int32_t p = check_player(L, 1, &s);
    const bn_player *pl = &s->players[p];
    const bn_pgame *pg = &s->game.pl[p];
    lua_Integer v = 0;
    switch (field_id(L, k_pfield, PF_COUNT, "player")) {
    case PF_ID:         v = p; break;
    case PF_X:          v = pl->x_q8 >> 8; break;
    case PF_Y:          v = pl->y_q8 >> 8; break;
    case PF_Z:          v = (int32_t)(pl->z_q8 >> 8); break;
    case PF_EYE:        v = bn_player_eye_z(pl); break;
    case PF_HEIGHT:     v = pl->height; break;
    case PF_SECTOR:     v = pl->sector; break;
    case PF_ANG:        v = pl->ang; break;
    case PF_VX:         v = pl->vx_q8; break;
    case PF_VY:         v = pl->vy_q8; break;
    case PF_DEAD:       v = pg->dead; break;
    case PF_HEALTH:     v = pg->health; break;
    case PF_ARMOR:      v = pg->armor; break;
    case PF_WEAPONS:    v = pg->weapons; break;
    case PF_WEAPON:     v = pg->weapon; break;
    case PF_FIRE_TIMER: v = pg->fire_timer; break;
    default:            v = pg->keys; break;
    }
    lua_pushinteger(L, v);
    return 1;
}

static int player_newindex(lua_State *L)
{
    bn_sim_state *s;
    const int32_t p = check_player(L, 1, &s);
    bn_pgame *pg = &s->game.pl[p];
    const int32_t nw = bn_scripts_weapon_count(s->scripts);
    const int f = field_id(L, k_pfield, PF_COUNT, "player");
    const char *name = k_pfield[f];
    if (f < PF_HEALTH) return fail(L, "player field '%s' is read-only", name);
    switch (f) {
    case PF_HEALTH:     pg->health = (int32_t)value_range(L, name, 1, INT32_MAX); break;   /* смерть — только от урона */
    case PF_ARMOR:      pg->armor = (int32_t)value_range(L, name, 0, INT32_MAX); break;
    case PF_WEAPONS:    pg->weapons = (uint32_t)value_range(L, name, 0, ((lua_Integer)1 << nw) - 1); break;
    case PF_WEAPON:     bn_wpn_select(s, pg, (int32_t)value_range(L, name, 0, nw > 0 ? nw - 1 : 0)); break;   /* M15.8: достать */
    case PF_FIRE_TIMER: pg->fire_timer = (int32_t)value_range(L, name, 0, INT32_MAX); break;
    default:            pg->keys = (uint32_t)value_range(L, name, 0, UINT32_MAX); break;
    }
    return 0;
}

/* ---- службы движка ---- */

static int s_tick(lua_State *L) { lua_pushinteger(L, cur_sim(L)->game.tick); return 1; }

static int s_rand(lua_State *L)
{
    bn_sim_state *s = cur_sim(L);
    const int32_t lo = arg_i32(L, 1), hi = arg_i32(L, 2);
    if ((int64_t)hi - lo >= INT32_MAX) return luaL_argerror(L, 2, "range is too wide");
    lua_pushinteger(L, bn_g_rand(s, lo, hi));
    return 1;
}

static int s_target(lua_State *L)
{
    bn_sim_state *s;
    const bn_actor *a = check_actor(L, 1, &s, NULL);
    lua_pushinteger(L, bn_act_pick_target(s, a));
    return 1;
}

static int s_sees(lua_State *L)
{
    bn_sim_state *s;
    const bn_actor *a = check_actor(L, 1, &s, NULL);
    lua_pushboolean(L, bn_act_sees(s, a, arg_player_no(L, 2, s)));
    return 1;
}

static int s_player(lua_State *L)
{
    bn_sim_state *s = cur_sim(L);
    const int32_t p = arg_player_no(L, 1, s);
    const bn_player *pl = &s->players[p];
    /* M8: в хуке врага — видимое из его пространства положение (через порталы) */
    bn_coord x = (bn_coord)(pl->x_q8 >> 8), y = (bn_coord)(pl->y_q8 >> 8);
    int32_t dz = 0;
    const int32_t ai = sc_of(L)->cur_actor;
    if (ai >= 0 && ai < s->game.nactors_hi && s->game.actors[ai].sprite >= 0)
        bn_act_player_seen_at(s, &s->game.actors[ai], p, &x, &y, &dz);
    lua_pushinteger(L, x);
    lua_pushinteger(L, y);
    lua_pushinteger(L, (int32_t)(pl->z_q8 >> 8) + dz);
    lua_pushinteger(L, bn_player_eye_z(pl) + dz);
    lua_pushinteger(L, pl->height);
    return 5;
}

static int s_eye(lua_State *L)
{
    bn_sim_state *s;
    const bn_actor *a = check_actor(L, 1, &s, NULL);
    lua_pushinteger(L, bn_act_eye_z(s, a));
    return 1;
}

static int s_move(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    check_actor(L, 1, &s, &ai);
    const bn_angle ang = arg_ang(L, 2);
    const int32_t speed = (int32_t)arg_range(L, 3, 0, 1 << 20);
    lua_pushboolean(L, bn_act_move(s, ai, ang, speed));
    return 1;
}

static int s_fall(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    check_actor(L, 1, &s, &ai);
    bn_act_fall(s, ai);
    return 0;
}

static int s_hover(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    check_actor(L, 1, &s, &ai);
    bn_act_hover(s, ai, arg_player_no(L, 2, s));
    return 0;
}

/* Откуда стреляет вид: актёр — из глаз, игрок — из ствола. */
typedef struct { int32_t x, y, z, sect, shooter; } origin;

static int view_origin(lua_State *L, int idx, bn_sim_state **ps, origin *o)
{
    if (luaL_testudata(L, idx, k_actor_mt)) {
        const bn_actor *a = check_actor(L, idx, ps, NULL);
        const bn_sprite *sp = &(*ps)->world->sprites[a->sprite];
        o->x = sp->x;
        o->y = sp->y;
        o->z = bn_act_eye_z(*ps, a);
        o->sect = sp->sectnum;
        o->shooter = a->sprite;
        return 1;
    }
    const int32_t p = check_player(L, idx, ps);
    const bn_player *pl = &(*ps)->players[p];
    o->x = (int32_t)(pl->x_q8 >> 8);
    o->y = (int32_t)(pl->y_q8 >> 8);
    o->z = bn_player_eye_z(pl) + Z16(8);
    o->sect = pl->sector;
    o->shooter = pl->body;
    return 0;
}

static int s_sound(lua_State *L)
{
    bn_sim_state *s;
    origin o;
    const int actor = view_origin(L, 1, &s, &o);
    const uint16_t snd = (uint16_t)arg_range(L, 2, 0, BN_SND_COUNT - 1);
    if (snd == BN_SND_NONE) return 0;
    if (actor) bn_g_sound_sprite(&s->game, s->world, snd, o.shooter);
    else bn_g_sound_at(&s->game, snd, o.x, o.y, o.z);
    return 0;
}

static int s_shoot(lua_State *L)
{
    bn_sim_state *s;
    origin o;
    view_origin(L, 1, &s, &o);
    const bn_angle ang = arg_ang(L, 2);
    const int32_t vz = arg_i32(L, 3);
    const int32_t damage = (int32_t)arg_range(L, 4, 0, 1000000);
    lua_pushinteger(L, bn_g_shoot_hitscan(s, o.shooter, o.x, o.y, o.z, o.sect, ang, vz, damage));
    return 1;
}

static int s_projectile(lua_State *L)
{
    bn_sim_state *s;
    origin o;
    view_origin(L, 1, &s, &o);
    const lua_Integer kind = luaL_checkinteger(L, 2);
    if (kind != BN_ACT_ROCKET && kind != BN_ACT_PLASMA && kind != BN_ACT_GRENADE) return luaL_argerror(L, 2, "expected bn.proj.*");
    const int64_t lim = (int64_t)1 << 30;
    const int64_t vx = arg_range(L, 3, -lim, lim), vy = arg_range(L, 4, -lim, lim), vz = arg_range(L, 5, -lim, lim);
    lua_pushinteger(L, bn_act_spawn_projectile(s, (uint8_t)kind, o.shooter, o.x, o.y, o.z, o.sect, vx, vy, vz));
    return 1;
}

static int s_drop(lua_State *L)
{
    bn_sim_state *s;
    const bn_actor *a = check_actor(L, 1, &s, NULL);
    const int32_t pic = (int32_t)arg_range(L, 2, 0, 32767);
    const bn_sprite *sp = &s->world->sprites[a->sprite];
    lua_pushinteger(L, bn_act_spawn_item(s, pic, sp->x, sp->y, s->world->sectors[sp->sectnum].floor.z, sp->sectnum));
    return 1;
}

static int32_t arg_slot(lua_State *L, int i)
{
    const int32_t n = sc_of(L)->nweapons;
    if (n == 0) fail(L, "no weapons are defined");
    return (int32_t)arg_range(L, i, 0, n - 1);
}

static int s_ammo(lua_State *L)
{
    bn_sim_state *s;
    const int32_t p = check_player(L, 1, &s);
    lua_pushinteger(L, s->game.pl[p].ammo[arg_slot(L, 2)]);
    return 1;
}

static int s_set_ammo(lua_State *L)
{
    bn_sim_state *s;
    const int32_t p = check_player(L, 1, &s);
    const int32_t w = arg_slot(L, 2);
    const lua_Integer n = luaL_checkinteger(L, 3), max = sc_of(L)->weapons[w].max_ammo;
    bn_pgame *pg = &s->game.pl[p];
    pg->ammo[w] = (int32_t)(n < 0 ? 0 : n > max ? max : n);
    /* M15.8: оружия ещё нет — оно приходит заряженным (магазин из этих патронов), иначе после подбора сразу перезарядка */
    const int32_t mag = sc_of(L)->weapons[w].mag;
    if (mag > 0 && !(pg->weapons & (1u << w))) pg->mag[w] = pg->ammo[w] < mag ? pg->ammo[w] : mag;
    return 0;
}

static int s_max_ammo(lua_State *L)
{
    lua_pushinteger(L, sc_of(L)->weapons[arg_slot(L, 1)].max_ammo);
    return 1;
}

/* DEVLOG #059: bn.grab(a, p, shoves, bite[, leg]) — враг хватает игрока p: отбиться — shoves толчков (E, огонь, пинок),
 * укус — bite урона. true — схватил (игрок жив, на земле, не в воде, не схвачен, прошла пауза после прошлого).
 * DEVLOG #062: leg — за ногу (ползун): игрок ходит медленно и стреляет, укус раз в секунду, вырваться — пинок или удар
 * от 8 урона, через 10 с отпускает сам (shoves не нужен). */
static int s_grab(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    check_actor(L, 1, &s, &ai);
    const int32_t p = arg_player_no(L, 2, s);
    const int32_t shoves = (int32_t)arg_range(L, 3, 1, 100);
    const int32_t bite = (int32_t)arg_range(L, 4, 0, 100000);
    const int leg = lua_toboolean(L, 5);                       /* DEVLOG #062: за ногу (ползун) */
    lua_pushboolean(L, bn_grab_begin(s, ai, p, shoves, bite, leg));
    return 1;
}

/* DEVLOG #060: bn.aiming(p) → насколько игрок p (вид игрока) прицелился, 0…100 (0 — от бедра, 100 — у глаза) */
static int s_aiming(lua_State *L)
{
    bn_sim_state *s;
    const int32_t p = check_player(L, 1, &s);
    const bn_pgame *pg = &s->game.pl[p];
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, pg->weapon);
    lua_pushinteger(L, d && d->aim_time > 0 ? pg->aim_t * 100 / d->aim_time : 0);
    return 1;
}

/* bn.grabbing(a) → игрок и тиков захвата, если a держит игрока; иначе nil */
static int s_grabbing(lua_State *L)
{
    bn_sim_state *s;
    int32_t ai;
    check_actor(L, 1, &s, &ai);
    const int32_t p = bn_grab_holder_of(s, ai);
    if (p < 0) { lua_pushnil(L); return 1; }
    lua_pushinteger(L, p);
    lua_pushinteger(L, s->game.pl[p].grab_t);
    return 2;
}

/* ---- регистрация описаний (только при загрузке) ---- */

static void check_loading(lua_State *L, const char *fn)
{
    if (bn_vm_frozen(sc_of(L)->vm)) fail(L, "%s: definitions are accepted only while scripts load", fn);
    luaL_checktype(L, 1, LUA_TTABLE);
}

/* Целое поле таблицы t: нет — def (или ошибка, если required). */
static int32_t get_int(lua_State *L, int t, const char *k, int required, int32_t def, int32_t lo, int32_t hi)
{
    int32_t v = def;
    const int ty = lua_getfield(L, t, k);
    if (ty == LUA_TNIL) {
        if (required) fail(L, "field '%s' is required", k);
    } else if (!lua_isinteger(L, -1)) {
        fail(L, "field '%s' must be an integer, got %s", k, luaL_typename(L, -1));
    } else {
        const lua_Integer x = lua_tointeger(L, -1);
        if (x < lo || x > hi) fail(L, "field '%s': %I out of range [%d, %d]", k, x, (int)lo, (int)hi);
        v = (int32_t)x;
    }
    lua_pop(L, 1);
    return v;
}

static int get_bool(lua_State *L, int t, const char *k)
{
    lua_getfield(L, t, k);
    const int v = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return v;
}

static void get_name(lua_State *L, int t, char out[BN_SCRIPT_NAME])
{
    if (lua_getfield(L, t, "name") != LUA_TSTRING) fail(L, "field 'name' (string) is required");
    size_t n;
    const char *s = lua_tolstring(L, -1, &n);
    if (n == 0 || n >= BN_SCRIPT_NAME) fail(L, "name must be 1..%d characters", BN_SCRIPT_NAME - 1);
    for (size_t i = 0; i < n; ++i)
        if ((unsigned char)s[i] < 32 || (unsigned char)s[i] > 126) fail(L, "name must be printable ASCII (the HUD font is Latin)");
    memcpy(out, s, n + 1);
    lua_pop(L, 1);
}

/* Подтаблица t[k] (или nil) — на вершину стека; возвращает её абсолютный индекс, 0 — нет. */
static int sub_table(lua_State *L, int t, const char *k)
{
    const int ty = lua_getfield(L, t, k);
    if (ty == LUA_TTABLE) return lua_gettop(L);
    if (ty != LUA_TNIL) fail(L, "field '%s' must be a table", k);
    return 0;
}

static int get_hook(lua_State *L, int t, const char *k, int required)
{
    const int ty = lua_getfield(L, t, k);
    if (ty == LUA_TFUNCTION) return bn_vm_ref(sc_of(L)->vm);
    lua_pop(L, 1);
    if (ty != LUA_TNIL) fail(L, "hook '%s' must be a function", k);
    if (required) fail(L, "hook '%s' is required", k);
    return 0;
}

static void check_pic_free(lua_State *L, const bn_scripts *sc, int32_t pic)
{
    for (int32_t i = 0; i < sc->nenemies; ++i)
        if (sc->enemies[i].pic == pic) fail(L, "tile %d already spawns enemy '%s'", (int)pic, sc->enemies[i].name);
    for (int32_t i = 0; i < sc->nitems; ++i)
        if (sc->items[i].pic == pic) fail(L, "tile %d is already an item", (int)pic);
}

/* bn.actor{ name, pic, health, radius, height, rep, step?, lift?, flies?, falls?, machine?,
 *           frames = { die, die_count }, sounds = { die }, hit = { radius?, head?, head_radius?, head_mult? }?,
 *           think, wake?, pain?, die?, release? } → номер */
static int r_actor(lua_State *L)
{
    bn_scripts *sc = sc_of(L);
    check_loading(L, "bn.actor");
    if (sc->nenemies >= BN_MAX_ENEMY_DEFS) return fail(L, "bn.actor: too many enemy kinds (max %d)", BN_MAX_ENEMY_DEFS);
    bn_enemy_def d;
    memset(&d, 0, sizeof d);
    get_name(L, 1, d.name);
    for (int32_t i = 0; i < sc->nenemies; ++i)
        if (strcmp(sc->enemies[i].name, d.name) == 0) return fail(L, "enemy '%s' is already defined", d.name);
    d.pic = get_int(L, 1, "pic", 1, 0, 0, 32767);
    check_pic_free(L, sc, d.pic);
    d.health = get_int(L, 1, "health", 1, 0, 1, 1000000);
    d.radius = get_int(L, 1, "radius", 1, 0, 8, 1020);
    d.height = get_int(L, 1, "height", 1, 0, Z16(16), Z16(8192));
    d.repeat = get_int(L, 1, "rep", 0, 32, 1, 255);
    d.flies = get_bool(L, 1, "flies");
    d.falls = get_bool(L, 1, "falls");
    d.machine = get_bool(L, 1, "machine");
    d.step = get_int(L, 1, "step", 0, d.flies ? Z16(16) : Z16(64), 0, Z16(1024));
    d.lift = get_int(L, 1, "lift", 0, 0, 0, Z16(8192));
    const int fr = sub_table(L, 1, "frames");
    if (!fr) return fail(L, "field 'frames' is required");
    d.die_pic = get_int(L, fr, "die", 1, 0, 0, 32767);
    d.die_count = get_int(L, fr, "die_count", 0, 1, 1, 64);
    lua_pop(L, 1);
    const int so = sub_table(L, 1, "sounds");
    d.snd_die = so ? get_int(L, so, "die", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1) : BN_SND_NONE;
    if (so) lua_pop(L, 1);
    d.low = get_bool(L, 1, "low");                         /* DEVLOG #062: ползун */
    const int ht = sub_table(L, 1, "hit");             /* DEVLOG #060: рост для попадания и голова */
    if (ht) {
        d.hit = 1;
        d.hit_radius = get_int(L, ht, "radius", 0, d.radius, 8, 1020);
        d.head = get_int(L, ht, "head", 0, 0, 0, d.height);
        d.head_radius = get_int(L, ht, "head_radius", 0, d.hit_radius / 2, 8, 1020);
        d.head_mult = get_int(L, ht, "head_mult", 0, 250, 100, 1000);
        lua_pop(L, 1);
    }
    d.hook_think = get_hook(L, 1, "think", 1);
    d.hook_wake = get_hook(L, 1, "wake", 0);
    d.hook_pain = get_hook(L, 1, "pain", 0);
    d.hook_die = get_hook(L, 1, "die", 0);
    d.hook_release = get_hook(L, 1, "release", 0);
    lua_pushvalue(L, 1);
    bn_vm_ref(sc->vm);                     /* описание целиком — в хэш окружения */
    sc->enemies[sc->nenemies] = d;
    lua_pushinteger(L, sc->nenemies++);
    return 1;
}

/* M15: анимация «в руках» из подтаблицы t[k]: { pic, n?, len, at? } (at — тики начала кадров, тогда n = #at) */
static void get_anim(lua_State *L, int t, const char *k, bn_wanim *a)
{
    const int at = sub_table(L, t, k);
    if (!at) return;
    a->pic = get_int(L, at, "pic", 1, 0, 0, 32767);
    a->len = get_int(L, at, "len", 1, 0, 1, 6000);
    const int ty = lua_getfield(L, at, "at");
    if (ty == LUA_TTABLE) {
        const lua_Integer n = luaL_len(L, -1);
        if (n < 1 || n > BN_WANIM_FRAMES) fail(L, "anim '%s': 'at' must list 1..%d frames", k, BN_WANIM_FRAMES);
        a->n = (int32_t)n;
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_geti(L, -1, i);
            if (!lua_isinteger(L, -1)) fail(L, "anim '%s': 'at' must hold integers", k);
            const lua_Integer v = lua_tointeger(L, -1);
            if (v < 0 || v >= a->len || (i > 1 && v <= a->at[i - 2])) fail(L, "anim '%s': 'at' must grow within [0, len)", k);
            a->at[i - 1] = (int16_t)v;
            lua_pop(L, 1);
        }
    } else if (ty != LUA_TNIL) {
        fail(L, "anim '%s': 'at' must be a table", k);
    }
    lua_pop(L, 1);
    if (!a->n) {
        a->n = get_int(L, at, "n", 1, 0, 1, BN_WANIM_FRAMES);
        for (int32_t i = 0; i < a->n; ++i) a->at[i] = (int16_t)(a->len * i / a->n);
    }
    if (a->pic + a->n > 32768) fail(L, "anim '%s': tiles out of range", k);
    lua_pop(L, 1);
}

/* звуки действия: { {тик, звук}, … } */
static int32_t get_wsnd(lua_State *L, int t, const char *k, bn_wsnd *out, int32_t len)
{
    const int st = sub_table(L, t, k);
    if (!st) return 0;
    const lua_Integer n = luaL_len(L, st);
    if (n > BN_WSND_MAX) fail(L, "sounds '%s': at most %d", k, BN_WSND_MAX);
    for (lua_Integer i = 1; i <= n; ++i) {
        if (lua_geti(L, st, i) != LUA_TTABLE) fail(L, "sounds '%s': entries are {tick, sound}", k);
        lua_geti(L, -1, 1); lua_geti(L, -2, 2);
        if (!lua_isinteger(L, -2) || !lua_isinteger(L, -1)) fail(L, "sounds '%s': entries are {tick, sound}", k);
        const lua_Integer tk = lua_tointeger(L, -2), sn = lua_tointeger(L, -1);
        if (tk < 0 || tk >= (len > 0 ? len : 1) || sn <= 0 || sn >= BN_SND_COUNT) fail(L, "sounds '%s': entry %I out of range", k, i);
        out[i - 1].tick = (int16_t)tk;
        out[i - 1].snd = (uint16_t)sn;
        lua_pop(L, 3);
    }
    lua_pop(L, 1);
    return (int32_t)n;
}

/* окно удара t.hit = { от, до } в пределах [0, len) */
static void get_window(lua_State *L, int t, const char *k, int32_t len, int32_t *from, int32_t *to)
{
    if (lua_getfield(L, t, "hit") != LUA_TTABLE) fail(L, "%s: 'hit' = {from, to} is required", k);
    lua_geti(L, -1, 1); lua_geti(L, -2, 2);
    if (!lua_isinteger(L, -2) || !lua_isinteger(L, -1)) fail(L, "%s: 'hit' = {from, to} (ticks)", k);
    *from = (int32_t)lua_tointeger(L, -2);
    *to = (int32_t)lua_tointeger(L, -1);
    if (*from < 0 || *to < *from || *to >= len) fail(L, "%s: 'hit' must lie within [0, len)", k);
    lua_pop(L, 3);
}

/* DEVLOG #061: удар холодным оружием { len, hit = {от, до}, open?, range, cone (градусы), damage, push?, targets? } */
static void get_blow(lua_State *L, int t, const char *k, bn_blow *b)
{
    b->len = get_int(L, t, "len", 1, 0, 2, 600);
    get_window(L, t, k, b->len, &b->hit_from, &b->hit_to);
    b->open = get_int(L, t, "open", 0, b->len, b->hit_from, b->len);
    b->range = get_int(L, t, "range", 1, 0, 16, 8192);
    b->cone = (int32_t)((int64_t)get_int(L, t, "cone", 0, 30, 1, 89) * 11930465);
    b->damage = get_int(L, t, "damage", 1, 0, 0, 100000);
    b->push = get_int(L, t, "push", 0, 0, 0, 100000);
    b->targets = get_int(L, t, "targets", 0, 1, 1, 4);
}

/* bn.weapon{ name, interval, max_ammo, start?, view, view_fire?, fire_time?, hide_empty?, mag?, chamber?, reload?,
 *            reload_at?, reload_empty?, reload_empty_at?, shells?, pump?, throw?, inspect?, equip?, anim?, sounds?,
 *            fire } → слот
 * M15.8: shells = { start, insert, insert_at, finish } — заряжание по одному патрону (вместо reload), pump — накачка
 * после заряжания пустого; throw = { at, len } — бросок с замахом (fire — на тике at); sounds.fire — звуки на тиках
 * после выстрела (накачка, затвор). */
static int r_weapon(lua_State *L)
{
    bn_scripts *sc = sc_of(L);
    check_loading(L, "bn.weapon");
    if (sc->nweapons >= BN_MAX_WEAPON_DEFS) return fail(L, "bn.weapon: too many weapons (max %d)", BN_MAX_WEAPON_DEFS);
    bn_weapon_def d;
    memset(&d, 0, sizeof d);
    get_name(L, 1, d.name);
    d.interval = get_int(L, 1, "interval", 1, 0, 1, 6000);
    d.max_ammo = get_int(L, 1, "max_ammo", 1, 0, 1, 1000000);
    d.start_ammo = get_int(L, 1, "start", 0, -1, 0, d.max_ammo);
    d.view = get_int(L, 1, "view", 1, 0, 0, 32767);
    d.view_fire = get_int(L, 1, "view_fire", 0, d.view, 0, 32767);
    d.fire_time = get_int(L, 1, "fire_time", 0, 4, 0, 6000);
    d.hide_empty = get_bool(L, 1, "hide_empty");
    d.mag = get_int(L, 1, "mag", 0, 0, 0, 1000);
    d.chamber = get_bool(L, 1, "chamber");
    d.equip = get_int(L, 1, "equip", 0, 0, 0, 600);
    d.inspect = get_int(L, 1, "inspect", 0, 0, 0, 1200);
    const int sh = sub_table(L, 1, "shells");
    if (sh) {
        if (!d.mag) fail(L, "'shells' needs 'mag'");
        d.shells = 1;
        d.shell_start = get_int(L, sh, "start", 1, 0, 1, 600);
        d.shell_insert = get_int(L, sh, "insert", 1, 0, 1, 600);
        d.shell_insert_at = get_int(L, sh, "insert_at", 0, d.shell_insert / 2, 0, d.shell_insert - 1);
        d.shell_end = get_int(L, sh, "finish", 1, 0, 1, 600);
        lua_pop(L, 1);
    }
    d.pump = get_int(L, 1, "pump", 0, 0, 0, 600);
    const int th = sub_table(L, 1, "throw");
    if (th) {
        if (d.mag) fail(L, "'throw' is for weapons without 'mag'");
        d.throw_len = get_int(L, th, "len", 1, 0, 2, 600);
        d.throw_at = get_int(L, th, "at", 1, 0, 0, d.throw_len - 1);
        lua_pop(L, 1);
    }
    if (d.mag) {
        d.reload = get_int(L, 1, "reload", d.shells ? 0 : 1, 1, 1, 1200);
        d.reload_at = get_int(L, 1, "reload_at", 0, d.reload / 2, 0, d.reload - 1);
        d.reload_empty = get_int(L, 1, "reload_empty", 0, d.reload, 1, 1200);
        d.reload_empty_at = get_int(L, 1, "reload_empty_at", 0, d.reload_empty / 2, 0, d.reload_empty - 1);
    }
    if (lua_getfield(L, 1, "muzzle") == LUA_TTABLE) {               /* M15.4: { x, y } — дуло на экране */
        lua_geti(L, -1, 1); lua_geti(L, -2, 2);
        if (!lua_isinteger(L, -2) || !lua_isinteger(L, -1)) fail(L, "'muzzle' = {x, y} (virtual 320x200)");
        d.muzzle_x = (int32_t)lua_tointeger(L, -2);
        d.muzzle_y = (int32_t)lua_tointeger(L, -1);
        if (d.muzzle_x < 0 || d.muzzle_x > 320 || d.muzzle_y < 0 || d.muzzle_y > 200) fail(L, "'muzzle' lies outside 320x200");
        lua_pop(L, 2);
    }
    lua_pop(L, 1);
    const int an = sub_table(L, 1, "anim");
    if (an) {
        static const char *const names[BN_WA_COUNT] = { "idle", "idle_empty", "equip", "fire", "fire2", "fire3",
                                                        "fire_last", "reload", "reload_empty", "inspect",
                                                        "reload_start", "reload_insert", "reload_end", "pump",
                                                        "aim_in", "aim", "aim_fire",
                                                        "heavy_wind", "heavy_hold", "heavy", "block_hit" };
        for (int32_t k = 0; k < BN_WA_COUNT; ++k) get_anim(L, an, names[k], &d.anim[k]);
        if (!d.anim[BN_WA_IDLE].n) fail(L, "anim: 'idle' is required");
        lua_pop(L, 1);
    }
    const int so = sub_table(L, 1, "sounds");
    if (so) {
        d.nsnd[BN_WS_RELOAD] = get_wsnd(L, so, "reload", d.snd[BN_WS_RELOAD], d.reload);
        d.nsnd[BN_WS_RELOAD_EMPTY] = get_wsnd(L, so, "reload_empty", d.snd[BN_WS_RELOAD_EMPTY], d.reload_empty);
        d.nsnd[BN_WS_EQUIP] = get_wsnd(L, so, "equip", d.snd[BN_WS_EQUIP], d.equip);
        d.nsnd[BN_WS_FIRE] = get_wsnd(L, so, "fire", d.snd[BN_WS_FIRE], 255);          /* тики после выстрела (до 255) */
        d.nsnd[BN_WS_SHELL_START] = get_wsnd(L, so, "reload_start", d.snd[BN_WS_SHELL_START], d.shell_start);
        d.nsnd[BN_WS_SHELL_INSERT] = get_wsnd(L, so, "reload_insert", d.snd[BN_WS_SHELL_INSERT], d.shell_insert);
        d.nsnd[BN_WS_SHELL_END] = get_wsnd(L, so, "reload_end", d.snd[BN_WS_SHELL_END], d.shell_end);
        d.nsnd[BN_WS_PUMP] = get_wsnd(L, so, "pump", d.snd[BN_WS_PUMP], d.pump);
        d.snd_dry = (uint16_t)get_int(L, so, "dry", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
        lua_pop(L, 1);
    }
    d.body = d.throw_len || d.hide_empty ? BN_BODY_NONE : BN_BODY_RIFLE;     /* M15.7: как держит тело */
    const int bt = lua_getfield(L, 1, "body");
    if (bt == LUA_TSTRING) {
        static const char *const fams[BN_BODY_FAMILIES] = { "rifle", "pistol", "none" };
        const char *b = lua_tostring(L, -1);
        d.body = -1;
        for (int32_t k = 0; k < BN_BODY_FAMILIES; ++k) if (strcmp(b, fams[k]) == 0) d.body = k;
        if (d.body < 0) fail(L, "'body' must be \"rifle\", \"pistol\" or \"none\"");
    } else if (bt != LUA_TNIL) {
        fail(L, "'body' must be a string");
    }
    lua_pop(L, 1);
    const int am = sub_table(L, 1, "aim");                 /* DEVLOG #060: прицеливание */
    if (am) {
        d.aim_time = get_int(L, am, "time", 0, 10, 1, 120);
        d.aim_zoom = get_int(L, am, "zoom", 0, 130, 100, 800);
        d.aim_move = get_int(L, am, "move", 0, 60, 10, 100);
        d.aim_scope = get_bool(L, am, "scope");
        lua_pop(L, 1);
    }
    const int me = sub_table(L, 1, "melee");               /* DEVLOG #061: холодное оружие */
    if (me) {
        if (d.mag || d.throw_len) fail(L, "'melee' is for weapons without 'mag' and 'throw'");
        d.melee = 1;
        const int li = sub_table(L, me, "light");
        if (!li) fail(L, "melee: 'light' = { blow, ... } is required");
        const lua_Integer n = luaL_len(L, li);
        if (n < 1 || n > BN_BLOWS_MAX) fail(L, "melee: 'light' lists 1..%d blows", BN_BLOWS_MAX);
        for (lua_Integer i = 1; i <= n; ++i) {
            if (lua_geti(L, li, i) != LUA_TTABLE) fail(L, "melee: 'light' entries are tables");
            get_blow(L, lua_gettop(L), "light", &d.blow[i - 1]);
            lua_pop(L, 1);
        }
        d.nblows = (int32_t)n;
        lua_pop(L, 1);
        const int he = sub_table(L, me, "heavy");
        if (he) {
            get_blow(L, he, "heavy", &d.heavy);
            lua_pop(L, 1);
        }
        d.hold = get_int(L, me, "hold", 0, 12, 1, 600);
        d.wind = get_int(L, me, "wind", 0, 18, 1, 600);
        d.block = get_int(L, me, "block", 0, 100, 0, 100);
        d.snd_swing = (uint16_t)get_int(L, me, "swing", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
        d.snd_heavy = (uint16_t)get_int(L, me, "heavy_swing", 0, d.snd_swing, 0, BN_SND_COUNT - 1);
        d.snd_hit = (uint16_t)get_int(L, me, "hit_sound", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
        d.snd_block = (uint16_t)get_int(L, me, "block_sound", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
        lua_pop(L, 1);
    }
    d.hook_fire = get_hook(L, 1, "fire", !d.melee);
    lua_pushvalue(L, 1);
    bn_vm_ref(sc->vm);
    sc->weapons[sc->nweapons] = d;
    lua_pushinteger(L, sc->nweapons++);
    return 1;
}

/* bn.melee{ kick = {...}, shove = {...} }: { len, hit = {от, до}, range, cone (градусы), damage, push, cooldown?,
 * swing?, hit_sound?, anim? } — пинок (F) и толчок руками (огонь без патронов) */
static void get_melee(lua_State *L, int t, const char *k, bn_melee_def *m)
{
    const int mt = sub_table(L, t, k);
    if (!mt) fail(L, "bn.melee: '%s' is required", k);
    m->len = get_int(L, mt, "len", 1, 0, 2, 600);
    get_window(L, mt, k, m->len, &m->hit_from, &m->hit_to);
    m->range = get_int(L, mt, "range", 1, 0, 16, 8192);
    m->cone = (int32_t)((int64_t)get_int(L, mt, "cone", 0, 30, 1, 89) * 11930465);
    m->damage = get_int(L, mt, "damage", 1, 0, 0, 100000);
    m->push = get_int(L, mt, "push", 0, 0, 0, 100000);
    m->cooldown = get_int(L, mt, "cooldown", 0, 0, 0, 600);
    m->snd_swing = (uint16_t)get_int(L, mt, "swing", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
    m->snd_hit = (uint16_t)get_int(L, mt, "hit_sound", 0, BN_SND_NONE, 0, BN_SND_COUNT - 1);
    get_anim(L, mt, "anim", &m->anim);
    lua_pop(L, 1);
}

static int r_melee(lua_State *L)
{
    bn_scripts *sc = sc_of(L);
    check_loading(L, "bn.melee");
    if (sc->has_melee) return fail(L, "bn.melee is already defined");
    get_melee(L, 1, "kick", &sc->melee[BN_MELEE_KICK]);
    get_melee(L, 1, "shove", &sc->melee[BN_MELEE_SHOVE]);
    sc->has_melee = 1;
    lua_pushvalue(L, 1);
    bn_vm_ref(sc->vm);
    return 0;
}

/* M15.7: bn.body{ pic, family, rep?, stand?, move?, move_frames?, crouch?, fire?, air?, kick, die, die_count? } —
 * кадры тела игрока (bn_body_def) */
static int r_body(lua_State *L)
{
    bn_scripts *sc = sc_of(L);
    check_loading(L, "bn.body");
    if (sc->has_body) return fail(L, "bn.body is already defined");
    bn_body_def b;
    memset(&b, 0, sizeof b);
    b.pic = get_int(L, 1, "pic", 1, 0, 0, 32767);
    b.family = get_int(L, 1, "family", 1, 0, 5, 1000);
    b.repeat = get_int(L, 1, "rep", 0, 28, 1, 255);
    b.stand = get_int(L, 1, "stand", 0, 0, 0, b.family - 5);
    b.move = get_int(L, 1, "move", 0, 5, 0, b.family - 5);
    b.move_frames = get_int(L, 1, "move_frames", 0, 6, 1, 32);
    b.crouch = get_int(L, 1, "crouch", 0, b.stand, 0, b.family - 5);
    b.fire = get_int(L, 1, "fire", 0, b.stand, 0, b.family - 5);
    b.air = get_int(L, 1, "air", 0, b.stand, 0, b.family - 5);
    if (b.move + 5 * b.move_frames > b.family) fail(L, "bn.body: 'move' frames run past 'family'");
    b.kick = get_int(L, 1, "kick", 1, 0, 0, 4000);
    b.die = get_int(L, 1, "die", 1, 0, 0, 4000);
    b.die_count = get_int(L, 1, "die_count", 0, 1, 1, 64);
    if (b.pic + BN_BODY_FAMILIES * b.family > 32768 || b.pic + b.kick + 5 > 32768 || b.pic + b.die + b.die_count > 32768)
        fail(L, "bn.body: tiles out of range");
    sc->body = b;
    sc->has_body = 1;
    lua_pushvalue(L, 1);
    bn_vm_ref(sc->vm);
    return 0;
}

/* bn.item{ pic, pickup } → номер */
static int r_item(lua_State *L)
{
    bn_scripts *sc = sc_of(L);
    check_loading(L, "bn.item");
    if (sc->nitems >= BN_MAX_ITEM_DEFS) return fail(L, "bn.item: too many items (max %d)", BN_MAX_ITEM_DEFS);
    bn_item_def d;
    memset(&d, 0, sizeof d);
    d.pic = get_int(L, 1, "pic", 1, 0, 0, 32767);
    check_pic_free(L, sc, d.pic);
    d.hook_pickup = get_hook(L, 1, "pickup", 1);
    lua_pushvalue(L, 1);
    bn_vm_ref(sc->vm);
    sc->items[sc->nitems] = d;
    lua_pushinteger(L, sc->nitems++);
    return 1;
}

/* ---- вызов хуков ---- */

static void report(bn_scripts *sc, const char *who, const char *hook, const char *msg)
{
    sc->errors++;
    snprintf(sc->err, sizeof sc->err, "%s.%s: %s", who, hook, msg);
    if (sc->errors <= LOG_ERRORS) bn_vm_log(sc->vm, sc->err);
    if (sc->errors == LOG_ERRORS) bn_vm_log(sc->vm, "(further script errors are counted but not shown)");
}

typedef struct { bn_scripts *sc; bn_sim_state *prev; const char *who, *hook; } hook_call;

/* Функция хука — на стек; 0 — хука нет (или слишком глубоко). */
static int hook_begin(hook_call *c, bn_sim_state *s, int ref, const char *who, const char *hook)
{
    bn_scripts *sc = s->scripts;
    if (!sc || !ref) return 0;
    c->sc = sc;
    c->who = who;
    c->hook = hook;
    if (sc->depth >= MAX_DEPTH) { report(sc, who, hook, "hooks are nested too deep"); return 0; }
    lua_State *L = bn_vm_lua(sc->vm);
    if (!lua_checkstack(L, 8)) { report(sc, who, hook, "Lua stack overflow"); return 0; }
    c->prev = sc->cur;
    sc->cur = s;
    sc->depth++;
    bn_vm_push_ref(sc->vm, ref);
    return 1;
}

static int hook_end(hook_call *c, int nargs, int nresults)
{
    bn_scripts *sc = c->sc;
    const int rc = bn_vm_call(sc->vm, nargs, nresults);
    sc->depth--;
    sc->cur = c->prev;
    if (rc != 0) report(sc, c->who, c->hook, bn_vm_error(sc->vm));
    return rc;
}

static const bn_enemy_def *enemy_of(const bn_sim_state *s, int32_t ai)
{
    const bn_actor *a = &s->game.actors[ai];
    return bn_act_is_enemy(a->kind) ? bn_scripts_enemy(s->scripts, a->kind - BN_ACT_ENEMY0) : NULL;
}

static void enemy_hook(bn_sim_state *s, int32_t ai, int which, const char *name, int32_t damage)
{
    const bn_enemy_def *d = enemy_of(s, ai);
    if (!d) return;
    const int ref = which == 0 ? d->hook_think : which == 1 ? d->hook_wake : which == 2 ? d->hook_pain : d->hook_die;
    hook_call c;
    if (!hook_begin(&c, s, ref, d->name, name)) return;
    lua_State *L = bn_vm_lua(c.sc->vm);
    const int32_t prev_actor = c.sc->cur_actor;
    c.sc->cur_actor = ai;
    push_actor(L, ai, s->game.actors[ai].sprite);
    if (which == 2) lua_pushinteger(L, damage);
    hook_end(&c, which == 2 ? 2 : 1, 0);
    c.sc->cur_actor = prev_actor;
}

void bn_sc_think(bn_sim_state *s, int32_t ai) { enemy_hook(s, ai, 0, "think", 0); }
void bn_sc_wake(bn_sim_state *s, int32_t ai) { enemy_hook(s, ai, 1, "wake", 0); }
void bn_sc_pain(bn_sim_state *s, int32_t ai, int32_t damage) { enemy_hook(s, ai, 2, "pain", damage); }
void bn_sc_die(bn_sim_state *s, int32_t ai) { enemy_hook(s, ai, 3, "die", 0); }

void bn_sc_release(bn_sim_state *s, int32_t ai, int shoved)
{
    const bn_enemy_def *d = enemy_of(s, ai);
    hook_call c;
    if (!d || !hook_begin(&c, s, d->hook_release, d->name, "release")) return;
    lua_State *L = bn_vm_lua(c.sc->vm);
    const int32_t prev_actor = c.sc->cur_actor;
    c.sc->cur_actor = ai;
    push_actor(L, ai, s->game.actors[ai].sprite);
    lua_pushboolean(L, shoved);
    hook_end(&c, 2, 0);
    c.sc->cur_actor = prev_actor;
}

void bn_sc_fire(bn_sim_state *s, int32_t p, bn_angle ang, int32_t slope)
{
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, s->game.pl[p].weapon);
    hook_call c;
    if (!d || !hook_begin(&c, s, d->hook_fire, d->name, "fire")) return;
    lua_State *L = bn_vm_lua(c.sc->vm);
    push_player(L, p);
    lua_pushinteger(L, ang);
    lua_pushinteger(L, slope);
    hook_end(&c, 3, 0);
}

int bn_sc_pickup(bn_sim_state *s, int32_t p, int32_t item, uint16_t *msg, uint16_t *snd)
{
    const bn_scripts *sc = s->scripts;
    if (!sc || item < 0 || item >= sc->nitems) return 0;
    hook_call c;
    if (!hook_begin(&c, s, sc->items[item].hook_pickup, "item", "pickup")) return 0;
    lua_State *L = bn_vm_lua(c.sc->vm);
    push_player(L, p);
    if (hook_end(&c, 1, 3) != 0) return 0;
    const int picked = lua_toboolean(L, -3);
    if (lua_isinteger(L, -2)) { const lua_Integer m = lua_tointeger(L, -2); if (m > 0 && m < BN_MSG_COUNT) *msg = (uint16_t)m; }
    if (lua_isinteger(L, -1)) { const lua_Integer n = lua_tointeger(L, -1); if (n > 0 && n < BN_SND_COUNT) *snd = (uint16_t)n; }
    lua_pop(L, 3);
    return picked;
}

/* ---- загрузка ---- */

static void push_named(lua_State *L, const char *field, const named *t)
{
    lua_getglobal(L, "bn");
    lua_newtable(L);
    for (; t->name; ++t) {
        lua_pushinteger(L, t->v);
        lua_setfield(L, -2, t->name);
    }
    lua_setfield(L, -2, field);
    lua_pop(L, 1);
}

static void view_metatable(lua_State *L, const char *name, lua_CFunction get, lua_CFunction set)
{
    luaL_newmetatable(L, name);
    lua_pushcfunction(L, get);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, set);
    lua_setfield(L, -2, "__newindex");
    lua_pushstring(L, name);                 /* getmetatable(вид) не отдаёт настоящую метатаблицу */
    lua_setfield(L, -2, "__metatable");
    lua_pop(L, 1);
}

static void open_api(bn_scripts *sc)
{
    bn_vm *vm = sc->vm;
    lua_State *L = bn_vm_lua(vm);
    bn_vm_set_user(vm, sc);
    static const struct { const char *name; bn_vm_cfunc fn; } fns[] = {
        { "actor", r_actor }, { "weapon", r_weapon }, { "item", r_item }, { "melee", r_melee }, { "body", r_body },
        { "grab", s_grab }, { "grabbing", s_grabbing }, { "aiming", s_aiming },
        { "tick", s_tick }, { "rand", s_rand }, { "target", s_target }, { "sees", s_sees }, { "player", s_player },
        { "eye", s_eye }, { "move", s_move }, { "fall", s_fall }, { "hover", s_hover },
        { "sound", s_sound }, { "shoot", s_shoot }, { "projectile", s_projectile }, { "drop", s_drop },
        { "ammo", s_ammo }, { "set_ammo", s_set_ammo }, { "max_ammo", s_max_ammo },
    };
    for (size_t i = 0; i < sizeof fns / sizeof fns[0]; ++i) bn_vm_register(vm, fns[i].name, fns[i].fn);
    push_named(L, "pic", k_pics);
    push_named(L, "snd", k_snds);
    push_named(L, "msg", k_msgs);
    push_named(L, "state", k_states);
    push_named(L, "proj", k_projs);
    push_named(L, "key", k_keys);
    view_metatable(L, k_actor_mt, actor_index, actor_newindex);
    view_metatable(L, k_player_mt, player_index, player_newindex);
}

bn_scripts *bn_scripts_load(const bn_script_src *src, int32_t n, char *err, size_t errlen)
{
    if (err && errlen) err[0] = '\0';
    bn_scripts *sc = (bn_scripts *)calloc(1, sizeof *sc);
    if (!sc || !(sc->vm = bn_vm_create())) {
        if (err && errlen) snprintf(err, errlen, "out of memory");
        free(sc);
        return NULL;
    }
    sc->cur_actor = -1;
    open_api(sc);
    uint64_t h = BN_HASH_INIT;
    for (int32_t i = 0; i < n; ++i) {
        h = bn_hash_bytes(h, src[i].name, strlen(src[i].name));
        h = bn_hash_bytes(h, src[i].src, src[i].len);
        if (bn_vm_load(sc->vm, src[i].name, src[i].src, src[i].len) != 0) {
            if (err && errlen) snprintf(err, errlen, "%s", bn_vm_error(sc->vm));
            bn_scripts_free(sc);
            return NULL;
        }
    }
    bn_vm_freeze(sc->vm);
    sc->hash = h;
    return sc;
}

void bn_scripts_free(bn_scripts *sc)
{
    if (!sc) return;
    bn_vm_destroy(sc->vm);
    free(sc);
}

/* сценарии game/scripts (*.lua), вшитые при сборке (cmake/BnEmbedScripts.cmake) */
extern const bn_script_src bn_game_scripts[];
extern const int32_t bn_game_script_count;

static bn_scripts *g_builtin, *g_active;

bn_scripts *bn_scripts_builtin(void)
{
    if (!g_builtin) {
        char err[384];
        g_builtin = bn_scripts_load(bn_game_scripts, bn_game_script_count, err, sizeof err);
        if (!g_builtin) {
            printf("[lua] built-in scripts failed to load: %s\n", err);
            g_builtin = bn_scripts_load(NULL, 0, err, sizeof err);   /* пустой набор: игра без врагов и оружия */
            if (!g_builtin) abort();
        }
    }
    return g_builtin;
}

const bn_script_src *bn_scripts_builtin_sources(int32_t *n)
{
    *n = bn_game_script_count;
    return bn_game_scripts;
}

bn_scripts *bn_scripts_active(void) { return g_active ? g_active : bn_scripts_builtin(); }
void bn_scripts_set_active(bn_scripts *sc) { g_active = sc; }

int32_t bn_scripts_enemy_count(const bn_scripts *sc) { return sc ? sc->nenemies : 0; }
const bn_enemy_def *bn_scripts_enemy(const bn_scripts *sc, int32_t i)
{
    return sc && i >= 0 && i < sc->nenemies ? &sc->enemies[i] : NULL;
}
int32_t bn_scripts_enemy_by_pic(const bn_scripts *sc, int32_t pic)
{
    for (int32_t i = 0; sc && i < sc->nenemies; ++i) if (sc->enemies[i].pic == pic) return i;
    return -1;
}
int32_t bn_scripts_weapon_count(const bn_scripts *sc) { return sc ? sc->nweapons : 0; }
const bn_weapon_def *bn_scripts_weapon(const bn_scripts *sc, int32_t slot)
{
    return sc && slot >= 0 && slot < sc->nweapons ? &sc->weapons[slot] : NULL;
}
const bn_melee_def *bn_scripts_melee(const bn_scripts *sc, int32_t kind)
{
    return sc && sc->has_melee && kind >= 0 && kind < BN_MELEE_COUNT ? &sc->melee[kind] : NULL;
}
int32_t bn_scripts_item_by_pic(const bn_scripts *sc, int32_t pic)
{
    for (int32_t i = 0; sc && i < sc->nitems; ++i) if (sc->items[i].pic == pic) return i;
    return -1;
}
const bn_body_def *bn_scripts_body(const bn_scripts *sc) { return sc && sc->has_body ? &sc->body : NULL; }
uint64_t bn_scripts_hash(const bn_scripts *sc) { return sc ? sc->hash : 0; }
int bn_scripts_check(bn_scripts *sc) { return sc ? bn_vm_check(sc->vm) : 0; }
uint32_t bn_scripts_errors(const bn_scripts *sc) { return sc ? sc->errors : 0; }
const char *bn_scripts_last_error(const bn_scripts *sc) { return sc ? sc->err : ""; }
void bn_scripts_set_log(bn_scripts *sc, void (*fn)(void *ud, const char *msg), void *ud) { if (sc) bn_vm_set_log(sc->vm, fn, ud); }
