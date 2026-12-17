/*
 * captions.c — субтитры звуков (bn_captions.h).
 */
#include "bn_captions.h"
#include <stdio.h>
#include <string.h>
#include "sim/bn_sounds.h"

static const char *const k_name[BN_SND_COUNT] = {
    [BN_SND_PISTOL] = "PISTOL SHOT", [BN_SND_LAUNCHER] = "ROCKET LAUNCH", [BN_SND_THROW] = "GRENADE THROWN",
    [BN_SND_EXPLOSION] = "EXPLOSION", [BN_SND_RICOCHET] = "RICOCHET", [BN_SND_BOUNCE] = "GRENADE BOUNCES",
    [BN_SND_DOOR_MOVE] = "DOOR MOVING", [BN_SND_DOOR_STOP] = "DOOR STOPS", [BN_SND_LIFT_MOVE] = "LIFT MOVING",
    [BN_SND_SWITCH] = "SWITCH CLICKS", [BN_SND_LOCKED] = "LOCKED", [BN_SND_PICKUP] = "PICKUP",
    [BN_SND_PICKUP_WEAPON] = "WEAPON PICKUP", [BN_SND_PICKUP_KEY] = "KEY PICKUP", [BN_SND_PLAYER_PAIN] = "YOU ARE HIT",
    [BN_SND_PLAYER_DIE] = "YOU DIE", [BN_SND_SPLASH] = "SPLASH", [BN_SND_TELEPORT] = "TELEPORT",
    [BN_SND_SECRET] = "SECRET CHIME", [BN_SND_LEVEL_DONE] = "LEVEL FANFARE",
    [BN_SND_TROOPER_ALERT] = "TROOPER SHOUTS", [BN_SND_TROOPER_PAIN] = "TROOPER GROANS",
    [BN_SND_TROOPER_DIE] = "TROOPER DIES", [BN_SND_TROOPER_SHOT] = "TROOPER FIRES",
    [BN_SND_DRONE_ALERT] = "DRONE BUZZES", [BN_SND_DRONE_DIE] = "DRONE EXPLODES", [BN_SND_DRONE_SHOT] = "DRONE FIRES",
    [BN_SND_PLASMA_HIT] = "PLASMA HIT", [BN_SND_GLASS] = "GLASS BREAKS", [BN_SND_QUAKE] = "RUMBLING",
    [BN_SND_DEMOLISH] = "WALL COLLAPSES", [BN_SND_TRAIN] = "TRAIN MOVING", [BN_SND_EMPTY] = "CLICK - NO AMMO",
    [BN_SND_STARTER] = "LAMP CLICKS", [BN_SND_TUBE_ON] = "LAMP FLICKERS ON",
    /* оружие (DEVLOG #050): симуляция шлёт только основные номера, варианты и слои добавляет приложение */
    [BN_SND_PISTOL2] = "PISTOL SHOT", [BN_SND_PISTOL3] = "PISTOL SHOT", [BN_SND_PISTOL4] = "PISTOL SHOT",
    [BN_SND_PISTOL_TAIL_IN] = "GUNSHOT ECHO", [BN_SND_PISTOL_TAIL_OUT] = "GUNSHOT ECHO",
    [BN_SND_RIFLE2] = "TROOPER FIRES", [BN_SND_RIFLE3] = "TROOPER FIRES", [BN_SND_RIFLE4] = "TROOPER FIRES",
    [BN_SND_RIFLE5] = "TROOPER FIRES", [BN_SND_RIFLE_TAIL_IN] = "GUNSHOT ECHO", [BN_SND_RIFLE_TAIL_IN2] = "GUNSHOT ECHO",
    [BN_SND_RIFLE_TAIL_OUT] = "GUNSHOT ECHO", [BN_SND_RIFLE_TAIL_OUT2] = "GUNSHOT ECHO",
    [BN_SND_SHELL] = "SHELL CASING", [BN_SND_SHELL2] = "SHELL CASING", [BN_SND_SHELL3] = "SHELL CASING",
    [BN_SND_SHELL4] = "SHELL CASING", [BN_SND_SHELL_METAL] = "SHELL CASING", [BN_SND_SHELL_METAL2] = "SHELL CASING",
    [BN_SND_SHELL_METAL3] = "SHELL CASING",
    [BN_SND_IMPACT] = "BULLET HITS", [BN_SND_IMPACT2] = "BULLET HITS", [BN_SND_IMPACT3] = "BULLET HITS",
    [BN_SND_IMPACT_METAL] = "BULLET HITS", [BN_SND_IMPACT_METAL2] = "BULLET HITS", [BN_SND_IMPACT_METAL3] = "BULLET HITS",
    [BN_SND_IMPACT_WOOD] = "BULLET HITS", [BN_SND_IMPACT_WOOD2] = "BULLET HITS", [BN_SND_IMPACT_WATER] = "BULLET HITS",
    [BN_SND_IMPACT_WATER2] = "BULLET HITS", [BN_SND_IMPACT_FLESH] = "BULLET HITS", [BN_SND_IMPACT_FLESH2] = "BULLET HITS",
    [BN_SND_IMPACT_FLESH3] = "BULLET HITS", [BN_SND_IMPACT_GLASS] = "BULLET HITS",
    [BN_SND_RICOCHET2] = "RICOCHET", [BN_SND_RICOCHET3] = "RICOCHET",
    [BN_SND_WHIZ] = "BULLET WHIZZES BY", [BN_SND_WHIZ2] = "BULLET WHIZZES BY", [BN_SND_WHIZ3] = "BULLET WHIZZES BY",
    [BN_SND_PISTOL5] = "PISTOL SHOT", [BN_SND_PISTOL6] = "PISTOL SHOT", [BN_SND_DRY] = "CLICK - EMPTY",
    [BN_SND_KICK_HIT] = "KICK LANDS", [BN_SND_SHOVE_HIT] = "SHOVE LANDS",
    [BN_SND_ZOMBIE_IDLE] = "ZOMBIE GROANS", [BN_SND_ZOMBIE_IDLE2] = "ZOMBIE GROANS",
    [BN_SND_ZOMBIE_ALERT] = "ZOMBIE SNARLS", [BN_SND_ZOMBIE_ALERT2] = "ZOMBIE SNARLS",
    [BN_SND_ZOMBIE_ATTACK] = "ZOMBIE ATTACKS", [BN_SND_ZOMBIE_ATTACK2] = "ZOMBIE ATTACKS",
    [BN_SND_ZOMBIE_PAIN] = "ZOMBIE HOWLS", [BN_SND_ZOMBIE_PAIN2] = "ZOMBIE HOWLS",
    [BN_SND_ZOMBIE_DIE] = "ZOMBIE DIES", [BN_SND_ZOMBIE_DIE2] = "ZOMBIE DIES", [BN_SND_ZOMBIE_BITE] = "ZOMBIE BITES",
    [BN_SND_MAG_OUT] = "MAGAZINE OUT", [BN_SND_MAG_IN] = "MAGAZINE IN", [BN_SND_MAG_DROP] = "MAGAZINE DROPS",
    [BN_SND_SLIDE] = "SLIDE RELEASED", [BN_SND_SLIDE_RACK] = "SLIDE RACKED", [BN_SND_EQUIP] = "WEAPON DRAWN",
    [BN_SND_KICK] = "KICK", [BN_SND_SHOVE] = "SHOVE",
    [BN_SND_GUN_SMG] = "SMG FIRES", [BN_SND_GUN_SMG2] = "SMG FIRES", [BN_SND_GUN_SMG3] = "SMG FIRES",
    [BN_SND_GUN_AR] = "RIFLE FIRES", [BN_SND_GUN_AR2] = "RIFLE FIRES", [BN_SND_GUN_AR3] = "RIFLE FIRES",
    [BN_SND_GUN_KR] = "RIFLE FIRES", [BN_SND_GUN_KR2] = "RIFLE FIRES", [BN_SND_GUN_KR3] = "RIFLE FIRES",
    [BN_SND_GUN_SNIPER] = "SNIPER SHOT", [BN_SND_GUN_SNIPER2] = "SNIPER SHOT",
    [BN_SND_GUN_SHOTGUN] = "SHOTGUN BLAST", [BN_SND_GUN_SHOTGUN2] = "SHOTGUN BLAST",
    [BN_SND_GUN_P19] = "PISTOL SHOT", [BN_SND_GUN_P19_2] = "PISTOL SHOT",
    [BN_SND_RMAG_OUT] = "MAGAZINE OUT", [BN_SND_RMAG_IN] = "MAGAZINE IN", [BN_SND_RBOLT] = "BOLT RACKED",
    [BN_SND_RBOLT2] = "BOLT RACKED", [BN_SND_REQUIP] = "WEAPON DRAWN", [BN_SND_BATT_OUT] = "BATTERY OUT",
    [BN_SND_BATT_IN] = "BATTERY IN", [BN_SND_SMG_ARM] = "SMG ARMED", [BN_SND_SMG_CHARGE] = "SMG CHARGING",
    [BN_SND_PUMP_BACK] = "PUMP RACKED", [BN_SND_PUMP_FWD] = "PUMP RACKED", [BN_SND_SHELL_IN] = "SHELL LOADED",
    [BN_SND_GRENADE_PIN] = "GRENADE PIN PULLED",
    [BN_SND_SG_DRY] = "CLICK - EMPTY",
    [BN_SND_RUNNER_IDLE] = "ZOMBIE GROANS", [BN_SND_RUNNER_IDLE2] = "ZOMBIE GROANS",
    [BN_SND_RUNNER_ALERT] = "ZOMBIE SNARLS", [BN_SND_RUNNER_ALERT2] = "ZOMBIE SNARLS",
    [BN_SND_RUNNER_ATTACK] = "ZOMBIE ATTACKS", [BN_SND_RUNNER_ATTACK2] = "ZOMBIE ATTACKS",
    [BN_SND_RUNNER_PAIN] = "ZOMBIE HOWLS", [BN_SND_RUNNER_PAIN2] = "ZOMBIE HOWLS",
    [BN_SND_RUNNER_DIE] = "ZOMBIE DIES", [BN_SND_RUNNER_DIE2] = "ZOMBIE DIES",
    [BN_SND_SPRINTER_IDLE] = "ZOMBIE GROANS", [BN_SND_SPRINTER_IDLE2] = "ZOMBIE GROANS",
    [BN_SND_SPRINTER_ALERT] = "ZOMBIE SNARLS", [BN_SND_SPRINTER_ALERT2] = "ZOMBIE SNARLS",
    [BN_SND_SPRINTER_ATTACK] = "ZOMBIE ATTACKS", [BN_SND_SPRINTER_ATTACK2] = "ZOMBIE ATTACKS",
    [BN_SND_SPRINTER_PAIN] = "ZOMBIE HOWLS", [BN_SND_SPRINTER_PAIN2] = "ZOMBIE HOWLS",
    [BN_SND_SPRINTER_DIE] = "ZOMBIE DIES", [BN_SND_SPRINTER_DIE2] = "ZOMBIE DIES",
    [BN_SND_SOLDIER_IDLE] = "ZOMBIE SOLDIER GROANS", [BN_SND_SOLDIER_IDLE2] = "ZOMBIE SOLDIER GROANS",
    [BN_SND_SOLDIER_ALERT] = "ZOMBIE SOLDIER SNARLS", [BN_SND_SOLDIER_ALERT2] = "ZOMBIE SOLDIER SNARLS",
    [BN_SND_SOLDIER_ATTACK] = "ZOMBIE SOLDIER ATTACKS", [BN_SND_SOLDIER_ATTACK2] = "ZOMBIE SOLDIER ATTACKS",
    [BN_SND_SOLDIER_PAIN] = "ZOMBIE SOLDIER HOWLS", [BN_SND_SOLDIER_PAIN2] = "ZOMBIE SOLDIER HOWLS",
    [BN_SND_SOLDIER_DIE] = "ZOMBIE SOLDIER DIES", [BN_SND_SOLDIER_DIE2] = "ZOMBIE SOLDIER DIES",
    [BN_SND_BRUTE_IDLE] = "BIG ZOMBIE GROANS", [BN_SND_BRUTE_IDLE2] = "BIG ZOMBIE GROANS",
    [BN_SND_BRUTE_ALERT] = "BIG ZOMBIE SNARLS", [BN_SND_BRUTE_ALERT2] = "BIG ZOMBIE SNARLS",
    [BN_SND_BRUTE_ATTACK] = "BIG ZOMBIE ATTACKS", [BN_SND_BRUTE_ATTACK2] = "BIG ZOMBIE ATTACKS",
    [BN_SND_BRUTE_PAIN] = "BIG ZOMBIE HOWLS", [BN_SND_BRUTE_PAIN2] = "BIG ZOMBIE HOWLS",
    [BN_SND_BRUTE_DIE] = "BIG ZOMBIE DIES", [BN_SND_BRUTE_DIE2] = "BIG ZOMBIE DIES",
    [BN_SND_BLADE_SWING] = "BLADE SWISHES",
    [BN_SND_BLADE_SWING2] = "BLADE SWISHES",
    [BN_SND_BLADE_SWING3] = "BLADE SWISHES",
    [BN_SND_BLADE_SWING4] = "BLADE SWISHES",
    [BN_SND_BLADE_HEAVY] = "HEAVY SWING",
    [BN_SND_MACHETE_HIT] = "MACHETE CUTS",
    [BN_SND_MACHETE_HIT2] = "MACHETE CUTS",
    [BN_SND_MACHETE_HIT3] = "MACHETE CUTS",
    [BN_SND_MACHETE_HIT4] = "MACHETE CUTS",
    [BN_SND_AXE_HIT] = "AXE CHOPS",
    [BN_SND_AXE_HIT2] = "AXE CHOPS",
    [BN_SND_AXE_HIT3] = "AXE CHOPS",
    [BN_SND_AXE_HIT4] = "AXE CHOPS",
    [BN_SND_BLOCK] = "BLOCKED",
    [BN_SND_BLOCK2] = "BLOCKED",
    [BN_SND_CRAWLER_IDLE] = "CRAWLER GROANS",
    [BN_SND_CRAWLER_IDLE2] = "CRAWLER GROANS",
    [BN_SND_CRAWLER_ALERT] = "CRAWLER HISSES",
    [BN_SND_CRAWLER_ALERT2] = "CRAWLER HISSES",
    [BN_SND_CRAWLER_ATTACK] = "CRAWLER LUNGES",
    [BN_SND_CRAWLER_ATTACK2] = "CRAWLER LUNGES",
    [BN_SND_CRAWLER_PAIN] = "CRAWLER SHRIEKS",
    [BN_SND_CRAWLER_PAIN2] = "CRAWLER SHRIEKS",
    [BN_SND_CRAWLER_DIE] = "CRAWLER DIES",
    [BN_SND_CRAWLER_DIE2] = "CRAWLER DIES",
    /* BN_SND_HUM — фоновый гул лампы, BN_SND_STEP… и BN_SND_LAND — шаги: без подписи */
};

