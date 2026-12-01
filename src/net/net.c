/*
 * net.c — ядро сети: протокол, сессии хоста и клиента (см. bn_net.h, ADR-0015).
 *
 * Пакет: 'B' 'N' версия тип, u32 номер игры, дальше — по типу (little-endian):
 *   HELLO   (клиент → хост): u32 nonce, u64 хэш содержимого
 *   WELCOME (хост → клиент): u32 nonce, u8 игрок, u8 игроков, u8 D, u8 K, u64 сид, u64 хэш содержимого,
 *                            u16 late_ms, u16 drop_ms
 *   REJECT  (хост → клиент): u32 nonce, u8 причина
 *   INPUT   (клиент → хост): u32 время клиента, u16 RTT, u32 кадров есть, u8 хэшей, [u32 тик, u64 хэш]…,
 *                            u32 первый тик, u8 тиков, ввод разностью
 *   BYE     (кто выходит): без полей — хост отключает игрока сразу, клиент закрывает игру
 *   FRAMES  (хост → клиент): u32 эхо времени клиента, u32 ввода есть, u32 тик рассинхронизации,
 *                            u8 игра идёт, u8 D, u32 первый тик, u8 тиков, u8 игроков,
 *                            кадры разностью (тик за тиком)
 * Клиент после WELCOME знает свой номер и шлёт INPUT без ввода (подтверждения и RTT); игра у него
 * начинается с первого FRAMES с флагом «игра идёт» — в нём окончательная задержка D.
 * Ввод разностью: байт маски (fvel, svel, ang, horiz, buttons), затем изменившиеся поля; база —
 * ввод того же игрока на предыдущем тике в этом же пакете (у первого — нулевой ввод).
 */
#include "bn_net.h"
#include <string.h>

enum { PT_HELLO = 1, PT_WELCOME, PT_REJECT, PT_INPUT, PT_FRAMES, PT_BYE };

/* ---- запись и чтение little-endian ------------------------------------- */
typedef struct { uint8_t *p; size_t n, cap; int bad; } wr;
typedef struct { const uint8_t *p; size_t n, pos; int bad; } rd;

static void w8(wr *w, uint32_t v)
{
    if (w->n + 1 > w->cap) { w->bad = 1; return; }
    w->p[w->n++] = (uint8_t)v;
}
static void w16(wr *w, uint32_t v) { w8(w, v & 0xFFu); w8(w, (v >> 8) & 0xFFu); }
static void w32(wr *w, uint32_t v) { w16(w, v & 0xFFFFu); w16(w, v >> 16); }
static void w64(wr *w, uint64_t v) { w32(w, (uint32_t)v); w32(w, (uint32_t)(v >> 32)); }

static uint32_t r8(rd *r)
{
    if (r->pos + 1 > r->n) { r->bad = 1; return 0; }
    return r->p[r->pos++];
}
static uint32_t r16(rd *r) { uint32_t a = r8(r); return a | (r8(r) << 8); }
static uint32_t r32(rd *r) { uint32_t a = r16(r); return a | (r16(r) << 16); }
static uint64_t r64(rd *r) { uint64_t a = r32(r); return a | ((uint64_t)r32(r) << 32); }

/* ---- ввод разностью ----------------------------------------------------- */
enum { F_FVEL = 1, F_SVEL = 2, F_ANG = 4, F_HORIZ = 8, F_BTN = 16 };
#define INPUT_MAX_BYTES 13

static void put_input(wr *w, const bn_input *in, const bn_input *prev)
{
    uint32_t m = 0;
    if (in->fvel != prev->fvel)       m |= F_FVEL;
    if (in->svel != prev->svel)       m |= F_SVEL;
    if (in->ang != prev->ang)         m |= F_ANG;
    if (in->horiz != prev->horiz)     m |= F_HORIZ;
    if (in->buttons != prev->buttons) m |= F_BTN;
    w8(w, m);
    if (m & F_FVEL)  w16(w, (uint16_t)in->fvel);
    if (m & F_SVEL)  w16(w, (uint16_t)in->svel);
    if (m & F_ANG)   w16(w, in->ang);
    if (m & F_HORIZ) w16(w, (uint16_t)in->horiz);
    if (m & F_BTN)   w32(w, in->buttons);
}

