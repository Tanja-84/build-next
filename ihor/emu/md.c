/* md.c — шина, порты, расписание кадра и звук. Ядра подключены сюда же (одна единица трансляции). */
#include "md.h"
#include <string.h>
#ifdef MD_NATIVE
#include <stdio.h>
#endif

#define ROM_MAX 0x400000
static u16 rom[ROM_MAX / 2]; static u32 rom_size;
static u16 ram[0x8000];
static u8 zram[0x2000], sram[0x4000]; static int sram_map, sram_dirt;
static u16 zbank; static int z_run, z_busreq, z_reset_line;
static u16 zbank_reg;
static s64 md_time, md_line_start, md_dma_stall;   /* MCLK; dma_stall — в тактах 68000 */
static int md_zwait = 11;                         /* столько тактов 68000 ждёт, пока Z80 читает ПЗУ через своё окно */
static int md_oc = 100;

static u32 bus_r8(u32 a); static u32 bus_r16(u32 a); static void bus_w8(u32 a, u32 v); static void bus_w16(u32 a, u32 v);
static void bus_irq_ack(u32 lvl); static u16 dma_r16(u32 a); static void md_dbg_char(char c);
static u8 zbus_r(u16 a); static void zbus_w(u16 a, u8 v);

#include "m68k.inc"
#include "z80.inc"
static u32 md_mute;                                    /* биты каналов, заглушённых стендом: 0..5 FM, 6..9 PSG */
#include "ym2612.inc"
#include "psg.inc"
#include "vdp.inc"

#ifdef MD_PROFILE
u32 md_prof[ROM_MAX / 2]; static u32 md_sp_min = 0xFFFFFF;      /* счётчик тактов по адресам; самое глубокое дно стека */
#endif

/* ---------- звук ---------- */
#define ABUF 8192
static s16 abuf[ABUF * 2]; static u32 a_w, a_r;
static s64 ym_time, psg_time; static u32 a_rate = 48000; static u32 a_frac; static int a_pl, a_pr;
static s32 lp_l, lp_r, dc_l, dc_r;
static u32 md_unmapped, md_un_a, md_un_pc, md_un_st[16];
static void unmapped(u32 a);

static void audio_sync(s64 t) {
    while (ym_time < t) {
        int l, r, ps = 0, n = 0, ol, or_;
        ym_sample(&l, &r); ym_time += 1008;
        while (psg_time < ym_time) { ps += psg_sample(); n++; psg_time += 240; }
        if (n) ps /= n;
        l = (l * 21 >> 1) + ps * 2; r = (r * 21 >> 1) + ps * 2;   /* баланс FM:PSG как у Model 1, сверен с Genesis Plus GX */
        /* RC-фильтр выхода (~3.4 кГц, первый порядок) в Q15 и срез постоянной составляющей */
        lp_l += (((l << 8) - lp_l) * 11) >> 5; lp_r += (((r << 8) - lp_r) * 11) >> 5;
        dc_l += (lp_l - dc_l) >> 11; dc_r += (lp_r - dc_r) >> 11;
        ol = (lp_l - dc_l) >> 8; or_ = (lp_r - dc_r) >> 8;
        /* 53267 Гц → частота вывода: линейная интерполяция */
        a_frac += a_rate;
        if (a_frac >= 53267) {
            u32 f; int sl, sr; a_frac -= 53267; f = a_frac * 256 / a_rate; if (f > 256) f = 256;
            sl = (a_pl * (int)f + ol * (256 - (int)f)) >> 8; sr = (a_pr * (int)f + or_ * (256 - (int)f)) >> 8;
            if (sl > 32767) sl = 32767; if (sl < -32768) sl = -32768; if (sr > 32767) sr = 32767; if (sr < -32768) sr = -32768;
            abuf[(a_w % ABUF) * 2] = (s16)sl; abuf[(a_w % ABUF) * 2 + 1] = (s16)sr; a_w++;
            if (a_w - a_r > ABUF) a_r = a_w - ABUF;
        }
        a_pl = ol; a_pr = or_;
    }
}
int md_audio(s16 *out, int max) { int n = 0; while (n < max && a_r != a_w) { out[n * 2] = abuf[(a_r % ABUF) * 2]; out[n * 2 + 1] = abuf[(a_r % ABUF) * 2 + 1]; a_r++; n++; } return n; }
void md_audio_rate(int hz) { if (hz >= 8000 && hz <= 53267) a_rate = (u32)hz; else if (hz > 53267) a_rate = 53267; }

