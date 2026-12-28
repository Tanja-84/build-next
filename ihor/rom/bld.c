/* bld.c — здания: размещение, стройка, производство, башни, ремонт, стены. */
#include "battle.h"
#include "hero.h"

Bld blds[MAXB + 1]; u16 bld_hi; u32 tech_mask; u8 upg_prog;
static u8 bg_of(u8 type, u8 fac) { return type < BT_WALL ? (u8)((fac < 6 ? fac : 0) * 10 + type) : (u8)(BG_NEUT_HOUSE + type - BT_HOUSE); }
static int sees(u8 sd) { return side[sd].share; }

u8 blds_moved; void blds_reset(void) { memset(blds, 0, sizeof blds); bld_hi = 0; upg_prog = 0; blds_moved = 1; }

static void have_fix(u8 sd) { u16 i, h = 0; for (i = 1; i <= bld_hi; i++) if (blds[i].state == BS_WORK && blds[i].side == sd && blds[i].type < 16) h |= (u16)(1 << blds[i].type); side[sd].have = h; }
int bld_avail(u8 sd, u8 type) { if (!(tech_mask & (1ul << type)) && side[sd].ai == 0) return 0; return (btype[type].need & ~side[sd].have) == 0; }
int bld_can(u8 sd, u8 type, u16 x, u16 y) {
    const BType *t = &btype[type]; u16 i, j, near = 0, wet = 0;
    if (x < 1 || y < 1 || x + t->w >= map_w || y + t->h >= map_h) return 0;
    for (j = 0; j < t->h; j++) for (i = 0; i < t->w; i++) {
        u16 c = CELL(x + i, y + j); u8 b = m_bld[c];
        if (type == BT_DOCK) { /* верфь стоит одной ногой в воде */
            u8 p = A8(CELL_PROP)[m_ter[c]]; if (b || (m_pass[c] & PB_BLD) || (p & (32 | 64 | 8 | 4)) || m_unit[c]) return 0; if (!(p & 1)) wet++;
        } else if (!(m_pass[c] & PB_BUILD) || (b & 0x3F) || m_unit[c]) return 0;
        if (!(m_fog[c] & FOG_SEEN) && sd == SD_ME) return 0;
    }
    if (type == BT_DOCK && (wet < 4 || wet > 7)) return 0;
    if (type != BT_WALL) { /* крыша не ложится на чужое основание */
        u16 up = (u16)((t->ov + 1) >> 1);
        for (j = 1; j <= up && y >= j; j++) for (i = 0; i < t->w; i++) { u8 b = m_bld[CELL(x + i, y - j)]; if (b) return 0; }
        for (i = 0; i < t->w; i++) if (m_bld[CELL(x + i, y + t->h)] & BC_OVER && !(m_bld[CELL(x + i, y + t->h)] & BC_WALL)) { /* снизу чужая крыша — нельзя, если она выше клетки */ return 0; }
    }
    if (side[sd].nbld == 0) return 1;
    for (i = 1; i <= bld_hi && !near; i++) { const Bld *b = &blds[i]; if (b->state != BS_FREE && b->side == sd && b->type < BT_WALL) { s16 dx = x + t->w <= b->x ? (s16)(b->x - x - t->w) : (s16)(x - b->x - b->w), dy = y + t->h <= b->y ? (s16)(b->y - y - t->h) : (s16)(y - b->y - b->h); if (dx < 0) dx = 0; if (dy < 0) dy = 0; if (dx <= 4 && dy <= 4) near = 1; } }
    return near;
}
int bld_airy(u8 type, u16 x, u16 y) { /* останется ли проход: снизу и с боков здание не прижато к соседям */
    const BType *t = &btype[type]; u16 i; for (i = 0; i <= t->w + 1u; i++) if (m_pass[CELL(x - 1 + i, y + t->h)] & PB_BLD) return 0;
    for (i = 0; i < t->h; i++) if ((m_pass[CELL(x - 1, y + i)] | m_pass[CELL(x + t->w, y + i)]) & PB_BLD) return 0;
    return 1;
}
static void stamp(u8 id, int on) { /* отметить клетки основания и крыши */
    const Bld *b = &blds[id]; u16 i; s16 j, up = (s16)((b->ov + 1) >> 1);
    for (j = -up; j < b->h; j++) for (i = 0; i < b->w; i++) {
        u16 c; if (b->y + j < 0) continue; c = CELL(b->x + i, b->y + j);
        if (j < 0) { if (on) { if (!m_bld[c]) m_bld[c] = (u8)(id | BC_OVER); } else if (m_bld[c] == (id | BC_OVER)) m_bld[c] = 0; }
        else { m_bld[c] = on ? id : 0; map_pass(c); }
    }
    for (j = (s16)(-up - 1); j <= b->h; j++) map_dirty((s16)(b->x - 1), (s16)(b->x + b->w), (s16)(b->y + j));
}
Bld *bld_new(u8 type, u8 sd, u16 x, u16 y, int ready) {
    const BType *t = &btype[type]; u16 id, i, j; Bld *b; u8 g;
    for (id = 1; id <= MAXB; id++) if (blds[id].state == BS_FREE) break;
    if (id > MAXB) return NULL;
    b = &blds[id]; memset(b, 0, sizeof *b); blds_moved = 1; if (id > bld_hi) bld_hi = id;
    g = bg_of(type, side[sd].fac);
    b->type = type; b->side = sd; b->x = (u8)x; b->y = (u8)y; b->w = t->w; b->h = t->h; b->ov = bgfx[g].ov; b->gfx = g; b->map = A16(BLD_MAPS) + bgfx[g].map;
    b->maxhp = (s16)(t->hp + ((t->hp * side[sd].up_arm) >> 4)); b->state = ready ? BS_WORK : BS_BUILD; b->hp = ready ? b->maxhp : (s16)(b->maxhp >> 3); b->need = t->time; b->rows = ready ? (u8)(t->h * 2 + b->ov) : 1;
    for (j = 0; j < t->h; j++) for (i = 0; i < t->w; i++) { u16 c = CELL(x + i, y + j); if (type != BT_DOCK && type >= BT_HQ && (A8(CELL_PROP)[m_ter[c]] & 16)) ter_set(c, CELL_BASE0); if (m_unit[c]) { Unit *u = &units[m_unit[c]]; u16 k = free_near(CELL(x + (t->w >> 1), y + t->h), pass_mask(UTYPE(u)), 8); if (k != 0xFFFF && u->act != ACT_STEP) { m_unit[c] = 0; if (sees(u->side)) { fog_eye(u->cell, u->sight, -1); fog_eye(k, u->sight, 1); } u->cell = u->next = u->home = k; m_unit[k] = (u8)unit_id(u); u->x = (s16)(CX(k) * 256 + 128); u->y = (s16)(CY(k) * 256 + 128); } } }
    stamp((u8)id, 1);
    b->rally = CELL(x + (t->w >> 1), y + t->h + 1);
    side[sd].nbld++;
    if (ready) { if (type == BT_HQ) side[sd].cap += 12; else if (type == BT_MEAT) side[sd].cap += 10; }
    if (sees(sd)) fog_eye(CELL(x + (t->w >> 1), y + (t->h >> 1)), t->sight, 1);
    have_fix(sd);
    return b;
}
static void finish_build(Bld *b) {
    b->state = BS_WORK; b->rows = (u8)(b->h * 2 + b->ov); b->hp += (s16)(b->maxhp - (b->maxhp >> 3)) - (s16)((b->maxhp - (b->maxhp >> 3))); b->prog = b->need = 0; have_fix(b->side);
    if (b->type == BT_HQ) side[b->side].cap += 12; else if (b->type == BT_MEAT) side[b->side].cap += 10;
    else if (b->type == BT_REF) { Unit *u = unit_new((u8)(side[b->side].fac * 9 + R_HARV), b->side, CELL(b->x + 1, b->y + b->h)); if (u) order(u, O_HARVEST, u->cell, 0); }
    if (b->side == SD_ME) { sfx(SFX_READY); announce(VO_READY); msg_at(btype[b->type].name, CELL(b->x, b->y)); panel_refresh(); }
}
void bld_destroy(u8 id) {
    Bld *b = &blds[id]; u16 i, j; u8 sd = b->side; int vis = VISIBLE(CELL(b->x + (b->w >> 1), b->y + (b->h >> 1))) != 0;
    if (b->state == BS_FREE) return;
    if (b->state == BS_WORK) { if (b->type == BT_HQ) side[sd].cap -= 12; else if (b->type == BT_MEAT) side[sd].cap -= 10; }
    if (sees(sd)) fog_eye(CELL(b->x + (b->w >> 1), b->y + (b->h >> 1)), btype[b->type].sight, -1);
    stamp(id, 0);
    for (j = 0; j < b->h; j++) for (i = 0; i < b->w; i++) { u16 c = CELL(b->x + i, b->y + j); if (b->type != BT_DOCK) ter_set(c, (rnd() & 1) ? CELL_RUBBLE0 : CELL_RUBBLE1); if (vis && ((i + j) & 1) == 0) fx_new(UG_FX_BOOM, (s16)(CX(c) * 16 + 8), (s16)(CY(c) * 16 + 8), (u8)(4 + (rnd() & 3)), 1); }
    side[sd].nbld--; side[sd].razed++;
    if (b->busy) { Unit *u = &units[b->busy]; if (u->act == ACT_INSIDE) u->act = ACT_INSIDE; }
    b->state = BS_FREE; blds_moved = 1; b->busy = 0; target_clear((u8)(TB + id)); have_fix(sd);
    while (bld_hi && blds[bld_hi].state == BS_FREE) bld_hi--;
    if (sel_bld == id) { sel_bld = 0; panel_refresh(); }
    if (vis) { shake = b->w >= 3 ? 24 : 12; sfx_at(b->w >= 2 ? SFX_BIGBOOM : SFX_CRUMBLE, (s16)(b->x * 16), (s16)(b->y * 16)); }
}
void bld_hurt(u8 id, s16 d, u8 from) {
    Bld *b = &blds[id];
    if (b->state == BS_FREE) return;
    if (b->side == SD_ME && difficulty == 0) d -= d >> 2;
    if (d < 1) d = 1;
    b->hp -= d; b->flash = 6;
    if (from && from < TB && b->hp <= 0) { Side *s = &side[units[from].side]; s->kills++; if (units[from].hero) hero_xp(&units[from], 60); }
    if (b->side == SD_ME) ai_alarm(CELL(b->x, b->y));
    else if (from && from < TB) { /* гарнизон спешит на помощь */
        u16 i; if (!(rnd() & 3)) for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == b->side && u->order == O_NONE && !u->atgt && dist_cells(u->cell, CELL(b->x, b->y)) < 14 && !(UTYPE(u)->fl & UF_NOATK)) u->atgt = from; }
    }
    if (b->hp <= 0) bld_destroy(id);
}

