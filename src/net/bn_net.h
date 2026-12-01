/*
 * bn_net.h — ядро сети (M10, ADR-0007, ADR-0015): lockstep по вводу, звезда через хоста.
 *
 * Игрок 0 — хост. Клиенты шлют хосту свой ввод; хост собирает КАДР ТИКА (ввод всех игроков на
 * тик T) и рассылает кадры всем. Каждый узел, хост тоже, симулирует только кадры хоста, по
 * порядку. Свой ввод на тик T узел отдаёт после симуляции тика T − D (D — задержка ввода).
 *
 * Пакеты — как датаграммы UDP: теряются, приходят не по порядку, дважды. Таймеров повтора нет:
 * каждый пакет несёт всё, что адресат ещё не подтвердил (ввод клиента, кадры хоста).
 *
 * Ядро чистое, как симуляция (sim_purity): ни часов, ни сокетов, ни float. Время — миллисекунды,
 * которые передаёт приложение; адресаты — номера соединений транспорта (conn).
 *
 * Цикл приложения:
 *   на каждую пришедшую датаграмму: bn_net_receive(s, now, conn, data, len);
 *   пока часы просят тик и bn_net_pop(s, inputs): симулировать тик; если тик кратен hash_every —
 *       bn_net_report_hash(s, tick, bn_sim_hash(...)); bn_net_push_local(s, &свой ввод);
 *   bn_net_update(s, now); для k = 0..BN_NET_MAX_DEST−1: len = bn_net_packet(s, now, k, &conn, buf) —
 *       если len > 0, послать buf в conn.
 */
#ifndef BN_NET_H
#define BN_NET_H

#include <stddef.h>
#include <stdint.h>
#include "sim/bn_input.h"

#define BN_NET_PROTO      1
#define BN_NET_MAX_PACKET 1200        /* меньше MTU: без фрагментации IP */
#define BN_NET_WINDOW     512         /* тиков в кольцах (8,5 с при 60 Гц) */
#define BN_NET_MAX_SEND   32          /* тиков ввода или кадров в одном пакете — не больше */
#define BN_NET_NO_TICK    0xFFFFFFFFu
#define BN_NET_MAX_DEST   (BN_MAX_PLAYERS + 1)   /* адресаты пакетов: игроки и «отказ» */
#define BN_NET_HASH_RING  32

enum { BN_NET_HOST = 0, BN_NET_CLIENT = 1 };
/* состояние сессии */
enum {
    BN_NET_LOBBY = 0,     /* хост ждёт игроков, клиент — приглашения */
    BN_NET_RUNNING,       /* игра идёт */
    BN_NET_DESYNC,        /* рассинхронизация: desync_tick — первый тик проверки с расхождением */
    BN_NET_CLOSED         /* хост пропал, отказал или закрыл игру */
};
/* почему хост отказал */
enum { BN_NET_REJ_NONE = 0, BN_NET_REJ_PROTO, BN_NET_REJ_CONTENT, BN_NET_REJ_FULL,
       BN_NET_REJ_HOST_LEFT,      /* хост вышел (BYE) */
       BN_NET_REJ_TIMEOUT };      /* хост замолчал дольше drop_ms */

typedef struct {
    uint32_t session;        /* номер игры (хост): пакеты чужих и прошлых игр отбрасываются */
    uint64_t content_hash;   /* движок, сценарии, карта, мод — у всех должен совпадать */
    uint64_t seed;           /* сид симуляции */
    uint8_t  nplayers;       /* 1..BN_MAX_PLAYERS */
    uint8_t  delay;          /* задержка ввода D, тиков (1..60); 0 — хост выберет по замеренной задержке */
    uint8_t  hash_every;     /* сверка хэша раз в столько тиков (1..255) */
    uint16_t late_ms;        /* хост: ждать отставшего не дольше, потом — его последний ввод (0 — ждать);
                              * пока он опаздывает, нужные кадры собираются без ожидания */
    uint16_t drop_ms;        /* молчит дольше — отключён */
} bn_net_config;

/* Настройки по умолчанию: 2 игрока, D = 3, сверка раз в 60 тиков, ждать всегда, отключение — 5 с. */
void bn_net_config_default(bn_net_config *c);
/* Задержка ввода для круговой задержки rtt_ms: путь туда и обратно, ожидание кадра на каждом
 * узле и запас — в тиках (3..30). */
uint8_t bn_net_delay_for_rtt(int32_t rtt_ms);

typedef struct {
    int32_t  conn;            /* соединение транспорта; −1 — место свободно */
    uint32_t nonce;           /* номер из приветствия клиента */
    int32_t  joined;          /* клиент прислал первый пакет ввода (приглашение дошло) */
    uint32_t joined_ms;
    uint32_t inputs_have;     /* хост получил ввод игрока на тики [0, inputs_have) подряд */
    uint32_t frames_acked;    /* игрок получил кадры [0, frames_acked) */
    uint32_t heard_ms;        /* когда хост слышал игрока последний раз */
    int32_t  dropped;         /* отключён: ввод с тика dropped_at — нулевой */
    uint32_t dropped_at;
    bn_input last;            /* последний пришедший ввод (подстановка за опоздавшего) */
    uint32_t time_echo, time_echo_at;   /* метка времени клиента и когда она пришла (для RTT) */
    int32_t  rtt_ms;          /* круговая задержка, как её меряет клиент */
    int32_t  rtt_max;         /* наибольшая за лобби (автозадержка) */
    uint32_t late_ticks;      /* тиков, на которые хост подставил ввод */
    int32_t  late;            /* опаздывает: нужный кадр собирается сразу, с его последним вводом */
    int32_t  left;            /* вышел сам (BYE), а не пропал */
    uint32_t hash_checked;    /* последний сверенный тик проверки (клиент шлёт хэш в нескольких пакетах) */
} bn_net_peer;

