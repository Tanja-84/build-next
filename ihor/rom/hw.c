/* hw.c — низкоуровневый слой: VDP, DMA, VBlank, палитры, пады и мышь, шина Z80, SRAM. */
#include "hw.h"
#include "snd.h"

volatile u16 vbl_count;
void (*vbl_hook)(void);
static void hint_nop(void) {}
void (*hint_fn)(void) = hint_nop;
SprEnt sat[80]; u16 sat_n;
s16 scr_ax, scr_ay, scr_bx, scr_by;
u8 hs_mode; u16 hs_lines[224 * 2];
u16 pal_cur[64], pal_dst[64]; u8 pal_dirty;
static u16 pal_step, pal_wait, pal_every;
static volatile u8 frame_ready;
static u8 reg1 = 0x34;
u32 rnd_state = 0x1D2C3B4A;

typedef struct { const void *src; u16 dst, words; } DmaJob;   /* старший бит words — столбец таблицы имён (шаг 128) */
#define DMAQ 96
static DmaJob dmaq[DMAQ]; static u16 dmaq_n, dmaq_words;
#define DMA_BUDGET 3250          /* слов за VBlank: 38 строк по 205 байт минус накладные */
static u16 arena[DMA_ARENA]; static u16 arena_n;
u8 pal_split; u16 pal_panel[64];  /* вторая палитра: нижняя панель, включается по HInt */

/* ---------- DMA ---------- */
#ifndef HOST
static u16 dma_lo;
static void dma_start(const void *srcp, u32 cmd, u16 words) {
    u32 src = (u32)srcp >> 1;
    vdp_ctrl32(0x94009300u | ((u32)(words & 0xFF00) << 8) | (words & 0xFF));
    vdp_ctrl32(0x96009500u | ((src & 0xFF00) << 8) | (src & 0xFF));
    vdp_ctrl((u16)(0x9700 | ((src >> 16) & 0x7F)));
    vdp_ctrl((u16)(cmd >> 16));
    dma_lo = (u16)(cmd | 0x80); vdp_ctrl(dma_lo);      /* последнее слово — из RAM, как требует Sega */
}
static void dma_any(const void *srcp, u32 dst, u16 words, int cram) {
    u32 s = (u32)srcp;
    while (words) {                                      /* источник не должен пересекать границу 128 КБ */
        u32 room = (0x20000u - (s & 0x1FFFF)) >> 1; u16 n = words > room ? (u16)room : words;
        dma_start((const void *)s, cram ? CMD_CRAM_W(dst) : CMD_VRAM_W(dst), n);
        s += (u32)n * 2; dst += cram ? n : (u32)n * 2; words -= n;
    }
}
#else
void host_dma(const u16 *src, u32 cmd, u16 words);
static void dma_any(const void *srcp, u32 dst, u16 words, int cram) { if (words) host_dma((const u16 *)srcp, cram ? CMD_CRAM_W(dst) : CMD_VRAM_W(dst), words); }
#endif

