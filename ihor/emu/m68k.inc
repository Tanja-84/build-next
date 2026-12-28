/* m68k.inc — процессор MC68000: полный набор инструкций, такты по таблицам Motorola.
 * Подключается в md.c (одна единица трансляции — ради встраивания доступа к шине). */

typedef struct {
    u32 d[8], a[8];
    u32 other_sp;               /* неактивный указатель стека (USP в режиме супервизора) */
    u32 pc, ppc;                /* текущий адрес и адрес начала инструкции */
    u32 x, n, z, v, c;          /* флаги: 0 или не 0 */
    u32 s, t, imask;
    u32 irq;                    /* запрошенный уровень прерывания (выставляет VDP) */
    s64 cyc;                    /* абсолютное время в тактах 68000 */
    int stopped;
    u32 fault_addr, faults;     /* нечётные обращения — на железе это address error */
    u32 fault_pc;
} M68K;

static M68K cpu;

#define SX8(v)  ((u32)(s32)(s8)(v))
#define SX16(v) ((u32)(s32)(s16)(v))

static const u32 SZMASK[3] = {0xFFu, 0xFFFFu, 0xFFFFFFFFu};
static const u32 SZMSB[3]  = {0x80u, 0x8000u, 0x80000000u};
static const u32 SZBYTES[3] = {1, 2, 4};

static void cpu_exception(int vec, u32 ret_pc, int cycles);

static inline u32 rd16a(u32 a) {
    if (a & 1) { if (!cpu.faults++) { cpu.fault_addr = a; cpu.fault_pc = cpu.ppc; } a &= ~1u; }
    return bus_r16(a & 0xFFFFFF);
}
static inline void wr16a(u32 a, u32 v) {
    if (a & 1) { if (!cpu.faults++) { cpu.fault_addr = a; cpu.fault_pc = cpu.ppc; } a &= ~1u; }
    bus_w16(a & 0xFFFFFF, v & 0xFFFF);
}
static inline u32 rd32a(u32 a) { u32 h = rd16a(a); return (h << 16) | rd16a(a + 2); }
static inline void wr32a(u32 a, u32 v) { wr16a(a, v >> 16); wr16a(a + 2, v); }

static inline u32 rdsz(u32 a, int sz) {
    return sz == 0 ? bus_r8(a & 0xFFFFFF) : sz == 1 ? rd16a(a) : rd32a(a);
}
static inline void wrsz(u32 a, u32 v, int sz) {
    if (sz == 0) bus_w8(a & 0xFFFFFF, v & 0xFF);
    else if (sz == 1) wr16a(a, v);
    else wr32a(a, v);
}
static inline u32 fetch16(void) { u32 w = bus_r16(cpu.pc & 0xFFFFFE); cpu.pc += 2; return w; }
static inline u32 fetch32(void) { u32 h = fetch16(); return (h << 16) | fetch16(); }

static u32 get_sr(void) {
    return (cpu.t ? 0x8000u : 0) | (cpu.s ? 0x2000u : 0) | (cpu.imask << 8) | (cpu.x ? 16u : 0) |
           (cpu.n ? 8u : 0) | (cpu.z ? 4u : 0) | (cpu.v ? 2u : 0) | (cpu.c ? 1u : 0);
}
static void set_ccr(u32 v) {
    cpu.x = v & 16; cpu.n = v & 8; cpu.z = v & 4; cpu.v = v & 2; cpu.c = v & 1;
}
static void set_sr(u32 v) {
    u32 ns = (v >> 13) & 1;
    if (ns != cpu.s) { u32 t = cpu.a[7]; cpu.a[7] = cpu.other_sp; cpu.other_sp = t; cpu.s = ns; }
    cpu.t = v & 0x8000; cpu.imask = (v >> 8) & 7; set_ccr(v);
}
static inline void push16(u32 v) { cpu.a[7] -= 2; wr16a(cpu.a[7], v); }
static inline void push32(u32 v) { cpu.a[7] -= 4; wr32a(cpu.a[7], v); }
static inline u32 pop16(void) { u32 v = rd16a(cpu.a[7]); cpu.a[7] += 2; return v; }
static inline u32 pop32(void) { u32 v = rd32a(cpu.a[7]); cpu.a[7] += 4; return v; }

static void cpu_exception(int vec, u32 ret_pc, int cycles) {
    u32 sr = get_sr();
    set_sr((sr | 0x2000) & ~0x8000u);
    push32(ret_pc); push16(sr);
    cpu.pc = rd32a((u32)vec * 4);
    cpu.cyc += cycles;
}

static inline u32 ea_index(u32 base) {
    u32 e = fetch16(), r = (e >> 12) & 7;
    u32 x = (e & 0x8000) ? cpu.a[r] : cpu.d[r];
    if (!(e & 0x800)) x = SX16(x);
    return base + x + SX8(e);
}
static inline u32 an_step(int reg, int sz) { return (sz == 0 && reg == 7) ? 2 : SZBYTES[sz]; }