const char *bn_caption_name(int32_t snd) { return snd > 0 && snd < BN_SND_COUNT ? k_name[snd] : NULL; }

void bn_captions_clear(bn_captions *c) { memset(c, 0, sizeof *c); }

void bn_captions_tick(bn_captions *c)
{
    for (int32_t i = 0; i < BN_CAPTIONS; ++i)
        if (c->line[i].ticks > 0) c->line[i].ticks--;
}

void bn_captions_sound(bn_captions *c, int32_t snd, int32_t x, int32_t y, int32_t lx, int32_t ly, bn_angle ang)
{
    const char *name = bn_caption_name(snd);
    if (!name) return;
    const int64_t dx = (int64_t)x - lx, dy = (int64_t)y - ly, d2 = dx * dx + dy * dy;
    if (d2 > (int64_t)BN_CAPTION_RANGE * BN_CAPTION_RANGE) return;
    const int near = d2 < (int64_t)384 * 384;
    if (near && (snd == BN_SND_PISTOL || snd == BN_SND_LAUNCHER || snd == BN_SND_THROW)) return;   /* свой выстрел */
    if (near && snd >= BN_SND_IMPACT && snd <= BN_SND_IMPACT_GLASS) return;                       /* своя пуля в упор */
    char text[48];
    if (near) {
        snprintf(text, sizeof text, "%s", name);
    } else {
        /* вперёд = (cos, sin), вправо = (−sin, cos) (bn_camera.h) */
        const int64_t co = bn_cos_lerp(ang) >> 14, si = bn_sin_lerp(ang) >> 14;
        const int64_t fwd = dx * co + dy * si, right = -dx * si + dy * co;
        const int64_t af = fwd < 0 ? -fwd : fwd, ar = right < 0 ? -right : right;
        if (ar * 2 > af) snprintf(text, sizeof text, right > 0 ? "%s >" : "< %s", name);      /* сбоку (>27°) */
        else if (fwd < 0) snprintf(text, sizeof text, "%s (BEHIND)", name);
        else snprintf(text, sizeof text, "%s", name);
    }
    int32_t slot = -1;
    for (int32_t i = 0; i < BN_CAPTIONS && slot < 0; ++i)
        if (c->line[i].ticks > 0 && !strcmp(c->line[i].text, text)) slot = i;            /* тот же — время заново */
    if (slot < 0) {
        slot = 0;
        for (int32_t i = 0; i < BN_CAPTIONS; ++i) {           /* пустая или та, что скоро исчезнет сама */
            if (c->line[i].ticks <= 0) { slot = i; break; }
            const bn_caption *a = &c->line[i], *b = &c->line[slot];
            if (a->ticks < b->ticks || (a->ticks == b->ticks && a->seq < b->seq)) slot = i;
        }
        snprintf(c->line[slot].text, sizeof c->line[slot].text, "%s", text);
        c->line[slot].seq = ++c->seq;
    }
    c->line[slot].ticks = BN_CAPTION_TICKS;
}

void bn_captions_draw(const bn_captions *c, bn_frame8 *f, int32_t k, uint8_t bg, uint8_t fg)
{
    int32_t order[BN_CAPTIONS], n = 0;
    for (int32_t i = 0; i < BN_CAPTIONS; ++i)
        if (c->line[i].ticks > 0) order[n++] = i;
    for (int32_t a = 1; a < n; ++a)                                                    /* по seq: старые сверху */
        for (int32_t b = a; b > 0 && c->line[order[b]].seq < c->line[order[b - 1]].seq; --b) {
            const int32_t t = order[b];
            order[b] = order[b - 1];
            order[b - 1] = t;
        }
    const int32_t row = 8 * k, bottom = f->height - 24 * k;                           /* над полосой состояния */
    for (int32_t r = 0; r < n; ++r) {
        const char *t = c->line[order[r]].text;
        const int32_t w = (int32_t)strlen(t) * 4 * k, x = (f->width - w) / 2, y = bottom - (n - 1 - r) * row;
        bn_sw8_fill_rect(f, x - 2 * k, y - 2 * k, w + 3 * k, 9 * k, bg);
        bn_sw8_text(f, x, y, k, fg, t);
    }
}
