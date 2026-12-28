/* ai.c — противник: хозяйство, стройка, наём, волны, оборона. Каждая сторона думает раз в 32 кадра, по очереди. */
#include "battle.h"
#include "hero.h"

typedef struct { u8 on, size, wave, step; u16 target, period; u32 next; u8 spot, group, max, sea, rise, skip, miss; u16 shore; } Ai;
static Ai ais[5];                                             /* SD_E1..SD_E3, союзник и — в кинохронике — сам игрок */
static Ai *ai_of(u8 sd) { return &ais[sd == SD_ALLY ? 3 : sd == SD_ME ? 4 : sd - SD_E1]; }
#define RING ((const s16 *)A16(RING_OFF))

void ai_init(void) { memset(ais, 0, sizeof ais); }
void ai_side(u8 sd, u16 first, u16 period, u8 size) {
    Ai *a = ai_of(sd); a->on = 1; a->size = size; a->period = period; side[sd].ai = 1; a->group = 100; a->skip = 255;
    { static const u8 lim[5] = {32, 24, 18, 16, 14}; u16 i, n = 0; for (i = 0; i < 5; i++) n += ais[i].on; for (i = 0; i < 5; i++) if (ais[i].on) ais[i].max = lim[n - 1]; }   /* чем больше держав, тем меньше полки: 68000 один на всех */
    if (difficulty == 0) { first += first >> 1; period += period >> 1; a->period = period; } else if (difficulty == 2) { first -= first >> 2; a->period = (u16)(period - (period >> 2)); }
    a->next = b_frame + (u32)first * 60; side[sd].handicap = difficulty == 0 ? 6 : difficulty == 2 ? 10 : 8;
}
void ai_cap(u8 sd, u8 n) { ai_of(sd)->max = (u8)(difficulty == 0 ? n - (n >> 2) : difficulty == 2 ? n + (n >> 2) : n); }   /* потолок войска */
void ai_target(u8 sd, u16 c) { ai_of(sd)->target = c; }
void ai_free(u8 sd, u8 sea) { Ai *a = ai_of(sd); a->rise = 1; a->sea = sea; }      /* схватка: разорённый встаёт на ноги; на островах воюет флотом */