static void get_input(rd *r, bn_input *in, const bn_input *prev)
{
    const uint32_t m = r8(r);
    *in = *prev;
    if (m & ~31u) { r->bad = 1; return; }
    if (m & F_FVEL)  in->fvel = (int16_t)r16(r);
    if (m & F_SVEL)  in->svel = (int16_t)r16(r);
    if (m & F_ANG)   in->ang = (uint16_t)r16(r);
    if (m & F_HORIZ) in->horiz = (int16_t)r16(r);
    if (m & F_BTN)   in->buttons = r32(r);
}

static const bn_input k_zero = { 0, 0, 0, 0, 0 };   /* MSVC: const без инициализатора — C4132 */

static void header(wr *w, uint32_t type, uint32_t session)
{
    w8(w, 'B'); w8(w, 'N'); w8(w, BN_NET_PROTO); w8(w, type);
    w32(w, session);
}

/* ---- общее -------------------------------------------------------------- */
void bn_net_config_default(bn_net_config *c)
{
    memset(c, 0, sizeof *c);
    c->session    = 1;
    c->seed       = 1;
    c->nplayers   = 2;
    c->delay      = 3;
    c->hash_every = 60;
    c->late_ms    = 0;
    c->drop_ms    = 5000;
}

uint8_t bn_net_delay_for_rtt(int32_t rtt_ms)
{
    if (rtt_ms < 0) rtt_ms = 0;
    int32_t d = ((rtt_ms + 40) * 60 + 999) / 1000;
    return (uint8_t)(d < 3 ? 3 : (d > 30 ? 30 : d));
}

static void clamp_config(bn_net_config *c)
{
    if (c->nplayers < 1) c->nplayers = 1;
    if (c->nplayers > BN_MAX_PLAYERS) c->nplayers = BN_MAX_PLAYERS;
    if (c->delay > 60) c->delay = 60;            /* 0 — автозадержка (хост, до старта) */
    if (c->hash_every < 1) c->hash_every = 1;
    if (c->drop_ms < 100) c->drop_ms = 100;
}

static void reset_common(bn_net_session *s)
{
    memset(s, 0, sizeof *s);
    for (int32_t i = 0; i < BN_NET_WINDOW; ++i) {
        s->frame_tick[i] = BN_NET_NO_TICK;
        for (int32_t p = 0; p < BN_MAX_PLAYERS; ++p) s->in_tick[i][p] = BN_NET_NO_TICK;
    }
    for (int32_t i = 0; i < BN_NET_HASH_RING; ++i) {
        s->my_hash_tick[i] = BN_NET_NO_TICK;
        for (int32_t p = 0; p < BN_MAX_PLAYERS; ++p) s->peer_hash_tick[p][i] = BN_NET_NO_TICK;
    }
    for (int32_t p = 0; p < BN_MAX_PLAYERS; ++p) s->peer[p].conn = -1;
    s->reject_conn   = -1;
    s->desync_tick   = BN_NET_NO_TICK;
    s->desync_player = -1;
    s->hash_last     = BN_NET_NO_TICK;
}

/* Ввод на тики [0, D) у всех нулевой: свой ввод узел отдаёт после симуляции тика T − D. */
static void start_running(bn_net_session *s)
{
    s->state      = BN_NET_RUNNING;
    s->next_sim   = 0;
    s->local_next = s->cfg.delay;
    for (uint32_t t = 0; t < s->cfg.delay; ++t) s->local[t % BN_NET_WINDOW] = k_zero;
}

static void mark_desync(bn_net_session *s, uint32_t tick, int32_t player)
{
    if (s->desync_tick == BN_NET_NO_TICK || tick < s->desync_tick) {
        s->desync_tick   = tick;
        s->desync_player = player;
    }
    s->state = BN_NET_DESYNC;
}

static uint32_t hash_slot(const bn_net_session *s, uint32_t tick)
{
    return (tick / s->cfg.hash_every) % BN_NET_HASH_RING;
}

