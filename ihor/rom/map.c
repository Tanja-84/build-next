/* map.c — карта: рельеф, проходимость, туман войны, прокрутка слоёв, мини-карта. */
#include "battle.h"

u8 map_w, map_h, map_biome;
u8 big_buf[MCELLS * 5] __attribute__((aligned(4)));
s16 cam_x, cam_y; u8 shake;
static const u16 *ter_cells;
static u8 rd_lo[MW], rd_hi[MW];          /* грязный отрезок строки слоя A: lo > hi — чисто */
static s16 view_x, view_y; static u8 view_ok, dirty_at;

static const u32 bio_tiles[6] = {TERR_TILES_MEADOW, TERR_TILES_STEPPE, TERR_TILES_SNOW, TERR_TILES_SWAMP, TERR_TILES_FLESH, TERR_TILES_CITY};
static const u16 bio_nt[6] = {TERR_NT_MEADOW, TERR_NT_STEPPE, TERR_NT_SNOW, TERR_NT_SWAMP, TERR_NT_FLESH, TERR_NT_CITY};
static const u32 bio_cells[6] = {TERR_CELLS_MEADOW, TERR_CELLS_STEPPE, TERR_CELLS_SNOW, TERR_CELLS_SWAMP, TERR_CELLS_FLESH, TERR_CELLS_CITY};
static const u32 bio_pal[6] = {TERR_PAL_MEADOW, TERR_PAL_STEPPE, TERR_PAL_SNOW, TERR_PAL_SWAMP, TERR_PAL_FLESH, TERR_PAL_CITY};

void map_pass(u16 c) {
    static const u8 all = PB_FOOT | PB_ELF | PB_SHIP | PB_HOVER;
    u8 p = A8(CELL_PROP)[m_ter[c]], r, b = m_bld[c]; u16 x = CX(c), y = CY(c);
    if (!x || !y || x >= map_w - 1 || y >= map_h - 1) { m_pass[c] = all; return; }
    if (p & 64) r = all;
    else if (p & 32) r = PB_FOOT | PB_SHIP | PB_HOVER;
    else if (p & 2) r = PB_FOOT | PB_ELF;
    else if (p & 1) r = PB_SHIP; else r = PB_FOOT | PB_ELF | PB_SHIP;
    if (p & 4) r |= PB_SOFT;
    if (p & 8) r |= PB_ICHOR;
    if (p & 16) r |= PB_BUILD;
    if (b && !((b & 0xC0) == BC_OVER)) r = (u8)((r & ~PB_BUILD) | all | PB_BLD);
    m_pass[c] = r;
}

void map_load(const u8 *cells, u8 w, u8 h, u8 biome) {
    u16 x, y, i = 0; const u16 *t = (const u16 *)(const void *)m_dist;
    map_w = w; map_h = h; map_biome = biome;
    memset(m_ter, CELL_ROCK_B, MCELLS); memset(m_unit, 0, MCELLS); memset(m_bld, 0, MCELLS); memset(m_fog, 0, MCELLS);
    if (cells) {
        lz_unpack((const u16 *)(const void *)cells, (u16 *)(void *)m_dist);
        for (y = 0; y < h; y++) for (x = 0; x < w; x++, i++) { u16 v = t[i >> 1]; m_ter[CELL(x, y)] = (u8)((i & 1) ? v : v >> 8); }
    }
    for (i = 0; i < MCELLS; i++) map_pass(i);
    path_reset();
    view_ok = 0;
}
void map_gfx_load(u8 biome) {
    u16 *t = (u16 *)(void *)big_buf;
    lz_unpack(A16(bio_tiles[biome]), t);
    dma_now(t, T_TERR * 32, (u16)(bio_nt[biome] * 16));
    ter_cells = A16(bio_cells[biome]);
    pal_set(0, A16(bio_pal[biome]));
}
void ter_set(u16 c, u8 id) {
    s16 x = (s16)CX(c) - view_x, y = (s16)CY(c) - view_y;
    m_ter[c] = id; map_pass(c);
    if (view_ok && x >= 0 && x <= 20 && y >= 0 && y <= 10) {
        const u16 *t = &ter_cells[id * 4]; u16 tx = (u16)(CX(c) * 2) & 63, ty = (u16)(CY(c) * 2) & 31;
        plane_put(VRAM_PLANE_B, tx, ty, t[0]); plane_put(VRAM_PLANE_B, tx + 1, ty, t[1]); plane_put(VRAM_PLANE_B, tx, ty + 1, t[2]); plane_put(VRAM_PLANE_B, tx + 1, ty + 1, t[3]);
    }
}
static int is_rich(u16 c) { return (m_ter[c] >= CELL_ICHOR0 && m_ter[c] <= CELL_ICHOR15) || m_ter[c] == CELL_ICHOR_Q; }
static void ichor_one(u16 c) {
    if (is_rich(c)) { u8 k = (u8)(CELL_ICHOR0 + is_rich(c - MW) + is_rich(c + 1) * 2 + is_rich(c + MW) * 4 + is_rich(c - 1) * 8); if (k == CELL_ICHOR15 && ((c ^ (c >> 5)) & 1)) k = CELL_ICHOR_Q; if (k != m_ter[c]) ter_set(c, k); }
}
void ichor_fix(u16 c) { ichor_one(c); ichor_one(c - MW); ichor_one(c + MW); ichor_one(c - 1); ichor_one(c + 1); }

