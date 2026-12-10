/*
 * net_app.c — сеть в приложении: узлы в процессе через имитатор (см. net_app.h).
 */
#include "net_app.h"
#include "bn_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "net_wsc.h"

static uint8_t g_buf[BN_NET_MAX_PACKET];

int bn_netapp_restart_due(const bn_sim_state *s, const bn_input in[BN_MAX_PLAYERS])
{
    if (!s->world) return 0;
    if (s->game.restart) return 1;
    if (s->game.level_done && s->tick > s->game.level_done + 60u)
        for (uint32_t p = 0; p < s->nplayers; ++p)
            if (in[p].buttons & BN_BTN_USE) return 1;
    return 0;
}

void bn_netapp_restart_sim(bn_sim_state *s, bn_world *w, const bn_world *map, uint64_t seed, uint32_t nplayers)
{
    bn_world_copy(w, map);
    bn_sim_init(s, seed, nplayers);
    bn_sim_attach_world(s, w, NULL);
}

void bn_netapp_components(const bn_sim_state *s, uint64_t out[BN_NETAPP_COMP])
{
    uint64_t h = bn_hash_u32(BN_HASH_INIT, s->tick);
    h = bn_hash_u32(h, s->nplayers);
    h = bn_hash_u64(h, s->rng.state);
    out[0] = bn_hash_u64(h, s->rng.inc);
    out[1] = bn_hash_u32(bn_hash_u64(BN_HASH_INIT, s->input_digest), s->last_roll);
    h = BN_HASH_INIT;
    for (uint32_t p = 0; p < s->nplayers; ++p) h = bn_player_hash(h, &s->players[p]);
    out[2] = h;
    out[3] = s->world ? bn_game_hash(BN_HASH_INIT, &s->game) : 0;
    out[4] = s->world ? bn_world_hash(BN_HASH_INIT, s->world) : 0;
    out[5] = bn_sim_hash(s);
}

void bn_netapp_remember(bn_netnode *n, uint32_t tick, const bn_sim_state *s)
{
    const uint32_t i = (tick / n->net.cfg.hash_every) % BN_NET_HASH_RING;
    bn_netapp_components(s, n->comp[i]);
    n->comp_tick[i] = tick;
}

void bn_netapp_dump(bn_netnode *n, const bn_sim_state *s, const char *dir)
{
    static const char *names[BN_NETAPP_COMP] = { "tick+rng", "input", "players", "game", "world", "total" };
    if (n->dumped) return;
    n->dumped = 1;
    const uint32_t T = n->net.desync_tick;
    char path[512];
    snprintf(path, sizeof path, "%s%sdesync-%u-p%d.txt", dir ? dir : "", dir && *dir ? "/" : "", (unsigned)T, (int)n->net.me);
    FILE *f = bn_fopen(path, "w");
    uint64_t now[BN_NETAPP_COMP];
    bn_netapp_components(s, now);
    const uint32_t i = T == BN_NET_NO_TICK ? 0 : (T / n->net.cfg.hash_every) % BN_NET_HASH_RING;
    const int have = T != BN_NET_NO_TICK && n->comp_tick[i] == T;
    for (int pass = 0; pass < 2; ++pass) {
        FILE *o = pass ? stdout : f;
        if (!o) continue;
        fprintf(o, "%sdesync at check tick %u, player %d (host: first mismatching player %d), now after tick %u\n",
                pass ? "[bn] " : "", (unsigned)T, (int)n->net.me, (int)n->net.desync_player, (unsigned)n->net.next_sim);
        for (int k = 0; k < BN_NETAPP_COMP; ++k)
            fprintf(o, "%s  %-8s at check: %016llx%s  now: %016llx\n", pass ? "[bn] " : "", names[k],
                    have ? (unsigned long long)n->comp[i][k] : 0ull, have ? "" : " (gone)", (unsigned long long)now[k]);
        if (s->world)
            for (uint32_t p = 0; p < s->nplayers; ++p)
                fprintf(o, "%s  player %u: x %lld y %lld z %lld sector %d\n", pass ? "[bn] " : "", (unsigned)p,
                        (long long)(s->players[p].x_q8 >> 8), (long long)(s->players[p].y_q8 >> 8),
                        (long long)(s->players[p].z_q8 >> 8), (int)s->players[p].sector);
    }
    if (f) { fclose(f); printf("[bn] desync dump: %s\n", path); }
}