void dma_push(const void *src, u16 vram, u16 words) {
    if (dmaq_n < DMAQ) { DmaJob *j = &dmaq[dmaq_n++]; j->src = src; j->dst = vram; j->words = words; dmaq_words += words; }
}
void dma_push_col(const void *src, u16 vram, u16 words) {
    if (dmaq_n < DMAQ) { DmaJob *j = &dmaq[dmaq_n++]; j->src = src; j->dst = vram; j->words = (u16)(words | 0x8000); dmaq_words += words; }
}
u16 dma_room(void) { return (dmaq_n >= DMAQ - 4 || dmaq_words >= DMA_BUDGET) ? 0 : (u16)(DMA_BUDGET - dmaq_words); }
u16 *dma_alloc(u16 words) { u16 *p; if (arena_n + words > DMA_ARENA) return NULL; p = &arena[arena_n]; arena_n += words; return p; }
void dma_now(const void *src, u16 vram, u16 words) { u16 s = irq_save(); dma_any(src, vram, words, 0); irq_restore(s); }
void vram_fill(u16 vram, u16 val, u16 words) {
    u16 s = irq_save(); u32 v = ((u32)val << 16) | val; u16 n = words >> 1;
    vdp_ctrl32(CMD_VRAM_W(vram)); while (n--) vdp_data32(v); if (words & 1) vdp_data(val);
    irq_restore(s);
}
void plane_put(u16 plane, u16 x, u16 y, u16 v) {
    u16 s = irq_save(); vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + (x & 63) * 2)); vdp_data(v); irq_restore(s);
}
void plane_rect(u16 plane, u16 x, u16 y, u16 w, u16 h, u16 v) {
    while (h--) { u16 s = irq_save(), n = w; vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + x * 2)); while (n--) vdp_data(v); irq_restore(s); y++; }
}
void plane_map(u16 plane, u16 x, u16 y, u16 w, u16 h, const u16 *map, u16 base) {
    while (h--) { u16 s = irq_save(), n = w; vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + x * 2)); while (n--) vdp_data((u16)(*map++ + base)); irq_restore(s); y++; }
}

/* ---------- экран ---------- */
void display_on(void)  { u16 s = irq_save(); reg1 = 0x74; vdp_ctrl(0x8174); irq_restore(s); }
void display_off(void) { u16 s = irq_save(); reg1 = 0x34; vdp_ctrl(0x8134); irq_restore(s); }
#ifndef HOST
static u16 split_src[3];
void split_hint(void) {                                    /* строка 159: погасить экран, сменить 64 цвета, у края строки зажечь */
    volatile u16 *c = (volatile u16 *)0xC00004;
    *c = 0x8134; *(volatile u32 *)c = 0x94009340u; *c = split_src[0]; *c = split_src[1]; *c = split_src[2]; *(volatile u32 *)c = 0xC0000080u; while (!(*c & 4)) {} *c = 0x8174;
}
static void split_prep(void) { u32 s = (u32)pal_panel >> 1; split_src[0] = (u16)(0x9500 | (s & 0xFF)); split_src[1] = (u16)(0x9600 | ((s >> 8) & 0xFF)); split_src[2] = (u16)(0x9700 | ((s >> 16) & 0x7F)); }
#else
void split_hint(void) { host_dma(pal_panel, CMD_CRAM_W(0), 64); }
static void split_prep(void) {}
#endif
void split_on(u8 line) { split_prep(); pal_split = 1; hint_on(line, split_hint); }
void split_off(void) { pal_split = 0; hint_off(); }
void sh_mode(int on) { u16 s = irq_save(); vdp_ctrl(on ? 0x8C89 : 0x8C81); irq_restore(s); }
void hint_off(void) { u16 s = irq_save(); vdp_ctrl(0x8004); vdp_ctrl(0x8AFF); hint_fn = hint_nop; irq_restore(s); }
void hint_on(u8 line, void (*fn)(void)) { u16 s = irq_save(); hint_fn = fn; vdp_ctrl((u16)(0x8A00 | line)); vdp_ctrl(0x8014); irq_restore(s); }

