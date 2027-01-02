/* gfx.c — картинка боя: кеш кадров в VRAM, здания по требованию, эффекты, снаряды, сборка списка спрайтов. */
#include "battle.h"
#include "hero.h"
#include "ui.h"

const UGfx ugfx[UG_COUNT] = {UNIT_GFX_ROWS};
const BGfx bgfx[BG_COUNT] = {BLD_GFX_ROWS};

/* ---------- кеш кадров: ключ = графика*256 + кадр (для 64x64 — кадр*4 + четверть) ---------- */
typedef struct { u16 key, used; } Slot;
static Slot slots[NSLOT];                 /* ячейки трёх размеров: 6, 9 и 16 плиток */
static const u8 s_lo[4] = {0, NS6, NS6 + NS9, NSLOT};
static u16 slot_t[NSLOT]; static u8 khash[256], hand[3]; static u16 now;
void gfx_reset(void) {
    u16 i; for (i = 0; i < NSLOT; i++) { slots[i].key = 0xFFFF; slots[i].used = 0; slot_t[i] = (u16)(i < NS6 ? T_S6 + i * 6 : i < NS6 + NS9 ? T_S9 + (i - NS6) * 9 : T_S16 + (i - NS6 - NS9) * 16); }
    memset(khash, 0, sizeof khash); now = 10; for (i = 0; i < 3; i++) hand[i] = s_lo[i];
}
static u8 miss, crowd, march;                                      /* промахи кеша за кадр; толпа: все одного рода шагают в ногу, иначе видеопамяти не хватает */
static NOINLINE u16 frame_in(u16 key, u8 *hint) { /* не там, где в прошлый раз: ищем по ключу, не нашли — грузим */
    const UFrm *q; u16 s, i, lo, hi, words; u8 h = (u8)(key ^ (key >> 7)), *kh = &khash[h], c;
    s = *kh; if (slots[s].key == key) goto hit;
    s = khash[h ^ 0x80]; if (slots[s].key == key) goto hit;
    q = &FRM[ugfx[key >> 8].fi + (key & 255)]; words = (u16)(q->nt * 16); c = q->nt <= 6 ? 0 : q->nt <= 9 ? 1 : 2;
    miss++; if (dma_room() < words) return 0;
    for (;; c++) { /* тесно в своих — берём ячейку крупнее */
        lo = s_lo[c]; hi = s_lo[c + 1]; s = hand[c];
        for (i = 14; i; i--) { if (++s >= hi) s = lo; if ((u16)(now - slots[s].used) > 1) goto got; }   /* кадры бойцов подтверждаются через раз: моложе двух кадров не трогать */
        if (c == 2) return 0;
    }
got: hand[c] = (u8)s;
    slots[s].key = key; khash[h ^ 0x80] = *kh; *kh = (u8)s;
    dma_push(A16(UNIT_GFX + (u32)q->at * 32), (u16)(slot_t[s] * 32), words);
hit: *hint = (u8)s; slots[s].used = now; return slot_t[s];
}
u16 gfx_frame(u16 g, u16 fr, u8 *hint) {
    u16 key = (u16)((g << 8) | fr), s = *hint;
    if (s < NSLOT && slots[s].key == key) { slots[s].used = now; return slot_t[s]; }
    return frame_in(key, hint);
}

/* ---------- тайлы зданий ---------- */
static u16 bbase[BG_COUNT]; static u8 border_[24]; static u8 border_n;     /* загруженные виды по порядку адресов */
void bld_tiles_reset(void) { memset(bbase, 0, sizeof bbase); border_n = 0; }
static int onscreen(u8 g) {
    u16 i; s16 x0 = (cam_x >> 4) - 2, y0 = (cam_y >> 4) - 2;
    if (g >= BG_DOGS_WALL) return 1;
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; if (b->state != BS_FREE && b->gfx == g && b->x + b->w > x0 && b->x < x0 + 26 && b->y + b->h > y0 && b->y - 2 < y0 + 16) return 1; }
    return 0;
}
u16 bld_tiles(u8 g) {
    u16 n, i, at, pass, k; if (bbase[g]) return bbase[g];
    n = bgfx[g].nt; if (dma_room() < n * 16 + 40) return 0;
    for (pass = 0; pass < 2; pass++) {
        at = T_BLD;
        for (i = 0; i <= border_n; i++) {
            u16 next = i < border_n ? bbase[border_[i]] : T_BLD + T_BLD_N;
            if (next - at >= n && border_n < 24) {
                for (k = border_n; k > i; k--) border_[k] = border_[k - 1];
                border_[i] = g; border_n++; bbase[g] = at;
                dma_push(A16(BLD_TILES + bgfx[g].off), (u16)(at * 32), (u16)(n * 16));
                return at;
            }
            if (i < border_n) at = (u16)(next + bgfx[border_[i]].nt);
        }
        for (i = k = 0; i < border_n; i++) { u8 q = border_[i]; if (onscreen(q)) border_[k++] = q; else bbase[q] = 0; }
        border_n = (u8)k;
    }
    return 0;
}

