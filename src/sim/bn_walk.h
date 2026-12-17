/*
 * bn_walk.h — бот-проходчик для приёмки M5 («уровень проходится от старта до выхода»).
 *
 * Бот идёт по маршруту из шагов (дойти, нажать USE, подождать, нырнуть, всплыть, дойти до
 * телепорта) и по пути стреляет в каждого видимого бодрствующего врага, наклоняя взгляд на него
 * (DEVLOG #066: автоприцела по высоте больше нет). Застрял — шаг в сторону. Бот читает состояние игры
 * (это тест, ему можно), но управляет игроком только через bn_input — поэтому его ввод
 * записывается в демо и повторяется побайтно (ADR-0007).
 *
 * DEVLOG #066 (автор: «не спешил там, где много врагов… подбирая и используя каждое новое оружие… плавненько, как
 * игрок… выцеливал в голову»): маршрут с шагом BN_WALK_CAREFUL — осторожный бот. Поворот и наклон взгляда — плавно
 * (за тик не больше нескольких градусов, у цели — мельче), разгон и торможение — плавно, по маршруту — шагом, а не
 * бегом; видит врага — стоит и стреляет, только когда прицел лёг на него (автоприцела в игре больше нет): в голову,
 * а если её не видно — в грудь, живот или ноги; врагов рядом несколько или кто-то проснулся — идёт медленнее, после
 * боя осматривается и перезаряжается. Видит ствол (или патроны к своему, или аптечку, когда ранен) — идёт и берёт,
 * новый ствол — его основное оружие (ракетница — только издали, гранаты — на средней дистанции). Без шага CAREFUL
 * (экскурсия по порталам) — прежний бот.
 *
 * M8 (ADR-0009): на картах с порталами точка шага задаётся в пространстве своего сектора, а бот
 * идёт к её видимому положению — ближайшему по числу переходов (обычные стены и порталы); враг
 * для стрельбы — тоже по видимому положению. На картах без порталов всё как раньше.
 */
#ifndef BN_WALK_H
#define BN_WALK_H

#include <stdint.h>
#include "bn_sim.h"
#include "bn_demo.h"

enum { BN_WALK_GOTO = 0, BN_WALK_USE, BN_WALK_WAIT, BN_WALK_DIVE, BN_WALK_SURFACE, BN_WALK_GOTO_TP, BN_WALK_END,
       BN_WALK_CAREFUL };      /* DEVLOG #066: первым шагом — осторожный бот (bn_walker.careful) */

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
    /* DEVLOG #066: осторожный бот (маршрут начинается шагом BN_WALK_CAREFUL) */
    int32_t  careful;
    int32_t  speed;         /* fvel сейчас: разгон и торможение плавные */
    int32_t  quiet;         /* тиков без видимого врага */
    int32_t  look_x, look_y;            /* где враг был виден последним (осмотреться туда) */
    uint32_t weapons;       /* маска оружия на прошлом тике: новое — подобрано */
    int32_t  nrecent;
    int8_t   recent[16];    /* оружие от нового к старому: им и стреляет */
    int32_t  item, item_pic, item_t;    /* предмет, за которым пошёл (спрайт, его тайл, тиков), −1 — нет */
    int32_t  nskip;
    int32_t  skip[16];      /* предметы, до которых не дойти (спрайты) */
    int32_t  scan;          /* тики до следующего осмотра предметов */
    int32_t  ret, ret_x, ret_y;         /* после предмета — назад на маршрут, в точку, откуда свернул */
    int32_t  back, back_x, back_y;      /* бой или уклонение увели в сторону и к точке не пройти — сначала на прежнюю;
                                         * DEVLOG #067: 2 — обход угла проёма (снимается только по прибытии) */
    int32_t  back_t;                    /* тиков на обходе (больше 180 — бросить) */
    int32_t  door_t;                    /* DEVLOG #067: открыл дверь — столько тиков ещё осторожно (за ней неизвестное) */
    int32_t  inited;
} bn_walker;

typedef struct {
    uint32_t ticks;
    int32_t  level_done, dead, step, failed;
    int32_t  kills, kills_total, health, secrets;
    int32_t  route_done;    /* M8: бот дошёл до шага END (маршрут без выхода с уровня) */
} bn_walk_result;

/* Маршрут прохождения карты «вертикального среза» (BN_TESTMAP_SLICE). */
const bn_walk_step *bn_walk_route_slice(int32_t *n);
/* M8: экскурсия по карте порталов (BN_TESTMAP_PORTALS): будка и зал L, петля «три поворота»,
 * пандусы на третий этаж, прыжок в атриум, бассейн (нырнуть, всплыть). */
const bn_walk_step *bn_walk_route_portals(int32_t *n);
/* 1 — шаги маршрута кончились (текущий — END или за концом). */
int bn_walker_route_done(const bn_walker *wk);

void bn_walker_init(bn_walker *wk, const bn_walk_step *steps, int32_t n);
/* DEVLOG #066: бот подхватывает игру с места игрока p (после bn_walker_init): шаг маршрута — по видимым точкам. */
void bn_walker_resume(bn_walker *wk, const bn_sim_state *s, int32_t p);
/* Ввод игрока p на этот тик. */
void bn_walker_input(bn_walker *wk, const bn_sim_state *s, int32_t p, bn_input *out);

/* Пройти карту map ботом (на копии карты): до выхода, смерти, сбоя маршрута или max_ticks.
 * Ввод — в rec (может быть NULL), хэши по тикам — в per_tick (может быть NULL). Возвращает
 * свёртку хэшей по тикам. */
uint64_t bn_walkthrough_run(bn_sim_state *s, const bn_world *map, uint64_t seed, uint32_t max_ticks,
                            bn_demo *rec, uint64_t *per_tick, bn_walk_result *res);

/* То же по своему маршруту; ещё и до конца маршрута (шаг END). check (может быть NULL) —
 * после каждого тика, как в bn_replay_record_bots. */
uint64_t bn_walkthrough_route(bn_sim_state *s, const bn_world *map, const bn_walk_step *route, int32_t n, uint64_t seed,
                              uint32_t max_ticks, bn_demo *rec, uint64_t *per_tick, bn_walk_result *res,
                              bn_replay_check_fn check, void *ctx);

#endif /* BN_WALK_H */