/* ---------- Z80 ---------- */
static void z80_sync(s64 t) {
    if (z_run && !z_busreq) while (z.cyc * 15 < t) z80_step();
    else if (z.cyc * 15 < t) z.cyc = t / 15;
}
static s64 z_now(void) { return z.cyc * 15; }
static u8 zbus_r(u16 a) {
    if (a < 0x4000) return zram[a & 0x1FFF];
    if (a < 0x6000) { audio_sync(z_now()); return (u8)(ym.status | (z_now() / 7 < ym.busy_until ? 0x80 : 0)); }
    if (a >= 0x8000) {
        /* окно в память 68000: Z80 ждёт шину; во время DMA из памяти — до её конца */
        u32 ad = ((u32)zbank << 15) | (a & 0x7FFF);
        z.cyc += 3;
        if (md_dma_stall * 7 > z_now()) z.cyc = md_dma_stall * 7 / 15 + 1;
        cpu.cyc += md_zwait;
        return (u8)(ad < 0x400000 ? (rom[ad >> 1] >> ((ad & 1) ? 0 : 8)) : 0xFF);
    }
    return 0xFF;
}
static void zbus_w(u16 a, u8 v) {
    if (a < 0x4000) { zram[a & 0x1FFF] = v; return; }
    if (a < 0x6000) { audio_sync(z_now()); ym_write(a & 3, v, z_now() / 7); return; }
    if (a < 0x6100) { zbank_reg = (u16)((zbank_reg >> 1) | ((v & 1) << 8)); zbank = zbank_reg & 0x1FF; return; }
    if (a >= 0x7F00 && a < 0x8000) { audio_sync(z_now()); psg_write(v); return; }
}

/* ---------- порты: пад 3/6 кнопок и мышь Sega ---------- */
static struct { u8 data, ctrl; int buttons; int phase; s64 t; } port[2];
#ifdef MD_PROFILE
/* сверка миров (tools/xcheck/world.py): каждый раз, когда процессор проходит адрес md_trap, в журнал ложится отпечаток
 * перечисленных байтов RAM; на заходе номер md_trap_at память снимается целиком. md_poke — что сделать на заходе номер [0]:
 * записать в RAM по адресу [1] слово [2], а при адресе 0 — зажать кнопки [2]: так приказы попадают в один и тот же шаг мира */
