/*
 * bn_walk.h — бот-проходчик для приёмки M5 («уровень проходится от старта до выхода»).
 *
 * Бот идёт по маршруту из шагов (дойти, нажать USE, подождать, нырнуть, всплыть, дойти до
 * телепорта) и по пути стреляет из пистолета в каждого видимого бодрствующего врага
 * (автоприцел по высоте делает игра). Застрял — шаг в сторону. Бот читает состояние игры
 * (это тест, ему можно), но управляет игроком только через bn_input — поэтому его ввод
 * записывается в демо и повторяется побайтно (ADR-0007).
 */
#ifndef BN_WALK_H
#define BN_WALK_H

#include <stdint.h>
#include "bn_sim.h"
#include "bn_demo.h"

enum { BN_WALK_GOTO = 0, BN_WALK_USE, BN_WALK_WAIT, BN_WALK_DIVE, BN_WALK_SURFACE, BN_WALK_GOTO_TP, BN_WALK_END };

typedef struct {
    uint8_t op;
    int32_t x, y;           /* точка (GOTO, GOTO_TP) */
    int32_t arg;            /* угол Build (USE), тики (WAIT) */
} bn_walk_step;

typedef struct {
    const bn_walk_step *steps;
    int32_t  nsteps, cur;
    int32_t  timer;
    int32_t  stuck_ticks, strafe;
    int64_t  last_x, last_y;
    uint32_t tp0;
    uint32_t prev_buttons;
    int32_t  failed;        /* шаг не выполнен за отведённое время */
} bn_walker;

typedef struct {
    uint32_t ticks;
    int32_t  level_done, dead, step, failed;
    int32_t  kills, kills_total, health, secrets;
} bn_walk_result;

/* Маршрут прохождения карты «вертикального среза» (BN_TESTMAP_SLICE). */
const bn_walk_step *bn_walk_route_slice(int32_t *n);

void bn_walker_init(bn_walker *wk, const bn_walk_step *steps, int32_t n);
/* Ввод игрока p на этот тик. */
void bn_walker_input(bn_walker *wk, const bn_sim_state *s, int32_t p, bn_input *out);

/* Пройти карту map ботом (на копии карты): до выхода, смерти, сбоя маршрута или max_ticks.
 * Ввод — в rec (может быть NULL), хэши по тикам — в per_tick (может быть NULL). Возвращает
 * свёртку хэшей по тикам. */
uint64_t bn_walkthrough_run(bn_sim_state *s, const bn_world *map, uint64_t seed, uint32_t max_ticks,
                            bn_demo *rec, uint64_t *per_tick, bn_walk_result *res);

#endif /* BN_WALK_H */