/* ---- хост --------------------------------------------------------------- */
void bn_net_host_init(bn_net_session *s, const bn_net_config *cfg)
{
    reset_common(s);
    s->role = BN_NET_HOST;
    s->me   = 0;
    s->cfg  = *cfg;
    clamp_config(&s->cfg);
    s->state = BN_NET_LOBBY;
    if (s->cfg.nplayers == 1) bn_net_host_start(s);
}

int bn_net_host_start(bn_net_session *s)
{
    if (s->role != BN_NET_HOST || s->state != BN_NET_LOBBY) return -1;
    if (s->cfg.delay == 0) {
        int32_t rtt = 0;
        for (int32_t p = 1; p < s->cfg.nplayers; ++p)
            if (s->peer[p].joined && s->peer[p].rtt_max > rtt) rtt = s->peer[p].rtt_max;
        s->cfg.delay = bn_net_delay_for_rtt(rtt);
    }
    start_running(s);
    for (int32_t p = 1; p < s->cfg.nplayers; ++p) {
        bn_net_peer *P = &s->peer[p];
        for (uint32_t t = 0; t < s->cfg.delay; ++t) {
            s->in[t % BN_NET_WINDOW][p]      = k_zero;
            s->in_tick[t % BN_NET_WINDOW][p] = t;
        }
        P->inputs_have = s->cfg.delay;
        P->heard_ms    = s->now_ms;
        if (P->conn < 0) { P->dropped = 1; P->dropped_at = 0; }   /* не пришёл — стоит */
    }
    return 0;
}

static int32_t host_slot_of(const bn_net_session *s, int32_t conn)
{
    for (int32_t p = 1; p < s->cfg.nplayers; ++p)
        if (s->peer[p].conn == conn) return p;
    return -1;
}

/* Собрать готовые кадры: свой ввод есть, ввод каждого клиента пришёл или он отключён. need —
 * симуляции хоста нужен кадр next_sim прямо сейчас (bn_net_pop): только для него, если задан
 * срок late_ms, ввод опоздавшего подставляется — после ожидания late_ms, а пока игрок опаздывает,
 * сразу. Раньше времени кадры с подстановкой не собираются: успевший ввод не пропадает. */
static void host_assemble(bn_net_session *s, int32_t need)
{
    if (s->role != BN_NET_HOST || s->state != BN_NET_RUNNING) return;
    uint32_t min_ack = s->frames_have;
    for (int32_t p = 1; p < s->cfg.nplayers; ++p) {
        const bn_net_peer *P = &s->peer[p];
        if (P->conn >= 0 && !P->dropped && P->frames_acked < min_ack) min_ack = P->frames_acked;
    }
    while (s->frames_have < s->local_next) {
        const uint32_t T = s->frames_have, slot = T % BN_NET_WINDOW;
        if (T - min_ack >= BN_NET_WINDOW - BN_NET_MAX_SEND) break;     /* отставший не успеет получить */
        const int32_t urgent = need && T == s->next_sim && s->cfg.late_ms;
        bn_input f[BN_MAX_PLAYERS];
        uint32_t subst = 0;
        memset(f, 0, sizeof f);
        f[0] = s->local[slot];
        int ready = 1;
        for (int32_t p = 1; p < s->cfg.nplayers; ++p) {
            bn_net_peer *P = &s->peer[p];
            if (P->inputs_have > T && s->in_tick[slot][p] == T) f[p] = s->in[slot][p];
            else if (P->dropped && T >= P->dropped_at) f[p] = k_zero;
            else if (urgent && (P->late || (s->wait_started && s->now_ms - s->wait_since_ms >= s->cfg.late_ms))) {
                f[p] = P->last;
                subst |= 1u << p;
            } else ready = 0;
        }
        if (!ready) {
            if (urgent && !s->wait_started) { s->wait_started = 1; s->wait_since_ms = s->now_ms; }
            break;
        }
        for (int32_t p = 0; p < s->cfg.nplayers; ++p) {
            s->frame[slot][p] = f[p];
            if (p == 0) continue;
            bn_net_peer *P = &s->peer[p];
            if (subst & (1u << p)) { P->late = 1; P->late_ticks++; }
            else if (!P->dropped) { P->late = 0; P->last = f[p]; }
        }
        s->frame_tick[slot] = T;
        s->frames_have++;
        s->wait_started = 0;
    }
}