int bn_netapp_local(bn_netapp *a, int32_t nplayers, int32_t view, const bn_net_config *cfg, const bn_world *map,
                    int32_t lat_ms, int32_t jitter_ms, int32_t loss_pm)
{
    memset(a, 0, sizeof *a);
    if (nplayers < 1 || nplayers > BN_MAX_PLAYERS || view < 0 || view >= nplayers) return -1;
    a->nodes = (bn_netnode *)calloc((size_t)nplayers, sizeof(bn_netnode));
    if (!a->nodes || bn_netsim_init(&a->ns, cfg->seed ^ UINT64_C(0x4E4554), 8192)) { free(a->nodes); return -1; }
    a->active = 1;
    a->view   = view;
    a->nnodes = nplayers;
    a->map    = map;
    for (int32_t i = 0; i < nplayers; ++i) {
        a->ns.lat_ms[i]    = lat_ms / 2;
        a->ns.jitter_ms[i] = jitter_ms / 2;
        a->ns.loss_pm[i]   = loss_pm / 2;
        bn_netnode *n = &a->nodes[i];
        bn_net_config c = *cfg;
        c.nplayers = (uint8_t)nplayers;
        if (i == 0) bn_net_host_init(&n->net, &c);
        else bn_net_client_init(&n->net, cfg->content_hash, 0x9000u + (uint32_t)i * 7919u, 0);
        for (int32_t k = 0; k < BN_NET_HASH_RING; ++k) n->comp_tick[k] = BN_NET_NO_TICK;
        n->next_frame_ms = (uint32_t)i * 3u;
    }
    return 0;
}

static int udp_common(bn_netapp *a, uint16_t port, int32_t loss_pm, char *err, size_t errlen)
{
    memset(a, 0, sizeof *a);
    a->nodes = (bn_netnode *)calloc(1, sizeof(bn_netnode));
    if (!a->nodes) { snprintf(err, errlen, "out of memory"); return -1; }
    a->udp = bn_udp_open(port, err, errlen);
    if (!a->udp) { free(a->nodes); a->nodes = NULL; return -1; }
    if (loss_pm > 0) bn_udp_set_loss(a->udp, loss_pm / 2, (uint64_t)port * 7919u + 1u);
    a->active = BN_NETAPP_UDP;
    a->view   = 0;
    a->nnodes = 1;
    for (int32_t k = 0; k < BN_NET_HASH_RING; ++k) a->nodes[0].comp_tick[k] = BN_NET_NO_TICK;
    return 0;
}

int bn_netapp_udp_host(bn_netapp *a, const bn_net_config *cfg, uint16_t port, int32_t loss_pm, const char *web_root,
                       char *err, size_t errlen)
{
    if (udp_common(a, port, loss_pm, err, errlen)) return -1;
    bn_net_host_init(&a->nodes[0].net, cfg);
    char werr[160];
    a->wss = bn_wss_open(bn_udp_port(a->udp), web_root, werr, sizeof werr);   /* браузеры — по TCP */
    if (!a->wss) printf("[bn] net: no browsers in this game: %s\n", werr);
    return 0;
}

int bn_netapp_ws_join(bn_netapp *a, const char *url, uint64_t content_hash, uint32_t nonce, char *err, size_t errlen)
{
    memset(a, 0, sizeof *a);
    a->nodes = (bn_netnode *)calloc(1, sizeof(bn_netnode));
    if (!a->nodes) { snprintf(err, errlen, "out of memory"); return -1; }
    if (bn_wsc_open(url, err, errlen)) { free(a->nodes); a->nodes = NULL; return -1; }
    a->active = BN_NETAPP_WS;
    a->nnodes = 1;
    for (int32_t k = 0; k < BN_NET_HASH_RING; ++k) a->nodes[0].comp_tick[k] = BN_NET_NO_TICK;
    bn_net_client_init(&a->nodes[0].net, content_hash, nonce, 0);
    return 0;
}

/* Датаграмма собеседнику conn: хост — UDP или (номер от BN_NETAPP_WS_CONN) WebSocket браузера,
 * клиент — хосту (UDP) или по WebSocket (браузер). */