u32 md_trap = 1, md_trap_n, md_trap_len, md_trap_at = ~0u, md_trap_log[65536]; u16 md_trap_list[65536]; u8 md_trap_ram[65536]; u32 md_poke[8192][3], md_poke_n, md_poke_i;
static void trap(void) {
    u32 h = 0x811C9DC5u, i; const u8 *m = (const u8 *)ram;
#define RB(a) m[(a) ^ 1]                                 /* слова памяти лежат в порядке хозяина */
    for (i = 0; i < md_trap_len; i++) h = (h ^ RB(md_trap_list[i])) * 0x01000193u;
    if (md_trap_n == md_trap_at) for (i = 0; i < 65536; i++) md_trap_ram[i] = RB(i);
    for (; md_poke_i < md_poke_n && md_poke[md_poke_i][0] <= md_trap_n; md_poke_i++) { const u32 *q = md_poke[md_poke_i]; if (q[1]) ram[(q[1] & 0xFFFF) >> 1] = (u16)q[2]; else port[0].buttons = (int)q[2]; }
    md_trap_log[md_trap_n++ & 65535] = h;
}
#endif
#ifdef MD_PROFILE
/* кто зовёт: время внутри подпрограммы md_watch вместе со всем, что она вызывает, — по адресам возврата; md_watch2 — то же на уровень выше */
u32 md_watch = 1, md_watch_by[ROM_MAX / 2], md_watch2[ROM_MAX / 2], md_watch_deep = 8;
static void watch(s64 now) {
    static u32 ret, ret2, sp0; static s64 t0; static int in;
#define RL(a) (((u32)ram[((a) & 0xFFFF) >> 1] << 16) | ram[(((a) + 2) & 0xFFFF) >> 1])
    if (!in) { if (cpu.pc == md_watch) { in = 1; sp0 = cpu.a[7]; ret = RL(sp0); ret2 = RL(sp0 + md_watch_deep); t0 = now; } }
    else if (cpu.pc == ret && cpu.a[7] == sp0 + 4) { in = 0; if (ret < ROM_MAX) md_watch_by[ret >> 1] += (u32)(now - t0); if (ret2 < ROM_MAX) md_watch2[ret2 >> 1] += (u32)(now - t0); }
}
#endif
static struct { int on, port, dx, dy, btn, cnt; u8 state; int wait; s16 ldx, ldy; u8 lbtn; } ms;

static u8 pad_read(int p) {
    int b = ~port[p].buttons, th = (port[p].data & 0x40) || !(port[p].ctrl & 0x40); u8 r;
    if (cpu.cyc - port[p].t > 12000) port[p].phase = 0;
    if (th) {
        if (port[p].phase == 3) r = (u8)((b & 0x30) | ((b >> 8) & 15)); /* C B | MODE X Y Z */
        else r = (u8)(b & 0x3F);
        r |= 0x40;
    } else {
        r = (u8)(((b >> 2) & 0x30));                                     /* START A */
        if (port[p].phase == 3) r |= 0; else if (port[p].phase == 4) r |= 15; else r |= (u8)(b & 3);
    }
    return r;
}
static void pad_write(int p, u8 v) {
    int o = (port[p].data & 0x40) || !(port[p].ctrl & 0x40), n;
    port[p].data = v; n = (v & 0x40) || !(port[p].ctrl & 0x40);
    if (cpu.cyc - port[p].t > 12000) port[p].phase = 0;
    if (o && !n) { port[p].phase = port[p].phase >= 4 ? 1 : port[p].phase + 1; }
    if (o != n) port[p].t = cpu.cyc;
}
static u8 mouse_read(void) {
    u8 r = 0; int x = ms.ldx, y = ms.ldy;
    switch (ms.cnt) {
    case 0: r = 0; break; case 1: r = 0xB; break; case 2: case 3: r = 0xF; break;
    case 4: r = (u8)((x < 0) | ((y < 0) << 1)); break;
    case 5: r = (u8)((ms.lbtn & 1) | (ms.lbtn & 2) | (ms.lbtn & 4) | (ms.lbtn & 8)); break; /* L R M Start */
    case 6: r = (u8)((x >> 4) & 15); break; case 7: r = (u8)(x & 15); break;
    case 8: r = (u8)((y >> 4) & 15); break; case 9: r = (u8)(y & 15); break;
    }
    if (ms.wait) { ms.wait--; r |= (u8)((~ms.state & 0x20) >> 1); } else r |= (u8)((ms.state & 0x20) >> 1);
    return (u8)(r | (ms.state & 0x60));
}
static void mouse_write(int p) {
    u8 st = (u8)((port[p].data & port[p].ctrl) | (0x60 & ~port[p].ctrl));
    if ((st ^ ms.state) & 0x40) {
        if (st & 0x40) ms.cnt = 0;
        else { ms.cnt = 1; ms.ldx = (s16)(ms.dx > 255 ? 255 : ms.dx < -255 ? -255 : ms.dx); ms.ldy = (s16)(ms.dy > 255 ? 255 : ms.dy < -255 ? -255 : ms.dy); ms.lbtn = (u8)ms.btn; ms.dx -= ms.ldx; ms.dy -= ms.ldy; }
        ms.wait = 1;
    } else if (((st ^ ms.state) & 0x20) && ms.cnt > 0 && ms.cnt < 9) { ms.cnt++; ms.wait = 1; }
    ms.state = st;
}
static u8 io_read(u32 a) {
    switch (a & 0x1E) {
    case 0x00: return 0xA0;                               /* зарубежная, NTSC, без TMSS */
    case 0x02: case 0x04: { int p = (a & 0x1E) == 4; u8 v;
        v = (ms.on && ms.port == p) ? mouse_read() : pad_read(p);
        return (u8)((v & ~port[p].ctrl) | (port[p].data & port[p].ctrl)); }
    case 0x06: return 0x7F;
    case 0x08: return port[0].ctrl; case 0x0A: return port[1].ctrl; case 0x0C: return 0;
    }
    return 0;
}
static void io_write(u32 a, u8 v) {
    switch (a & 0x1E) {
    case 0x02: case 0x04: { int p = (a & 0x1E) == 4; pad_write(p, v); if (ms.on && ms.port == p) mouse_write(p); break; }
    case 0x08: port[0].ctrl = v; if (ms.on && ms.port == 0) mouse_write(0); break;
    case 0x0A: port[1].ctrl = v; if (ms.on && ms.port == 1) mouse_write(1); break;
    }
}