/* ---------- стены: прочность — вероятностная, без памяти на каждую клетку ---------- */
int wall_put(u8 sd, u16 c) {
    if (!(m_pass[c] & PB_BUILD) || (m_bld[c] & 0x3F) || m_unit[c]) return 0;
    m_bld[c] = (u8)(BC_WALL | sd); map_pass(c);
    map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)(CY(c) - 1)); map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)CY(c)); map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)(CY(c) + 1));
    return 1;
}
void wall_hit(u16 c, s16 d) {
    if (!(m_bld[c] & BC_WALL)) return;
    if ((s16)rnd_n(90) < d) {
        m_bld[c] = 0; ter_set(c, CELL_RUBBLE0);
        map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)(CY(c) - 1)); map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)CY(c)); map_dirty((s16)(CX(c) - 1), (s16)(CX(c) + 1), (s16)(CY(c) + 1));
        if (VISIBLE(c)) { fx_cell(UG_FX_PUFF, c, 5); sfx_at(SFX_CRUMBLE, (s16)(CX(c) * 16), (s16)(CY(c) * 16)); }
    }
}
u16 bld_near(u16 c, u8 sd, u8 type) {
    u16 i, best = 0, bd = 999;
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; u16 d; if (b->state != BS_WORK || b->side != sd || (type != 255 && b->type != type)) continue; d = dist_cells(c, CELL(b->x, b->y)); if (b->busy) d += 6; if (d < bd) { bd = d; best = i; } }
    return best;
}