/* Адрес операнда в памяти; такты EA по таблице 8-1. */
static u32 ea_addr(int mode, int reg, int sz) {
    int l = (sz == 2) ? 4 : 0; u32 a;
    switch (mode) {
    case 2: cpu.cyc += 4 + l; return cpu.a[reg];
    case 3: a = cpu.a[reg]; cpu.a[reg] += an_step(reg, sz); cpu.cyc += 4 + l; return a;
    case 4: cpu.a[reg] -= an_step(reg, sz); cpu.cyc += 6 + l; return cpu.a[reg];
    case 5: a = SX16(fetch16()); cpu.cyc += 8 + l; return cpu.a[reg] + a;
    case 6: cpu.cyc += 10 + l; return ea_index(cpu.a[reg]);
    default:
        switch (reg) {
        case 0: cpu.cyc += 8 + l; return SX16(fetch16());
        case 1: cpu.cyc += 12 + l; return fetch32();
        case 2: a = cpu.pc; cpu.cyc += 8 + l; return a + SX16(fetch16());
        case 3: a = cpu.pc; cpu.cyc += 10 + l; return ea_index(a);
        }
    }
    return 0;
}
static u32 ea_read(int mode, int reg, int sz) {
    if (mode == 0) return cpu.d[reg] & SZMASK[sz];
    if (mode == 1) return cpu.a[reg] & SZMASK[sz];
    if (mode == 7 && reg == 4) {
        if (sz == 2) { cpu.cyc += 8; return fetch32(); }
        cpu.cyc += 4; return fetch16() & SZMASK[sz];
    }
    return rdsz(ea_addr(mode, reg, sz), sz);
}
static inline void set_d(int r, u32 v, int sz) {
    cpu.d[r] = (cpu.d[r] & ~SZMASK[sz]) | (v & SZMASK[sz]);
}
static inline void fl_logic(u32 r, int sz) {
    cpu.n = r & SZMSB[sz]; cpu.z = (r & SZMASK[sz]) == 0; cpu.v = cpu.c = 0;
}
static inline u32 do_add(u32 s, u32 d, int sz) {
    u32 r = (s + d) & SZMASK[sz], m = SZMSB[sz];
    cpu.c = cpu.x = ((s & d) | (~r & (s | d))) & m;
    cpu.v = (s ^ r) & (d ^ r) & m; cpu.n = r & m; cpu.z = r == 0; return r;
}
static inline u32 do_sub(u32 s, u32 d, int sz) {
    u32 r = (d - s) & SZMASK[sz], m = SZMSB[sz];
    cpu.c = cpu.x = ((s & ~d) | (r & ~d) | (s & r)) & m;
    cpu.v = (s ^ d) & (r ^ d) & m; cpu.n = r & m; cpu.z = r == 0; return r;
}
static inline void do_cmp(u32 s, u32 d, int sz) {
    u32 r = (d - s) & SZMASK[sz], m = SZMSB[sz];
    cpu.c = ((s & ~d) | (r & ~d) | (s & r)) & m;
    cpu.v = (s ^ d) & (r ^ d) & m; cpu.n = r & m; cpu.z = r == 0;
}
static inline u32 do_addx(u32 s, u32 d, int sz) {
    u32 r = (s + d + (cpu.x ? 1 : 0)) & SZMASK[sz], m = SZMSB[sz];
    cpu.c = cpu.x = ((s & d) | (~r & (s | d))) & m;
    cpu.v = (s ^ r) & (d ^ r) & m; cpu.n = r & m; if (r) cpu.z = 0; return r;
}
static inline u32 do_subx(u32 s, u32 d, int sz) {
    u32 r = (d - s - (cpu.x ? 1 : 0)) & SZMASK[sz], m = SZMSB[sz];
    cpu.c = cpu.x = ((s & ~d) | (r & ~d) | (s & r)) & m;
    cpu.v = (s ^ d) & (r ^ d) & m; cpu.n = r & m; if (r) cpu.z = 0; return r;
}
static u32 do_abcd(u32 s, u32 d) {
    u32 x = cpu.x ? 1 : 0, lo = (s & 15) + (d & 15) + x, r = lo + (s & 0xF0) + (d & 0xF0);
    if (lo > 9) r += 6;
    cpu.x = cpu.c = r > 0x9F; if (cpu.c) r -= 0xA0;
    r &= 0xFF; if (r) cpu.z = 0; cpu.n = r & 0x80; return r;
}
static u32 do_sbcd(u32 s, u32 d) {
    u32 x = cpu.x ? 1 : 0; s32 lo = (s32)(d & 15) - (s32)(s & 15) - (s32)x;
    s32 r = (s32)(d & 0xF0) - (s32)(s & 0xF0) + lo;
    if (lo < 0) r -= 6;
    cpu.x = cpu.c = r < 0; if (r < 0) r += 0xA0;
    r &= 0xFF; if (r) cpu.z = 0; cpu.n = (u32)r & 0x80; return (u32)r;
}
static inline int cond(int cc) {
    switch (cc) {
    case 0: return 1;                        case 1: return 0;
    case 2: return !cpu.c && !cpu.z;         case 3: return cpu.c || cpu.z;
    case 4: return !cpu.c;                   case 5: return cpu.c != 0;
    case 6: return !cpu.z;                   case 7: return cpu.z != 0;
    case 8: return !cpu.v;                   case 9: return cpu.v != 0;
    case 10: return !cpu.n;                  case 11: return cpu.n != 0;
    case 12: return !cpu.n == !cpu.v;        case 13: return !cpu.n != !cpu.v;
    case 14: return !cpu.z && (!cpu.n == !cpu.v);
    default: return cpu.z || (!cpu.n != !cpu.v);
    }
}
static int divu_cycles(u32 dd, u32 dv) {
    int m = 38, i; u32 h = dv << 16;
    if ((dd >> 16) >= dv) return 10;
    for (i = 0; i < 15; i++) {
        u32 t = dd; dd <<= 1;
        if (t & 0x80000000u) dd -= h;
        else { m += 2; if (dd >= h) { dd -= h; m--; } }
    }
    return m * 2;
}
static int divs_cycles(s32 dd, s32 dv) {
    int m = 6, i; u32 add = dd < 0 ? 0u - (u32)dd : (u32)dd, adv = dv < 0 ? 0u - (u32)dv : (u32)dv, q;
    if (dd < 0) m++;
    if ((add >> 16) >= adv) return (m + 2) * 2;
    q = add / adv; m += 55;
    if (dv >= 0) { if (dd >= 0) m--; else m++; }
    for (i = 0; i < 15; i++) { if (!(q & 0x8000)) m++; q <<= 1; }
    return m * 2;
}
static inline int popc16(u32 v) { int n = 0; v &= 0xFFFF; while (v) { v &= v - 1; n++; } return n; }

