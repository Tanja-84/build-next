#include "vwf.h"
#include "assets.h"
#define CH 28
static u8 small_cv[57 * 30]; static u8 *cvp; static u16 st;    /* холст: в бою свой, на экранах — чужая память */
#define CV(y, x) cvp[mul_st(y) + (x)]
static u16 rowof[CH * 8 + 1];
#define mul_st(y) rowof[y]
static u32 dirty[CH][2]; static u8 cw, ch, fg_, sh_, bg_; static const Seg *sg; static u16 px, py; u8 vwf_pitch = 11; static u8 top; const u8 *vwf_ramp;
void vwf_init(u8 w, u8 h, const Seg *s, u8 fg, u8 sh, u8 bg, u8 *mem) { const Seg *q = s; u16 left = (u16)(w * h), i; st = (u16)(w + 1); cvp = mem ? mem : small_cv; top = mem ? 0 : 2; for (i = 0; i <= h * 8u; i++) rowof[i] = (u16)(i * st); vwf_ramp = NULL; cw = w; ch = h; sg = s; fg_ = fg; sh_ = sh; bg_ = bg; vwf_pitch = 11; memset(cvp, 0, (unsigned long)rowof[h * 8]+st); memset(dirty, 0, sizeof dirty); px = 0; py = top; while (left) { u16 n = q->n < left ? q->n : left; vram_fill((u16)(q->base * 32), (u16)(bg * 0x1111), (u16)(n * 16)); left -= n; q++; } }
u16 vwf_tile(u16 i) { const Seg *s = sg; while (i >= s->n) { i -= s->n; s++; } return (u16)(s->base + i); }
static void mark(u16 x0, u16 x1, u16 y0, u16 y1) { u16 y, x; if (x1 >= cw) x1 = cw - 1; if (y1 >= ch) y1 = ch - 1; for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) dirty[y][x >> 5] |= 1ul << (x & 31); }
void vwf_clear(void) { /* грязны тайлы, где были буквы или их тень (сдвинута на точку вправо-вниз) */ u16 y, x, r; for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) for (r = 0; r < 9; r++) { const u8 *q = &CV(y * 8 + r, x); if (!r) { if (!y) continue; } q -= st; if (q[0] || (x && (q[-1] & 1))) { dirty[y][x >> 5] |= 1ul << (x & 31); break; } } memset(cvp, 0, (unsigned long)rowof[ch * 8]+st); px = 0; py = top; }
u16 vwf_w(u8 c) { return c < 0x20 ? 0 : A8(FONT_VW)[(c - 0x20) * 10]; }
u16 vwf_len(const char *s) { u16 n = 0; while (*s) n += vwf_w((u8)*s++); return n; }
void vwf_put(u8 c) {
    const u8 *g; u16 w, r, bx = px >> 3, sh = px & 7;
    if (c < 0x20) return;
    g = A8(FONT_VW) + (c - 0x20) * 10; w = g[0];
    if (px + w > cw * 8u + 1) return;
    for (r = 0; r < 9; r++) { u8 b = g[1 + r]; u8 *d; if (!b || py + r >= ch * 8u) continue; d = &CV(py + r, bx); d[0] |= (u8)(b >> sh); if (sh) d[1] |= (u8)(b << (8 - sh)); }
    if (c != ' ') mark(bx, (u16)((px + w) >> 3), py >> 3, (u16)((py + 9) >> 3));
    px += w;
}
void vwf_puts(const char *s) { while (*s) vwf_put((u8)*s++); }
void vwf_at(u16 x, u8 l) { px = x; py = (u16)(l * vwf_pitch + top); }
int vwf_nl(u8 max) { if ((u16)((py - top) / vwf_pitch + 1) >= max) return 0; py += vwf_pitch; px = 0; return 1; }
void vwf_line_clear(void) { u16 r, x; for (r = 0; r < vwf_pitch && py + r < ch * 8u; r++) for (x = 0; x < cw; x++) CV(py + r, x) = 0; mark(0, cw - 1, py >> 3, (u16)((py + vwf_pitch) >> 3)); }
u16 vwf_x(void) { return px; } u16 vwf_wd(void) { return (u16)(cw * 8); }
static void paint(u16 tx, u16 ty, u32 *o) {
    const u32 *ex = (const u32 *)(const void *)A16(EXPAND); u32 bg = 0x11111111ul * bg_, fg = 0x11111111ul * fg_, sc = 0x11111111ul * sh_; u16 r, y = (u16)(ty * 8);
    for (r = 0; r < 8; r++, y++) {
        u8 m = CV(y, tx), s = 0; u32 v = bg; if (vwf_ramp) fg = 0x11111111ul * vwf_ramp[y];
        if (y) { s = (u8)(CV(y - 1, tx) >> 1); if (tx) s |= (u8)(CV(y - 1, tx - 1) << 7); }
        if (s) { u32 e = ex[s]; v = (v & ~e) | (sc & e); }
        if (m) { u32 e = ex[m]; v = (v & ~e) | (fg & e); }
        *o++ = v;
    }
}
void vwf_flush(void) { /* сколько влезет в кадр; остальное — следующим вызовом */
    u16 y, x;
    for (y = 0; y < ch; y++) if (dirty[y][0] | dirty[y][1]) for (x = 0; x < cw; x++) if (dirty[y][x >> 5] & (1ul << (x & 31))) { u32 *b = (u32 *)(void *)dma_alloc(16); if (!b || dma_room() < 16) return; paint(x, y, b); dma_push(b, (u16)(vwf_tile(y * cw + x) * 32), 16); dirty[y][x >> 5] &= ~(1ul << (x & 31)); }
}
static int any(void) { u16 y; for (y = 0; y < ch; y++) if (dirty[y][0] | dirty[y][1]) return 1; return 0; }
void vwf_flush_all(void) { while (any()) { vwf_flush(); frame_end(); } }
void vwf_para(const char *s, u8 max) { while (*s) { if (*s == '\n') { s++; if (!vwf_nl(max)) return; continue; } if (*s == ' ') { vwf_put(' '); s++; continue; } { const char *e = s; u16 w = 0; while (*e && *e != ' ' && *e != '\n') w += vwf_w((u8)*e++); if (px + w > cw * 8u && px) if (!vwf_nl(max)) return; while (s < e) vwf_put((u8)*s++); } } }

