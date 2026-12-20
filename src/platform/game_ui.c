/*
 * game_ui.c — звук по событиям, HUD и вспышки палитры (см. game_ui.h).
 */
#include "world/bn_portal.h"
#include "game_ui.h"
#include "sim/bn_scripts.h"
#include "bn_platform.h"
#include "render/sw8/sw8_hud.h"
#include "sim/bn_sounds.h"
#include "world/bn_geom.h"
#include "world/bn_pics.h"
#include "world/bn_ray.h"
#include "core/bn_fixed.h"
#include <stdio.h>
#include <string.h>

#define AUDIO_TARGET 3072              /* кадров в очереди устройства (≈ 70 мс) */

static const char *const k_msg[BN_MSG_COUNT] = {
    "", "YOU NEED THE RED KEY", "YOU NEED THE BLUE KEY", "GOT THE RED KEY", "GOT THE BLUE KEY",
    "HEALTH +25", "MEDKIT +50", "ARMOR +50", "BULLETS +20", "ROCKETS +5", "GRENADES +3",
    "GOT THE LAUNCHER!", "GOT GRENADES!", "SECRET FOUND!", "LEVEL COMPLETE!", "YOU DIED", "NO AMMO",
    "TELEPORT ONLINE",
    "GOT THE BREACH-12 SHOTGUN!", "GOT THE VX-9 SMG!", "GOT THE GRD-7 RIFLE!", "GOT THE KR-47!",
    "GOT THE LONGSHOT RIFLE!", "GOT THE P-19 PISTOL!",
    "SHELLS +8", "SMG CELLS +32", "RIFLE ROUNDS +30", "KR-47 ROUNDS +30", "SNIPER ROUNDS +5", "P-19 ROUNDS +17",
    "GOT THE MACHETE! PRESS V", "GOT THE FIRE AXE! PRESS V",
};

int bn_ui_init(bn_ui *ui, int audio)
{
    memset(ui, 0, sizeof *ui);
    ui->rng = 0x5A171Eu;
    ui->flashes = 1;                                 /* M11.4: по умолчанию вспышки есть */
    for (int32_t i = 0; i < BN_GAME_MAX_ACTORS; ++i) ui->astep_sprite[i] = -1;
    if (bn_soundbank_make(&ui->bank) == 0) ui->bank_ok = 1;
    bn_mixer_init(&ui->mixer, ui->bank_ok ? &ui->bank : NULL);
    if (audio && ui->bank_ok) ui->audio_ok = bn_plat_audio_open(BN_AUDIO_RATE);
    if (audio) printf("[bn] audio: %s (%d sounds, %.1f s synthesized)\n", ui->audio_ok ? "on" : "off",
                      (int)BN_SND_COUNT, (double)ui->bank.total / BN_SFX_RATE);
    return ui->bank_ok ? 0 : -1;
}

int bn_ui_load_sounds(bn_ui *ui, const void *data, size_t size, char *err, size_t errlen)
{
    if (!ui->bank_ok) { snprintf(err, errlen, "no sound bank"); return -1; }
    /* голоса не останавливаются: пакеты ложатся друг на друга и не освобождаются, микшер берёт звук по номеру и
     * проверяет длину — музыка, докачанная в браузере посреди боя, не обрывает выстрелы */
    return bn_soundbank_load_pack(&ui->bank, data, size, err, errlen);
}

void bn_ui_shutdown(bn_ui *ui)
{
    bn_soundbank_free(&ui->bank);
}

void bn_ui_reset(bn_ui *ui)
{
    bn_mixer_stop_all(&ui->mixer);
    ui->step_dist = ui->step_foot = ui->step_ground = ui->step_air_vz = 0;
    for (int32_t i = 0; i < BN_GAME_MAX_ACTORS; ++i) ui->astep_sprite[i] = -1, ui->astep_dist[i] = 0;
    ui->msg[0] = 0;
    ui->msg_ticks = 0;
    bn_captions_clear(&ui->caps);
}

/* M8: видимое из сектора слушателя положение источника из сектора src (через порталы). */
static void apparent(const bn_world *w, int32_t src, int32_t lsec, int32_t *x, int32_t *y, int32_t *z)
{
    if (w->numportals == 0 || src < 0 || lsec < 0 || src == lsec) return;
    bn_xform t;
    if (bn_portal_path(w, src, lsec, 256, &t)) return;
    bn_xform_xy(&t, *x, *y, x, y);
    *z += t.dz;
}

/* (x, y, z) — уже видимое положение источника из сектора src. */
static int occluded(const bn_world *w, const bn_camera *l, int32_t x, int32_t y, int32_t z, int32_t src)
{
    if (src < 0 || l->sector < 0) return 0;
    return !bn_cansee(w, l->x, l->y, l->z, l->sector, x, y, z, src);
}

/* ---- оружие (DEVLOG #050): слои выстрела и варианты звуков, как в Saltline ---- */

/* Семейство: основной номер (его шлёт симуляция) и ещё n вариантов подряд с номера more (и n2 — с more2:
 * M15 добавил пистолету два варианта в конец списка звуков). */