/* ---------- шина 68000 ---------- */
static u8 z_space_r(u32 a) {
    z80_sync(cpu.cyc * 7);
    if (!z_busreq || !z_run) { if (z_run) unmapped(a); }
    a &= 0x7FFF;
    if (a < 0x4000) return zram[a & 0x1FFF];
    if (a < 0x6000) { audio_sync(cpu.cyc * 7); return (u8)(ym.status | (cpu.cyc < ym.busy_until ? 0x80 : 0)); }
    return 0xFF;
}
static void z_space_w(u32 a, u8 v) {
    z80_sync(cpu.cyc * 7);
    if (z_run && !z_busreq) unmapped(a);
    a &= 0x7FFF;
    if (a < 0x4000) { zram[a & 0x1FFF] = v; cpu.cyc += 2; }            /* запись в чужую память дольше на два такта */
    else if (a < 0x6000) { audio_sync(cpu.cyc * 7); ym_write(a & 3, v, cpu.cyc); }
    else if (a < 0x6100) zbus_w((u16)a, v);
    else if (a >= 0x7F00) { audio_sync(cpu.cyc * 7); psg_write(v); }
}
/* первое обращение мимо: адрес, место и верх стека — чтобы найти виновника */
static void unmapped(u32 a) {
    if (!md_unmapped++) { u32 i, sp = cpu.a[7] & 0xFFFF; md_un_a = a; md_un_pc = cpu.pc; for (i = 0; i < 16; i++) { md_un_st[i] = ((u32)ram[(sp & 0xFFFF) >> 1] << 16) | ram[((sp + 2) & 0xFFFF) >> 1]; sp += 2; } }
}
static u16 vdp_rd(u32 a) {
    switch (a & 0x1C) { case 0: return vdp_r_data(); case 4: return vdp_status(); case 8: return vdp_hv(); }
    return 0;
}
static u32 bus_r16(u32 a) {
    if (a < 0x400000) { if (sram_map && a >= 0x200000 && a < 0x208000) return sram[(a & 0x7FFF) >> 1]; return rom[a >> 1]; }
    if (a >= 0xE00000) return ram[(a & 0xFFFF) >> 1];
    if ((a & 0xFFFFE0) == 0xC00000) return vdp_rd(a);
    if ((a >> 16) == 0xA0) { u32 v = z_space_r(a); return (v << 8) | v; }
    if ((a & 0xFFFFE0) == 0xA10000) { u32 v = io_read(a); return (v << 8) | v; }
    if ((a & 0xFFFF00) == 0xA11100) { z80_sync(cpu.cyc * 7); return (z_busreq && z_run) ? 0x0000 : 0x0100; }
    unmapped(a);
    return 0;
}
static u32 bus_r8(u32 a) {
    if (a < 0x400000) { if (sram_map && a >= 0x200000 && a < 0x208000) return (a & 1) ? sram[(a & 0x7FFF) >> 1] : 0xFF; return (rom[a >> 1] >> ((a & 1) ? 0 : 8)) & 0xFF; }
    if (a >= 0xE00000) return (ram[(a & 0xFFFF) >> 1] >> ((a & 1) ? 0 : 8)) & 0xFF;
    if ((a >> 16) == 0xA0) return z_space_r(a);
    if ((a & 0xFFFFE0) == 0xA10000) return io_read(a);
    { u32 w = bus_r16(a & ~1u); return (a & 1) ? (w & 0xFF) : (w >> 8) & 0xFF; }
}
static void bus_w16(u32 a, u32 v) {
    if (a >= 0xE00000) { ram[(a & 0xFFFF) >> 1] = (u16)v; return; }
    if ((a & 0xFFFFE0) == 0xC00000) {
        switch (a & 0x1C) {
        case 0: vdp_w_data((u16)v); return; case 4: vdp_w_ctrl((u16)v); return;
        case 0x10: case 0x14: audio_sync(cpu.cyc * 7); psg_write((u8)v); return;
        }
        return;
    }
    if ((a >> 16) == 0xA0) { z_space_w(a, (u8)(v >> 8)); return; }
    if ((a & 0xFFFFE0) == 0xA10000) { io_write(a, (u8)v); return; }
    if ((a & 0xFFFF00) == 0xA11100) { z80_sync(cpu.cyc * 7); z_busreq = (v >> 8) & 1; return; }
    if ((a & 0xFFFF00) == 0xA11200) {
        z80_sync(cpu.cyc * 7);
        if ((v >> 8) & 1) { if (!z_reset_line) z80_reset(); z_reset_line = 1; z_run = 1; }
        else { z_reset_line = 0; z_run = 0; audio_sync(cpu.cyc * 7); ym_reset(); }
        return;
    }
    if (a < 0x400000) { if (sram_map && a >= 0x200000 && a < 0x208000) { sram[(a & 0x7FFF) >> 1] = (u8)v; sram_dirt = 1; } return; }
    if (a == 0xA130F0) { sram_map = v & 1; return; }
    if ((a & 0xFFFFF0) == 0xA14000 || (a & 0xFFFF00) == 0xA13000) return;
    unmapped(a);
}
static void bus_w8(u32 a, u32 v) {
    if (a >= 0xE00000) { u16 *p = &ram[(a & 0xFFFF) >> 1]; *p = (a & 1) ? (u16)((*p & 0xFF00) | (v & 0xFF)) : (u16)((*p & 0xFF) | (v << 8)); return; }
    if ((a >> 16) == 0xA0) { z_space_w(a, (u8)v); return; }
    if ((a & 0xFFFFE0) == 0xA10000) { io_write(a, (u8)v); return; }
    if ((a & 0xFFFFE0) == 0xC00000 && (a & 0x18) == 0x10) { audio_sync(cpu.cyc * 7); psg_write((u8)v); return; }
    if (a < 0x400000) { if (sram_map && (a & 1) && a >= 0x200000 && a < 0x208000) { sram[(a & 0x7FFF) >> 1] = (u8)v; sram_dirt = 1; } return; }
    if (a == 0xA130F1) { sram_map = (int)(v & 1); return; }
    bus_w16(a & ~1u, (v & 0xFF) * 0x101u);
}
static u16 dma_r16(u32 a) { return a >= 0xE00000 ? ram[(a & 0xFFFF) >> 1] : a < 0x400000 ? rom[a >> 1] : 0; }
static void bus_irq_ack(u32 lvl) { if (lvl == 6) vdp.vint = 0; else if (lvl == 4) vdp.hint = 0; vdp_irq(); }

