/* pic.c — картины. Тайлы едут в VRAM по кадрам, чтобы не рвать музыку и нижнюю панель. */
#include "pic.h"
#include "ui.h"
#include "script.h"
#define X(n) SCN_##n,
static const u32 sc_off[SC_COUNT] = {SCENE_LIST};
#undef X
void (*idle_draw)(void) = scene_draw; u8 cine_on; s16 pic_dy; u16 pic_top = 160; static u16 pfx, pt; static u8 fire_ix[24], fire_n; static u16 lines_n; u16 base_pal[64]; static u8 cur_sc, cur_row;

static void send(const u16 *src, u16 vram, u16 n) { while (n) { u16 k = dma_room(); if (k > n) k = n; if (k > 2600) k = 2600; if (k < 16) { spr_begin(); frame_end(); continue; } dma_push(src, vram, k); src += k; vram += (u16)(k * 2); n -= k; spr_begin(); frame_end(); } }
/* накладка: люди и стены, что ближе живого огня. Клетки слоя A со старшим приоритетом, пламя проходит под ними */
static u16 *over_list(void) { const u16 *o = A16(SCN_OVER); return o[cur_sc] ? (u16 *)(u32)(o + o[cur_sc]) : NULL; }
static void over_off(void) { const u16 *o = over_list(); u16 n; if (o) for (n = *o++; n--; o += 2) { u16 r = (u16)((o[0] >> 8) - cur_row); if (r < 28) plane_put(VRAM_PLANE_A, o[0] & 255, r, 0); } }
u16 pic_load(u8 sc, u8 row0, u8 rows, u16 plane, u8 x, u8 y, u16 base, u16 attr) {
    const u16 *h = A16(sc_off[sc]); u16 w = h[0], hh = h[1], np = h[2], nt = h[3], nc = h[4], ex = h[5], nb = nt - ex, i, j, used = 0, *mp = (u16 *)(void *)big_buf, *re = (u16 *)(void *)m_dist; const u32 *of = (const u32 *)(const void *)(h + 6); const u16 *pl = h + 6 + (nc + 1) * 2;
    cur_sc = sc; cur_row = row0; for (i = 0; i < np; i++) pal_set(i + ((attr >> 13) & 3), pl + i * 16);
    if (row0 + rows > hh) rows = (u8)(hh - row0);
    lz_unpack((const u16 *)(const void *)((const u8 *)h + of[0]), mp); for (i = 0; i < nt; i++) re[i] = 0xFFFF;
    if (rows == hh) { for (i = 0; i < nt; i++) re[i] = i; used = nt; }
    mp += row0 * w;
    for (j = 0; j < rows; j++) { u16 *b = dma_alloc(w); if (!b) { spr_begin(); frame_end(); b = dma_alloc(w); } for (i = 0; i < w; i++) { u16 t = *mp++, k = t & 0x7FF; if (re[k] == 0xFFFF) re[k] = used++; b[i] = (u16)(((t & 0xF800) | (re[k] + base)) + (attr & 0x6000)) | (attr & 0x8000); } dma_push(b, (u16)(plane + (y + j) * 128 + x * 2), w); }
    if (plane == VRAM_PLANE_B && (mp = over_list()) != NULL) for (i = *mp++; i--; mp += 2) { u16 r = (u16)((mp[0] >> 8) - row0), t = mp[1], k = t & 0x7FF; if (r >= rows) continue; if (re[k] == 0xFFFF) re[k] = used++; plane_put(VRAM_PLANE_A, mp[0] & 255, y + r, (u16)((t & 0xF800) | (re[k] + base))); }
    spr_begin(); frame_end();
    for (j = 0; j < nc; j++) {
        u16 a = j * 640, n = nb - a; if (ex && j == nc - 1) { a = nb; n = ex; } else if (n > 640) n = 640;      /* у картин-родни последний кусок — свой, остальные взяты у первой картины семьи */
        lz_unpack((const u16 *)(const void *)((const u8 *)h + of[1 + j]), (u16 *)(void *)big_buf);
        if (rows == hh) send((u16 *)(void *)big_buf, (u16)((base + a) * 32), (u16)(n * 16));
        else { u16 *q = (u16 *)(void *)big_buf, *r = re + a; for (i = 0; i < n; ) { u16 k = 1; if (r[i] == 0xFFFF) { i++; continue; } while (i + k < n && k < 64 && r[i + k] == r[i] + k) k++; while (dma_room() < k * 16) { spr_begin(); frame_end(); } dma_push(q + i * 16, (u16)((base + r[i]) * 32), (u16)(k * 16)); i += k; } spr_begin(); frame_end(); }     /* соседние плитки — одним заданием */
    }
    return used;
}
/* ---------- частицы и палитра ---------- */
#define NP 34
static struct { s16 x, y; s8 vx, vy; u8 t, k; } pa[NP]; static u16 pattr[4]; static u8 seen; static s16 rayx;
#define T_PART 100
/* живое пламя (tools/gen_flame.py): краски 12..15 строки 3 отданы огню в палитрах этих картин, кадр едет прямо из картриджа.
 * Виды: 1 костёр, 2 под котлом, 3 факел, 4 и 5 — костёр наоборот и без искр; с шестого — второй набор, пожары вдали */