typedef struct { int16_t base, more, n, more2, n2; } snd_family;
static const snd_family k_family[] = {
    { BN_SND_PISTOL, BN_SND_PISTOL2, 3, BN_SND_PISTOL5, 2 }, { BN_SND_TROOPER_SHOT, BN_SND_RIFLE2, 4, 0, 0 },
    { BN_SND_RIFLE_TAIL_IN, BN_SND_RIFLE_TAIL_IN2, 1, 0, 0 }, { BN_SND_RIFLE_TAIL_OUT, BN_SND_RIFLE_TAIL_OUT2, 1, 0, 0 },
    { BN_SND_SHELL, BN_SND_SHELL2, 3, 0, 0 },               { BN_SND_SHELL_METAL, BN_SND_SHELL_METAL2, 2, 0, 0 },
    { BN_SND_IMPACT, BN_SND_IMPACT2, 2, 0, 0 },             { BN_SND_IMPACT_METAL, BN_SND_IMPACT_METAL2, 2, 0, 0 },
    { BN_SND_IMPACT_WOOD, BN_SND_IMPACT_WOOD2, 1, 0, 0 },   { BN_SND_IMPACT_WATER, BN_SND_IMPACT_WATER2, 1, 0, 0 },
    { BN_SND_IMPACT_FLESH, BN_SND_IMPACT_FLESH2, 2, 0, 0 }, { BN_SND_RICOCHET, BN_SND_RICOCHET2, 2, 0, 0 },
    { BN_SND_WHIZ, BN_SND_WHIZ2, 2, 0, 0 },
    /* M15: зомби — по два голоса на роль */
    { BN_SND_ZOMBIE_IDLE, BN_SND_ZOMBIE_IDLE2, 1, 0, 0 },     { BN_SND_ZOMBIE_ALERT, BN_SND_ZOMBIE_ALERT2, 1, 0, 0 },
    { BN_SND_ZOMBIE_ATTACK, BN_SND_ZOMBIE_ATTACK2, 1, 0, 0 }, { BN_SND_ZOMBIE_PAIN, BN_SND_ZOMBIE_PAIN2, 1, 0, 0 },
    { BN_SND_ZOMBIE_DIE, BN_SND_ZOMBIE_DIE2, 1, 0, 0 },
    /* M15.8: стволы пака */
    { BN_SND_GUN_SMG, BN_SND_GUN_SMG2, 2, 0, 0 },         { BN_SND_GUN_AR, BN_SND_GUN_AR2, 2, 0, 0 },
    { BN_SND_GUN_KR, BN_SND_GUN_KR2, 2, 0, 0 },           { BN_SND_GUN_SNIPER, BN_SND_GUN_SNIPER2, 1, 0, 0 },
    { BN_SND_GUN_SHOTGUN, BN_SND_GUN_SHOTGUN2, 1, 0, 0 }, { BN_SND_GUN_P19, BN_SND_GUN_P19_2, 1, 0, 0 },
    { BN_SND_RBOLT, BN_SND_RBOLT2, 1, 0, 0 },
    /* DEVLOG #060: голоса видов зомби */
    { BN_SND_RUNNER_IDLE, BN_SND_RUNNER_IDLE2, 1, 0, 0 },  { BN_SND_RUNNER_ALERT, BN_SND_RUNNER_ALERT2, 1, 0, 0 },  { BN_SND_RUNNER_ATTACK, BN_SND_RUNNER_ATTACK2, 1, 0, 0 },
    { BN_SND_RUNNER_PAIN, BN_SND_RUNNER_PAIN2, 1, 0, 0 },  { BN_SND_RUNNER_DIE, BN_SND_RUNNER_DIE2, 1, 0, 0 },
    { BN_SND_SPRINTER_IDLE, BN_SND_SPRINTER_IDLE2, 1, 0, 0 },  { BN_SND_SPRINTER_ALERT, BN_SND_SPRINTER_ALERT2, 1, 0, 0 },  { BN_SND_SPRINTER_ATTACK, BN_SND_SPRINTER_ATTACK2, 1, 0, 0 },
    { BN_SND_SPRINTER_PAIN, BN_SND_SPRINTER_PAIN2, 1, 0, 0 },  { BN_SND_SPRINTER_DIE, BN_SND_SPRINTER_DIE2, 1, 0, 0 },
    { BN_SND_SOLDIER_IDLE, BN_SND_SOLDIER_IDLE2, 1, 0, 0 },  { BN_SND_SOLDIER_ALERT, BN_SND_SOLDIER_ALERT2, 1, 0, 0 },  { BN_SND_SOLDIER_ATTACK, BN_SND_SOLDIER_ATTACK2, 1, 0, 0 },
    { BN_SND_SOLDIER_PAIN, BN_SND_SOLDIER_PAIN2, 1, 0, 0 },  { BN_SND_SOLDIER_DIE, BN_SND_SOLDIER_DIE2, 1, 0, 0 },
    { BN_SND_BRUTE_IDLE, BN_SND_BRUTE_IDLE2, 1, 0, 0 },  { BN_SND_BRUTE_ALERT, BN_SND_BRUTE_ALERT2, 1, 0, 0 },  { BN_SND_BRUTE_ATTACK, BN_SND_BRUTE_ATTACK2, 1, 0, 0 },
    { BN_SND_BRUTE_PAIN, BN_SND_BRUTE_PAIN2, 1, 0, 0 },  { BN_SND_BRUTE_DIE, BN_SND_BRUTE_DIE2, 1, 0, 0 },
    /* DEVLOG #061: холодное оружие */
    { BN_SND_BLADE_SWING, BN_SND_BLADE_SWING2, 3, 0, 0 }, { BN_SND_MACHETE_HIT, BN_SND_MACHETE_HIT2, 3, 0, 0 },
    { BN_SND_AXE_HIT, BN_SND_AXE_HIT2, 3, 0, 0 },         { BN_SND_BLOCK, BN_SND_BLOCK2, 1, 0, 0 },
    /* DEVLOG #062: голос ползуна */
    { BN_SND_CRAWLER_IDLE, BN_SND_CRAWLER_IDLE2, 1, 0, 0 },  { BN_SND_CRAWLER_ALERT, BN_SND_CRAWLER_ALERT2, 1, 0, 0 },
    { BN_SND_CRAWLER_ATTACK, BN_SND_CRAWLER_ATTACK2, 1, 0, 0 }, { BN_SND_CRAWLER_PAIN, BN_SND_CRAWLER_PAIN2, 1, 0, 0 },
    { BN_SND_CRAWLER_DIE, BN_SND_CRAWLER_DIE2, 1, 0, 0 },
};

/* Выстрел слоями (эхо, гильза): пистолет, винтовка врага, стволы пака (M15.8; у VX-9 и дробовика гильзы нет —
 * батарея; гильза дробовика вылетает при накачке) */
static int shot_sound(int32_t id)
{
    return id == BN_SND_PISTOL || id == BN_SND_TROOPER_SHOT || id == BN_SND_GUN_SMG || id == BN_SND_GUN_AR ||
           id == BN_SND_GUN_KR || id == BN_SND_GUN_SNIPER || id == BN_SND_GUN_SHOTGUN || id == BN_SND_GUN_P19;
}

static uint32_t ui_rand(bn_ui *ui, uint32_t n)
{
    ui->rng = ui->rng * 1103515245u + 12345u;
    return n ? (ui->rng >> 16) % n : 0;
}

/* Случайный вариант звука snd (не тот же, что в прошлый раз); звук без вариантов — он сам. */
static int32_t variant(bn_ui *ui, int32_t snd)
{
    for (size_t f = 0; f < sizeof k_family / sizeof k_family[0]; ++f) {
        const snd_family *fam = &k_family[f];
        if (fam->base != snd) continue;
        const uint32_t n = (uint32_t)fam->n + (uint32_t)fam->n2 + 1u;
        uint32_t k = ui_rand(ui, n);
        if (k + 1u == ui->last_variant[snd]) k = (k + 1u) % n;
        ui->last_variant[snd] = (uint8_t)(k + 1u);
        if (k == 0) return snd;
        return k <= (uint32_t)fam->n ? fam->more + (int32_t)k - 1 : fam->more2 + (int32_t)(k - (uint32_t)fam->n) - 1;
    }
    return snd;
}

