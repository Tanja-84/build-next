/*
 * test_game.c — бой M5: предметы, три оружия, сон и пробуждение врагов, атаки, смерть и
 * перезапуск, взрывы (бочки, фонарь SE 3, подрыв SE 13), детерминизм боя, враги не уходят в
 * стены и за пределы карты.
 *
 * Арена: зал A 4096 × 4096 с колонной-островом, за южной стеной — комната B (проём 256).
 */
#include "bn_test.h"
#include <stdio.h>
#include <string.h>
#include "core/bn_fixed.h"
#include "core/bn_hash.h"
#include "sim/bn_sim.h"
#include "sim/bn_sounds.h"
#include "world/bn_clip.h"
#include "world/bn_geom.h"
#include "world/bn_map_builder.h"
#include "world/bn_map_validate.h"
#include "world/bn_pics.h"
#include "world/bn_testmaps.h"

#define Z16(u) ((u) * 16)
/* Эталон: 2 минуты боя бота на арене. Одинаков на native (gcc, clang) и wasm — ловит
 * платформенные расхождения (например, порядок вычисления аргументов с ГПСЧ). */
#define BN_BATTLE_FNV UINT64_C(0x9fcd7adb234a1a2e)

static bn_world *g_map, *g_w;
static bn_sim_state g_sim;
static int32_t g_snd[BN_SND_COUNT], g_msg[BN_MSG_COUNT];

static bn_player *pl(void) { return &g_sim.players[0]; }
static bn_pgame *pg(void) { return &g_sim.game.pl[0]; }
static int64_t px(void) { return pl()->x_q8 >> 8; }
static int64_t py(void) { return pl()->y_q8 >> 8; }

static int add_spr(bn_world *w, int32_t pic, bn_coord x, bn_coord y, uint16_t cstat, int32_t ang_build)
{
    const int32_t s = bn_updatesector(w, x, y, -1);
    if (s < 0) return -1;
    const int32_t i = bn_sprite_insert(w, s, 0);
    if (i < 0) return -1;
    bn_sprite *sp = &w->sprites[i];
    sp->x = x; sp->y = y; sp->z = w->sectors[s].floor.z;
    sp->picnum = pic;
    sp->cstat = cstat;
    sp->xrepeat = sp->yrepeat = 32;
    sp->clipdist = 16;
    sp->ang = bn_angle_from_build(ang_build);
    return i;
}

static int build_arena(bn_world *w)
{
    bn_world_clear(w);
    static const bn_point a[] = { {0,0},{4096,0},{4096,4096},{2176,4096},{1920,4096},{0,4096} };
    static const bn_point b[] = { {1920,4096},{2176,4096},{2176,4352},{3200,4352},{3200,5376},{0,5376},{0,4352},{1920,4352} };
    if (bn_mb_begin_sector(w, -16384, 0) < 0 || bn_mb_add_loop(w, a, 6) || bn_mb_add_rect(w, 1800, 1800, 2296, 2296)) return -1;
    if (bn_mb_begin_sector(w, -16384, 0) < 0 || bn_mb_add_loop(w, b, 8)) return -1;
    int32_t amb = 0;
    bn_mb_link_portals(w, &amb);
    if (amb || bn_world_rebuild_derived(w)) return -1;
    w->start.x = 512; w->start.y = 512; w->start.sector = 0; w->start.ang = 0;
    return 0;
}

static void reset_map(void) { BN_CHECK(bn_world_copy(g_w, g_map) == 0); }

static int16_t g_horiz;   /* DEVLOG #066: наклон взгляда во входе — без автоприцела по высоте цель надо выцелить */
static void start(bn_coord x, bn_coord y, int32_t ang_build)
{
    g_horiz = 0;
    bn_sim_init(&g_sim, 11, 1);
    bn_sim_attach_world(&g_sim, g_w, NULL);
    bn_player_spawn(pl(), g_w, &g_sim.tuning, x, y, -1, bn_angle_from_build(ang_build));
    memset(g_snd, 0, sizeof g_snd);
    memset(g_msg, 0, sizeof g_msg);
}

static void tick(int16_t fvel, uint32_t buttons)
{
    bn_input in[BN_MAX_PLAYERS];
    memset(in, 0, sizeof in);
    in[0].fvel = fvel;
    in[0].ang = (uint16_t)(pl()->ang >> 16);
    in[0].horiz = g_horiz;
    in[0].buttons = buttons;
    bn_sim_tick(&g_sim, in);
    for (int32_t i = 0; i < g_sim.game.nevents; ++i) {
        const bn_event *e = &g_sim.game.events[i];
        if (e->type == BN_EV_SOUND && e->id < BN_SND_COUNT) g_snd[e->id]++;
        if (e->type == BN_EV_MESSAGE && e->id < BN_MSG_COUNT) g_msg[e->id]++;
    }
}
static void idle(int32_t n) { for (int32_t i = 0; i < n; ++i) tick(0, 0); }
static void face_point(int32_t x, int32_t y) { pl()->ang = bn_atan2((int64_t)y - py(), (int64_t)x - px()); }
/* DEVLOG #066: навести и угол, и наклон взгляда на точку (выстрел идёт от глаз + 8·16 по линии взгляда) */
static void aim_point(int32_t x, int32_t y, int32_t z)
{
    face_point(x, y);
    const int64_t dx = (int64_t)x - px(), dy = (int64_t)y - py();
    const int64_t d = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
    const int64_t ez = bn_player_eye_z(pl()) + 128;
    int64_t h = d > 0 ? (ez - z) * 20 / d : 0;
    if (h > 400) h = 400;
    if (h < -400) h = -400;
    g_horiz = (int16_t)h;
}
/* в середину роста спрайта */
static void aim_sprite(int32_t i)
{
    const bn_sprite *sp = &g_w->sprites[i];
    const int32_t h = (int32_t)sp->yrepeat * 256;
    const int32_t mid = (sp->cstat & BN_SPR_CENTER) ? sp->z : sp->z - h / 2;
    aim_point(sp->x, sp->y, mid);
}
static void shoot(int32_t n) { for (int32_t i = 0; i < n; ++i) tick(0, BN_BTN_FIRE); tick(0, 0); }

static const bn_actor *actor_of(int32_t sprite)
{
    const int32_t a = g_sim.game.actor_of[sprite];
    return a >= 0 ? &g_sim.game.actors[a] : NULL;
}