/* ---------- отладка ---------- */
static void md_dbg_char(char c) {
#ifdef MD_NATIVE
    if (c) fputc(c, stderr);
#else
    (void)c;
#endif
}

/* ---------- кадр ---------- */
static s64 oc_acc;
static void run68k(s64 t) {
    s64 tc = t / 7;
    if (md_oc != 100 && cpu.cyc < tc) { /* разгон: лишние такты исполняются «бесплатно» */
        s64 add = (tc - cpu.cyc) * (md_oc - 100) / 100, st = cpu.cyc; oc_acc = add;
        while (cpu.cyc < st + add) cpu_step();
        if (md_dma_stall > cpu.cyc) md_dma_stall -= add;
        cpu.cyc -= add;
    }
    while (cpu.cyc * 7 < t) {
#ifdef MD_PROFILE
        s64 c0 = cpu.cyc; cpu_step(); if (cpu.ppc < ROM_MAX) md_prof[cpu.ppc >> 1] += (u32)(cpu.cyc - c0);
        if (cpu.ppc == md_trap) trap();
        if (md_watch != 1) watch(cpu.cyc);
        if ((cpu.a[7] & 0xFFFFFF) < md_sp_min && (cpu.a[7] & 0xFFFFFF) > 0xFF0000) md_sp_min = cpu.a[7] & 0xFFFFFF;
#else
        cpu_step();
#endif
    }
}
void md_frame(void) {
    int line;
    vdp.dma_bytes_frame = 0; vdp.dma_lines_over = 0; vdp.spr_max_line = 0;
    for (line = 0; line < 262; line++) {
        s64 t0 = md_time; vdp.line = line; md_line_start = t0;
        if (line < 224) render_line(line);
        if (line == 224) { run68k(t0 + 98); vdp.vint = 1; vdp_irq(); z.irq = 1; }       /* VInt — через 788 тактов после счётчика */
        run68k(t0 + 2730); z80_sync(t0 + 2730);
        /* конец показа: счётчик строк уже на следующей. Счётчик HInt убывает при входе в строки 0…224, в гашении перезаряжается */
        vdp.vc = line == 261 ? 0 : line + 1;
        if (vdp.vc > 224) vdp.hint_cnt = vdp.reg[10];
        else if (vdp.hint_cnt <= 0) { vdp.hint_cnt = vdp.reg[10]; vdp.hint = 1; vdp_irq(); } else vdp.hint_cnt--;
        run68k(t0 + 3420); z80_sync(t0 + 3420);
        if (line == 224) z.irq = 0;
        md_time = t0 + 3420;
    }
    audio_sync(md_time);
}