static void net_out(bn_netapp *a, int32_t conn, const uint8_t *data, size_t len)
{
    if (a->active == BN_NETAPP_WS) { bn_wsc_send(data, len); return; }
    const bn_net_session *s = &a->nodes[0].net;
    if (s->role != BN_NET_HOST) { bn_udp_send(a->udp, a->host_conn, data, len); return; }
    if (conn >= BN_NETAPP_WS_CONN) bn_wss_send(a->wss, conn - BN_NETAPP_WS_CONN, data, len);
    else bn_udp_send(a->udp, conn, data, len);
}

int bn_netapp_udp_join(bn_netapp *a, const char *hostport, uint64_t content_hash, uint32_t nonce, int32_t loss_pm,
                       char *err, size_t errlen)
{
    if (udp_common(a, 0, loss_pm, err, errlen)) return -1;
    a->host_conn = bn_udp_connect(a->udp, hostport, BN_NET_DEFAULT_PORT, err, errlen);
    if (a->host_conn < 0) { bn_netapp_free(a); return -1; }
    bn_net_client_init(&a->nodes[0].net, content_hash, nonce, 0);
    return 0;
}

void bn_netapp_leave(bn_netapp *a, uint32_t now_ms)
{
    if (a->active != BN_NETAPP_UDP && a->active != BN_NETAPP_WS) return;
    bn_net_session *s = &a->nodes[0].net;
    s->now_ms = now_ms;
    for (int32_t rep = 0; rep < 3; ++rep)
        for (int32_t k = 0; k < BN_NET_MAX_DEST; ++k) {
            int32_t conn;
            const size_t len = bn_net_bye(s, k, &conn, g_buf);
            if (len) net_out(a, conn, g_buf, len);
        }
    if (a->wss) bn_wss_poll(a->wss);                   /* дослать браузерам */
    if (a->active == BN_NETAPP_WS) bn_wsc_close();
}

void bn_netapp_free(bn_netapp *a)
{
    if (a->udp) bn_udp_close(a->udp);
    if (a->wss) bn_wss_close(a->wss);
    if (!a->nodes) return;
    for (int32_t i = 0; i < a->nnodes; ++i) {
        bn_netnode *n = &a->nodes[i];
        if (n->world) bn_world_destroy(n->world);
    }
    free(a->nodes);
    bn_netsim_free(&a->ns);
    memset(a, 0, sizeof *a);
}

static void deliver(bn_netapp *a, int32_t i, uint32_t now_ms)
{
    int32_t from;
    size_t len;
    while ((len = bn_netsim_recv(&a->ns, now_ms, i, &from, g_buf)) > 0)
        bn_net_receive(&a->nodes[i].net, now_ms, i == 0 ? from : 0, g_buf, len);
}

static void post(bn_netapp *a, int32_t i, uint32_t now_ms)
{
    int32_t conn;
    size_t len;
    for (int32_t k = 0; k < BN_NET_MAX_DEST; ++k)
        if ((len = bn_net_packet(&a->nodes[i].net, now_ms, k, &conn, g_buf)) > 0)
            bn_netsim_send(&a->ns, now_ms, i, i == 0 ? conn : 0, g_buf, len);
}

void bn_netapp_receive(bn_netapp *a, uint32_t now_ms)
{
    if (!a->active) return;
    if (a->active == BN_NETAPP_UDP || a->active == BN_NETAPP_WS) {
        bn_net_session *s = &a->nodes[0].net;
        int32_t conn;
        size_t len;
        if (a->udp)
            while ((len = bn_udp_recv(a->udp, &conn, g_buf, sizeof g_buf)) > 0)
                bn_net_receive(s, now_ms, s->role == BN_NET_HOST ? conn : 0, g_buf, len);
        if (a->wss) {                                  /* браузеры у хоста */
            bn_wss_poll(a->wss);
            while ((len = bn_wss_recv(a->wss, &conn, g_buf, sizeof g_buf)) > 0)
                bn_net_receive(s, now_ms, BN_NETAPP_WS_CONN + conn, g_buf, len);
            int32_t lost;
            while ((lost = bn_wss_lost(a->wss)) >= 0) bn_net_host_conn_lost(s, BN_NETAPP_WS_CONN + lost);
        }
        if (a->active == BN_NETAPP_WS) {               /* браузер: клиент WebSocket */
            while ((len = bn_wsc_recv(g_buf, sizeof g_buf)) > 0) bn_net_receive(s, now_ms, 0, g_buf, len);
            if (bn_wsc_state() == BN_WSC_CLOSED && s->state != BN_NET_CLOSED) {
                s->state = BN_NET_CLOSED;              /* соединение закрылось — хост ушёл или не отвечает */
                s->reject_reason = BN_NET_REJ_TIMEOUT;
            }
        }
        bn_net_update(s, now_ms);
        return;
    }
    deliver(a, a->view, now_ms);
    bn_net_update(&a->nodes[a->view].net, now_ms);
}