/* Все враги в своих секторах и не в глухих стенах. */
static int enemies_ok(void)
{
    const bn_game *g = &g_sim.game;
    for (int32_t i = 0; i < g->nactors_hi; ++i) {
        const bn_actor *a = &g->actors[i];
        if (!bn_game_is_enemy(a) || a->state == 4) continue;
        const bn_sprite *sp = &g_w->sprites[a->sprite];
        if (!bn_inside(g_w, sp->x, sp->y, sp->sectnum)) { printf("enemy %d outside sector\n", (int)a->sprite); return 0; }
        const bn_sector *s = &g_w->sectors[sp->sectnum];
        const int64_t lim = bn_shl64(sp->clipdist * 4 - 2, 8);
        for (int32_t k = s->wallptr; k < s->wallptr + s->wallnum; ++k)
            if (g_w->walls[k].nextsector < 0 && bn_clip_dist2_to_wall(g_w, k, a->x_q8, a->y_q8) < lim * lim) {
                printf("enemy %d in wall at %d,%d\n", (int)a->sprite, (int)sp->x, (int)sp->y);
                return 0;
            }
    }
    return 1;
}

static void test_items(void)
{
    reset_map();
    add_spr(g_w, BN_PIC_HEALTH, 1000, 512, 0, 0);
    add_spr(g_w, BN_PIC_ARMOR, 1300, 512, 0, 0);
    add_spr(g_w, BN_PIC_WEAPON_LAUNCHER, 1600, 512, 0, 0);
    add_spr(g_w, BN_PIC_KEY_RED, 1900, 512, 0, 0);
    add_spr(g_w, BN_PIC_AMMO_PISTOL, 2200, 512, 0, 0);
    start(512, 512, 0);
    BN_CHECK_EQ_I64(pg()->health, 100);
    for (int i = 0; i < 160; ++i) tick(BN_INPUT_MAX, 0);
    printf("items: x=%lld health %d armor %d weapons %u ammo %d/%d keys %u\n", (long long)px(), (int)pg()->health,
           (int)pg()->armor, pg()->weapons, (int)pg()->ammo[0], (int)pg()->ammo[1], pg()->keys);
    BN_CHECK_EQ_I64(g_w->head_stat[BN_STAT_ITEM] >= 0, 1);     /* аптечку не взял: здоровье полное */
    BN_CHECK_EQ_I64(pg()->armor, 50);
    BN_CHECK(pg()->weapons & (1u << BN_WPN_LAUNCHER));
    BN_CHECK_EQ_I64(pg()->weapon, BN_WPN_LAUNCHER);             /* новое оружие — в руки */
    BN_CHECK_EQ_I64(pg()->ammo[BN_WPN_LAUNCHER], 6);
    BN_CHECK(pg()->keys & BN_KEY_RED);
    BN_CHECK_EQ_I64(pg()->ammo[BN_WPN_PISTOL], 68);
    BN_CHECK(g_msg[BN_MSG_KEY_RED] == 1 && g_snd[BN_SND_PICKUP_WEAPON] == 1);
    /* ранен — аптечка берётся */
    pg()->health = 60;
    for (int i = 0; i < 160; ++i) { pl()->ang = bn_angle_from_build(1024); tick(BN_INPUT_MAX, 0); }
    BN_CHECK_EQ_I64(pg()->health, 85);
}

static void test_pistol_and_wake(void)
{
    reset_map();
    const int32_t t = add_spr(g_w, BN_PIC_TROOPER_WALK_A, 2048, 1024, 0, 1024);     /* видит игрока */
    const int32_t hidden = add_spr(g_w, BN_PIC_TROOPER_WALK_A, 600, 4900, 0, 0);    /* за стеной, в B */
    start(512, 1024, 0);
    BN_CHECK_EQ_I64(g_sim.game.kills_total, 2);
    BN_CHECK_EQ_I64(g_w->sprites[t].statnum, BN_STAT_SLEEP);
    idle(16);
    BN_CHECK_EQ_I64(g_w->sprites[t].statnum, BN_STAT_ACTOR);     /* увидел — проснулся */
    BN_CHECK(g_snd[BN_SND_TROOPER_ALERT] >= 1);
    BN_CHECK_EQ_I64(g_w->sprites[hidden].statnum, BN_STAT_SLEEP);
    /* выстрелы: автоприцел по высоте, враг гибнет, труп, счётчик */
    int shots = 0;
    while (actor_of(t) && actor_of(t)->state != 4 && shots < 20) { face_point(g_w->sprites[t].x, g_w->sprites[t].y); shoot(18); shots++; }
    printf("pistol: trooper died after %d shots, player health %d, flesh hits %d\n", shots, (int)pg()->health,
           (int)g_snd[BN_SND_IMPACT_FLESH]);
    BN_CHECK(shots >= 2 && shots <= 6);
    BN_CHECK(g_snd[BN_SND_IMPACT_FLESH] >= 2);                    /* DEVLOG #050: попадание по телу — свой звук */
    idle(40);
    BN_CHECK(actor_of(t) && actor_of(t)->kind == 12);           /* труп */
    BN_CHECK_EQ_I64(g_w->sprites[t].cstat & (BN_SPR_BLOCK | BN_SPR_HITSCAN), 0);
    BN_CHECK_EQ_I64(pg()->kills, 1);
    /* шум выстрела будит врага за стеной (ближе 3072) */
    start(900, 3900, 512);
    BN_CHECK_EQ_I64(g_w->sprites[hidden].statnum, BN_STAT_SLEEP);
    idle(30);
    BN_CHECK_EQ_I64(g_w->sprites[hidden].statnum, BN_STAT_SLEEP);   /* не видит */
    shoot(2);
    BN_CHECK_EQ_I64(g_w->sprites[hidden].statnum, BN_STAT_ACTOR);
}

