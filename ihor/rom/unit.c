/* unit.c — бойцы: движение по клеткам, цели, удары, опыт, сборщики, летуны, заклинания. Такт бойца — 2 кадра. */
#include "battle.h"
#include "hero.h"

Unit units[MAXU + 1]; u16 unit_hi;
Side side[NSIDE];
const s8 dir_x[8] = {0, 1, 1, 1, 0, -1, -1, -1}, dir_y[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
const s16 dir_off[8] = {-64, -63, 1, 65, 64, 63, -1, -65};
/* перепись в двух экземплярах: по одному работаем, второй собирается по дюжине бойцов за кадр */
static u8 cen_a[2][64], cen_h[2][NSIDE], cen_n[2][MAXU + 1], cen_f[2][24], cen_fn[2], cen_b, cen_i;
static u8 *sect = cen_a[0], *s_head = cen_h[0], *s_next = cen_n[0];     /* квадраты 8x8: какие стороны там есть; списки бойцов по сторонам */
u8 *flyers = cen_f[0]; u8 fly_n;          /* кто не числится в m_unit */
static u8 bsect[64], b_head[NSIDE], b_next[MAXB + 1];      /* то же для зданий: их перебирают, только если чужие рядом */
static u8 nap[MAXU + 1];                  /* стоящему без дела думать раз в 8 тактов: сколько ещё дремать */
static u16 spots[16]; static u16 sweep;   /* ихор по секторам 16x16 */
#define RING ((const s16 *)A16(RING_OFF))

/* удар по броне, восьмые доли */
static const u8 dmg_tab[6][6] = {
    /*            лёгк сред тяж здан возд корабль */
    /* клинок */ {8, 7, 5, 3, 0, 3}, /* стрела */ {9, 6, 4, 2, 10, 4}, /* ядро */ {5, 7, 8, 14, 2, 10},
    /* магия  */ {9, 9, 9, 4, 9, 6}, /* огонь  */ {11, 7, 5, 10, 6, 9}, /* споры */ {10, 8, 6, 5, 8, 5}};

/* ---------- мелочи ---------- */
u16 unit_id(const Unit *u) { return (u16)(u - units); }
u8 pass_mask(const UType *t) { return t->fl & UF_FLY ? 0 : t->fl & UF_SHIP ? PB_SHIP : t->fl & UF_HOVER ? PB_HOVER : t->fl & UF_ELF ? PB_ELF : PB_FOOT; }
u16 dist_cells(u16 a, u16 b) { s16 dx = (s16)CX(a) - (s16)CX(b), dy = (s16)CY(a) - (s16)CY(b); if (dx < 0) dx = -dx; if (dy < 0) dy = -dy; return (u16)(dx > dy ? dx + (dy >> 1) : dy + (dx >> 1)); }
u8 dir_to(s16 dx, s16 dy) {
    s16 ax = ABS(dx), ay = ABS(dy);
    if (ax * 2 < ay) return dy < 0 ? 0 : 4;
    if (ay * 2 < ax) return dx > 0 ? 2 : 6;
    return dx > 0 ? (dy < 0 ? 1 : 3) : (dy < 0 ? 7 : 5);
}
static u8 dir_cell(u16 a, u16 b) { return dir_to((s16)CX(b) - (s16)CX(a), (s16)CY(b) - (s16)CY(a)); }
static int sees(u8 sd) { return side[sd].share; }
u8 arm_of(const UType *t) { return t->arm; }

u16 free_near(u16 c, u8 mask, u8 r) {
    const s16 *p = RING; u16 n = ring_cnt[r > 10 ? 10 : r];
    while (n--) { u16 k = (u16)(c + *p++); s16 dx; if (k >= MCELLS) continue; dx = (s16)CX(k) - (s16)CX(c); if (dx > 10 || dx < -10) continue; if (!(m_pass[k] & mask) && !m_unit[k]) return k; }
    return 0xFFFF;
}
u16 target_cell(u8 t, u16 from) {
    if (!t) return 0xFFFF;
    if (t < TB) { const Unit *u = &units[t]; return ALIVE(u) && u->act != ACT_INSIDE ? u->cell : 0xFFFF; }
    else {
        const Bld *b = &blds[t - TB]; s16 x = (s16)CX(from), y = (s16)CY(from);
        if (b->state == BS_FREE) return 0xFFFF;
        if (x < b->x) x = b->x; else if (x >= b->x + b->w) x = (s16)(b->x + b->w - 1);
        if (y < b->y) y = b->y; else if (y >= b->y + b->h) y = (s16)(b->y + b->h - 1);
        return CELL(x, y);
    }
}
void target_clear(u8 t) {
    u16 i;
    for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (u->target == t) { u->target = 0; if (u->order == O_ATTACK || u->order == O_FOLLOW) { u->order = O_NONE; u->home = u->cell; } } if (u->atgt == t) u->atgt = 0; }
    for (i = 1; i <= bld_hi; i++) if (blds[i].target == t) blds[i].target = 0;
}