/* Узел-бот: тики по своим часам, пока есть кадры хоста (как приложение, только без рендера). */
static void bot_node(bn_netapp *a, int32_t i, uint32_t now_ms)
{
    bn_netnode *n = &a->nodes[i];
    deliver(a, i, now_ms);
    if (now_ms < n->next_frame_ms) return;
    n->next_frame_ms = now_ms + 16u;
    bn_net_update(&n->net, now_ms);
    if (n->net.state == BN_NET_RUNNING && !n->started && n->net.me >= 0) {
        n->started = 1;
        n->last_ms = now_ms;
        n->acc = 0;
        if (!n->world) n->world = bn_world_create();
        if (n->world) {
            bn_netapp_restart_sim(&n->sim, n->world, a->map, n->net.cfg.seed, n->net.cfg.nplayers);
            bn_bot_init(&n->bot, n->net.cfg.seed + (uint64_t)n->net.me);
        }
    }
    if (n->started && n->world && n->net.state == BN_NET_RUNNING) {
        n->acc += (now_ms - n->last_ms) * 60u;
        n->last_ms = now_ms;
        bn_input in[BN_MAX_PLAYERS];
        while (n->acc >= 1000u && bn_net_pop(&n->net, in)) {
            bn_sim_tick(&n->sim, in);
            const uint32_t t = n->net.next_sim;
            if (t % n->net.cfg.hash_every == 0) {
                bn_netapp_remember(n, t, &n->sim);
                bn_net_report_hash(&n->net, t, bn_sim_hash(&n->sim));
            }
            if (bn_netapp_restart_due(&n->sim, in)) {
                bn_netapp_restart_sim(&n->sim, n->world, a->map, n->net.cfg.seed, n->net.cfg.nplayers);
            }
            bn_input mine;
            memset(&mine, 0, sizeof mine);
            bn_bot_input(&n->bot, n->world, &n->sim.players[n->net.me], &mine);
            if (n->sim.game.pl[n->net.me].dead > 90) mine.buttons |= BN_BTN_USE;   /* погиб — заново */
            bn_net_push_local(&n->net, &mine);
            n->acc -= 1000u;
        }
        if (n->acc > 4000u) n->acc = 4000u;
    }
    if (n->net.state == BN_NET_DESYNC && n->world) bn_netapp_dump(n, &n->sim, NULL);
    post(a, i, now_ms);
}

void bn_netapp_send(bn_netapp *a, uint32_t now_ms)
{
    if (!a->active) return;
    if (!a->sent_once || now_ms - a->last_send_ms >= 8u) {
        if (a->active == BN_NETAPP_UDP || a->active == BN_NETAPP_WS) {
            bn_net_session *s = &a->nodes[0].net;
            int32_t conn;
            size_t len;
            for (int32_t k = 0; k < BN_NET_MAX_DEST; ++k)
                if ((len = bn_net_packet(s, now_ms, k, &conn, g_buf)) > 0) net_out(a, conn, g_buf, len);
            if (a->wss) bn_wss_poll(a->wss);
        } else {
            post(a, a->view, now_ms);
        }
        a->last_send_ms = now_ms;
        a->sent_once = 1;
    }
    if (a->active == BN_NETAPP_UDP || a->active == BN_NETAPP_WS) return;
    for (int32_t i = 0; i < a->nnodes; ++i)
        if (i != a->view) bot_node(a, i, now_ms);
}