static void test_enemy_attacks(void)
{
    reset_map();
    add_spr(g_w, BN_PIC_TROOPER_WALK_A, 3000, 1024, 0, 1024);
    add_spr(g_w, BN_PIC_DRONE, 3000, 400, 0, 1024);
    start(512, 1024, 0);
    int32_t min_hp = 100, plasma = 0, worst_wall = 1;
    for (int i = 0; i < 600; ++i) {
        idle(1);
        if (pg()->health < min_hp) min_hp = pg()->health;
        plasma += g_snd[BN_SND_DRONE_SHOT];
        g_snd[BN_SND_DRONE_SHOT] = 0;
        if (!enemies_ok()) worst_wall = 0;
    }
    int32_t impacts = 0;
    for (int32_t k = BN_SND_IMPACT; k <= BN_SND_IMPACT_GLASS; ++k) impacts += g_snd[k];
    printf("attacks: player health %d after 10 s, trooper shots %d, drone shots %d; bullet impacts %d (flesh %d), "
           "whiz %d\n", (int)pg()->health, (int)g_snd[BN_SND_TROOPER_SHOT], (int)plasma, (int)impacts,
           (int)g_snd[BN_SND_IMPACT_FLESH], (int)g_snd[BN_SND_WHIZ]);
    BN_CHECK(g_snd[BN_SND_TROOPER_SHOT] >= 3);
    BN_CHECK(impacts >= g_snd[BN_SND_TROOPER_SHOT] - 1);          /* DEVLOG #050: каждая пуля куда-то попала */
    BN_CHECK(g_snd[BN_SND_IMPACT_FLESH] >= 1 && g_snd[BN_SND_IMPACT_FLESH] < g_snd[BN_SND_TROOPER_SHOT] + 1);
    BN_CHECK(g_snd[BN_SND_WHIZ] <= g_snd[BN_SND_TROOPER_SHOT] - g_snd[BN_SND_IMPACT_FLESH]);   /* свист — только мимо */
    BN_CHECK(plasma >= 2);
    BN_CHECK(pg()->health < 100);
    BN_CHECK(worst_wall);
}

static void test_death_restart(void)
{
    reset_map();
    add_spr(g_w, BN_PIC_TROOPER_WALK_A, 1500, 1024, 0, 1024);
    start(512, 1024, 0);
    pg()->health = 6;
    int i = 0;
    while (!pg()->dead && i++ < 1800) idle(1);
    BN_CHECK(pg()->dead);
    BN_CHECK_EQ_I64(g_msg[BN_MSG_DIED], 1);
    const int32_t body = pl()->body;
    BN_CHECK_EQ_I64(g_w->sprites[body].cstat & BN_SPR_HITSCAN, 0);
    tick(0, BN_BTN_USE);
    BN_CHECK_EQ_I64(g_sim.game.restart, 0);                     /* не сразу */
    idle(70);
    tick(0, BN_BTN_USE);
    BN_CHECK_EQ_I64(g_sim.game.restart, 1);
    BN_CHECK(pl()->eye < g_sim.tuning.stand_eye);                 /* камера у пола */
}

static void test_explosives(void)
{
    reset_map();
    const int32_t t = add_spr(g_w, BN_PIC_TROOPER_WALK_A, 2900, 700, 0, 1024);
    const int32_t b1 = add_spr(g_w, BN_PIC_BARREL, 2700, 1100, BN_SPR_HITSCAN, 0);
    const int32_t b2 = add_spr(g_w, BN_PIC_BARREL, 3100, 1100, BN_SPR_HITSCAN, 0);
    start(512, 1100, 0);
    aim_sprite(b1);
    shoot(30);                                                    /* пистолетом в бочку */
    idle(20);
    printf("barrels: b1 %d b2 %d trooper state %d explosions %d\n", (int)g_w->sprites[b1].statnum, (int)g_w->sprites[b2].statnum,
           actor_of(t) ? actor_of(t)->state : -1, (int)g_snd[BN_SND_EXPLOSION]);
    BN_CHECK(g_snd[BN_SND_EXPLOSION] >= 2);                       /* цепочка: вторая бочка тоже */
    BN_CHECK(!actor_of(t) || actor_of(t)->state == 4 || actor_of(t)->kind == 12);
    /* ракета: прямо в стену рядом — ранит и самого стрелка */
    reset_map();
    start(3900, 2048, 0);
    pg()->weapons |= 1u << BN_WPN_LAUNCHER;
    pg()->ammo[BN_WPN_LAUNCHER] = 5;
    tick(0, BN_BTN_WEAPON2);
    idle(15);
    shoot(1);
    idle(10);
    printf("rocket at point blank: health %d\n", (int)pg()->health);
    BN_CHECK(pg()->health < 100 && pg()->health > 0);
    /* граната: летит, отскакивает, взрывается по таймеру */
    reset_map();
    const int32_t t2 = add_spr(g_w, BN_PIC_TROOPER_WALK_A, 1400, 1024, 0, 1024);
    start(512, 1024, 0);
    pg()->weapons |= 1u << BN_WPN_GRENADE;
    pg()->ammo[BN_WPN_GRENADE] = 3;
    tick(0, BN_BTN_WEAPON3);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_EQUIP);                   /* M15.8: достаёт (клип Start пака, 37 тиков) */
    idle(45);
    face_point(1400, 1024);
    shoot(1);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_THROW);                   /* замах: граната ещё в руке */
    BN_CHECK_EQ_I64(pg()->ammo[BN_WPN_GRENADE], 3);
    idle(12);
    BN_CHECK_EQ_I64(pg()->ammo[BN_WPN_GRENADE], 2);               /* ушла на тике throw.at */
    BN_CHECK_EQ_I64(g_snd[BN_SND_THROW], 1);
    int bounces = 0, boom = 0;
    for (int i = 0; i < 150 && !boom; ++i) { idle(1); bounces += g_snd[BN_SND_BOUNCE]; g_snd[BN_SND_BOUNCE] = 0; boom = g_snd[BN_SND_EXPLOSION]; }
    printf("grenade: %d bounces, exploded %d, trooper state %d\n", bounces, boom, actor_of(t2) ? actor_of(t2)->state : -1);
    BN_CHECK(boom == 1);
    BN_CHECK(bounces >= 1);
}

/* DEVLOG #064: фонари и бочки карты порталов и галереи вокселей — цели, как на «срезе»: фонарь бьётся и гасит свет
 * своего места (SE 3), бочка взрывается */
static int32_t sprite_at(int32_t pic, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < BN_MAXSPRITES; ++i)
        if (bn_sprite_is_used(g_w, i) && g_w->sprites[i].picnum == pic && g_w->sprites[i].x == x && g_w->sprites[i].y == y) return i;
    return -1;
}