/* ---------- рождение и смерть ---------- */
void unit_stats(Unit *u) {
    const UType *t = UTYPE(u); s16 old = u->maxhp;
    u->maxhp = (s16)(t->hp + ((t->hp * u->rank) >> 3) + ((t->hp * side[u->side].up_arm) >> 3));
    if (side[u->side].b_hp) u->maxhp += (s16)((s32)u->maxhp * side[u->side].b_hp / 100);
    if (u->hero) u->maxhp = hero_maxhp(u);
    if (old && u->maxhp > old) u->hp += u->maxhp - old;
    if (u->hp > u->maxhp) u->hp = u->maxhp;
}
Unit *unit_new(u8 type, u8 sd, u16 c) {
    const UType *t = &utype[type]; u16 i; Unit *u; u8 m = pass_mask(t);
    for (i = 1; i <= MAXU; i++) if (units[i].act == ACT_FREE) break;
    if (i > MAXU) return NULL;
    if (m && ((m_pass[c] & m) || m_unit[c]) && type != UG_N_MAGGOT) { c = free_near(c, m, 10); if (c == 0xFFFF) return NULL; }
    u = &units[i]; memset(u, 0, sizeof *u); nap[i] = 0;
    if (i > unit_hi) unit_hi = i;
    u->type = type; u->side = sd; u->act = ACT_STAND; u->cell = u->next = u->goal = u->home = c;
    u->x = (s16)(CX(c) * 256 + 128); u->y = (s16)(CY(c) * 256 + 128); u->dir = 4; u->slot = 255; u->tick = (u8)(i * 7);
    u->sight = t->sight; unit_stats(u); u->hp = u->maxhp; u->lazy = t->fl & UF_FLY ? 2 : (t->fl & UF_CAST) || (type >= UG_H_VELENA && type <= UG_H_MIRA) || type == UG_N_MAGGOT ? 0 : 1;
    if (m && type != UG_N_MAGGOT) m_unit[c] = (u8)i;
    if (sees(sd)) { fog_eye(c, u->sight, 1); u->vis = 1; }
    side[sd].nunit++; side[sd].meat += t->meat; if (t->role < 12 && type < UG_H_VELENA) side[sd].ntype[t->role]++;
    return u;
}
void unit_remove(Unit *u) { /* убрать без следа */
    const UType *t = UTYPE(u); u16 id = unit_id(u);
    nap[id] = 0;
    if (ALIVE(u)) {
        if (u->act != ACT_INSIDE) { if (m_unit[u->cell] == id) m_unit[u->cell] = 0; if (m_unit[u->next] == id) m_unit[u->next] = 0; }
        if (sees(u->side) && u->act != ACT_INSIDE) fog_eye(u->act == ACT_STEP ? u->next : u->cell, u->sight, -1);
        side[u->side].nunit--; side[u->side].meat -= t->meat; if (t->role < 12 && u->type < UG_H_VELENA) side[u->side].ntype[t->role]--;
        target_clear((u8)id);
        if (u->sel) { u->sel = 0; if (sel_n) sel_n--; panel_refresh(); }
    }
    u->act = ACT_FREE; u->pwait = 0;
    while (unit_hi && units[unit_hi].act == ACT_FREE) unit_hi--;
}
static void drop_boom(const Unit *u);
void unit_kill(Unit *u, int gore) {
    const UType *t = UTYPE(u); s16 px = u->x >> 4, py = u->y >> 4; u8 type = u->type, sd = u->side, tag = u->tag, dir = u->dir, slot = u->slot, hero = u->hero; u16 key = u->key, c = u->cell; int vis = VISIBLE(c) != 0;
    if (!ALIVE(u)) return;
    side[sd].lost++;
    if (hero) hero_down(u);
    drop_boom(u);
    unit_remove(u);
    if (ugfx[type].nd && gore < 2) { /* тело падает и лежит */
        u->act = ACT_DYING; u->type = type; u->side = sd; u->x = (s16)(px << 4); u->y = (s16)(py << 4); u->cell = u->next = c; u->dir = dir; u->timer = 0; u->frame = 0; u->tag = tag; u->slot = slot; u->key = key; u->sel = 0; u->buff = 0;
        if (unit_id(u) > unit_hi) unit_hi = unit_id(u);
        if (vis && !(t->fl & UF_UNDEAD)) fx_new(UG_FX_BLOOD, px, (s16)(py - 6), 5, 1);
    } else if (vis) { fx_new(UG_FX_BOOM, px, (s16)(py - 4), 4, 1); if (t->fl & UF_SHIP) fx_new(UG_FX_SPLASH, px, py, 6, 2); }
    if (vis) sfx_at((u16)(t->role == R_SIEGE || t->role == R_HARV || (t->fl & (UF_SHIP | UF_FLY)) ? SFX_BOOM : t->fl & UF_BEAST ? SFX_DIE_BEAST : (t->fac == FC_HORDE) ? SFX_DIE_ORC : t->fac == FC_HIVE ? SFX_DIE_BUG : SFX_DIE), px, py);
}
/* гнойник рвётся не сразу, а по очереди: цепочка идёт волной, и стек цел */
static u16 booms[16]; static u8 boom_n;
static void drop_boom(const Unit *u) { if ((UTYPE(u)->fl & UF_BOOM) && boom_n < 16) booms[boom_n++] = u->cell; }
static void booms_tick(void) {
    u16 c = booms[0], i; if (!boom_n) return;
    boom_n--; for (i = 0; i < boom_n; i++) booms[i] = booms[i + 1];
    fx_new(UG_FX_SPORE, (s16)(CX(c) * 16 + 8), (s16)(CY(c) * 16 + 8), 6, 1); sfx_at(SFX_SPLAT, (s16)(CX(c) * 16 + 8), (s16)(CY(c) * 16 + 8)); splash(c, 1, 40, W_SPORE, SD_X, 0);
}

/* ---------- урон ---------- */
s16 roll_dmg(u8 sd, u8 dmg, u8 rank, u8 wpn, u8 arm) {
    u16 v = (u16)(dmg * dmg_tab[wpn][arm]);                     /* x8 */
    v += (v >> 3) * (u16)(rank + side[sd].up_atk);
    if (side[sd].b_dmg) v = (u16)(v + (s16)((s16)v * side[sd].b_dmg) / 100);
    v = (u16)((v * (u16)(12 + (rnd() & 7))) >> 7);               /* 0.75..1.2 и деление на 8 */
    return v ? (s16)v : 1;
}
static void gain_xp(Unit *u, const UType *v) {
    u16 g = (u16)(1 + v->cost / 120);
    if (u->hero) { hero_xp(u, (u16)(v->cost / 4 + 10)); return; }
    if (u->rank >= 3) return;
    g += u->xp; u->xp = (u8)(g > 250 ? 250 : g);
    { static const u8 need[3] = {5, 14, 30}; if (u->xp >= need[u->rank]) { u->rank++; u->xp = 0; unit_stats(u); u->hp += (s16)((u->maxhp - u->hp) >> 1); if (u->vis) { fx_new(UG_FX_SPARK, u->x >> 4, (s16)((u->y >> 4) - 8), 5, 1); if (u->side == SD_ME) sfx(SFX_RANK); } } }
}
void unit_hurt(Unit *u, s16 dmg, u8 from) {
    nap[unit_id(u)] = 0; if (HERO_LIES(u)) return;
    const UType *t = UTYPE(u);
    if (!ALIVE(u) || u->act == ACT_INSIDE) return;
    if (u->buff & BF_SHIELD) dmg >>= 2;
    if (u->buff & BF_CURSE) dmg += dmg >> 1;
    if (u->side == SD_ME && difficulty == 0) dmg -= dmg >> 2;
    else if (u->side == SD_ME && difficulty == 2) dmg += dmg >> 2;
    if (dmg < 1) dmg = 1;
    u->hp -= dmg; u->flash = 4;
    if (from && from < TB) {
        Unit *a = &units[from];
        if (u->hp <= 0) { side[a->side].kills++; if (ALIVE(a)) { gain_xp(a, t); if (UTYPE(a)->fac == FC_DOGS && t->cost >= 80 && a->side == SD_ME) side[SD_ME].ichor += 8; } }
        else if (ALIVE(a) && !(t->fl & UF_NOATK) && FOES(u->side, a->side)) {
            if (!u->atgt && !u->target && (u->order == O_NONE || u->order == O_AMOVE || u->order == O_PATROL)) u->atgt = from;
            if (!(u->tick & 7)) { /* соседи вступаются */
                const s16 *p = RING; u16 n = ring_cnt[4];
                while (n--) { u16 k = (u16)(u->cell + *p++); if (k < MCELLS && m_unit[k]) { Unit *f = &units[m_unit[k]]; if (f->side == u->side && !f->atgt && !f->target && f->order == O_NONE && !(UTYPE(f)->fl & UF_NOATK)) f->atgt = from; } }
            }
        } else if (t->fl & UF_CIV) { u->order = O_MOVE; u->goal = u->home = free_near((u16)(u->cell + dir_off[a->dir] * 4) & 4095, PB_FOOT, 4); if (u->goal == 0xFFFF) u->goal = u->home = u->cell; }
    }
    if (u->side == SD_ME) ai_alarm(u->cell);
    if (u->hp <= 0 && !(u->hero && hero_fall(u))) unit_kill(u, dmg > t->hp && t->hp < 60 ? 2 : 1);
}
void hit_target(u8 t, s16 dmg, u8 from) { if (t < TB) unit_hurt(&units[t], dmg, from); else bld_hurt((u8)(t - TB), dmg, from); }
void splash(u16 c, u8 r, s16 dmg, u8 wpn, u8 sd, u8 from) {
    const s16 *p = RING; u16 n = ring_cnt[r], i = 0, last = 0; u8 k;
    for (; i < n; i++) {
        u16 q = (u16)(c + p[i]); u8 id; s16 d = i ? (s16)(dmg >> 1) : dmg;
        if (q >= MCELLS) continue;
        id = m_unit[q];
        if (id && (sd == SD_X || FOES(sd, units[id].side) || i == 0)) unit_hurt(&units[id], (s16)((d * dmg_tab[wpn][UTYPE(&units[id])->arm]) >> 3), from);
        id = m_bld[q];
        if (id & BC_WALL) wall_hit(q, d);
        else if (id && !(id & BC_OVER) && id != last && (sd == SD_X || FOES(sd, blds[id].side))) { last = id; bld_hurt(id, (s16)((d * dmg_tab[wpn][A_BLD]) >> 3), from); }
    }
    for (k = 0; k < fly_n; k++) if (dist_cells(units[flyers[k]].cell, c) <= r && dmg_tab[wpn][A_AIR] > 4 && (sd == SD_X || FOES(sd, units[flyers[k]].side))) unit_hurt(&units[flyers[k]], dmg, from);
}