static int metal_pic(int32_t pic)
{
    return pic == BN_PIC_METAL || pic == BN_PIC_HAZARD || pic == BN_PIC_CONVEYOR || pic == BN_PIC_GRATE ||
           pic == BN_PIC_TELEPAD;
}

/* Выстрел слоями: сам выстрел (за стрелком), «хвост» эха и гильза (остаются на месте). */
static void play_shot(bn_ui *ui, const bn_world *w, int32_t snd, int32_t x, int32_t y, int32_t z, int32_t sprite,
                      int32_t src, int32_t occ)
{
    bn_mixer_play3d(&ui->mixer, variant(ui, snd), x, y, z, sprite, occ);
    ui->shots++;
    if (src < 0 || src >= w->numsectors) return;
    const bn_sector *sc = &w->sectors[src];
    if (sc->lotag == BN_LOTAG_WATER) return;                                  /* под водой: ни эха, ни гильзы */
    const int outdoor = (sc->ceiling.stat & BN_PLANE_PARALLAX) != 0;
    const int32_t tail = snd == BN_SND_PISTOL || snd == BN_SND_GUN_P19 ? (outdoor ? BN_SND_PISTOL_TAIL_OUT : BN_SND_PISTOL_TAIL_IN)
                                              : variant(ui, outdoor ? BN_SND_RIFLE_TAIL_OUT : BN_SND_RIFLE_TAIL_IN);
    bn_mixer_play3d(&ui->mixer, tail, x, y, z, -1, occ);
    ui->tails++;
    if (sc->floor.picnum == BN_PIC_WATER || sc->lotag == BN_ST_WATER_SURFACE) return;   /* гильза — в воду: не слышно */
    if (snd == BN_SND_GUN_SMG || snd == BN_SND_GUN_SHOTGUN) return;                    /* M15.8: без гильзы на выстрел */
    const int32_t shell = variant(ui, metal_pic(sc->floor.picnum) ? BN_SND_SHELL_METAL : BN_SND_SHELL);
    bn_mixer_play3d_ex(&ui->mixer, shell, x, y, z, -1, occ, 256, 350 + (int32_t)ui_rand(ui, 200));
    ui->shells++;
}

void bn_ui_tick_events(bn_ui *ui, const bn_sim_state *s, int32_t me, const bn_camera *listener)
{
    const bn_game *g = &s->game;
    const bn_world *w = s->world;
    if (ui->msg_ticks > 0) ui->msg_ticks--;
    bn_captions_tick(&ui->caps);
    for (int32_t i = 0; i < g->nevents; ++i) {
        const bn_event *e = &g->events[i];
        if (e->type == BN_EV_SOUND && (ui->bank_ok || ui->subtitles)) {
            const int32_t hint = e->sprite >= 0 ? w->sprites[e->sprite].sectnum : listener->sector;
            int32_t x = e->x, y = e->y, z = e->z;
            const int32_t src = bn_updatesector_z(w, x, y, z, hint) >= 0 ? bn_updatesector_z(w, x, y, z, hint) : bn_updatesector(w, x, y, hint);
            apparent(w, src, listener->sector, &x, &y, &z);
            if (ui->subtitles) bn_captions_sound(&ui->caps, e->id, x, y, listener->x, listener->y, listener->ang);   /* M11.4 */
            if (ui->bank_ok) {
                const int32_t occ = occluded(w, listener, x, y, z, src);
                if (shot_sound(e->id)) play_shot(ui, w, e->id, x, y, z, e->sprite, src, occ);
                else bn_mixer_play3d(&ui->mixer, variant(ui, e->id), x, y, z, e->sprite, occ);
                if (e->id >= BN_SND_IMPACT && e->id <= BN_SND_IMPACT_GLASS) ui->impacts++;
                else if (e->id == BN_SND_WHIZ) ui->whizzes++;
            }
        } else if (e->type == BN_EV_MESSAGE && (e->player < 0 || e->player == me) && e->id < BN_MSG_COUNT) {
            snprintf(ui->msg, sizeof ui->msg, "%s", k_msg[e->id]);
            ui->msg_ticks = 150;
        }
    }
}

/* ---- шаги ---- */

#define STEP_STRIDE  420               /* единиц пути на шаг: ходьба ~1,8 шага в секунду, бег ~3,7 */
#define ASTEP_STRIDE 360               /* враги — чуть чаще (шаг короче) */
#define STEP_VOLUME  170               /* свои шаги тише (звук «в голове», из 256) */

/* Звук шага по покрытию: пол сектора (тайл), вода; foot — какая нога (0/1). */
static int32_t step_sound(const bn_world *w, int32_t sector, int32_t water, int32_t foot)
{
    int32_t base = BN_SND_STEP;
    if (water) base = BN_SND_STEP_WATER;
    else if (sector >= 0 && sector < w->numsectors) {
        const int32_t pic = w->sectors[sector].floor.picnum;
        if (pic == BN_PIC_WATER) base = BN_SND_STEP_WATER;
        else if (pic == BN_PIC_METAL || pic == BN_PIC_HAZARD || pic == BN_PIC_CONVEYOR || pic == BN_PIC_GRATE ||
                 pic == BN_PIC_TELEPAD) base = BN_SND_STEP_METAL;
        else if (pic == BN_PIC_PLANKS) base = BN_SND_STEP_WOOD;
    }
    return base + (foot & 1);
}

static int32_t speed_q8_units(int64_t vx_q8, int64_t vy_q8)
{
    return (int32_t)(bn_isqrt64((uint64_t)(vx_q8 * vx_q8 + vy_q8 * vy_q8)) >> 8);
}