static void test_map_lamps_and_barrels(void)
{
    /* порталы: фонарь в коридоре B1 петли */
    BN_CHECK(bn_testmap_build(g_w, BN_TESTMAP_PORTALS, 0) == 0);
    int32_t lamp = sprite_at(BN_PIC_LAMP, 0, -3264);
    BN_CHECK(lamp >= 0);
    start(0, -2750, 1536);
    const int32_t b1 = lamp >= 0 ? g_w->sprites[lamp].sectnum : 0;
    const int8_t base = g_w->sectors[b1].floor.shade;
    if (lamp >= 0) aim_sprite(lamp);
    shoot(4);
    idle(5);
    printf("portals lamp: pic %d, shade %d -> %d, glass %d\n", lamp >= 0 ? (int)g_w->sprites[lamp].picnum : -1, (int)base,
           (int)g_w->sectors[b1].floor.shade, (int)g_snd[BN_SND_GLASS]);
    BN_CHECK(lamp >= 0 && g_w->sprites[lamp].picnum == BN_PIC_LAMP_BROKEN);
    BN_CHECK_EQ_I64(g_snd[BN_SND_GLASS], 1);
    BN_CHECK_EQ_I64(g_w->sectors[b1].floor.shade, base + 8);
    /* порталы: бочка в зале H */
    BN_CHECK(bn_testmap_build(g_w, BN_TESTMAP_PORTALS, 0) == 0);
    const int32_t barrel = sprite_at(BN_PIC_BARREL, -4096, 1024);
    BN_CHECK(barrel >= 0);
    start(-4096, 1900, 1536);
    if (barrel >= 0) aim_sprite(barrel);
    shoot(12);
    idle(20);
    printf("portals barrel: explosions %d, sprite %s\n", (int)g_snd[BN_SND_EXPLOSION],
           barrel >= 0 && bn_sprite_is_used(g_w, barrel) && g_w->sprites[barrel].picnum == BN_PIC_BARREL ? "left" : "gone");
    BN_CHECK(g_snd[BN_SND_EXPLOSION] >= 1);
    /* галерея вокселей: фонарь-воксель в зале гасит свет зала */
    BN_CHECK(bn_testmap_build(g_w, BN_TESTMAP_VOXELS, 0) == 0);
    lamp = sprite_at(BN_PIC_LAMP, 700, 2400);
    BN_CHECK(lamp >= 0);
    start(700, 2950, 1536);
    const int32_t hall = lamp >= 0 ? g_w->sprites[lamp].sectnum : 0;
    const int8_t hb = g_w->sectors[hall].floor.shade;
    if (lamp >= 0) aim_sprite(lamp);
    shoot(4);
    idle(5);
    printf("gallery lamp: pic %d, shade %d -> %d\n", lamp >= 0 ? (int)g_w->sprites[lamp].picnum : -1, (int)hb,
           (int)g_w->sectors[hall].floor.shade);
    BN_CHECK(lamp >= 0 && g_w->sprites[lamp].picnum == BN_PIC_LAMP_BROKEN);
    BN_CHECK_EQ_I64(g_w->sectors[hall].floor.shade, hb + 12);
}

static void test_zoo_lamp_and_demolish(void)
{
    bn_world_copy(g_w, g_map);
    BN_CHECK(bn_testmap_build(g_w, BN_TESTMAP_ZOO, 0) == 0);
    const bn_coord xq = BN_ZOO_XC(BN_ZOO_QUAKE), x0 = BN_ZOO_X0(BN_ZOO_QUAKE);
    start(x0 + 400, -1100, 0);
    const int32_t r = bn_updatesector(g_w, xq, -900, -1);
    const int8_t base = g_w->sectors[r].floor.shade;
    const int32_t zl = sprite_at(BN_PIC_LAMP, x0 + 128, -1408);
    if (zl >= 0) aim_sprite(zl); else face_point(x0 + 128, -1408);
    shoot(3);
    g_horiz = 0;
    printf("lamp: shade %d -> %d, glass %d\n", (int)base, (int)g_w->sectors[r].floor.shade, (int)g_snd[BN_SND_GLASS]);
    BN_CHECK_EQ_I64(g_snd[BN_SND_GLASS], 1);
    BN_CHECK_EQ_I64(g_w->sectors[r].floor.shade, base + 18);
    /* ракета в трещину — подрыв без выключателя */
    pg()->weapons |= 1u << BN_WPN_LAUNCHER;
    pg()->ammo[BN_WPN_LAUNCHER] = 2;
    tick(0, BN_BTN_WEAPON2);
    idle(15);
    pl()->x_q8 = bn_shl64(xq, 8);
    pl()->y_q8 = bn_shl64(-1100, 8);
    face_point(xq, -1700);
    shoot(1);
    idle(30);
    const int32_t k = bn_updatesector(g_w, xq, -1664, -1);
    BN_CHECK_EQ_I64(g_w->sectors[k].ceiling.z, -16384);
    BN_CHECK(g_snd[BN_SND_DEMOLISH] == 1);
    bn_world_clear(g_w);
}

/* Бой с ботом-стрелком: 2 минуты, враги и снаряды; повтор даёт тот же хэш. */
static uint64_t battle(int32_t *kills)
{
    reset_map();
    static const int32_t pos[6][2] = { {3500,600},{3500,3500},{600,3500},{2600,4800},{900,4900},{3800,2000} };
    for (int k = 0; k < 6; ++k) add_spr(g_w, k & 1 ? BN_PIC_DRONE : BN_PIC_TROOPER_WALK_A, pos[k][0], pos[k][1], 0, 1024);
    add_spr(g_w, BN_PIC_WEAPON_LAUNCHER, 900, 900, 0, 0);
    add_spr(g_w, BN_PIC_WEAPON_GRENADES, 1200, 600, 0, 0);
    add_spr(g_w, BN_PIC_MEDKIT, 3000, 3000, 0, 0);
    start(512, 512, 0);
    uint64_t fold = BN_HASH_INIT;
    int ok = 1;
    for (int t = 0; t < 7200; ++t) {
        /* бот: к ближайшему бодрствующему врагу, стрелять, если видно; оружие по кругу */
        int32_t best = -1;
        int64_t bd = 0;
        for (int32_t j = g_w->head_stat[BN_STAT_ACTOR]; j >= 0; j = g_w->next_stat[j]) {
            if (!(g_w->sprites[j].cstat & BN_SPR_HITSCAN)) continue;
            const int64_t dx = g_w->sprites[j].x - px(), dy = g_w->sprites[j].y - py();
            if (best < 0 || dx * dx + dy * dy < bd) { best = j; bd = dx * dx + dy * dy; }
        }
        uint32_t b = (t % 600) == 0 ? BN_BTN_WEAPON_NEXT : 0;
        int16_t f = 0;
        if (best >= 0) { face_point(g_w->sprites[best].x, g_w->sprites[best].y); b |= BN_BTN_FIRE; f = bd > 1500 * 1500 ? BN_INPUT_MAX : 0; }
        else { face_point(2048 + (t / 300 % 2) * 1500, 1024 + (t / 600 % 2) * 2000); f = BN_INPUT_MAX / 2; }
        if (pg()->dead) b = 0;
        tick(f, b);
        fold = bn_hash_u64(fold, bn_sim_hash(&g_sim));
        if ((t & 31) == 0 && !enemies_ok()) ok = 0;
    }
    BN_CHECK(ok);
    *kills = pg()->kills;
    printf("battle: kills %d of %d, health %d, dead %d, overflow %u\n", (int)pg()->kills, (int)g_sim.game.kills_total,
           (int)pg()->health, (int)pg()->dead, g_sim.game.overflow);
    BN_CHECK_EQ_I64(g_sim.game.overflow, 0);
    return fold;
}