/* ---------- кого бить ---------- */
u8 scan_from(u16 c, u8 sd, u8 r, int air) { /* ближайший враг; мирные и здания — если бойцов нет */
    u8 k, best = 0, civ = 0, s; s16 x = (s16)CX(c), y = (s16)CY(c), R = r; u16 bd = (u16)(r + 1), cd = bd, any = 0, bany = 0, foe = side[sd].foe;
    { s16 x0 = (x - R) >> 3, x1 = (x + R) >> 3, y0 = (y - R) >> 3, y1 = (y + R) >> 3, n; const u8 *q, *b; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > 7) x1 = 7; if (y1 > 7) y1 = 7;
      q = &sect[(y0 << 3) + x0]; b = &bsect[(y0 << 3) + x0]; x1 -= x0; x0 = 7 - x1;
      for (y1 -= y0; y1 >= 0; y1--) { n = x1; do { any |= *q++; bany |= *b++; } while (--n >= 0); q += x0; b += x0; } }
    any &= foe; bany &= foe; if (!(any | bany)) return 0;
    for (s = 0; any; s++, any >>= 1) if (any & 1) for (k = s_head[s]; k; k = s_next[k]) {
        const Unit *u = &units[k]; s16 dx = (s16)((u->cell & 63) - x), dy; u16 d, fl;
        if (dx < 0) dx = -dx;
        if (dx > R) continue;
        dy = (s16)((u->cell >> 6) - y); if (dy < 0) dy = -dy;
        if (dy > R) continue;
        d = (u16)(dx > dy ? dx + (dy >> 1) : dy + (dx >> 1)); if (d >= bd) continue;
        if (!ALIVE(u) || u->act == ACT_INSIDE || u->side != s || (u->buff & BF_HIDE)) continue;
        fl = UTYPE(u)->fl; if ((fl & UF_FLY) && !air) continue;
        if (u->type == UG_N_MAGGOT) continue;
        if (fl & UF_NOATK) { if (d < cd) { cd = d; civ = k; } } else { bd = d; best = k; }
    }
    if (best) return best;
    if (civ) return civ;
    for (s = 0; bany; s++, bany >>= 1) if (bany & 1) for (k = b_head[s]; k; k = b_next[k]) {
        const Bld *b = &blds[k]; s16 dx = (s16)(b->x - x), dy; u16 d;
        if (dx > R) continue;
        if (dx < 0) { dx = (s16)(1 - dx - b->w); if (dx < 0) dx = 0; else if (dx > R) continue; }
        dy = (s16)(b->y - y); if (dy > R) continue;
        if (dy < 0) { dy = (s16)(1 - dy - b->h); if (dy < 0) dy = 0; else if (dy > R) continue; }
        if (b->state == BS_FREE || b->side != s) continue;
        d = (u16)(dx > dy ? dx + (dy >> 1) : dy + (dx >> 1)); if (b->type == BT_TOWER && d > 1) d--; if (d < bd) { bd = d; best = (u8)(TB + k); } }
    return best;
}
static int can_air(const UType *t) { return (t->proj && dmg_tab[t->wpn][A_AIR] > 1 && t->proj != PJ_ROCK && t->proj != PJ_BOMB) || (t->fl & UF_FLY && t->proj != PJ_BOMB); }
u8 scan_foe(const Unit *u, u8 r) { const UType *t = UTYPE(u); if (t->fl & UF_NOATK) return 0; return scan_from(u->cell, u->side, r, can_air(t)); }

/* ---------- шаг ---------- */
static u16 speed_of(const Unit *u, const UType *t) {
    u16 s = t->speed;
    if (u->hero) s = hero_speed(u);
    if (side[u->side].b_spd) s = (u16)(s + (s16)((s16)s * side[u->side].b_spd) / 100);
    if (u->buff & BF_RAGE) s += s >> 2;
    if (m_pass[u->next] & PB_SOFT && !(t->fl & (UF_BEAST | UF_HOVER)) && t->role != R_HARV) s -= s >> 2;
    if (u->buff & BF_CURSE) s >>= 1;
    return s < 3 ? 3 : s;
}
static void step_go(Unit *u, const UType *t, u16 n, u8 d) { /* пошёл: такты шага и скорость по осям */
    u16 cnt = speed_of(u, t); nap[unit_id(u)] = 0; u->next = n; u->dir = d; u->act = ACT_STEP; if (d & 1) cnt = (u16)((cnt * 181u) >> 8);
    cnt = (u16)((256 + cnt - 1) / cnt); if (cnt < 3) cnt = 3; if (cnt > 200) cnt = 200;
    u->timer = (u8)cnt; { s8 v = (s8)(256 / cnt); u->vx = (s8)(dir_x[d] * v); u->vy = (s8)(dir_y[d] * v); }
    if (sees(u->side)) fog_step(u->cell, n, u->sight, d);
    else u->vis = VISIBLE(n) != 0;
}
static int corner(u16 c, u8 d, u8 m) { return (d & 1) && ((m_pass[c + dir_off[(d - 1) & 7]] | m_pass[c + dir_off[(d + 1) & 7]]) & m); }
static int try_step(Unit *u, const UType *t, u8 d) {
    u16 n = (u16)(u->cell + dir_off[d]); u8 m = pass_mask(t);
    if (n >= MCELLS || (m_pass[n] & m) || m_unit[n]) return 0;
    if ((d & 1) && ((m_pass[u->cell + dir_off[(d - 1) & 7]] | m_pass[u->cell + dir_off[(d + 1) & 7]]) & m)) return 0;
    m_unit[u->cell] = 0; m_unit[n] = (u8)unit_id(u); step_go(u, t, n, d);
    return 1;
}
static int greedy(Unit *u, const UType *t, u16 c) {
    static const s8 alt[5] = {0, 1, -1, 2, -2}; u8 d = dir_cell(u->cell, c), k; s8 s = (u->tick & 8) ? 1 : -1; u16 d0 = dist_cells(u->cell, c);
    for (k = 0; k < 5; k++) { u8 e = (u8)((d + alt[k] * s) & 7); u16 n = (u16)(u->cell + dir_off[e]); if (k > 2 && dist_cells(n, c) > d0) continue; if (try_step(u, t, e)) return 1; }
    return 0;
}
static int free_to_move(const Unit *o, int swp) { return o->act == ACT_STAND && (o->order != O_HOLD || (swp && o->side != SD_ME)) && !o->atgt && !o->target && !(o->buff & (BF_ROOT | BF_STUN)); }
static int nudge(Unit *o, u8 d) { /* свой стоит на дороге — пусть посторонится */
    static const s8 alt[7] = {2, -2, 1, -1, 3, -3, 0}; u8 k; const UType *t = UTYPE(o);
    if (!free_to_move(o, 0)) return 0;
    for (k = 0; k < 7; k++) if (try_step(o, t, (u8)((d + alt[k]) & 7))) { o->home = o->next; return 1; }
    return 0;
}
static int swap(Unit *u, const UType *t, Unit *o, u8 d) { /* в узком проходе не разойтись — меняемся местами */
    u16 a = u->cell, b = o->cell; const UType *q = UTYPE(o); u8 mo = pass_mask(q);
    if (!free_to_move(o, 1) || (t->fl | q->fl) & UF_BIG || (m_pass[a] & mo) || (m_pass[b] & pass_mask(t)) || corner(a, d, (u8)(mo | pass_mask(t)))) return 0;
    m_unit[a] = (u8)unit_id(o); m_unit[b] = (u8)unit_id(u); step_go(u, t, b, d); step_go(o, q, a, (u8)((d + 4) & 7)); o->pn = o->pi = 0; if (o->order == O_NONE) o->home = a;
    return 1;
}
/* идти по пути; 0 — путь кончился */
static int follow(Unit *u, const UType *t) {
    u8 d; u16 n; static const s8 alt[4] = {1, -1, 2, -2};
    if (u->buff & BF_ROOT) return 1;
    if (u->pwait) { if (!(u->tick & 3) && !u->stuck) greedy(u, t, u->goal); return 1; }      /* по свежему приказу трогаемся сразу; в заторе ждём дорогу стоя */
    if (u->pi >= u->pn) return 0;
    d = u->path[u->pi >> 1]; d = (u->pi & 1) ? d >> 4 : d & 15;
    if (try_step(u, t, d)) { u->pi++; u->stuck = (u8)(u->stuck > 3 ? u->stuck - 3 : 0); return 1; }      /* дорога пошла — успокаиваемся быстро */
    n = (u16)(u->cell + dir_off[d]); u->dir = d;
    if (m_pass[n] & pass_mask(t)) { u->pn = u->pi = 0; u->stuck += 2; return 0; }
    if (m_unit[n]) {
        Unit *o = &units[m_unit[n]]; int fr = !FOES(u->side, o->side);
        u->stuck++;
        if (fr && (o->act == ACT_STEP || o->pwait || o->pi < o->pn)) { if (u->stuck < 10) return 1; }
        else if (fr) nudge(o, d);                                /* союзник и мирный тоже посторонятся */
        if (fr && u->stuck >= 9 && u->act == ACT_STAND && swap(u, t, o, d)) { u->pi++; u->stuck = 4; return 1; }
        if (dist_cells(u->cell, u->goal) <= 2 && fr) return 0;
        if (u->stuck > 6) {
            u8 k; for (k = 0; k < 4; k++) if (try_step(u, t, (u8)((d + alt[k ^ (u->tick & 1)]) & 7))) { if (k < 2) u->pi++; u->stuck += 2; return 1; }      /* обошли соседа — и дальше той же дорогой, на клетку в стороне */
        }
        if (u->stuck > 60) { u->pn = u->pi = 0; return 0; }
        return 1;
    }
    u->pn = u->pi = 0; return 0;                                  /* угол закрыт — пересчитать */
}
/* добраться до клетки: 1 — в пути, 0 — на месте или не выходит */
static int go_to(Unit *u, const UType *t, u16 c, u8 bld) {
    if (follow(u, t)) return 1;
    if (u->cell == c || u->stuck > 60) return 0;
    if (dist_cells(u->cell, c) <= 1 && !bld) { if (greedy(u, t, c)) { if (u->next != c) u->stuck += 6; return 1; } u->stuck += 8; return u->stuck <= 60; }
    path_ask(u, c, bld);
    if (!u->pwait && u->pi >= u->pn) { u->stuck += 6; return u->stuck <= 60; }
    return follow(u, t);
}