/* ---------- эффекты ---------- */
Fx fxs[MAXFX]; Shot shots[MAXSHOT];
extern u8 shot_live; static u8 fx_top;                                /* живые эффекты лежат ниже fx_top */
Fx *fx_new(u8 g, s16 px, s16 py, u8 rate, u8 loops) {
    u16 i; Fx *f; u8 age = 0, old = 0;
    for (i = 0, f = fxs; i < fx_top; i++, f++) { if (!f->loops) break; if (f->frame >= age && f->loops < 200) { age = f->frame; old = (u8)i; } }
    if (i == MAXFX) i = old; else if (i == fx_top) fx_top++;
    f = &fxs[i]; f->gfx = g; f->frame = 0; f->timer = rate; f->rate = rate; f->x = px; f->y = py; f->z = 0; f->loops = loops; f->slot = 255; f->pal = 1; f->own = 0; return f;
}
void fx_cell(u8 g, u16 c, u8 rate) { fx_new(g, (s16)(CX(c) * 16 + 8), (s16)(CY(c) * 16 + 8), rate, 1); }
void shot_new(u8 kind, s16 px, s16 py, u8 tg, u16 c, s16 dmg, u8 wpn, u8 sd, u8 from, u8 spl) {
    static const u8 speed[] = {0, 5, 4, 5, 3, 4, 3, 5, 0, 0, 3}; static const u8 snd[] = {0, SFX_BOW, SFX_SWORD, SFX_CANNON, SFX_CANNON, SFX_SPIT, SFX_FIRE, SFX_MAGIC, SFX_GUN, SFX_ZAP, 0};
    u16 i, n; Shot *s; s16 tx = (s16)(CX(c) * 16 + 8), ty = (s16)(CY(c) * 16 + 4), dx, dy; int vis = VISIBLE(CELL(px >> 4, py >> 4)) || VISIBLE(c);
    if (tg && tg < TB) { tx = units[tg].x >> 4; ty = (s16)((units[tg].y >> 4) - 6); }
    if (vis && snd[kind]) sfx_at(snd[kind], px, py);
    for (i = 0; i < MAXSHOT; i++) if (!shots[i].kind) break;
    if (i == MAXSHOT) { if (tg && !spl) hit_target(tg, dmg, from); return; }
    s = &shots[i]; shot_live = 1; dx = tx - px; dy = ty - py; n = (u16)(ABS(dx) > ABS(dy) ? ABS(dx) : ABS(dy));
    if (speed[kind]) { n = udiv(n, speed[kind]); if (n < 2) n = 2; if (n > 90) n = 90; } else n = kind == PJ_ZAP ? 8 : 3;
    s->kind = kind; s->ttl = s->total = (u8)n; s->wpn = wpn; s->x = (s16)(px << 3); s->y = (s16)(py << 3); s->vx = sdiv(dx * 8, (s16)n); s->vy = sdiv(dy * 8, (s16)n);
    s->cell = c; s->dmg = dmg; s->target = tg; s->from = from; s->side = sd; s->splash = spl;
    if (kind == PJ_SHOT && vis) fx_new(UG_FX_PUFF, px, (s16)(py + 2), 3, 1);
    if (kind == PJ_SHOT || kind == PJ_ZAP) { s->x = (s16)(tx << 3); s->y = (s16)(ty << 3); s->vx = (s16)(px - tx); s->vy = (s16)(py - ty); }
}
static void shot_hit(Shot *s) {
    s16 px = s->x >> 3, py = s->y >> 3; int vis = VISIBLE(s->cell); u16 c = s->cell;
    if (s->splash) {
        splash(c, 1, s->dmg, s->wpn, s->side, s->from);
        if (vis) {
            if (A8(CELL_PROP)[m_ter[c]] & 2) { fx_new(UG_FX_SPLASH, px, py, 5, 1); sfx_at(SFX_SPLASH, px, py); }
            else { fx_new(s->wpn == W_SPORE ? UG_FX_SPORE : UG_FX_BOOM, px, py, 4, 1); sfx_at(s->wpn == W_SPORE ? SFX_SPLAT : SFX_BOOM, px, py); if (shake < 6) shake = 6; }
        }
        if ((m_pass[c] & PB_BUILD) && !m_bld[c] && s->wpn == W_SHELL && !(rnd() & 3)) ter_set(c, CELL_DECOR6);     /* воронка */
        return;
    }
    if (s->target) { hit_target(s->target, s->dmg, s->from); if (vis) fx_new(s->kind == PJ_ZAP || s->kind == PJ_BOLT ? UG_FX_SPARK : s->kind == PJ_SPORE ? UG_FX_DUST : UG_FX_BLOOD, px, (s16)(py + 4), 3, 1); }
}
u8 shot_live;
void fx_tick(void) {
    u16 i, ns = 0;
    { Fx *f = fxs; u8 n = fx_top, k = 0, top = 0; for (; n; n--, f++) if (k++, f->loops) { top = k; if (!--f->timer) { f->timer = f->rate; if (++f->frame >= ugfx[f->gfx].nw) { f->frame = 0; if (f->loops < 200) f->loops--; } } } fx_top = top; }
    if (shot_live) for (i = 0; i < MAXSHOT; i++) {
        Shot *s = &shots[i]; if (!s->kind) continue;
        ns++;
        if (s->kind != PJ_SHOT && s->kind != PJ_ZAP) {
            if (s->target && s->target < TB && !(s->ttl & 3) && s->ttl > 2) { const Unit *u = &units[s->target]; if (ALIVE(u)) { s->vx = (s16)(((u->x >> 1) - s->x) / (s16)s->ttl); s->vy = (s16)(((u->y >> 1) - 48 - s->y) / (s16)s->ttl); } }
            s->x += s->vx; s->y += s->vy;
        }
        if (!--s->ttl) { shot_hit(s); s->kind = 0; }
    }
    if (!ns) shot_live = 0;
}

