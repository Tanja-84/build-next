/* vdp.inc — видеопроцессор: VRAM 64 КБ, 4 палитры по 16 цветов из 512, две плоскости и окно,
 * 80 спрайтов (20 на строку, 320 точек на строку), shadow/highlight, DMA с реальной скоростью. */

typedef struct {
    u8 vram[0x10000]; u16 cram[64], vsram[64]; u8 reg[32];
    u32 addr; u8 code, pend, fill;
    int line, vc, hint_cnt; u8 vint, hint, sovr, scol, ovr_prev;   /* line — что рисуется; vc — счётчик строк: шагает в конце показа, на 690 тактов раньше */
    s64 fifo_end, dma_end;                 /* в тактах 68000 */
    u32 rgb[3][64];
    u32 dma_bytes_frame, dma_lines_over;   /* счётчики для отладки: байты DMA за кадр, перерасход VBlank */
    u32 spr_max_line, spr_total;
} VDP;
static VDP vdp;
static u32 fb[224 * 320];

/* Уровни ЦАП VDP (15 ступеней: тень, норма, подсветка) — измеренные, нелинейные. */
static const u8 vdp_lv[15] = {0, 29, 52, 70, 87, 101, 116, 130, 144, 158, 172, 187, 206, 228, 255};
static inline u32 mkrgb(int r, int g, int b) { return 0xFF000000u | ((u32)vdp_lv[b] << 16) | ((u32)vdp_lv[g] << 8) | vdp_lv[r]; }
static void cram_set(int i, u16 v) {
    int r = (v >> 1) & 7, g = (v >> 5) & 7, b = (v >> 9) & 7;
    vdp.cram[i] = v & 0xEEE;
    vdp.rgb[0][i] = mkrgb(r * 2, g * 2, b * 2); vdp.rgb[1][i] = mkrgb(r, g, b); vdp.rgb[2][i] = mkrgb(r + 7, g + 7, b + 7);
}
static void vdp_irq(void) {
    cpu.irq = (vdp.vint && (vdp.reg[1] & 0x20)) ? 6 : (vdp.hint && (vdp.reg[0] & 0x10)) ? 4 : 0;
}
static inline int vb_line(int l) { return l >= 224 && l != 261; }   /* строка 261 уже готовит спрайты первой: гашения нет */
static inline int vdp_blank(void) { return vb_line(vdp.vc) || !(vdp.reg[1] & 0x40); }