void bn_ui_tick_steps(bn_ui *ui, const bn_sim_state *s, int32_t me, const bn_camera *listener)
{
    const bn_world *w = s->world;
    const bn_game *g = &s->game;
    if (!w || !ui->bank_ok || !g->active) return;
    /* свой игрок */
    const bn_player *pl = &s->players[me];
    const int32_t ground = (pl->flags & BN_PL_ON_GROUND) != 0, dead = g->pl[me].dead;
    if (!dead && ground && !ui->step_ground && ui->step_air_vz >= (int32_t)(s->tuning.jump * 3 / 4)) {
        bn_mixer_play2d(&ui->mixer, BN_SND_LAND, STEP_VOLUME);       /* приземление после прыжка или падения */
        ui->landings++;
        ui->step_dist = 0;
    }
    if (ground) ui->step_air_vz = 0;
    else if (pl->vz_q8 > ui->step_air_vz) ui->step_air_vz = (int32_t)pl->vz_q8;
    ui->step_ground = ground;
    if (!dead && ground && !(pl->flags & BN_PL_JETPACK)) {
        const int32_t v = speed_q8_units(pl->vx_q8, pl->vy_q8);
        if (v >= 2) {
            ui->step_dist += v;
            if (ui->step_dist >= STEP_STRIDE) {
                ui->step_dist -= STEP_STRIDE;
                ui->step_foot ^= 1;
                bn_mixer_play2d(&ui->mixer, step_sound(w, pl->sector, (pl->flags & BN_PL_IN_WATER) != 0, ui->step_foot), STEP_VOLUME);
                ui->steps_own++;
            }
        } else ui->step_dist = STEP_STRIDE * 2 / 3;                    /* с места — первый шаг скоро */
    }
    /* другие игроки (сеть, кооператив) — в мире */
    for (uint32_t k = 0; k < s->nplayers && k < BN_MAX_PLAYERS; ++k) {
        if ((int32_t)k == me || g->pl[k].dead) continue;
        const bn_player *op = &s->players[k];
        if (!(op->flags & BN_PL_ON_GROUND)) continue;
        const int32_t v = speed_q8_units(op->vx_q8, op->vy_q8);
        const int32_t slot = BN_GAME_MAX_ACTORS - 1 - (int32_t)k;     /* у игроков — последние слоты учёта */
        if (v < 2) { ui->astep_dist[slot] = 0; continue; }
        ui->astep_dist[slot] += v;
        if (ui->astep_dist[slot] < STEP_STRIDE) continue;
        ui->astep_dist[slot] -= STEP_STRIDE;
        const int32_t x = (int32_t)(op->x_q8 >> 8), y = (int32_t)(op->y_q8 >> 8), z = (int32_t)(op->z_q8 >> 8);
        bn_mixer_play3d(&ui->mixer, step_sound(w, op->sector, (op->flags & BN_PL_IN_WATER) != 0, ui->astep_dist[slot] & 1),
                        x, y, z, -1, occluded(w, listener, x, y, z, op->sector));
        ui->steps_world++;
    }
    /* враги на земле (летающие — без шагов): путь их спрайта за тик */
    for (int32_t i = 0; i < g->nactors_hi && i < BN_GAME_MAX_ACTORS - BN_MAX_PLAYERS; ++i) {
        const bn_actor *a = &g->actors[i];
        const int32_t d = a->sprite >= 0 ? bn_game_enemy_def(a) : -1;
        const bn_enemy_def *def = d >= 0 ? bn_scripts_enemy(s->scripts, d) : NULL;
        if (!def || def->flies || a->health <= 0) { ui->astep_sprite[i] = -1; continue; }
        const bn_sprite *sp = &w->sprites[a->sprite];
        if (ui->astep_sprite[i] != a->sprite) {                       /* новый враг в слоте */
            ui->astep_sprite[i] = a->sprite;
            ui->astep_x[i] = sp->x; ui->astep_y[i] = sp->y;
            ui->astep_dist[i] = (int32_t)((uint32_t)i * 97u % ASTEP_STRIDE);   /* не в ногу друг с другом */
            continue;
        }
        const int64_t dx = (int64_t)sp->x - ui->astep_x[i], dy = (int64_t)sp->y - ui->astep_y[i];
        ui->astep_x[i] = sp->x; ui->astep_y[i] = sp->y;
        const int32_t v = (int32_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
        if (v < 2 || v > 256) continue;                               /* стоит или телепортировался */
        ui->astep_dist[i] += v;
        if (ui->astep_dist[i] < ASTEP_STRIDE) continue;
        ui->astep_dist[i] -= ASTEP_STRIDE;
        const int32_t foot = (int32_t)(((uint32_t)g->tick / 8u + (uint32_t)i) & 1u);
        int32_t x = sp->x, y = sp->y, z = sp->z;
        apparent(w, sp->sectnum, listener->sector, &x, &y, &z);
        bn_mixer_play3d(&ui->mixer, step_sound(w, sp->sectnum, 0, foot), x, y, z, a->sprite,
                        occluded(w, listener, x, y, z, sp->sectnum));
        ui->steps_world++;
    }
}

void bn_ui_audio_frame(bn_ui *ui, const bn_sim_state *s, const bn_camera *l, int32_t underwater)
{
    bn_mixer *m = &ui->mixer;
    bn_mixer_listener(m, l->x, l->y, l->z, l->ang, underwater);
    if (s->world)
        for (int32_t i = 0; i < BN_AUDIO_VOICES; ++i) {
            const bn_voice *v = &m->v[i];
            if (!v->active || v->sprite < 0) continue;
            const bn_sprite *sp = &s->world->sprites[v->sprite];
            if (sp->statnum == BN_STAT_FREE) { m->v[i].sprite = -1; continue; }
            int32_t x = sp->x, y = sp->y, z = sp->z;
            apparent(s->world, sp->sectnum, l->sector, &x, &y, &z);
            bn_mixer_move(m, i, x, y, z, v->occluded);
        }
    if (!ui->audio_ok) return;
    static int16_t buf[2 * 4096];
    const int32_t queued = bn_plat_audio_queued();
    int32_t n = bn_plat_audio_target(AUDIO_TARGET) - queued;     /* DEVLOG #071: в браузере цель растёт после провалов */
    if (n <= 0) return;
    if (n > 4096) n = 4096;
    bn_mixer_mix(m, buf, n);
    bn_plat_audio_put(buf, n);
}

/* ---- HUD ---- */

static void text(bn_frame8 *f, int32_t x, int32_t y, int32_t scale, uint8_t c, const char *str)
{
    bn_sw8_text(f, x + (scale > 1 ? 2 : 1), y + (scale > 1 ? 2 : 1), scale, BN_TC_BLACK, str);
    bn_sw8_text(f, x, y, scale, c, str);
}

static int32_t text_w(const char *s, int32_t scale) { return (int32_t)strlen(s) * 4 * scale; }

static void text_center(bn_frame8 *f, int32_t y, int32_t scale, uint8_t c, const char *s)
{
    text(f, (f->width - text_w(s, scale)) / 2, y, scale, c, s);
}

/* M15 (ADR-0023): анимация «в руках» есть в наборе — пакет контента с этими тайлами загружен (без него на их
 * месте «нет арта», и HUD рисует прежние VIEW_*). */
static int anim_ok(const bn_tileset *ts, const bn_wanim *a)
{
    return a->n > 0 && a->pic + a->n <= ts->count && ts->tiles[a->pic].data != ts->tiles[BN_PIC_TEST_F].data;
}

/* Кадр анимации через t тиков от начала (за концом — последний). */
static int32_t anim_frame(const bn_wanim *a, int32_t t)
{
    int32_t k = 0;
    while (k + 1 < a->n && t >= a->at[k + 1]) ++k;
    return a->pic + k;
}

/* Тайл оружия в руках — из описания оружия в сценарии: M15 — последовательности кадров (достать, покой, выстрел
 * трёх видов и последний, перезарядки, осмотр) по действию рук и тикам после выстрела; иначе (без пакета
 * контента и у оружия без них) — прежние view, view_fire, fire_time. */
static int32_t view_tile(const bn_sim_state *s, const bn_tileset *ts, const bn_pgame *pg)
{
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, pg->weapon);
    if (!d || !(pg->weapons & (1u << pg->weapon))) return -1;
    if (anim_ok(ts, &d->anim[BN_WA_IDLE])) {
        const bn_wanim *a = NULL;
        int32_t t = pg->action_t;
        switch (pg->action) {
        case BN_HA_EQUIP:        a = &d->anim[BN_WA_EQUIP]; break;
        case BN_HA_RELOAD:       a = &d->anim[BN_WA_RELOAD]; break;
        case BN_HA_RELOAD_EMPTY: a = &d->anim[BN_WA_RELOAD_EMPTY]; break;
        case BN_HA_INSPECT:      a = &d->anim[BN_WA_INSPECT]; break;
        case BN_HA_SHELL_START:  a = &d->anim[BN_WA_SHELL_START]; break;     /* DEVLOG #058: дробовик */
        case BN_HA_SHELL_INSERT: a = &d->anim[BN_WA_SHELL_INSERT]; break;
        case BN_HA_SHELL_END:    a = &d->anim[BN_WA_SHELL_END]; break;
        case BN_HA_PUMP:         a = &d->anim[BN_WA_PUMP]; break;
        case BN_HA_THROW:        a = &d->anim[BN_WA_FIRE]; break;      /* бросок: кадры выстрела по ходу замаха */
        /* DEVLOG #061: холодное оружие — удары серии (fire, fire2, fire3 по номеру удара), замах, держит замах (по
         * кругу), тяжёлый удар, удар в блок */
        case BN_HA_SWING: {
            static const int8_t k_blow[3] = { BN_WA_FIRE, BN_WA_FIRE2, BN_WA_FIRE3 };
            a = &d->anim[k_blow[d->nblows > 0 ? pg->combo % d->nblows % 3 : 0]];
            break;
        }
        case BN_HA_WIND:         a = &d->anim[BN_WA_HEAVY_WIND]; break;
        case BN_HA_HOLD:
            a = &d->anim[BN_WA_HEAVY_HOLD];
            if (a->len > 0) t %= a->len;
            break;
        case BN_HA_HEAVY:        a = &d->anim[BN_WA_HEAVY]; break;
        case BN_HA_BLOCK_HIT:    a = &d->anim[BN_WA_BLOCK_HIT]; break;
        default: break;
        }
        if (a && anim_ok(ts, a)) return anim_frame(a, t);
        /* DEVLOG #060: прицеливание — к глазу (aim_in по доле пути), у глаза — выстрел (aim_fire) или покой (aim);
         * у оптики у глаза ствола не видно — вместо него прицел (draw_scope) */
        if (pg->aim_t > 0 && d->aim_time > 0 && anim_ok(ts, &d->anim[BN_WA_AIM])) {
            if (d->aim_scope && pg->aim_t >= d->aim_time) return -1;
            const bn_wanim *ai = &d->anim[BN_WA_AIM_IN];
            if (pg->aim_t < d->aim_time && anim_ok(ts, ai)) return ai->pic + pg->aim_t * ai->n / d->aim_time;
            const bn_wanim *fa = &d->anim[BN_WA_AIM_FIRE];
            if (anim_ok(ts, fa) && pg->shot_t < fa->len) return anim_frame(fa, pg->shot_t);
            a = &d->anim[BN_WA_AIM];
            return anim_frame(a, (int32_t)(s->game.tick % (uint32_t)a->len));
        }
        if (d->hide_empty && pg->ammo[pg->weapon] <= 0) return -1;    /* M15.8: последнюю гранату бросил — пусто */
        const int32_t mag = d->mag > 0 ? pg->mag[pg->weapon] : pg->ammo[pg->weapon];
        const bn_wanim *f = &d->anim[BN_WA_FIRE];
        if (anim_ok(ts, f) && pg->shot_t < f->len) {
            if (mag == 0 && anim_ok(ts, &d->anim[BN_WA_FIRE_LAST])) f = &d->anim[BN_WA_FIRE_LAST];
            else if (pg->shots % 3 == 1 && anim_ok(ts, &d->anim[BN_WA_FIRE2])) f = &d->anim[BN_WA_FIRE2];
            else if (pg->shots % 3 == 2 && anim_ok(ts, &d->anim[BN_WA_FIRE3])) f = &d->anim[BN_WA_FIRE3];
            return anim_frame(f, pg->shot_t);
        }
        a = mag == 0 && anim_ok(ts, &d->anim[BN_WA_IDLE_EMPTY]) ? &d->anim[BN_WA_IDLE_EMPTY] : &d->anim[BN_WA_IDLE];
        return anim_frame(a, (int32_t)(s->game.tick % (uint32_t)a->len));
    }
    if (pg->fire_timer > 0 && d->interval - pg->fire_timer < d->fire_time) return d->view_fire;   /* сразу после выстрела */
    if (d->hide_empty && pg->ammo[pg->weapon] <= 0) return -1;
    return d->view;
}

