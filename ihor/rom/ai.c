/* ai.c — противник: хозяйство, стройка, наём, волны, оборона. Каждая сторона думает раз в 32 кадра, по очереди. */
#include "battle.h"
#include "hero.h"

typedef struct { u8 on, size, wave, step, target_set; u16 hq, target, period; u32 next; u8 spot, group, max; } Ai;
static Ai ais[4];                                             /* SD_E1..SD_E3 и союзник */
static Ai *ai_of(u8 sd) { return &ais[sd == SD_ALLY ? 3 : sd - SD_E1]; }
#define RING ((const s16 *)A16(RING_OFF))

void ai_init(void) { memset(ais, 0, sizeof ais); }
void ai_side(u8 sd, u16 first, u16 period, u8 size) {
    Ai *a = ai_of(sd); a->on = 1; a->size = size; a->period = period; side[sd].ai = 1; a->group = 100;
    { static const u8 lim[4] = {32, 24, 18, 16}; u16 i, n = 0; for (i = 0; i < 4; i++) n += ais[i].on; for (i = 0; i < 4; i++) if (ais[i].on) ais[i].max = lim[n - 1]; }   /* чем больше держав, тем меньше полки: 68000 один на всех */
    if (difficulty == 0) { first += first >> 1; period += period >> 1; a->period = period; } else if (difficulty == 2) { first -= first >> 2; a->period = (u16)(period - (period >> 2)); }
    a->next = b_frame + (u32)first * 60; side[sd].handicap = difficulty == 0 ? 6 : difficulty == 2 ? 10 : 8;
}
void ai_cap(u8 sd, u8 n) { ai_of(sd)->max = (u8)(difficulty == 0 ? n - (n >> 2) : difficulty == 2 ? n + (n >> 2) : n); }   /* потолок войска */
void ai_target(u8 sd, u16 c) { ai_of(sd)->target = c; }