/* ---------- сцена ---------- */
/* Вид бойца готовится раз в 2 кадра (когда он думает), а место на экране — каждый кадр. */
typedef struct { u16 attr, ox, oy, size; u8 dy, bar, big, fr; } Look;       /* attr == 0 — не рисовать; ox, oy — уже с +128 */
static Look look[MAXU + 1] __attribute__((section(".bss.zhi"), aligned(4))); u8 look_dirty;
static void bar(s16 x, s16 y, s16 hp, s16 mx) { u16 k = hp <= 0 ? 0 : (u16)((u16)((u16)hp * 8 + (u16)mx - 1) / (u16)mx); if (k > 8) k = 8; spr_put(x, y, SPR_SIZE(2, 1), ATTR(2, 1, T_FX + FXT_BAR + k * 2)); }
static const u8 rng_dir[8] = {0, 1, 2, 3, 4, 3, 2, 1};

static u16 zz;                                                 /* дрожь молнии — своя: мир не должен зависеть от того, сколько раз его нарисовали */
static void draw_shots(void) {
    u16 i;
    if (!shot_live) return;
    for (i = 0; i < MAXSHOT; i++) {
        const Shot *s = &shots[i]; s16 x, y; u16 t, fl = 0, sz = SPR_SIZE(1, 1); u8 k, d;
        if (!s->kind) continue;
        x = (s16)((s->x >> 3) - cam_x); y = (s16)((s->y >> 3) - cam_y);
        if (!VISIBLE(CELL((s->x >> 7) & 63, (s->y >> 7) & 63))) continue;
        if (s->kind == PJ_ZAP) { /* молния: ломаная из восьмёрок */
            u16 q; const s16 dx = (s16)((s16)(s->vx * 16) / (s16)6), dy = (s16)((s16)(s->vy * 16) / (s16)6); s16 px = 0, py = 0;
            for (q = 0; q < 6; q++, px += dx, py += dy) { s16 jx, jy; zz = (u16)(zz * 5 + 0x3619); jx = (s16)(zz >> 14); zz = (u16)(zz * 5 + 0x3619); jy = (s16)(zz >> 14);
                spr_put((s16)(x - 5 + (px >> 4) + jx), (s16)(y - 5 + (py >> 4) + jy), sz, ATTR(2, 1, T_FX + FXT_ZAP0 + ((q + s->ttl) & 1))); }
            continue; }
        if (s->kind == PJ_SHOT) { spr_put((s16)(x - 4), (s16)(y - 4), sz, ATTR(2, 1, T_FX + FXT_BOLT0 + (s->ttl & 1))); continue; }
        if (s->kind == PJ_ROCK || s->kind == PJ_BOMB || s->kind == PJ_BALL) { /* навесом */
            s16 a = (s16)(s->total - s->ttl), h = (s16)(((u16)(a * s->ttl)) / (s->kind == PJ_BALL ? 12 : 5)); if (h > 60) h = 60;
            if (s->kind != PJ_BALL) spr_put((s16)(x - 12), (s16)(y - 6), SPR_SIZE(3, 2), ATTR(3, 1, T_FX + FXT_SHADOW)); y -= h; }
        k = (u8)((s->ttl >> 2) & 1); d = dir_to(s->vx, s->vy);
        switch (s->kind) {
        case PJ_ARROW: t = d == 0 || d == 4 ? FXT_ARROW_N : (d & 1) ? FXT_ARROW_NE : FXT_ARROW_E; if (d == 4 || d == 3 || d == 5) fl |= T_VF; if (d >= 5) fl |= T_HF; break;
        case PJ_AXE: t = (u16)(FXT_AXE0 + k); if (s->ttl & 8) fl = T_HF | T_VF; break;
        case PJ_SPORE: t = (u16)(FXT_SPORE0 + k); break; case PJ_FIRE: t = (u16)(FXT_FIRE0 + k); break; case PJ_BOLT: t = (u16)(FXT_BOLT0 + k); break;
        case PJ_ROCK: t = FXT_ROCK; if (s->ttl & 4) fl = T_HF; break; default: t = FXT_BALL; }
        spr_put((s16)(x - 4), (s16)(y - 4), sz, (u16)(ATTR(1, 1, T_FX + t) | fl));
    }
}
static void draw_fx(void) {
    Fx *f = fxs; u8 n = fx_top;
    for (; n; n--, f++) {
        s16 x, y; u16 t; const UFrm *q;
        if (!f->loops) continue;
        q = &FRM[ugfx[f->gfx].fi + f->frame]; x = (s16)(f->x - cam_x + q->ox); y = (s16)(f->y - cam_y + q->oy + 1);
        if (!q->nt || x < -32 || x > 320 || y < -32 || y > FIELD_H) continue;
        t = gfx_frame(f->gfx, f->frame, &f->slot); if (t) spr_put(x, y, q->size, ATTR(f->pal, 1, t));
    }
}
static void draw_items(void) {
    static u8 is[MAXITEM]; u16 i, a = (u16)((b_frame >> 3) & 15); u8 x0 = (u8)((cam_x >> 4) - 2), y0 = (u8)((cam_y >> 4) - 2);
    for (i = 0; i < MAXITEM; i++) if (items[i].kind && (u8)(CX(items[i].cell) - x0) < 25 && (u8)(CY(items[i].cell) - y0) < 15 && VISIBLE(items[i].cell)) {
        static const u8 face[8] = {0, UG_FX_FLASK, UG_FX_POT, UG_FX_RELIC, UG_FX_CRATE, UG_FX_SACK, UG_FX_FLAG, UG_FX_POT}; u8 f = face[items[i].kind & 7];
        u8 fr = (u8)(f == UG_FX_CRATE || f == UG_FX_SACK ? a == 0 : (a >> (f != UG_FX_RELIC)) & 3); const UFrm *q = &FRM[ugfx[f].fi + fr]; u16 t;
        s16 x = (s16)(CX(items[i].cell) * 16 + 8 - cam_x + q->ox), y = (s16)(CY(items[i].cell) * 16 + 9 - cam_y + q->oy);
        if (x < -24 || x > 320 || y < -24 || y > FIELD_H) continue;
        t = gfx_frame(f, fr, &is[i]); if (t) spr_put(x, y, q->size, ATTR(2, 1, t));
    }
}
/* тело панели прикрыто: спрайты поля не должны вылезать ниже рамки */
u16 band_y, band_h;                             /* полоса поля, закрытая от спрайтов: под надписью */
static void mask_band(void) { SprEnt *e; u16 y = band_y, left = band_h; while (left && sat_n < 78) { u16 h = left > 32 ? 32 : left, k; for (k = 0; k < 2; k++) { e = &sat[sat_n++]; e->y = (u16)(128 + y); e->size = (u16)(SPR_SIZE(1, h >> 3) | sat_n); e->attr = 0; e->x = k ? 0 : 1; } y += h; left -= h; } }
static void mask_panel(void) { SprEnt *e; u16 n, k; if (band_h) mask_band(); n = sat_n; if (n > 76) return; e = &sat[n]; n |= SPR_SIZE(1, 4); for (k = 4; k; k--, e++) { e->y = k & 1 ? 128 + FIELD_H + 32 : 128 + FIELD_H; e->size = ++n; e->attr = 0; e->x = k > 2; } sat_n += 4; }