void vint_c(void) {
    vbl_count++;
    if (frame_ready) {
        u16 i;
        dma_any(sat, VRAM_SAT, (u16)((sat_n ? sat_n : 1) * 4), 0);
        for (i = 0; i < dmaq_n; i++) {
            const DmaJob *j = &dmaq[i];
            if (j->words & 0x8000) { vdp_ctrl(0x8F80); dma_any(j->src, j->dst, j->words & 0x7FFF, 0); vdp_ctrl(0x8F02); }
            else dma_any(j->src, j->dst, j->words, 0);
        }
        dmaq_n = 0; dmaq_words = 0; arena_n = 0;
        if (pal_dirty) { dma_any(pal_cur, 0, 64, 1); pal_dirty = 0; }
        vdp_ctrl32(CMD_VSRAM_W(0)); vdp_data((u16)scr_ay); vdp_data((u16)scr_by);
        if (hs_mode) dma_any(hs_lines, VRAM_HSCROLL, 448, 0);
        else { vdp_ctrl32(CMD_VRAM_W(VRAM_HSCROLL)); vdp_data((u16)-scr_ax); vdp_data((u16)-scr_bx); }
        frame_ready = 0;
    }
    if (pal_split) dma_any(pal_cur, 0, 64, 1);           /* верх кадра снова в своей палитре, даже если кадр опоздал */
    if (vbl_hook) vbl_hook();
    snd_tick();
    input_poll();
}

static void pal_tick(void) {
    u16 i, ch = 0;
    if (!pal_step) return;
    if (pal_wait) { pal_wait--; return; }
    pal_wait = pal_every;
    for (i = 0; i < 64; i++) {
        u16 a = pal_cur[i], b = pal_dst[i];
        if (a == b) continue;
        ch = 1;
        if ((a & 0x00E) < (b & 0x00E)) a += 0x002; else if ((a & 0x00E) > (b & 0x00E)) a -= 0x002;
        if ((a & 0x0E0) < (b & 0x0E0)) a += 0x020; else if ((a & 0x0E0) > (b & 0x0E0)) a -= 0x020;
        if ((a & 0xE00) < (b & 0xE00)) a += 0x200; else if ((a & 0xE00) > (b & 0xE00)) a -= 0x200;
        pal_cur[i] = a;
    }
    if (ch) pal_dirty = 1; else pal_step = 0;
}
void pal_set(u16 line, const u16 *c) { copy_words(&pal_dst[line * 16], c, 16); }
void pal_now(void) { copy_words(pal_cur, pal_dst, 64); pal_dirty = 1; pal_step = 0; }
void pal_fade(u16 frames) { pal_step = 1; pal_every = (u16)(frames / 7); pal_wait = 0; }
void pal_black(void) { fill_words(pal_dst, 0, 64); }
int pal_busy(void) { return pal_step; }

void frame_end(void) {
    if (!sat_n) { sat[0].y = 0; sat[0].size = 0; sat[0].attr = 0; sat[0].x = 0; }
    else sat[sat_n - 1].size &= 0xFF00;
    pal_tick();
    frame_ready = 1;
#ifndef HOST
    { extern void idle_wait(volatile u8 *f); idle_wait(&frame_ready); }
#else
    { void host_wait(void); while (frame_ready) host_wait(); }
#endif
}
void frames_wait(u16 n) { while (n--) frame_end(); }