static u8 nb[BT_WALL + 1]; static u16 b_hq;
static void census(u8 sd) { u16 i; memset(nb, 0, sizeof nb); b_hq = 0; for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; if (b->state != BS_FREE && b->side == sd && b->type <= BT_WALL) { nb[b->type]++; if (b->type == BT_HQ) b_hq = i; } } }
/* место для стройки: спираль вокруг цитадели, по несколько проверок за раз */
static int place(Ai *a, u8 sd, u8 type) {
    const Bld *h = &blds[b_hq]; u16 c = CELL(h->x + 1, h->y + 1), k; const BType *t = &btype[type];
    for (k = 0; k < 14; k++) {
        u16 n = (u16)(a->spot * 1u + (rnd() & 3)), q; s16 x, y; a->spot += 3; if (n >= ring_cnt[10]) n -= ring_cnt[9]; if (a->spot > 250) a->spot = 12;
        q = (u16)(c + RING[(n + 9) % ring_cnt[10]] * (type == BT_TOWER && (rnd() & 1) ? 1 : 1)); if (q >= MCELLS) continue; x = (s16)CX(q); y = (s16)CY(q); if (ABS(x - (s16)CX(c)) > 11) continue;
        if (!bld_can(sd, type, (u16)x, (u16)y)) continue;
        if (type != BT_TOWER) { /* оставить проход вокруг */
            u16 i, bad = 0; for (i = 0; i <= t->w + 1u; i++) { u16 u = CELL(x - 1 + i, y + t->h); if (m_pass[u] & PB_BLD) bad = 1; } for (i = 0; i < t->h; i++) if ((m_pass[CELL(x - 1, y + i)] | m_pass[CELL(x + t->w, y + i)]) & PB_BLD) bad = 1; if (bad) continue; }
        return bld_new(type, sd, (u16)x, (u16)y, 0) != NULL;
    }
    return 0;
}
static u8 want(u8 sd) { /* очередная стройка */
    const Side *s = &side[sd]; static const u8 plan[] = {BT_MEAT, BT_REF, BT_BARR, BT_MEAT, BT_STAB, BT_TOWER, BT_WORK, BT_MEAT, BT_TOWER, BT_ALTAR, BT_MEAT, BT_MAST, BT_TOWER, BT_MEAT}; u8 have[BT_WALL + 1], i;
    memset(have, 0, sizeof have);
    for (i = 0; i < sizeof plan; i++) { u8 t = plan[i]; if (++have[t] > nb[t]) return bld_avail(sd, t) && (tech_mask & (1ul << t)) ? t : bld_avail(sd, t) && t < BT_WORK ? t : 255; }
    if (s->cap < 70 && s->meat + 6 > s->cap) return BT_MEAT;
    return 255;
}
static void train(Ai *a, u8 sd) {
    Side *s = &side[sd]; u16 i; u8 f = s->fac; static const u8 mix[9] = {0, 6, 5, 4, 3, 2, 2, 2, 0};
    for (i = 1; i <= bld_hi; i++) {
        Bld *b = &blds[i]; u8 out[6], n, k, best = 255; u16 bv = 0xFFFF;
        if (b->state != BS_WORK || b->side != sd || b->qn) continue;
        if (b->type == BT_REF) { if (s->ntype[R_HARV] < nb[BT_REF] + 1) bld_train(b, (u8)(f * 9 + R_HARV)); continue; }
        n = bld_units(b, out);
        for (k = 0; k < n; k++) { u8 r; u16 v; if (out[k] >= UPG_ATK) { if (s->ichor > 1400 && !(rnd() & 3)) { best = out[k]; break; } continue; } r = utype[out[k]].role; if (r == R_SHIP || !(tech_mask & TECH_ROLE(r))) { if (r != R_SHIP) { /* миссия не открыла роль — и врагу рано */ } continue; } v = (u16)((s->ntype[r] * 16) / (mix[r] ? mix[r] : 1)); if (v < bv) { bv = v; best = out[k]; } }
        if (best != 255) { if (s->nunit >= a->max) continue; b->rally = CELL(b->x + (b->w >> 1), b->y + b->h + 2); if (s->ichor > (best < UPG_ATK ? utype[best].cost : 1200) + (a->step ? 120 : 0)) bld_train(b, best); }
    }
}
static u16 pick_target(u8 sd, u16 from) { /* что громить: сборщики, кубы, цитадель — по настроению */
    u16 i, best = 0, bd = 9999; u8 mood = (u8)(rnd() & 3);
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; u16 d; if (b->state == BS_FREE || !FOES(sd, b->side) || b->type >= BT_WALL) continue; d = dist_cells(from, CELL(b->x, b->y)); if (mood == 1 && b->type == BT_REF) d >>= 2; if (mood == 2 && b->type == BT_HQ) d >>= 1; if (b->type == BT_TOWER) d += 20; if (d < bd) { bd = d; best = CELL(b->x + (b->w >> 1), b->y + b->h); } }
    if (!best) for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; u16 d; if (!ALIVE(u) || !FOES(sd, u->side)) continue; d = dist_cells(from, u->cell); if (d < bd) { bd = d; best = u->cell; } }
    return best;
}
static void think(u8 sd) {
    Ai *a = ai_of(sd); Side *s = &side[sd]; u16 i; u8 w;
    census(sd);
    if (b_hq) {
        w = want(sd);
        if (w != 255 && s->ichor >= btype[w].cost) { if (place(a, sd, w)) { s->ichor -= btype[w].cost; a->step++; } }
        if (w == 255 || s->ichor > (s32)btype[w].cost + 200 || s->nunit < 5) train(a, sd);
        if (s->ichor < 60 && !s->ntype[R_HARV]) s->ichor += 4;                    /* не умирать с голоду */
    } else if (s->nbld) train(a, sd);
    /* волна */
    if ((s32)(b_frame - a->next) >= 0 && a->size) {
        u16 n = 0, size = (u16)(a->size + a->wave * 2), from = 0; if (size > 22) size = 22;
        for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; if (ALIVE(u) && u->side == sd && !u->tag && !u->hero && !(UTYPE(u)->fl & (UF_NOATK | UF_SHIP))) { n++; if (!from) from = u->cell; } }
        if (n >= size || (n > 3 && b_frame - a->next > 60 * 60)) {
            u16 t = a->target ? a->target : pick_target(sd, from); u8 g = a->group; a->group = (u8)(a->group >= 120 ? 100 : a->group + 1); a->wave++;
            if (t) for (i = 1; i <= unit_hi && size; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == sd && !u->tag && !u->hero && !(UTYPE(u)->fl & (UF_NOATK | UF_SHIP))) { u->tag = g; order(u, O_AMOVE, t, 0); size--; } }
            a->next = b_frame + (u32)a->period * 60;
        }
    }
    /* волны, оставшиеся без дела, ищут следующую цель */
    for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == sd && u->tag >= 90 && u->order == O_NONE && !u->atgt && !u->target && !(rnd() & 3)) { u16 t = pick_target(sd, u->cell); if (t) order(u, O_AMOVE, t, 0); } else if (ALIVE(u) && u->side == sd && (UTYPE(u)->fl & UF_HARV) && u->order == O_NONE) order(u, O_HARVEST, u->cell, 0); }
}
void ai_tick(void) { u8 k = (u8)(b_frame & 31); if (k < 24 && !(k & 7)) { if (ais[k >> 3].on) think((u8)(SD_E1 + (k >> 3))); } else if (k == 28 && ais[3].on) think(SD_ALLY); }
void ai_delay(u16 sec) { u8 i; for (i = 0; i < 3; i++) if (ais[i].on) ais[i].next += (u32)sec * 60; }
