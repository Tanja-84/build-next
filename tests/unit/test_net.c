/*
 * test_net.c — ядро сети M10 (ADR-0007, ADR-0015) на имитаторе сети.
 *
 * Узлы — хост и клиенты — живут в одном процессе, у каждого своя симуляция «среза» и свой бот.
 * Время виртуальное (миллисекунды), сеть — bn_netsim (задержка, разброс, потери, дубли). Каждый
 * узел работает «кадрами» по 16 мс: принимает пакеты, симулирует тики, которые просят его часы
 * и для которых есть кадры хоста, отдаёт свой ввод на тик T + D, шлёт пакеты.
 *
 * Проверки:
 *   - хэш состояния каждого узла на каждом тике равен хэшу хоста (lockstep без расхождений);
 *   - свой ввод узла приходит к нему в кадре хоста без изменений;
 *   - потери 20 % и дубли — без рассинхронизации; сверки хэшей хостом проходят;
 *   - порча состояния одного узла — хост ловит рассинхронизацию на ближайшей сверке, все узлы
 *     останавливаются на ней;
 *   - отключение клиента: хост отключает его через drop_ms, игра идёт дальше;
 *   - опоздавший клиент: без срока ожидания хост стоит, со сроком — подставляет его ввод;
 *   - лобби: чужое содержимое и вход после старта — отказ;
 *   - сценарий повторяется точно (свёртка хэшей — эталон BN_NET_FNV, native = wasm).
 * Аргумент --long: приёмка M10 на имитаторе — 4 игрока, 30 минут игры.
 */
#include "bn_test.h"
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "core/bn_rng.h"
#include "net/bn_net.h"
#include "net/bn_netsim.h"
#include "net/bn_ws.h"
#include "sim/bn_demo.h"
#include "sim/bn_sim.h"
#include "world/bn_testmaps.h"

#define NODES_MAX 6
#define CONTENT   UINT64_C(0x5EED5EED12345678)
#define BN_NET_FNV UINT64_C(0x1b225ecae327db22)     /* сценарий «rough»: свёртка хэшей хоста по тикам */

typedef struct {
    int32_t  nplayers;
    int32_t  lat_ms, jitter_ms, loss_pm, dup_pm;
    int32_t  slow_node, slow_lat_ms;          /* один далёкий клиент */
    uint32_t ticks;
    uint8_t  delay;
    uint16_t late_ms;
    int32_t  with_sim;
    int32_t  corrupt_node;                    /* > 0 — испортить его состояние после corrupt_tick */
    uint32_t corrupt_tick;
    int32_t  down_node;                       /* > 0 — узел замолкает в down_at_ms */
    uint32_t down_at_ms;
    uint64_t seed;
} scen;

typedef struct {
    uint32_t ticks[NODES_MAX];
    int32_t  state[NODES_MAX];
    uint32_t mismatches, first_mismatch, own_input_bad;
    uint32_t host_stall_frames;               /* кадров, когда часы хоста просили тик, а кадра не было */
    uint32_t speed_pct;                       /* темп игры у хоста: тиков за время игры, % от 60 в секунду */
    uint8_t  delay;                           /* какую задержку ввода выбрал хост */
    uint32_t max_lag;
    uint32_t checks_ok, desync_tick, late_ticks;
    int32_t  desync_player;
    int32_t  dropped[NODES_MAX];
    uint64_t fold;
    uint64_t up_bytes, down_bytes;            /* клиент 1: отправлено и получено */
    uint32_t elapsed_ms;
    uint32_t net_sent, net_lost, net_dups;
} result;

typedef struct {
    bn_net_session net;
    bn_sim_state   sim;
    bn_world      *world;
    bn_bot         bot;
    bn_rng         irng;
    uint32_t       t0, last_ms, acc;              /* часы симуляции: долг тиков в 1/1000 тика */
    int32_t        started;
    uint32_t       next_frame_ms;
    uint64_t       chain;                     /* без симуляции: свёртка ввода по тикам */
    bn_input       pushed[BN_NET_WINDOW];
} node_t;

static node_t    g_nodes[NODES_MAX];
static bn_world *g_map;
static uint64_t *g_hash[NODES_MAX];           /* хэш после тика t у узла i */
static uint32_t  g_hash_cap;
static uint8_t   g_buf[BN_NET_MAX_PACKET];

static void make_input(node_t *n, bn_input *in, int32_t with_sim)
{
    memset(in, 0, sizeof *in);
    if (with_sim) {
        bn_bot_input(&n->bot, n->world, &n->sim.players[n->net.me], in);
        return;
    }
    in->fvel    = (int16_t)bn_rng_range(&n->irng, -800, 800);
    in->svel    = (int16_t)(bn_rng_below(&n->irng, 4) ? 0 : bn_rng_range(&n->irng, -400, 400));
    in->ang     = (uint16_t)bn_rng_u32(&n->irng);
    in->horiz   = (int16_t)(bn_rng_below(&n->irng, 8) ? 0 : bn_rng_range(&n->irng, -100, 100));
    in->buttons = bn_rng_below(&n->irng, 3) ? 0 : bn_rng_u32(&n->irng) & 0xFFu;
}

