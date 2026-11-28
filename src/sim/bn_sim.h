/*
 * bn_sim.h — состояние и шаг симуляции.
 *
 * Правила (HANDBOOK §6, ADR-0002): только целые числа, никаких системных часов,
 * ввод приходит параметром, ГПСЧ входит в состояние. Всё состояние — один блок,
 * поэтому его можно хэшировать, сохранять и сравнивать между native и wasm.
 *
 * M0: мира ещё нет, есть счётчик тиков, ГПСЧ и свёртка ввода. Этого достаточно,
 * чтобы проверить цикл, детерминизм и replay-хэш.
 */
#ifndef BN_SIM_H
#define BN_SIM_H

#include <stdint.h>
#include "bn_input.h"
#include "core/bn_rng.h"
#include "core/bn_clock.h"

#define BN_MAX_PLAYERS 8

typedef struct {
    uint32_t tick;            /* номер выполненного шага, 60 в секунду */
    uint32_t nplayers;
    bn_rng   rng;
    uint64_t input_digest;    /* свёртка всего ввода с начала сессии */
    uint32_t last_roll;       /* последнее значение ГПСЧ (чтобы ГПСЧ реально работал) */
} bn_sim_state;

void     bn_sim_init(bn_sim_state *s, uint64_t seed, uint32_t nplayers);
void     bn_sim_tick(bn_sim_state *s, const bn_input inputs[BN_MAX_PLAYERS]);
uint64_t bn_sim_hash(const bn_sim_state *s);

/* Время симуляции в «часах» движка (120 Гц), для таймеров в стиле Build. */
static inline uint32_t bn_sim_clock(const bn_sim_state *s) { return s->tick * (uint32_t)BN_CLOCKS_PER_TICK; }

#endif /* BN_SIM_H */