static u32 do_shift(int type, int left, u32 v, int cnt, int sz) {
    u32 mask = SZMASK[sz], msb = SZMSB[sz]; int bits = 8 << sz; u32 last = 0;
    v &= mask;
    if (cnt == 0) {
        cpu.c = (type == 2) ? (cpu.x != 0) : 0; cpu.v = 0;
        cpu.n = v & msb; cpu.z = v == 0; return v;
    }
    cpu.v = 0;
    switch (type) {
    case 0: /* ASL/ASR */
        if (left) {
            int i;
            for (i = 0; i < cnt; i++) { last = v & msb; v = (v << 1) & mask; if ((v & msb) != last) cpu.v = 1; }
        } else {
            u32 sgn = v & msb;
            if (cnt >= bits) { last = sgn; v = sgn ? mask : 0; }
            else { last = (v >> (cnt - 1)) & 1; v >>= cnt; if (sgn) v |= mask & ~(mask >> cnt); }
        }
        cpu.c = cpu.x = last; break;
    case 1: /* LSL/LSR */
        if (left) {
            if (cnt > bits) { last = 0; v = 0; }
            else { last = (v >> (bits - cnt)) & 1; v = cnt == 32 ? 0 : (v << cnt) & mask; }
        } else {
            if (cnt > bits) { last = 0; v = 0; }
            else { last = (v >> (cnt - 1)) & 1; v = cnt == 32 ? 0 : v >> cnt; }
        }
        cpu.c = cpu.x = last; break;
    case 2: { /* ROXL/ROXR */
        u32 x = cpu.x ? 1 : 0;
        while (cnt--) {
            if (left) { last = (v & msb) != 0; v = ((v << 1) | x) & mask; }
            else { last = v & 1; v = (v >> 1) | (x ? msb : 0); }
            x = last;
        }
        cpu.c = cpu.x = x; break; }
    default: { /* ROL/ROR */
        int k = cnt & (bits - 1);
        if (k) v = left ? ((v << k) | (v >> (bits - k))) & mask : ((v >> k) | (v << (bits - k))) & mask;
        cpu.c = left ? (v & 1) : (v & msb); break; }
    }
    cpu.n = v & msb; cpu.z = v == 0;
    return v;
}

static void op_illegal(void) { cpu_exception(4, cpu.ppc, 34); }