u16 sd_at[NSIDE]; static u8 sd_see[NSIDE];                  /* палитра стороны; видим ли её бойцов всегда */
void sides_look(void) { u16 i; const Side *s = side; for (i = 0; i < NSIDE; i++, s++) { sd_at[i] = (u16)(s->pal << 13); sd_see[i] = s->share; } }
static void prep(Unit *u, Look *q, u16 i) {
    const UGfx *g; u16 fr, tl, at, fl; u8 d, dm, act = u->act, h, ph, sz; s16 oy = 0;
    /* фаза: сторона и кадр. Не сменилась — вид прежний, осталось продлить место в кеше */
    switch (act) {
    case ACT_STEP: ph = puppets ? (u8)(8 | (((u8)(pup_t + (u->type & 3)) >> 2) & 7)) : crowd ? (u8)(8 | ((march + u->type) & 7)) : (u8)(8 | (((u->tick >> 2) + i) & 7)); break;
    case ACT_STAND: ph = (u8)((u->frame & 0x80) ? 3 + (u->frame & 1) : u->frame & 0x40 ? 7 : 0); break;
    case ACT_SWING: ph = u->timer >= 6 ? 2 : 1; break;
    case ACT_CORPSE: ph = u->timer > 90 ? 6 + ((u->timer >> 1) & 1) : 5; break;
    case ACT_DYING: ph = (u8)(8 + (u->frame & 7)); break;
    default: q->attr = 0; return; }
    ph |= (u8)(u->dir << 4);
    if (ph == q->fr && q->attr && !(q->big & 3) && !u->flash && (((now >> 1) + i) & 7) && !look_dirty && u->slot < NSLOT) { Slot *s = &slots[u->slot]; if (s->key == u->key) { s->used = now; return; } }
    q->attr = 0; q->big = 0;
    if (!u->vis && !(u->vis = VISIBLE(u->cell) != 0)) return;
    if (!sd_see[u->side] && !VISIBLE(u->cell)) { u->vis = 0; return; }
    if (u->type == UG_N_MAGGOT && !u->frame) return;                       /* под землёй */
    g = &ugfx[u->type]; fl = UTYPE(u)->fl; d = u->dir; dm = g->dirs == 1 ? 0 : rng_dir[d & 7]; sz = g->sz;
    if (act >= ACT_DYING) { fr = (u16)(g->dirs * (g->nw + g->na) + u->frame); if (act == ACT_CORPSE && u->timer > 90 && (u->timer & 2)) return; d = d > 4; }
    else if (act == ACT_STAND && (u->frame & 0xC0) == 0x40) { fr = (u16)(g->dirs * (g->nw + g->na) + g->nd - 1); d = d > 4; }        /* герой лежит */
    else {
        if (u->type == UG_N_MAGGOT) fr = (u16)(u->frame - 1);
        else if (act == ACT_SWING && g->na) fr = (u16)(g->nw + (u->timer >= 6 && g->na > 1));
        else if ((u->frame & 0x80) && g->na) fr = (u16)(g->nw + ((u->frame & 1) && g->na > 1));
        else if (act == ACT_STEP) { u8 k = (u8)(ph & 7); while (k >= g->nw) k -= g->nw; fr = k; }
        else if (fl & UF_FLY) { u8 k = (u8)((u->tick >> 2) & 7); while (k >= g->nw) k -= g->nw; fr = k; }
        else fr = 0;
        if (dm) { u8 k = (u8)(g->nw + g->na); while (dm--) fr += k; }
        d = d > 4 && g->dirs > 1;
    }
    if ((u->buff & BF_HIDE) && !(u->frame & 0x40)) { if (u->side != SD_ME || (u->tick & 1)) return; }
    at = d ? sd_at[u->side] | T_HF : sd_at[u->side];
    if (u->flash > 2) at = (u16)((at & ~0x6000) | (1 << 13));               /* вспышка от удара */
    /* за крышей здания — низкий приоритет: дом его заслонит */
    if ((m_bld[u->cell] & (BC_OVER | BC_WALL)) != BC_OVER || (fl & UF_FLY)) at |= T_PRI;
    q->dy = 32; q->fr = ph; if (act == ACT_CORPSE) q->big = 4;             /* труп лежит под ногами: рисуется последним и первым уступает строку живым */
    if (fl & UF_FLY) { oy = (s16)(-18 - (((u->tick >> 3) + i) & 1)); q->dy = 56; q->big = 2; }
    if (act < ACT_DYING && (u->sel || (u->hero && u->side == SD_ME) || (u->flash && u->side != SD_ME))) q->bar = sz == 4 ? 27 : sz == 8 ? 44 : 22; else q->bar = 0;
    if (sz == 8) { q->attr = at; q->big = 1; q->fr = (u8)fr; q->size = d; q->oy = (u16)oy; return; }
    h = u->slot; tl = gfx_frame(u->type, fr, &h);
    if (tl) { u->slot = h; u->key = (u16)((u->type << 8) | fr); }
    else { /* нет места в этом кадре: прежний вид */ if (u->slot == 255 || slots[u->slot].key != u->key) return; tl = slot_t[u->slot]; slots[u->slot].used = now; q->fr = 0x7F; fr = u->key & 255; }
    q->attr = at | tl;
    { const UFrm *f = &FRM[g->fi + fr]; q->size = f->size; q->ox = (u16)(128 + (d ? f->oxf : f->ox)); q->oy = (u16)(128 + f->oy + oy); }
}
u8 b_head[56]; u16 spec_list[9], bar_list[17];              /* для bfs.s: корзины (голова, потом хвост), «особые» бойцы и бойцы с полоской */
#define b_tail (b_head + 28)
/* Кто рядом с экраном. Всех бойцов обходим раз в десять картин — или когда камера ушла, или кто-то появился, — а картина берёт только этих.
 * Сперва чётные номера, потом нечётные: вид готовится через картину, и черёд не сбивается от пересборки. Адреса — младшими словами: units и look лежат выше FF8000 */