static void host_compare(bn_net_session *s, int32_t p, uint32_t tick, uint64_t h)
{
    const uint32_t i = hash_slot(s, tick);
    if (tick <= s->peer[p].hash_checked) return;
    if (s->my_hash_tick[i] == tick) {
        if (s->my_hash[i] == h) s->checks_ok++;
        else mark_desync(s, tick, p);
        s->peer[p].hash_checked = tick;
    } else {
        s->peer_hash[p][i]      = h;
        s->peer_hash_tick[p][i] = tick;
    }
}

/* Игрок соединения conn ушёл (BYE или закрытое соединение): до старта место освобождается, в игре —
 * отключение сразу. */
static int host_leave(bn_net_session *s, int32_t conn)
{
    const int32_t p = host_slot_of(s, conn);
    if (p < 0) return -1;
    bn_net_peer *P = &s->peer[p];
    if (s->state == BN_NET_LOBBY) {
        memset(P, 0, sizeof *P);
        P->conn = -1;
        s->all_joined = 0;
    } else if (!P->dropped) {
        P->dropped    = 1;
        P->left       = 1;
        P->dropped_at = P->inputs_have > s->frames_have ? P->inputs_have : s->frames_have;
    }
    return 0;
}

void bn_net_host_conn_lost(bn_net_session *s, int32_t conn)
{
    if (s->role == BN_NET_HOST) host_leave(s, conn);
}

static int host_receive(bn_net_session *s, int32_t conn, uint32_t type, rd *r)
{
    if (type == PT_HELLO) {
        const uint32_t nonce = r32(r);
        const uint64_t content = r64(r);
        if (r->bad) return -1;
        for (int32_t p = 1; p < s->cfg.nplayers; ++p)          /* повтор приветствия */
            if (s->peer[p].conn >= 0 && s->peer[p].nonce == nonce) {
                s->peer[p].conn = conn;
                s->peer[p].heard_ms = s->now_ms;
                return 0;
            }
        int32_t code = BN_NET_REJ_NONE, slot = -1;
        if (content != s->cfg.content_hash) code = BN_NET_REJ_CONTENT;
        else if (s->state != BN_NET_LOBBY) code = BN_NET_REJ_FULL;
        else {
            for (int32_t p = 1; p < s->cfg.nplayers && slot < 0; ++p)
                if (s->peer[p].conn < 0) slot = p;
            if (slot < 0) code = BN_NET_REJ_FULL;
        }
        if (code) {
            s->reject_conn = conn; s->reject_nonce = nonce; s->reject_code = code;
            return 0;
        }
        bn_net_peer *P = &s->peer[slot];
        memset(P, 0, sizeof *P);
        P->conn     = conn;
        P->nonce    = nonce;
        P->heard_ms = s->now_ms;
        return 0;
    }
    if (type == PT_BYE) return host_leave(s, conn);
    if (type != PT_INPUT) return -1;
    const int32_t p = host_slot_of(s, conn);
    if (p < 0) return -1;
    bn_net_peer *P = &s->peer[p];
    const uint32_t t_client = r32(r);
    const uint32_t rtt      = r16(r);
    const uint32_t ack      = r32(r);
    const uint32_t nh       = r8(r);
    uint32_t ht[4]; uint64_t hv[4];
    if (nh > 4) return -1;
    for (uint32_t i = 0; i < nh; ++i) { ht[i] = r32(r); hv[i] = r64(r); }
    const uint32_t first = r32(r), count = r8(r);
    if (r->bad || count > BN_NET_MAX_SEND) return -1;
    bn_input prev = k_zero, in;
    bn_input got[BN_NET_MAX_SEND];
    for (uint32_t i = 0; i < count; ++i) { get_input(r, &in, &prev); prev = in; got[i] = in; }
    if (r->bad) return -1;

    if (!P->joined) { P->joined = 1; P->joined_ms = s->now_ms; }
    P->heard_ms = s->now_ms;
    P->time_echo = t_client;
    P->time_echo_at = s->now_ms;
    P->rtt_ms = (int32_t)rtt;
    if (P->rtt_ms > P->rtt_max) P->rtt_max = P->rtt_ms;
    if (ack > P->frames_acked && ack <= s->frames_have) P->frames_acked = ack;
    if (s->state == BN_NET_LOBBY || P->dropped) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t t = first + i;
        if (t < P->inputs_have || t >= s->frames_have + BN_NET_WINDOW - 1) continue;
        s->in[t % BN_NET_WINDOW][p]      = got[i];
        s->in_tick[t % BN_NET_WINDOW][p] = t;
    }
    while (s->in_tick[P->inputs_have % BN_NET_WINDOW][p] == P->inputs_have) P->inputs_have++;
    for (uint32_t i = 0; i < nh; ++i)
        if (ht[i] && ht[i] % s->cfg.hash_every == 0) host_compare(s, p, ht[i], hv[i]);
    return 0;
}