static void grp0(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, sz = (op >> 6) & 3; u32 a, v, r, im;
    if (op & 0x100) {
        int dn = (op >> 9) & 7;
        if (mode == 1) { /* MOVEP */
            a = cpu.a[reg] + SX16(fetch16());
            if (op & 0x80) {
                if (op & 0x40) { bus_w8(a & 0xFFFFFF, cpu.d[dn] >> 24); bus_w8((a + 2) & 0xFFFFFF, (cpu.d[dn] >> 16) & 255); a += 4; }
                bus_w8(a & 0xFFFFFF, (cpu.d[dn] >> 8) & 255); bus_w8((a + 2) & 0xFFFFFF, cpu.d[dn] & 255);
            } else if (op & 0x40) {
                cpu.d[dn] = (bus_r8(a & 0xFFFFFF) << 24) | (bus_r8((a + 2) & 0xFFFFFF) << 16) | (bus_r8((a + 4) & 0xFFFFFF) << 8) | bus_r8((a + 6) & 0xFFFFFF);
            } else cpu.d[dn] = (cpu.d[dn] & 0xFFFF0000u) | (bus_r8(a & 0xFFFFFF) << 8) | bus_r8((a + 2) & 0xFFFFFF);
            cpu.cyc += (op & 0x40) ? 24 : 16; return;
        }
        im = cpu.d[dn];
        goto bitop;
    }
    if (((op >> 9) & 7) == 4) { im = fetch16(); cpu.cyc += 4; goto bitop; }
    if (sz == 3) { op_illegal(); return; }
    {
        int k = (op >> 9) & 7;
        if (mode == 7 && reg == 4) { /* ORI/ANDI/EORI to CCR/SR */
            im = fetch16(); cpu.cyc += 20; v = get_sr();
            if (sz == 0) im = (k == 1) ? (im | 0xFF00) : (im & 0xFF);
            else if (!cpu.s) { cpu_exception(8, cpu.ppc, 14); return; }
            v = k == 0 ? (v | im) : k == 1 ? (v & im) : (v ^ im);
            if (sz == 0) set_ccr(v); else set_sr(v);
            return;
        }
        im = sz == 2 ? fetch32() : fetch16() & SZMASK[sz];
        if (mode == 0) { v = cpu.d[reg] & SZMASK[sz]; a = 0; cpu.cyc += sz == 2 ? (k == 6 ? 14 : 16) : 8; }
        else { a = ea_addr(mode, reg, sz); v = rdsz(a, sz); cpu.cyc += k == 6 ? (sz == 2 ? 12 : 8) : (sz == 2 ? 20 : 12); }
        switch (k) {
        case 0: r = v | im; fl_logic(r, sz); break;
        case 1: r = v & im; fl_logic(r, sz); break;
        case 2: r = do_sub(im, v, sz); break;
        case 3: r = do_add(im, v, sz); break;
        case 5: r = v ^ im; fl_logic(r, sz); break;
        case 6: do_cmp(im, v, sz); return;
        default: op_illegal(); return;
        }
        if (mode == 0) set_d(reg, r, sz); else wrsz(a, r, sz);
        return;
    }
bitop: {
        int t = (op >> 6) & 3; u32 b;
        if (mode == 0) {
            b = 1u << (im & 31); cpu.z = (cpu.d[reg] & b) == 0;
            switch (t) {
            case 0: cpu.cyc += 6; break;
            case 1: cpu.d[reg] ^= b; cpu.cyc += (im & 31) < 16 ? 6 : 8; break;
            case 2: cpu.d[reg] &= ~b; cpu.cyc += (im & 31) < 16 ? 8 : 10; break;
            default: cpu.d[reg] |= b; cpu.cyc += (im & 31) < 16 ? 6 : 8; break;
            }
        } else {
            b = 1u << (im & 7);
            if (mode == 7 && reg == 4) { v = fetch16() & 255; cpu.cyc += 8; cpu.z = (v & b) == 0; return; }
            a = ea_addr(mode, reg, 0); v = bus_r8(a & 0xFFFFFF); cpu.z = (v & b) == 0;
            if (t == 0) { cpu.cyc += 4; return; }
            cpu.cyc += 8;
            v = t == 1 ? v ^ b : t == 2 ? v & ~b : v | b;
            bus_w8(a & 0xFFFFFF, v & 255);
        }
    }
}

static void op_move(u32 op, int sz) {
    int sm = (op >> 3) & 7, sr = op & 7, dm = (op >> 6) & 7, dr = (op >> 9) & 7;
    u32 v = ea_read(sm, sr, sz);
    cpu.cyc += 4;
    if (dm == 0) { set_d(dr, v, sz); fl_logic(v, sz); return; }
    if (dm == 1) { cpu.a[dr] = sz == 1 ? SX16(v) : v; return; }
    {
        u32 a = ea_addr(dm, dr, sz);
        if (dm == 4) cpu.cyc -= 2;
        fl_logic(v, sz); wrsz(a, v, sz);
    }
}

static void op_movem(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, sz = (op & 0x40) ? 2 : 1, i; u32 list = fetch16(), a, step = SZBYTES[sz];
    int n = popc16(list) * (sz == 2 ? 8 : 4);
    if (op & 0x400) { /* память → регистры */
        static const u8 ct[8] = {0, 0, 12, 12, 0, 16, 18, 0};
        if (mode == 7) { static const u8 c7[4] = {16, 20, 16, 18}; s64 t = cpu.cyc; a = ea_addr(mode, reg, 1); cpu.cyc = t + c7[reg & 3]; }
        else if (mode == 3) { a = cpu.a[reg]; cpu.cyc += 12; }
        else { s64 t = cpu.cyc; a = ea_addr(mode, reg, 1); cpu.cyc = t + ct[mode]; }
        for (i = 0; i < 16; i++) if (list & (1u << i)) {
            u32 v = sz == 2 ? rd32a(a) : SX16(rd16a(a)); a += step;
            if (i < 8) cpu.d[i] = v; else cpu.a[i - 8] = v;
        }
        if (mode == 3) cpu.a[reg] = a;
    } else if (mode == 4) {
        a = cpu.a[reg]; cpu.cyc += 8;
        for (i = 0; i < 16; i++) if (list & (1u << i)) {
            u32 v = i < 8 ? cpu.a[7 - i] : cpu.d[15 - i];
            a -= step; if (sz == 2) wr32a(a, v); else wr16a(a, v);
        }
        cpu.a[reg] = a;
    } else {
        static const u8 ct[8] = {0, 0, 8, 0, 0, 12, 14, 0}; s64 t = cpu.cyc;
        a = ea_addr(mode, reg, 1); cpu.cyc = t + (mode == 7 ? (reg == 0 ? 12 : 16) : ct[mode]);
        for (i = 0; i < 16; i++) if (list & (1u << i)) {
            u32 v = i < 8 ? cpu.d[i] : cpu.a[i - 8];
            if (sz == 2) wr32a(a, v); else wr16a(a, v);
            a += step;
        }
    }
    cpu.cyc += n;
}