typedef struct {
    int32_t       role, me, state;
    bn_net_config cfg;
    uint32_t      now_ms;              /* время последнего вызова (receive, update, packet) */
    uint32_t      nonce;               /* клиент: номер в приветствии */
    int32_t       reject_reason;       /* клиент: почему отказали */

    uint32_t      next_sim;            /* следующий тик к симуляции */
    uint32_t      local_next;          /* следующий тик своего ввода (= next_sim + D) */
    uint32_t      frames_have;         /* кадры [0, frames_have) есть у узла подряд */
    bn_input      frame[BN_NET_WINDOW][BN_MAX_PLAYERS];
    uint32_t      frame_tick[BN_NET_WINDOW];
    bn_input      local[BN_NET_WINDOW];

    /* хост */
    bn_net_peer   peer[BN_MAX_PLAYERS];
    bn_input      in[BN_NET_WINDOW][BN_MAX_PLAYERS];
    uint32_t      in_tick[BN_NET_WINDOW][BN_MAX_PLAYERS];
    uint32_t      wait_since_ms;       /* нужный симуляции хоста кадр ждёт ввода с этого момента */
    int32_t       wait_started;
    int32_t       reject_conn;         /* кому ответить отказом (−1 — некому) */
    uint32_t      reject_nonce;
    int32_t       reject_code;
    uint32_t      all_joined_ms;       /* лобби: когда пришли все (автозадержка ждёт замеров RTT) */
    int32_t       all_joined;

    /* клиент */
    uint32_t      inputs_acked;        /* хост получил мой ввод [0, inputs_acked) */
    uint32_t      host_heard_ms;
    int32_t       host_heard;
    int32_t       rtt_ms;

    /* сверка хэшей: свои — по номеру проверки, у хоста ещё чужие, пока своего нет */
    uint64_t      my_hash[BN_NET_HASH_RING];
    uint32_t      my_hash_tick[BN_NET_HASH_RING];
    uint64_t      peer_hash[BN_MAX_PLAYERS][BN_NET_HASH_RING];
    uint32_t      peer_hash_tick[BN_MAX_PLAYERS][BN_NET_HASH_RING];
    uint32_t      hash_last;           /* последний свой тик проверки */
    uint32_t      checks_ok;           /* хост: совпавших сверок (игрок × тик) */
    uint32_t      desync_tick;
    int32_t       desync_player;

    /* счётчики */
    uint32_t      sent_pkts, recv_pkts, bad_pkts;
    uint64_t      sent_bytes, recv_bytes;
} bn_net_session;

/* Хост: игрок 0, ждёт cfg->nplayers − 1 клиентов; игра начинается, когда все пришли (с автозадержкой —
 * через 1 с замеров RTT) или по bn_net_host_start. */
void bn_net_host_init(bn_net_session *s, const bn_net_config *cfg);
/* Начать, не дожидаясь всех: недостающие игроки стоят (нулевой ввод); автозадержка — по
 * замерам пришедших. 0 — успех. */
int  bn_net_host_start(bn_net_session *s);
/* Клиент: content_hash — своё содержимое; nonce — случайный номер этого клиента. */
void bn_net_client_init(bn_net_session *s, uint64_t content_hash, uint32_t nonce, uint32_t now_ms);

/* Датаграмма от conn (у клиента — от хоста). 0 — принята, < 0 — отброшена. */
int  bn_net_receive(bn_net_session *s, uint32_t now_ms, int32_t conn, const uint8_t *data, size_t len);
/* Время: отключения, подстановка ввода, сборка кадров у хоста. */
void bn_net_update(bn_net_session *s, uint32_t now_ms);
/* Пакет адресату k (0..BN_NET_MAX_DEST−1): длина и *conn; 0 — этому адресату слать нечего. */
size_t bn_net_packet(bn_net_session *s, uint32_t now_ms, int32_t k, int32_t *conn, uint8_t out[BN_NET_MAX_PACKET]);

/* Хост: соединение conn закрылось (WebSocket: вкладка закрыта) — как BYE от этого игрока. */
void   bn_net_host_conn_lost(bn_net_session *s, int32_t conn);

/* Выход из игры: пакет BYE адресату k (как bn_net_packet; слать 2–3 раза — может потеряться). Хост,
 * получив BYE, сразу отключает игрока (его ввод — нулевой), клиент — закрывает игру (HOST_LEFT). */
size_t bn_net_bye(bn_net_session *s, int32_t k, int32_t *conn, uint8_t out[BN_NET_MAX_PACKET]);

/* Кадр следующего тика (next_sim) готов — в inputs ввод всех игроков, next_sim + 1. Иначе 0. */
int  bn_net_pop(bn_net_session *s, bn_input inputs[BN_MAX_PLAYERS]);
/* Свой ввод на тик local_next (вызывать после каждого bn_net_pop). 0 — успех. */
int  bn_net_push_local(bn_net_session *s, const bn_input *in);
/* Хэш состояния после тика tick (tick — число выполненных тиков, кратно hash_every). */
void bn_net_report_hash(bn_net_session *s, uint32_t tick, uint64_t hash);

/* Свой ввод, ещё не просимулированный (тики [next_sim, local_next)), — для предсказания. */
const bn_input *bn_net_pending_local(const bn_net_session *s, uint32_t tick);

#endif /* BN_NET_H */
