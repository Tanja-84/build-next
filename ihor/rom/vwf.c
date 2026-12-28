/* vwf.c — пропорциональный текст: буквы пишутся в битовый холст, тайлы красятся с тенью и уходят в видеопамять сериями. */
#include "vwf.h"
#include "assets.h"
#define CH 28
/* Холст: в бою и кино свой, на страницах — чужая память. Над ним запасная пустая строка, справа два пустых столбца:
 * тень берёт точку слева-сверху и за край не проверяет. Шаг строки чётный. */
static u8 small_cv[58 * 32]; static u8 *cvp; static u16 st, rowof[CH * 8 + 2]; static u8 cw, ch, bg_, top; static const Seg *sg; static u16 px, py; u8 vwf_pitch = 11, vwf_ramp_n; const u8 *vwf_ramp;
static u32 ink_c[3];                                          /* фон, фон^буква, фон^тень */
static u32 dirty[CH][2], inked[CH][2];                        /* ждёт отправки; были буквы */
#define CV(y, x) cvp[rowof[y] + (x)]
static const u32 bit32[32] = {1ul, 2ul, 4ul, 8ul, 16ul, 32ul, 64ul, 128ul, 1ul << 8, 1ul << 9, 1ul << 10, 1ul << 11, 1ul << 12, 1ul << 13, 1ul << 14, 1ul << 15, 1ul << 16, 1ul << 17, 1ul << 18, 1ul << 19, 1ul << 20, 1ul << 21, 1ul << 22, 1ul << 23, 1ul << 24, 1ul << 25, 1ul << 26, 1ul << 27, 1ul << 28, 1ul << 29, 1ul << 30, 1ul << 31};
const u16 vwf_blank[576] = {[0 ... 575] = 0x2222};
void vwf_paint(u32 *o, const u8 *q, u16 stride, u16 n, const u32 *c, const u32 *expand);      /* boot.s */
void vwf_setup(u8 w, u8 h, const Seg *s, u8 fg, u8 sh, u8 bg, u8 *mem) {
    u16 i, a; st = (u16)((w + 3) & ~1); cvp = (mem ? mem : small_cv) + st; top = mem ? 0 : 2; for (i = 0, a = 0; i <= h * 8u; i++, a += st) rowof[i] = a;
    vwf_ramp = NULL; cw = w; ch = h; sg = s; bg_ = bg; ink_c[0] = 0x11111111ul * bg; ink_c[1] = 0x11111111ul * (bg ^ fg); ink_c[2] = 0x11111111ul * (bg ^ sh); vwf_pitch = 11; vwf_reset(); }