static void grp4(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, sz = (op >> 6) & 3; u32 a, v, r;
    static const u8 lea_t[8] = {0, 0, 4, 0, 0, 8, 12, 0}, lea7[4] = {8, 12, 8, 12};
    static const u8 jmp_t[8] = {0, 0, 8, 0, 0, 10, 14, 0}, jmp7[4] = {10, 12, 10, 14};
    if ((op & 0x1C0) == 0x1C0) { /* LEA */
        s64 t = cpu.cyc; a = ea_addr(mode, reg, 1); cpu.cyc = t + (mode == 7 ? lea7[reg & 3] : lea_t[mode]);
        cpu.a[(op >> 9) & 7] = a; return;
    }
    if ((op & 0x1C0) == 0x180) { /* CHK */
        s32 b = (s16)ea_read(mode, reg, 1), d = (s16)cpu.d[(op >> 9) & 7]; cpu.cyc += 10;
        if (d < 0) { cpu.n = 1; cpu_exception(6, cpu.pc, 34); } else if (d > b) { cpu.n = 0; cpu_exception(6, cpu.pc, 34); }
        return;
    }
    switch ((op >> 8) & 15) {
    case 0x0:
        if (sz == 3) { /* MOVE from SR */
            v = get_sr();
            if (mode == 0) { set_d(reg, v, 1); cpu.cyc += 6; } else { a = ea_addr(mode, reg, 1); wr16a(a, v); cpu.cyc += 8; }
            return;
        }
        /* NEGX */
        if (mode == 0) { r = do_subx(cpu.d[reg] & SZMASK[sz], 0, sz); set_d(reg, r, sz); cpu.cyc += sz == 2 ? 6 : 4; }
        else { a = ea_addr(mode, reg, sz); r = do_subx(rdsz(a, sz), 0, sz); wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8; }
        return;
    case 0x2: /* CLR */
        if (sz == 3) break;
        if (mode == 0) { set_d(reg, 0, sz); cpu.cyc += sz == 2 ? 6 : 4; }
        else { a = ea_addr(mode, reg, sz); wrsz(a, 0, sz); cpu.cyc += sz == 2 ? 12 : 8; }
        cpu.n = cpu.v = cpu.c = 0; cpu.z = 1; return;
    case 0x4:
        if (sz == 3) { v = ea_read(mode, reg, 1); set_ccr(v); cpu.cyc += 12; return; }
        if (mode == 0) { r = do_sub(cpu.d[reg] & SZMASK[sz], 0, sz); set_d(reg, r, sz); cpu.cyc += sz == 2 ? 6 : 4; }
        else { a = ea_addr(mode, reg, sz); r = do_sub(rdsz(a, sz), 0, sz); wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8; }
        return;
    case 0x6:
        if (sz == 3) { if (!cpu.s) { cpu_exception(8, cpu.ppc, 34); return; } v = ea_read(mode, reg, 1); set_sr(v); cpu.cyc += 12; return; }
        if (mode == 0) { r = ~cpu.d[reg] & SZMASK[sz]; set_d(reg, r, sz); cpu.cyc += sz == 2 ? 6 : 4; }
        else { a = ea_addr(mode, reg, sz); r = ~rdsz(a, sz) & SZMASK[sz]; wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8; }
        fl_logic(r, sz); return;
    case 0x8:
        if (sz == 0) { /* NBCD */
            if (mode == 0) { r = do_sbcd(cpu.d[reg] & 255, 0); set_d(reg, r, 0); cpu.cyc += 6; }
            else { a = ea_addr(mode, reg, 0); r = do_sbcd(bus_r8(a & 0xFFFFFF), 0); bus_w8(a & 0xFFFFFF, r); cpu.cyc += 8; }
            return;
        }
        if (sz == 1) {
            if (mode == 0) { v = cpu.d[reg]; v = (v >> 16) | (v << 16); cpu.d[reg] = v; fl_logic(v, 2); cpu.cyc += 4; return; } /* SWAP */
            { s64 t = cpu.cyc; a = ea_addr(mode, reg, 1); cpu.cyc = t + (mode == 7 ? lea7[reg & 3] : lea_t[mode]) + 8; push32(a); return; } /* PEA */
        }
        if (mode == 0) { /* EXT */
            if (sz == 2) { v = SX8(cpu.d[reg]); set_d(reg, v, 1); fl_logic(v & 0xFFFF, 1); }
            else { cpu.d[reg] = SX16(cpu.d[reg]); fl_logic(cpu.d[reg], 2); }
            cpu.cyc += 4; return;
        }
        op_movem(op); return;
    case 0xA:
        if (sz == 3) { /* TAS */
            if (mode == 7 && reg == 4) break;
            if (mode == 0) { fl_logic(cpu.d[reg] & 255, 0); cpu.d[reg] |= 0x80; cpu.cyc += 4; }
            else { a = ea_addr(mode, reg, 0); fl_logic(bus_r8(a & 0xFFFFFF), 0); cpu.cyc += 10; } /* на MD запись TAS в память не проходит */
            return;
        }
        fl_logic(ea_read(mode, reg, sz), sz); cpu.cyc += 4; return; /* TST */
    case 0xC: op_movem(op); return;
    case 0xE:
        if (sz == 1) {
            switch (mode) {
            case 0: case 1: cpu_exception(32 + (op & 15), cpu.pc, 34); return; /* TRAP */
            case 2: push32(cpu.a[reg]); cpu.a[reg] = cpu.a[7]; cpu.a[7] += SX16(fetch16()); cpu.cyc += 16; return; /* LINK */
            case 3: cpu.a[7] = cpu.a[reg]; cpu.a[reg] = pop32(); cpu.cyc += 12; return; /* UNLK */
            case 4: cpu.other_sp = cpu.a[reg]; cpu.cyc += 4; return;
            case 5: cpu.a[reg] = cpu.other_sp; cpu.cyc += 4; return;
            case 6:
                switch (reg) {
                case 0: cpu.cyc += 132; return;                      /* RESET */
                case 1: cpu.cyc += 4; return;                        /* NOP */
                case 2: set_sr(fetch16()); cpu.stopped = 1; cpu.cyc += 4; return; /* STOP */
                case 3: v = pop16(); cpu.pc = pop32(); set_sr(v); cpu.cyc += 20; return; /* RTE */
                case 5: cpu.pc = pop32(); cpu.cyc += 16; return;     /* RTS */
                case 6: if (cpu.v) cpu_exception(7, cpu.pc, 34); else cpu.cyc += 4; return; /* TRAPV */
                case 7: v = pop16(); cpu.pc = pop32(); set_ccr(v); cpu.cyc += 20; return; /* RTR */
                }
            }
            break;
        }
        if (sz == 2 || sz == 3) { /* JSR / JMP */
            s64 t = cpu.cyc; a = ea_addr(mode, reg, 1); cpu.cyc = t + (mode == 7 ? jmp7[reg & 3] : jmp_t[mode]);
            if (sz == 2) { cpu.cyc += 8; push32(cpu.pc); }
            cpu.pc = a; return;
        }
        break;
    }
    op_illegal();
}