static void vram_put16(u32 a, u16 v) {
    if (a & 1) v = (u16)((v >> 8) | (v << 8));
    a &= 0xFFFE; vdp.vram[a] = (u8)(v >> 8); vdp.vram[a + 1] = (u8)v;
}
static void vdp_store(u16 v) {
    switch (vdp.code & 15) {
    case 1: vram_put16(vdp.addr, v); break;
    case 3: cram_set((vdp.addr >> 1) & 63, v); break;
    case 5: vdp.vsram[(vdp.addr >> 1) & 63] = v & 0x7FF; break;
    }
    vdp.addr = (vdp.addr + vdp.reg[15]) & 0xFFFF;
}
/* Время на передачу n единиц (байт VRAM или слов CRAM/VSRAM): в гашении 205 за строку, при показе 18. */
static s64 dma_time(s64 now, u32 n, int in_blank_rate, int in_act_rate) {
    /* отсчёт от конца показа: там шагает счётчик строк и начинается гашение */
    s64 fs = md_line_start + (vdp.vc == vdp.line ? -690 : 2730); int ln = vdp.vc; s64 pos = now - fs / 7, t = 0;
    while (n) {
        int blank = vb_line(ln) || !(vdp.reg[1] & 0x40), rate = blank ? in_blank_rate : in_act_rate;
        s64 left = 488 - pos; u32 can;
        if (left <= 0) { pos -= 488; ln = (ln + 1) % 262; continue; }
        can = (u32)(left * rate / 488); if (can < 1) can = 1;
        if (!blank) vdp.dma_lines_over++;
        if (can >= n) { t += (s64)n * 488 / rate; n = 0; } else { n -= can; t += left; pos = 0; ln = (ln + 1) % 262; }
    }
    return t;
}
static void vdp_dma_go(void) {
    u32 len = vdp.reg[19] | (vdp.reg[20] << 8), i; int mode = vdp.reg[23] >> 6;
    if (!len) len = 0x10000;
    if (mode < 2) {
        u32 src = (u32)(vdp.reg[21] | (vdp.reg[22] << 8)), hi = (u32)(vdp.reg[23] & 0x7F) << 17;
        int vr = (vdp.code & 15) == 1;
        for (i = 0; i < len; i++) { vdp_store(dma_r16(hi | (src << 1))); src = (src + 1) & 0xFFFF; }
        vdp.reg[21] = (u8)src; vdp.reg[22] = (u8)(src >> 8);
        vdp.dma_bytes_frame += len * 2;
        { s64 t = dma_time(cpu.cyc, vr ? len * 2 : len, 205, 18); cpu.cyc += t; md_dma_stall = cpu.cyc; }
    } else { /* копирование VRAM → VRAM */
        u32 src = (u32)(vdp.reg[21] | (vdp.reg[22] << 8));
        for (i = 0; i < len; i++) { vdp.vram[vdp.addr & 0xFFFF] = vdp.vram[src & 0xFFFF]; src++; vdp.addr = (vdp.addr + vdp.reg[15]) & 0xFFFF; }
        vdp.dma_end = cpu.cyc + dma_time(cpu.cyc, len, 102, 9);
    }
    vdp.reg[19] = vdp.reg[20] = 0; vdp.code &= 0x1F;
}
static void vdp_w_data(u16 v) {
    vdp.pend = 0;
    /* FIFO на 4 слова: при показе кадра процессор ждёт */
    { s64 per = vdp_blank() ? 5 : ((vdp.code & 15) == 1 ? 54 : 27), now = cpu.cyc;
      if (vdp.fifo_end < now) vdp.fifo_end = now;
      vdp.fifo_end += per; if (vdp.fifo_end - now > 4 * per) cpu.cyc = vdp.fifo_end - 4 * per; }
    if (vdp.fill && (vdp.code & 0x20)) {
        u32 len = vdp.reg[19] | (vdp.reg[20] << 8), i; if (!len) len = 0x10000;
        vdp.fill = 0; vdp_store(v);
        for (i = 0; i < len; i++) { vdp.vram[(vdp.addr ^ 1) & 0xFFFF] = (u8)(v >> 8); vdp.addr = (vdp.addr + vdp.reg[15]) & 0xFFFF; }
        vdp.dma_end = cpu.cyc + dma_time(cpu.cyc, len, 204, 17);
        vdp.reg[19] = vdp.reg[20] = 0; vdp.code &= 0x1F;
        return;
    }
    vdp_store(v);
}
static u16 vdp_r_data(void) {
    u16 r = 0; vdp.pend = 0;
    switch (vdp.code & 15) {
    case 0: r = (u16)((vdp.vram[vdp.addr & 0xFFFE] << 8) | vdp.vram[(vdp.addr & 0xFFFE) + 1]); break;
    case 8: r = vdp.cram[(vdp.addr >> 1) & 63]; break;
    case 4: r = vdp.vsram[(vdp.addr >> 1) & 63]; break;
    }
    vdp.addr = (vdp.addr + vdp.reg[15]) & 0xFFFF; return r;
}
static void line_cut(void);
static void vdp_w_ctrl(u16 w) {
    if (!vdp.pend && (w & 0xC000) == 0x8000) {
        int r = (w >> 8) & 31, sw = r == 1 && ((vdp.reg[1] ^ w) & 0x40); vdp.reg[r] = (u8)w; vdp.code &= 0x3C;
        if (r == 0 || r == 1) vdp_irq();
        if (sw) line_cut();
        if (r == 30) md_dbg_char((char)w);      /* отладочный вывод: регистр 30 на железе не существует */
        return;
    }
    if (!vdp.pend) { vdp.addr = (vdp.addr & 0xC000) | (w & 0x3FFF); vdp.code = (u8)((vdp.code & 0x3C) | (w >> 14)); vdp.pend = 1; return; }
    vdp.pend = 0; vdp.addr = (vdp.addr & 0x3FFF) | ((u32)(w & 3) << 14); vdp.code = (u8)((vdp.code & 3) | ((w >> 2) & 0x3C));
    if ((vdp.code & 0x20) && (vdp.reg[1] & 0x10)) { if ((vdp.reg[23] >> 6) == 2) vdp.fill = 1; else vdp_dma_go(); }
}
static u16 vdp_status(void) {
    s64 pos = cpu.cyc - md_line_start / 7; u16 s = 0x3400;
    vdp.pend = 0;
    if (vdp.fifo_end <= cpu.cyc) s |= 0x200;
    if (vdp.vint) s |= 0x80;
    if (vdp.sovr) s |= 0x40; if (vdp.scol) s |= 0x20;
    if (vdp_blank()) s |= 8;
    if (pos >= 390 && pos < 474) s |= 4;
    if (vdp.dma_end > cpu.cyc) s |= 2;
    vdp.sovr = vdp.scol = 0; return s;
}
static u16 vdp_hv(void) {
    int v = vdp.vc; s64 pos = cpu.cyc - md_line_start / 7; int h = (int)(pos * 211 / 488);
    if (v > 0xEA) v -= 6; if (h > 0xB6) h += 0xE4 - 0xB7;
    return (u16)(((v & 0xFF) << 8) | (h & 0xFF));
}

