/* page.c — страницы и меню. Чернила, киноварь, выцветшее и выделение — четыре палитры одного и того же холста. */
#include "page.h"
#include "ui.h"
#include "script.h"
u8 pg_y, pg_h, ptr_on; u16 pg_free; static u8 pg_split, pg_on; static Seg pseg[1];
static const u16 paper[4][16] = {
    {0x000, 0x024, 0x8CE, 0x6AC, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x024, 0x6AC, 0x0AE, 0xEEE},          /* 5, 12, 13 — рамка, 7..11 — фото, 14 — ромбы линеек */
    {0x000, 0x20A, 0x8CE, 0x6AC, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE},
    {0x000, 0x468, 0x8CE, 0x8CE, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE},
    {0x000, 0xAEE, 0x026, 0x002, 0x68A, 0x0AE, 0x048, 0x246, 0x468, 0x68A, 0x8AC, 0xACE, 0x000, 0x222, 0x444, 0xEEE}};
#define PCELL(x, y) ATTR(0, 1, vwf_tile((u16)((y) * 38 + (x))))
/* ---------- указатель мыши ---------- */
static u16 pa0, pa1, lsum[28]; static u8 dry;                /* dry — чернила выцвели, лист ждёт новых слов */
void ptr_load(void) { /* два облика: в красках картины и в красках листа или панели */
    static const u16 body[16] = {0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80, 0xFFC0, 0xFC00, 0xEE00, 0xC600, 0x8700, 0x0300, 0x0000}, core[16] = {0, 0, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00, 0x7800, 0x6C00, 0x4400, 0x0200, 0x0200, 0, 0};
    u16 k, ln, w = 4, d = 1; const u16 *c = pal_dst;
    if (pal_split) { u16 i, best = 9999; for (ln = 0; ln < 4; ln++) { u16 hi = 0, lo = 99, a = 1, b = 1; for (i = 1; i < 16; i++) { u16 v = c[ln * 16 + i], y = (u16)(((v >> 1) & 7) + ((v >> 5) & 7) + ((v >> 9) & 7)); if (y > hi) { hi = y; a = i; } if (y < lo) { lo = y; b = i; } } if ((u16)(21 - hi + lo) < best) { best = (u16)(21 - hi + lo); w = a; d = b; pa0 = ATTR(ln, 1, T_PTR); } } } else pa0 = ATTR(0, 1, T_PTR);
    for (k = 0; k < 2; k++) {
        u16 *b = dma_alloc(64), x, y, W = k ? (cine_on ? 4 : 15) : pal_split ? w : 15, D = k ? (cine_on ? 1 : 12) : pal_split ? d : 12; if (!b) { spr_begin(); frame_end(); b = dma_alloc(64); }
        for (x = 0; x < 2; x++) for (y = 0; y < 16; y++) { u32 v = 0; u16 i; for (i = 0; i < 8; i++) { u16 m = (u16)(0x8000 >> (x * 8 + i)); v = (v << 4) | (core[y] & m ? W : body[y] & m ? D : 0); } b[(x * 16 + y) * 2] = (u16)(v >> 16); b[(x * 16 + y) * 2 + 1] = (u16)v; }
        dma_push(b, (u16)((T_PTR + k * 4) * 32), 64);
    }
    pa1 = ATTR(0, 1, T_PTR + 4);
}
int ptr_move(void) { if (!mouse_dx && !mouse_dy) return 0; cur_x += mouse_dx; cur_y += mouse_dy; mouse_dx = mouse_dy = 0; cur_x = cur_x < 0 ? 0 : cur_x > 319 ? 319 : cur_x; cur_y = cur_y < 0 ? 0 : cur_y > 223 ? 223 : cur_y; ptr_on = 1; return 1; }
void ptr_draw(void) { if (ptr_on) spr_put(cur_x, cur_y, SPR_SIZE(2, 2), !pal_split || cur_y >= (s16)(cine_on ? 160 : pg_y * 8) ? pa1 : pa0); }
/* ---------- лист ---------- */
u8 pg_calm;
void calm(void) { if (pg_calm) { pg_calm--; pad_down &= K_UP | K_DOWN | K_LEFT | K_RIGHT; mouse_down = 0; } }
void page_idle(void) { spr_begin(); ptr_draw(); if (idle_draw != scene_draw) idle_draw(); frame_end(); calm(); }
static void sheet(void) {
    u16 x, y; const u16 F = ATTR(0, 1, T_FRAME); u8 h = (u8)(28 - pg_y);
    for (y = 0; y < h; y++) {
        u16 *b = dma_alloc(40); if (!b) { spr_begin(); frame_end(); b = dma_alloc(40); }
        for (x = 0; x < 40; x++) b[x] = y == 0 || y == h - 1 ? (u16)((F + (x == 0 || x == 39 ? 1 : 2)) | (x == 39 ? T_HF : 0) | (y ? T_VF : 0)) : x == 0 || x == 39 ? (u16)((F + 3) | (x ? T_HF : 0)) : PCELL(x - 1, y - 1);
        dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + y) * 128), 40);
    }
}
static void canvas(void) { pseg[0].base = pg_free; pseg[0].n = 1300; vwf_init(38, pg_h, pseg, 1, 3, 2, big_buf); }
void page_open(u8 sc, u8 row0, u8 rows, u16 fx, const char *title) {
    if (cine_on) cine_close(); else screen_off();
    pg_on = 1; pg_y = rows; pg_h = (u8)(26 - rows); pg_split = rows != 0; idle_draw = pic_draw; pic_top = (u16)(rows * 8); pg_free = T_PIC;
    memset(pal_dst, 0, 128); dma_now(A16(META_FRAME), T_FRAME * 32, META_FRAME_SIZE / 2);
    if (rows) { u16 n = pic_load(sc, row0, rows, VRAM_PLANE_B, 0, 0, T_PIC, 0); pg_free = (u16)(T_PIC + (n > 40 * rows ? n : 40 * rows)); memset(pal_panel, 0, sizeof pal_panel); }     /* смена палитр по строке включает экран сама: до page_show лист чёрный */
    else copy_words(pal_dst, paper[0], 64);
    canvas(); sheet();
    memset(lsum, 0, sizeof lsum); dry = 0; pg_hint = NULL; pg_cols = 1; if (title) page_title(title);
    if (rows) split_on((u8)(rows * 8 - 1));
    ptr_load(); pic_fx(rows ? fx : 0); spr_begin(); frame_end();
}
void page_title(const char *t) { vwf_tall = 1; page_mid(2, t, 0); vwf_tall = 0; page_pal(0, 2, PP_RED); }
void page_head(const char *t, const char *sub) { /* под заголовком бледная строка: ряд клеток у них общий, поэтому краска меняется по строкам точек */
    static const u8 rw[24] = {[0 ... 11] = 1, [12 ... 23] = 0x88}; page_title(t); if (sub) page_mid(13, sub, 0); page_pal(2, 1, PP_RED); vwf_ramp = rw; vwf_ramp_n = 3;
}
void page_show(void) { /* картина и лист проявляются вместе */
    page_flush(); if (pal_split) { u16 m; memset(pal_cur, 0, 128); display_on(); pal_fade(12); for (m = 1; m < 8; m++) { pal_dim(pal_panel, paper[0], m); page_idle(); page_idle(); } }
    else { display_on(); pal_fade(12); } while (pal_busy()) page_idle(); pad_down = 0; mouse_down = 0; pg_calm = HASTE;
}
/* чернила выцветают до бумаги и проступают снова: слова на листе меняются без полос и без темноты. Рамка своими красками стоит на месте */
static void ink(u8 on) {
    u16 *p = pal_split ? pal_panel : pal_cur; const u16 *to = pal_split ? paper[0] : pal_dst; u8 s, l, i, c; if (dry != on) return;
    for (s = 1; s <= 4; s++) {
        u8 k = on ? s : (u8)(4 - s), q = (u8)(4 - k);
        for (l = 0; l < 4; l++) for (i = 1; i < 16; i++) { u16 a, r = 0; if (l < 3 && (i == 2 || (i > 3 && i < 7) || i == 12 || i == 13 || i == 15)) continue; a = to[l * 16 + i]; for (c = 1; c < 12; c += 4) r |= (u16)((((((a >> c) & 7) * k + ((paper[0][2] >> c) & 7) * q + 2) >> 2) & 7) << c); p[l * 16 + i] = r; }
        if (!pal_split) pal_dirty = 1; page_idle(); page_idle();
    }
    dry = !on;
}
void page_turn(void) { ink(0); if (!pal_split) copy_words(&pal_dst[48], paper[3], 16); page_clear(); }
void page_ready(void) { page_flush(); ink(1); pad_down = 0; mouse_down = 0; }
void page_swap(u8 sc, u8 row0, u16 fx) { /* лист пуст в VRAM, а память холста забирает распаковщик — потом начинаем с чистой */
    page_turn(); page_flush(); if (sc != NOPIC) { pic_out(); pic_load(sc, row0, pg_y, VRAM_PLANE_B, 0, 0, T_PIC, 0); vwf_setup(38, pg_h, pseg, 1, 3, 2, big_buf); pic_fx(fx); ptr_load(); pal_fade(12); }
}
void page_close(void) { if (!pg_on) return; pg_on = 0; if (pal_split) pic_out_all(); screen_off(); }
void page_clear(void) { u8 y; vwf_clear(); vwf_ramp = NULL; pg_hint = NULL; pg_cols = 1; memset(lsum, 0, sizeof lsum); for (y = 0; y < pg_h; y++) page_pal(y, 1, PP_INK); }
void page_flush(void) { while (vwf_busy()) { vwf_flush(); page_idle(); } }
void page_line(u8 row, const char *a, const char *b) { /* «имя … значение»: переписывается, только если слова другие */
    u16 h = 1, y = (u16)(row * 8 + 4); const char *s; for (s = a; *s; s++) h = (u16)(h * 31 + (u8)*s); for (s = b; *s; s++) h = (u16)(h * 31 + (u8)*s); if (lsum[row] == h) return;
    lsum[row] = h; vwf_pitch = 16; vwf_xy(0, y); vwf_edit(big_buf + 12000); page_str(10, y, a); page_right(294, y, b); vwf_done(); vwf_pitch = 11;
}
void page_rect(u8 x, u8 row, u8 w, u8 h, u8 pal) { u16 i, j; for (j = 0; j < h; j++) { u16 *b = dma_alloc(w); if (!b) { page_idle(); b = dma_alloc(w); } { u16 t = (u16)(PCELL(x, row + j) | (pal << 13)); for (i = 0; i < w; i++) b[i] = t++; } dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + 1 + row + j) * 128 + (x + 1) * 2), w); } }
void page_pal(u8 row, u8 n, u8 pal) { page_rect(0, row, 38, n, pal); }
void page_str(u16 x, u16 y, const char *s) { vwf_xy(x, y); vwf_puts(s); }
void page_right(u16 x, u16 y, const char *s) { vwf_xy((u16)(x - vwf_len(s)), y); vwf_puts(s); }
void page_mid(u16 y, const char *s, int big) { u16 w = vwf_len(s); if (big) w *= 2; vwf_xy((u16)(w < 304 ? (304 - w) >> 1 : 0), y); if (big) vwf_big(s); else vwf_puts(s); }
u16 page_para(u16 x, u16 y, const char *s, u8 lines) { /* свой перенос: с отступом слева */
    u16 cx = x;
    while (*s && lines) {
        if (*s == '\n') { s++; y += vwf_pitch; cx = x; lines--; continue; }
        if (*s == ' ') { cx += vwf_w(' '); s++; continue; }
        { const char *e = s; u16 w = 0; while (*e && *e != ' ' && *e != '\n') w += vwf_w((u8)*e++); if (cx + vwf_word(s) > 304 - x && cx > x) { y += vwf_pitch; cx = x; if (!--lines) break; } vwf_xy(cx, y); while (s < e) vwf_put((u8)*s++); cx += w; }
    }
    return (u16)(y + vwf_pitch);
}
void page_rule(u8 row) { u16 *b = dma_alloc(38), i; if (!b) { page_idle(); b = dma_alloc(38); } for (i = 0; i < 38; i++) b[i] = ATTR(0, 1, T_FRAME + (i == 18 || i == 19 ? 5 : 4)); dma_push(b, (u16)(VRAM_PLANE_B + (pg_y + 1 + row) * 128 + 2), 38); }
const char *const *pg_hint; u16 pg_hint_y; u8 pg_cols = 1;
static void item_pal(u8 i, u8 row, u8 pitch, u8 pal) { if (pg_cols > 1) page_rect((u8)((i & 1) * 19), (u8)(row + (i >> 1) * pitch), 19, pitch, pal); else page_rect(0, (u8)(row + i * pitch), 38, pitch, pal); }
static void item_hint(u8 i) { if (!pg_hint) return; vwf_xy(0, pg_hint_y); vwf_edit(big_buf + 12000); if (pg_hint[i]) page_mid(pg_hint_y, pg_hint[i], 0); vwf_done(); }
void page_list(const char *const *it, u8 n, u8 row, u8 cur, u8 pitch) { /* пункты, выделение и подсказка — до того, как лист покажут */
    u8 i; for (i = 0; i < n; i++) { u8 k = pg_cols > 1 ? i >> 1 : i; page_str(pg_cols > 1 && (i & 1) ? 162 : 10, (u16)((row + k * pitch) * 8 + (pitch > 1 ? 4 : 0)), it[i]); }
    item_pal(cur, row, pitch, PP_SEL); item_hint(cur);
}
u8 page_menu(u8 n, u8 row, u8 cur, u8 pitch) { /* pitch — рядов на пункт */
    u8 was = 255;
    for (;;) {
        if (cur != was) { if (was != 255) { item_pal(was, row, pitch, PP_INK); item_hint(cur); } item_pal(cur, row, pitch, PP_SEL); was = cur; }
        vwf_flush(); page_idle();
        if (pg_cols > 1) { /* две колонки: вверх-вниз по своей, влево-вправо к соседу */
            u8 q = cur, c = cur & 1; if (pad_down & K_UP) { q = cur > 1 ? (u8)(cur - 2) : (u8)(n - 1); if ((q ^ cur) & 1) q--; } if (pad_down & K_DOWN) q = cur + 2 < n ? (u8)(cur + 2) : c; if (pad_down & (K_LEFT | K_RIGHT)) q = (cur ^ 1) < n ? cur ^ 1 : cur;
            if (q != cur) { cur = q; sfx(SFX_CLICK); }
        } else {
            if (pad_down & K_UP) { cur = (u8)((cur + n - 1) % n); sfx(SFX_CLICK); }
            if (pad_down & K_DOWN) { cur = (u8)((cur + 1) % n); sfx(SFX_CLICK); }
        }
        if (ptr_move() || mouse_down) { s16 k = (s16)(cur_y - (pg_y + 1 + row) * 8); if (k >= 0) { k /= pitch * 8; if (pg_cols > 1) k = (s16)(k * 2 + (cur_x >= 160)); } if (k >= 0 && k < n) { if (k != cur) { cur = (u8)k; sfx(SFX_CLICK); } if (mouse_down & MB_L) { mouse_down = 0; sfx(SFX_OK); return cur; } } }
        if (pad_down & (K_A | K_C | K_START)) { pad_down = 0; mouse_down = 0; sfx(SFX_OK); return cur; }
        if ((pad_down & K_B) || (mouse_down & MB_R)) { pad_down = 0; mouse_down = 0; sfx(SFX_BACK); return 255; }
        pad_down = 0; mouse_down = 0;
    }
}
void page_wait(void) { pad_down = 0; mouse_down = 0; for (;;) { page_idle(); ptr_move(); if (hit()) { sfx(SFX_PAGE); return; } } }
/* ---------- меню в панели ---------- */
static u8 menu_run(const char *title, const MenuIt *it, u8 n, u8 cur) { /* до трёх — в ряд, больше — в два ряда */
    u8 i, was = 255, cols = (u8)(n <= 3 ? n : (n + 1) >> 1), w = (u8)(36 / cols), r0 = (u8)(n <= 3 ? 23 : 22); pg_calm = talk_open ? HASTE : 8; talk_hush();      /* листали речь, а она кончилась: лишнее нажатие не должно открыть ту же дверь снова */
    pal_panel[48 + 4] = 0x0CE; ptr_load(); port_forget();
#define MX(k) ((u16)(2 + (k) % cols * w))
#define MY(k) ((u16)(r0 + (k) / cols * 2))
#define MP(k, on) (it[k].off ? 2 : (on))
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FLAT)); txt8n(VRAM_WINDOW, 2, 20, title, 3, 37); pad_down = 0; mouse_down = 0;
    for (i = 0; i < n; i++) txt8(VRAM_WINDOW, MX(i) + 1, MY(i), it[i].name, MP(i, 0));
    for (;;) {
        if (cur != was) {
            if (was != 255) { txt8n(VRAM_WINDOW, MX(was), MY(was), " ", 0, 1); txt8(VRAM_WINDOW, MX(was) + 1, MY(was), it[was].name, MP(was, 0)); }
            txt8n(VRAM_WINDOW, MX(cur), MY(cur), ">", 3, 1); txt8(VRAM_WINDOW, MX(cur) + 1, MY(cur), it[cur].name, MP(cur, 3)); txt8n(VRAM_WINDOW, 2, 26, it[cur].hint ? it[cur].hint : "", 0, 38); was = cur;
        }
        spr_begin(); ptr_draw(); idle_draw(); frame_end(); calm();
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