/* M15.8 (DEVLOG #058): стволы пака — подбор (приходит заряженным, достаёт), дробовик (накачка после выстрела, патроны
 * по одному, накачка после пустого, огонь прерывает заряжание), клавиши 4…9, автоогонь VX-9. */
enum { W_SHOTGUN = 3, W_SMG = 4, W_P19 = 8 };

static int32_t run_action(int32_t max, int32_t *saw_pump)
{
    int32_t n = 0;
    while (pg()->action != BN_HA_NONE && n < max) {
        if (pg()->action == BN_HA_PUMP && saw_pump) *saw_pump = 1;
        tick(0, 0);
        ++n;
    }
    return n;
}

static void test_roofrun_guns(void)
{
    reset_map();
    add_spr(g_w, BN_PIC_ITEM_SHOTGUN, 1000, 512, 0, 0);
    add_spr(g_w, BN_PIC_AMMO_SHELLS, 1400, 512, 0, 0);
    start(512, 512, 0);
    for (int i = 0; i < 120 && !(pg()->weapons & (1u << W_SHOTGUN)); ++i) tick(BN_INPUT_MAX, 0);
    BN_CHECK(pg()->weapons & (1u << W_SHOTGUN));
    BN_CHECK_EQ_I64(pg()->weapon, W_SHOTGUN);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_EQUIP);                    /* достаёт */
    BN_CHECK_EQ_I64(pg()->ammo[W_SHOTGUN], 8);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 7);                       /* пришёл заряженным */
    BN_CHECK_EQ_I64(g_msg[BN_MSG_SHOTGUN], 1);
    for (int i = 0; i < 120; ++i) tick(BN_INPUT_MAX, 0);           /* и патроны */
    BN_CHECK_EQ_I64(pg()->ammo[W_SHOTGUN], 16);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 7);
    run_action(100, NULL);
    idle(30);
    /* выстрел: 9 дробин, накачка на своих тиках */
    memset(g_snd, 0, sizeof g_snd);
    tick(0, BN_BTN_FIRE);
    idle(60);
    BN_CHECK_EQ_I64(g_snd[BN_SND_GUN_SHOTGUN], 1);
    BN_CHECK_EQ_I64(g_snd[BN_SND_PUMP_BACK], 1);
    BN_CHECK_EQ_I64(g_snd[BN_SND_PUMP_FWD], 1);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 6);
    BN_CHECK_EQ_I64(pg()->ammo[W_SHOTGUN], 15);
    /* R: один патрон (магазин был не пуст — без накачки) */
    int32_t pump = 0;
    tick(0, BN_BTN_RELOAD);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_SHELL_START);
    const int32_t t1 = run_action(1000, &pump);
    printf("shotgun: one shell in %d ticks, mag %d/%d\n", (int)t1, (int)pg()->mag[W_SHOTGUN], (int)pg()->ammo[W_SHOTGUN]);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 7);
    BN_CHECK(!pump && t1 >= 43 + 54 + 48 - 2 && t1 <= 43 + 54 + 48 + 2);
    /* пусто: до полного по одному, в конце накачка */
    pg()->mag[W_SHOTGUN] = 0;
    pg()->ammo[W_SHOTGUN] = 10;
    memset(g_snd, 0, sizeof g_snd);
    tick(0, BN_BTN_RELOAD);
    const int32_t t2 = run_action(2000, &pump);
    printf("shotgun: empty -> %d shells in %d ticks, pump %d\n", (int)pg()->mag[W_SHOTGUN], (int)t2, (int)pump);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 7);
    BN_CHECK_EQ_I64(g_snd[BN_SND_SHELL_IN], 7);
    BN_CHECK(pump);
    /* огонь во время заряжания: этот патрон дозаряжается, конец без накачки, выстрел */
    pg()->mag[W_SHOTGUN] = 2;
    pg()->ammo[W_SHOTGUN] = 20;
    pump = 0;
    tick(0, BN_BTN_RELOAD);
    for (int i = 0; i < 400 && pg()->mag[W_SHOTGUN] < 3; ++i) tick(0, 0);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 3);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_SHELL_INSERT);
    const int32_t shots0 = pg()->shots;
    int32_t n = 0;
    while (pg()->shots == shots0 && n < 300) { if (pg()->action == BN_HA_PUMP) pump = 1; tick(0, BN_BTN_FIRE); ++n; }
    tick(0, 0);
    printf("shotgun: fire during reload -> shot after %d ticks, mag %d\n", (int)n, (int)pg()->mag[W_SHOTGUN]);
    BN_CHECK_EQ_I64(pg()->shots, shots0 + 1);
    BN_CHECK_EQ_I64(pg()->mag[W_SHOTGUN], 2);
    BN_CHECK(!pump && n < 54 + 48 + 4);
    /* клавиши 4…9 — слоты 3…8 */
    static const uint32_t keys[6] = { BN_BTN_WEAPON4, BN_BTN_WEAPON5, BN_BTN_WEAPON6, BN_BTN_WEAPON7, BN_BTN_WEAPON8,
                                      BN_BTN_WEAPON9 };
    idle(70);
    pg()->weapons |= 0x1FFu;
    for (int32_t k = 5; k >= 0; --k) {
        tick(0, keys[k]);
        BN_CHECK_EQ_I64(pg()->weapon, 3 + k);
        BN_CHECK_EQ_I64(pg()->action, BN_HA_EQUIP);
        idle(70);
    }
    BN_CHECK_EQ_I64(pg()->weapon, W_SHOTGUN);
    /* VX-9: автоогонь раз в 4 тика, пока держат */
    tick(0, BN_BTN_WEAPON5);
    idle(70);
    pg()->ammo[W_SMG] = 64; pg()->mag[W_SMG] = 32;
    memset(g_snd, 0, sizeof g_snd);
    for (int i = 0; i < 40; ++i) tick(0, BN_BTN_FIRE);
    tick(0, 0);
    printf("smg: %d shots in 40 ticks, mag %d\n", (int)g_snd[BN_SND_GUN_SMG], (int)pg()->mag[W_SMG]);
    BN_CHECK_EQ_I64(g_snd[BN_SND_GUN_SMG], 10);
    BN_CHECK_EQ_I64(pg()->mag[W_SMG], 22);
    (void)W_P19;
}

