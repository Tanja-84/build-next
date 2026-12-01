/*
 * net_app.h — сеть в приложении (M10.2, ADR-0007, ADR-0015).
 *
 * --net-local N: N игроков в одном процессе. Узлы связаны имитатором сети (bn_netsim) —
 * задержка, разброс и потери настраиваются. Свой узел — view: 0 — хост, иначе клиент. Его
 * симуляцию ведёт приложение (тики — по кадрам хоста, свой ввод — на T + D), остальные узлы —
 * боты со своей симуляцией и своей копией карты: всё как у настоящих игроков, только без сокетов.
 * M10.3 — UDP между компьютерами (--host N, --join АДРЕС): своя сессия на настоящем сокете
 * (net_udp.h), без узлов-ботов. M10.4 — браузеры: хост принимает их по WebSocket на том же номере
 * порта (TCP, net_ws.h; соединения браузеров — номера от BN_NETAPP_WS_CONN), браузер входит
 * клиентом WebSocket (net_wsc.h).
 *
 * Перезапуск уровня в сети — детерминированный и сразу после тика (bn_netapp_restart_due): у всех
 * узлов на одном и том же тике.
 */
#ifndef BN_NET_APP_H
#define BN_NET_APP_H

#include <stdint.h>
#include "net/bn_net.h"
#include "net/bn_netsim.h"
#include "sim/bn_demo.h"
#include "sim/bn_sim.h"
#include "net_udp.h"
#include "net_ws.h"

#define BN_NETAPP_WS_CONN 32        /* хост: номера соединений браузеров (после UDP) */

#define BN_NETAPP_COMP 6            /* части хэша состояния в дампе: тик и ГПСЧ, ввод, игроки, игра, мир, всё */

typedef struct {
    bn_net_session net;
    bn_sim_state   sim;
    bn_world      *world;
    bn_bot         bot;
    int32_t        started;
    uint32_t       acc, last_ms, next_frame_ms;   /* часы узла: долг тиков в 1/1000 тика */
    uint64_t       comp[BN_NET_HASH_RING][BN_NETAPP_COMP];
    uint32_t       comp_tick[BN_NET_HASH_RING];
    int32_t        dumped;
} bn_netnode;

enum { BN_NETAPP_LOCAL = 1, BN_NETAPP_UDP = 2, BN_NETAPP_WS = 3 };

typedef struct {
    int32_t         active;         /* BN_NETAPP_* (0 — без сети) */
    int32_t         view;           /* свой узел */
    int32_t         nnodes;
    bn_netnode     *nodes;          /* nodes[view].net — своя сессия; его sim не используется */
    bn_netsim       ns;
    const bn_world *map;
    uint32_t        last_send_ms;   /* свои пакеты — не чаще раза в 8 мс (без vsync кадров тысячи) */
    int32_t         sent_once;
    bn_udp         *udp;            /* BN_NETAPP_UDP */
    int32_t         host_conn;      /* клиент: соединение хоста */
    bn_wss         *wss;            /* хост: сервер WebSocket и HTTP для браузеров (может не открыться) */
} bn_netapp;

/* Сеть в процессе: nplayers узлов, свой — view; cfg — настройки хоста (nplayers, D, сид…). 0 — успех. */
int  bn_netapp_local(bn_netapp *a, int32_t nplayers, int32_t view, const bn_net_config *cfg, const bn_world *map,
                     int32_t lat_ms, int32_t jitter_ms, int32_t loss_pm);
void bn_netapp_free(bn_netapp *a);
/* UDP: хост на порту port (cfg — игроков, задержка, сид…) или клиент к адресу «хост[:порт]».
 * loss_pm — нарочно терять входящие и исходящие датаграммы (проверка). 0 — успех, иначе текст в err. */
int  bn_netapp_udp_host(bn_netapp *a, const bn_net_config *cfg, uint16_t port, int32_t loss_pm, const char *web_root,
                        char *err, size_t errlen);
int  bn_netapp_udp_join(bn_netapp *a, const char *hostport, uint64_t content_hash, uint32_t nonce, int32_t loss_pm,
                        char *err, size_t errlen);
/* Браузер: клиент WebSocket к url (ws://хост:порт/net). 0 — успех, иначе текст в err. */
int  bn_netapp_ws_join(bn_netapp *a, const char *url, uint64_t content_hash, uint32_t nonce, char *err, size_t errlen);
/* Выход: BYE всем (трижды — датаграмма может потеряться). */
void bn_netapp_leave(bn_netapp *a, uint32_t now_ms);
static inline bn_net_session *bn_netapp_session(bn_netapp *a) { return &a->nodes[a->view].net; }

/* Начало кадра: пакеты своему узлу. */
void bn_netapp_receive(bn_netapp *a, uint32_t now_ms);
/* Конец кадра: свои пакеты; остальные узлы — приём, тики, ввод ботов, пакеты. */
void bn_netapp_send(bn_netapp *a, uint32_t now_ms);

/* После тика: нужно ли перезапустить уровень (погиб игрок и нажал «использовать» или огонь — флаг
 * симуляции; уровень пройден больше секунды назад и кто-то нажал «использовать»). */
int  bn_netapp_restart_due(const bn_sim_state *s, const bn_input in[BN_MAX_PLAYERS]);
/* Перезапуск: свежая копия карты, симуляция с сидом игры и всеми игроками. */
void bn_netapp_restart_sim(bn_sim_state *s, bn_world *w, const bn_world *map, uint64_t seed, uint32_t nplayers);

/* Части хэша состояния (для дампа рассинхронизации): out[BN_NETAPP_COMP]. */
void bn_netapp_components(const bn_sim_state *s, uint64_t out[BN_NETAPP_COMP]);
/* Запомнить части после тика проверки (кольцо, по номеру проверки). */
void bn_netapp_remember(bn_netnode *n, uint32_t tick, const bn_sim_state *s);
/* Дамп рассинхронизации узла: desync-<тик>-p<игрок>.txt — части хэша на тике проверки и сейчас. */
void bn_netapp_dump(bn_netnode *n, const bn_sim_state *s, const char *dir);

#endif /* BN_NET_APP_H */
