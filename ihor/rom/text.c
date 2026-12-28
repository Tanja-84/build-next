/* text.c — шрифты: тайловый 8x8 и числа. Пропорциональный — в vwf.c. */
#include "battle.h"
u16 txt_blank;                                                /* чем рисовать пробел */
void font_load(u8 bg) { /* bg — цвет фона тайлов (0 — прозрачный) */
    const u16 *s = A16(FONT8); u16 *d = (u16 *)(void *)m_dist, n = FONT8_SIZE / 2, i;
    for (i = 0; i < n; i++) { u16 v = s[i]; if (bg && i >= 16) { if (!(v & 0xF000)) v |= (u16)(bg << 12); if (!(v & 0x0F00)) v |= (u16)(bg << 8); if (!(v & 0x00F0)) v |= (u16)(bg << 4); if (!(v & 0x000F)) v |= bg; } d[i] = v; }
    dma_now(d, T_FONT * 32, n);
}
u16 txt_font = T_FONT;
void font_copy(u16 tile, u8 fg) { /* второй комплект букв другим цветом на прозрачном */
    const u16 *s = A16(FONT8); u16 *d = (u16 *)(void *)m_dist, n = FONT8_SIZE / 2, i, j; for (i = 0; i < n; i++) { u16 v = s[i], o = 0; for (j = 0; j < 4; j++) { u16 p = (v >> 12) & 15; v <<= 4; o = (u16)((o << 4) | (p == 4 ? fg : p)); } d[i] = o; }
    dma_now(d, (u16)(tile * 32), n);
}
void txt8(u16 plane, u16 x, u16 y, const char *s, u16 pal) { txt8n(plane, x, y, s, pal, 0); }
void txt8n(u16 plane, u16 x, u16 y, const char *s, u16 pal, u16 w) { /* w — добить пробелами до ширины */
    const u8 *m = A8(FONT8_MAP); u16 at = ATTR(pal, 1, txt_font), q, n = 0;
    if (plane == VRAM_WINDOW) {
        u16 b[40], sp = txt_blank ? (u16)((at & 0xE000) | txt_blank) : 0; while (*s && n < 40 && (!w || n < w)) { u8 c = (u8)*s++; b[n++] = c <= 0x20 || !m[c - 0x20] ? sp : (u16)(at + m[c - 0x20]); }
        while (n < w && n < 40) b[n++] = sp; if (n) win_row(x, y, n, b, 0); return;
    }
    q = vdp_lock();
    vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + (x & 63) * 2));
    while (*s && (!w || n < w)) { u8 c = (u8)*s++; vdp_data(c <= 0x20 || !m[c - 0x20] ? (txt_blank ? (u16)((at & 0xE000) | txt_blank) : 0) : (u16)(at + m[c - 0x20])); n++; }
    while (n < w) { vdp_data(txt_blank ? (u16)((at & 0xE000) | txt_blank) : 0); n++; }
    irq_restore(q);
}
char *fmt_u(char *d, u32 v) {
    static const u32 p10[5] = {1000000000, 100000000, 10000000, 1000000, 100000}; static const u16 q10[4] = {10000, 1000, 100, 10}; u16 i, on = 0, w;
    if (v >= 100000) for (i = 0; i < 5; i++) { u8 k = '0'; while (v >= p10[i]) { v -= p10[i]; k++; } if (k != '0' || on) { *d++ = (char)k; on = 1; } }
    i = 0; if (v > 0xFFFF) { u8 k = '0'; do { v -= 10000; k++; } while (v >= 10000); *d++ = (char)k; on = 1; i = 1; }
    for (w = (u16)v; i < 4; i++) { u16 p = q10[i]; u8 k = '0'; while (w >= p) { w -= p; k++; } if (k != '0' || on) { *d++ = (char)k; on = 1; } }      /* почти все числа игры — здесь, без длинных вычитаний */
    *d++ = (char)('0' + w); *d = 0; return d;
}
char *fmt_s(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
u16 slen(const char *s) { u16 n = 0; while (*s++) n++; return n; }
/* переписать строку с именами кнопок; n — сколько места вместе с нулём. Лишнее обрезается */
const char *keyed(char *d, const char *s, u16 n) {
    static const char sign[9] = "ABCXYZSM"; char *o = d, *e = d + n - 1;
    while (*s && d < e) {
        if (*s != '^') *d++ = *s++;
        else { u16 i = 0; const char *k; while (i < 7 && sign[i] != s[1]) i++; for (k = key_name[i]; *k && d < e;) *d++ = *k++; s += 2; }
    }
    *d = 0; return o;
}