static u8 nb[BT_WALL + 1]; static u16 b_hq;
static void census(u8 sd) { u16 i; memset(nb, 0, sizeof nb); b_hq = 0; for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; if (b->state != BS_FREE && b->side == sd && b->type <= BT_WALL) { nb[b->type]++; if (b->type == BT_HQ) b_hq = i; } } }
/* место для стройки: спираль вокруг цитадели, по несколько проверок за раз */
static int place(Ai *a, u8 sd, u8 type) {
    const Bld *h = &blds[b_hq]; u16 c = CELL(h->x + 1, h->y + 1), k;
    for (k = 0; k < 14; k++) {
        u16 n = (u16)(a->spot + (rnd() & 3)), q; s16 x, y; a->spot += 3; if (n >= ring_cnt[10]) n -= ring_cnt[9]; if (a->spot > 250) a->spot = 12;
        q = (u16)(c + RING[(n + 9) % ring_cnt[10]]); if (q >= MCELLS) continue; x = (s16)CX(q); y = (s16)CY(q); if (ABS(x - (s16)CX(c)) > 11) continue;
        if (!bld_can(sd, type, (u16)x, (u16)y)) continue;
        if (type != BT_TOWER && !bld_airy(type, (u16)x, (u16)y)) continue;
        return bld_new(type, sd, (u16)x, (u16)y, 0) != NULL;
    }
    return 0;
}
static int place_dock(Ai *a, u8 sd) { /* верфь: обойти берег вокруг цитадели, по двадцать клеток за раз */
    const Bld *h = &blds[b_hq]; u16 c = CELL(h->x + 1, h->y + 1), k;
    for (k = 0; k < 20; k++) { u16 q; s16 dx; if (++a->shore >= ring_cnt[10]) a->shore = 0; q = (u16)(c + RING[a->shore]); if (q >= MCELLS) continue; dx = (s16)((s16)CX(q) - (s16)CX(c)); if (ABS(dx) <= 11 && bld_can(sd, BT_DOCK, CX(q), CY(q))) return bld_new(BT_DOCK, sd, CX(q), CY(q), 0) != NULL; }
    return 0;
}
static u8 want(const Ai *a, u8 sd) { /* очередная стройка; что никак не встаёт — пропустить до лучших времён */
    static const u8 land[] = {BT_MEAT, BT_REF, BT_BARR, BT_MEAT, BT_STAB, BT_TOWER, BT_WORK, BT_MEAT, BT_TOWER, BT_ALTAR, BT_MEAT, BT_MAST, BT_TOWER, BT_MEAT}, sea[] = {BT_MEAT, BT_REF, BT_BARR, BT_DOCK, BT_MEAT, BT_STAB, BT_TOWER, BT_WORK, BT_MEAT, BT_MAST, BT_TOWER, BT_MEAT, BT_ALTAR, BT_MEAT};
    const Side *s = &side[sd]; const u8 *plan = a->sea ? sea : land; u8 have[BT_WALL + 1], i;
    memset(have, 0, sizeof have);
    for (i = 0; i < sizeof land; i++) { u8 t = plan[i]; if (++have[t] > nb[t]) { if (t == a->skip) continue; return bld_avail(sd, t) && (tech_mask & (1ul << t)) ? t : bld_avail(sd, t) && t < BT_WORK ? t : 255; } }
    if (s->cap < 70 && s->meat + 6 > s->cap) return BT_MEAT;
    return 255;
}
enum { TR_ALL, TR_HARV, TR_GUARD };                        /* кого нанимать: всех; только сборщика; только сторожей на последние */
static void train(Ai *a, u8 sd, u8 mode) {
    Side *s = &side[sd]; u16 i; u8 f = s->fac; static const u8 land[9] = {0, 6, 5, 4, 3, 2, 2, 2, 0}, sea[9] = {0, 2, 2, 0, 0, 0, 1, 7, 8}; const u8 *mix = a->sea ? sea : land;
    for (i = 1; i <= bld_hi; i++) {
        Bld *b = &blds[i]; u8 out[6], n, k, best = 255; u16 bv = 0xFFFF;
        if (b->state != BS_WORK || b->side != sd || b->qn) continue;
        if (b->type == BT_REF) { if (s->ntype[R_HARV] < nb[BT_REF] + 1) bld_train(b, (u8)(f * 9 + R_HARV)); continue; }
        if (mode == TR_HARV || (mode == TR_GUARD && b->type != BT_BARR)) continue;
        n = bld_units(b, out);
        for (k = 0; k < n; k++) { u8 r; u16 v; if (out[k] >= UPG_ATK) { if (s->ichor > 1400 && !(rnd() & 3)) { best = out[k]; break; } continue; } r = utype[out[k]].role; if (!mix[r] || !(tech_mask & TECH_ROLE(r))) continue; /* миссия не открыла роль — и врагу рано */ if (a->sea && (r <= R_RNG ? s->ntype[R_INF] + s->ntype[R_RNG] > 4 : r == R_CAST && s->ntype[r] > 1)) continue; v = (u16)((s->ntype[r] * 16) / mix[r]); if (v < bv) { bv = v; best = out[k]; } }
        if (best != 255) { if (s->nunit >= a->max) continue; b->rally = CELL(b->x + (b->w >> 1), b->y + b->h + 2); if (s->ichor > (best < UPG_ATK ? utype[best].cost : 1200) + (a->step && mode == TR_ALL ? 120 : 0)) bld_train(b, best); }
    }
}
/* в схватке соседи неравнодушны к игроку: чем выше сложность, тем ближе он им кажется */
static u16 spite(u8 sd, u8 to, u16 d) { return ai_of(sd)->rise && to == SD_ME && difficulty ? (u16)(d - (d >> (3 - difficulty))) : d; }
static u16 pick_target(u8 sd, u16 from) { /* что громить: сборщики, кубы, цитадель — по настроению */
    u16 i, best = 0, bd = 9999; u8 mood = (u8)(rnd() & 3);
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; u16 d; if (b->state == BS_FREE || !FOES(sd, b->side) || b->type >= BT_WALL) continue; d = spite(sd, b->side, dist_cells(from, CELL(b->x, b->y))); if (mood == 1 && b->type == BT_REF) d >>= 2; if (mood == 2 && b->type == BT_HQ) d >>= 1; if (b->type == BT_TOWER) d += 20; if (d < bd) { bd = d; best = CELL(b->x + (b->w >> 1), b->y + b->h); } }
    if (!best) for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; u16 d; if (!ALIVE(u) || !FOES(sd, u->side)) continue; d = dist_cells(from, u->cell); if (d < bd) { bd = d; best = u->cell; } }
    return best;
}
static u16 pick_shore(u8 sd, u16 from) { /* кораблям: вода у ближайшего вражьего здания, до которого достанет залп */
    u16 i, best = 0, bd = 9999, tr = 0;
    for (i = 1; i <= bld_hi && tr < 12; i++) { const Bld *b = &blds[i]; u16 d, w; if (b->state == BS_FREE || !FOES(sd, b->side) || b->type >= BT_WALL) continue; d = (u16)(spite(sd, b->side, dist_cells(from, CELL(b->x, b->y))) + (rnd() & 7)); if (d >= bd) continue; tr++; w = free_near(CELL(b->x + (b->w >> 1), b->y + (b->h >> 1)), PB_SHIP, 5); if (w != 0xFFFF) { bd = d; best = w; } }
    return best;
}
/* кто ходит волной: на суше — все, кроме моряков; на островах — моряки и летуны, пехота сторожит дом */
static int goes(const Ai *a, const Unit *u, u8 sd) { u16 f; if (!ALIVE(u) || u->side != sd || u->tag || u->hero) return 0; f = UTYPE(u)->fl; return !(f & UF_NOATK) && (a->sea ? (f & (UF_SHIP | UF_FLY)) != 0 : !(f & UF_SHIP)); }
static void think(u8 sd) {
    Ai *a = ai_of(sd); Side *s = &side[sd]; u16 i, ts = 0; u8 w, broke, mode = TR_ALL;
    census(sd); broke = !s->ntype[R_HARV];
    if (b_hq) {
        s16 need = 60; w = want(a, sd);
        if (broke && a->rise) { /* разорён: сначала трое сторожей, потом сборщик, потом всё остальное */ need = nb[BT_REF] ? utype[s->fac * 9 + R_HARV].cost : btype[BT_REF].cost; w = nb[BT_REF] ? 255 : BT_REF; mode = s->nunit < 3 && nb[BT_BARR] ? TR_GUARD : TR_HARV; }
        if (w != 255 && s->ichor >= btype[w].cost) {
            if (w == BT_DOCK ? place_dock(a, sd) : place(a, sd, w)) { s->ichor -= btype[w].cost; a->step++; a->skip = 255; a->miss = 0; }
            else if (++a->miss > 60) { a->skip = w; a->miss = 0; }
        }
        if (w == 255 || s->ichor > (s32)btype[w].cost + 200 || s->nunit < 5) train(a, sd, mode);
        if (s->ichor < need && broke) s->ichor += 4;                    /* не умирать с голоду */
    } else if (s->nbld) train(a, sd, TR_ALL);
    /* волна */
    if ((s32)(b_frame - a->next) >= 0 && a->size) {
        u16 n = 0, size = (u16)(a->size + a->wave * 2), from = 0, sl[2] = {1 << 8, 1 << 8}; if (size > 22) size = 22;
        for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; if (goes(a, u, sd)) { n++; if (!from) from = u->cell; } }
        if (n >= size || (n > 3 && b_frame - a->next > 60 * 60)) {
            u16 t = a->target ? a->target : pick_target(sd, from); u8 g = a->group; a->group = (u8)(a->group >= 120 ? 100 : a->group + 1); a->wave++;
            if (a->sea) ts = pick_shore(sd, from); if (t) for (i = 1; i <= unit_hi && size; i++) { Unit *u = &units[i]; if (goes(a, u, sd)) { u16 to = UTYPE(u)->fl & UF_SHIP ? ts : t; if (!to) continue; u->tag = g; order_slot(u, O_AMOVE, to, &sl[to == ts]); size--; } }
            a->next = b_frame + (u32)a->period * 60;
        }
    }
    /* волны, оставшиеся без дела, ищут следующую цель */
    for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == sd && u->tag >= 90 && u->order == O_NONE && !u->atgt && !u->target && !(rnd() & 3)) { u16 t; if (UTYPE(u)->fl & UF_SHIP && a->sea) { if (!ts) ts = pick_shore(sd, u->cell); t = ts; } else t = pick_target(sd, u->cell); if (t) order(u, O_AMOVE, t, 0); } else if (ALIVE(u) && u->side == sd && (UTYPE(u)->fl & UF_HARV) && u->order == O_NONE) order(u, O_HARVEST, u->cell, 0); }
}
void ai_tick(void) { u8 k = (u8)(b_frame & 31); if (k < 24 && !(k & 7)) { if (ais[k >> 3].on) think((u8)(SD_E1 + (k >> 3))); } else if (k == 28 && ais[3].on) think(SD_ALLY); else if (k == 30 && ais[4].on) think(SD_ME); }
void ai_delay(u16 sec) { u8 i; for (i = 0; i < 3; i++) if (ais[i].on) ais[i].next += (u32)sec * 60; }