/* ---------- туман ---------- */
#define SPAN(r) (A8(FOG_SPAN) + (r) * 11)             /* полуширина круга радиуса r по строкам */
u8 rush; static u8 rd_hard;                      /* мир опаздывает; строк, где изменилось не только зрение: их перерисовываем без очереди */
static void eye_dirty(s16 x0, s16 x1, s16 y) {
    if (y < 0 || y >= MW) return;
    if (x0 < 0) x0 = 0;
    if (x1 > MW - 1) x1 = MW - 1;
    if (x0 < rd_lo[y]) rd_lo[y] = (u8)x0;
    if (x1 > rd_hi[y]) rd_hi[y] = (u8)x1;
}
void map_dirty(s16 x0, s16 x1, s16 y) { rd_hard = 11; eye_dirty(x0, x1, y); }
void fog_eye(u16 c, u8 r, s8 d) {
    s16 cx = (s16)CX(c), cy = (s16)CY(c), dy;
    if (r > 10) r = 10;
    for (dy = -(s16)r; dy <= (s16)r; dy++) {
        s16 y = cy + dy, w, x0, x1, lo = 99, hi = -1; u8 *f;
        if (y < 0 || y >= map_h) continue;
        w = SPAN(r)[dy < 0 ? -dy : dy]; x0 = cx - w; x1 = cx + w;
        if (x0 < 0) x0 = 0;
        if (x1 >= map_w) x1 = map_w - 1;
        f = &m_fog[CELL(x0, y)];
        if (d > 0) { for (; x0 <= x1; x0++, f++) { u8 v = *f; *f = (u8)((v | FOG_SEEN) + 1); if (!(v & 0x7F)) { if (lo > x0) lo = x0; hi = x0; } } }
        else for (; x0 <= x1; x0++, f++) { u8 v = (u8)(*f - 1); *f = v; if (!(v & 0x7F)) { if (lo > x0) lo = x0; hi = x0; } }
        if (hi >= 0) { eye_dirty(lo - 1, hi + 1, y - 1); eye_dirty(lo - 1, hi + 1, y); eye_dirty(lo - 1, hi + 1, y + 1); }
    }
}
/* шаг на соседнюю клетку: у круга обзора меняются только края. Таблица: для радиуса и стороны — клетки круга, за которыми круга уже нет */
static NOINLINE void rim_dirty(u16 c) { /* клетка открылась или погасла: перерисовать её и соседей, если она на экране — при прокрутке нарисуется заново */
    s16 x = (s16)CX(c), y = (s16)CY(c); u8 lo = (u8)(x ? x - 1 : 0), hi = (u8)(x < MW - 1 ? x + 1 : x), *l = &rd_lo[y], *h = &rd_hi[y];
    if ((u16)(x - view_x + 1) > 22 || (u16)(y - view_y + 1) > 12) return;
    if (lo < l[0]) l[0] = lo;
    if (hi > h[0]) h[0] = hi;
    if (y) { if (lo < l[-1]) l[-1] = lo; if (hi > h[-1]) h[-1] = hi; }
    if (y < MW - 1) { if (lo < l[1]) l[1] = lo; if (hi > h[1]) h[1] = hi; }
}
static void fog_rim(u16 c, u8 r, u8 d, int on) {
    const u16 *ix = A16(FOG_RIMX) + r * 8 + d, *p = A16(FOG_RIM) + ix[0]; u16 n = (u16)(ix[1] - ix[0]), cx = CX(c), cy = CY(c); u8 *f = &m_fog[c];
    if (cx < r || cy < r || cx + r >= map_w || cy + r >= map_h) { /* у края карты часть круга висит в пустоте */
        while (n--) {
            u16 o = *p++, x = (u16)(((o + 32) & 63) - 32), y = (u16)(cy + ((s16)(o - x) >> 6)), k; u8 v; x += cx;
            if (x >= map_w || y >= map_h) continue;
            k = CELL(x, y);
            if (on) { v = m_fog[k]; m_fog[k] = (u8)((v | FOG_SEEN) + 1); } else m_fog[k] = v = (u8)(m_fog[k] - 1);
            if (!(v & 0x7F)) rim_dirty(k);
        }
    } else if (on) while (n--) { s16 o = (s16)*p++; u8 v = f[o]; f[o] = (u8)((v | FOG_SEEN) + 1); if (!(v & 0x7F)) rim_dirty((u16)(c + o)); }
    else while (n--) { s16 o = (s16)*p++; u8 v = (u8)(f[o] - 1); f[o] = v; if (!(v & 0x7F)) rim_dirty((u16)(c + o)); }
}
void fog_step(u16 from, u16 to, u8 r, u8 d) { if (r > 10) r = 10; fog_rim(to, r, d, 1); fog_rim(from, r, (u8)((d + 4) & 7), 0); }
void fog_shift(u16 from, u16 to, u8 r) {
    static const u8 dt[9] = {7, 0, 1, 6, 8, 2, 5, 4, 3}; s16 dx = (s16)CX(to) - (s16)CX(from), dy = (s16)CY(to) - (s16)CY(from);
    if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) { u8 d = dt[(dy + 1) * 3 + dx + 1]; if (d < 8) fog_step(from, to, r, d); } else { fog_eye(to, r, 1); fog_eye(from, r, -1); }
}
void fog_reveal(u16 c, u8 r) { fog_eye(c, r, 1); fog_eye(c, r, -1); }