void vwf_xy(u16 x, u16 y) { px = x; py = y; }
void vwf_big(const char *s) { /* заголовки: удвоение с достройкой диагоналей */
    for (; *s; s++) {
        const u8 *g = A8(FONT_VW) + ((u8)*s - 0x20) * 10; u16 w = g[0], r, k, x, h = 0;
        if ((u8)*s < 0x20) continue;
        if ((u16)(px + w * 2) > cw * 8u + 1) return;
        for (r = 0; r < 9; r++) for (k = 0; k < 2; k++) {
            u8 e = g[1 + r], up = r ? g[r] : 0, dn = r < 8 ? g[2 + r] : 0, b = k ? dn : up, o = k ? up : dn; u16 v = 0, y = (u16)(py + r * 2 + k), bx = px >> 3, sh = px & 7; u8 *d; u32 q;
            for (x = 0; x < 8; x++) { u8 m = (u8)(0x80 >> x), E = (e & m) != 0, B = (b & m) != 0, O = (o & m) != 0, L = x ? (e & (m << 1)) != 0 : 0, R = x < 7 ? (e & (m >> 1)) != 0 : 0; u8 a = E, c = E; if (B != O && L != R) { if (B == L) a = L; if (B == R) c = R; } v = (u16)((v << 2) | (a << 1) | c); }
            if (!v || y >= ch * 8u) continue;
            q = (u32)v << (16 - sh); d = &CV(y, bx); d[0] |= (u8)(q >> 24); if (bx + 1 <= cw) d[1] |= (u8)(q >> 16); if (sh && bx + 2 <= cw) d[2] |= (u8)(q >> 8); h = 1;
        }
        if (h) mark(px >> 3, (u16)((px + w * 2) >> 3), py >> 3, (u16)((py + 18) >> 3));
        px += (u16)(w * 2);
    }
}
