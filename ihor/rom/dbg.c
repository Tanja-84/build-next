/* dbg.c — почтовый ящик стенда: проверочный бот пишет приказ в RAM, бой его исполняет. В выпускной сборке пуст. */
#include "battle.h"
#include "hero.h"
#include "script.h"
#ifdef DEBUG
volatile u16 dbg_cmd, dbg_a, dbg_b, dbg_c; volatile s16 dbg_r; volatile u16 dbg_boot, dbg_arg, dbg_sync;
void dbg_tick(void) {
    u16 i, a = dbg_a, b = dbg_b, c = dbg_c; s16 r = -1;
    if (!dbg_cmd) return;
    switch (dbg_cmd) {
    case 1: { u8 keep[(MAXU >> 3) + 1]; memset(keep, 0, sizeof keep); r = 0;      /* как игрок: выделить, послать строем, вернуть выделение */
              for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (u->sel) keep[i >> 3] |= (u8)(1 << (i & 7)); u->sel = ALIVE(u) && u->side == SD_ME && !(UTYPE(u)->fl & (UF_NOATK | UF_SHIP)) && (!(c & 1) || u->order == O_NONE) && !((c & 2) && u->hero && u->hp < u->maxhp * 2 / 5) && !((c & 4) && dist_cells(u->cell, b) <= 6); r = (s16)(r + u->sel); }
              order_group(SD_ME, (u8)a, b, 0); for (i = 1; i <= unit_hi; i++) units[i].sel = (u8)(keep[i >> 3] >> (i & 7) & 1); break; }
    case 2: { u16 k, cost = btype[a].cost; r = 0; if (!bld_avail(SD_ME, (u8)a) || side[SD_ME].ichor < cost) { r = -2; break; }
              for (k = 0; k < 12 && !r; k++) { s16 x, y; for (y = (s16)(CY(b) - k); y <= (s16)(CY(b) + k) && !r; y++) for (x = (s16)(CX(b) - k); x <= (s16)(CX(b) + k); x++) { if (ABS(x - CX(b)) != (s16)k && ABS(y - CY(b)) != (s16)k) continue; if (x < 1 || y < 1) continue; if (bld_can(SD_ME, (u8)a, (u16)x, (u16)y) && (a == BT_TOWER || a == BT_DOCK || bld_airy((u8)a, (u16)x, (u16)y))) { Bld *q = bld_new((u8)a, SD_ME, (u16)x, (u16)y, 0); if (q) { side[SD_ME].ichor -= cost; r = 1; } break; } } } break; }
    case 3: r = NO_TECH; for (i = 1; i <= bld_hi; i++) { Bld *q = &blds[i]; u8 l[8], n, k; if (q->state != BS_WORK || q->side != SD_ME || q->qn > 1) continue; n = bld_units(q, l); for (k = 0; k < n; k++) if (l[k] == a) { r = (s16)bld_train(q, (u8)a); break; } if (r == NO_OK) break; } break;
    case 4: victory(); r = 0; break;
    case 5: defeat("Проверка."); r = 0; break;
    case 6: for (i = 0; i < MCELLS; i++) m_fog[i] |= FOG_SEEN; map_redraw(); r = 0; break;
    case 7: side[SD_ME].ichor += a; r = 0; break;
    case 8: for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == a) unit_kill(&units[i], 0); for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].side == a) bld_destroy((u8)i); r = 0; break;
    case 9: order(&units[a], (u8)(c >> 8), b, (u8)c); r = 0; break;
    case 10: r = (s16)hero_skill(&units[a], (u8)b); break;
    case 11: r = 0; for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == SD_ME && (UTYPE(u)->fl & UF_HARV) && u->order == O_NONE) { order(u, O_HARVEST, u->cell, 0); r++; } } break;
    case 12: r = 0; for (i = 1; i <= bld_hi; i++) if (blds[i].state == BS_WORK && blds[i].side == SD_ME && blds[i].hp < blds[i].maxhp) { blds[i].repair = 1; r++; } break;
    case 13: { Unit *u = unit_new((u8)a, (u8)c, b); r = u ? (s16)unit_id(u) : 0; break; }
    case 15: unit_hurt(&units[dbg_a], (s16)dbg_b, 0); break;
    case 14: cam_center(a); r = 0; break;
    }
    dbg_r = r; dbg_cmd = 0;
}
#else
void dbg_tick(void) {}
#endif