/* ---------- сборка слоёв ---------- */
static void build_ground(u16 cx, u16 cy, u16 n, u16 *b0, u16 *b1) {
    const u8 *t = &m_ter[CELL(cx, cy)];
    while (n--) { const u32 *s = (const u32 *)(const void *)&ter_cells[*t++ * 4]; *(u32 *)(void *)b0 = s[0]; *(u32 *)(void *)b1 = s[1]; b0 += 2; b1 += 2; }
}
static u8 wall_shape(u16 c) { return (u8)((m_bld[c - MW] >> 7) | (m_bld[c + 1] >> 7 << 1) | (m_bld[c + MW] >> 7 << 2) | (m_bld[c - 1] >> 7 << 3)); }
static void wall_words(u16 c, u16 row, u16 rows, u16 *t) {
    u8 sd = m_bld[c] & 7, g = (u8)(BG_DOGS_WALL + (side[sd].fac < 6 ? side[sd].fac : 0)); u16 base = bld_tiles(g), at = sd_at[sd];
    if (!base) map_dirty((s16)CX(c), (s16)CX(c), (s16)(CY(c) - (row == 0)));
    const u16 *m = A16(BLD_MAPS) + bgfx[g].map + wall_shape(c) * 6 + row * 2;
    rows *= 2; while (rows--) { u16 w = *m++; *t++ = (w && base) ? (u16)((((w & 0x7FF) - 1 + base) | (w & 0x1800)) | at) : 0; }
}
static void bld_words(u16 cx, u16 cy, u8 id, u16 *t) {
    const Bld *b = &blds[id]; s16 r = (s16)((s16)(cy - b->y) * 2 + b->ov); u16 c = (u16)((cx - b->x) * 2), st = (u16)(b->w * 2), base, hid; const u16 *m;
    if (b->state == BS_FREE) return;
    base = bld_tiles(b->gfx);
    if (!base) { map_dirty((s16)cx, (s16)cx, (s16)cy); return; }                /* тайлы ещё не загружены — дорисуем позже */
    base = (u16)(base - 1 + sd_at[b->side]); hid = (u16)(b->h * 2 + b->ov - b->rows);      /* слово карты: номер плитки с единицы и отражения */
    m = b->map + c; if (r > 0) m += (u16)((u16)r * (u32)st);
    if (r >= 0) { if ((u16)r >= hid) { u16 w = m[0]; if (w) t[0] = (u16)(w + base); w = m[1]; if (w) t[1] = (u16)(w + base); } m += st; }
    if ((u16)++r >= hid) { u16 w = m[0]; if (w) t[2] = (u16)(w + base); w = m[1]; if (w) t[3] = (u16)(w + base); }
}
#define BLACKT ATTR(0, 1, T_SHROUD)
/* завеса четверти: бит 0 — сверху темно, 1 — сбоку, 2 — по диагонали */
static const u8 shr_t[8] = {0, 1, 2, 3, 4, 1, 2, 3};
/* Клетка с постройкой или на кромке тумана — общий случай. same: 1 — вокруг всё на виду, 2 — всё только в памяти. */
static NOINLINE void cell_full(u16 cx, u16 cy, u16 c, u8 same, u16 *a0, u16 *a1) {
    u16 t[4]; u8 b = m_bld[c], le, ce, re, lv, cv, rv; const u8 *f = &m_fog[c];
    t[0] = t[1] = t[2] = t[3] = 0;
    if (b) { if (b & BC_WALL) wall_words(c, 1, 2, t); else bld_words(cx, cy, b & 63, t); }
    if (!(b & BC_WALL) && (m_bld[c + MW] & BC_WALL) && !(b && !(b & BC_OVER))) { u16 w[2]; wall_words(c + MW, 0, 1, w); if (w[0]) t[2] = w[0]; if (w[1]) t[3] = w[1]; }
    if (same) { u16 p = same == 1 ? T_PRI : 0; a0[0] = t[0] | p; a0[1] = t[1] | p; a1[0] = t[2] | p; a1[1] = t[3] | p; return; }
#define COLM(p, e, v) { u8 q = (p)[-MW]; e = q >> 7; v = (q & 0x7F) ? 1 : 0; q = (p)[0]; if (q & 0x80) e |= 2; if (q & 0x7F) v |= 2; q = (p)[MW]; if (q & 0x80) e |= 4; if (q & 0x7F) v |= 4; }
    COLM(f - 1, le, lv) COLM(f, ce, cv) COLM(f + 1, re, rv)
    if ((le & ce & re) != 7) {
#define SHR(q, n_, w_, fl) { u8 k = shr_t[((ce & n_) ? 0 : 1) | ((w_ & 2) ? 0 : 2) | ((w_ & n_) ? 0 : 4)]; if (k) t[q] = t[q] ? BLACKT : ATTR(0, 0, T_SHROUD + k) | (fl); }
        SHR(0, 1, le, 0) SHR(1, 1, re, T_HF) SHR(2, 4, le, T_VF) SHR(3, 4, re, T_HF | T_VF)
    }
#define VIS(q, n_, w_) (((cv & 2) ? ((cv & n_) || (w_ & 2)) : ((cv & n_) && (w_ & 2) && (w_ & n_))) ? (u16)(t[q] | T_PRI) : t[q])
    a0[0] = VIS(0, 1, lv); a0[1] = VIS(1, 1, rv); a1[0] = VIS(2, 4, lv); a1[1] = VIS(3, 4, rv);
}
/* Столбик тумана в три клетки: 1 — все на виду, 2 — все только в памяти, 0 — вперемешку. */
INLINE u8 fog_col(const u8 *p) {
    u8 q = p[-MW];
    if (q == 0x80) return (u8)(p[0] == 0x80 && p[MW] == 0x80 ? 2 : 0);
    return (u8)(q > 0x80 && p[0] > 0x80 && p[MW] > 0x80);
}
static void build_cells(u16 cx, u16 cy, u16 n, u16 *a0, u16 *a1) {
    u16 c = CELL(cx, cy); const u8 *f = &m_fog[c], *b = &m_bld[c]; u8 l = fog_col(f - 1), m = fog_col(f), r;
#define PAIR(v) { *(u32 *)(void *)a0 = (v); *(u32 *)(void *)a1 = (v); }
    while (n--) {
        r = fog_col(++f);
        if (!(f[-1] & 0x80)) PAIR(BLACKT * 0x10001ul)                                                    /* тут ещё не были */
        else if (m && l == m && r == m) { if (b[0] || (b[MW] & BC_WALL)) cell_full(cx, cy, c, m, a0, a1); else PAIR(m == 1 ? T_PRI * 0x10001ul : 0) }      /* голая земля под ровным туманом — почти вся карта */
        else cell_full(cx, cy, c, 0, a0, a1);
        a0 += 2; a1 += 2; b++; c++; cx++; l = m; m = r;
    }
}
static void push_row(u16 plane, u16 tx, u16 ty, const u16 *b, u16 n) {
    u16 a = (u16)(plane + ((ty & 31) << 7)), x = tx & 63, k = (u16)(64 - x);
    if (k > n) k = n;
    dma_push(b, (u16)(a + x * 2), k);
    if (n > k) dma_push(b + k, a, (u16)(n - k));
}
static void push_col(u16 plane, u16 tx, u16 ty, const u16 *b, u16 n) {
    u16 a = (u16)(plane + (tx & 63) * 2), y = ty & 31, k = (u16)(32 - y);
    if (k > n) k = n;
    dma_push_col(b, (u16)(a + (y << 7)), k);
    if (n > k) dma_push_col(b + k, a, (u16)(n - k));
}
static int draw_row(u16 cx, u16 cy, u16 n, int ground) {
    u16 *b = dma_alloc((u16)(n * (ground ? 8 : 4))), w = (u16)(n * 2);
    if (!b) return 0;
    build_cells(cx, cy, n, b, b + w); push_row(VRAM_PLANE_A, (u16)(cx * 2), (u16)(cy * 2), b, w); push_row(VRAM_PLANE_A, (u16)(cx * 2), (u16)(cy * 2 + 1), b + w, w);
    if (ground) { b += w * 2; build_ground(cx, cy, n, b, b + w); push_row(VRAM_PLANE_B, (u16)(cx * 2), (u16)(cy * 2), b, w); push_row(VRAM_PLANE_B, (u16)(cx * 2), (u16)(cy * 2 + 1), b + w, w); }
    return 1;
}
static int draw_col(u16 cx, u16 cy, u16 n) {
    u16 *b = dma_alloc((u16)(n * 8)), i, h = (u16)(n * 2), q[8];
    if (!b) return 0;
    for (i = 0; i < n; i++) {
        build_cells(cx, (u16)(cy + i), 1, q, q + 2); build_ground(cx, (u16)(cy + i), 1, q + 4, q + 6);
        b[i * 2] = q[0]; b[i * 2 + 1] = q[2]; b[h + i * 2] = q[1]; b[h + i * 2 + 1] = q[3];
        b[h * 2 + i * 2] = q[4]; b[h * 2 + i * 2 + 1] = q[6]; b[h * 3 + i * 2] = q[5]; b[h * 3 + i * 2 + 1] = q[7];
    }
    push_col(VRAM_PLANE_A, (u16)(cx * 2), (u16)(cy * 2), b, h); push_col(VRAM_PLANE_A, (u16)(cx * 2 + 1), (u16)(cy * 2), b + h, h);
    push_col(VRAM_PLANE_B, (u16)(cx * 2), (u16)(cy * 2), b + h * 2, h); push_col(VRAM_PLANE_B, (u16)(cx * 2 + 1), (u16)(cy * 2), b + h * 3, h);
    return 1;
}
void cam_clamp(void) {
    s16 mx = (s16)(map_w * 16 - 16 - 320), my = (s16)(map_h * 16 - 16 - FIELD_H);
    if (cam_x > mx) cam_x = mx;
    if (cam_x < 16) cam_x = 16;
    if (cam_y > my) cam_y = my;
    if (cam_y < 16) cam_y = 16;
}
void cam_center(u16 c) { cam_x = (s16)(CX(c) * 16 + 8 - 160); cam_y = (s16)(CY(c) * 16 + 8 - FIELD_H / 2); cam_clamp(); }
void map_redraw(void) { view_ok = 0; }
/* Камера прыгнула: оба слоя собираем в памяти и меняем одним гашением — до него на экране стоит прежнее место, полос не видно.
 * Строки таблицы имён идут целиком, по 64 слова: четыре задания DMA вместо сорока четырёх, иначе в одно гашение не влезть. */