/* Лобби: все пришли (прислали ввод после приглашения) — начать; с автозадержкой — после секунды
 * замеров RTT (берётся наибольший: разброс задержки тоже надо покрыть). */
static void host_lobby(bn_net_session *s)
{
    if (s->state != BN_NET_LOBBY) return;
    int32_t all = 1;
    for (int32_t p = 1; p < s->cfg.nplayers; ++p)
        if (s->peer[p].conn < 0 || !s->peer[p].joined) all = 0;
    if (!all) { s->all_joined = 0; return; }
    if (!s->all_joined) { s->all_joined = 1; s->all_joined_ms = s->now_ms; }
    if (s->cfg.delay || s->now_ms - s->all_joined_ms >= 1000) bn_net_host_start(s);
}

static void host_timeouts(bn_net_session *s)
{
    if (s->state != BN_NET_RUNNING) return;
    for (int32_t p = 1; p < s->cfg.nplayers; ++p) {
        bn_net_peer *P = &s->peer[p];
        if (P->conn < 0 || P->dropped) continue;
        if (s->now_ms - P->heard_ms > s->cfg.drop_ms) {
            P->dropped    = 1;
            P->dropped_at = P->inputs_have > s->frames_have ? P->inputs_have : s->frames_have;
        }
    }
}

static size_t host_packet(bn_net_session *s, int32_t k, int32_t *conn, wr *w)
{
    if (k == BN_MAX_PLAYERS) {                       /* отказ */
        if (s->reject_conn < 0) return 0;
        *conn = s->reject_conn;
        header(w, PT_REJECT, s->cfg.session);
        w32(w, s->reject_nonce);
        w8(w, (uint32_t)s->reject_code);
        s->reject_conn = -1;
        return w->bad ? 0 : w->n;
    }
    if (k < 1 || k >= s->cfg.nplayers) return 0;
    bn_net_peer *P = &s->peer[k];
    if (P->conn < 0 || P->dropped) return 0;
    *conn = P->conn;
    if (!P->joined) {
        header(w, PT_WELCOME, s->cfg.session);
        w32(w, P->nonce);
        w8(w, (uint32_t)k);
        w8(w, s->cfg.nplayers);
        w8(w, s->cfg.delay);
        w8(w, s->cfg.hash_every);
        w64(w, s->cfg.seed);
        w64(w, s->cfg.content_hash);
        w16(w, s->cfg.late_ms);
        w16(w, s->cfg.drop_ms);
        return w->bad ? 0 : w->n;
    }
    header(w, PT_FRAMES, s->cfg.session);
    w32(w, P->time_echo ? P->time_echo + (s->now_ms - P->time_echo_at) : 0);
    w32(w, P->inputs_have);
    w32(w, s->desync_tick);
    w8(w, s->state != BN_NET_LOBBY);
    w8(w, s->cfg.delay);
    const uint32_t first = P->frames_acked;
    uint32_t count = s->frames_have > first ? s->frames_have - first : 0;
    if (count > BN_NET_MAX_SEND) count = BN_NET_MAX_SEND;
    /* сколько тиков влезет (худший случай — все поля изменились) */
    const size_t per_tick = (size_t)s->cfg.nplayers * INPUT_MAX_BYTES, room = w->cap - w->n - 6;
    if (count > room / per_tick) count = (uint32_t)(room / per_tick);
    w32(w, first);
    w8(w, count);
    w8(w, s->cfg.nplayers);
    bn_input prev[BN_MAX_PLAYERS];
    for (int32_t p = 0; p < BN_MAX_PLAYERS; ++p) prev[p] = k_zero;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t slot = (first + i) % BN_NET_WINDOW;
        for (int32_t p = 0; p < s->cfg.nplayers; ++p) {
            put_input(w, &s->frame[slot][p], &prev[p]);
            prev[p] = s->frame[slot][p];
        }
    }
    return w->bad ? 0 : w->n;
}