/* DEVLOG #060: доля прицеливания, 0…256 (0 — от бедра) */
static int32_t aim_q8(const bn_sim_state *s, const bn_pgame *pg)
{
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, pg->weapon);
    return d && d->aim_time > 0 && pg->aim_t > 0 ? pg->aim_t * 256 / d->aim_time : 0;
}

/* DEVLOG #060: оптика снайперской у глаза: всё вне круга линзы — чёрное, по краю линзы — тёмное кольцо; перекрестие
 * тонкое у центра и толстое к краям, красная точка в центре. Круг — по высоте кадра; кадр уже 16:10 показывается
 * в 4:3 (пиксель выше квадрата, ADR-0012) — по горизонтали радиус больше. kick — отдача: круг выше на kick строк. */
static void draw_scope(bn_frame8 *f, int32_t kick)
{
    const int32_t W = f->width, H = f->height, cx = W / 2, cy = H / 2 - kick;
    const int32_t ry = H * 45 / 100;
    const int32_t rx = (int64_t)W * 10 > (int64_t)H * 16 ? ry : (int32_t)((int64_t)ry * 3 * W / (4 * H));
    const int32_t th = H >= 400 ? 2 : 1;                               /* толщина тонких линий */
    const uint8_t black = BN_TC_BLACK, rim = bn_pal_index(BN_RAMP_GRAY, 2), red = (uint8_t)(BN_PAL_FULLBRIGHT + 3);
    for (int32_t y = 0; y < H; ++y) {
        const int32_t dy = y - cy;
        if (dy <= -ry || dy >= ry) { bn_sw8_fill_rect(f, 0, y, W, 1, black); continue; }
        const int32_t hw = (int32_t)((int64_t)bn_isqrt64((uint64_t)((int64_t)ry * ry - (int64_t)dy * dy)) * rx / ry);
        bn_sw8_fill_rect(f, 0, y, cx - hw, 1, black);
        bn_sw8_fill_rect(f, cx + hw, y, W - (cx + hw), 1, black);
        const int32_t rw = 2 * th + 1;                                 /* кольцо по краю линзы */
        bn_sw8_fill_rect(f, cx - hw, y, rw, 1, rim);
        bn_sw8_fill_rect(f, cx + hw - rw, y, rw, 1, rim);
    }
    const int32_t inner_x = rx * 2 / 5, inner_y = ry * 2 / 5, thick = 3 * th;
    bn_sw8_fill_rect(f, cx - rx, cy - th / 2, rx - inner_x, th, black);              /* тонко у центра */
    bn_sw8_fill_rect(f, cx + inner_x, cy - th / 2, rx - inner_x, th, black);
    bn_sw8_fill_rect(f, cx - inner_x, cy - th / 2, 2 * inner_x, th, black);
    bn_sw8_fill_rect(f, cx - th / 2, cy - inner_y, th, 2 * inner_y, black);
    bn_sw8_fill_rect(f, cx - rx, cy - thick / 2, rx - inner_x, thick, black);        /* толсто к краям */
    bn_sw8_fill_rect(f, cx + inner_x, cy - thick / 2, rx - inner_x, thick, black);
    bn_sw8_fill_rect(f, cx - thick / 2, cy + inner_y, thick, ry - inner_y, black);
    bn_sw8_fill_rect(f, cx - thick / 2, cy - ry, thick, ry - inner_y, black);
    for (int32_t k = 1; k <= 4; ++k) {                                 /* метки дальности на тонких линиях */
        const int32_t mx = inner_x * k / 5, my = inner_y * k / 5;
        bn_sw8_fill_rect(f, cx - mx - th / 2, cy - 2 * th, th, 4 * th, black);
        bn_sw8_fill_rect(f, cx + mx - th / 2, cy - 2 * th, th, 4 * th, black);
        bn_sw8_fill_rect(f, cx - 2 * th, cy + my - th / 2, 4 * th, th, black);
    }
    bn_sw8_fill_rect(f, cx - th, cy - th, 2 * th, 2 * th, red);
}