#define VIEW_H 22
_Static_assert(DMA_ARENA >= 64 * VIEW_H * 2, "оба слоя должны поместиться в память DMA");
static void draw_all(void) {
    u16 i, tx = (u16)(view_x * 2) & 63, ty = (u16)(view_y * 2) & 31, k = (u16)(64 - tx) >> 1, r = (u16)(32 - ty), *a = NULL, *b;
    if (k > 21) k = 21;
    if (r > VIEW_H) r = VIEW_H;
    if (dma_room() > 64 * VIEW_H * 2 + 120) a = dma_alloc(64 * VIEW_H * 2);
    if (!a) { frame_end(); a = dma_alloc(64 * VIEW_H * 2); }        /* очередь занята: пусть уйдёт, картинка постоит ещё кадр */
    b = a + 64 * VIEW_H;
    dma_push(a, (u16)(VRAM_PLANE_A + (ty << 7)), (u16)(r * 64)); dma_push(b, (u16)(VRAM_PLANE_B + (ty << 7)), (u16)(r * 64));
    if (r < VIEW_H) { dma_push(a + r * 64, VRAM_PLANE_A, (u16)((VIEW_H - r) * 64)); dma_push(b + r * 64, VRAM_PLANE_B, (u16)((VIEW_H - r) * 64)); }
    for (i = 0; i < VIEW_H / 2; i++, a += 128, b += 128) {
        u16 x = (u16)view_x, y = (u16)(view_y + i);
        build_cells(x, y, k, a + tx, a + 64 + tx); build_ground(x, y, k, b + tx, b + 64 + tx);
        if (k < 21) { build_cells((u16)(x + k), y, (u16)(21 - k), a, a + 64); build_ground((u16)(x + k), y, (u16)(21 - k), b, b + 64); }
    }
}
void map_view(void) {
    s16 cx = cam_x >> 4, cy = cam_y >> 4, i; u16 left = rush && !rd_hard ? 1 : 3;
    if (!view_ok || ABS(cx - view_x) > 2 || ABS(cy - view_y) > 2) {
        view_x = cx; view_y = cy; view_ok = 1; sides_look();
        for (i = 0; i < MW; i++) { rd_lo[i] = 255; rd_hi[i] = 0; }
        draw_all();
    } else {
        while (view_x < cx) { if (!draw_col((u16)(view_x + 21), (u16)view_y, 11)) break; view_x++; }
        while (view_x > cx) { if (!draw_col((u16)(view_x - 1), (u16)view_y, 11)) break; view_x--; }
        while (view_y < cy) { if (!draw_row((u16)view_x, (u16)(view_y + 11), 21, 1)) break; view_y++; }
        while (view_y > cy) { if (!draw_row((u16)view_x, (u16)(view_y - 1), 21, 1)) break; view_y--; }
        for (i = 0; i < 11 && left; i++) { /* грязные строки по кругу */
            u16 y; s16 lo, hi;
            if (++dirty_at >= 11) dirty_at = 0;
            if (rd_hard) rd_hard--;
            y = (u16)(view_y + dirty_at); lo = rd_lo[y]; hi = rd_hi[y];
            if (lo > hi) continue;
            rd_lo[y] = 255; rd_hi[y] = 0;
            if (lo < view_x) lo = view_x;
            if (hi > view_x + 20) hi = view_x + 20;
            if (lo > hi) continue;
            if (!draw_row((u16)lo, y, (u16)(hi - lo + 1), 0)) { map_dirty(lo, hi, (s16)y); break; }
            left--;
        }
    }
    scr_ax = scr_bx = cam_x; scr_ay = scr_by = cam_y;
    if (shake) { s16 d = (s16)((shake >> 2) + 1); if (shake & 1) d = -d; scr_ay = scr_by = (s16)(cam_y + d); shake--; }
}