/* ---------- ввод ---------- */
u16 pad_held, pad_down, pad_up;
s16 mouse_dx, mouse_dy; u8 mouse_held, mouse_down, mouse_up, mouse_on;
#ifndef HOST
#define IOP ((volatile u8 *)0xA10003)
#define IOC ((volatile u8 *)0xA10009)
INLINE void io_wait(void) { __asm__ volatile("nop\n\tnop\n\tnop\n\tnop"); }
static int port_is_mouse(u16 p) {
    u8 v; IOC[p] = 0x60; IOP[p] = 0x60; io_wait(); v = IOP[p]; return (v & 15) == 0;
}
static u16 pad6(u16 p) {
    volatile u8 *d = &IOP[p]; u16 a, b, c, r;
    IOC[p] = 0x40;
    *d = 0x40; io_wait(); a = *d;
    *d = 0x00; io_wait(); b = *d;
    *d = 0x40; io_wait(); *d = 0x00; io_wait(); *d = 0x40; io_wait(); *d = 0x00; io_wait(); c = *d;
    r = (u16)((a & 0x3F) | ((b & 0x30) << 2) | 0xF00);
    *d = 0x40; io_wait();
    if ((c & 15) == 0) { u8 e = *d; r = (u16)((r & 0xFF) | ((e & 15) << 8)); }
    *d = 0x00; io_wait(); *d = 0x40;
    return (u16)(~r & 0xFFF);
}
static int mouse_get(u16 p, u8 *n) {
    volatile u8 *d = &IOP[p]; u16 i, tr = 0x20;
    IOC[p] = 0x60; *d = 0x60; io_wait();
    for (i = 0; i < 9; i++) {
        u16 t = 200;
        *d = (u8)tr; io_wait();
        while (((*d & 0x10) != 0) != (tr != 0)) if (!--t) { *d = 0x60; return 0; }
        io_wait(); n[i] = *d & 15; tr ^= 0x20;
    }
    *d = 0x60; return n[0] == 0xB && n[1] == 0xF;
}
#else
u16 host_pad(void); int host_mouse(s16 *dx, s16 *dy, u8 *b);
#endif
void input_poll(void) {
    u16 k = 0; s16 dx = 0, dy = 0; u8 b = 0, got = 0;
#ifndef HOST
    u16 p;
    for (p = 0; p < 4; p += 2) {
        if (port_is_mouse(p)) {
            u8 n[9];
            if (mouse_get(p, n)) {
                dx = (s16)((n[5] << 4) | n[6]); if (n[3] & 1) dx -= 256;
                dy = (s16)((n[7] << 4) | n[8]); if (n[3] & 2) dy -= 256;
                dy = -dy; b = n[4]; got = 1;
            }
        } else k |= pad6(p);
    }
#else
    k = host_pad(); got = (u8)host_mouse(&dx, &dy, &b);
#endif
    pad_down |= (u16)(k & ~pad_held); pad_up |= (u16)(~k & pad_held); pad_held = k;
    mouse_dx += dx; mouse_dy += dy; mouse_on = got;
    mouse_down |= (u8)(b & ~mouse_held); mouse_up |= (u8)(~b & mouse_held); mouse_held = b;
    rnd_state += (u32)k * 0x101u + (u32)(u16)dx + 0x9E37u;
}

/* ---------- Z80 ---------- */
#ifndef HOST
#define ZRAM ((volatile u8 *)0xA00000)
#define Z_BUSREQ (*(volatile u16 *)0xA11100)
#define Z_RESET  (*(volatile u16 *)0xA11200)
static void z80_take(void) { Z_BUSREQ = 0x100; while (Z_BUSREQ & 0x100) {} }
static void z80_give(void) { Z_BUSREQ = 0; }
void z80_load(const u8 *drv, u16 n) {
    u16 i; Z_BUSREQ = 0x100; Z_RESET = 0x100; while (Z_BUSREQ & 0x100) {}
    for (i = 0; i < 0x2000; i++) ZRAM[i] = i < n ? drv[i] : 0;
    Z_RESET = 0; for (i = 0; i < 40; i++) io_wait();
    Z_RESET = 0x100; Z_BUSREQ = 0;
    for (i = 0; i < 2000; i++) { u8 r; z80_take(); r = ZRAM[0x602]; z80_give(); if (r) break; }
}
void z80_kit(const u8 *kit, u16 n) { u16 i, s = irq_save(); z80_take(); for (i = 0; i < n; i++) ZRAM[0x700 + i] = kit[i]; z80_give(); irq_restore(s); }
static u8 z_wr;
void z80_cmds(const u8 *c, u16 n) {
    while (n) { /* пачками до 12 команд: Z80 стоит не дольше отсчёта-двух */
        u16 k = n > 12 ? 12 : n, room, i, t = 400; volatile u8 *q;
        for (;;) {
            z80_take(); room = (u8)(ZRAM[0x601] - z_wr - 4); room >>= 2;
            if (room >= k || !--t) break;
            z80_give(); for (i = 0; i < 60; i++) io_wait();
        }
        q = &ZRAM[0x400];
        for (i = 0; i < k; i++) { q[z_wr] = c[0]; q[z_wr + 1] = c[1]; q[z_wr + 2] = c[2]; q[z_wr + 3] = c[3]; z_wr += 4; c += 4; }
        ZRAM[0x600] = z_wr;
        z80_give(); n -= k;
        if (n) for (i = 0; i < 30; i++) io_wait();
    }
}
#else
void host_z80_load(const u8 *d, u16 n); void host_z80_kit(const u8 *d, u16 n); void host_z80_cmds(const u8 *c, u16 n);
void z80_load(const u8 *d, u16 n) { host_z80_load(d, n); } void z80_kit(const u8 *d, u16 n) { host_z80_kit(d, n); } void z80_cmds(const u8 *c, u16 n) { host_z80_cmds(c, n); }
#endif

