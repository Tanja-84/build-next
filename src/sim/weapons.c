/*
 * weapons.c — здоровье, оружие и смерть игрока.
 *
 * M5.1: начальное состояние (здоровье, пистолет). Стрельба, урон, предметы — M5.3.
 */
#include "game_internal.h"
#include <string.h>

void bn_wpn_player_init(bn_pgame *pg)
{
    const int32_t ls = pg->last_sector, tl = pg->tp_lock;
    memset(pg, 0, sizeof *pg);
    pg->last_sector = ls;
    pg->tp_lock = tl;
    pg->health = 100;
    pg->weapons = 1u << BN_WPN_PISTOL;
    pg->weapon = BN_WPN_PISTOL;
    pg->ammo[BN_WPN_PISTOL] = 48;
}

void bn_wpn_player_tick(bn_sim_state *s, int32_t p, const bn_input *in, uint32_t pressed)
{
    (void)s; (void)p; (void)in; (void)pressed;
}

void bn_wpn_dead_tick(bn_sim_state *s, int32_t p, const bn_input *in, uint32_t pressed)
{
    (void)s; (void)p; (void)in; (void)pressed;
}