/* ---------- мини-карта: строка карты за кадр ---------- */
static const u8 mini_col[6][6] = { /* земля, грязь, ихор, вода, лес, скала — цвета палитры 0 панели */
    {8, 6, 10, 11, 9, 14}, {6, 5, 10, 11, 7, 3}, {14, 6, 10, 11, 9, 3}, {8, 5, 10, 9, 6, 14}, {5, 6, 10, 13, 7, 14}, {3, 6, 10, 11, 7, 14}};
static u16 mini_px[1024]; static u8 mini_y, mini_lut[256], mini_bio = 255; /* клетка → краска на мини-карте этого края */                  /* рисунок живёт в памяти: разговор занимает его тайлы, а потом карта возвращается сразу */
void mini_show(void) { /* рисунок и клетки уходят одним гашением: обрывков слов под картой не видно */
    u16 i; while (dma_room() < 1024 + 8 * 36) { spr_begin(); scene_draw(); frame_end(); }
    dma_push(mini_px, T_MINI * 32, 1024); for (i = 0; i < 64; i++) plane_put(VRAM_WINDOW, i & 7, 20 + (i >> 3), ATTR(0, 1, T_MINI + i));
}
_Static_assert(sizeof(Bld) == 36 && sizeof(Unit) == 64 && BC_OVER == 0x40 && BC_WALL == 0x80, "mini_row в bfs.s сам считает адреса домов и бойцов");
void mini_row(const u8 *f, const u8 *lut, const u8 *scol, u16 n, u8 *o); void mini_pack(const u8 *px, u16 *d);     /* bfs.s */
void mini_tick(void) {
    /* карта меньше 64 клеток стоит по центру */
    u16 y = mini_y, x, *d, ox = (u16)(64 - map_w) >> 1, oy = (u16)(64 - map_h) >> 1; u8 px[64] __attribute__((aligned(2))); s16 my = (s16)(y - oy);
    static const u8 scol[NSIDE] = {14, 9, 13, 13, 13, 12, 7, 13};
    if (mini_bio != map_biome) { const u8 *cm = A8(CELL_MINI), *mc = mini_col[map_biome]; mini_bio = map_biome; for (x = 0; x < 256; x++) mini_lut[x] = cm[x] < 6 ? mc[cm[x]] : 0; }
    memset(px, 0, 64);
    if (my > 0 && my < map_h - 1) {
        mini_row(&m_fog[CELL(0, my)], mini_lut, scol, map_w, &px[ox]);
    }
    /* восемь точек в строку тайла */
    d = &mini_px[(y >> 3) * 128 + (y & 7) * 2]; mini_pack(px, d);
    if ((y & 7) == 7) dma_push(&mini_px[(y >> 3) * 128], (u16)((T_MINI + (y >> 3) * 8) * 32), 128);
    mini_y = (u8)((y + 1) & 63);
}