/* ---------- удар ---------- */
static s16 my_dmg(const Unit *u, const UType *t, u8 arm) { s16 d = roll_dmg(u->side, u->hero ? hero_dmg(u) : t->dmg, u->rank, t->wpn, arm); if (u->buff & BF_RAGE) d += d >> 1; return d; }
static void strike(Unit *u, const UType *t) { /* момент удара */
    u8 tg = u->target ? u->target : u->atgt, id = (u8)unit_id(u); u16 c = target_cell(tg, u->cell); s16 px = u->x >> 4, py = (s16)((u->y >> 4) - 6), d;
    if (c == 0xFFFF) return;
    d = my_dmg(u, t, tg < TB ? UTYPE(&units[tg])->arm : A_BLD);
    if (u->buff & BF_HIDE) { u->buff &= (u8)~BF_HIDE; d += d; }
    if (!t->proj) { hit_target(tg, d, id); if (u->vis || VISIBLE(u->cell)) sfx_at(t->fl & UF_BEAST ? SFX_BITE : t->role == R_HVY ? SFX_CLUB : SFX_SWORD, px, py); if (tg < TB && VISIBLE(c)) fx_new(UTYPE(&units[tg])->arm >= A_HEAVY ? UG_FX_SPARK : UG_FX_BLOOD, (s16)(CX(c) * 16 + 8), (s16)(CY(c) * 16), 3, 1); return; }
    if (t->role == R_SIEGE) { d = (s16)(t->dmg + ((t->dmg * (u->rank + side[u->side].up_atk)) >> 3)); }
    shot_new(t->proj, (s16)(px + dir_x[u->dir] * 7), (s16)(py + dir_y[u->dir] * 5), tg, c, d, t->wpn, u->side, id, t->role == R_SIEGE || t->proj == PJ_BOMB || t->proj == PJ_FIRE ? 1 : 0);
}
static u8 range_of(const Unit *u, const UType *t) { u8 r = t->range; if (u->hero) r = hero_range(u, r); return r; }
/* сражаться с целью: 1 — занят этим */
static int engage(Unit *u, const UType *t, u8 tg, int chase) {
    u16 c = target_cell(tg, u->cell), d; u8 r = range_of(u, t);
    if (c == 0xFFFF) return 0;
    if (tg < TB && ((UTYPE(&units[tg])->fl & UF_FLY) && !can_air(t))) return 0;
    if (tg < TB && (units[tg].buff & BF_HIDE)) return 0;
    d = dist_cells(u->cell, c);
    if (d <= r && !(t->role == R_SIEGE && d < 2)) {
        u->dir = dir_cell(u->cell, c); u->pwait = 0; u->pn = u->pi = 0; u->stuck = 0;
        if (!u->reload) { u->act = ACT_SWING; u->timer = 0; u->reload = (u8)(u->buff & BF_RAGE ? t->reload - (t->reload >> 2) : t->reload); } else u->lazy |= 4;
        return 1;
    }
    if (!chase || (t->fl & UF_FLY)) return 0;
    if (u->buff & BF_ROOT) return 1;
    if (tg >= TB) { if (u->goal != c && !(u->pwait) && u->pi >= u->pn) { path_ask(u, c, m_bld[c] & 63); } return go_to(u, t, u->goal == c ? c : u->goal, (u8)(tg - TB)); }
    if (d <= 7 && u->stuck < 5) { /* рядом — напрямик; ходим вдоль стены или берега — значит, нужна дорога, и с неё десяток шагов не сворачиваем */
        u->pwait = 0; if (!greedy(u, t, c)) u->stuck++; else { u->pn = u->pi = 0; if (dist_cells(u->next, c) >= d) u->stuck++; }
        if (u->stuck >= 5) u->stuck = 30;
        return 1;
    }
    if (dist_cells(u->goal, c) > 2 || (!u->pwait && u->pi >= u->pn)) { path_ask(u, c, 0); if (!u->pwait && u->pi >= u->pn) u->stuck += 4; }
    if (u->stuck > 60) return 0;
    follow(u, t); return 1;
}