/* ---- клиент ------------------------------------------------------------- */
void bn_net_client_init(bn_net_session *s, uint64_t content_hash, uint32_t nonce, uint32_t now_ms)
{
    reset_common(s);
    bn_net_config_default(&s->cfg);
    s->cfg.session      = 0;
    s->cfg.content_hash = content_hash;
    s->role   = BN_NET_CLIENT;
    s->me     = -1;
    s->state  = BN_NET_LOBBY;
    s->nonce  = nonce ? nonce : 1u;
    s->now_ms = now_ms;
    s->host_heard_ms = now_ms;
}

static int client_receive(bn_net_session *s, uint32_t type, uint32_t session, rd *r)
{
    if (type == PT_WELCOME) {
        const uint32_t nonce = r32(r);
        bn_net_config c;
        memset(&c, 0, sizeof c);
        const uint32_t slot = r8(r);
        c.session    = session;
        c.nplayers   = (uint8_t)r8(r);
        c.delay      = (uint8_t)r8(r);
        c.hash_every = (uint8_t)r8(r);
        c.seed       = r64(r);
        c.content_hash = r64(r);
        c.late_ms    = (uint16_t)r16(r);
        c.drop_ms    = (uint16_t)r16(r);
        if (r->bad || nonce != s->nonce) return -1;
        if (s->state != BN_NET_LOBBY || s->me >= 0) return 0;   /* повтор приглашения */
        if (slot < 1 || slot >= c.nplayers || c.content_hash != s->cfg.content_hash) return -1;
        s->cfg = c;
        clamp_config(&s->cfg);
        s->me = (int32_t)slot;
        s->host_heard    = 1;
        s->host_heard_ms = s->now_ms;
        return 0;
    }
    if (type == PT_BYE) {
        if (s->me < 0 || session != s->cfg.session || s->state == BN_NET_CLOSED) return -1;
        s->reject_reason = BN_NET_REJ_HOST_LEFT;
        s->state = BN_NET_CLOSED;
        return 0;
    }
    if (type == PT_REJECT) {
        const uint32_t nonce = r32(r), code = r8(r);
        if (r->bad || nonce != s->nonce || s->state != BN_NET_LOBBY) return -1;
        s->reject_reason = (int32_t)code;
        s->state = BN_NET_CLOSED;
        return 0;
    }
    if (type != PT_FRAMES || s->me < 0 || s->state == BN_NET_CLOSED || session != s->cfg.session) return -1;
    const uint32_t echo = r32(r), ack = r32(r), desync = r32(r), started = r8(r), delay = r8(r);
    const uint32_t first = r32(r), count = r8(r), np = r8(r);
    if (r->bad || np != s->cfg.nplayers || count > BN_NET_MAX_SEND) return -1;
    if (s->state == BN_NET_LOBBY && started) {                 /* игра началась: окончательная D */
        if (delay < 1) return -1;
        s->cfg.delay = (uint8_t)delay;
        start_running(s);
        s->inputs_acked = s->cfg.delay;
    }
    bn_input prev[BN_MAX_PLAYERS], f[BN_NET_MAX_SEND][BN_MAX_PLAYERS];
    for (int32_t p = 0; p < BN_MAX_PLAYERS; ++p) prev[p] = k_zero;
    for (uint32_t i = 0; i < count; ++i)
        for (uint32_t p = 0; p < np; ++p) { get_input(r, &f[i][p], &prev[p]); prev[p] = f[i][p]; }
    if (r->bad) return -1;
    s->host_heard_ms = s->now_ms;
    if (echo) s->rtt_ms = (int32_t)(s->now_ms - echo);
    if (ack > s->inputs_acked && ack <= s->local_next) s->inputs_acked = ack;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t t = first + i, slot = t % BN_NET_WINDOW;
        if (t < s->frames_have || t >= s->next_sim + BN_NET_WINDOW - 1 || s->frame_tick[slot] == t) continue;
        memset(s->frame[slot], 0, sizeof s->frame[slot]);
        memcpy(s->frame[slot], f[i], np * sizeof(bn_input));
        s->frame_tick[slot] = t;
    }
    while (s->frame_tick[s->frames_have % BN_NET_WINDOW] == s->frames_have) s->frames_have++;
    if (desync != BN_NET_NO_TICK) mark_desync(s, desync, -1);
    return 0;
}