/* M15.7 (DEVLOG #059): тело игрока — герой пака (bn.body): кадр по состоянию и оружию, размер для столкновений
 * прежний (по росту), для рендера — repeat кадров героя на время кадра (lerp_apply / lerp_restore). */
static void test_hero_body(void)
{
    reset_map();
    start(512, 512, 0);
    tick(0, 0);
    const bn_sprite *b = &g_w->sprites[pl()->body];
    BN_CHECK_EQ_I64(b->picnum, BN_PIC_HERO + 50);                 /* пистолет — семейство pistol, стоит */
    BN_CHECK_EQ_I64(b->xrepeat, g_sim.tuning.radius / 8);           /* попадания и столкновения — как раньше */
    BN_CHECK_EQ_I64(b->yrepeat, g_sim.tuning.stand_height / 256);
    bn_game_lerp_apply(&g_sim.game, g_w, 65536);
    BN_CHECK_EQ_I64(b->xrepeat, 28);
    BN_CHECK_EQ_I64(b->yrepeat, 28);
    bn_game_lerp_restore(&g_sim.game, g_w);
    BN_CHECK_EQ_I64(b->xrepeat, g_sim.tuning.radius / 8);
    int moved = 1;
    for (int i = 0; i < 30; ++i) {
        tick(BN_INPUT_MAX, 0);
        if (i > 10 && (b->picnum < BN_PIC_HERO + 55 || b->picnum >= BN_PIC_HERO + 85)) moved = 0;   /* бег, 6 поз */
    }
    BN_CHECK(moved);
    idle(40);
    BN_CHECK_EQ_I64(b->picnum, BN_PIC_HERO + 50);
    tick(0, BN_BTN_FIRE);
    tick(0, 0);
    BN_CHECK_EQ_I64(b->picnum, BN_PIC_HERO + 90);                 /* огонь */
    idle(30);
    tick(0, BN_BTN_KICK);
    tick(0, 0);
    BN_CHECK_EQ_I64(b->picnum, BN_PIC_HERO + 150);                /* пинок */
}

/* DEVLOG #059: захват — зомби держит и кусает; игрок не ходит и не стреляет; шесть толчков (E, огонь) — отбился,
 * зомби отлетает; не отбивался — глубокий укус через 6 с и отпускает; пауза между захватами — 6 с. */
static int32_t wait_grab(int32_t limit)
{
    for (int32_t i = 0; i < limit && !pg()->grab_by; ++i) tick(0, 0);
    return pg()->grab_by;
}

static void test_zombie_grab(void)
{
    reset_map();
    const int32_t z = add_spr(g_w, BN_PIC_ZOMBIE, 720, 512, 0, 0);
    start(512, 512, 0);
    face_point(720, 512);
    BN_CHECK(wait_grab(3600) != 0);
    if (!pg()->grab_by) return;
    const int32_t ai = pg()->grab_by - 1;
    BN_CHECK_EQ_I64(g_sim.game.actors[ai].sprite, z);
    BN_CHECK_EQ_I64(g_sim.game.actors[ai].mode, 3);               /* сценарий: держит */
    const int64_t x0 = pl()->x_q8;
    const int32_t h0 = pg()->health, w = pg()->weapon, mag = pg()->mag[w];
    for (int i = 0; i < 44; ++i) tick(BN_INPUT_MAX, 0);            /* идти не может; первый укус — на 43-м тике */
    BN_CHECK(bn_abs64(pl()->x_q8 - x0) < 256 * 8);
    BN_CHECK_EQ_I64(pg()->health, h0 - 5);
    BN_CHECK(g_snd[BN_SND_ZOMBIE_BITE] >= 1);
    BN_CHECK(pg()->grab_by != 0);
    tick(0, BN_BTN_FIRE);                                          /* огонь — толчок, не выстрел */
    tick(0, 0);
    BN_CHECK_EQ_I64(pg()->mag[w], mag);
    BN_CHECK(pg()->grab_prog > 0);
    for (int i = 0; i < 5; ++i) { tick(0, BN_BTN_USE); tick(0, 0); }
    BN_CHECK_EQ_I64(pg()->grab_by, 0);                             /* отбился */
    BN_CHECK_EQ_I64(g_sim.game.actors[ai].mode, 4);               /* сценарий: «отброшен» */
    const int64_t d0 = (g_sim.game.actors[ai].x_q8 - pl()->x_q8) >> 8;
    idle(12);
    const int64_t d1 = (g_sim.game.actors[ai].x_q8 - pl()->x_q8) >> 8;
    BN_CHECK(d1 > d0 + 200);                                       /* отлетел */
    BN_CHECK((int32_t)(pg()->grab_free - g_sim.game.tick) > 300);  /* снова — не раньше чем через 6 с */

    /* не отбивается: укусы каждые 0,9 с, на 6-й секунде глубокий (×2,5) — и отпускает */
    reset_map();
    add_spr(g_w, BN_PIC_ZOMBIE, 720, 512, 0, 0);
    start(512, 512, 0);
    face_point(720, 512);
    BN_CHECK(wait_grab(3600) != 0);
    const int32_t h1 = pg()->health;
    int32_t held = 0;
    while (pg()->grab_by && held < 400) { tick(0, 0); ++held; }
    BN_CHECK_EQ_I64(held, 360);
    BN_CHECK_EQ_I64(h1 - pg()->health, 6 * 5 + 12);
    BN_CHECK_EQ_I64(pg()->grab_by, 0);
}

/* DEVLOG #060: рост для попадания и голова. Зомби: пуля видит его по росту модели (height 595), голова — верхние
 * 100 единиц; прицел игрока в рост не подменяется автоприцелом. Пистолет: 9…14, в голову ×3. Цель спит —
 * автоприцел её не ищет, выстрел идёт ровно по прицелу. */
static int32_t shot_at(int32_t zx, int32_t aim_up)
{
    reset_map();
    const int32_t z = add_spr(g_w, BN_PIC_ZOMBIE, (bn_coord)zx, 512, 0, 0);
    start(512, 512, 0);
    face_point(zx, 512);
    const bn_actor *a = actor_of(z);
    if (!a) return -1;
    const int32_t h0 = a->health;
    const int64_t d = zx - 512, ez = bn_player_eye_z(pl()) + Z16(8);
    const int64_t zaim = (int64_t)g_w->sprites[z].z - Z16(aim_up);
    const int64_t vz = (zaim - ez) * 16384 / d;
    bn_input in[BN_MAX_PLAYERS];
    memset(in, 0, sizeof in);
    in[0].ang = (uint16_t)(pl()->ang >> 16);
    in[0].horiz = (int16_t)(-vz * 320 / (16 * 16384));
    in[0].buttons = BN_BTN_FIRE;
    bn_sim_tick(&g_sim, in);
    in[0].buttons = 0;
    bn_sim_tick(&g_sim, in);
    return h0 - actor_of(z)->health;
}