int md_load(const u8 *d, u32 n) {
    u32 i; if (n > ROM_MAX) return 0;
    memset(rom, 0, sizeof rom); rom_size = n;
    for (i = 0; i + 1 < n; i += 2) rom[i >> 1] = (u16)((d[i] << 8) | d[i + 1]);
    z80_tables(); ym_tables();
    memset(sram, 0xFF, sizeof sram);
    md_reset(); return 1;
}
void md_reset(void) {
    memset(ram, 0, sizeof ram); memset(zram, 0, sizeof zram); memset(port, 0, sizeof port);
    { int on = ms.on; memset(&ms, 0, sizeof ms); ms.on = on; ms.port = 1; ms.state = 0x60; }
    memset(&cpu, 0, sizeof cpu); memset(&z, 0, sizeof z);
    md_time = 0; md_line_start = 0; md_dma_stall = 0; ym_time = psg_time = 0; a_w = a_r = 0; a_frac = 0;
    z_run = z_busreq = z_reset_line = 0; zbank = zbank_reg = 0; sram_map = rom_size <= 0x200000;
    vdp_reset(); ym_reset(); psg_reset(); cpu_reset();
}
const u32 *md_fb(void) { return fb; }
void md_pad(int p, int b) { if ((b & 3) == 3) b &= ~3; if ((b & 12) == 12) b &= ~12; port[p & 1].buttons = b; }
void md_mouse(int on, int dx, int dy, int b) { ms.on = on; ms.port = 1; ms.dx += dx; ms.dy += dy; ms.btn = b; if (!on) ms.dx = ms.dy = 0; }
u8 *md_sram(void) { return sram; }
int md_sram_dirty(void) { int d = sram_dirt; sram_dirt = 0; return d; }
u16 md_ram16(u32 a) { return ram[(a & 0xFFFF) >> 1]; }
u8 md_ram8(u32 a) { return (u8)(ram[(a & 0xFFFF) >> 1] >> ((a & 1) ? 0 : 8)); }
void md_ram_w16(u32 a, u16 v) { ram[(a & 0xFFFF) >> 1] = v; }
void md_overclock(int p) { md_oc = p < 100 ? 100 : p > 400 ? 400 : p; }
void md_set_mute(u32 m) { md_mute = m; }
void md_ym_clean(int on) { ym.clean = (u8)(on != 0); }