/* Один тик узла: кадр хоста → симуляция → хэш → свой ввод на T + D. 0 — кадра нет. */
static int node_tick(node_t *n, int32_t idx, const scen *sc, result *res)
{
    bn_input in[BN_MAX_PLAYERS];
    const uint32_t t = n->net.next_sim;
    if (!bn_net_pop(&n->net, in)) return 0;
    if (t >= n->net.cfg.delay && memcmp(&in[n->net.me], &n->pushed[t % BN_NET_WINDOW], sizeof(bn_input)) != 0 &&
        sc->late_ms == 0)
        res->own_input_bad++;
    uint64_t h;
    if (sc->with_sim) {
        bn_sim_tick(&n->sim, in);
        if (idx == sc->corrupt_node && n->sim.tick == sc->corrupt_tick) n->sim.players[n->net.me].x_q8 += 1;
        h = bn_sim_hash(&n->sim);
    } else {
        n->chain = bn_hash_bytes(n->chain, in, sizeof(bn_input) * (size_t)n->net.cfg.nplayers);
        if (idx == sc->corrupt_node && t + 1 == sc->corrupt_tick) n->chain ^= 1u;
        h = n->chain;
    }
    if (t < g_hash_cap) g_hash[idx][t] = h;
    if ((t + 1) % n->net.cfg.hash_every == 0) bn_net_report_hash(&n->net, t + 1, h);
    bn_input mine;
    make_input(n, &mine, sc->with_sim);
    if (bn_net_push_local(&n->net, &mine) == 0) n->pushed[(n->net.local_next - 1) % BN_NET_WINDOW] = mine;
    return 1;
}

static void node_setup(node_t *n, int32_t idx, const scen *sc, const bn_net_config *cfg)
{
    if (idx == 0) bn_net_host_init(&n->net, cfg);
    else bn_net_client_init(&n->net, CONTENT, 0x1000u + (uint32_t)idx * 7919u, 0);
    bn_rng_seed(&n->irng, sc->seed + (uint64_t)idx, 99u);
    n->started = 0;
    n->next_frame_ms = (uint32_t)idx * 5u;
    n->chain = BN_HASH_INIT;
    memset(n->pushed, 0, sizeof n->pushed);
}

/* Симуляция узла создаётся, когда он узнал свой номер и настройки игры (приглашение). */
static void node_start(node_t *n, int32_t with_sim, uint32_t now)
{
    n->started = 1;
    n->t0 = n->last_ms = now;
    n->acc = 0;
    if (!with_sim) return;
    if (!n->world) n->world = bn_world_create();
    bn_world_copy(n->world, g_map);
    bn_sim_init(&n->sim, n->net.cfg.seed, n->net.cfg.nplayers);
    bn_sim_attach_world(&n->sim, n->world, NULL);
    bn_bot_init(&n->bot, n->net.cfg.seed + (uint64_t)n->net.me);
}