/* ---------- сборщик ---------- */
#define LOAD_MAX 200
static u16 seeds[16], lost[NSIDE];                              /* жилы на старте; куда сборщикам стороны не дойти */
static u16 near_ichor(const Unit *u) { /* xp сборщика — сколько раз подряд не дошёл: каждый раз пробует клетку подальше */
    const s16 *p = RING; u16 c = u->cell, n = ring_cnt[10], best = 0xFFFF, bd = 999, i, skip = u->xp & 15;
    while (n--) { u16 q = (u16)(c + *p++); s16 dx; if (q >= MCELLS || !(m_pass[q] & PB_ICHOR) || m_unit[q]) continue; dx = (s16)CX(q) - (s16)CX(c); if (dx > 10 || dx < -10) continue; if (skip) { skip--; best = q; continue; } return q; }
    if (best != 0xFFFF && u->xp < 6) return best;
    for (i = 0; i < 16; i++) if (spots[i] && !((lost[u->side] >> i) & 1)) { u16 d = dist_cells(spots[i], c); if (d < bd) { bd = d; best = spots[i]; } }
    return best;
}
/* земля кровоточит: вычерпанная жила понемногу набирается заново */
static void bleed(void) {
    u8 k = (u8)((b_frame >> 5) & 15); u16 s = seeds[k], c, t; if ((b_frame & 31) || !s) return;
    if (!(b_frame & 0x1FFF)) memset(lost, 0, sizeof lost);
    for (t = 0; t < 4; t++) {
        c = (u16)(s + RING[rnd_n(ring_cnt[2])]); if (c >= MCELLS || m_bld[c] || m_unit[c]) continue;
        if (m_ter[c] == CELL_ICHOR_P) ter_set(c, CELL_ICHOR0); else if (m_ter[c] == CELL_SOFT_B || m_ter[c] == CELL_SOFT_C) ter_set(c, CELL_ICHOR_P); else continue;
        ichor_fix(c); spots[((c >> 10) << 2) | ((c & 63) >> 4)] = c; return;
    }
}
static u8 my_ref(Unit *u) { u8 b = (u8)bld_near(u->cell, u->side, BT_REF); u->target = b ? (u8)(TB + b) : 0; return b; }      /* свой куб помним: искать каждый раз дорого */
static void harvest(Unit *u, const UType *t) {
    u16 c;
    if (u->order == O_HARVEST) {
        if (u->load >= LOAD_MAX) { u->home = u->cell; u->order = O_RETURN; u->pn = u->pi = 0; u->pwait = 0; u->goal = u->cell; u->stuck = 0; my_ref(u); return; }
        if ((m_pass[u->cell] & PB_ICHOR) && (u->pi >= u->pn || u->cell == u->goal)) {
            u->pwait = 0; u->pn = u->pi = 0;
            u->frame = (u8)(0x80 | ((u->tick >> 3) & 1));                 /* работает хоботом */
            if (++u->timer >= 14) {
                u->timer = 0; u->load += 10; u->xp = 0; maggot_noise(u->cell);
                if (rnd_n(9) == 0) { c = u->cell; if (m_ter[c] == CELL_ICHOR_P) ter_set(c, (rnd() & 1) ? CELL_SOFT_B : CELL_SOFT_C); else ter_set(c, CELL_ICHOR_P); ichor_fix(c); }
                if (u->vis && !(rnd() & 3)) sfx_at(SFX_SLURP, u->x >> 4, u->y >> 4);
            }
            return;
        }
        u->frame = 0;
        if (follow(u, t)) return;
        c = (m_pass[u->home] & PB_ICHOR) && !m_unit[u->home] && u->stuck < 20 ? u->home : near_ichor(u);
        if (c == 0xFFFF) { if (u->load) { u->order = O_RETURN; u->stuck = 0; } else if (!(u->tick & 63)) greedy(u, t, (u16)(u->cell + dir_off[rnd() & 7])); return; }
        u->home = c;
        if (!go_to(u, t, c, 0)) { /* не дошёл: полупустой — домой, пустой — ищет дальше */
            if (dist_cells(u->cell, c) > 10) lost[u->side] |= (u16)(1 << (((c >> 10) << 2) | ((c & 63) >> 4)));
            u->home = 0; u->stuck = 0; if (u->xp < 200) u->xp++; if (u->side == SD_ME && (u->xp & 15) == 8) msg_at("СБОРЩИКУ НЕ ПРОЙТИ", u->cell); if (u->load >= 40) { u->order = O_RETURN; my_ref(u); } }
        return;
    }
    /* домой, к перегонному кубу */
    { u8 b = u->target > TB ? (u8)(u->target - TB) : 0; u16 k;
      if (b && (blds[b].type != BT_REF || blds[b].state != BS_WORK || blds[b].side != u->side)) b = 0;
      if (b ? !(u->tick & 63) : !(u->tick & 15)) { b = my_ref(u); if (!b && !u->load) u->order = O_NONE; }
      if (!b) { follow(u, t); return; }
      k = target_cell((u8)(TB + b), u->cell);
      if (dist_cells(u->cell, k) <= 1) {
          Bld *f = &blds[b];
          if (f->busy) { u->pn = u->pi = 0; u->pwait = 0; return; }
          f->busy = (u8)unit_id(u); u->act = ACT_INSIDE; u->timer = 0; u->target = 0; u->goal = b;
          m_unit[u->cell] = 0; if (sees(u->side)) fog_eye(u->cell, u->sight, -1);
          return;
      }
      if (!go_to(u, t, k, (u8)b)) u->stuck = 0;
    }
}
static void inside(Unit *u) {
    Bld *f = &blds[u->goal]; u16 c;
    if (f->state == BS_FREE || f->type != BT_REF || f->busy != unit_id(u)) { goto out; }
    if (u->load) {
        if (!(u->tick & 1)) { u8 k = u->load >= 8 ? 8 : u->load; u16 v = (u16)(k + ((k * side[u->side].up_eco) >> 2)); u->load -= k; if (side[u->side].handicap) v = (u16)((v * side[u->side].handicap) >> 3); side[u->side].ichor += v; side[u->side].mined += v; if (u->side == SD_ME && !(u->tick & 7)) sfx_at(SFX_COIN, u->x >> 4, u->y >> 4); }
        return;
    }
    if (++u->timer < 10) return;
    f->busy = 0;
out:
    c = free_near(CELL(f->x + 1, f->y + f->h), PB_FOOT, 6);
    if (c == 0xFFFF) { u->timer = 0; return; }
    u->act = ACT_STAND; u->cell = u->next = u->goal = c; u->x = (s16)(CX(c) * 256 + 128); u->y = (s16)(CY(c) * 256 + 128); m_unit[c] = (u8)unit_id(u); if (sees(u->side)) fog_eye(c, u->sight, 1);
    u->order = O_HARVEST; u->pn = u->pi = 0; u->stuck = 0; u->timer = 0;
}