static void grp5(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, sz = (op >> 6) & 3; u32 a, v, r, q;
    if (sz == 3) {
        int cc = (op >> 8) & 15;
        if (mode == 1) { /* DBcc */
            u32 base = cpu.pc, disp = SX16(fetch16());
            if (cond(cc)) { cpu.cyc += 12; return; }
            v = (cpu.d[reg] - 1) & 0xFFFF; set_d(reg, v, 1);
            if (v != 0xFFFF) { cpu.pc = base + disp; cpu.cyc += 10; } else cpu.cyc += 14;
            return;
        }
        v = cond(cc) ? 0xFF : 0;
        if (mode == 0) { set_d(reg, v, 0); cpu.cyc += v ? 6 : 4; }
        else { a = ea_addr(mode, reg, 0); bus_w8(a & 0xFFFFFF, v); cpu.cyc += 8; }
        return;
    }
    q = (op >> 9) & 7; if (!q) q = 8;
    if (mode == 1) { cpu.a[reg] += (op & 0x100) ? 0u - q : q; cpu.cyc += 8; return; }
    if (mode == 0) {
        v = cpu.d[reg] & SZMASK[sz]; r = (op & 0x100) ? do_sub(q, v, sz) : do_add(q, v, sz);
        set_d(reg, r, sz); cpu.cyc += sz == 2 ? 8 : 4;
    } else {
        a = ea_addr(mode, reg, sz); v = rdsz(a, sz);
        r = (op & 0x100) ? do_sub(q, v, sz) : do_add(q, v, sz);
        wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8;
    }
}

static void grp6(u32 op) {
    int cc = (op >> 8) & 15; u32 base = cpu.pc, disp = op & 0xFF; int isw = 0;
    if (disp == 0) { disp = SX16(fetch16()); isw = 1; } else disp = SX8(disp);
    if (cc == 1) { push32(cpu.pc); cpu.pc = base + disp; cpu.cyc += 18; return; }
    if (cond(cc)) { cpu.pc = base + disp; cpu.cyc += 10; } else cpu.cyc += isw ? 12 : 8;
}