static void run(const scen *sc, result *res)
{
    memset(res, 0, sizeof *res);
    res->first_mismatch = BN_NET_NO_TICK;
    bn_netsim ns;
    bn_netsim_init(&ns, sc->seed, 8192);
    const int32_t N = sc->nplayers;
    for (int32_t i = 0; i < N; ++i) {
        ns.lat_ms[i]    = sc->lat_ms / 2;
        ns.jitter_ms[i] = sc->jitter_ms / 2;
        ns.loss_pm[i]   = sc->loss_pm / 2;
    }
    if (sc->slow_node > 0) ns.lat_ms[sc->slow_node] = sc->slow_lat_ms;
    ns.dup_pm = sc->dup_pm;

    bn_net_config cfg;
    bn_net_config_default(&cfg);
    cfg.session      = 0xC0FFEEu;
    cfg.seed         = sc->seed;
    cfg.content_hash = CONTENT;
    cfg.nplayers     = (uint8_t)N;
    cfg.delay        = sc->delay;                 /* 0 — хост выберет по RTT */
    cfg.late_ms      = sc->late_ms;
    cfg.drop_ms      = 3000;
    for (int32_t i = 0; i < N; ++i) node_setup(&g_nodes[i], i, sc, &cfg);
    for (int32_t i = 0; i < N; ++i)
        for (uint32_t t = 0; t < g_hash_cap; ++t) g_hash[i][t] = 0;

    const uint32_t limit_ms = sc->ticks * 1000u / 60u * 3u + 20000u;
    uint32_t now = 0;
    for (; now < limit_ms; ++now) {
        if (sc->down_node > 0 && now == sc->down_at_ms) ns.down[sc->down_node] = 1;
        for (int32_t i = 0; i < N; ++i) {
            node_t *n = &g_nodes[i];
            int32_t from;
            size_t len;
            while ((len = bn_netsim_recv(&ns, now, i, &from, g_buf)) > 0)
                bn_net_receive(&n->net, now, i == 0 ? from : 0, g_buf, len);
            if (now < n->next_frame_ms) continue;
            n->next_frame_ms = now + 16u + (now % 3u == 0);           /* ≈ 60 кадров в секунду */
            bn_net_update(&n->net, now);
            if (n->net.state == BN_NET_RUNNING && !n->started && (i == 0 || n->net.me > 0)) node_start(n, sc->with_sim, now);
            if (n->started && n->net.state == BN_NET_RUNNING) {
                /* часы как в игре: тиков по прошедшему времени; без кадра игра стоит, и долг больше
                 * 4 тиков не копится (иначе после остановки узел бы «догонял» вечно) */
                n->acc += (now - n->last_ms) * 60u;
                n->last_ms = now;
                while (n->acc >= 1000u && n->net.next_sim < sc->ticks + 600u) {
                    if (!node_tick(n, i, sc, res)) { if (i == 0) res->host_stall_frames++; break; }
                    n->acc -= 1000u;
                }
                if (n->acc > 4000u) n->acc = 4000u;
            }
            int32_t conn;
            for (int32_t k = 0; k < BN_NET_MAX_DEST; ++k)
                if ((len = bn_net_packet(&n->net, now, k, &conn, g_buf)) > 0)
                    bn_netsim_send(&ns, now, i, i == 0 ? conn : 0, g_buf, len);
        }
        /* отставание клиентов от хоста */
        for (int32_t i = 1; i < N; ++i)
            if (g_nodes[i].net.state == BN_NET_RUNNING && g_nodes[0].net.next_sim > g_nodes[i].net.next_sim &&
                g_nodes[0].net.next_sim - g_nodes[i].net.next_sim > res->max_lag && g_nodes[i].net.next_sim > 0)
                res->max_lag = g_nodes[0].net.next_sim - g_nodes[i].net.next_sim;
        /* конец: хост дошёл до ticks, живые клиенты — тоже (или игра остановлена) */
        const int32_t hs = g_nodes[0].net.state;
        int32_t done = (hs == BN_NET_RUNNING && g_nodes[0].net.next_sim >= sc->ticks) || hs == BN_NET_DESYNC ||
                       hs == BN_NET_CLOSED;
        for (int32_t i = 1; i < N && done; ++i)
            if (g_nodes[i].net.state == BN_NET_RUNNING && g_nodes[i].net.next_sim < sc->ticks &&
                !(sc->down_node == i)) done = 0;
        if (done && now > 200) break;
    }
    res->elapsed_ms = now;
    const node_t *h = &g_nodes[0];
    res->delay = h->net.cfg.delay;
    if (h->started && now > h->t0) res->speed_pct = (uint32_t)((uint64_t)h->net.next_sim * 100000u / 60u / (now - h->t0));
    res->checks_ok     = h->net.checks_ok;
    res->desync_tick   = h->net.desync_tick;
    res->desync_player = h->net.desync_player;
    for (int32_t i = 0; i < N; ++i) {
        res->ticks[i] = g_nodes[i].net.next_sim;
        res->state[i] = g_nodes[i].net.state;
        res->dropped[i] = h->net.peer[i].dropped;
        if (i > 0) res->late_ticks += h->net.peer[i].late_ticks;
    }
    /* хэши по тикам: каждый узел — как хост */
    uint64_t fold = BN_HASH_INIT;
    for (uint32_t t = 0; t < h->net.next_sim && t < g_hash_cap; ++t) {
        fold = bn_hash_u64(fold, g_hash[0][t]);
        for (int32_t i = 1; i < N; ++i)
            if (t < g_nodes[i].net.next_sim && g_hash[i][t] != g_hash[0][t]) {
                res->mismatches++;
                if (t < res->first_mismatch) res->first_mismatch = t;
            }
    }
    res->fold = fold;
    if (N > 1) { res->up_bytes = g_nodes[1].net.sent_bytes; res->down_bytes = g_nodes[1].net.recv_bytes; }
    res->net_sent = ns.sent; res->net_lost = ns.lost; res->net_dups = ns.dups;
    bn_netsim_free(&ns);
}