static void test_zombie_hitbox(void)
{
    const bn_sprite *sp = NULL;
    reset_map();
    const int32_t z = add_spr(g_w, BN_PIC_ZOMBIE, 1100, 512, 0, 0);
    start(512, 512, 0);
    sp = &g_w->sprites[z];
    BN_CHECK_EQ_I64(sp->xrepeat, 26);                              /* кадры — с rep */
    BN_CHECK_EQ_I64(sp->yrepeat, 38);                              /* пули и тела — по росту 595 */
    BN_CHECK_EQ_I64(sp->clipdist * 4, 100);
    bn_game_lerp_apply(&g_sim.game, g_w, 65536);                   /* кадр: рисуется с rep */
    BN_CHECK_EQ_I64(sp->yrepeat, 26);
    bn_game_lerp_restore(&g_sim.game, g_w);
    BN_CHECK_EQ_I64(sp->yrepeat, 38);
    const int32_t head = shot_at(1100, 560), chest = shot_at(1100, 400), legs = shot_at(1100, 120);
    const int32_t over = shot_at(1100, 640);
    printf("zombie hitbox: head %d, chest %d, legs %d, over the head %d\n", (int)head, (int)chest, (int)legs, (int)over);
    BN_CHECK(head >= 27 && head <= 42);                            /* выше тайла 64 (416) — раньше мимо */
    BN_CHECK(chest >= 9 && chest <= 14);
    BN_CHECK(legs >= 9 && legs <= 14);
    BN_CHECK_EQ_I64(over, 0);                                      /* выше роста — мимо (спящих автоприцел не ищет) */
}

/* DEVLOG #060: прицеливание (ПКМ): к глазу за aim.time тиков, отпустил — вдвое быстрее; шаг в прицеле медленнее,
 * смена ствола и перезарядка — от бедра. LONGSHOT (слот 7): aim = { time 15, move 45, оптика }. */
static void test_weapon_aim(void)
{
    reset_map();
    start(512, 512, 0);
    pg()->weapons |= 1u << 7;
    pg()->ammo[7] = 10;
    pg()->mag[7] = 5;
    tick(0, BN_BTN_WEAPON8);
    idle(70);                                                        /* достал */
    BN_CHECK_EQ_I64(pg()->weapon, 7);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_NONE);
    for (int i = 0; i < 10; ++i) tick(0, BN_BTN_AIM);
    BN_CHECK_EQ_I64(pg()->aim_t, 10);
    for (int i = 0; i < 10; ++i) tick(0, BN_BTN_AIM);
    BN_CHECK_EQ_I64(pg()->aim_t, 15);                               /* у глаза */
    const int64_t x0 = px();
    for (int i = 0; i < 40; ++i) tick(BN_INPUT_MAX, BN_BTN_AIM);
    const int64_t aimed_walk = px() - x0;
    tick(0, 0);
    BN_CHECK_EQ_I64(pg()->aim_t, 13);                               /* отпустил — по 2 за тик */
    idle(10);
    BN_CHECK_EQ_I64(pg()->aim_t, 0);
    idle(30);                                                        /* стоит */
    const int64_t x1 = px();
    for (int i = 0; i < 40; ++i) tick(BN_INPUT_MAX, 0);
    const int64_t hip_walk = px() - x1;
    printf("aim: walk %lld aimed vs %lld from the hip\n", (long long)aimed_walk, (long long)hip_walk);
    BN_CHECK(aimed_walk > 0 && aimed_walk * 100 < hip_walk * 60);
    for (int i = 0; i < 20; ++i) tick(0, BN_BTN_AIM);
    BN_CHECK_EQ_I64(pg()->aim_t, 15);
    tick(0, BN_BTN_AIM | BN_BTN_WEAPON1);                            /* другой ствол — от бедра */
    BN_CHECK_EQ_I64(pg()->weapon, 0);
    BN_CHECK_EQ_I64(pg()->aim_t, 0);
}

/* DEVLOG #061: мачете (слот 9) и пожарный топор (10). V — мачете → топор → ствол, что был в руках; короткое нажатие
 * огня — лёгкий удар (мачете — 16), нажал во время удара — следующий серии; держать — замах, отпустил — тяжёлый (44);
 * ПКМ — блок: зомби спереди не схватит, укус — пятая часть. */
static void test_melee_weapons(void)
{
    reset_map();
    const int32_t z = add_spr(g_w, BN_PIC_ZOMBIE, 960, 512, 0, 0);
    start(512, 512, 0);
    face_point(960, 512);
    pg()->weapons |= (1u << 9) | (1u << 10);
    pg()->ammo[9] = pg()->ammo[10] = 1;
    const int32_t gun = pg()->weapon;
    tick(0, BN_BTN_MELEE);
    BN_CHECK_EQ_I64(pg()->weapon, 9);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_EQUIP);
    idle(30);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_NONE);
    const int32_t h0 = actor_of(z)->health;
    tick(0, BN_BTN_FIRE);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_NONE);                       /* удар — когда отпустил (коротко) */
    tick(0, 0);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_SWING);
    BN_CHECK_EQ_I64(pg()->combo, 0);
    idle(8);
    tick(0, BN_BTN_FIRE);
    tick(0, 0);
    BN_CHECK_EQ_I64(pg()->queued, 1);                                /* следующий — с open (15) */
    idle(6);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_SWING);
    BN_CHECK_EQ_I64(pg()->combo, 1);
    idle(34);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_NONE);
    const int32_t h1 = actor_of(z)->health;
    printf("machete: zombie %d -> %d after two light blows\n", (int)h0, (int)h1);
    BN_CHECK_EQ_I64(h1, h0 - 32);
    BN_CHECK(g_snd[BN_SND_BLADE_SWING] == 2 && g_snd[BN_SND_MACHETE_HIT] == 2);
    face_point((int32_t)(actor_of(z)->x_q8 >> 8), (int32_t)(actor_of(z)->y_q8 >> 8));
    for (int i = 0; i < 13; ++i) tick(0, BN_BTN_FIRE);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_WIND);                       /* держит — замах */
    for (int i = 0; i < 30; ++i) tick(0, BN_BTN_FIRE);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_HOLD);
    tick(0, 0);
    BN_CHECK_EQ_I64(pg()->action, BN_HA_HEAVY);
    idle(14);
    BN_CHECK(actor_of(z) == NULL || actor_of(z)->state == BN_ES_DYING);   /* 12 − 44 */
    BN_CHECK_EQ_I64(g_snd[BN_SND_BLADE_HEAVY], 1);
    idle(30);
    tick(0, BN_BTN_MELEE);
    BN_CHECK_EQ_I64(pg()->weapon, 10);                               /* топор */
    idle(2);
    tick(0, BN_BTN_MELEE);
    BN_CHECK_EQ_I64(pg()->weapon, gun);                              /* и обратно к стволу */
    BN_CHECK_EQ_I64(pg()->ammo[9], 1);                               /* холодное патронов не тратит */

    /* блок: зомби вплотную не хватает, укусы — пятая часть */
    reset_map();
    add_spr(g_w, BN_PIC_ZOMBIE, 720, 512, 0, 0);
    start(512, 512, 0);
    face_point(720, 512);
    pg()->weapons |= 1u << 9;
    pg()->ammo[9] = 1;
    tick(0, BN_BTN_MELEE);
    idle(30);
    const int32_t hp0 = pg()->health;
    int32_t grabbed = 0;
    for (int i = 0; i < 1800; ++i) {
        tick(0, BN_BTN_AIM);
        grabbed |= pg()->grab_by != 0;
    }
    printf("block: %d blocked, health %d -> %d, grabbed %d\n", (int)g_snd[BN_SND_BLOCK], (int)hp0, (int)pg()->health, (int)grabbed);
    BN_CHECK_EQ_I64(grabbed, 0);
    BN_CHECK(g_snd[BN_SND_BLOCK] >= 3);
    BN_CHECK(hp0 - pg()->health <= g_snd[BN_SND_BLOCK] * 2);
}