/* M15.3: нога (пинок) или руки (толчок) поверх; оружие на это время уходит вниз — *drop (пиксели вниз). */
static int32_t melee_tile(const bn_sim_state *s, const bn_tileset *ts, const bn_pgame *pg, int32_t *drop)
{
    *drop = 0;
    if (pg->grab_by && !pg->grab_leg) {
        /* DEVLOG #059: держит зомби — оружие опущено, руки упёрлись ему в грудь (середина толчка); каждый толчок —
         * кадры толчка заново, быстрее вдвое */
        const bn_melee_def *m = bn_scripts_melee(s->scripts, BN_MELEE_SHOVE);
        *drop = 240;
        if (!m || !anim_ok(ts, &m->anim)) return -1;
        const int32_t mid = m->anim.at[m->anim.n / 2], t2 = pg->grab_push * 2;
        return anim_frame(&m->anim, t2 < mid ? mid / 2 + t2 / 2 : (t2 < m->anim.len ? t2 : mid));
    }
    if (pg->action != BN_HA_KICK && pg->action != BN_HA_SHOVE) return -1;
    const bn_melee_def *m = bn_scripts_melee(s->scripts, pg->action == BN_HA_KICK ? BN_MELEE_KICK : BN_MELEE_SHOVE);
    if (!m) return -1;
    /* вниз за 6 тиков, вверх — за последние 8 (толчок — руки заняты целиком, оружие уходит из кадра) */
    const int32_t t = pg->action_t, up = m->len - t, deep = pg->action == BN_HA_SHOVE ? 240 : 150;
    const int32_t k = t < 6 ? t * 256 / 6 : (up < 8 ? up * 256 / 8 : 256);
    *drop = deep * (k < 0 ? 0 : k) / 256;
    return anim_ok(ts, &m->anim) ? anim_frame(&m->anim, t) : -1;
}

/* Тайл в руках: низ — у нижнего края кадра (с запасом в 1 строку), по горизонтали — центр + xoff тайла. */
static void draw_view(bn_frame8 *f, const bn_tileset *ts, const bn_paldata *pd, int32_t pic, int32_t bx, int32_t by)
{
    /* тайл до 64 px высотой (процедурный набор) — ×1,5; выше (пиксель-арт базового контента,
     * ADR-0018, нарисован под 320×200) — 1:1. DEVLOG #054: низ тайла — на нижнем краю кадра
     * (с запасом в 1 строку на округление). Тексель по вертикали — 1/1,2 виртуальной строки
     * (пиксель 4:3 у 320×200 выше квадратного; у широкого кадра виртуальная строка — 1,2 px),
     * поэтому половина высоты — h·s/2·5/6; раньше бралось h·s/2 и рука висела на 6 px выше
     * края, а при покачивании (только вниз) — ещё ниже не доставала */
    const bn_tile *vt = bn_tileset_get(ts, pic);
    const int32_t vh = 1 << vt->hlog, vs = vh > 64 ? 65536 : 98304;
    const bn_sw8_src src = bn_sw8_src_tile(vt);
    const int32_t half_q16 = (int32_t)((int64_t)vh * vs * 5 / 12);
    const int32_t vy_q16 = ((201 + by) << 16) - half_q16;
    bn_sw8_rotatesprite(f, &src, pd, (160 + bx) << 16, vy_q16, vs, 0, 0, 0, 0, NULL);
}