static void report(const char *name, const scen *sc, const result *r)
{
    const uint32_t secs = r->ticks[0] / 60u ? r->ticks[0] / 60u : 1u;
    printf("%-10s players %d, D %u, speed %u%%, ticks host %u", name, sc->nplayers, r->delay, r->speed_pct, r->ticks[0]);
    for (int32_t i = 1; i < sc->nplayers; ++i) printf("/%u", r->ticks[i]);
    printf(", mismatches %u, checks ok %u, desync %d@%d, host stall frames %u, max lag %u, late %u, "
           "net sent %u lost %u dup %u, client 1: up %u B/s down %u B/s, %u ms\n",
           r->mismatches, r->checks_ok, r->desync_player, r->desync_tick == BN_NET_NO_TICK ? -1 : (int)r->desync_tick,
           r->host_stall_frames, r->max_lag, r->late_ticks, r->net_sent, r->net_lost, r->net_dups,
           (unsigned)(r->up_bytes / secs), (unsigned)(r->down_bytes / secs), r->elapsed_ms);
}

static void all_running(const scen *sc, const result *r)
{
    for (int32_t i = 0; i < sc->nplayers; ++i) {
        BN_CHECK_EQ_I64(r->state[i], BN_NET_RUNNING);
        BN_CHECK(r->ticks[i] >= sc->ticks);
    }
}

/* Лобби: чужое содержимое и вход после старта — отказ; повтор приветствия — то же место. */
static void test_lobby(void)
{
    static bn_net_session host, c1, c2, bad;
    bn_net_config cfg;
    bn_net_config_default(&cfg);
    cfg.content_hash = CONTENT;
    cfg.nplayers = 2;
    bn_net_host_init(&host, &cfg);
    bn_net_client_init(&bad, CONTENT ^ 1u, 77u, 0);
    bn_net_client_init(&c1, CONTENT, 11u, 0);
    bn_net_client_init(&c2, CONTENT, 22u, 0);
    int32_t conn;
    size_t len;
    /* чужое содержимое */
    len = bn_net_packet(&bad, 0, 0, &conn, g_buf);
    BN_CHECK(len > 0);
    BN_CHECK_EQ_I64(bn_net_receive(&host, 0, 9, g_buf, len), 0);
    len = bn_net_packet(&host, 0, BN_MAX_PLAYERS, &conn, g_buf);
    BN_CHECK_EQ_I64(conn, 9);
    BN_CHECK_EQ_I64(bn_net_receive(&bad, 0, 0, g_buf, len), 0);
    BN_CHECK_EQ_I64(bad.state, BN_NET_CLOSED);
    BN_CHECK_EQ_I64(bad.reject_reason, BN_NET_REJ_CONTENT);
    BN_CHECK_EQ_I64(host.state, BN_NET_LOBBY);
    /* c1 здоровается дважды (повтор) — одно место; приглашение; ввод без тиков — пришёл; старт */
    len = bn_net_packet(&c1, 0, 0, &conn, g_buf);
    bn_net_receive(&host, 1, 1, g_buf, len);
    bn_net_receive(&host, 2, 1, g_buf, len);
    BN_CHECK_EQ_I64(host.state, BN_NET_LOBBY);
    BN_CHECK_EQ_I64(host.peer[1].conn, 1);
    len = bn_net_packet(&host, 3, 1, &conn, g_buf);              /* WELCOME */
    BN_CHECK_EQ_I64(conn, 1);
    BN_CHECK_EQ_I64(bn_net_receive(&c1, 3, 0, g_buf, len), 0);
    BN_CHECK_EQ_I64(c1.state, BN_NET_LOBBY);
    BN_CHECK_EQ_I64(c1.me, 1);
    BN_CHECK_EQ_U64(c1.cfg.seed, cfg.seed);
    len = bn_net_packet(&c1, 4, 0, &conn, g_buf);                /* INPUT без ввода */
    BN_CHECK_EQ_I64(bn_net_receive(&host, 4, 1, g_buf, len), 0);
    bn_net_update(&host, 4);
    BN_CHECK_EQ_I64(host.state, BN_NET_RUNNING);
    len = bn_net_packet(&host, 5, 1, &conn, g_buf);              /* FRAMES: игра идёт */
    BN_CHECK_EQ_I64(bn_net_receive(&c1, 5, 0, g_buf, len), 0);
    BN_CHECK_EQ_I64(c1.state, BN_NET_RUNNING);
    BN_CHECK_EQ_I64(c1.cfg.delay, cfg.delay);
    /* c2 — после старта: отказ */
    len = bn_net_packet(&c2, 4, 0, &conn, g_buf);
    bn_net_receive(&host, 4, 2, g_buf, len);
    len = bn_net_packet(&host, 4, BN_MAX_PLAYERS, &conn, g_buf);
    BN_CHECK_EQ_I64(conn, 2);
    bn_net_receive(&c2, 4, 0, g_buf, len);
    BN_CHECK_EQ_I64(c2.state, BN_NET_CLOSED);
    BN_CHECK_EQ_I64(c2.reject_reason, BN_NET_REJ_FULL);
    /* мусор и чужая игра отбрасываются */
    uint8_t junk[16] = { 'B', 'N', BN_NET_PROTO, 5, 1, 2, 3, 4 };
    BN_CHECK(bn_net_receive(&c1, 5, 0, junk, sizeof junk) < 0);
    BN_CHECK(bn_net_receive(&host, 5, 1, junk, 3) < 0);
    /* свой ввод нельзя отдать раньше времени (D тиков вперёд уже есть) */
    bn_input z;
    memset(&z, 0, sizeof z);
    BN_CHECK(bn_net_push_local(&c1, &z) < 0);
    /* автозадержка по RTT */
    BN_CHECK_EQ_I64(bn_net_delay_for_rtt(0), 3);
    BN_CHECK_EQ_I64(bn_net_delay_for_rtt(10), 3);
    BN_CHECK_EQ_I64(bn_net_delay_for_rtt(100), 9);
    BN_CHECK_EQ_I64(bn_net_delay_for_rtt(5000), 30);
}