#define T_FLAME 1502
#define NSPARK 8
static const u8 fl_kind[14][4] = {{0}, {4, 6, 0, 1}, {3, 2, 24, 0}, {1, 2, 30, 0}, {4, 6, 0, 2}, {4, 6, 0, 0}, {3, 4, 0, 1}, {3, 4, 12, 1}, {2, 3, 24, 0}, {2, 3, 24, 2}, {3, 4, 0, 3}, {3, 4, 12, 3}, {1, 2, 30, 0}, {1, 2, 30, 2}};      /* ширина и высота в тайлах, первый тайл, 1 — летят искры, 2 — отражено */
static const u16 *fl_spot(void) { return A16(SCN_SPOT) + (u16)cur_sc * 16; }
static const u16 *fl_gfx(void) { return *fl_spot() >> 9 > 5 ? A16(FLAME_FAR) : A16(FLAME_GFX); }
static void spark(u16 i, s16 x, s16 y) { u16 r = rnd(); pa[i].t = (u8)(26 + (r & 63)); pa[i].k = (u8)((r >> 6) & 3); pa[i].x = (s16)((x - 8 + rnd_n(17)) * 16); pa[i].y = (s16)((y - 14 - rnd_n(18)) * 16); pa[i].vx = (s8)(rnd_n(9) - 3); pa[i].vy = (s8)(-14 - rnd_n(16)); }
static void flames(void) {
    const u16 *s = fl_spot(); u16 i, n = 0, far = *s >> 9 > 5; s16 sx = 0, sy = 0;
    if (!(pt & 3) && dma_room() > 512) dma_push(fl_gfx() + (u16)((pt >> 2) & (FLAME_N - 1)) * 512, T_FLAME * 32, 512);
    for (i = 0; i < 8 && s[0]; i++, s += 2) {
        const u8 *k = fl_kind[s[0] >> 9]; s16 x = (s16)(s[0] & 511), y = (s16)(s[1] - (u16)cur_row * 8); u16 a = (u16)(ATTR(3, 0, T_FLAME) + k[2]) | (k[3] & 2 ? T_HF : 0);
        if (y < 8 || y - k[1] * 8 > (s16)pic_top) continue;      /* что ниже картины — прячется под лист или панель */
        if ((k[3] & 1) && (!sx || n == ((pt >> 5) & 3))) { sx = x; sy = y; } n += k[3] & 1; x -= k[0] * 4; y -= k[1] * 8;
        if (k[1] == 6) { spr_put(x, y, SPR_SIZE(4, 4), a); spr_put(x, y + 32, SPR_SIZE(4, 2), a + 16); } else spr_put(x, y, SPR_SIZE(k[0], k[1]), a);
    }
    if (sx) for (i = NP - NSPARK; i < NP; i++) {
        if (!pa[i].t) { if (!(rnd() & (far ? 63 : 15))) spark(i, sx, sy); continue; } pa[i].t--; pa[i].x += pa[i].vx + ((pa[i].t + pa[i].k * 9) & 16 ? 7 : -5); pa[i].y += pa[i].vy; if (pa[i].y < 0) { pa[i].t = 0; continue; }
        if (pa[i].t < 14 && (pa[i].t & 2)) continue; spr_put(pa[i].x >> 4, pa[i].y >> 4, SPR_SIZE(1, 1), ATTR(3, 0, T_FLAME + 32 + (far || pa[i].t < 20 || !pa[i].k)));
    }
}
u16 pic_near(u8 r, u8 g, u8 b) { u16 i, bi = 1, bd = 9999; for (i = 1; i < lines_n * 16; i++) { u16 c = base_pal[i], d; s16 q; if (!(i & 15)) continue; q = (s16)(((c >> 1) & 7) - r); d = (u16)(q * q * 3); q = (s16)(((c >> 5) & 7) - g); d += (u16)(q * q * 4); q = (s16)(((c >> 9) & 7) - b); d += (u16)(q * q * 2); if (d < bd) { bd = d; bi = i; } } return bi; }
static void part_tile(u16 t, const u8 *bits, u16 ix) { u16 *b = dma_alloc(16), y, x; if (!b) return; for (y = 0; y < 8; y++) { u32 v = 0; for (x = 0; x < 8; x++) v = (v << 4) | (bits[y] & (0x80 >> x) ? (ix & 15) : 0); b[y * 2] = (u16)(v >> 16); b[y * 2 + 1] = (u16)v; } dma_push(b, (u16)(t * 32), 16); }
static void spawn(u16 i, int first) {
    u16 r = rnd(); pa[i].t = (u8)(r >> 8); pa[i].k = (u8)(r & 1); pa[i].x = (s16)(rnd_n(340) - 10) * 16; pa[i].y = first ? (s16)(rnd_n(pic_top) * 16) : -64;
    if (pfx & PF_EMBER) { pa[i].y = first ? pa[i].y : (s16)((pic_top - 2) * 16); pa[i].vx = (s8)(rnd_n(9) - 2); pa[i].vy = (s8)(-5 - rnd_n(12)); }
    else if (pfx & PF_RAIN) { pa[i].vx = -34; pa[i].vy = 100; pa[i].x += 40 * 16; } else if (pfx & PF_SNOW) { pa[i].vx = (s8)(-7 + rnd_n(6)); pa[i].vy = (s8)(7 + rnd_n(12)); } else { pa[i].vx = (s8)(-4 + rnd_n(6)); pa[i].vy = (s8)(6 + rnd_n(8)); }
}
/* туман: два клочковатых пояса на свободном слое A, каждый ползёт своим ходом (построчная прокрутка) */
#define T_MIST 1374                                           /* 128: полоса 256x32 */
static u8 mist_y[2]; static void mist_put(u16 on) { u16 q, x, y; for (q = 0; q < 2; q++) for (y = 0; y < 4; y++) for (x = 0; x < 64; x++) plane_put(VRAM_PLANE_A, x, (u16)(mist_y[q] + y), on ? (u16)(on + y * 32 + (q ? 31 - (x & 31) : x & 31)) | (q ? T_HF : 0) : 0); }
static void mist_load(void) {
    const u8 *s = (const u8 *)A16(MIST); u16 c, x, y, k; c = cur_sc == SC_CORPSE ? pic_near(6, 5, 6) : cur_sc == SC_FOREST ? pic_near(3, 5, 4) : pic_near(5, 6, 5); mist_y[0] = pic_top < 160 ? 7 : cur_sc == SC_SWAMP ? 9 : 12; mist_y[1] = pic_top < 160 ? 7 : cur_sc == SC_SWAMP ? 15 : 16;
    for (y = 0; y < 4; y++) { u16 *b; while (dma_room() < 512) { spr_begin(); frame_end(); } b = dma_alloc(512); if (!b) return; for (x = 0; x < 32; x++) for (k = 0; k < 8; k++) { u8 m = s[(y * 8 + k) * 32 + x]; u32 v = 0; u16 i; for (i = 0; i < 8; i++) v = (v << 4) | (m & (0x80 >> i) ? (c & 15) : 0); b[x * 16 + k * 2] = (u16)(v >> 16); b[x * 16 + k * 2 + 1] = (u16)v; } dma_push(b, (u16)((T_MIST + y * 32) * 32), 512); spr_begin(); frame_end(); }
    mist_put(ATTR(c >> 4, 0, T_MIST));
}
void pic_fx(u16 fx) {
    static const u8 dot[8] = {0, 0, 0, 0x18, 0x18, 0, 0, 0}, dot1[8] = {0, 0, 0, 0x10, 0, 0, 0, 0}, fl[8] = {0, 0, 0x18, 0x3C, 0x3C, 0x18, 0, 0}, fl1[8] = {0, 0, 0, 0x18, 0x18, 0, 0, 0}, rn[8] = {2, 2, 4, 4, 8, 8, 0x10, 0x10}, pe[8] = {0, 0, 0x0C, 0x1E, 0x3C, 0x18, 0, 0}, pe1[8] = {0, 0, 0, 0x3C, 0x3C, 0, 0, 0}; u16 i, c, c2; const u8 *a = dot, *b = dot1;
    pfx = fx; pt = 0; seen = 0; rayx = -200; copy_words(base_pal, pal_dst, 64); fire_n = 0; lines_n = 4;
    if (fx & PF_GLINT) lines_n = 3;
    if (fx & PF_FIRE) { const u16 *m = A16(SCN_FIRE) + (u16)cur_sc * 4; for (i = 0; i < lines_n * 16 && fire_n < 24; i++) if (m[i >> 4] >> (i & 15) & 1) fire_ix[fire_n++] = (u8)i; }      /* только краски, которыми нарисован сам огонь */
    if (fx & PF_DRIFT) mist_load();
    if (fx & PF_FLAME) { while (dma_room() < 560) { spr_begin(); frame_end(); } dma_push(fl_gfx(), T_FLAME * 32, 512); dma_push(A16(FLAME_GFX) + FLAME_N * 512, (T_FLAME + 32) * 32, 32); for (i = NP - NSPARK; i < NP; i++) pa[i].t = 0; }
    if (fx & (PF_EMBER | PF_SNOW | PF_RAIN | PF_PETAL | PF_CONF)) {
        if (fx & PF_SNOW) { c = pic_near(7, 7, 7); c2 = pic_near(5, 6, 7); a = fl; b = fl1; } else if (fx & PF_RAIN) { c = pic_near(5, 6, 6); c2 = pic_near(4, 5, 5); a = rn; b = rn; } else if (fx & PF_PETAL) { c = pic_near(7, 5, 5); c2 = pic_near(7, 7, 6); a = pe; b = pe1; } else if (fx & PF_CONF) { c = pic_near(7, 1, 1); c2 = pic_near(7, 6, 1); a = pe; b = pe1; } else { c = pic_near(7, 5, 1); c2 = pic_near(7, 3, 0); }
        while (dma_room() < 64) { spr_begin(); frame_end(); } part_tile(T_PART, a, c); part_tile(T_PART + 1, b, c); part_tile(T_PART + 2, a, c2); part_tile(T_PART + 3, b, c2); pattr[0] = pattr[1] = ATTR(c >> 4, 1, T_PART); pattr[2] = pattr[3] = ATTR(c2 >> 4, 1, T_PART); pattr[1]++; pattr[2] += 2; pattr[3] += 3; for (i = 0; i < NP; i++) spawn(i, 1); }
}
static u16 bright(u16 c, s16 n) { s16 r = (s16)(((c >> 1) & 7) + n), g = (s16)(((c >> 5) & 7) + n), b = (s16)(((c >> 9) & 7) + (n > 0 ? n - 1 : n)); r = r < 0 ? 0 : r > 7 ? 7 : r; g = g < 0 ? 0 : g > 7 ? 7 : g; b = b < 0 ? 0 : b > 7 ? 7 : b; return (u16)((r << 1) | (g << 5) | (b << 9)); }
void pic_draw(void) {
    u16 i; pt++; if (pfx & PF_FLAME) flames();
    if (pfx & PF_DRIFT) { s16 a = (s16)-(pt >> 3), b = (s16)(pt / 5); hs_mode = 1; for (i = 0; i < 160; i++) { hs_lines[i * 2] = (u16)(i < (u16)mist_y[1] * 8 ? a : b); hs_lines[i * 2 + 1] = 0; } }
    if (pfx & (PF_EMBER | PF_SNOW | PF_RAIN | PF_PETAL | PF_CONF)) {
        u16 n = pfx & PF_EMBER ? 18 : pfx & (PF_PETAL | PF_CONF) ? 20 : pfx & PF_FLAME ? NP - NSPARK : NP;
        for (i = 0; i < n; i++) {
            s16 x, y; pa[i].t++; pa[i].x += pa[i].vx; pa[i].y += pa[i].vy; if (!(pfx & PF_RAIN)) { u8 q = pa[i].t & 63; pa[i].x += q < 32 ? 5 : -5; }
            x = pa[i].x >> 4; y = pa[i].y >> 4; if (pfx & PF_EMBER ? (y < 0 || (pa[i].t > 250 && !(pt & 3))) : y > (s16)pic_top) { spawn(i, 0); continue; } if (x < -8 || x > 320 || y < 0 || y > (s16)pic_top - 8) continue;
            if ((pfx & PF_EMBER) && (pa[i].t & 7) == 0) continue;
            spr_put(x, y, SPR_SIZE(1, 1), pattr[(pa[i].k << 1) | ((pfx & (PF_PETAL | PF_CONF) ? pa[i].t >> 3 : i >> 2) & 1)]);
        } }
    if ((pfx & PF_GLINT) && ++rayx > 420) rayx = -60;
    if (pal_busy()) { seen = 0; return; }
    if (!seen) { seen = 1; if (pal_dst[1] != base_pal[1] || pal_dst[2] != base_pal[2] || pal_dst[17] != base_pal[17]) return; seen = 2; }
    if (seen != 2) return;
    if ((pfx & PF_FIRE) && !(pt & 3)) { u16 r = rnd() >> 14; for (i = 0; i < fire_n; i++) { u16 c = base_pal[fire_ix[i]], g = (c >> 5) & 7; if (r == 0 && g) g--; else if (r == 3 && g < 7) g++; pal_cur[fire_ix[i]] = (u16)((c & 0xF1F) | (g << 5)); } pal_dirty = 1; }      /* весь огонь дышит разом: соседние тайлы берут краски из разных строк */
    if ((pfx & PF_GLINT) && rayx >= 0 && rayx < 60 && !(rayx & 1)) { /* свет бежит по граням букв: от тёмных красок золота к светлым */
        static const u8 ord[8] = {3, 5, 7, 8, 9, 11, 12, 13}; for (i = 0; i < 8; i++) { s16 d = (s16)(rayx - (s16)i * 5 - 6), n; if (d < 0) d = -d; n = (s16)(3 - (d >> 2)); pal_cur[48 + ord[i]] = n > 0 ? bright(base_pal[48 + ord[i]], n) : base_pal[48 + ord[i]]; } pal_dirty = 1; }
    if (pfx & PF_BEAT) { u16 t = pt % 66; static const s8 lv[16] = {1, 2, 2, 1, 1, 0, 0, 0, 1, 2, 1, 1, 0, 0, 0, 0}; if (t == 0) sfx(SFX_BEAT); if (t < 40 && !(t & 1)) { s16 n = t < 32 ? lv[t >> 1] : 0; for (i = 0; i < 64; i++) pal_cur[i] = base_pal[i] & 0xE ? bright(base_pal[i], n) : base_pal[i]; pal_dirty = 1; } }
    if (pfx & PF_BOLT) { static u16 nx = 90, st; if (st) { st--; if (st == 6 || st == 0) { for (i = 0; i < 64; i++) pal_cur[i] = base_pal[i]; pal_dirty = 1; } else if (st == 4 || st == 9) { for (i = 0; i < 64; i++) pal_cur[i] = bright(base_pal[i], 2); pal_dirty = 1; } } else if (!--nx) { nx = (u16)(150 + rnd_n(300)); st = 10; sfx(SFX_THUNDER); } }
    if (pfx & PF_SWAY) { static const s8 sw[32] = {0, 0, 1, 1, 2, 2, 2, 3, 3, 3, 2, 2, 2, 1, 1, 0, 0, 0, -1, -1, -2, -2, -2, -3, -3, -3, -2, -2, -2, -1, -1, 0}; hs_mode = 1; for (i = 0; i < pic_top; i++) { hs_lines[i * 2] = 0; hs_lines[i * 2 + 1] = (u16)sw[((i >> 2) + (pt >> 2)) & 31]; } scr_by = (s16)(sw[(pt >> 3) & 31]); }
}
/* ---------- режимы ---------- */
int hit(void) { int p = (pad_down & (K_A | K_C | K_START | K_B)) || (mouse_down & (MB_L | MB_R)); pad_down = pad_up = 0; mouse_down = 0; mouse_dx = mouse_dy = 0; return p; }
void pic_frames(u16 n) { while (n--) { spr_begin(); idle_draw(); frame_end(); if (hit()) return; } }
void screen_off(void) {
    pal_black(); pal_fade(16); while (pal_busy()) { spr_begin(); if (idle_draw != scene_draw) idle_draw(); frame_end(); }
    display_off(); split_off(); sh_mode(0); hs_mode = 0; vdp_ctrl(0x9200); spr_begin(); scr_ax = scr_ay = scr_bx = scr_by = 0; pfx = 0; cine_on = 0; txt_blank = 0; pic_top = 160;
    vram_fill(VRAM_PLANE_A, 0, 0x800); vram_fill(VRAM_PLANE_B, 0, 0x800); win_reset(); vram_fill(VRAM_HSCROLL, 0, 448); pad_down = pad_up = 0; mouse_down = 0;
}
void panel_pal(u8 fac);
void cine_open(void) {
    u16 keep[64]; u8 i;
    if (cine_on) return;
    screen_off(); font_load(2); txt_blank = T_UI + UIT_FLAT; dma_now(A16(UI_TILES), T_UI * 32, UI_TILES_SIZE / 2); dma_now(A16(SHROUD_TILES), T_SHROUD * 32, SHROUD_TILES_SIZE / 2); vram_fill(0xBFE0, 0, 16);
    panel_pal(FC_DOGS); copy_words(keep, pal_panel, 64); memset(pal_panel, 0, sizeof pal_panel);
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL)); vdp_ctrl(0x9294); split_on(159); idle_draw = pic_draw; cine_on = 1; port_forget(); frame_end(); display_on();
    for (i = 0; i < 16; i++) { pal_dim(pal_panel, keep, i >> 1); spr_begin(); frame_end(); }
}
void cine_close(void) { if (!cine_on) return; pic_out_all(); screen_off(); }
static void dim(int all) { /* all — вместе с картиной гаснет и низ экрана */
    u16 old = pfx, keep[64], m = 0, i; copy_words(keep, pal_panel, 64); if (all) for (i = 0; i < 64; i++) if (keep[i]) m = 14;
    if (pfx & (PF_BEAT | PF_BOLT)) copy_words(pal_cur, base_pal, 64);
    pfx &= (u16)~(PF_FIRE | PF_BEAT | PF_BOLT); pal_black(); pal_fade(all ? 14 : 10);
    while (pal_busy() || m) { if (m) { m--; pal_dim(pal_panel, keep, m >> 1); } spr_begin(); pic_draw(); frame_end(); }
    pfx = 0; over_off(); if (old & PF_DRIFT) mist_put(0); hs_mode = 0; scr_by = scr_bx = 0;
}
void pic_out(void) { dim(0); }
void pic_out_all(void) { dim(1); }
void pic_show(u8 sc, u16 fx) {
    u16 j, *a; cine_open(); pic_out(); pic_top = 160; pic_load(sc, 0, 20, VRAM_PLANE_B, 0, 0, T_PIC, 0);
    if (fx & PF_SWAY) { const u16 *h = A16(sc_off[sc]); lz_unpack((const u16 *)(const void *)((const u8 *)h + ((const u32 *)(const void *)(h + 6))[0]), (u16 *)(void *)big_buf); a = (u16 *)(void *)big_buf; for (j = 0; j < 20; j++) { plane_put(VRAM_PLANE_B, 63, j, (u16)(a[j * 40] + T_PIC)); plane_put(VRAM_PLANE_B, 40, j, (u16)(a[j * 40 + 39] + T_PIC)); if (!j) { u16 i; for (i = 0; i < 40; i++) plane_put(VRAM_PLANE_B, i, 31, (u16)(a[i] + T_PIC)); } } }
    pic_fx(fx); pal_fade(18); while (pal_busy()) { spr_begin(); pic_draw(); frame_end(); }
}
u16 full_load(u8 sc) { if (cine_on) cine_close(); else screen_off(); idle_draw = pic_draw; pic_top = 224; return pic_load(sc, 0, 28, VRAM_PLANE_B, 0, 0, T_FULL, 0x8000); }
void full_show(u8 sc, u16 fx, u16 frames) {
    full_load(sc); pic_fx(fx); display_on(); pal_fade(frames); while (pal_busy()) { spr_begin(); pic_draw(); frame_end(); }
}
void panel_pal_reset(void) { u16 k = pal_panel[48 + 4]; panel_pal(FC_DOGS); pal_panel[48 + 4] = k; }
