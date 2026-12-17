/*
 * sfx.c — синтез звуков (собственные ассеты, ADR-0001): каждый звук — до 4 слоёв
 * (синус, квадрат, пила, шум с фильтром), с переходом частоты и огибающей. Целочисленно.
 */
#include "bn_audio.h"
#include "core/bn_hash.h"
#include <stdlib.h>
#include <string.h>

enum { W_SINE, W_SQUARE, W_SAW, W_NOISE, W_TRI };
enum { E_LIN, E_EXP, E_HOLD };

typedef struct {
    uint8_t wave, env;
    int16_t start, att, dur;        /* мс */
    int32_t f0, f1;                 /* Гц */
    int32_t amp;                    /* 0..32767 */
    int32_t lp;                     /* фильтр (k Q15, 0 — нет) */
    int32_t vib;                    /* вибрато, Гц */
} layer;

typedef struct { int16_t len_ms, volume; layer l[4]; } sfx_def;

#define L(w, e, st, at, du, f0, f1, amp, lp, vib) { (uint8_t)(w), (uint8_t)(e), st, at, du, f0, f1, amp, lp, vib }
#define NONE { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }

static const sfx_def k_sfx[BN_SND_COUNT] = {
    [BN_SND_NONE]         = { 10, 0, { NONE, NONE, NONE, NONE } },
    [BN_SND_PISTOL]       = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 180, 0, 0, 30000, 14000, 0), L(W_SINE, E_EXP, 0, 2, 140, 180, 60, 26000, 0, 0), NONE, NONE } },
    [BN_SND_LAUNCHER]     = { 500, 230, { L(W_NOISE, E_LIN, 0, 30, 450, 0, 0, 22000, 5000, 0), L(W_SAW, E_EXP, 0, 5, 300, 120, 60, 16000, 0, 0), L(W_SINE, E_LIN, 0, 10, 400, 300, 900, 9000, 0, 0), NONE } },
    [BN_SND_THROW]        = { 180, 170, { L(W_NOISE, E_LIN, 0, 40, 160, 0, 0, 16000, 9000, 0), NONE, NONE, NONE } },
    [BN_SND_EXPLOSION]    = { 1100, 256, { L(W_NOISE, E_EXP, 0, 4, 1050, 0, 0, 32000, 4500, 0), L(W_SINE, E_EXP, 0, 4, 700, 70, 30, 30000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 200, 0, 0, 20000, 20000, 0), NONE } },
    [BN_SND_RICOCHET]     = { 260, 140, { L(W_SINE, E_EXP, 0, 1, 250, 2600, 1100, 14000, 0, 60), L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 12000, 18000, 0), NONE, NONE } },
    [BN_SND_BOUNCE]       = { 90, 150, { L(W_SINE, E_EXP, 0, 1, 80, 340, 180, 26000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 30, 0, 0, 10000, 9000, 0), NONE, NONE } },
    [BN_SND_DOOR_MOVE]    = { 700, 170, { L(W_SQUARE, E_HOLD, 0, 60, 680, 70, 78, 9000, 0, 2), L(W_NOISE, E_HOLD, 0, 60, 680, 0, 0, 9000, 2500, 0), NONE, NONE } },
    [BN_SND_DOOR_STOP]    = { 300, 200, { L(W_SINE, E_EXP, 0, 1, 280, 190, 120, 26000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 120, 0, 0, 16000, 6000, 0), NONE, NONE } },
    [BN_SND_LIFT_MOVE]    = { 900, 170, { L(W_SQUARE, E_HOLD, 0, 100, 880, 90, 100, 8000, 0, 3), L(W_SINE, E_HOLD, 0, 100, 880, 180, 200, 8000, 0, 0), NONE, NONE } },
    [BN_SND_SWITCH]       = { 80, 200, { L(W_SQUARE, E_EXP, 0, 1, 25, 1200, 1200, 14000, 0, 0), L(W_SQUARE, E_EXP, 40, 1, 25, 900, 900, 12000, 0, 0), NONE, NONE } },
    [BN_SND_LOCKED]       = { 300, 200, { L(W_SQUARE, E_HOLD, 0, 5, 280, 110, 105, 12000, 0, 0), NONE, NONE, NONE } },
    [BN_SND_PICKUP]       = { 200, 200, { L(W_SQUARE, E_EXP, 0, 1, 60, 880, 880, 10000, 0, 0), L(W_SQUARE, E_EXP, 60, 1, 60, 1108, 1108, 10000, 0, 0), L(W_SQUARE, E_EXP, 120, 1, 70, 1318, 1318, 10000, 0, 0), NONE } },
    [BN_SND_PICKUP_WEAPON]= { 400, 220, { L(W_SAW, E_EXP, 0, 2, 380, 220, 220, 9000, 0, 0), L(W_SAW, E_EXP, 0, 2, 380, 330, 330, 8000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 12000, 9000, 0), NONE } },
    [BN_SND_PICKUP_KEY]   = { 450, 220, { L(W_SINE, E_EXP, 0, 1, 120, 1318, 1318, 14000, 0, 0), L(W_SINE, E_EXP, 100, 1, 120, 1568, 1568, 14000, 0, 0), L(W_SINE, E_EXP, 200, 1, 120, 1976, 1976, 14000, 0, 0), L(W_SINE, E_EXP, 300, 1, 140, 2637, 2637, 12000, 0, 0) } },
    [BN_SND_PLAYER_PAIN]  = { 280, 220, { L(W_SAW, E_EXP, 0, 10, 260, 170, 110, 16000, 0, 8), L(W_NOISE, E_EXP, 0, 5, 150, 0, 0, 8000, 4000, 0), NONE, NONE } },
    [BN_SND_PLAYER_DIE]   = { 900, 240, { L(W_SAW, E_LIN, 0, 20, 880, 190, 60, 18000, 0, 10), L(W_NOISE, E_EXP, 0, 10, 500, 0, 0, 9000, 3000, 0), NONE, NONE } },
    [BN_SND_SPLASH]       = { 550, 200, { L(W_NOISE, E_EXP, 0, 8, 530, 0, 0, 26000, 7000, 0), L(W_SINE, E_EXP, 0, 4, 200, 400, 150, 9000, 0, 0), NONE, NONE } },
    [BN_SND_TELEPORT]     = { 700, 210, { L(W_SINE, E_LIN, 0, 30, 650, 300, 1500, 14000, 0, 40), L(W_SQUARE, E_LIN, 0, 30, 650, 150, 750, 6000, 0, 20), NONE, NONE } },
    [BN_SND_SECRET]       = { 750, 220, { L(W_TRI, E_EXP, 0, 2, 200, 523, 523, 16000, 0, 0), L(W_TRI, E_EXP, 150, 2, 200, 659, 659, 16000, 0, 0), L(W_TRI, E_EXP, 300, 2, 200, 784, 784, 16000, 0, 0), L(W_TRI, E_EXP, 450, 2, 280, 1046, 1046, 16000, 0, 0) } },
    [BN_SND_LEVEL_DONE]   = { 1300, 230, { L(W_SQUARE, E_HOLD, 0, 5, 250, 392, 392, 10000, 0, 0), L(W_SQUARE, E_HOLD, 260, 5, 250, 523, 523, 10000, 0, 0), L(W_SQUARE, E_HOLD, 520, 5, 700, 659, 659, 10000, 0, 6), L(W_TRI, E_HOLD, 520, 5, 700, 330, 330, 12000, 0, 0) } },
    [BN_SND_TROOPER_ALERT]= { 350, 220, { L(W_SAW, E_HOLD, 0, 10, 140, 260, 300, 14000, 0, 5), L(W_SAW, E_EXP, 160, 10, 170, 300, 210, 14000, 0, 5), L(W_NOISE, E_EXP, 0, 5, 300, 0, 0, 5000, 3000, 0), NONE } },
    [BN_SND_TROOPER_PAIN] = { 220, 220, { L(W_SAW, E_EXP, 0, 5, 200, 230, 150, 15000, 0, 9), NONE, NONE, NONE } },
    [BN_SND_TROOPER_DIE]  = { 700, 230, { L(W_SAW, E_LIN, 0, 10, 680, 240, 70, 16000, 0, 12), L(W_NOISE, E_EXP, 0, 5, 300, 0, 0, 7000, 3500, 0), NONE, NONE } },
    [BN_SND_TROOPER_SHOT] = { 240, 210, { L(W_NOISE, E_EXP, 0, 1, 200, 0, 0, 28000, 9000, 0), L(W_SINE, E_EXP, 0, 2, 150, 140, 50, 24000, 0, 0), NONE, NONE } },
    [BN_SND_DRONE_ALERT]  = { 320, 200, { L(W_SQUARE, E_HOLD, 0, 2, 100, 1400, 1400, 9000, 0, 0), L(W_SQUARE, E_HOLD, 150, 2, 150, 1050, 1050, 9000, 0, 0), NONE, NONE } },
    [BN_SND_DRONE_DIE]    = { 800, 230, { L(W_NOISE, E_EXP, 0, 2, 780, 0, 0, 22000, 9000, 0), L(W_SQUARE, E_LIN, 0, 2, 500, 900, 80, 9000, 0, 30), NONE, NONE } },
    [BN_SND_DRONE_SHOT]   = { 280, 200, { L(W_SINE, E_EXP, 0, 1, 260, 1800, 400, 20000, 0, 0), L(W_SQUARE, E_EXP, 0, 1, 120, 900, 200, 6000, 0, 0), NONE, NONE } },
    [BN_SND_PLASMA_HIT]   = { 240, 190, { L(W_NOISE, E_EXP, 0, 1, 220, 0, 0, 18000, 16000, 0), L(W_SINE, E_EXP, 0, 1, 120, 600, 1200, 8000, 0, 0), NONE, NONE } },
    [BN_SND_GLASS]        = { 450, 200, { L(W_NOISE, E_EXP, 0, 1, 250, 0, 0, 22000, 26000, 0), L(W_SINE, E_EXP, 40, 1, 200, 3200, 3000, 9000, 0, 0), L(W_SINE, E_EXP, 120, 1, 250, 4100, 3900, 8000, 0, 0), NONE } },
    [BN_SND_QUAKE]        = { 1600, 240, { L(W_NOISE, E_HOLD, 0, 200, 1580, 0, 0, 26000, 1200, 0), L(W_SINE, E_HOLD, 0, 200, 1580, 45, 35, 20000, 0, 4), NONE, NONE } },
    [BN_SND_DEMOLISH]     = { 1500, 256, { L(W_NOISE, E_EXP, 0, 4, 1450, 0, 0, 32000, 3500, 0), L(W_SINE, E_EXP, 0, 4, 1000, 60, 25, 30000, 0, 0), L(W_NOISE, E_EXP, 300, 50, 900, 0, 0, 12000, 12000, 0), NONE } },
    [BN_SND_TRAIN]        = { 800, 200, { L(W_SQUARE, E_HOLD, 0, 20, 760, 233, 233, 9000, 0, 2), L(W_SQUARE, E_HOLD, 0, 20, 760, 294, 294, 9000, 0, 2), NONE, NONE } },
    [BN_SND_EMPTY]        = { 50, 160, { L(W_SQUARE, E_EXP, 0, 1, 30, 2000, 2000, 10000, 0, 0), NONE, NONE, NONE } },
    [BN_SND_STARTER]      = { 90, 190, { L(W_NOISE, E_EXP, 0, 1, 18, 0, 0, 26000, 28000, 0), L(W_SQUARE, E_EXP, 0, 1, 12, 2400, 1800, 9000, 0, 0), L(W_NOISE, E_EXP, 38, 1, 16, 0, 0, 17000, 22000, 0), NONE } },
    [BN_SND_TUBE_ON]      = { 320, 170, { L(W_SQUARE, E_EXP, 0, 1, 280, 100, 100, 9000, 0, 0), L(W_SINE, E_EXP, 0, 1, 200, 2300, 1900, 7000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 12000, 20000, 0), NONE } },
    /* шаги: глухой удар (шум через фильтр + низкий синус); металл — со звоном, дерево — стук, вода — плеск */
    [BN_SND_STEP]         = { 120, 150, { L(W_NOISE, E_EXP, 0, 1, 90, 0, 0, 30000, 3500, 0), L(W_SINE, E_EXP, 0, 1, 60, 110, 70, 20000, 0, 0), NONE, NONE } },
    [BN_SND_STEP2]        = { 120, 150, { L(W_NOISE, E_EXP, 0, 1, 85, 0, 0, 30000, 3000, 0), L(W_SINE, E_EXP, 0, 1, 60, 95, 65, 20000, 0, 0), NONE, NONE } },
    [BN_SND_STEP_METAL]   = { 180, 150, { L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 26000, 9000, 0), L(W_SINE, E_EXP, 0, 1, 170, 1250, 1180, 9000, 0, 0), L(W_SINE, E_EXP, 0, 1, 60, 120, 80, 16000, 0, 0), NONE } },
    [BN_SND_STEP_METAL2]  = { 180, 150, { L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 26000, 9000, 0), L(W_SINE, E_EXP, 0, 1, 170, 1080, 1020, 9000, 0, 0), L(W_SINE, E_EXP, 0, 1, 60, 110, 75, 16000, 0, 0), NONE } },
    [BN_SND_STEP_WOOD]    = { 140, 150, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 24000, 6000, 0), L(W_SINE, E_EXP, 0, 1, 110, 240, 180, 22000, 0, 0), NONE, NONE } },
    [BN_SND_STEP_WOOD2]   = { 140, 150, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 24000, 6000, 0), L(W_SINE, E_EXP, 0, 1, 110, 210, 160, 22000, 0, 0), NONE, NONE } },
    [BN_SND_STEP_WATER]   = { 220, 150, { L(W_NOISE, E_EXP, 0, 10, 200, 0, 0, 26000, 12000, 0), L(W_SINE, E_EXP, 0, 5, 120, 300, 180, 7000, 0, 0), NONE, NONE } },
    [BN_SND_STEP_WATER2]  = { 220, 150, { L(W_NOISE, E_EXP, 0, 10, 200, 0, 0, 26000, 10000, 0), L(W_SINE, E_EXP, 0, 5, 120, 260, 160, 7000, 0, 0), NONE, NONE } },
    [BN_SND_LAND]         = { 200, 180, { L(W_NOISE, E_EXP, 0, 1, 150, 0, 0, 32000, 2500, 0), L(W_SINE, E_EXP, 0, 1, 120, 90, 45, 28000, 0, 0), NONE, NONE } },
    /* оружие (DEVLOG #050): без пакета — синтезированные варианты выстрела, «хвосты», гильзы, попадания, свист */
    [BN_SND_PISTOL2]      = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 175, 0, 0, 30000, 13000, 0), L(W_SINE, E_EXP, 0, 2, 140, 170, 58, 26000, 0, 0), NONE, NONE } },
    [BN_SND_PISTOL3]      = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 185, 0, 0, 30000, 15000, 0), L(W_SINE, E_EXP, 0, 2, 140, 195, 62, 26000, 0, 0), NONE, NONE } },
    [BN_SND_PISTOL4]      = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 180, 0, 0, 30000, 14500, 0), L(W_SINE, E_EXP, 0, 2, 140, 185, 55, 26000, 0, 0), NONE, NONE } },
    [BN_SND_PISTOL_TAIL_IN]  = { 650, 150, { L(W_NOISE, E_EXP, 0, 15, 620, 0, 0, 16000, 3000, 0), L(W_SINE, E_EXP, 0, 10, 300, 90, 50, 9000, 0, 0), NONE, NONE } },
    [BN_SND_PISTOL_TAIL_OUT] = { 1100, 110, { L(W_NOISE, E_EXP, 0, 30, 1050, 0, 0, 14000, 1500, 0), L(W_NOISE, E_EXP, 200, 60, 700, 0, 0, 9000, 1100, 0), NONE, NONE } },
    [BN_SND_RIFLE2]       = { 240, 210, { L(W_NOISE, E_EXP, 0, 1, 195, 0, 0, 28000, 8500, 0), L(W_SINE, E_EXP, 0, 2, 150, 130, 48, 24000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE3]       = { 240, 210, { L(W_NOISE, E_EXP, 0, 1, 205, 0, 0, 28000, 9500, 0), L(W_SINE, E_EXP, 0, 2, 150, 150, 52, 24000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE4]       = { 240, 210, { L(W_NOISE, E_EXP, 0, 1, 200, 0, 0, 28000, 9000, 0), L(W_SINE, E_EXP, 0, 2, 150, 145, 45, 24000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE5]       = { 240, 210, { L(W_NOISE, E_EXP, 0, 1, 210, 0, 0, 28000, 8000, 0), L(W_SINE, E_EXP, 0, 2, 150, 135, 50, 24000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE_TAIL_IN]   = { 900, 200, { L(W_NOISE, E_EXP, 0, 15, 860, 0, 0, 18000, 2800, 0), L(W_SINE, E_EXP, 0, 10, 400, 80, 45, 10000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE_TAIL_IN2]  = { 900, 200, { L(W_NOISE, E_EXP, 0, 15, 840, 0, 0, 18000, 3200, 0), L(W_SINE, E_EXP, 0, 10, 380, 85, 42, 10000, 0, 0), NONE, NONE } },
    [BN_SND_RIFLE_TAIL_OUT]  = { 1500, 130, { L(W_NOISE, E_EXP, 0, 30, 1450, 0, 0, 15000, 1400, 0), L(W_NOISE, E_EXP, 250, 80, 1000, 0, 0, 9000, 1000, 0), NONE, NONE } },
    [BN_SND_RIFLE_TAIL_OUT2] = { 1500, 130, { L(W_NOISE, E_EXP, 0, 30, 1400, 0, 0, 15000, 1600, 0), L(W_NOISE, E_EXP, 300, 80, 1000, 0, 0, 9000, 1100, 0), NONE, NONE } },
    /* гильза: два-три звонких отскока; о металл — звонче и дольше */
    [BN_SND_SHELL]        = { 320, 90, { L(W_SINE, E_EXP, 0, 1, 70, 3900, 3800, 14000, 0, 0), L(W_SINE, E_EXP, 110, 1, 60, 4200, 4100, 9000, 0, 0), L(W_SINE, E_EXP, 200, 1, 50, 4000, 3950, 6000, 0, 0), NONE } },
    [BN_SND_SHELL2]       = { 300, 90, { L(W_SINE, E_EXP, 0, 1, 70, 4300, 4200, 14000, 0, 0), L(W_SINE, E_EXP, 95, 1, 60, 4500, 4400, 9000, 0, 0), L(W_SINE, E_EXP, 170, 1, 50, 4400, 4350, 5000, 0, 0), NONE } },
    [BN_SND_SHELL3]       = { 330, 90, { L(W_SINE, E_EXP, 0, 1, 80, 3600, 3550, 14000, 0, 0), L(W_SINE, E_EXP, 130, 1, 60, 3800, 3700, 8000, 0, 0), NONE, NONE } },
    [BN_SND_SHELL4]       = { 300, 90, { L(W_SINE, E_EXP, 0, 1, 70, 4100, 4000, 14000, 0, 0), L(W_SINE, E_EXP, 80, 1, 50, 4300, 4250, 9000, 0, 0), L(W_SINE, E_EXP, 150, 1, 60, 4200, 4150, 6000, 0, 0), NONE } },
    [BN_SND_SHELL_METAL]  = { 450, 95, { L(W_SINE, E_EXP, 0, 1, 220, 2900, 2880, 13000, 0, 0), L(W_SINE, E_EXP, 0, 1, 160, 6100, 6050, 6000, 0, 0), L(W_SINE, E_EXP, 150, 1, 200, 3000, 2980, 8000, 0, 0), NONE } },
    [BN_SND_SHELL_METAL2] = { 450, 95, { L(W_SINE, E_EXP, 0, 1, 220, 3200, 3180, 13000, 0, 0), L(W_SINE, E_EXP, 0, 1, 160, 6600, 6550, 6000, 0, 0), L(W_SINE, E_EXP, 130, 1, 200, 3300, 3280, 8000, 0, 0), NONE } },
    [BN_SND_SHELL_METAL3] = { 450, 95, { L(W_SINE, E_EXP, 0, 1, 220, 2700, 2690, 13000, 0, 0), L(W_SINE, E_EXP, 0, 1, 160, 5800, 5750, 6000, 0, 0), L(W_SINE, E_EXP, 170, 1, 200, 2800, 2790, 8000, 0, 0), NONE } },
    /* попадание: камень — сухой треск, металл — звон, дерево — стук, вода — плеск, тело — глухо, стекло — звон и хруст */
    [BN_SND_IMPACT]       = { 160, 170, { L(W_NOISE, E_EXP, 0, 1, 120, 0, 0, 28000, 16000, 0), L(W_SINE, E_EXP, 0, 1, 50, 320, 160, 12000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT2]      = { 160, 170, { L(W_NOISE, E_EXP, 0, 1, 110, 0, 0, 28000, 14000, 0), L(W_SINE, E_EXP, 0, 1, 50, 300, 150, 12000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT3]      = { 160, 170, { L(W_NOISE, E_EXP, 0, 1, 130, 0, 0, 28000, 18000, 0), L(W_SINE, E_EXP, 0, 1, 50, 340, 170, 12000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_METAL] = { 380, 160, { L(W_NOISE, E_EXP, 0, 1, 50, 0, 0, 22000, 20000, 0), L(W_SINE, E_EXP, 0, 1, 350, 1850, 1800, 14000, 0, 0), L(W_SINE, E_EXP, 0, 1, 250, 4300, 4250, 6000, 0, 0), NONE } },
    [BN_SND_IMPACT_METAL2]= { 380, 160, { L(W_NOISE, E_EXP, 0, 1, 50, 0, 0, 22000, 20000, 0), L(W_SINE, E_EXP, 0, 1, 350, 2050, 2000, 14000, 0, 0), L(W_SINE, E_EXP, 0, 1, 250, 4700, 4650, 6000, 0, 0), NONE } },
    [BN_SND_IMPACT_METAL3]= { 380, 160, { L(W_NOISE, E_EXP, 0, 1, 50, 0, 0, 22000, 20000, 0), L(W_SINE, E_EXP, 0, 1, 350, 1650, 1610, 14000, 0, 0), L(W_SINE, E_EXP, 0, 1, 250, 3900, 3850, 6000, 0, 0), NONE } },
    [BN_SND_IMPACT_WOOD]  = { 150, 160, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 22000, 7000, 0), L(W_SINE, E_EXP, 0, 1, 120, 420, 260, 20000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_WOOD2] = { 150, 160, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 22000, 6000, 0), L(W_SINE, E_EXP, 0, 1, 120, 380, 240, 20000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_WATER] = { 350, 150, { L(W_NOISE, E_EXP, 0, 5, 330, 0, 0, 24000, 9000, 0), L(W_SINE, E_EXP, 0, 3, 150, 600, 250, 8000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_WATER2]= { 350, 150, { L(W_NOISE, E_EXP, 0, 5, 320, 0, 0, 24000, 8000, 0), L(W_SINE, E_EXP, 0, 3, 150, 550, 230, 8000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_FLESH] = { 180, 150, { L(W_NOISE, E_EXP, 0, 2, 150, 0, 0, 30000, 3500, 0), L(W_SINE, E_EXP, 0, 2, 100, 140, 80, 18000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_FLESH2]= { 180, 150, { L(W_NOISE, E_EXP, 0, 2, 150, 0, 0, 30000, 3000, 0), L(W_SINE, E_EXP, 0, 2, 100, 125, 75, 18000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_FLESH3]= { 180, 150, { L(W_NOISE, E_EXP, 0, 2, 150, 0, 0, 30000, 4000, 0), L(W_SINE, E_EXP, 0, 2, 100, 155, 85, 18000, 0, 0), NONE, NONE } },
    [BN_SND_IMPACT_GLASS] = { 350, 140, { L(W_NOISE, E_EXP, 0, 1, 200, 0, 0, 20000, 26000, 0), L(W_SINE, E_EXP, 20, 1, 220, 3500, 3300, 9000, 0, 0), NONE, NONE } },
    [BN_SND_RICOCHET2]    = { 280, 140, { L(W_SINE, E_EXP, 0, 1, 270, 3000, 1300, 14000, 0, 70), L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 12000, 18000, 0), NONE, NONE } },
    [BN_SND_RICOCHET3]    = { 240, 140, { L(W_SINE, E_EXP, 0, 1, 230, 2300, 900, 14000, 0, 50), L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 12000, 18000, 0), NONE, NONE } },
    /* свист пули мимо: шум, нарастает и спадает, с падающим тоном */
    [BN_SND_WHIZ]         = { 200, 150, { L(W_NOISE, E_LIN, 0, 90, 190, 0, 0, 22000, 22000, 0), L(W_SINE, E_LIN, 0, 90, 190, 1700, 900, 7000, 0, 0), NONE, NONE } },
    [BN_SND_WHIZ2]        = { 200, 150, { L(W_NOISE, E_LIN, 0, 80, 190, 0, 0, 22000, 20000, 0), L(W_SINE, E_LIN, 0, 80, 190, 1900, 1000, 7000, 0, 0), NONE, NONE } },
    [BN_SND_WHIZ3]        = { 200, 150, { L(W_NOISE, E_LIN, 0, 100, 190, 0, 0, 22000, 24000, 0), L(W_SINE, E_LIN, 0, 100, 190, 1500, 800, 7000, 0, 0), NONE, NONE } },
    /* M15 (ADR-0023): запасные синтезированные звуки для пака ROOFRUN (без контента: --content none) */
    [BN_SND_PISTOL5]      = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 170, 0, 0, 30000, 13000, 0), L(W_SINE, E_EXP, 0, 2, 140, 170, 55, 26000, 0, 0), NONE, NONE } },
    [BN_SND_PISTOL6]      = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 190, 0, 0, 30000, 15000, 0), L(W_SINE, E_EXP, 0, 2, 140, 190, 65, 26000, 0, 0), NONE, NONE } },
    [BN_SND_MAG_OUT]      = { 130, 170, { L(W_SQUARE, E_EXP, 0, 1, 30, 900, 700, 10000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 12000, 9000, 0), NONE, NONE } },
    [BN_SND_MAG_IN]       = { 150, 190, { L(W_SQUARE, E_EXP, 0, 1, 25, 1100, 1000, 12000, 0, 0), L(W_NOISE, E_EXP, 30, 1, 60, 0, 0, 14000, 10000, 0), NONE, NONE } },
    [BN_SND_MAG_DROP]     = { 220, 140, { L(W_SINE, E_EXP, 0, 1, 150, 600, 420, 12000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 50, 0, 0, 10000, 7000, 0), NONE, NONE } },
    [BN_SND_SLIDE]        = { 200, 190, { L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 16000, 12000, 0), L(W_SQUARE, E_EXP, 90, 1, 30, 1300, 1250, 11000, 0, 0), NONE, NONE } },
    [BN_SND_SLIDE_RACK]   = { 260, 190, { L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 16000, 11000, 0), L(W_SQUARE, E_EXP, 130, 1, 30, 1200, 1150, 11000, 0, 0), NONE, NONE } },
    [BN_SND_DRY]          = { 60, 190, { L(W_SQUARE, E_EXP, 0, 1, 20, 1500, 1400, 12000, 0, 0), NONE, NONE, NONE } },
    [BN_SND_EQUIP]        = { 200, 140, { L(W_NOISE, E_LIN, 0, 60, 180, 0, 0, 10000, 7000, 0), L(W_SQUARE, E_EXP, 150, 1, 25, 1000, 950, 8000, 0, 0), NONE, NONE } },
    [BN_SND_KICK]         = { 230, 160, { L(W_NOISE, E_LIN, 0, 100, 210, 0, 0, 16000, 6000, 0), NONE, NONE, NONE } },
    [BN_SND_KICK_HIT]     = { 220, 230, { L(W_SINE, E_EXP, 0, 1, 190, 120, 60, 28000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 90, 0, 0, 22000, 3000, 0), NONE, NONE } },
    [BN_SND_SHOVE]        = { 190, 150, { L(W_NOISE, E_LIN, 0, 80, 170, 0, 0, 14000, 5000, 0), NONE, NONE, NONE } },
    [BN_SND_SHOVE_HIT]    = { 180, 210, { L(W_SINE, E_EXP, 0, 1, 150, 140, 70, 24000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 18000, 2500, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_IDLE]  = { 900, 160, { L(W_SAW, E_HOLD, 0, 200, 850, 78, 70, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 200, 850, 0, 0, 6000, 900, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_IDLE2] = { 1000, 160, { L(W_SAW, E_HOLD, 0, 250, 950, 70, 64, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 250, 950, 0, 0, 6000, 800, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_ALERT] = { 700, 200, { L(W_SAW, E_LIN, 0, 80, 650, 115, 90, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 80, 650, 0, 0, 9000, 1400, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_ALERT2]= { 750, 200, { L(W_SAW, E_LIN, 0, 90, 700, 105, 80, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 90, 700, 0, 0, 9000, 1300, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_ATTACK]= { 450, 210, { L(W_SAW, E_EXP, 0, 20, 420, 140, 90, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 20, 420, 0, 0, 10000, 1500, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_ATTACK2]={ 480, 210, { L(W_SAW, E_EXP, 0, 20, 450, 150, 95, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 20, 450, 0, 0, 10000, 1600, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_PAIN]  = { 400, 200, { L(W_SAW, E_EXP, 0, 10, 380, 200, 120, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 10, 300, 0, 0, 8000, 1800, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_PAIN2] = { 420, 200, { L(W_SAW, E_EXP, 0, 10, 400, 180, 110, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 10, 320, 0, 0, 8000, 1700, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_DIE]   = { 1000, 210, { L(W_SAW, E_LIN, 0, 50, 950, 130, 55, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 50, 900, 0, 0, 9000, 1200, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_DIE2]  = { 1100, 210, { L(W_SAW, E_LIN, 0, 60, 1050, 120, 50, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 60, 1000, 0, 0, 9000, 1100, 0), NONE, NONE } },
    [BN_SND_ZOMBIE_BITE]  = { 260, 200, { L(W_NOISE, E_EXP, 0, 1, 220, 0, 0, 22000, 4000, 0), L(W_SINE, E_EXP, 0, 1, 130, 200, 90, 16000, 0, 0), NONE, NONE } },
    /* M15.8: стволы пака (без пакета звуков — синтез в духе пистолета: короче и звонче у SMG, ниже у винтовок,
     * долгий и низкий у снайперской и дробовика) */
    [BN_SND_GUN_SMG]     = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 150, 0, 0, 30000, 16000, 0), L(W_SINE, E_EXP, 0, 2, 140, 220, 80, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SMG2]    = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 145, 0, 0, 30000, 15500, 0), L(W_SINE, E_EXP, 0, 2, 140, 210, 76, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SMG3]    = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 155, 0, 0, 30000, 16500, 0), L(W_SINE, E_EXP, 0, 2, 140, 230, 84, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_AR]      = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 200, 0, 0, 30000, 12000, 0), L(W_SINE, E_EXP, 0, 2, 150, 160, 55, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_AR2]     = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 195, 0, 0, 30000, 11500, 0), L(W_SINE, E_EXP, 0, 2, 150, 150, 52, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_AR3]     = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 205, 0, 0, 30000, 12500, 0), L(W_SINE, E_EXP, 0, 2, 150, 165, 57, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_KR]      = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 220, 0, 0, 30000, 10000, 0), L(W_SINE, E_EXP, 0, 2, 150, 140, 48, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_KR2]     = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 215, 0, 0, 30000, 9500, 0), L(W_SINE, E_EXP, 0, 2, 150, 135, 46, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_KR3]     = { 240, 230, { L(W_NOISE, E_EXP, 0, 1, 225, 0, 0, 30000, 10500, 0), L(W_SINE, E_EXP, 0, 2, 150, 145, 50, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SNIPER]  = { 420, 240, { L(W_NOISE, E_EXP, 0, 1, 380, 0, 0, 32000, 8000, 0), L(W_SINE, E_EXP, 0, 2, 260, 110, 40, 28000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SNIPER2] = { 420, 240, { L(W_NOISE, E_EXP, 0, 1, 370, 0, 0, 32000, 7600, 0), L(W_SINE, E_EXP, 0, 2, 260, 105, 38, 28000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SHOTGUN] = { 420, 240, { L(W_NOISE, E_EXP, 0, 1, 330, 0, 0, 32000, 6000, 0), L(W_SINE, E_EXP, 0, 2, 260, 90, 35, 28000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_SHOTGUN2] = { 420, 240, { L(W_NOISE, E_EXP, 0, 1, 320, 0, 0, 32000, 5600, 0), L(W_SINE, E_EXP, 0, 2, 260, 85, 33, 28000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_P19]     = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 175, 0, 0, 30000, 13500, 0), L(W_SINE, E_EXP, 0, 2, 140, 175, 58, 26000, 0, 0), NONE, NONE } },
    [BN_SND_GUN_P19_2]   = { 220, 230, { L(W_NOISE, E_EXP, 0, 1, 180, 0, 0, 30000, 14000, 0), L(W_SINE, E_EXP, 0, 2, 140, 180, 60, 26000, 0, 0), NONE, NONE } },
    [BN_SND_RMAG_OUT]    = { 130, 170, { L(W_SQUARE, E_EXP, 0, 1, 30, 700, 520, 10000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 12000, 9000, 0), NONE, NONE } },
    [BN_SND_RMAG_IN]     = { 150, 190, { L(W_SQUARE, E_EXP, 0, 1, 25, 850, 760, 12000, 0, 0), L(W_NOISE, E_EXP, 30, 1, 60, 0, 0, 14000, 10000, 0), NONE, NONE } },
    [BN_SND_RBOLT]       = { 220, 190, { L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 16000, 9000, 0), L(W_SQUARE, E_EXP, 100, 1, 30, 900, 860, 11000, 0, 0), NONE, NONE } },
    [BN_SND_RBOLT2]      = { 220, 190, { L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 16000, 9500, 0), L(W_SQUARE, E_EXP, 100, 1, 30, 950, 900, 11000, 0, 0), NONE, NONE } },
    [BN_SND_REQUIP]      = { 240, 150, { L(W_NOISE, E_LIN, 0, 80, 220, 0, 0, 11000, 6000, 0), L(W_SQUARE, E_EXP, 170, 1, 30, 800, 760, 9000, 0, 0), NONE, NONE } },
    [BN_SND_BATT_OUT]    = { 130, 170, { L(W_SQUARE, E_EXP, 0, 1, 30, 1300, 1100, 10000, 0, 0), L(W_NOISE, E_EXP, 0, 1, 70, 0, 0, 12000, 9000, 0), NONE, NONE } },
    [BN_SND_BATT_IN]     = { 150, 190, { L(W_SQUARE, E_EXP, 0, 1, 25, 1500, 1350, 12000, 0, 0), L(W_NOISE, E_EXP, 30, 1, 60, 0, 0, 14000, 10000, 0), NONE, NONE } },
    [BN_SND_SMG_ARM]     = { 260, 170, { L(W_SINE, E_LIN, 0, 20, 240, 600, 2400, 9000, 0, 0), NONE, NONE, NONE } },
    [BN_SND_SMG_CHARGE]  = { 400, 160, { L(W_SAW, E_LIN, 0, 30, 380, 300, 1800, 7000, 0, 0), L(W_NOISE, E_HOLD, 0, 30, 380, 0, 0, 3000, 9000, 0), NONE, NONE } },
    [BN_SND_PUMP_BACK]   = { 220, 190, { L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 16000, 7000, 0), L(W_SQUARE, E_EXP, 100, 1, 30, 520, 500, 11000, 0, 0), NONE, NONE } },
    [BN_SND_PUMP_FWD]    = { 220, 190, { L(W_NOISE, E_EXP, 0, 1, 80, 0, 0, 16000, 7500, 0), L(W_SQUARE, E_EXP, 100, 1, 30, 600, 580, 11000, 0, 0), NONE, NONE } },
    [BN_SND_SHELL_IN]    = { 150, 190, { L(W_SQUARE, E_EXP, 0, 1, 25, 700, 640, 12000, 0, 0), L(W_NOISE, E_EXP, 30, 1, 60, 0, 0, 14000, 10000, 0), NONE, NONE } },
    [BN_SND_SG_DRY]      = { 70, 190, { L(W_SQUARE, E_EXP, 0, 1, 25, 1100, 1000, 12000, 0, 0), NONE, NONE, NONE } },
    [BN_SND_GRENADE_PIN] = { 180, 170, { L(W_SQUARE, E_EXP, 0, 1, 30, 2400, 2200, 9000, 0, 0), L(W_NOISE, E_EXP, 40, 1, 90, 0, 0, 9000, 12000, 0), NONE, NONE } },
    /* DEVLOG #060: голоса видов зомби — те же рецепты, выше (бегун, спринтер) или ниже (солдат, тяжёлый) */
    [BN_SND_RUNNER_IDLE] = { 900, 160, { L(W_SAW, E_HOLD, 0, 200, 850, 89, 80, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 200, 850, 0, 0, 6000, 1035, 0), NONE, NONE } },
    [BN_SND_RUNNER_IDLE2] = { 1000, 160, { L(W_SAW, E_HOLD, 0, 250, 950, 80, 73, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 250, 950, 0, 0, 6000, 920, 0), NONE, NONE } },
    [BN_SND_RUNNER_ALERT] = { 700, 200, { L(W_SAW, E_LIN, 0, 80, 650, 132, 103, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 80, 650, 0, 0, 9000, 1610, 0), NONE, NONE } },
    [BN_SND_RUNNER_ALERT2] = { 750, 200, { L(W_SAW, E_LIN, 0, 90, 700, 120, 92, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 90, 700, 0, 0, 9000, 1495, 0), NONE, NONE } },
    [BN_SND_RUNNER_ATTACK] = { 450, 210, { L(W_SAW, E_EXP, 0, 20, 420, 161, 103, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 20, 420, 0, 0, 10000, 1725, 0), NONE, NONE } },
    [BN_SND_RUNNER_ATTACK2] = { 480, 210, { L(W_SAW, E_EXP, 0, 20, 450, 172, 109, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 20, 450, 0, 0, 10000, 1840, 0), NONE, NONE } },
    [BN_SND_RUNNER_PAIN] = { 400, 200, { L(W_SAW, E_EXP, 0, 10, 380, 230, 138, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 10, 300, 0, 0, 8000, 2070, 0), NONE, NONE } },
    [BN_SND_RUNNER_PAIN2] = { 420, 200, { L(W_SAW, E_EXP, 0, 10, 400, 207, 126, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 10, 320, 0, 0, 8000, 1955, 0), NONE, NONE } },
    [BN_SND_RUNNER_DIE] = { 1000, 210, { L(W_SAW, E_LIN, 0, 50, 950, 149, 63, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 50, 900, 0, 0, 9000, 1380, 0), NONE, NONE } },
    [BN_SND_RUNNER_DIE2] = { 1100, 210, { L(W_SAW, E_LIN, 0, 60, 1050, 138, 57, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 60, 1000, 0, 0, 9000, 1265, 0), NONE, NONE } },
    [BN_SND_SPRINTER_IDLE] = { 765, 160, { L(W_SAW, E_HOLD, 0, 170, 722, 128, 115, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 170, 722, 0, 0, 6000, 1485, 0), NONE, NONE } },
    [BN_SND_SPRINTER_IDLE2] = { 850, 160, { L(W_SAW, E_HOLD, 0, 212, 807, 115, 105, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 212, 807, 0, 0, 6000, 1320, 0), NONE, NONE } },
    [BN_SND_SPRINTER_ALERT] = { 595, 200, { L(W_SAW, E_LIN, 0, 68, 552, 189, 148, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 68, 552, 0, 0, 9000, 2310, 0), NONE, NONE } },
    [BN_SND_SPRINTER_ALERT2] = { 637, 200, { L(W_SAW, E_LIN, 0, 76, 595, 173, 132, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 76, 595, 0, 0, 9000, 2145, 0), NONE, NONE } },
    [BN_SND_SPRINTER_ATTACK] = { 382, 210, { L(W_SAW, E_EXP, 0, 17, 357, 231, 148, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 17, 357, 0, 0, 10000, 2475, 0), NONE, NONE } },
    [BN_SND_SPRINTER_ATTACK2] = { 408, 210, { L(W_SAW, E_EXP, 0, 17, 382, 247, 156, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 17, 382, 0, 0, 10000, 2640, 0), NONE, NONE } },
    [BN_SND_SPRINTER_PAIN] = { 340, 200, { L(W_SAW, E_EXP, 0, 8, 323, 330, 198, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 8, 255, 0, 0, 8000, 2970, 0), NONE, NONE } },
    [BN_SND_SPRINTER_PAIN2] = { 357, 200, { L(W_SAW, E_EXP, 0, 8, 340, 297, 181, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 8, 272, 0, 0, 8000, 2805, 0), NONE, NONE } },
    [BN_SND_SPRINTER_DIE] = { 850, 210, { L(W_SAW, E_LIN, 0, 42, 807, 214, 90, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 42, 765, 0, 0, 9000, 1980, 0), NONE, NONE } },
    [BN_SND_SPRINTER_DIE2] = { 935, 210, { L(W_SAW, E_LIN, 0, 51, 892, 198, 82, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 51, 850, 0, 0, 9000, 1815, 0), NONE, NONE } },
    [BN_SND_SOLDIER_IDLE] = { 945, 160, { L(W_SAW, E_HOLD, 0, 210, 892, 70, 63, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 210, 892, 0, 0, 6000, 810, 0), NONE, NONE } },
    [BN_SND_SOLDIER_IDLE2] = { 1050, 160, { L(W_SAW, E_HOLD, 0, 262, 997, 63, 57, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 262, 997, 0, 0, 6000, 720, 0), NONE, NONE } },
    [BN_SND_SOLDIER_ALERT] = { 735, 200, { L(W_SAW, E_LIN, 0, 84, 682, 103, 81, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 84, 682, 0, 0, 9000, 1260, 0), NONE, NONE } },
    [BN_SND_SOLDIER_ALERT2] = { 787, 200, { L(W_SAW, E_LIN, 0, 94, 735, 94, 72, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 94, 735, 0, 0, 9000, 1170, 0), NONE, NONE } },
    [BN_SND_SOLDIER_ATTACK] = { 472, 210, { L(W_SAW, E_EXP, 0, 21, 441, 126, 81, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 21, 441, 0, 0, 10000, 1350, 0), NONE, NONE } },
    [BN_SND_SOLDIER_ATTACK2] = { 504, 210, { L(W_SAW, E_EXP, 0, 21, 472, 135, 85, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 21, 472, 0, 0, 10000, 1440, 0), NONE, NONE } },
    [BN_SND_SOLDIER_PAIN] = { 420, 200, { L(W_SAW, E_EXP, 0, 10, 399, 180, 108, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 10, 315, 0, 0, 8000, 1620, 0), NONE, NONE } },
    [BN_SND_SOLDIER_PAIN2] = { 441, 200, { L(W_SAW, E_EXP, 0, 10, 420, 162, 99, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 10, 336, 0, 0, 8000, 1530, 0), NONE, NONE } },
    [BN_SND_SOLDIER_DIE] = { 1050, 210, { L(W_SAW, E_LIN, 0, 52, 997, 117, 49, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 52, 945, 0, 0, 9000, 1080, 0), NONE, NONE } },
    [BN_SND_SOLDIER_DIE2] = { 1155, 210, { L(W_SAW, E_LIN, 0, 63, 1102, 108, 45, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 63, 1050, 0, 0, 9000, 990, 0), NONE, NONE } },
    [BN_SND_BRUTE_IDLE] = { 1125, 160, { L(W_SAW, E_HOLD, 0, 250, 1062, 53, 47, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 250, 1062, 0, 0, 6000, 612, 0), NONE, NONE } },
    [BN_SND_BRUTE_IDLE2] = { 1250, 160, { L(W_SAW, E_HOLD, 0, 312, 1187, 47, 43, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 312, 1187, 0, 0, 6000, 544, 0), NONE, NONE } },
    [BN_SND_BRUTE_ALERT] = { 875, 200, { L(W_SAW, E_LIN, 0, 100, 812, 78, 61, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 100, 812, 0, 0, 9000, 952, 0), NONE, NONE } },
    [BN_SND_BRUTE_ALERT2] = { 937, 200, { L(W_SAW, E_LIN, 0, 112, 875, 71, 54, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 112, 875, 0, 0, 9000, 884, 0), NONE, NONE } },
    [BN_SND_BRUTE_ATTACK] = { 562, 210, { L(W_SAW, E_EXP, 0, 25, 525, 95, 61, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 25, 525, 0, 0, 10000, 1020, 0), NONE, NONE } },
    [BN_SND_BRUTE_ATTACK2] = { 600, 210, { L(W_SAW, E_EXP, 0, 25, 562, 102, 64, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 25, 562, 0, 0, 10000, 1088, 0), NONE, NONE } },
    [BN_SND_BRUTE_PAIN] = { 500, 200, { L(W_SAW, E_EXP, 0, 12, 475, 136, 81, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 12, 375, 0, 0, 8000, 1224, 0), NONE, NONE } },
    [BN_SND_BRUTE_PAIN2] = { 525, 200, { L(W_SAW, E_EXP, 0, 12, 500, 122, 74, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 12, 400, 0, 0, 8000, 1156, 0), NONE, NONE } },
    [BN_SND_BRUTE_DIE] = { 1250, 210, { L(W_SAW, E_LIN, 0, 62, 1187, 88, 37, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 62, 1125, 0, 0, 9000, 816, 0), NONE, NONE } },
    [BN_SND_BRUTE_DIE2] = { 1375, 210, { L(W_SAW, E_LIN, 0, 75, 1312, 81, 34, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 75, 1250, 0, 0, 9000, 748, 0), NONE, NONE } },
    /* DEVLOG #061: холодное оружие — свист (шум, полоса выше/ниже), тяжёлый замах, удар по телу (глухой удар и «мокрый»
     * шум), топор — ниже и тяжелее, блок — металлический звон */
    [BN_SND_BLADE_SWING]  = { 220, 150, { L(W_NOISE, E_LIN, 0, 90, 200, 0, 0, 14000, 7000, 0), NONE, NONE, NONE } },
    [BN_SND_BLADE_SWING2] = { 210, 150, { L(W_NOISE, E_LIN, 0, 80, 190, 0, 0, 14000, 8000, 0), NONE, NONE, NONE } },
    [BN_SND_BLADE_SWING3] = { 240, 150, { L(W_NOISE, E_LIN, 0, 100, 220, 0, 0, 14000, 6200, 0), NONE, NONE, NONE } },
    [BN_SND_BLADE_SWING4] = { 200, 150, { L(W_NOISE, E_LIN, 0, 70, 180, 0, 0, 14000, 8800, 0), NONE, NONE, NONE } },
    [BN_SND_BLADE_HEAVY]  = { 330, 180, { L(W_NOISE, E_LIN, 0, 160, 310, 0, 0, 18000, 4200, 0), NONE, NONE, NONE } },
    [BN_SND_MACHETE_HIT]  = { 200, 220, { L(W_NOISE, E_EXP, 0, 1, 170, 0, 0, 28000, 4200, 0), L(W_SINE, E_EXP, 0, 1, 110, 170, 90, 18000, 0, 0), NONE, NONE } },
    [BN_SND_MACHETE_HIT2] = { 210, 220, { L(W_NOISE, E_EXP, 0, 1, 180, 0, 0, 28000, 3800, 0), L(W_SINE, E_EXP, 0, 1, 120, 160, 85, 18000, 0, 0), NONE, NONE } },
    [BN_SND_MACHETE_HIT3] = { 190, 220, { L(W_NOISE, E_EXP, 0, 1, 160, 0, 0, 28000, 4600, 0), L(W_SINE, E_EXP, 0, 1, 100, 180, 95, 18000, 0, 0), NONE, NONE } },
    [BN_SND_MACHETE_HIT4] = { 220, 220, { L(W_NOISE, E_EXP, 0, 1, 190, 0, 0, 28000, 3500, 0), L(W_SINE, E_EXP, 0, 1, 130, 150, 80, 18000, 0, 0), NONE, NONE } },
    [BN_SND_AXE_HIT]      = { 280, 240, { L(W_NOISE, E_EXP, 0, 1, 230, 0, 0, 30000, 2600, 0), L(W_SINE, E_EXP, 0, 1, 180, 110, 55, 26000, 0, 0), NONE, NONE } },
    [BN_SND_AXE_HIT2]     = { 290, 240, { L(W_NOISE, E_EXP, 0, 1, 240, 0, 0, 30000, 2300, 0), L(W_SINE, E_EXP, 0, 1, 190, 100, 50, 26000, 0, 0), NONE, NONE } },
    [BN_SND_AXE_HIT3]     = { 270, 240, { L(W_NOISE, E_EXP, 0, 1, 220, 0, 0, 30000, 2900, 0), L(W_SINE, E_EXP, 0, 1, 170, 120, 60, 26000, 0, 0), NONE, NONE } },
    [BN_SND_AXE_HIT4]     = { 300, 240, { L(W_NOISE, E_EXP, 0, 1, 250, 0, 0, 30000, 2100, 0), L(W_SINE, E_EXP, 0, 1, 200, 95, 48, 26000, 0, 0), NONE, NONE } },
    [BN_SND_BLOCK]        = { 420, 200, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 22000, 16000, 0), L(W_SINE, E_EXP, 0, 1, 400, 1450, 1420, 15000, 0, 0), L(W_SINE, E_EXP, 0, 1, 300, 3700, 3650, 7000, 0, 0), NONE } },
    [BN_SND_BLOCK2]       = { 400, 200, { L(W_NOISE, E_EXP, 0, 1, 60, 0, 0, 22000, 15000, 0), L(W_SINE, E_EXP, 0, 1, 380, 1250, 1230, 15000, 0, 0), L(W_SINE, E_EXP, 0, 1, 280, 3300, 3270, 7000, 0, 0), NONE } },
    /* DEVLOG #062: ползун (OldWoman) — рецепты зомби выше на 45 % и на 10 % длиннее */
    [BN_SND_CRAWLER_IDLE] = { 990, 160, { L(W_SAW, E_HOLD, 0, 220, 935, 113, 101, 9000, 0, 3), L(W_NOISE, E_HOLD, 0, 220, 935, 0, 0, 6000, 1305, 0), NONE, NONE } },
    [BN_SND_CRAWLER_IDLE2] = { 1100, 160, { L(W_SAW, E_HOLD, 0, 275, 1045, 101, 92, 9000, 0, 4), L(W_NOISE, E_HOLD, 0, 275, 1045, 0, 0, 6000, 1160, 0), NONE, NONE } },
    [BN_SND_CRAWLER_ALERT] = { 770, 200, { L(W_SAW, E_LIN, 0, 88, 715, 166, 130, 14000, 0, 5), L(W_NOISE, E_LIN, 0, 88, 715, 0, 0, 9000, 2030, 0), NONE, NONE } },
    [BN_SND_CRAWLER_ALERT2] = { 825, 200, { L(W_SAW, E_LIN, 0, 99, 770, 152, 116, 14000, 0, 6), L(W_NOISE, E_LIN, 0, 99, 770, 0, 0, 9000, 1885, 0), NONE, NONE } },
    [BN_SND_CRAWLER_ATTACK] = { 495, 210, { L(W_SAW, E_EXP, 0, 22, 462, 203, 130, 16000, 0, 4), L(W_NOISE, E_EXP, 0, 22, 462, 0, 0, 10000, 2175, 0), NONE, NONE } },
    [BN_SND_CRAWLER_ATTACK2] = { 528, 210, { L(W_SAW, E_EXP, 0, 22, 495, 217, 137, 16000, 0, 5), L(W_NOISE, E_EXP, 0, 22, 495, 0, 0, 10000, 2320, 0), NONE, NONE } },
    [BN_SND_CRAWLER_PAIN] = { 440, 200, { L(W_SAW, E_EXP, 0, 11, 418, 290, 174, 15000, 0, 3), L(W_NOISE, E_EXP, 0, 11, 330, 0, 0, 8000, 2610, 0), NONE, NONE } },
    [BN_SND_CRAWLER_PAIN2] = { 462, 200, { L(W_SAW, E_EXP, 0, 11, 440, 261, 159, 15000, 0, 4), L(W_NOISE, E_EXP, 0, 11, 352, 0, 0, 8000, 2465, 0), NONE, NONE } },
    [BN_SND_CRAWLER_DIE] = { 1100, 210, { L(W_SAW, E_LIN, 0, 55, 1045, 188, 79, 16000, 0, 3), L(W_NOISE, E_LIN, 0, 55, 990, 0, 0, 9000, 1740, 0), NONE, NONE } },
    [BN_SND_CRAWLER_DIE2] = { 1210, 210, { L(W_SAW, E_LIN, 0, 66, 1155, 174, 72, 16000, 0, 4), L(W_NOISE, E_LIN, 0, 66, 1100, 0, 0, 9000, 1595, 0), NONE, NONE } },
    [BN_SND_HUM]          = { 1600, 160, { L(W_SINE, E_HOLD, 0, 400, 1580, 60, 60, 16000, 0, 1), L(W_SINE, E_HOLD, 0, 400, 1580, 120, 121, 9000, 0, 0), L(W_NOISE, E_HOLD, 0, 400, 1580, 0, 0, 4000, 900, 0), NONE } },
};

static int32_t tri(uint32_t ph)
{
    const int32_t x = (int32_t)(ph >> 16);                 /* 0..65535 */
    return x < 32768 ? (x * 2 - 32768) : (98303 - x * 2);
}

static void render_layer(const layer *l, int16_t *buf, int32_t n, int32_t *acc, uint32_t *noise)
{
    if (l->amp == 0 || l->dur <= 0) return;
    const int32_t s0 = l->start * BN_SFX_RATE / 1000, sn = l->dur * BN_SFX_RATE / 1000, sa = l->att * BN_SFX_RATE / 1000 + 1;
    uint32_t ph = 0;
    int32_t lp = 0;
    (void)buf;
    for (int32_t i = 0; i < sn && s0 + i < n; ++i) {
        /* частота: линейно f0 → f1, вибрато 6 Гц */
        int64_t f = l->f0 + (int64_t)(l->f1 - l->f0) * i / sn;
        if (l->vib) f += (int64_t)l->vib * bn_sin((bn_angle)((uint64_t)i * 6 * 4294967296u / BN_SFX_RATE)) / (1 << 30);
        ph += (uint32_t)((uint64_t)(f < 1 ? 1 : f) * 4294967296u / BN_SFX_RATE);
        int32_t s;
        switch (l->wave) {
        case W_SINE:   s = bn_sin(ph) >> 15; break;
        case W_SQUARE: s = (ph < 0x80000000u) ? 24000 : -24000; break;
        case W_SAW:    s = (int32_t)(ph >> 16) - 32768; break;
        case W_TRI:    s = tri(ph); break;
        default:
            *noise = *noise * 1664525u + 1013904223u;
            s = (int32_t)(*noise >> 16) - 32768;
            break;
        }
        if (l->lp) { lp += (int32_t)(((int64_t)(s - lp) * l->lp) >> 15); s = lp; }
        /* огибающая, Q15 */
        int32_t e;
        if (i < sa) e = (int32_t)((int64_t)i * 32767 / sa);
        else {
            const int32_t rest = sn - sa, k = i - sa;           /* 0..rest */
            const int32_t x = rest > 0 ? (int32_t)((int64_t)(rest - k) * 32767 / rest) : 0;   /* 1 → 0 */
            if (l->env == E_EXP) e = (int32_t)((int64_t)x * x >> 15);
            else if (l->env == E_HOLD) e = k < rest * 4 / 5 ? 32767 : (int32_t)((int64_t)(rest - k) * 32767 / (rest / 5 + 1));
            else e = x;
        }
        acc[s0 + i] += (int32_t)(((int64_t)s * e >> 15) * l->amp >> 15);
    }
}

int bn_soundbank_make(bn_soundbank *b)
{
    memset(b, 0, sizeof *b);
    int32_t total = 0;
    for (int32_t k = 0; k < BN_SND_COUNT; ++k) total += k_sfx[k].len_ms * BN_SFX_RATE / 1000 + 1;
    b->storage = (int16_t *)calloc((size_t)total, sizeof(int16_t));
    int32_t *acc = (int32_t *)malloc(sizeof(int32_t) * (size_t)(2 * BN_SFX_RATE));
    if (!b->storage || !acc) { free(acc); bn_soundbank_free(b); return -1; }
    int32_t at = 0;
    uint32_t noise = 0x5eed1234u;
    for (int32_t k = 0; k < BN_SND_COUNT; ++k) {
        const sfx_def *d = &k_sfx[k];
        int32_t n = d->len_ms * BN_SFX_RATE / 1000 + 1;
        if (n > 2 * BN_SFX_RATE) n = 2 * BN_SFX_RATE;
        memset(acc, 0, sizeof(int32_t) * (size_t)n);
        for (int32_t li = 0; li < 4; ++li) render_layer(&d->l[li], NULL, n, acc, &noise);
        int16_t *out = b->storage + at;
        for (int32_t i = 0; i < n; ++i) out[i] = (int16_t)(acc[i] > 32767 ? 32767 : (acc[i] < -32768 ? -32768 : acc[i]));
        b->sfx[k].data = out;
        b->sfx[k].len = n;
        b->sfx[k].volume = d->volume;
        at += n;
    }
    b->total = at;
    free(acc);
    return 0;
}

void bn_soundbank_free(bn_soundbank *b)
{
    bn_soundbank_clear_packs(b);
    free(b->storage);
    memset(b, 0, sizeof *b);
}

uint64_t bn_soundbank_hash(const bn_soundbank *b)
{
    uint64_t h = BN_HASH_INIT;
    for (int32_t k = 0; k < BN_SND_COUNT; ++k) {
        h = bn_hash_u32(h, (uint32_t)b->sfx[k].len);
        for (int32_t i = 0; i < b->sfx[k].len; ++i) h = bn_hash_u32(h, (uint32_t)(uint16_t)b->sfx[k].data[i]);
    }
    return h;
}
