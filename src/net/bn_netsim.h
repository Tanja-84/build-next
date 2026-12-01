/*
 * bn_netsim.h — имитатор сети для тестов (M10, ADR-0015): датаграммы между узлами с задержкой,
 * разбросом, потерями, дублями и перестановками. Всё — от своего ГПСЧ и времени, которое передаёт
 * тест, поэтому любой сетевой сценарий повторяется точно (и одинаково на native и wasm).
 */
#ifndef BN_NETSIM_H
#define BN_NETSIM_H

#include <stddef.h>
#include <stdint.h>
#include "core/bn_rng.h"
#include "bn_net.h"

#define BN_NETSIM_NODES 16

typedef struct {
    uint32_t deliver_ms, seq;
    int16_t  from, to;
    uint16_t len;
    uint8_t  data[BN_NET_MAX_PACKET];
} bn_netsim_pkt;

typedef struct {
    bn_rng   rng;
    int32_t  lat_ms[BN_NETSIM_NODES];      /* задержка в одну сторону до узла и от него (половина пути) */
    int32_t  jitter_ms[BN_NETSIM_NODES];   /* + случайно 0..jitter */
    int32_t  loss_pm[BN_NETSIM_NODES];     /* потери, промилле (на отправке и на приёме узла) */
    int32_t  dup_pm;                       /* дубли, промилле */
    int32_t  down[BN_NETSIM_NODES];        /* узел молчит и не слышит (обрыв) */
    bn_netsim_pkt *q;
    int32_t  n, cap;
    uint32_t seq;
    uint32_t sent, lost, dups, delivered;
} bn_netsim;

/* cap — сколько пакетов может быть в пути. 0 — успех. */
int  bn_netsim_init(bn_netsim *ns, uint64_t seed, int32_t cap);
void bn_netsim_free(bn_netsim *ns);
/* Задержка пути from → to: lat[from] + lat[to] + случайно 0..(jitter[from] + jitter[to]). */
void bn_netsim_send(bn_netsim *ns, uint32_t now_ms, int32_t from, int32_t to, const uint8_t *data, size_t len);
/* Следующая датаграмма для узла to, пришедшая к now_ms (самая ранняя): длина, *from; 0 — нет. */
size_t bn_netsim_recv(bn_netsim *ns, uint32_t now_ms, int32_t to, int32_t *from, uint8_t out[BN_NET_MAX_PACKET]);

#endif /* BN_NETSIM_H */