static size_t client_packet(bn_net_session *s, int32_t k, int32_t *conn, wr *w)
{
    if (k != 0 || s->state == BN_NET_CLOSED) return 0;
    *conn = 0;
    if (s->state == BN_NET_LOBBY && s->me < 0) {
        header(w, PT_HELLO, 0);
        w32(w, s->nonce);
        w64(w, s->cfg.content_hash);
        return w->bad ? 0 : w->n;
    }
    header(w, PT_INPUT, s->cfg.session);
    w32(w, s->now_ms ? s->now_ms : 1u);
    w16(w, (uint32_t)(s->rtt_ms < 0 ? 0 : (s->rtt_ms > 65535 ? 65535 : s->rtt_ms)));
    w32(w, s->frames_have);
    /* две последние свои проверки (у хоста сверка повторяется без вреда) */
    uint32_t nh = 0, ht[2]; uint64_t hv[2];
    if (s->hash_last != BN_NET_NO_TICK) {
        for (uint32_t j = 0; j < 2; ++j) {
            const uint32_t K = s->cfg.hash_every;
            if (s->hash_last < j * K) break;
            const uint32_t t = s->hash_last - j * K, i = hash_slot(s, t);
            if (t == 0 || s->my_hash_tick[i] != t) break;
            ht[nh] = t; hv[nh] = s->my_hash[i]; nh++;
        }
    }
    w8(w, nh);
    for (uint32_t i = 0; i < nh; ++i) { w32(w, ht[i]); w64(w, hv[i]); }
    const uint32_t first = s->inputs_acked;
    uint32_t count = s->local_next > first ? s->local_next - first : 0;
    if (count > BN_NET_MAX_SEND) count = BN_NET_MAX_SEND;
    w32(w, first);
    w8(w, count);
    bn_input prev = k_zero;
    for (uint32_t i = 0; i < count; ++i) {
        const bn_input *in = &s->local[(first + i) % BN_NET_WINDOW];
        put_input(w, in, &prev);
        prev = *in;
    }
    return w->bad ? 0 : w->n;
}

/* ---- общий интерфейс ---------------------------------------------------- */
int bn_net_receive(bn_net_session *s, uint32_t now_ms, int32_t conn, const uint8_t *data, size_t len)
{
    s->now_ms = now_ms;
    rd r = { data, len, 0, 0 };
    if (r8(&r) != 'B' || r8(&r) != 'N' || r8(&r) != BN_NET_PROTO) { s->bad_pkts++; return -1; }
    const uint32_t type = r8(&r), session = r32(&r);
    if (r.bad) { s->bad_pkts++; return -1; }
    int rc;
    if (s->role == BN_NET_HOST) {
        if (type != PT_HELLO && session != s->cfg.session) { s->bad_pkts++; return -1; }
        rc = host_receive(s, conn, type, &r);
    } else {
        rc = client_receive(s, type, session, &r);
    }
    if (rc < 0) s->bad_pkts++;
    else { s->recv_pkts++; s->recv_bytes += len; }
    return rc;
}

