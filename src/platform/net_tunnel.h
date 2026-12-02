/*
 * net_tunnel.h — игра через интернет со страницы HTTPS: тоннель к хосту (ADR-0016, шаг 1).
 *
 * ЗАГЛУШКА. Интерфейс на месте, всё выключено (BN_TUNNEL_ENABLED 0): решение автора 2026-12-02 —
 * сделать позже, а пока видеть, куда это прикручивать (DEVLOG #037). Сейчас:
 *   - --tunnel и --net-password принимаются и честно отвечают «пока нет» (игра по локальной сети
 *     работает как раньше);
 *   - в меню (Esc) пункт «Internet game» серый, с объяснением;
 *   - пакеты Windows — место для cloudflared.exe помечено в packaging/windows/package.sh.
 *
 * Что будет здесь (ADR-0016):
 *   bn_tunnel_start — найти cloudflared (рядом с программой или в PATH), запустить
 *     «cloudflared tunnel --url http://localhost:ПОРТ» отдельным процессом (Windows — CreateProcess с
 *     каналом вывода, POSIX — posix_spawn), читать его вывод без блокировки;
 *   bn_tunnel_poll — из вывода взять адрес https://….trycloudflare.com: показать на экране и в
 *     консоли, его отправляют другу; браузер друга войдёт по wss://АДРЕС/net;
 *   bn_tunnel_stop — остановить процесс при выходе.
 * Пароль игры: его хэш войдёт в хэш содержимого в приветствии (main_loop.c, content для --host и
 * --join), без пароля чужой не войдёт. Пакет для Windows 7: cloudflared, собранный Go 1.20 (Go 1.21+
 * не работает на Windows 7) — проверить при реализации.
 * Браузер не ходит сюда никогда: тоннель запускает только хост-программа.
 */
#ifndef BN_NET_TUNNEL_H
#define BN_NET_TUNNEL_H

#include <stddef.h>
#include <stdint.h>

#define BN_TUNNEL_ENABLED 0           /* ADR-0016, шаг 1 — позже */

enum { BN_TUNNEL_OFF = 0, BN_TUNNEL_STARTING, BN_TUNNEL_UP, BN_TUNNEL_FAILED };

typedef struct {
    int32_t state;                    /* BN_TUNNEL_* */
    char    url[256];                 /* https://….trycloudflare.com, когда поднят */
    char    error[200];
} bn_tunnel;

/* Можно ли поднять тоннель в этой сборке (есть реализация и cloudflared). Сейчас — 0. */
int     bn_tunnel_available(void);
/* Поднять тоннель к своему порту. 0 — запуск пошёл; −1 — нельзя, причина в t->error. */
int     bn_tunnel_start(bn_tunnel *t, uint16_t port);
/* Каждый кадр: состояние; адрес появится в t->url. */
int32_t bn_tunnel_poll(bn_tunnel *t);
void    bn_tunnel_stop(bn_tunnel *t);

#endif /* BN_NET_TUNNEL_H */