/* ---- отрисовка строки ---- буферы: биты 0-3 цвет, 4-5 палитра, 6 приоритет */
static void plane_line(u8 *out, int line, u32 nt, u32 hs, int plane) {
    static const u8 szt[4] = {32, 64, 64, 128};
    int w = szt[vdp.reg[16] & 3], h = szt[(vdp.reg[16] >> 4) & 3], pw = w * 8, col, full = !(vdp.reg[11] & 4);
    int fine = (int)(hs & 15);
    for (col = -1; col < 20; col++) {
        int x0 = col * 16 + fine, vs, py, k;
        if (x0 >= 320 || (col < 0 && !fine)) continue;
        vs = vdp.vsram[(full ? 0 : (col < 0 ? 0 : col)) * 2 + plane] & 0x3FF;
        py = (line + vs) & (h * 8 - 1);
        for (k = 0; k < 2; k++) {
            int sx = x0 + k * 8, px = ((sx - (int)hs) & (pw - 1)) >> 3, i; u32 na = (nt + (u32)((py >> 3) * w + px) * 2) & 0xFFFF;
            u32 e = (u32)(vdp.vram[na] << 8) | vdp.vram[na + 1], ta, bits; int fy = py & 7; u8 at;
            if (sx <= -8 || sx >= 320) continue;
            if (e & 0x1000) fy ^= 7;
            ta = ((e & 0x7FF) * 32 + (u32)fy * 4) & 0xFFFF;
            bits = ((u32)vdp.vram[ta] << 24) | ((u32)vdp.vram[ta + 1] << 16) | ((u32)vdp.vram[ta + 2] << 8) | vdp.vram[ta + 3];
            at = (u8)(((e >> 9) & 0x30) | ((e >> 9) & 0x40));
            if (sx >= 0 && sx <= 312) {
                u8 *o = out + sx;
                if (e & 0x800) for (i = 0; i < 8; i++) { o[i] = (u8)(at | (bits & 15)); bits >>= 4; }
                else for (i = 7; i >= 0; i--) { o[i] = (u8)(at | (bits & 15)); bits >>= 4; }
            } else for (i = 0; i < 8; i++) {
                int x = sx + i, sh = (e & 0x800) ? i * 4 : 28 - i * 4;
                if (x >= 0 && x < 320) out[x] = (u8)(at | ((bits >> sh) & 15));
            }
        }
    }
}
static void window_line(u8 *out, int line) {
    int wv = (vdp.reg[18] & 31) * 8, down = vdp.reg[18] & 0x80, wh = (vdp.reg[17] & 31) * 16, right = vdp.reg[17] & 0x80, x0, x1, x;
    if (down ? line >= wv : line < wv) { x0 = 0; x1 = 320; }
    else if (right) { x0 = wh > 320 ? 320 : wh; x1 = 320; } else { x0 = 0; x1 = wh > 320 ? 320 : wh; }
    if (x0 >= x1) return;
    {
        u32 nt = (u32)(vdp.reg[3] & 0x3C) << 10;
        for (x = x0; x < x1; x += 8) {
            u32 na = (nt + (u32)((line >> 3) * 64 + (x >> 3)) * 2) & 0xFFFF, e = (u32)(vdp.vram[na] << 8) | vdp.vram[na + 1], ta, bits; int fy = line & 7, i; u8 at;
            if (e & 0x1000) fy ^= 7;
            ta = ((e & 0x7FF) * 32 + (u32)fy * 4) & 0xFFFF;
            bits = ((u32)vdp.vram[ta] << 24) | ((u32)vdp.vram[ta + 1] << 16) | ((u32)vdp.vram[ta + 2] << 8) | vdp.vram[ta + 3];
            at = (u8)(((e >> 9) & 0x30) | ((e >> 9) & 0x40));
            if (e & 0x800) for (i = 0; i < 8; i++) { out[x + i] = (u8)(at | (bits & 15)); bits >>= 4; }
            else for (i = 7; i >= 0; i--) { out[x + i] = (u8)(at | (bits & 15)); bits >>= 4; }
        }
    }
}
static void sprite_line(u8 *out, int line) {
    u32 sat = (u32)(vdp.reg[5] & 0x7E) << 9; int link = 0, total = 0, n = 0, px = 0, seen = 0, masked = 0;
    do {
        const u8 *s = &vdp.vram[(sat + (u32)link * 8) & 0xFFFF];
        int y = (((s[0] & 3) << 8) | s[1]) - 128, h = ((s[2] & 3) + 1) * 8, w = ((s[2] >> 2) & 3) + 1, next = s[3] & 0x7F;
        if (line >= y && line < y + h) {
            int x = ((s[6] & 1) << 8) | s[7], c, row = line - y; u32 e = (u32)(s[4] << 8) | s[5], tile = e & 0x7FF; u8 at = (u8)(((e >> 9) & 0x30) | ((e >> 9) & 0x40) | 0x80);
            if (++n > 20) { vdp.sovr = 1; break; }
            if (x == 0) { if (seen || vdp.ovr_prev) masked = 1; } else seen = 1;
            if (e & 0x1000) row = h - 1 - row;
            for (c = 0; c < w; c++) {
                int cc = (e & 0x800) ? w - 1 - c : c, sx = x - 128 + c * 8, i; u32 ta, bits;
                if (px >= 320) { vdp.sovr = 1; vdp.ovr_prev = 1; return; }
                px += 8;
                if (masked || sx <= -8 || sx >= 320) continue;
                ta = ((tile + (u32)(cc * (h >> 3) + (row >> 3))) * 32 + (u32)(row & 7) * 4) & 0xFFFF;
                bits = ((u32)vdp.vram[ta] << 24) | ((u32)vdp.vram[ta + 1] << 16) | ((u32)vdp.vram[ta + 2] << 8) | vdp.vram[ta + 3];
                if (!bits) continue;
                for (i = 0; i < 8; i++) {
                    int xx = sx + i, col = (e & 0x800) ? (int)((bits >> (i * 4)) & 15) : (int)((bits >> (28 - i * 4)) & 15);
                    if (!col || xx < 0 || xx >= 320) continue;
                    if (out[xx]) vdp.scol = 1; else out[xx] = (u8)(at | col);
                }
            }
        }
        link = next;
    } while (link && ++total < 80);
    if ((u32)n > vdp.spr_max_line) vdp.spr_max_line = (u32)n;
    vdp.ovr_prev = 0;
}
static void render_line(int line) {
    u8 la[336], lb[336], ls[336]; u32 *o = fb + line * 320, hsa = (u32)(vdp.reg[13] & 0x3F) << 10, hs_a, hs_b, off; int x; u32 bg = vdp.reg[7] & 0x3F;
    if (!(vdp.reg[1] & 0x40)) { for (x = 0; x < 320; x++) o[x] = vdp.rgb[0][bg]; return; }
    switch (vdp.reg[11] & 3) { case 0: off = 0; break; case 1: off = (u32)(line & 7) * 4; break; case 2: off = (u32)(line & ~7) * 4; break; default: off = (u32)line * 4; }
    hs_a = (((u32)vdp.vram[(hsa + off) & 0xFFFF] << 8) | vdp.vram[(hsa + off + 1) & 0xFFFF]) & 0x3FF;
    hs_b = (((u32)vdp.vram[(hsa + off + 2) & 0xFFFF] << 8) | vdp.vram[(hsa + off + 3) & 0xFFFF]) & 0x3FF;
    memset(ls, 0, sizeof ls);
    plane_line(lb, line, (u32)(vdp.reg[4] & 7) << 13, hs_b, 1);
    plane_line(la, line, (u32)(vdp.reg[2] & 0x38) << 10, hs_a, 0);
    window_line(la, line);
    sprite_line(ls, line);
    if (!(vdp.reg[12] & 8)) {
        const u32 *pal = vdp.rgb[0];
        for (x = 0; x < 320; x++) {
            u32 a = la[x], b = lb[x], s = ls[x], c = bg;
            if ((s & 0x4F) > 0x40) c = s; else if ((a & 0x4F) > 0x40) c = a; else if ((b & 0x4F) > 0x40) c = b;
            else if (s & 15) c = s; else if (a & 15) c = a; else if (b & 15) c = b;
            o[x] = pal[c & 0x3F];
        }
    } else for (x = 0; x < 320; x++) {
        u32 a = la[x], b = lb[x], s = ls[x], c, u; int in = ((a | b) & 0x40) ? 0 : 1, vis;
        /* что под спрайтом */
        if ((a & 0x4F) > 0x40) u = a; else if ((b & 0x4F) > 0x40) u = b; else if (a & 15) u = a; else if (b & 15) u = b; else u = bg;
        vis = (s & 15) && ((s & 0x40) || !((u & 0x40) && (u & 15) && u != bg));
        c = u;
        if (vis) {
            if ((s & 0x3F) == 0x3E) in = in ? 0 : 2;
            else if ((s & 0x3F) == 0x3F) in = 1;
            else { c = s; if ((s & 0x40) || (s & 15) == 14) in = 0; }
        }
        o[x] = vdp.rgb[in][c & 0x3F];
    }
    if (vdp.reg[0] & 0x20) for (x = 0; x < 8; x++) o[x] = vdp.rgb[0][bg];
}
/* Показ погасили или зажгли посреди строки: левая часть уже нарисована лучом, правая идёт по-новому. */
static void line_cut(void) {
    s64 t = cpu.cyc * 7 - md_line_start - 170; int x, x0; u32 keep[320], *o = fb + vdp.line * 320;
    if (vdp.line >= 224 || t >= 2560) return;
    x0 = t <= 0 ? 0 : (int)(t / 8) + 16; if (x0 > 320) x0 = 320;
    memcpy(keep, o, sizeof keep); render_line(vdp.line); for (x = 0; x < x0; x++) o[x] = keep[x];
}
static void vdp_reset(void) { int i; memset(&vdp, 0, sizeof vdp); for (i = 0; i < 64; i++) cram_set(i, 0); }