void bn_net_update(bn_net_session *s, uint32_t now_ms)
{
    s->now_ms = now_ms;
    if (s->role == BN_NET_HOST) {
        host_lobby(s);
        host_timeouts(s);
        host_assemble(s, 0);
    } else if ((s->state == BN_NET_RUNNING || s->state == BN_NET_LOBBY) && s->host_heard &&
               now_ms - s->host_heard_ms > s->cfg.drop_ms) {
        s->reject_reason = BN_NET_REJ_TIMEOUT;
        s->state = BN_NET_CLOSED;
    }
}

size_t bn_net_bye(bn_net_session *s, int32_t k, int32_t *conn, uint8_t out[BN_NET_MAX_PACKET])
{
    wr w = { out, 0, BN_NET_MAX_PACKET, 0 };
    *conn = -1;
    if (s->role == BN_NET_HOST) {
        if (k < 1 || k >= s->cfg.nplayers || s->peer[k].conn < 0 || s->peer[k].dropped) return 0;
        *conn = s->peer[k].conn;
    } else {
        if (k != 0 || s->me < 0 || s->state == BN_NET_CLOSED) return 0;
        *conn = 0;
    }
    header(&w, PT_BYE, s->cfg.session);
    return w.bad ? 0 : w.n;
}

size_t bn_net_packet(bn_net_session *s, uint32_t now_ms, int32_t k, int32_t *conn, uint8_t out[BN_NET_MAX_PACKET])
{
    s->now_ms = now_ms;
    wr w = { out, 0, BN_NET_MAX_PACKET, 0 };
    *conn = -1;
    const size_t n = s->role == BN_NET_HOST ? host_packet(s, k, conn, &w) : client_packet(s, k, conn, &w);
    if (n) { s->sent_pkts++; s->sent_bytes += n; }
    return n;
}

int bn_net_pop(bn_net_session *s, bn_input inputs[BN_MAX_PLAYERS])
{
    if (s->state != BN_NET_RUNNING) return 0;
    if (s->role == BN_NET_HOST && s->next_sim >= s->frames_have) host_assemble(s, 1);
    if (s->next_sim >= s->frames_have) return 0;
    const uint32_t slot = s->next_sim % BN_NET_WINDOW;
    memset(inputs, 0, sizeof(bn_input) * BN_MAX_PLAYERS);
    memcpy(inputs, s->frame[slot], (size_t)s->cfg.nplayers * sizeof(bn_input));
    s->next_sim++;
    return 1;
}

int bn_net_push_local(bn_net_session *s, const bn_input *in)
{
    if (s->state != BN_NET_RUNNING || s->local_next - s->next_sim >= s->cfg.delay) return -1;
    s->local[s->local_next % BN_NET_WINDOW] = *in;
    s->local_next++;
    if (s->role == BN_NET_HOST) host_assemble(s, 0);
    return 0;
}

void bn_net_report_hash(bn_net_session *s, uint32_t tick, uint64_t hash)
{
    if (tick == 0 || tick % s->cfg.hash_every) return;
    const uint32_t i = hash_slot(s, tick);
    s->my_hash[i]      = hash;
    s->my_hash_tick[i] = tick;
    s->hash_last       = tick;
    if (s->role != BN_NET_HOST) return;
    for (int32_t p = 1; p < s->cfg.nplayers; ++p)
        if (s->peer_hash_tick[p][i] == tick) {
            if (s->peer_hash[p][i] == hash) s->checks_ok++;
            else mark_desync(s, tick, p);
            s->peer_hash_tick[p][i] = BN_NET_NO_TICK;
            s->peer[p].hash_checked = tick;
        }
}

const bn_input *bn_net_pending_local(const bn_net_session *s, uint32_t tick)
{
    if (tick < s->next_sim || tick >= s->local_next) return NULL;
    return &s->local[tick % BN_NET_WINDOW];
}