/* M15.4: дымок из ствола после выстрела (кадры пака gun_smoke): поднимается от дула и тает ~0,7 с. Только у
 * оружия с дулом (muzzle) и кадрами в руках; в перезарядке и осмотре — нет. */
static void draw_gunsmoke(bn_frame8 *f, const bn_tileset *ts, const bn_paldata *pd, const bn_sim_state *s,
                          const bn_pgame *pg, int32_t bx, int32_t by)
{
    const bn_weapon_def *d = bn_scripts_weapon(s->scripts, pg->weapon);
    const int32_t t = pg->shot_t;
    if (!d || !d->muzzle_x || t >= 42 || pg->action != BN_HA_NONE || !anim_ok(ts, &d->anim[BN_WA_IDLE])) return;
    const int32_t pic = BN_PIC_FX_GUNSMOKE + t / 6;
    if (pic >= ts->count || ts->tiles[pic].data == ts->tiles[BN_PIC_TEST_F].data) return;
    const bn_sw8_src src = bn_sw8_src_tile(bn_tileset_get(ts, pic));
    const uint32_t fl = BN_RS_TRANS | (t >= 18 ? BN_RS_TRANS_REV : 0u) | ((pg->shots & 1) ? BN_RS_XFLIP : 0u);
    bn_sw8_rotatesprite(f, &src, pd, (d->muzzle_x + bx + t / 8) << 16, (d->muzzle_y + by - 10 - t * 16 / 42) << 16, 49152, 0,
                        0, 0, fl, NULL);
}

void bn_ui_draw_hud(bn_ui *ui, bn_frame8 *f, const bn_tileset *ts, const bn_paldata *pd,
                    const bn_sim_state *s, int32_t me, int64_t t_q16)
{
    const bn_game *g = &s->game;
    const bn_player *pl = &s->players[me];
    const bn_pgame *pg = &g->pl[me];
    const uint8_t white = BN_TC_WHITE, gold = bn_pal_index(BN_RAMP_GOLD, 14), red = (uint8_t)(BN_PAL_FULLBRIGHT + 3);
    char line[64];
    if (!g->active) return;

    /* оружие в руках: покачивание от скорости шага */
    if (!pg->dead) {
        const int32_t pic = view_tile(s, ts, pg);
        int32_t drop;
        const int32_t mpic = melee_tile(s, ts, pg, &drop);
        const int64_t sp2 = pl->vx_q8 * pl->vx_q8 + pl->vy_q8 * pl->vy_q8;
        const int32_t aq = aim_q8(s, pg);                              /* DEVLOG #060: у глаза — качается меньше */
        int32_t amp = sp2 > 0 ? (int32_t)(sp2 > ((int64_t)6000 * 6000) ? 6 : sp2 * 6 / ((int64_t)6000 * 6000)) : 0;
        amp = amp * (256 - aq * 3 / 4) / 256;
        const bn_angle ph = (bn_angle)((uint64_t)t_q16 * (UINT64_C(0x100000000) / 40) >> 16);
        const int32_t bx = (int32_t)(((int64_t)bn_sin_lerp(ph) * amp) >> 30);
        int32_t by = (int32_t)(((int64_t)bn_cos_lerp(ph * 2) * amp) >> 31);
        if (by < 0) by = -by;
        if (pic >= 0 && drop < 200) draw_view(f, ts, pd, pic, bx, by + drop);
        if (pic >= 0 && drop == 0 && aq == 0) draw_gunsmoke(f, ts, pd, s, pg, bx, by);
        if (mpic >= 0) draw_view(f, ts, pd, mpic, 0, by);
        const bn_weapon_def *ad = bn_scripts_weapon(s->scripts, pg->weapon);
        if (ad && ad->aim_scope && aq >= 256 && mpic < 0) {           /* DEVLOG #060: оптика; отдача — круг вверх */
            draw_scope(f, pg->shot_t < 12 ? (12 - pg->shot_t) * f->height / 400 : 0);
        } else if (aq < 128) {                                         /* у глаза — свой прицел ствола, перекрестия нет */
            const bn_sw8_src cross = bn_sw8_src_tile(bn_tileset_get(ts, BN_PIC_CROSSHAIR));
            bn_sw8_rotatesprite(f, &cross, pd, 160 << 16, 100 << 16, 65536, 0, 0, 0, 0, NULL);
        }
    }

    /* полоса состояния. Вёрстка — под кадр 640×400 (k = 2); у кадра 426×240 (ADR-0012) надписи
     * вдвое мельче (k = 1), вертикаль — в долях высоты */
    const int32_t k = f->height >= 400 ? 2 : 1, num = k == 2 ? 3 : 2, H = f->height;
#define Y400(v) ((v) * H / 400)
    const int32_t y = f->height - 13 * k;
    snprintf(line, sizeof line, "%d", (int)pg->health);
    text(f, 6 * k, y - 6 * k, 1, white, "HEALTH");
    text(f, 6 * k, y, num, pg->health <= 25 ? red : white, line);
    snprintf(line, sizeof line, "%d", (int)pg->armor);
    text(f, 46 * k, y - 6 * k, 1, white, "ARMOR");
    text(f, 46 * k, y, num, white, line);
    const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, pg->weapon);
    if (wd && wd->melee) {                                             /* DEVLOG #061: холодное — без патронов */
        text(f, f->width - 56 * k, y - 6 * k, 1, white, wd->name);
    } else if (wd) {
        if (wd->mag > 0)                                               /* M15.2: в магазине / в запасе */
            snprintf(line, sizeof line, "%d/%d", (int)pg->mag[pg->weapon], (int)(pg->ammo[pg->weapon] - pg->mag[pg->weapon]));
        else
            snprintf(line, sizeof line, "%d", (int)pg->ammo[pg->weapon]);
        text(f, f->width - 56 * k, y - 6 * k, 1, white, wd->name);
        text(f, f->width - 56 * k, y, num, (wd->mag > 0 ? pg->mag[pg->weapon] : pg->ammo[pg->weapon]) > 0 ? gold : red, line);
    }
    int32_t kx = f->width - 75 * k;
    for (int32_t i = 0; i < 2; ++i) {
        if (!(pg->keys & (i ? BN_KEY_BLUE : BN_KEY_RED))) continue;
        const bn_sw8_src key = bn_sw8_src_tile(bn_tileset_get(ts, i ? BN_PIC_KEY_BLUE : BN_PIC_KEY_RED));
        bn_sw8_rotatesprite(f, &key, pd, kx << 16, (y + 6 * k) << 16, 32768 * k, 0, 0, 0, BN_RS_NOSCALE, NULL);
        kx -= 15 * k;
    }
    /* оружие в наличии: 1 2 3 … 9 — у правого края (M15.8: до девяти — строкой выше имени оружия) */
    const int32_t nw = bn_scripts_weapon_count(s->scripts);
    for (int32_t i = 0; i < nw; ++i) {
        if (!(pg->weapons & (1u << i))) continue;
        const bn_weapon_def *iw = bn_scripts_weapon(s->scripts, i);
        if (iw && iw->melee) snprintf(line, sizeof line, "%c", iw->name[0]);   /* DEVLOG #061: холодное — буква (V) */
        else snprintf(line, sizeof line, "%d", (int)(i + 1));
        const int32_t xr = nw > 3 ? 4 + (nw - i) * 5 : 20 - i * 5;      /* до трёх — как раньше */
        text(f, f->width - xr * k, y - (nw > 3 ? 13 : 6) * k, 1, i == pg->weapon ? gold : white, line);
    }
    snprintf(line, sizeof line, "KILLS %d/%d  SECRETS %d/%d", (int)pg->kills, (int)g->kills_total, (int)pg->secrets, (int)g->secrets_total);
    text(f, f->width - text_w(line, 1) - 4 * k, 4 * k, 1, white, line);

    /* сообщение */
    if (ui->msg_ticks > 0 && ui->msg[0]) text_center(f, Y400(40), k, gold, ui->msg);
    /* M11.4: субтитры звуков — внизу, на тёмной подложке */
    if (ui->subtitles) bn_captions_draw(&ui->caps, f, k, bn_pal_index(BN_RAMP_GRAY, 1), white);

    /* DEVLOG #059: захват — подсказка и полоса «отбиться» (набранные толчки тают) */
    if (pg->grab_by && pg->grab_leg && !pg->dead) {   /* DEVLOG #062: ползун держит за ногу — пинок или выстрел */
        static const char leg[] = "ВЫРВИСЬ!  F — ПИНОК, СТРЕЛЯЙ";
        const int32_t w7 = bn_sw8_text7_len(leg) * BN_FONT7_ADV, x7 = (f->width - w7) / 2, y7 = Y400(66);
        bn_sw8_text7(f, x7 + 1, y7 + 1, BN_TC_BLACK, leg);
        bn_sw8_text7(f, x7, y7, (g->tick / 8) & 1 ? red : white, leg);
    } else if (pg->grab_by && !pg->dead) {
        static const char prompt[] = "ОТБИВАЙСЯ!  E / ОГОНЬ / F";
        const int32_t w7 = bn_sw8_text7_len(prompt) * BN_FONT7_ADV, x7 = (f->width - w7) / 2, y7 = Y400(66);
        bn_sw8_text7(f, x7 + 1, y7 + 1, BN_TC_BLACK, prompt);
        bn_sw8_text7(f, x7, y7, (g->tick / 8) & 1 ? red : white, prompt);
        const int32_t bw = 80 * k, bx0 = (f->width - bw) / 2, by0 = y7 + BN_FONT7_LINE + 2;
        const int32_t fill = pg->grab_need > 0 ? (int32_t)((int64_t)bw * bn_min32(pg->grab_prog, pg->grab_need) / pg->grab_need) : 0;
        bn_sw8_fill_rect(f, bx0 - 1, by0 - 1, bw + 2, 3 * k + 2, BN_TC_BLACK);
        bn_sw8_fill_rect(f, bx0, by0, bw, 3 * k, bn_pal_index(BN_RAMP_GRAY, 4));
        if (fill > 0) bn_sw8_fill_rect(f, bx0, by0, fill, 3 * k, gold);
    }

    /* смерть и конец уровня */
    if (pg->dead) {
        text_center(f, Y400(150), 2 * k, red, "YOU DIED");
        if (pg->dead > 60) text_center(f, Y400(190), k, white, "PRESS E TO RESTART");
    } else if (g->level_done) {
        const uint32_t secs = (g->level_done - 1) / BN_SIM_HZ;
        text_center(f, Y400(120), 2 * k, gold, "LEVEL COMPLETE");
        snprintf(line, sizeof line, "KILLS %d/%d", (int)pg->kills, (int)g->kills_total);
        text_center(f, Y400(170), k, white, line);
        snprintf(line, sizeof line, "SECRETS %d/%d", (int)pg->secrets, (int)g->secrets_total);
        text_center(f, Y400(190), k, white, line);
        snprintf(line, sizeof line, "TIME %u:%02u", secs / 60u, secs % 60u);
        text_center(f, Y400(210), k, white, line);
        text_center(f, Y400(240), k, white, "PRESS E TO PLAY AGAIN");
    }