void vwf_init(u8 w, u8 h, const Seg *s, u8 fg, u8 sh, u8 bg, u8 *mem) { const Seg *q = s; u16 left = (u16)(w * h); vwf_setup(w, h, s, fg, sh, bg, mem); while (left) { u16 n = q->n < left ? q->n : left; vram_fill((u16)(q->base * 32), (u16)(bg * 0x1111), (u16)(n * 16)); left -= n; q++; } }
u16 vwf_tile(u16 i) { const Seg *s = sg; while (i >= s->n) { i -= s->n; s++; } return (u16)(s->base + i); }
static u8 hold; static u16 ey, eh; static u8 *eo;
static void mark(u16 x0, u16 x1, u16 y0, u16 y1) {
    u16 x; if (hold) return; if (x1 >= cw) x1 = cw - 1; if (y1 >= ch) y1 = ch - 1;
    for (; y0 <= y1; y0++) for (x = x0; x <= x1; x++) { u32 b = bit32[x & 31]; u16 k = x > 31; dirty[y0][k] |= b; inked[y0][k] |= b; }
}
static void wash(void) { memset(cvp - st, 0, (unsigned long)rowof[ch * 8] + st * 2); memset(inked, 0, sizeof inked); px = 0; py = top; }
void vwf_clear(void) { u16 y; for (y = 0; y < ch; y++) { dirty[y][0] |= inked[y][0]; dirty[y][1] |= inked[y][1]; } wash(); }      /* где были буквы, там тайлы надо стереть */
void vwf_reset(void) { wash(); memset(dirty, 0, sizeof dirty); }                       /* чистит только память: тайлы вычистит тот, кто звал */
u16 vwf_w(u8 c) { return c < 0x20 ? 0 : A8(FONT_VW)[(c - 0x20) * 10]; }
u16 vwf_len(const char *s) { const u8 *f = A8(FONT_VW); u16 n = 0; u8 c; while ((c = (u8)*s++)) if (c >= 0x20) n += f[(c - 0x20) * 10]; return n; }
/* в заголовке у Й и Ё тело в полный рост, а знак — над строкой: в строке ему отведено места, как строчной букве */
u8 vwf_tall; static u8 tg[12];
static int tall(u8 c) { const u8 *g; u16 i; if (c != 0xC9 && c != 0xA8) return 0; g = A8(FONT_VW) + ((c == 0xC9 ? 0xC8 : 0xC5) - 0x20) * 10; tg[0] = g[0]; tg[1] = c == 0xC9 ? 0x28 : 0x6C; tg[2] = c == 0xC9 ? 0x10 : 0; for (i = 1; i < 10; i++) tg[2 + i] = g[i]; return 1; }
void vwf_put(u8 c) {
    const u8 *g; u8 *d; u16 w, r, sh = px & 7, y = py, n = 9;
    if (c < 0x20) return;
    g = A8(FONT_VW) + (c - 0x20) * 10; if (vwf_tall && py > 1 && tall(c)) { g = tg; y -= 2; n = 11; } w = *g++;
    if (px + w > cw * 8u + 1) return;
    if (c != ' ') {
        r = (u16)(ch * 8u - y); if (r > n) r = n; d = &CV(y, px >> 3);
        for (; r; r--, d += st) { u16 b = *g++; if (b) { b = (u16)(b << 8) >> sh; d[0] |= (u8)(b >> 8); d[1] |= (u8)b; } }
        mark(px >> 3, (u16)((px + w) >> 3), y >> 3, (u16)((py + 9) >> 3));
    }
    px += w;
}
void vwf_puts(const char *s) { while (*s) vwf_put((u8)*s++); }
void vwf_at(u16 x, u8 l) { px = x; py = (u16)(l * vwf_pitch + top); }
int vwf_nl(u8 max) { if ((u16)((py - top) / vwf_pitch + 1) >= max) return 0; py += vwf_pitch; px = 0; return 1; }
/* правка строки: между edit и done пишут заново, а в видеопамять уйдут лишь тайлы, где буквы и вправду другие; keep — шаг * vwf_pitch байт, до 40 * 16 */
void vwf_edit(u8 *keep) { ey = py; eh = py + vwf_pitch > ch * 8u ? (u16)(ch * 8u - py) : vwf_pitch; eo = keep; { u8 *q = &CV(ey, 0); u16 n = (u16)(eh * st); memcpy(keep, q, n); memset(q, 0, n); } hold = 1; }
void vwf_done(void) { const u8 *a = eo, *b = &CV(ey, 0); u16 r, x; hold = 0; for (r = 0; r < eh; r++) for (x = 0; x < st; x++, a++, b++) if (*a != *b) mark(x, (u16)(x + ((*a | *b) & 1)), (u16)((ey + r) >> 3), (u16)((ey + r + 1) >> 3)); }
u16 vwf_x(void) { return px; } u16 vwf_wd(void) { return (u16)(cw * 8); }
static void paint_ramp(u32 *o, const u8 *q, u16 y) { /* один тайл, у каждой строки точек свой цвет букв */
    const u32 *ex = (const u32 *)(const void *)A16(EXPAND); u16 r;
    for (r = 8; r; r--, y++, q += st) { u8 m = q[0], s = (u8)(((q - st)[0] >> 1) | ((q - st)[-1] << 7)), c; u32 v = ink_c[0]; c = vwf_ramp[y]; if (!(c & 0x80)) v ^= ex[(u8)(s & ~m)] & ink_c[2]; v ^= ex[m] & (ink_c[0] ^ 0x11111111ul * (c & 15)); *o++ = v; }
}
void vwf_flush(void) { /* подряд идущие тайлы — одной посылкой, пустые — прямо из ПЗУ. Сколько влезет в кадр; остальное — следующим вызовом */
    u16 y, k, i;
    for (y = 0; y < ch; y++) for (k = 0; k < 2; k++) {
        u32 d = dirty[y][k], w; u16 x = (u16)(k * 32);
        if (!d) continue; w = inked[y][k];
        while (d) {
            u16 n, t, max; u32 *b; int full;
            if (!(u16)d) { d >>= 16; w >>= 16; x += 16; continue; } if (!(u8)d) { d >>= 8; w >>= 8; x += 8; continue; } if (!(d & 1)) { d >>= 1; w >>= 1; x++; continue; }
            max = dma_room() >> 4; if (!max) return; t = vwf_tile((u16)(y * cw + x)); full = (int)(w & 1) || bg_ != 2; if (max > (full ? 24 : 36)) max = full ? 24 : 36;
            for (n = 0; (d & 1) && n < max && (bg_ != 2 || (int)(w & 1) == full) && vwf_tile((u16)(y * cw + x + n)) == t + n; n++) { d >>= 1; w >>= 1; }
            if (full) { b = (u32 *)(void *)dma_alloc((u16)(n * 16)); if (!b) return; if (vwf_ramp && y < vwf_ramp_n) for (i = 0; i < n; i++) paint_ramp(b + i * 8, &CV(y * 8, x + i), (u16)(y * 8)); else vwf_paint(b, &CV(y * 8, x), st, n, ink_c, (const u32 *)(const void *)A16(EXPAND)); dma_push(b, (u16)(t * 32), (u16)(n * 16)); }
            else dma_push(vwf_blank, (u16)(t * 32), (u16)(n * 16));
            for (i = 0; i < n; i++) dirty[y][k] &= ~bit32[(x + i) & 31]; x += n;
        }
    }
}
int vwf_busy(void) { u16 y; for (y = 0; y < ch; y++) if (dirty[y][0] | dirty[y][1]) return 1; return 0; }
void vwf_flush_all(void) { while (vwf_busy()) { vwf_flush(); frame_end(); } }
static int alnum(u8 c) { return c >= 0xC0 || c == 0xA8 || c == 0xB8 || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
u16 vwf_word(const char *s) { /* ширина слова для переноса. Тире держится за слово перед ним, а предлог, союз и число в один-два знака — за следующее: строку ими не кончают */
    u16 n = 0;
    for (;;) { const char *b = s; while (*s && *s != ' ' && *s != '\n' && *s != '|') n += vwf_w((u8)*s++); if (*s != ' ' || !s[1] || s - b > 2 || s == b || !alnum((u8)b[0]) || !alnum((u8)s[-1]) || (u8)s[1] == 0x97) break; n += vwf_w(' '); s++; }
    if (*s == ' ' && (u8)s[1] == 0x97 && (s[2] == ' ' || !s[2])) n += vwf_w(' ') + vwf_w(0x97);
    return n;
}
void vwf_para(const char *s, u8 max) { while (*s) { if (*s == '\n') { s++; if (!vwf_nl(max)) return; continue; } if (*s == ' ') { vwf_put(' '); s++; continue; } if (px + vwf_word(s) > cw * 8u && px) if (!vwf_nl(max)) return; while (*s && *s != ' ' && *s != '\n') vwf_put((u8)*s++); } }

void vwf_xy(u16 x, u16 y) { px = x; py = y; }
void vwf_big(const char *s) { /* заголовки: удвоение с достройкой диагоналей, сразу по восемь точек */
    static const u8 sp[16] = {0x00, 0x01, 0x04, 0x05, 0x10, 0x11, 0x14, 0x15, 0x40, 0x41, 0x44, 0x45, 0x50, 0x51, 0x54, 0x55};
#define SPREAD(v) (u16)((sp[(v) >> 4] << 8) | sp[(v) & 15])
    for (; *s; s++) {
        const u8 *g = A8(FONT_VW) + ((u8)*s - 0x20) * 10; u16 w, r, k, y = py, y0, n = 9, sh = px & 7, h = 0; u8 *d;
        if ((u8)*s < 0x20) continue;
        if (py > 3 && tall((u8)*s)) { g = tg; n = 11; y -= 4; } w = g[0]; y0 = y;
        if ((u16)(px + w * 2) > cw * 8u + 1) return;
        d = &CV(y, px >> 3);
        for (r = 0; r < n; r++) {
            u8 e = g[1 + r], up = r ? g[r] : 0, dn = r < n - 1 ? g[2 + r] : 0, L = e >> 1, R = (u8)(e << 1), c0 = (up ^ dn) & (L ^ R);
            for (k = 0; k < 2; k++, y++, d += st) {
                u8 b = k ? dn : up, ca = c0 & (u8)~(b ^ L), cc = c0 & (u8)~(b ^ R), a = (u8)((e & ~ca) | (L & ca)), c = (u8)((e & ~cc) | (R & cc)); u32 q;
                if (y >= ch * 8u || !(a | c)) continue;
                q = (u32)(u16)((SPREAD(a) << 1) | SPREAD(c)) << (16 - sh); d[0] |= (u8)(q >> 24); d[1] |= (u8)(q >> 16); if (sh) d[2] |= (u8)(q >> 8); h = 1;
            }
        }
        if (h) mark(px >> 3, (u16)((px + w * 2) >> 3), y0 >> 3, (u16)((py + 18) >> 3));
        px += (u16)(w * 2);
    }
}