/* Общая арифметика групп 8, 9, B, C, D: Dn,<ea> и <ea>,Dn. */
static void grp8(u32 op) { /* OR / DIVU / DIVS / SBCD */
    int mode = (op >> 3) & 7, reg = op & 7, dn = (op >> 9) & 7, om = (op >> 6) & 7, sz = om & 3; u32 a, v, r;
    if (om == 3) { /* DIVU */
        v = ea_read(mode, reg, 1);
        if (!v) { cpu_exception(5, cpu.pc, 38); return; }
        cpu.cyc += divu_cycles(cpu.d[dn], v);
        r = cpu.d[dn] / v;
        if (r > 0xFFFF) { cpu.v = 1; cpu.c = 0; cpu.n = 1; return; }
        cpu.d[dn] = ((cpu.d[dn] % v) << 16) | r; cpu.n = r & 0x8000; cpu.z = r == 0; cpu.v = cpu.c = 0; return;
    }
    if (om == 7) { /* DIVS */
        s32 dv = (s16)ea_read(mode, reg, 1), dd = (s32)cpu.d[dn]; s64 q, m;
        if (!dv) { cpu_exception(5, cpu.pc, 38); return; }
        cpu.cyc += divs_cycles(dd, dv);
        q = (s64)dd / dv; m = (s64)dd % dv;
        if (q > 32767 || q < -32768) { cpu.v = 1; cpu.c = 0; cpu.n = 1; return; }
        cpu.d[dn] = ((u32)(m & 0xFFFF) << 16) | (u32)(q & 0xFFFF); cpu.n = q < 0; cpu.z = q == 0; cpu.v = cpu.c = 0; return;
    }
    if (om == 4 && mode < 2) { /* SBCD */
        if (mode == 0) { r = do_sbcd(cpu.d[reg] & 255, cpu.d[dn] & 255); set_d(dn, r, 0); cpu.cyc += 6; }
        else { cpu.a[reg] -= an_step(reg, 0); cpu.a[dn] -= an_step(dn, 0);
            r = do_sbcd(bus_r8(cpu.a[reg] & 0xFFFFFF), bus_r8(cpu.a[dn] & 0xFFFFFF)); bus_w8(cpu.a[dn] & 0xFFFFFF, r); cpu.cyc += 18; }
        return;
    }
    if (om < 3) {
        v = ea_read(mode, reg, sz); r = (cpu.d[dn] | v) & SZMASK[sz]; set_d(dn, r, sz); fl_logic(r, sz);
        cpu.cyc += sz == 2 ? ((mode < 2 || (mode == 7 && reg == 4)) ? 8 : 6) : 4;
    } else {
        a = ea_addr(mode, reg, sz); r = (rdsz(a, sz) | cpu.d[dn]) & SZMASK[sz]; wrsz(a, r, sz); fl_logic(r, sz); cpu.cyc += sz == 2 ? 12 : 8;
    }
}
static void grp9D(u32 op, int is_add) {
    int mode = (op >> 3) & 7, reg = op & 7, dn = (op >> 9) & 7, om = (op >> 6) & 7, sz = om & 3; u32 a, v, r;
    if (sz == 3) { /* ADDA/SUBA */
        int l = om == 7; v = ea_read(mode, reg, l ? 2 : 1); if (!l) v = SX16(v);
        if (is_add) cpu.a[dn] += v; else cpu.a[dn] -= v;
        cpu.cyc += !l ? 8 : ((mode < 2 || (mode == 7 && reg == 4)) ? 8 : 6); return;
    }
    if (om >= 4 && mode < 2) { /* ADDX/SUBX */
        if (mode == 0) {
            u32 s = cpu.d[reg] & SZMASK[sz], d = cpu.d[dn] & SZMASK[sz];
            r = is_add ? do_addx(s, d, sz) : do_subx(s, d, sz); set_d(dn, r, sz); cpu.cyc += sz == 2 ? 8 : 4;
        } else {
            u32 s, d; cpu.a[reg] -= an_step(reg, sz); s = rdsz(cpu.a[reg], sz); cpu.a[dn] -= an_step(dn, sz); d = rdsz(cpu.a[dn], sz);
            r = is_add ? do_addx(s, d, sz) : do_subx(s, d, sz); wrsz(cpu.a[dn], r, sz); cpu.cyc += sz == 2 ? 30 : 18;
        }
        return;
    }
    if (om < 3) {
        v = ea_read(mode, reg, sz); r = cpu.d[dn] & SZMASK[sz]; r = is_add ? do_add(v, r, sz) : do_sub(v, r, sz); set_d(dn, r, sz);
        cpu.cyc += sz == 2 ? ((mode < 2 || (mode == 7 && reg == 4)) ? 8 : 6) : 4;
    } else {
        a = ea_addr(mode, reg, sz); v = rdsz(a, sz); r = cpu.d[dn] & SZMASK[sz];
        r = is_add ? do_add(r, v, sz) : do_sub(r, v, sz); wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8;
    }
}
static void grpB(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, dn = (op >> 9) & 7, om = (op >> 6) & 7, sz = om & 3; u32 a, v, r;
    if (sz == 3) { v = ea_read(mode, reg, om == 7 ? 2 : 1); if (om != 7) v = SX16(v); do_cmp(v, cpu.a[dn], 2); cpu.cyc += 6; return; }
    if (om < 3) { v = ea_read(mode, reg, sz); do_cmp(v, cpu.d[dn] & SZMASK[sz], sz); cpu.cyc += sz == 2 ? 6 : 4; return; }
    if (mode == 1) { /* CMPM */
        u32 s = rdsz(cpu.a[reg], sz), d; cpu.a[reg] += an_step(reg, sz); d = rdsz(cpu.a[dn], sz); cpu.a[dn] += an_step(dn, sz);
        do_cmp(s, d, sz); cpu.cyc += sz == 2 ? 20 : 12; return;
    }
    if (mode == 0) { r = (cpu.d[reg] ^ cpu.d[dn]) & SZMASK[sz]; set_d(reg, r, sz); cpu.cyc += sz == 2 ? 8 : 4; }
    else { a = ea_addr(mode, reg, sz); r = (rdsz(a, sz) ^ cpu.d[dn]) & SZMASK[sz]; wrsz(a, r, sz); cpu.cyc += sz == 2 ? 12 : 8; }
    fl_logic(r, sz);
}
static void grpC(u32 op) {
    int mode = (op >> 3) & 7, reg = op & 7, dn = (op >> 9) & 7, om = (op >> 6) & 7, sz = om & 3; u32 a, v, r;
    if (om == 3) { v = ea_read(mode, reg, 1); cpu.cyc += 38 + 2 * popc16(v); r = (cpu.d[dn] & 0xFFFF) * v; cpu.d[dn] = r; fl_logic(r, 2); return; }
    if (om == 7) { v = ea_read(mode, reg, 1); cpu.cyc += 38 + 2 * popc16(v ^ (v << 1)); r = (u32)((s32)(s16)cpu.d[dn] * (s32)(s16)v); cpu.d[dn] = r; fl_logic(r, 2); return; }
    if (om >= 4 && mode < 2) {
        if (om == 4) { /* ABCD */
            if (mode == 0) { r = do_abcd(cpu.d[reg] & 255, cpu.d[dn] & 255); set_d(dn, r, 0); cpu.cyc += 6; }
            else { cpu.a[reg] -= an_step(reg, 0); cpu.a[dn] -= an_step(dn, 0);
                r = do_abcd(bus_r8(cpu.a[reg] & 0xFFFFFF), bus_r8(cpu.a[dn] & 0xFFFFFF)); bus_w8(cpu.a[dn] & 0xFFFFFF, r); cpu.cyc += 18; }
            return;
        }
        cpu.cyc += 6; /* EXG */
        if (om == 5) { if (mode == 0) { v = cpu.d[dn]; cpu.d[dn] = cpu.d[reg]; cpu.d[reg] = v; } else { v = cpu.a[dn]; cpu.a[dn] = cpu.a[reg]; cpu.a[reg] = v; } return; }
        v = cpu.d[dn]; cpu.d[dn] = cpu.a[reg]; cpu.a[reg] = v; return;
    }
    if (om < 3) {
        v = ea_read(mode, reg, sz); r = cpu.d[dn] & v & SZMASK[sz]; set_d(dn, r, sz); fl_logic(r, sz);
        cpu.cyc += sz == 2 ? ((mode < 2 || (mode == 7 && reg == 4)) ? 8 : 6) : 4;
    } else {
        a = ea_addr(mode, reg, sz); r = rdsz(a, sz) & cpu.d[dn] & SZMASK[sz]; wrsz(a, r, sz); fl_logic(r, sz); cpu.cyc += sz == 2 ? 12 : 8;
    }
}
static void grpE(u32 op) {
    int sz = (op >> 6) & 3, left = (op >> 8) & 1;
    if (sz == 3) {
        u32 a = ea_addr((op >> 3) & 7, op & 7, 1), v = rd16a(a);
        v = do_shift((op >> 9) & 3, left, v, 1, 1); wr16a(a, v); cpu.cyc += 8; return;
    }
    {
        int reg = op & 7, cnt = (op >> 9) & 7;
        if (op & 0x20) cnt = cpu.d[cnt] & 63; else if (!cnt) cnt = 8;
        set_d(reg, do_shift((op >> 3) & 3, left, cpu.d[reg] & SZMASK[sz], cnt, sz), sz);
        cpu.cyc += (sz == 2 ? 8 : 6) + 2 * cnt;
    }
}