#undef Y400
}

/* ---- вспышки палитры ---- */

static void blend(bn_palette *p, const bn_palette *base, int32_t r, int32_t gg, int32_t b, int32_t k)
{
    for (int32_t i = 0; i < 256; ++i) {
        p->rgb[i][0] = (uint8_t)(base->rgb[i][0] + ((r - base->rgb[i][0]) * k >> 8));
        p->rgb[i][1] = (uint8_t)(base->rgb[i][1] + ((gg - base->rgb[i][1]) * k >> 8));
        p->rgb[i][2] = (uint8_t)(base->rgb[i][2] + ((b - base->rgb[i][2]) * k >> 8));
    }
}

const bn_palette *bn_ui_palette(bn_ui *ui, const bn_sim_state *s, int32_t me, int32_t underwater, const bn_palette *base)
{
    const bn_pgame *pg = &s->game.pl[me];
    ui->flash_on = 0;
    ui->flash_rgbk[3] = 0;
    if (!s->game.active) return base;
    int32_t r = 0, gg = 0, b = 0, k = 0;
    if (pg->dead)             { r = 120; gg = 0;   b = 0;   k = 110; }
    else if (pg->hurt > 0 && ui->flashes)  { r = 255; gg = 20;  b = 10;  k = pg->hurt * 5 > 150 ? 150 : pg->hurt * 5; }
    else if (pg->bonus > 0 && ui->flashes) { r = 255; gg = 220; b = 80;  k = pg->bonus * 6; }   /* M11.4: можно выключить */
    else if (underwater)      { r = 20;  gg = 110; b = 140; k = 90; }
    if (k <= 0) return base;
    ui->flash_rgbk[0] = r; ui->flash_rgbk[1] = gg; ui->flash_rgbk[2] = b; ui->flash_rgbk[3] = k;
    memcpy(&ui->flash, base, sizeof ui->flash);
    blend(&ui->flash, base, r, gg, b, k);
    ui->flash_on = 1;
    return &ui->flash;
}