/* DEVLOG #062: ползун хватает за ногу: игрок ходит втрое медленнее, оружие его; укус раз в секунду; выстрел (≥ 8 урона)
 * или пинок сбивают; пинок по лежачему — втрое. */
static int32_t wait_leg(int32_t limit)
{
    for (int32_t i = 0; i < limit && !(pg()->grab_by && pg()->grab_leg); ++i) tick(0, 0);
    return pg()->grab_by && pg()->grab_leg;
}

static void test_crawler_leg_grab(void)
{
    reset_map();
    add_spr(g_w, BN_PIC_HEALTH, 3900, 3900, 0, 0);                  /* ползун — не спрайт № 0 (сверка grab_spr) */
    const int32_t c = add_spr(g_w, BN_PIC_ZOMBIE_CRAWLER, 3300, 600, 0, 0);
    start(2900, 600, 0);
    face_point(3300, 600);
    BN_CHECK(wait_leg(1800) != 0);
    if (!pg()->grab_by) return;
    BN_CHECK_EQ_I64(g_sim.game.actors[pg()->grab_by - 1].sprite, c);
    const int32_t h0 = pg()->health;
    const int64_t x0 = px();
    for (int i = 0; i < 90; ++i) tick(-BN_INPUT_MAX, 0);             /* пятится — медленно; два укуса (20, 80) */
    const int64_t slow = x0 - px();
    BN_CHECK(pg()->grab_by != 0);
    printf("leg grab: backed %lld in 90 ticks, health %d -> %d\n", (long long)slow, (int)h0, (int)pg()->health);
    BN_CHECK(h0 - pg()->health >= 6 && h0 - pg()->health <= 10);
    BN_CHECK(g_snd[BN_SND_ZOMBIE_BITE] >= 2);
    const int32_t mag = pg()->mag[pg()->weapon];
    aim_sprite(c);                                                   /* DEVLOG #066: ползун у пола — целиться вниз */
    tick(0, BN_BTN_FIRE);                                            /* стреляет и в захвате */
    tick(0, 0);
    g_horiz = 0;
    BN_CHECK_EQ_I64(pg()->mag[pg()->weapon], mag - 1);
    BN_CHECK_EQ_I64(pg()->grab_by, 0);                               /* пуля сбила с ноги */
    /* свободно — в 3 раза быстрее, чем с ползуном на ноге */
    idle(30);
    const int64_t x1 = px();
    for (int i = 0; i < 90; ++i) tick(-BN_INPUT_MAX, 0);
    printf("leg grab: free backed %lld in 90 ticks\n", (long long)(x1 - px()));
    BN_CHECK(slow * 2 < x1 - px());

    /* пинок сбивает и бьёт втрое: ползун (30) — насмерть */
    reset_map();
    const int32_t c2 = add_spr(g_w, BN_PIC_ZOMBIE_CRAWLER, 3300, 600, 0, 0);
    start(2900, 600, 0);
    face_point(3300, 600);
    BN_CHECK(wait_leg(1800) != 0);
    face_point(g_w->sprites[c2].x, g_w->sprites[c2].y);
    tick(0, BN_BTN_KICK);
    idle(30);
    BN_CHECK_EQ_I64(pg()->grab_by, 0);
    BN_CHECK(actor_of(c2) == NULL || actor_of(c2)->state == BN_ES_DYING);
}

static void test_battle_determinism(void)
{
    int32_t k1 = 0, k2 = 0;
    const uint64_t a = battle(&k1), b = battle(&k2);
    printf("battle fold 0x%016llx\n", (unsigned long long)a);
    BN_CHECK_EQ_U64(a, b);
    BN_CHECK(k1 >= 3);
    BN_CHECK_EQ_U64(a, BN_BATTLE_FNV);
}

int main(void)
{
    g_map = bn_world_create();
    g_w = bn_world_create();
    BN_CHECK(g_map && g_w && build_arena(g_map) == 0);
    if (!g_map || !g_w) BN_TEST_MAIN_END();
    static bn_val_report r;
    BN_CHECK_EQ_I64(bn_map_validate(g_map, &r), 0);
    BN_RUN(test_items);
    BN_RUN(test_pistol_and_wake);
    BN_RUN(test_enemy_attacks);
    BN_RUN(test_death_restart);
    BN_RUN(test_explosives);
    BN_RUN(test_battle_determinism);
    BN_RUN(test_roofrun_guns);
    BN_RUN(test_hero_body);
    BN_RUN(test_zombie_grab);
    BN_RUN(test_zombie_hitbox);
    BN_RUN(test_weapon_aim);
    BN_RUN(test_melee_weapons);
    BN_RUN(test_crawler_leg_grab);
    BN_RUN(test_map_lamps_and_barrels);
    BN_RUN(test_zoo_lamp_and_demolish);
    bn_world_destroy(g_w);
    bn_world_destroy(g_map);
    BN_TEST_MAIN_END();
}