/* M10.4: WebSocket без сокетов — эталоны из FIPS 180 (SHA-1), RFC 4648 (base64), RFC 6455. */
static void hex20(const uint8_t d[20], char out[41])
{
    static const char x[] = "0123456789abcdef";
    for (int i = 0; i < 20; ++i) { out[i * 2] = x[d[i] >> 4]; out[i * 2 + 1] = x[d[i] & 15]; }
    out[40] = 0;
}

static void test_ws(void)
{
    uint8_t d[20];
    char h[41], b64[64];
    bn_sha1("abc", 3, d); hex20(d, h);
    BN_CHECK(!strcmp(h, "a9993e364706816aba3e25717850c26c9cd0d89d"));
    bn_sha1("", 0, d); hex20(d, h);
    BN_CHECK(!strcmp(h, "da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    const char *m56 = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";   /* дополнение во второй блок */
    bn_sha1(m56, strlen(m56), d); hex20(d, h);
    BN_CHECK(!strcmp(h, "84983e441c3bd26ebaae4aa1f95129e5e54670f1"));
    bn_base64((const uint8_t *)"f", 1, b64);   BN_CHECK(!strcmp(b64, "Zg=="));
    bn_base64((const uint8_t *)"fo", 2, b64);  BN_CHECK(!strcmp(b64, "Zm8="));
    bn_base64((const uint8_t *)"foo", 3, b64); BN_CHECK(!strcmp(b64, "Zm9v"));
    char acc[29];
    bn_ws_accept_key("dGhlIHNhbXBsZSBub25jZQ==", acc);                  /* RFC 6455, 1.3 */
    BN_CHECK(!strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
    /* запрос */
    const char *req = "GET /net?x=1 HTTP/1.1\r\nHost: 192.168.1.10:27660\r\nUPGRADE: WebSocket\r\n"
                      "Connection: Upgrade\r\nSec-WebSocket-Key:  dGhlIHNhbXBsZSBub25jZQ== \r\n"
                      "Sec-WebSocket-Version: 13\r\n\r\nxyz";
    bn_ws_request r;
    BN_CHECK_EQ_I64(bn_ws_parse_request(req, strlen(req), &r), (int64_t)strlen(req) - 3);
    BN_CHECK(!strcmp(r.method, "GET") && !strcmp(r.path, "/net") && !strcmp(r.query, "x=1"));
    BN_CHECK(r.upgrade == 1 && !strcmp(r.key, "dGhlIHNhbXBsZSBub25jZQ=="));
    BN_CHECK_EQ_I64(bn_ws_parse_request(req, 30, &r), 0);                 /* ещё не весь */
    BN_CHECK_EQ_I64(bn_ws_parse_request("hello\r\n\r\n", 9, &r), -1);
    const char *get = "GET / HTTP/1.0\r\n\r\n";
    BN_CHECK(bn_ws_parse_request(get, strlen(get), &r) > 0 && !r.upgrade && !r.key[0] && !strcmp(r.path, "/"));
    /* кадр клиента «Hello» с маской (RFC 6455, 5.7) */
    uint8_t fr[] = { 0x81, 0x85, 0x37, 0xfa, 0x21, 0x3d, 0x7f, 0x9f, 0x4d, 0x51, 0x58, 0xAA };
    bn_ws_frame f;
    BN_CHECK_EQ_I64(bn_ws_parse_frame(fr, 5, 1200, &f), 0);
    BN_CHECK_EQ_I64(bn_ws_parse_frame(fr, sizeof fr, 1200, &f), 11);
    BN_CHECK(f.fin == 1 && f.opcode == BN_WS_TEXT && f.len == 5 && !memcmp(f.payload, "Hello", 5));
    uint8_t unmasked[] = { 0x82, 0x01, 0x00 };
    BN_CHECK_EQ_I64(bn_ws_parse_frame(unmasked, sizeof unmasked, 1200, &f), -1);
    uint8_t big[] = { 0x82, 0xFE, 0x10, 0x00, 1, 2, 3, 4 };                /* 4096 > max */
    BN_CHECK_EQ_I64(bn_ws_parse_frame(big, sizeof big, 1200, &f), -1);
    uint8_t hd[10];
    BN_CHECK_EQ_I64(bn_ws_frame_header(hd, BN_WS_BINARY, 125), 2);
    BN_CHECK(hd[0] == 0x82 && hd[1] == 125);
    BN_CHECK_EQ_I64(bn_ws_frame_header(hd, BN_WS_BINARY, 1200), 4);
    BN_CHECK(hd[1] == 126 && hd[2] == 0x04 && hd[3] == 0xB0);
    BN_CHECK_EQ_I64(bn_ws_frame_header(hd, BN_WS_BINARY, 70000), 10);
    BN_CHECK(hd[1] == 127 && hd[7] == 0x01 && hd[8] == 0x11 && hd[9] == 0x70);
}

/* M10.3: выход — BYE. Клиент вышел: хост сразу отключает его (не ждёт drop_ms); в лобби место
 * освобождается. Хост вышел: клиент закрывает игру с причиной HOST_LEFT. */
static void join2(bn_net_session *host, bn_net_session *c, uint32_t nonce, int32_t conn)
{
    int32_t to;
    size_t len;
    bn_net_client_init(c, CONTENT, nonce, 0);
    len = bn_net_packet(c, 0, 0, &to, g_buf);                     /* HELLO */
    bn_net_receive(host, 0, conn, g_buf, len);
    len = bn_net_packet(host, 1, conn, &to, g_buf);               /* WELCOME (слот = conn в этом тесте) */
    bn_net_receive(c, 1, 0, g_buf, len);
    len = bn_net_packet(c, 2, 0, &to, g_buf);                     /* INPUT без ввода */
    bn_net_receive(host, 2, conn, g_buf, len);
}

static void test_bye(void)
{
    static bn_net_session host, c1, c2;
    bn_net_config cfg;
    bn_net_config_default(&cfg);
    cfg.content_hash = CONTENT;
    cfg.nplayers = 3;
    int32_t to;
    size_t len;
    /* лобби: c1 пришёл и ушёл — место свободно, его занимает c2 */
    bn_net_host_init(&host, &cfg);
    join2(&host, &c1, 101u, 1);
    BN_CHECK_EQ_I64(host.peer[1].conn, 1);
    len = bn_net_bye(&c1, 0, &to, g_buf);
    BN_CHECK(len > 0);
    BN_CHECK_EQ_I64(bn_net_receive(&host, 3, 1, g_buf, len), 0);
    BN_CHECK_EQ_I64(host.peer[1].conn, -1);
    BN_CHECK_EQ_I64(host.state, BN_NET_LOBBY);
    join2(&host, &c2, 202u, 1);
    join2(&host, &c1, 303u, 2);
    bn_net_update(&host, 4);
    BN_CHECK_EQ_I64(host.state, BN_NET_RUNNING);
    /* в игре: c2 (слот 1) вышел — отключён сразу, ушёл сам */
    len = bn_net_bye(&c2, 0, &to, g_buf);
    BN_CHECK_EQ_I64(bn_net_receive(&host, 5, 1, g_buf, len), 0);
    BN_CHECK_EQ_I64(host.peer[1].dropped, 1);
    BN_CHECK_EQ_I64(host.peer[1].left, 1);
    BN_CHECK_EQ_I64(host.peer[2].dropped, 0);
    /* хост вышел: c1 (слот 2) закрывает игру */
    len = bn_net_packet(&host, 6, 2, &to, g_buf);                 /* FRAMES: игра идёт */
    bn_net_receive(&c1, 6, 0, g_buf, len);
    BN_CHECK_EQ_I64(c1.state, BN_NET_RUNNING);
    BN_CHECK_EQ_I64(bn_net_bye(&host, 1, &to, g_buf), 0);         /* отключённому — не шлём */
    len = bn_net_bye(&host, 2, &to, g_buf);
    BN_CHECK_EQ_I64(to, 2);
    BN_CHECK_EQ_I64(bn_net_receive(&c1, 7, 0, g_buf, len), 0);
    BN_CHECK_EQ_I64(c1.state, BN_NET_CLOSED);
    BN_CHECK_EQ_I64(c1.reject_reason, BN_NET_REJ_HOST_LEFT);
    /* хост замолчал — клиент закрывает по таймауту с причиной TIMEOUT */
    join2(&host, &c2, 404u, 1);                                   /* после старта — отказ, клиент ждёт */
    static bn_net_session h2, c3;
    cfg.nplayers = 2;
    bn_net_host_init(&h2, &cfg);
    join2(&h2, &c3, 505u, 1);
    bn_net_update(&h2, 3);
    len = bn_net_packet(&h2, 3, 1, &to, g_buf);
    bn_net_receive(&c3, 3, 0, g_buf, len);
    bn_net_update(&c3, 3 + cfg.drop_ms + 1u);
    BN_CHECK_EQ_I64(c3.state, BN_NET_CLOSED);
    BN_CHECK_EQ_I64(c3.reject_reason, BN_NET_REJ_TIMEOUT);
}

/* M10: в игре на нескольких погибший появляется заново на своём старте (кооператив); в одиночной —
 * уровень заново, как раньше. */
static void test_respawn(void)
{
    static bn_sim_state s;
    bn_world *w = bn_world_create();
    bn_input in[BN_MAX_PLAYERS];
    memset(in, 0, sizeof in);
    for (uint32_t np = 1; np <= 2; ++np) {
        bn_world_copy(w, g_map);
        bn_sim_init(&s, 5, np);
        bn_sim_attach_world(&s, w, NULL);
        const uint32_t p = np - 1;
        bn_coord sx, sy;
        int32_t ss;
        bn_sim_start_spot(&s, p, &sx, &sy, &ss);
        s.players[p].x_q8 += 256 * 64;                   /* отошёл от старта */
        s.game.pl[p].health = 0;
        s.game.pl[p].dead = 1;
        s.game.pl[p].kills = 3;
        for (int32_t t = 0; t < 70; ++t) bn_sim_tick(&s, in);
        BN_CHECK(s.game.pl[p].dead > 60);
        in[p].buttons = BN_BTN_USE;
        bn_sim_tick(&s, in);
        in[p].buttons = 0;
        if (np == 1) {
            BN_CHECK_EQ_I64(s.game.restart, 1);
        } else {
            BN_CHECK_EQ_I64(s.game.restart, 0);
            BN_CHECK_EQ_I64(s.game.pl[p].dead, 0);
            BN_CHECK_EQ_I64(s.game.pl[p].health, 100);
            BN_CHECK_EQ_I64(s.game.pl[p].kills, 3);
            BN_CHECK_EQ_I64(s.players[p].sector, ss);
            BN_CHECK(s.players[p].body >= 0 && s.world->sprites[s.players[p].body].cstat != 0);   /* тело снова твёрдое */
            const int64_t dx = (s.players[p].x_q8 >> 8) - sx, dy = (s.players[p].y_q8 >> 8) - sy;
            BN_CHECK(dx * dx + dy * dy < 64 * 64);
        }
    }
    bn_world_destroy(w);
}

int main(int argc, char **argv)
{
    const int long_run = argc > 1 && !strcmp(argv[1], "--long");
    g_map = bn_world_create();
    BN_CHECK(g_map && bn_testmap_build(g_map, BN_TESTMAP_SLICE, 0) == 0);
    g_hash_cap = long_run ? 60u * 60u * 31u : 60u * 130u;
    for (int32_t i = 0; i < NODES_MAX; ++i) g_hash[i] = (uint64_t *)calloc(g_hash_cap, sizeof(uint64_t));

    test_lobby();
    test_bye();
    test_ws();
    test_respawn();

    result r;
    if (long_run) {
        /* приёмка M10 на имитаторе: 4 игрока, 30 минут, задержка 40…80 мс, потери ≈ 5 %, автозадержка */
        scen s = { 4, 40, 40, 50, 10, 0, 0, 60u * 60u * 30u, 0, 0, 1, 0, 0, 0, 0, UINT64_C(0x30303030) };
        run(&s, &r);
        report("30min", &s, &r);
        all_running(&s, &r);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.desync_tick, BN_NET_NO_TICK);
        BN_CHECK(r.checks_ok >= 3u * (s.ticks / 60u) - 3u);
        BN_CHECK(r.speed_pct >= 95);
        printf("test_net --long: %d checks, %d failures\n", bn_test_checks, bn_test_failures);
        return bn_test_failures ? 1 : 0;
    }

    /* 1. Ровная сеть: 4 игрока, «срез» с ботами, 20 с */
    {
        scen s = { 4, 10, 0, 0, 0, 0, 0, 1200, 3, 0, 1, 0, 0, 0, 0, 11 };
        run(&s, &r);
        report("ideal", &s, &r);
        all_running(&s, &r);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.own_input_bad, 0);
        BN_CHECK_EQ_I64(r.desync_tick, BN_NET_NO_TICK);
        BN_CHECK(r.checks_ok >= 3u * 19u);
        BN_CHECK(r.host_stall_frames <= 2);
    }
    /* 2. Плохая сеть: задержка 30 ± 30 мс, потери ≈ 20 %, дубли 3 % — без рассинхронизации, 1 минута */
    uint64_t fold_rough;
    {
        scen s = { 4, 30, 60, 200, 30, 0, 0, 3600, 0, 0, 1, 0, 0, 0, 0, 22 };
        run(&s, &r);
        report("rough", &s, &r);
        all_running(&s, &r);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.own_input_bad, 0);
        BN_CHECK_EQ_I64(r.desync_tick, BN_NET_NO_TICK);
        BN_CHECK(r.checks_ok >= 3u * 58u);
        BN_CHECK(r.net_lost > r.net_sent / 8);
        fold_rough = r.fold;
        /* повтор — то же самое до бита */
        result r2;
        run(&s, &r2);
        BN_CHECK_EQ_U64(r2.fold, r.fold);
        BN_CHECK_EQ_I64(r2.net_lost, r.net_lost);
        BN_CHECK_EQ_I64(r2.elapsed_ms, r.elapsed_ms);
        printf("rough fold 0x%016llx\n", (unsigned long long)fold_rough);
        BN_CHECK_EQ_U64(fold_rough, BN_NET_FNV);
    }
    /* 3. Порча состояния узла 2 после тика 500 — хост ловит на сверке 540, все останавливаются */
    {
        scen s = { 4, 10, 10, 0, 0, 0, 0, 1200, 3, 0, 1, 2, 500, 0, 0, 33 };
        run(&s, &r);
        report("corrupt", &s, &r);
        BN_CHECK_EQ_I64(r.desync_tick, 540);
        BN_CHECK_EQ_I64(r.desync_player, 2);
        for (int32_t i = 0; i < 4; ++i) BN_CHECK_EQ_I64(r.state[i], BN_NET_DESYNC);
        BN_CHECK_EQ_I64(r.first_mismatch, 499);
    }
    /* 4. Клиент 3 пропадает на 4-й секунде: хост отключает его, остальные играют дальше */
    {
        scen s = { 4, 10, 10, 0, 0, 0, 0, 1200, 3, 0, 1, 0, 0, 3, 4000, 44 };
        run(&s, &r);
        report("drop", &s, &r);
        BN_CHECK(r.dropped[3]);
        BN_CHECK_EQ_I64(r.state[0], BN_NET_RUNNING);
        BN_CHECK_EQ_I64(r.state[1], BN_NET_RUNNING);
        BN_CHECK_EQ_I64(r.state[2], BN_NET_RUNNING);
        BN_CHECK_EQ_I64(r.state[3], BN_NET_CLOSED);
        BN_CHECK(r.ticks[0] >= 1200 && r.ticks[1] >= 1200 && r.ticks[2] >= 1200);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.desync_tick, BN_NET_NO_TICK);
    }
    /* 5. Далёкий клиент (в одну сторону 125 мс, D = 3 — мало): без срока ожидания игра идёт в его
     *    темпе; со сроком 40 мс хост подставляет его последний ввод — темп обычный; рассинхронизации
     *    нет в обоих случаях */
    {
        scen s = { 3, 10, 0, 0, 0, 2, 120, 900, 3, 0, 0, 0, 0, 0, 0, 55 };
        run(&s, &r);
        report("far", &s, &r);
        const uint32_t stall_wait = r.host_stall_frames;
        for (int32_t i = 0; i < s.nplayers; ++i) BN_CHECK_EQ_I64(r.state[i], BN_NET_RUNNING);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.late_ticks, 0);
        BN_CHECK(stall_wait > 100);
        BN_CHECK(r.speed_pct < 50);                  /* lockstep: игра идёт в темпе самого далёкого */
        s.late_ms = 40;
        run(&s, &r);
        report("far+late", &s, &r);
        all_running(&s, &r);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK(r.late_ticks > 0);
        BN_CHECK(r.host_stall_frames < stall_wait / 2);
        BN_CHECK(r.speed_pct >= 90);
    }
    /* 6. Один игрок — игра без сети сразу; 8 игроков — кадр влезает в пакет */
    {
        scen s = { 1, 0, 0, 0, 0, 0, 0, 300, 3, 0, 0, 0, 0, 0, 0, 66 };
        run(&s, &r);
        report("solo", &s, &r);
        BN_CHECK_EQ_I64(r.state[0], BN_NET_RUNNING);
        BN_CHECK(r.ticks[0] >= 300);
        scen s6 = { 6, 20, 20, 100, 0, 0, 0, 600, 0, 0, 0, 0, 0, 0, 0, 67 };
        run(&s6, &r);
        report("six", &s6, &r);
        all_running(&s6, &r);
        BN_CHECK_EQ_I64(r.mismatches, 0);
        BN_CHECK_EQ_I64(r.own_input_bad, 0);
    }

    for (int32_t i = 0; i < NODES_MAX; ++i) free(g_hash[i]);
    printf("test_net: %d checks, %d failures\n", bn_test_checks, bn_test_failures);
    return bn_test_failures ? 1 : 0;
}