/* ---------- SRAM: 8 КБ на нечётных адресах, окно включается на время обращения ---------- */
#ifndef HOST
void sram_read(u16 off, u8 *d, u16 n) { u16 s = irq_save(); volatile u8 *p = (volatile u8 *)0x200001 + (u32)off * 2; *(volatile u8 *)0xA130F1 = 1; while (n--) { *d++ = *p; p += 2; } *(volatile u8 *)0xA130F1 = 0; irq_restore(s); }
void sram_write(u16 off, const u8 *d, u16 n) { u16 s = irq_save(); volatile u8 *p = (volatile u8 *)0x200001 + (u32)off * 2; *(volatile u8 *)0xA130F1 = 1; while (n--) { *p = *d++; p += 2; } *(volatile u8 *)0xA130F1 = 0; irq_restore(s); }
#else
u8 *host_sram(void);
void sram_read(u16 off, u8 *d, u16 n) { memcpy(d, host_sram() + off, n); } void sram_write(u16 off, const u8 *s, u16 n) { memcpy(host_sram() + off, s, n); }
#endif

/* ---------- прочее ---------- */
u16 rnd(void) { /* xorshift 16 бит + счётчик Вейля */
    u16 x = (u16)rnd_state, w = (u16)(rnd_state >> 16);
    x ^= (u16)(x << 7); x ^= (u16)(x >> 9); x ^= (u16)(x << 8); if (!x) x = 0x5A5A; w += 0x9E37;
    rnd_state = ((u32)w << 16) | x; return (u16)(x + w);
}
#ifdef DEBUG
void kputs(const char *s) { while (*s) vdp_ctrl((u16)(0x9E00 | (u8)*s++)); }
void kputn(s32 v) { char b[12]; u16 i = 11; u32 u = v < 0 ? (u32)-v : (u32)v; b[11] = 0; do { b[--i] = (char)('0' + u % 10); u /= 10; } while (u); if (v < 0) b[--i] = '-'; kputs(b + i); }
#else
void kputs(const char *s) { (void)s; } void kputn(s32 v) { (void)v; }
#endif

void hw_init(void) {
    static const u16 regs[] = {0x8004, 0x8134, 0x8230, 0x8334, 0x8407, 0x857A, 0x8600, 0x8700, 0x8800, 0x8900, 0x8AFF, 0x8B00, 0x8C81, 0x8D3C, 0x8E00, 0x8F02, 0x9001, 0x9100, 0x9200};
    u16 i;
    for (i = 0; i < ARRLEN(regs); i++) vdp_ctrl(regs[i]);
    hint_fn = hint_nop;
    vram_fill(0, 0, 0x7FFF); vdp_data(0);
    vdp_ctrl32(CMD_CRAM_W(0)); for (i = 0; i < 64; i++) vdp_data(0);
    vdp_ctrl32(CMD_VSRAM_W(0)); for (i = 0; i < 40; i++) vdp_data(0);
    psg_out(0x9F); psg_out(0xBF); psg_out(0xDF); psg_out(0xFF);
}