/* ---------- состояние целиком ---------- */
#define ST_LIST X(cpu) X(z) X(ym) X(psg) X(vdp) X(ram) X(zram) X(sram) X(sram_map) X(zbank) X(zbank_reg) X(z_run) X(z_busreq) \
    X(z_reset_line) X(md_time) X(md_line_start) X(md_dma_stall) X(port) X(ms) X(ym_time) X(psg_time)
u32 md_state_size(void) { u32 n = 8;
#define X(v) n += (u32)sizeof v;
    ST_LIST
#undef X
    return n; }
void md_state_save(u8 *b) { u32 h[2]; h[0] = 0x494B4831u; h[1] = md_state_size(); memcpy(b, h, 8); b += 8;
#define X(v) memcpy(b, &v, sizeof v); b += sizeof v;
    ST_LIST
#undef X
}
int md_state_load(const u8 *b) { u32 h[2]; memcpy(h, b, 8); if (h[0] != 0x494B4831u || h[1] != md_state_size()) return 0; b += 8;
#define X(v) memcpy(&v, b, sizeof v); b += sizeof v;
    ST_LIST
#undef X
    return 1; }
#ifdef MD_NATIVE
void md_dbg_info(s32 *o); u32 md_dbg_stack(u32 i); u16 *md_ram_ptr(void); const u8 *md_vram_ptr(void); const u16 *md_cram_ptr(void);
u16 *md_ram_ptr(void) { return ram; } const u8 *md_vram_ptr(void) { return vdp.vram; } const u16 *md_cram_ptr(void) { return vdp.cram; }
u32 md_dbg_stack(u32 i) { return md_un_st[i & 15]; }
u32 md_dbg_sp(void); u32 md_dbg_sp(void) { return cpu.a[7] & 0xFFFFFF; }      /* где сейчас стек: стенд читает по нему, в какой функции игра */
void md_dbg_zwait(int v); void md_dbg_zwait(int v) { md_zwait = v; }      /* для сверки с эмуляторами, где этого ожидания нет */
void md_dbg_info(s32 *o) {
    o[0] = (s32)cpu.faults; o[1] = (s32)cpu.fault_addr; o[2] = (s32)cpu.fault_pc; o[3] = (s32)cpu.pc; o[4] = (s32)ym.busy_viol; o[5] = (s32)md_unmapped;
    o[6] = (s32)vdp.dma_bytes_frame; o[7] = (s32)vdp.dma_lines_over; o[8] = (s32)vdp.spr_max_line; o[9] = (s32)ym.dac_cnt; o[10] = (s32)md_un_a; o[11] = (s32)md_un_pc;
#ifdef MD_PROFILE
    o[12] = (s32)md_sp_min;
#endif
}
#endif
