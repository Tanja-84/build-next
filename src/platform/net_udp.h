/*
 * net_udp.h — UDP-транспорт сети (M10.3, ADR-0015): неблокирующий сокет IPv4, адреса собеседников —
 * номера соединений (conn) для ядра сети (src/net). POSIX (Linux, macOS) и Winsock (Windows 7+).
 * В браузере UDP нет: bn_udp_open возвращает NULL с объяснением (браузер — WebSocket, M10.4).
 */
#ifndef BN_NET_UDP_H
#define BN_NET_UDP_H

#include <stddef.h>
#include <stdint.h>

#define BN_UDP_MAX_CONN      32
#define BN_NET_DEFAULT_PORT  27660

typedef struct bn_udp bn_udp;

/* Сокет на порту port (0 — любой свободный). NULL — ошибка, текст в err. */
bn_udp     *bn_udp_open(uint16_t port, char *err, size_t errlen);
void        bn_udp_close(bn_udp *u);
uint16_t    bn_udp_port(const bn_udp *u);
/* Адрес «хост[:порт]» (имя или IPv4) — номер соединения; < 0 — не нашёлся, текст в err. */
int32_t     bn_udp_connect(bn_udp *u, const char *hostport, uint16_t default_port, char *err, size_t errlen);
/* 0 — отправлено (или нарочно потеряно), < 0 — ошибка сокета. */
int         bn_udp_send(bn_udp *u, int32_t conn, const uint8_t *data, size_t len);
/* Следующая датаграмма: длина и номер соединения отправителя (новый адрес — новый номер); 0 — нет. */
size_t      bn_udp_recv(bn_udp *u, int32_t *conn, uint8_t *buf, size_t cap);
const char *bn_udp_name(const bn_udp *u, int32_t conn);   /* «a.b.c.d:порт» */
/* Проверка на одном компьютере: терять столько промилле входящих датаграмм. */
void        bn_udp_set_loss(bn_udp *u, int32_t loss_pm, uint64_t seed);
/* Адреса IPv4 этого компьютера через запятую (подсказка хосту, что сказать игрокам); "" — не узнать. */
void        bn_udp_local_addrs(char *out, size_t cap);

#endif /* BN_NET_UDP_H */