/* ---------- заклинания бойцов ---------- */
int spell_cast(Unit *u, u8 sp, u16 c, u8 tg) {
    const s16 *p = RING; u16 n; s16 px = u->x >> 4, py = u->y >> 4; u8 done = 0, id = (u8)unit_id(u);
    switch (sp) {
    case SP_TONIC: if (!tg || tg >= TB) return 0; { Unit *v = &units[tg]; v->hp += 45; if (v->hp > v->maxhp) v->hp = v->maxhp; v->buff &= (u8)~(BF_CURSE | BF_ROOT | BF_BURN); fx_new(UG_FX_HEAL, v->x >> 4, v->y >> 4, 6, 2); sfx_at(SFX_HEAL, px, py); done = 1; } break;
    case SP_PREACH: if (!tg || tg >= TB) return 0; { Unit *v = &units[tg]; if (v->hero) return 0; v->buff |= BF_STUN; v->buft = 90; v->pn = v->pi = 0; fx_new(UG_FX_CURSE, v->x >> 4, (s16)(v->y >> 4), 8, 3); sfx_at(SFX_PREACH, px, py); done = 1; } break;
    case SP_RAGE: for (n = ring_cnt[3]; n--;) { u16 q = (u16)(u->cell + *p++); u8 k; if (q >= MCELLS || !(k = m_unit[q]) || units[k].side != u->side) continue; units[k].buff |= BF_RAGE; units[k].buft = 200; done = 1; }
        fx_new(UG_FX_RING, px, py, 4, 1); sfx_at(SFX_ROAR, px, py); break;
    case SP_ROOTS: for (n = ring_cnt[1]; n--;) { u16 q = (u16)(c + *p++); u8 k; if (q >= MCELLS || !(k = m_unit[q]) || !FOES(u->side, units[k].side)) continue; if (units[k].act == ACT_STEP) continue; units[k].buff |= BF_ROOT; units[k].buft = 150; fx_new(UG_FX_ROOTS, (s16)(CX(q) * 16 + 8), (s16)(CY(q) * 16 + 8), 12, 1); unit_hurt(&units[k], 8, id); done = 1; }
        sfx_at(SFX_MAGIC, px, py); break;
    case SP_FIREBALL: shot_new(PJ_FIRE, px, (s16)(py - 8), 0, c, 55, W_FIRE, u->side, id, 1); sfx_at(SFX_FIRE, px, py); done = 1; break;
    case SP_MIND: if (!tg || tg >= TB) return 0; { Unit *v = &units[tg]; if (v->hero || UTYPE(v)->cost > 380 || (UTYPE(v)->fl & (UF_BIG | UF_FLY | UF_SHIP))) return 0; unit_convert(v, u->side); fx_new(UG_FX_RING, v->x >> 4, v->y >> 4, 4, 1); sfx_at(SFX_MIND, px, py); done = 1; } break;
    }
    if (done) { u->act = ACT_SWING; u->timer = 100; }
    return done;
}
void unit_convert(Unit *u, u8 sd) { /* переходит на другую сторону */
    const UType *t = UTYPE(u); u8 o = u->side; u16 c = u->act == ACT_STEP ? u->next : u->cell;
    if (o == sd) return;
    nap[unit_id(u)] = 0;
    if (sees(o)) fog_eye(c, u->sight, -1);
    side[o].nunit--; side[o].meat -= t->meat; if (u->type < UG_H_VELENA) side[o].ntype[t->role]--;
    target_clear((u8)unit_id(u));
    u->side = sd; u->target = u->atgt = 0; u->order = O_NONE; u->home = c; u->pwait = 0; u->pn = u->pi = 0; u->slot = 255;
    side[sd].nunit++; side[sd].meat += t->meat; if (u->type < UG_H_VELENA) side[sd].ntype[t->role]++;
    if (sees(sd)) { fog_eye(c, u->sight, 1); u->vis = 1; }
    if (u->sel) { u->sel = 0; sel_n--; panel_refresh(); }
}
static int caster(Unit *u, const UType *t) {
    u8 r = 5, k;
    if (u->load < 100) { if (!(u->tick & 3)) u->load++; }
    if (u->load < 60 || (u->tick & 15)) return 0;
    if (t->spell == SP_TONIC) {
        const s16 *p = RING; u16 n = ring_cnt[r]; u8 best = 0; s16 lack = 14;
        while (n--) { u16 q = (u16)(u->cell + *p++); if (q >= MCELLS || !(k = m_unit[q])) continue; { Unit *v = &units[k]; if (!FOES(u->side, v->side) && v->side != SD_NEUT && v->maxhp - v->hp > lack && !(UTYPE(v)->role == R_SIEGE || (UTYPE(v)->fl & UF_SHIP))) { lack = v->maxhp - v->hp; best = k; } } }
        if (best && spell_cast(u, SP_TONIC, 0, best)) { u->load -= 45; u->dir = dir_cell(u->cell, units[best].cell); return 1; }
        return 0;
    }
    k = u->target ? u->target : u->atgt; if (!k || k >= TB || dist_cells(u->cell, units[k].cell) > r) return 0;
    if (t->spell == SP_MIND && u->load < 95) return 0;
    if (spell_cast(u, t->spell, units[k].cell, k)) { u->load -= t->spell == SP_MIND ? 95 : 60; return 1; }
    return 0;
}

/* ---------- летуны ---------- */
static void fly_tick(Unit *u, const UType *t) {
    u8 tg = u->target ? u->target : u->atgt; u16 c = 0xFFFF; s16 tx, ty, dx, dy, ax, ay; u16 sp = speed_of(u, t); u8 r = range_of(u, t), i;
    if (u->buff & BF_STUN) return;
    if (tg) { c = target_cell(tg, u->cell); if (c == 0xFFFF || (tg < TB && (UTYPE(&units[tg])->fl & UF_FLY) && !can_air(t))) { u->atgt = 0; tg = 0; } }
    if (!tg && !(u->tick & 15) && (u->order == O_NONE || u->order == O_AMOVE || u->order == O_PATROL || u->order == O_HOLD) && !(t->fl & UF_NOATK)) u->atgt = scan_foe(u, (u8)(u->sight + 1));
    if (tg && dist_cells(u->cell, c) <= r) {
        u->dir = dir_cell(u->cell, c) == 0 && u->cell == c ? u->dir : dir_cell(u->cell, c);
        if (!u->reload) { u->act = ACT_SWING; u->timer = 0; u->reload = t->reload; }
        if (t->proj != PJ_BOMB || u->cell == c) return;
    }
    if (tg && u->order != O_HOLD) { tx = (s16)(CX(c) * 256 + 128); ty = (s16)(CY(c) * 256 + 128); }
    else if (u->order == O_MOVE || u->order == O_AMOVE || u->order == O_PATROL || u->order == O_FOLLOW) {
        if (u->order == O_FOLLOW) { u16 f = target_cell(u->target, u->cell); if (f != 0xFFFF) u->home = f; }
        tx = (s16)(CX(u->home) * 256 + 128); ty = (s16)(CY(u->home) * 256 + 128);
    } else { tx = (s16)(CX(u->home) * 256 + 128); ty = (s16)(CY(u->home) * 256 + 128); }
    dx = tx - u->x; dy = ty - u->y; ax = ABS(dx); ay = ABS(dy);
    if (ax + ay <= (s16)sp * 2) {
        if (u->order == O_MOVE || u->order == O_AMOVE) u->order = O_NONE;
        else if (u->order == O_PATROL) { u16 k = u->home; u->home = u->goal; u->goal = k; }
        u->act = ACT_STAND;
    } else {
        u8 d = dir_to(dx, dy); s16 sd = (d & 1) ? (s16)((sp * 181u) >> 8) : (s16)sp; u16 oc = u->cell;
        u->dir = d; u->x += (s16)(dir_x[d] * sd); u->y += (s16)(dir_y[d] * sd);
        if (!(d & 1)) { if (dir_x[d]) { if (ay > 20) u->y += dy > 0 ? 6 : -6; } else if (ax > 20) u->x += dx > 0 ? 6 : -6; }
        if (u->x < 300) u->x = 300;
        if (u->y < 300) u->y = 300;
        u->cell = u->next = CELL(u->x >> 8, u->y >> 8);
        if (u->cell != oc) { if (sees(u->side)) fog_shift(oc, u->cell, u->sight); else u->vis = VISIBLE(u->cell) != 0; }
    }
    if (!(u->tick & 3)) for (i = 0; i < fly_n; i++) if (flyers[i] != unit_id(u)) { /* не слипаться */
        Unit *v = &units[flyers[i]]; s16 ex = u->x - v->x, ey = u->y - v->y;
        if (ABS(ex) < 180 && ABS(ey) < 180) { u16 oc = u->cell; u->x += (s16)(ex >= 0 ? 24 : -24); u->y += (s16)(ey >= 0 ? 20 : -20); u->cell = u->next = CELL(u->x >> 8, u->y >> 8); if (u->cell != oc && sees(u->side)) fog_shift(oc, u->cell, u->sight); }
    }
}