static void cpu_step(void) {
    u32 op;
    if (cpu.irq > cpu.imask) {
        u32 lvl = cpu.irq; u32 sr = get_sr();
        cpu.stopped = 0;
        set_sr((sr | 0x2000) & ~0x8000u); cpu.imask = lvl;
        push32(cpu.pc); push16(sr);
        cpu.pc = rd32a((24 + lvl) * 4); cpu.cyc += 44;
        bus_irq_ack(lvl);
    }
    if (cpu.stopped) { cpu.cyc += 4; return; }
    cpu.ppc = cpu.pc;
    op = fetch16();
    switch (op >> 12) {
    case 0x0: grp0(op); break;
    case 0x1: op_move(op, 0); break;
    case 0x2: op_move(op, 2); break;
    case 0x3: op_move(op, 1); break;
    case 0x4: grp4(op); break;
    case 0x5: grp5(op); break;
    case 0x6: grp6(op); break;
    case 0x7: { u32 v = SX8(op); cpu.d[(op >> 9) & 7] = v; fl_logic(v, 2); cpu.cyc += 4; break; }
    case 0x8: grp8(op); break;
    case 0x9: grp9D(op, 0); break;
    case 0xA: cpu_exception(10, cpu.ppc, 34); break;
    case 0xB: grpB(op); break;
    case 0xC: grpC(op); break;
    case 0xD: grp9D(op, 1); break;
    case 0xE: grpE(op); break;
    default: cpu_exception(11, cpu.ppc, 34); break;
    }
}

static void cpu_reset(void) {
    int i; s64 t = cpu.cyc;
    for (i = 0; i < 8; i++) cpu.d[i] = cpu.a[i] = 0;
    cpu.cyc = t; cpu.s = 1; cpu.t = 0; cpu.imask = 7; cpu.stopped = 0; cpu.irq = 0; cpu.other_sp = 0;
    cpu.x = cpu.n = cpu.z = cpu.v = cpu.c = 0;
    cpu.a[7] = rd32a(0); cpu.pc = rd32a(4);
}
