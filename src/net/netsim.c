/*
 * netsim.c — имитатор сети (см. bn_netsim.h).
 */
#include "bn_netsim.h"
#include <stdlib.h>
#include <string.h>

int bn_netsim_init(bn_netsim *ns, uint64_t seed, int32_t cap)
{
    memset(ns, 0, sizeof *ns);
    bn_rng_seed(&ns->rng, seed, 0x6e6574u);
    ns->q = (bn_netsim_pkt *)malloc((size_t)cap * sizeof(bn_netsim_pkt));
    if (!ns->q) return -1;
    ns->cap = cap;
    return 0;
}

void bn_netsim_free(bn_netsim *ns)
{
    free(ns->q);
    ns->q = NULL;
    ns->n = ns->cap = 0;
}

static int32_t node_ok(int32_t i) { return i >= 0 && i < BN_NETSIM_NODES; }

static void enqueue(bn_netsim *ns, uint32_t now_ms, int32_t from, int32_t to, const uint8_t *data, size_t len)
{
    if (ns->n >= ns->cap) { ns->lost++; return; }               /* очередь полна — как переполненный буфер */
    const int32_t jit = ns->jitter_ms[from] + ns->jitter_ms[to];
    bn_netsim_pkt *p = &ns->q[ns->n++];
    p->deliver_ms = now_ms + (uint32_t)(ns->lat_ms[from] + ns->lat_ms[to]) +
                    (jit > 0 ? bn_rng_below(&ns->rng, (uint32_t)jit + 1u) : 0u);
    p->seq  = ns->seq++;
    p->from = (int16_t)from;
    p->to   = (int16_t)to;
    p->len  = (uint16_t)len;
    memcpy(p->data, data, len);
}

void bn_netsim_send(bn_netsim *ns, uint32_t now_ms, int32_t from, int32_t to, const uint8_t *data, size_t len)
{
    if (!node_ok(from) || !node_ok(to) || len > BN_NET_MAX_PACKET) return;
    ns->sent++;
    if (ns->down[from] || ns->down[to]) { ns->lost++; return; }
    const int32_t loss = ns->loss_pm[from] + ns->loss_pm[to];
    if (loss > 0 && (int32_t)bn_rng_below(&ns->rng, 1000u) < loss) { ns->lost++; return; }
    enqueue(ns, now_ms, from, to, data, len);
    if (ns->dup_pm > 0 && (int32_t)bn_rng_below(&ns->rng, 1000u) < ns->dup_pm) {
        ns->dups++;
        enqueue(ns, now_ms, from, to, data, len);
    }
}

size_t bn_netsim_recv(bn_netsim *ns, uint32_t now_ms, int32_t to, int32_t *from, uint8_t out[BN_NET_MAX_PACKET])
{
    int32_t best = -1;
    for (int32_t i = 0; i < ns->n; ++i) {
        const bn_netsim_pkt *p = &ns->q[i];
        if (p->to != to || (int32_t)(now_ms - p->deliver_ms) < 0) continue;
        if (best < 0 || p->deliver_ms < ns->q[best].deliver_ms ||
            (p->deliver_ms == ns->q[best].deliver_ms && p->seq < ns->q[best].seq)) best = i;
    }
    if (best < 0) return 0;
    const bn_netsim_pkt *p = &ns->q[best];
    const size_t len = p->len;
    *from = p->from;
    memcpy(out, p->data, len);
    ns->q[best] = ns->q[--ns->n];
    if (ns->down[to]) { ns->lost++; return 0; }
    ns->delivered++;
    return len;
}
