/*
 * net_tunnel.c — тоннель к хосту (ADR-0016, шаг 1). ЗАГЛУШКА: см. net_tunnel.h.
 */
#include "net_tunnel.h"
#include <stdio.h>
#include <string.h>

static const char k_later[] = "not available yet: the tunnel is planned (ADR-0016, step 1); local network games work as before";

int bn_tunnel_available(void) { return BN_TUNNEL_ENABLED; }

int bn_tunnel_start(bn_tunnel *t, uint16_t port)
{
    memset(t, 0, sizeof *t);
    (void)port;
    /* ADR-0016: найти cloudflared, запустить «cloudflared tunnel --url http://localhost:<port>», читать вывод */
    t->state = BN_TUNNEL_FAILED;
    snprintf(t->error, sizeof t->error, "%s", k_later);
    return -1;
}

int32_t bn_tunnel_poll(bn_tunnel *t)
{
    /* ADR-0016: строка с «https://…trycloudflare.com» в выводе cloudflared → t->url, BN_TUNNEL_UP */
    return t->state;
}

void bn_tunnel_stop(bn_tunnel *t)
{
    /* ADR-0016: завершить процесс cloudflared */
    t->state = BN_TUNNEL_OFF;
}