typedef struct { u16 u, q; } Near;
static Near near_[MAXU + 1]; static u16 near_even, near_n; static s16 near_x, near_y; u8 near_due;
#define HI(T, w) ((T *)(s32)(s16)(w))
Near *near_scan(Unit *u, Look *q, u16 n, Near *e, s16 x0, s16 y0);                 /* bfs.s: через одного; прямоугольник — экран и по 60 точек запаса сверх отсева в scene_draw */
static NOINLINE void near_build(void) {
    s16 x0 = (s16)((cam_x - 100) << 4), y0 = (s16)((cam_y - 92) << 4); u16 n = unit_hi; Near *e = near_scan(&units[2], &look[2], n >> 1, near_, x0, y0);
    near_even = (u16)(e - near_); near_n = (u16)(near_scan(&units[1], &look[1], (u16)(n + 1) >> 1, e, x0, y0) - near_);
    near_x = cam_x; near_y = cam_y; near_due = 10; sides_look();
}
void chain_units(const Near *e, u16 n);
INLINE void chain(s16 x, s16 y, u16 size, u16 attr, u8 b) { /* спрайт в корзину по высоте: порядок задают ссылки SAT */
    u16 n = sat_n; SprEnt *e; if (n >= 78) return; e = &sat[n]; e->y = (u16)(y + 128); e->attr = attr; e->x = (u16)(x + 128);
    if (b_head[b] == 255) b_tail[b] = (u8)n;
    e->size = (u16)(size | b_head[b]); b_head[b] = (u8)n; sat_n = n + 1;
}
static void order_chain(u16 n0) { /* сшить корзины от ближних к дальним; хвост — на следующий по счёту спрайт */
    const s8 *p = (const s8 *)b_head + 28; u16 k; SprEnt *prev = n0 ? &sat[n0 - 1] : NULL;
    if (sat_n == n0) return;
    for (k = 28; k; k--) { s8 h = *--p; if (h < 0) continue; if (prev) ((u8 *)&prev->size)[1] = (u8)h; prev = &sat[b_tail[k - 1]]; }
    prev->size = (u16)((prev->size & 0xFF00) | sat_n);
    { SprEnt *e = &sat[sat_n++]; e->y = 0; e->size = sat_n; e->attr = 0; e->x = 0; }        /* замыкающий: за экраном */
}
static NOINLINE void draw_bars(void) { /* полоски и звания — поверх бойцов; список собран прошлой картиной */
    u16 n = 0, id; const u16 *p; const Unit *u; const Look *q;
    for (p = bar_list; *p; p++) { id = (u16)((u16)(*p - (u16)(u32)units) >> 6); u = &units[id]; q = &look[id]; if (!q->attr || !q->bar) continue;
        s16 x = (s16)((u->x >> 4) - cam_x - 8), y = (s16)((u->y >> 4) - cam_y - q->bar - (q->dy > 32 ? 18 : 0));
        if (n < 14 && x > -16 && x < 320 && y > -8 && y < FIELD_H) { bar(x, y, u->hp, u->maxhp); n++; if (u->sel && u->rank && sat_n < 76) spr_put((s16)(x + 16), y, SPR_SIZE(1, 1), ATTR(2, 1, T_FX + FXT_RANK1 + u->rank - 1)); }
    }
}
static NOINLINE void draw_special(u16 id) { /* 64x64 из четырёх спрайтов; летун с тенью */
    Unit *u = &units[id]; const Look *q = &look[id]; s16 x = (s16)((u->x >> 4) - cam_x), y = (s16)((u->y >> 4) - cam_y), b = (s16)((y + q->dy) >> 3); if (b > 27) b = 27; if (b < 0) b = 0;
    if (q->big == 1) {
        u8 k, hs, ok = 1; u16 tt[4]; const UFrm *f = &FRM[ugfx[u->type].fi + q->fr * 4];
        for (k = 0; k < 4; k++) { hs = 255; tt[k] = 0; if (f[k].nt) { tt[k] = gfx_frame(u->type, (u16)(q->fr * 4 + k), &hs); if (!tt[k]) ok = 0; } }
        if (ok) for (k = 0; k < 4; k++, f++) if (tt[k]) chain((s16)(x - 32 + (((k & 1) != 0) != (q->size != 0) ? 32 : 0) + (q->size ? f->oxf : f->ox)), (s16)(y - 46 + (s16)q->oy + (k >> 1) * 32 + f->oy), f->size, q->attr | tt[k], (u8)b);
    } else chain((s16)(x + q->ox - 128), (s16)(y + q->oy - 128), q->size, q->attr, (u8)b);
    if (q->dy > 32 && sat_n < 72) chain((s16)(x - 12), (s16)(y - 4), SPR_SIZE(3, 2), ATTR(3, 1, T_FX + FXT_SHADOW), 0);
}
void scene_draw(void) {
    u16 i, n0;
    now++; if (miss > 6) crowd = 90; else if (crowd) crowd--; miss = 0; march = (u8)(b_frame >> 3);
    mask_panel(); field_sprites();
    if (!near_due || (u16)(cam_x - near_x + 24) > 48 || (u16)(cam_y - near_y + 24) > 48) near_build(); else near_due--;
    { const s16 x0 = (s16)((cam_x - 40) << 4), y0 = (s16)((cam_y - 32) << 4); const Near *e = near_; u16 n = near_even;
      if (now & 1) { e += n; n = near_n - n; }
      for (; n; n--, e++) {
          Unit *u = HI(Unit, e->u); Look *q = HI(Look, e->q);
          if ((u16)(u->x - x0) < 401 * 16 && (u16)(u->y - y0) < 243 * 16 && u->act != ACT_FREE) prep(u, q, (u16)(e->u >> 6));
          else q->attr = 0; } }
    if (look_dirty) look_dirty--;
    memset(b_head, 255, 28);
    if (bar_list[0]) draw_bars();
    draw_shots(); draw_fx();
    n0 = sat_n;
    chain_units(near_, near_n);
    for (i = 0; i < 8 && spec_list[i]; i++) draw_special((u16)((u16)(spec_list[i] - (u16)(u32)units) >> 6));
    order_chain(n0);
    draw_items();
}
void look_reset(void) { memset(look, 0, sizeof look); bar_list[0] = 0; fx_top = 0; look_dirty = 2; near_due = 0; near_n = near_even = 0; }