/* ---------- такт бойца ---------- */
static void brain(Unit *u, const UType *t) {
    u8 tg; u->lazy &= 3;
    if (u->buff & BF_STUN) return;
    if (t->fl & UF_HARV) { if (u->order == O_HARVEST || u->order == O_RETURN) { harvest(u, t); return; } }
    if ((t->fl & UF_CAST) && caster(u, t)) return;
    if (u->hero && hero_think(u)) return;
    /* цель по приказу */
    if (u->order == O_ATTACK) { if (u->target && engage(u, t, u->target, 1)) return; u->order = O_NONE; u->target = 0; u->home = u->cell; u->stuck = 0; }
    tg = u->atgt;
    if (u->order != O_MOVE && u->order != O_FOLLOW && !(t->fl & UF_NOATK)) {
        if (tg) {
            if (!engage(u, t, tg, u->order != O_HOLD)) { u->atgt = tg = 0; u->stuck = 0; }
            else {
                if (u->order == O_NONE && dist_cells(u->cell, u->home) > 9) { u->atgt = 0; u->order = O_MOVE; u->goal = u->home; u->pn = u->pi = 0; u->pwait = 0; }
                else if (!(u->tick & 31) && tg >= TB) { u8 k = scan_foe(u, u->sight); if (k && k < TB) u->atgt = k; }
                return;
            }
        }
        if (!(u->tick & 7)) { u8 r = u->order == O_HOLD ? range_of(u, t) : u->sight; tg = scan_foe(u, r); if (tg) { u->atgt = tg; u->stuck = 0; if (u->order == O_AMOVE || u->order == O_PATROL) u->pn = u->pi = 0; return; } }
    }
    switch (u->order) {
    case O_MOVE: case O_AMOVE:
        if (u->cell == u->home) goto arrived;
        { u16 d0 = dist_cells(u->cell, u->home);             /* последние шаги — напрямик. Шаг вбок тоже затор: иначе у занятого места топчутся вечно */
          if (d0 <= 3 && u->stuck < 24) {
              const Unit *o = &units[m_unit[u->home]]; u->pwait = 0;
              if (o != units && o->act == ACT_STAND && o->order == O_NONE && !FOES(u->side, o->side)) goto arrived;      /* место уже занял свой — встать тут же */
              if (!greedy(u, t, u->home)) u->stuck += 3; else if (dist_cells(u->next, u->home) >= d0) u->stuck += 10;
              return;
          } }
        if (u->stuck >= 24 && dist_cells(u->cell, u->home) <= 4) goto arrived;
        if (u->goal != u->home && dist_cells(u->cell, u->goal) <= 1) { u->goal = u->home; u->pn = u->pi = 0; u->pwait = 0; }      /* середина строя пройдена, своё место — на другом краю */
        if (go_to(u, t, u->goal, 0)) return;
        if (u->stuck <= 60 && u->cell != u->goal && dist_cells(u->cell, u->goal) > 3) return;
    arrived:
        u->order = O_NONE; u->home = u->cell; u->stuck = 0; u->pn = u->pi = 0; u->pwait = 0;
        break;
    case O_PATROL:
        if (dist_cells(u->cell, u->goal) <= 1 || !go_to(u, t, u->goal, 0)) { u16 k = u->home; u->home = u->goal; u->pn = u->pi = 0; u->pwait = 0; u->stuck = 0; path_ask(u, k, 0); }
        break;
    case O_FOLLOW: { u16 c = target_cell(u->target, u->cell); if (c == 0xFFFF) { u->order = O_NONE; u->home = u->cell; break; }
        if (dist_cells(u->cell, c) > 2) { if (dist_cells(u->goal, c) > 3) path_ask(u, c, 0); go_to(u, t, u->goal, 0); } u->home = u->cell; break; }
    case O_NONE:
        if (u->cell != u->home && !(u->tick & 15) && u->stuck < 10 && !(t->fl & UF_CIV)) { if (dist_cells(u->cell, u->home) > 1) { u->order = O_MOVE; u->goal = u->home; } else u->home = u->cell; }
        else if (t->fl & (UF_CIV | UF_BEAST) && !u->tag && !(u->tick & 127) && !(rnd() & 1)) { u8 d = (u8)(rnd() & 7); u16 n = (u16)(u->cell + dir_off[d]); if (dist_cells(n, u->home) <= 3) try_step(u, t, d); }
        break;
    }
}
static void buffs(Unit *u) {
    if ((u->buff & BF_TEMP) && !(u->tick & 7) && u->tag && !--u->tag) { if (u->vis) fx_new(UG_FX_PUFF, u->x >> 4, u->y >> 4, 5, 1); unit_remove(u); return; }   /* призванные уходят */
    if (u->buff & BF_BURN && !(u->tick & 15)) { unit_hurt(u, 4, 0); if (!ALIVE(u)) return; }
    if (u->buft) { if (!--u->buft) u->buff &= (u8)~(BF_RAGE | BF_ROOT | BF_CURSE | BF_BURN | BF_STUN | BF_SHIELD | BF_HIDE); }
}
static void unit_tick(Unit *u) {
    const UType *t = UTYPE(u);
    u->tick++;
    if (u->reload) u->reload--;
    if (u->flash) u->flash--;
    if (u->buff) { buffs(u); if (!ALIVE(u)) return; }
    if ((t->fl & UF_REGEN) && !(u->tick & 31) && u->hp < u->maxhp && ALIVE(u)) u->hp++;
    switch (u->act) {
    case ACT_STEP:
        u->x += u->vx; u->y += u->vy;
        if (--u->timer) return;
        u->cell = u->next; u->x = (s16)(CX(u->cell) * 256 + 128); u->y = (s16)(CY(u->cell) * 256 + 128); u->act = ACT_STAND;
        if (u->hero || (u->side == SD_ME)) pickup(u);
        if (u->type != UG_N_MAGGOT && (m_pass[u->cell] & PB_SOFT) && !(rnd() & 15)) maggot_noise(u->cell);
        brain(u, t); return;
    case ACT_SWING:
        u->timer++;
        if (u->timer == 6 && u->timer < 100) strike(u, t);
        if (u->timer == 12 || u->timer >= 112) u->act = ACT_STAND;
        return;
    case ACT_DYING: if (++u->timer >= 10) { u->timer = 0; if (++u->frame >= ugfx[u->type].nd) { u->frame = (u8)(ugfx[u->type].nd - 1); u->act = ACT_CORPSE; } } return;
    case ACT_CORPSE: if (++u->timer >= 120) { u->act = ACT_FREE; while (unit_hi && units[unit_hi].act == ACT_FREE) unit_hi--; } return;
    case ACT_INSIDE: inside(u); return;
    case ACT_STAND: if (u->type == UG_N_MAGGOT) { maggot_tick(u); return; } if (t->fl & UF_FLY) fly_tick(u, t); else brain(u, t); return;
    }
}
static void census(void) {
    u8 *A = cen_a[cen_b], *H = cen_h[cen_b], *N = cen_n[cen_b]; u16 i = cen_i, k;
    if (!i) { /* начало круга: здания */
        memset(A, 0, 64); memset(H, 0, NSIDE); cen_fn[cen_b] = 0; cen_i = 1;
        memset(bsect, 0, 64); memset(b_head, 0, NSIDE);
        { const Bld *b = &blds[1]; for (i = 1; i <= bld_hi; i++, b++) if (b->state != BS_FREE) {
            u8 bit = (u8)(1 << b->side), y0 = (u8)((b->y >> 3) << 3), y1 = (u8)(((b->y + b->h - 1) >> 3) << 3), x0 = b->x >> 3, x1 = (u8)((b->x + b->w - 1) >> 3);
            bsect[y0 | x0] |= bit; bsect[y0 | x1] |= bit; bsect[y1 | x0] |= bit; bsect[y1 | x1] |= bit; b_next[i] = b_head[b->side]; b_head[b->side] = (u8)i; } }
        return;
    }
    { const Unit *u = &units[i]; for (k = 0; k < 12 && i <= unit_hi; k++, i++, u++) {
        u16 c; u8 sd; if (u->act == ACT_FREE || u->act >= ACT_DYING) continue;
        sd = u->side; N[i] = H[sd]; H[sd] = (u8)i; c = u->cell; A[((c >> 9) << 3) | ((c & 63) >> 3)] |= (u8)(1 << sd);
        if (u->lazy == 2 && cen_fn[cen_b] < 24) cen_f[cen_b][cen_fn[cen_b]++] = (u8)i; } }
    if (i > unit_hi) { sect = A; s_head = H; s_next = N; flyers = cen_f[cen_b]; fly_n = cen_fn[cen_b]; cen_b ^= 1; cen_i = 0; } else cen_i = (u8)i;
}
void units_spots(void) { u16 c; for (c = 0; c < MCELLS; c++) if (m_pass[c] & PB_ICHOR) spots[((c >> 10) << 2) | ((c & 63) >> 4)] = c; copy_words(seeds, spots, 16); memset(lost, 0, sizeof lost); }
void units_tick(void) {
    u16 f = (u16)b_frame; Unit *u; const Unit *end = &units[unit_hi];
    census(); if (!(f & 3)) booms_tick(); bleed();
    { u16 k, w = sweep; for (k = 0; k < 8; k++) { if (m_pass[w] & PB_ICHOR) spots[((w >> 10) << 2) | ((w & 63) >> 4)] = w; if (!(w & 15)) { u16 s = (u16)(((w >> 10) << 2) | ((w & 63) >> 4)); if (spots[s] && !(m_pass[spots[s]] & PB_ICHOR)) spots[s] = 0; } w = (w + 1) & 4095; } sweep = w; }
    { u8 *z = &nap[(f & 1) - 1]; for (u = &units[1 + (f & 1)]; u <= end; u += 2) {
        u8 act; z += 2; if (*z) { --*z; continue; }
        act = u->act; if (act == ACT_FREE) continue;
        /* большинству в этот такт думать не о чем: шагающим — только шагнуть, стоящим — только стареть */
        if (!(u->buff | u->flash)) {
            if (act == ACT_STEP) { if (u->timer > 1 && !u->reload) { u->tick++; u->timer--; u->x += u->vx; u->y += u->vy; continue; } }
            else if (act == ACT_STAND && (u->lazy & 1)) {
                u8 k = (u8)(u->tick + 1);
                if (u->lazy & 4) { if (u->reload > 1 && (k & 3)) { u->tick = k; u->reload--; continue; } }          /* враг под рукой, оружие заряжается */
                else if (u->target | u->atgt) {}
                else if (!u->reload) { if (u->order == O_NONE || u->order == O_HOLD) { if (k & 7) { *z = (u8)(7 - (k & 7)); u->tick = k | 7; continue; } } else if (u->pwait ? k & 3 : u->stuck > 2 && (k & 1)) { u->tick = k; continue; } }      /* ждёт путь; стоит в толпе */
            }
        }
        unit_tick(u);
    } }
}
void units_reset(void) { memset(nap, 0, sizeof nap); memset(units, 0, sizeof units); unit_hi = 0; fly_n = 0; boom_n = 0; memset(spots, 0, sizeof spots); memset(cen_a, 0, sizeof cen_a); memset(cen_h, 0, sizeof cen_h); cen_b = 1; cen_i = 0; sect = cen_a[0]; s_head = cen_h[0]; s_next = cen_n[0]; flyers = cen_f[0]; sweep = 0; }