/* ---------- производство ---------- */
u8 bld_units(const Bld *b, u8 *out) {
    static const u8 what[BT_WALL][3] = {{255, 255, 255}, {255, 255, 255}, {R_INF, R_RNG, 255}, {R_HARV, 255, 255}, {R_MNT, R_HVY, 255}, {R_SIEGE, 255, 255}, {255, 255, 255}, {R_SHIP, 255, 255}, {R_FLY, 255, 255}, {R_CAST, 255, 255}};
    u8 n = 0, i, f = side[b->side].fac; if (b->type >= BT_WALL || f > 5) return 0;
    for (i = 0; i < 3; i++) if (what[b->type][i] != 255 && ((tech_mask & TECH_ROLE(what[b->type][i])) || side[b->side].ai)) out[n++] = (u8)(f * 9 + what[b->type][i]);
    if (b->type == BT_ALTAR) { const Side *s = &side[b->side]; if (s->up_atk < 3) out[n++] = UPG_ATK; if (s->up_arm < 3) out[n++] = UPG_ARM; if (s->up_eco < 3) out[n++] = UPG_ECO; }
    return n;
}
u16 upg_cost(u8 sd, u8 k) { const Side *s = &side[sd]; u8 l = k == UPG_ATK ? s->up_atk : k == UPG_ARM ? s->up_arm : s->up_eco; return (u16)(300 + l * 250); }
int bld_train(Bld *b, u8 ut) {
    Side *s = &side[b->side]; u16 cost = ut >= UPG_ATK ? upg_cost(b->side, ut) : utype[ut].cost, i, m = s->meat;
    if (b->state != BS_WORK) return NO_TECH;
    if (b->qn >= 5) return NO_QUEUE;
    if (ut >= UPG_ATK) for (i = 0; i < b->qn; i++) if (b->queue[i] >= UPG_ATK) return NO_QUEUE;
    if (s->ichor < cost) return NO_ICHOR;
    /* у моряков свой камбуз: полный берег едоков не мешает спустить на воду ещё шесть вымпелов */
    if (ut < UPG_ATK) { for (i = 0; i < b->qn; i++) if (b->queue[i] < UPG_ATK) m += utype[b->queue[i]].meat; if (m + utype[ut].meat > CAP_OF(s) + (utype[ut].role == R_SHIP ? 18 : 0)) return s->cap >= CAP_MAX ? NO_FULL : NO_MEAT; }
    s->ichor -= cost; b->queue[b->qn++] = ut;
    if (b->qn == 1) { b->prog = 0; b->need = ut >= UPG_ATK ? 900 : utype[ut].time; }
    return NO_OK;
}
void blds_have(void) { u8 i; for (i = 0; i < NSIDE; i++) have_fix(i); }
void bld_untrain(Bld *b) {
    u8 ut; if (!b->qn) return;
    ut = b->queue[--b->qn]; side[b->side].ichor += ut >= UPG_ATK ? upg_cost(b->side, ut) : utype[ut].cost;
    if (!b->qn) b->prog = b->need = 0;
}
static void produce(Bld *b) {
    u8 ut = b->queue[0], i; Side *s = &side[b->side];
    if (ut >= UPG_ATK) {
        if (ut == UPG_ATK) s->up_atk++; else if (ut == UPG_ARM) { u16 k; s->up_arm++; for (k = 1; k <= unit_hi; k++) if (ALIVE(&units[k]) && units[k].side == b->side) unit_stats(&units[k]); } else s->up_eco++;
        if (b->side == SD_ME) { sfx(SFX_LEVEL); msg("УСИЛЕНИЕ ГОТОВО"); }
    } else {
        const UType *t = &utype[ut]; u8 m = pass_mask(t); u16 c = CELL(b->x + (b->w >> 1), b->y + b->h); Unit *u;
        if (m == PB_SHIP) { u16 k; c = 0xFFFF; for (k = 0; k < 2 && c == 0xFFFF; k++) c = free_near(CELL(b->x + 1, b->y + 1), PB_SHIP, (u8)(4 + k * 4)); } else if (m) c = free_near(c, m, 6);
        if (c == 0xFFFF || !(u = unit_new(ut, b->side, c))) { b->prog = b->need - 30; return; }
        if (t->fl & UF_HARV) order(u, O_HARVEST, b->rally, 0);
        else if (b->rally && b->rally != c) order(u, O_MOVE, b->rally, 0);
        if (b->side == SD_ME) { sfx(SFX_READY); msg_at(t->name, c); }
    }
    b->qn--; for (i = 0; i < b->qn; i++) b->queue[i] = b->queue[i + 1];
    b->prog = 0; b->need = b->qn ? (b->queue[0] >= UPG_ATK ? 900 : utype[b->queue[0]].time) : 0;
    if (b->side == SD_ME) panel_refresh();
}

