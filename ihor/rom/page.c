/* page.c — страницы и меню. Чернила, киноварь, выцветшее и выделение — четыре палитры одного и того же холста. */
#include "page.h"
#include "ui.h"
#include "script.h"
u8 pg_y, pg_h, ptr_on; u16 pg_free; static u8 pg_split, pg_on; static Seg pseg[1];
static const u16 paper[4][16] = {
    {0x000, 0x024, 0x8CE, 0x6AC, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE},
    {0x000, 0x20A, 0x8CE, 0x6AC, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE},
    {0x000, 0x468, 0x8CE, 0x8CE, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE},
    {0x000, 0xAEE, 0x026, 0x002, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE}};
#define PCELL(x, y) ATTR(0, 1, vwf_tile((u16)((y) * 38 + (x))))
/* ---------- указатель мыши ---------- */
static u16 pa0, pa1;
void ptr_load(void) { /* два облика: в красках картины и в красках листа или панели */
    static const u16 body[16] = {0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80, 0xFFC0, 0xFC00, 0xEE00, 0xC600, 0x8700, 0x0300, 0x0000}, core[16] = {0, 0, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00, 0x7800, 0x6C00, 0x4400, 0x0200, 0x0200, 0, 0};
    u16 k, ln, w = 4, d = 1; const u16 *c = pal_dst;
    if (pal_split) { u16 i, best = 9999; for (ln = 0; ln < 4; ln++) { u16 hi = 0, lo = 99, a = 1, b = 1; for (i = 1; i < 16; i++) { u16 v = c[ln * 16 + i], y = (u16)(((v >> 1) & 7) + ((v >> 5) & 7) + ((v >> 9) & 7)); if (y > hi) { hi = y; a = i; } if (y < lo) { lo = y; b = i; } } if ((u16)(21 - hi + lo) < best) { best = (u16)(21 - hi + lo); w = a; d = b; pa0 = ATTR(ln, 1, T_PTR); } } } else pa0 = ATTR(0, 1, T_PTR);
    for (k = 0; k < 2; k++) {
        u16 *b = dma_alloc(64), x, y, W = k ? (cine_on ? 4 : 15) : pal_split ? w : 15, D = k ? 1 : pal_split ? d : 1; if (!b) { spr_begin(); frame_end(); b = dma_alloc(64); }
        for (x = 0; x < 2; x++) for (y = 0; y < 16; y++) { u32 v = 0; u16 i; for (i = 0; i < 8; i++) { u16 m = (u16)(0x8000 >> (x * 8 + i)); v = (v << 4) | (core[y] & m ? W : body[y] & m ? D : 0); } b[(x * 16 + y) * 2] = (u16)(v >> 16); b[(x * 16 + y) * 2 + 1] = (u16)v; }
        dma_push(b, (u16)((T_PTR + k * 4) * 32), 64);
    }
    pa1 = ATTR(0, 1, T_PTR + 4);
}
int ptr_move(void) { if (!mouse_dx && !mouse_dy) return 0; cur_x += mouse_dx; cur_y += mouse_dy; mouse_dx = mouse_dy = 0; cur_x = cur_x < 0 ? 0 : cur_x > 319 ? 319 : cur_x; cur_y = cur_y < 0 ? 0 : cur_y > 223 ? 223 : cur_y; ptr_on = 1; return 1; }
void ptr_draw(void) { if (ptr_on) spr_put(cur_x, cur_y, SPR_SIZE(2, 2), !pal_split || cur_y >= (s16)(cine_on ? 160 : pg_y * 8) ? pa1 : pa0); }
/* ---------- лист ---------- */
void page_idle(void) { spr_begin(); ptr_draw(); if (idle_draw != scene_draw) idle_draw(); frame_end(); }
static void sheet(void) {
    u16 x, y; const u16 F = ATTR(0, 1, T_FRAME); u8 h = (u8)(28 - pg_y);
    for (y = 0; y < h; y++) {
        u16 *b = dma_alloc(40); if (!b) { spr_begin(); frame_end(); b = dma_alloc(40); }
        for (x = 0; x < 40; x++) b[x] = y == 0 || y == h - 1 ? (u16)((F + (x == 0 || x == 39 ? 1 : 2)) | (x == 39 ? T_HF : 0) | (y ? T_VF : 0)) : x == 0 || x == 39 ? (u16)((F + 3) | (x ? T_HF : 0)) : PCELL(x - 1, y - 1);
        dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + y) * 128), 40);
    }
}
static void canvas(void) { u16 k = (u16)(pg_h * 38); pseg[0].base = pg_free; pseg[0].n = 1300; vwf_init(38, pg_h, pseg, 1, 3, 2, big_buf); while (k) { u16 n = k > 180 ? 180 : k, *b; k -= n; b = dma_alloc(1); if (!b) { spr_begin(); frame_end(); b = dma_alloc(1); } if (dma_room() < n * 16) { spr_begin(); frame_end(); b = dma_alloc(1); } vram_fill((u16)((pg_free + k) * 32), 0x2222, (u16)(n * 16)); } }
void page_open(u8 sc, u8 row0, u8 rows, u16 fx, const char *title) {
    if (cine_on) cine_close(); else screen_off();
    pg_on = 1; pg_y = rows; pg_h = (u8)(26 - rows); pg_split = rows != 0; idle_draw = pic_draw; pic_top = (u16)(rows * 8); pg_free = T_PIC;
    memset(pal_dst, 0, 128); dma_now(A16(META_FRAME), T_FRAME * 32, META_FRAME_SIZE / 2);
    if (rows) { pg_free = (u16)(T_PIC + 40 * rows); pic_load(sc, row0, rows, VRAM_PLANE_B, 0, 0, T_PIC, 0); copy_words(pal_panel, paper[0], 64); }
    else copy_words(pal_dst, paper[0], 64);
    canvas(); sheet();
    if (title) { page_mid(2, title, 0); page_pal(0, 1, PP_RED); page_pal(1, 1, PP_RED); }
    if (rows) split_on((u8)(rows * 8 - 1));
    ptr_load(); pic_fx(rows ? fx : 0); spr_begin(); frame_end();
}
void page_show(void) { u16 k; page_flush(); if (pal_split) { static const u16 z[64]; (void)z; for (k = 0; k < 64; k++) pal_cur[k] = 0; } display_on(); pal_fade(12); while (pal_busy()) page_idle(); pad_down = 0; mouse_down = 0; }
void page_swap(u8 sc, u8 row0, u16 fx) { /* лист пуст в VRAM, а память холста забирает распаковщик — потом начинаем с чистой */
    page_clear(); page_flush(); if (sc != NOPIC) { pic_out(); pic_load(sc, row0, pg_y, VRAM_PLANE_B, 0, 0, T_PIC, 0); vwf_init(38, pg_h, pseg, 1, 3, 2, big_buf); pic_fx(fx); ptr_load(); pal_fade(12); }
}
void page_close(void) { if (!pg_on) return; pg_on = 0; if (pal_split) { s16 m; u16 k; pic_out(); for (m = 6; m >= 0; m -= 2) { for (k = 0; k < 64; k++) { u16 c = pal_panel[k], r = (c >> 1) & 7, g = (c >> 5) & 7, b = (c >> 9) & 7; r = r < (u16)m ? r : (u16)m; g = g < (u16)m ? g : (u16)m; b = b < (u16)m ? b : (u16)m; pal_panel[k] = (u16)((r << 1) | (g << 5) | (b << 9)); } spr_begin(); frame_end(); spr_begin(); frame_end(); } } screen_off(); }
void page_clear(void) { u8 y; vwf_clear(); for (y = 0; y < pg_h; y++) page_pal(y, 1, PP_INK); }
void page_flush(void) { vwf_flush_all(); }
void page_rect(u8 x, u8 row, u8 w, u8 h, u8 pal) { u16 i, j; for (j = 0; j < h; j++) { u16 *b = dma_alloc(w); if (!b) { page_idle(); b = dma_alloc(w); } for (i = 0; i < w; i++) b[i] = (u16)(PCELL(x + i, row + j) | (pal << 13)); dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + 1 + row + j) * 128 + (x + 1) * 2), w); } }
void page_pal(u8 row, u8 n, u8 pal) { page_rect(0, row, 38, n, pal); }
void page_str(u16 x, u16 y, const char *s) { vwf_xy(x, y); vwf_puts(s); }
void page_right(u16 x, u16 y, const char *s) { vwf_xy((u16)(x - vwf_len(s)), y); vwf_puts(s); }
void page_mid(u16 y, const char *s, int big) { u16 w = vwf_len(s); if (big) w *= 2; vwf_xy((u16)(w < 304 ? (304 - w) >> 1 : 0), y); if (big) vwf_big(s); else vwf_puts(s); }
u16 page_para(u16 x, u16 y, const char *s, u8 lines) { /* свой перенос: с отступом слева */
    u16 cx = x;
    while (*s && lines) {
        if (*s == '\n') { s++; y += vwf_pitch; cx = x; lines--; continue; }
        if (*s == ' ') { cx += vwf_w(' '); s++; continue; }
        { const char *e = s; u16 w = 0; while (*e && *e != ' ' && *e != '\n') w += vwf_w((u8)*e++); if (cx + w > 304 - x && cx > x) { y += vwf_pitch; cx = x; if (!--lines) break; } vwf_xy(cx, y); while (s < e) vwf_put((u8)*s++); cx += w; }
    }
    return (u16)(y + vwf_pitch);
}
void page_rule(u8 row) { u16 *b = dma_alloc(38), i; if (!b) { page_idle(); b = dma_alloc(38); } for (i = 0; i < 38; i++) b[i] = ATTR(0, 1, T_FRAME + (i == 18 || i == 19 ? 5 : 4)); dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + 1 + row) * 128 + 2), 38); }
u8 page_menu(const char *const *it, u8 n, u8 row, u8 cur, u8 pitch, void (*on)(u8)) { /* pitch — рядов на пункт: 1 или 2 */
    u8 i, was = 255;
    if (it) for (i = 0; i < n; i++) if (it[i]) page_str(10, (u16)((row + i * pitch) * 8 + (pitch > 1 ? 4 : 0)), it[i]);
    for (;;) {
        if (cur != was) { if (was != 255) page_rect(0, (u8)(row + was * pitch), 38, pitch, PP_INK); page_rect(0, (u8)(row + cur * pitch), 38, pitch, PP_SEL); was = cur; if (on) on(cur); }
        vwf_flush(); page_idle();
        if (pad_down & K_UP) { cur = (u8)((cur + n - 1) % n); sfx(SFX_CLICK); }
        if (pad_down & K_DOWN) { cur = (u8)((cur + 1) % n); sfx(SFX_CLICK); }
        if (ptr_move() || mouse_down) { s16 k = (s16)(cur_y - (pg_y + 1 + row) * 8); if (k >= 0 && k < n * pitch * 8) { k /= pitch * 8; if (k != cur) { cur = (u8)k; sfx(SFX_CLICK); } if (mouse_down & MB_L) { mouse_down = 0; sfx(SFX_OK); return cur; } } }
        if (pad_down & (K_A | K_C | K_START)) { pad_down = 0; mouse_down = 0; sfx(SFX_OK); return cur; }
        if ((pad_down & K_B) || (mouse_down & MB_R)) { pad_down = 0; mouse_down = 0; sfx(SFX_BACK); return 255; }
        pad_down = 0; mouse_down = 0;
    }
}
void page_wait(void) { pad_down = 0; mouse_down = 0; for (;;) { page_idle(); ptr_move(); if (hit()) { sfx(SFX_PAGE); return; } } }
/* ---------- меню в панели ---------- */
static u8 menu_run(const char *title, const MenuIt *it, u8 n, u8 cur) { /* до трёх — в ряд, больше — в два ряда */
    u8 i, was = 255, cols = (u8)(n <= 3 ? n : (n + 1) >> 1), w = (u8)(36 / cols), r0 = (u8)(n <= 3 ? 23 : 22); talk_hush(); pal_panel[48 + 4] = 0x0CE; ptr_load(); port_forget();
#define MX(k) ((u16)(2 + (k) % cols * w))
#define MY(k) ((u16)(r0 + (k) / cols * 2))
#define MP(k, on) (it[k].off ? 2 : (on))
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FLAT)); txt8n(VRAM_WINDOW, 2, 20, title, 3, 37);
    for (i = 0; i < n; i++) txt8(VRAM_WINDOW, MX(i) + 1, MY(i), it[i].name, MP(i, 0));
    for (;;) {
        if (cur != was) {
            if (was != 255) { txt8n(VRAM_WINDOW, MX(was), MY(was), " ", 0, 1); txt8(VRAM_WINDOW, MX(was) + 1, MY(was), it[was].name, MP(was, 0)); }
            txt8n(VRAM_WINDOW, MX(cur), MY(cur), ">", 3, 1); txt8(VRAM_WINDOW, MX(cur) + 1, MY(cur), it[cur].name, MP(cur, 3)); txt8n(VRAM_WINDOW, 2, 26, it[cur].hint ? it[cur].hint : "", 0, 38); was = cur;
        }
        spr_begin(); ptr_draw(); idle_draw(); frame_end();
        if (pad_down & K_LEFT) { cur = (u8)((cur + n - 1) % n); sfx(SFX_CLICK); } if (pad_down & K_RIGHT) { cur = (u8)((cur + 1) % n); sfx(SFX_CLICK); }
        if ((pad_down & (K_UP | K_DOWN)) && n > 3) { u8 q = (u8)(cur < cols ? cur + cols : cur - cols); if (q >= n) q = (u8)(n - 1); if (q != cur) { cur = q; sfx(SFX_CLICK); } }
        if (ptr_move() || mouse_down) { for (i = 0; i < n; i++) { s16 dx = (s16)(cur_x - (s16)MX(i) * 8), dy = (s16)(cur_y - (s16)MY(i) * 8 + 4); if (dx >= 0 && dx < w * 8 && dy >= 0 && dy < 16) { if (i != cur) { cur = i; sfx(SFX_CLICK); } if (mouse_down & MB_L) { mouse_down = 0; if (it[cur].off) sfx(SFX_DENY); else { sfx(SFX_OK); return cur; } } } } }
        if (pad_down & (K_A | K_C | K_START)) { pad_down = 0; if (it[cur].off) sfx(SFX_DENY); else { sfx(SFX_OK); return cur; } }
        if ((pad_down & K_B) || (mouse_down & MB_R)) { pad_down = 0; mouse_down = 0; sfx(SFX_BACK); return 255; }
        pad_down = 0; mouse_down = 0;
    }
}
u8 cine_menu(const char *title, const MenuIt *it, u8 n, u8 cur) { /* чего нельзя — серым: третья палитра панели на время меню */
    u16 a = pal_panel[34], b = pal_panel[36]; u8 r; pal_panel[34] = 0x422; pal_panel[36] = 0x866; r = menu_run(title, it, n, cur); pal_panel[34] = a; pal_panel[36] = b; return r;
}