/* ---------- приказы ---------- */
void order(Unit *u, u8 o, u16 c, u8 tg) {
    const UType *t = UTYPE(u); u8 keep = 0;
    if (!ALIVE(u) || u->act == ACT_INSIDE) return;
    nap[unit_id(u)] = 0;
    if (t->fl & UF_HARV) { if (o == O_ATTACK || o == O_AMOVE) o = (m_pass[c] & PB_ICHOR) ? O_HARVEST : O_MOVE; if (o == O_MOVE && (m_pass[c] & PB_ICHOR)) o = O_HARVEST; }
    if ((t->fl & UF_NOATK) && (o == O_ATTACK || o == O_AMOVE)) o = O_MOVE;
    if (o == O_AMOVE && !(t->fl & UF_NOATK)) { u8 k = u->target ? u->target : u->atgt; u16 q = k ? target_cell(k, u->cell) : 0xFFFF; keep = q != 0xFFFF && FOES(u->side, k < TB ? units[k].side : blds[k - TB].side) && dist_cells(u->cell, q) <= range_of(u, t) ? k : 0; }      /* уже бьёт — пусть бьёт дальше: частые приказы не должны стоить ударов */
    u->order = o; u->target = 0; u->atgt = keep; u->stuck = 0; u->pwait = 0; u->pn = u->pi = 0;
    switch (o) {
    case O_ATTACK: case O_FOLLOW: u->target = tg; u->goal = u->cell; break;
    case O_MOVE: case O_AMOVE: u->goal = u->home = c; if (!(t->fl & UF_FLY) && (m_pass[c] & pass_mask(t))) { c = free_near(c, pass_mask(t), 8); u->goal = u->home = c == 0xFFFF ? u->cell : c; } break;
    case O_PATROL: u->home = u->cell; u->goal = c; break;
    case O_HARVEST: u->home = c; u->goal = u->cell; break;
    case O_RETURN: u->home = u->cell; u->goal = u->cell; break;
    default: u->home = u->goal = u->act == ACT_STEP ? u->next : u->cell; break;
    }
}
/* цель одна на всех — волна поиска одна; а стоять каждому на своём месте строя. form: старший байт — радиус строя,
   младший — сколько мест уже роздано. Кто уже стоит внутри строя, остаётся где стоял: повторный приказ никого не тасует */
void order_slot(Unit *u, u8 o, u16 c, u16 *form) {
    const s16 *p = RING; u8 m = pass_mask(UTYPE(u)), k; u16 q, own = u->act == ACT_STEP ? u->next : u->cell;
    order(u, o, c, 0);
    if ((u->order != O_MOVE && u->order != O_AMOVE) || UTYPE(u)->fl & UF_FLY || !ALIVE(u) || u->act == ACT_INSIDE) return;
    if (dist_cells(own, u->goal) <= *form >> 8) { u->home = own; return; }
    for (k = (u8)*form; k < ring_cnt[6]; k++) {
        const Unit *v; q = (u16)(u->goal + p[k]); if (q >= MCELLS || (m_pass[q] & m)) continue;
        if (m_unit[q]) { v = &units[m_unit[q]]; if (v != u && !FOES(u->side, v->side) && v->act != ACT_STEP && (v->order == O_NONE || v->order == O_HOLD || v->home == q)) continue; }      /* место занято своим */
        u->home = q; k++; break;
    }
    *form = (u16)((*form & 0xFF00) | k);
}
void order_group(u8 sd, u8 o, u16 c, u8 tg) {
    u16 i, k = 0, n = 0, sl[2], ctr[4]; u8 have = 0, ci;           /* строй на суше и строй на воде; центр ищем раз на каждый вид ног */
    for (i = 1; i <= unit_hi; i++) n += units[i].sel;
    for (ci = 0; ci < 6 && ring_cnt[ci] < n; ci++) {}
    sl[0] = sl[1] = (u16)(ci << 8);
    for (i = 1; i <= unit_hi; i++) {
        Unit *u = &units[i]; const UType *t; u8 m;
        if (!u->sel || u->side != sd || !ALIVE(u)) continue;
        t = UTYPE(u); m = pass_mask(t);
        if (o != O_MOVE && o != O_AMOVE) { order(u, o, c, tg); continue; }
        if (t->fl & UF_FLY) { static const s8 fx[8] = {0, 1, -1, 0, 0, 1, -1, 1}, fy[8] = {0, 0, 0, 1, -1, 1, -1, -1}; order(u, o, (u16)(c + fx[k & 7] + fy[k & 7] * MW) & 4095, 0); k++; continue; }
        ci = m == PB_ELF ? 1 : m == PB_SHIP ? 2 : m == PB_HOVER ? 3 : 0;
        if (!(have >> ci & 1)) { have |= (u8)(1 << ci); ctr[ci] = (m_pass[c] & m) ? free_near(c, m, 8) : c; if (ctr[ci] == 0xFFFF) ctr[ci] = u->cell; }
        order_slot(u, o, ctr[ci], &sl[ci == 2]);
    }
}