/* ---------- такт: каждое здание — раз в 8 кадров ---------- */
void blds_tick(void) {
    u16 i;
    for (i = (u16)(1 + (b_frame & 7)); i <= bld_hi; i += 8) {
        Bld *b = &blds[i]; const Side *sd;
#define MID CELL(b->x + (b->w >> 1), b->y + (b->h >> 1))
        if (b->state == BS_FREE) continue;
        if (b->flash) b->flash--;
        if (b->state == BS_BUILD) {
            const BType *t = &btype[b->type]; u8 rows; s16 add = (s16)(((b->maxhp - (b->maxhp >> 3)) * 8u) / (t->time ? t->time : 1)); 
            b->prog += side[b->side].ai ? 8 + difficulty * 2 : 8; b->hp += add ? add : 1; if (b->hp > b->maxhp) b->hp = b->maxhp;
            rows = (u8)(1 + (b->prog >= b->need ? (u16)(b->h * 2 + b->ov) : udiv((u32)b->prog * (u16)(b->h * 2 + b->ov), b->need))); if (rows > b->h * 2 + b->ov) rows = (u8)(b->h * 2 + b->ov);
            if (rows != b->rows) { s16 j; b->rows = rows; for (j = -2; j < b->h; j++) map_dirty(b->x, (s16)(b->x + b->w - 1), (s16)(b->y + j)); if (VISIBLE(MID)) fx_new(UG_FX_DUST, (s16)(b->x * 16 + rnd_n((u16)(b->w * 16))), (s16)(b->y * 16 + b->h * 16 - rows * 8), 6, 1); if (b->side == SD_ME) sfx_at(SFX_BUILD, (s16)(b->x * 16), (s16)(b->y * 16)); }
            if (b->prog >= b->need) finish_build(b);
            continue;
        }
        sd = &side[b->side];
        if (b->qn) { b->prog += sd->ai && difficulty == 2 ? 10 : 8; if (b->prog >= b->need) produce(b); }
        if (b->repair) { if (b->hp >= b->maxhp || sd->ichor < 2) b->repair = 0; else { b->hp += 12; if (b->hp > b->maxhp) b->hp = b->maxhp; side[b->side].ichor -= 2; if (!(rnd() & 7) && VISIBLE(MID)) fx_new(UG_FX_SPARK, (s16)(b->x * 16 + rnd_n((u16)(b->w * 16))), (s16)(b->y * 16 + 8), 4, 1); } }
        else if (b->hp != b->maxhp && sd->ai && b->hp < b->maxhp - (b->maxhp >> 2) && !(rnd() & 63)) b->repair = 1;
        /* огонь и дым на раненом здании */
        if (b->hp != b->maxhp && b->hp < (b->maxhp >> 1) && !(rnd() & 7) && VISIBLE(MID) && b->type < BT_WALL) fx_new(b->hp < (b->maxhp >> 2) ? UG_FX_FIRE : UG_FX_PUFF, (s16)(b->x * 16 + 4 + rnd_n((u16)(b->w * 16 - 8))), (s16)(b->y * 16 + rnd_n(12)), 6, b->hp < (b->maxhp >> 2) ? 3 : 1);
        if (b->type == BT_TOWER) {
            if (b->reload) { b->reload = (u8)(b->reload > 8 ? b->reload - 8 : 0); }
            if (b->tag == 77 && (b->hp -= 2) <= 0) { bld_destroy((u8)i); continue; }        /* полевая турель тает */
            if (!b->reload) {
                u16 mid = MID; u8 f = sd->fac; static const u8 pj[7] = {PJ_SHOT, PJ_ARROW, PJ_ROCK, PJ_ARROW, PJ_ZAP, PJ_SPORE, PJ_ARROW}, wp[7] = {W_SHELL, W_ARROW, W_SHELL, W_ARROW, W_MAGIC, W_SPORE, W_ARROW}, dm[7] = {20, 15, 24, 14, 17, 15, 14}, rl[7] = {60, 40, 80, 36, 52, 40, 48};
                u8 tg = b->target; u16 c = target_cell(tg, mid); if (tg && (c == 0xFFFF || dist_cells(c, mid) > 7)) tg = 0;
                if (!tg) tg = scan_from(mid, b->side, 7, f != FC_HORDE);
                b->target = tg;
                if (tg) { c = target_cell(tg, mid); shot_new(pj[f], (s16)(b->x * 16 + 8), (s16)(b->y * 16 - 14), tg, c, roll_dmg(b->side, dm[f], 0, wp[f], tg < TB ? utype[units[tg].type].arm : A_BLD), wp[f], b->side, (u8)(TB + i), 0); b->reload = rl[f]; }
            }
        }
        if (b->busy) { const Unit *u = &units[b->busy]; if (u->act != ACT_INSIDE || u->goal != i) b->busy = 0; }
    }
}
