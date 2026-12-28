/* z80.inc — процессор Z80 (звуковой): документированный набор + IXH/IXL, такты по даташиту. */

typedef struct {
    u8 a, f, b, c, d, e, h, l;
    u8 a_, f_, b_, c_, d_, e_, h_, l_;
    u16 ix, iy, sp, pc;
    u8 i, r, iff1, iff2, im, halted, irq, ei_delay;
    s64 cyc;                  /* время в тактах Z80 */
} Z80;
static Z80 z;

enum { FC = 1, FN = 2, FP = 4, FX = 8, FH = 16, FY = 32, FZ = 64, FS = 128 };
static u8 z_sz[256], z_szp[256];

static void z80_tables(void) {
    int i;
    for (i = 0; i < 256; i++) {
        int p = 0, b; for (b = 0; b < 8; b++) p ^= (i >> b) & 1;
        z_sz[i] = (u8)((i & (FS | FX | FY)) | (i ? 0 : FZ));
        z_szp[i] = (u8)(z_sz[i] | (p ? 0 : FP));
    }
}
static inline u8 zr(u16 a) { return zbus_r(a); }
static inline void zw(u16 a, u8 v) { zbus_w(a, v); }
static inline u8 zf8(void) { return zr(z.pc++); }
static inline u16 zf16(void) { u16 l = zf8(); return (u16)(l | (zf8() << 8)); }
static inline u16 zr16(u16 a) { u16 l = zr(a); return (u16)(l | (zr((u16)(a + 1)) << 8)); }
static inline void zw16(u16 a, u16 v) { zw(a, (u8)v); zw((u16)(a + 1), (u8)(v >> 8)); }
static inline void zpush(u16 v) { z.sp -= 2; zw16(z.sp, v); }
static inline u16 zpop(void) { u16 v = zr16(z.sp); z.sp += 2; return v; }
#define ZBC ((u16)((z.b << 8) | z.c))
#define ZDE ((u16)((z.d << 8) | z.e))
#define ZHL ((u16)((z.h << 8) | z.l))
static inline void sBC(u16 v) { z.b = (u8)(v >> 8); z.c = (u8)v; }
static inline void sDE(u16 v) { z.d = (u8)(v >> 8); z.e = (u8)v; }
static inline void sHL(u16 v) { z.h = (u8)(v >> 8); z.l = (u8)v; }

/* idx: 0 — HL, 1 — IX, 2 — IY */
static inline u16 zhlx(int idx) { return idx == 0 ? ZHL : idx == 1 ? z.ix : z.iy; }
static inline void zset_hlx(int idx, u16 v) { if (idx == 0) sHL(v); else if (idx == 1) z.ix = v; else z.iy = v; }

static u8 zget_r(int r, int idx) {
    switch (r) {
    case 0: return z.b; case 1: return z.c; case 2: return z.d; case 3: return z.e;
    case 4: return idx == 0 ? z.h : (u8)(zhlx(idx) >> 8);
    case 5: return idx == 0 ? z.l : (u8)zhlx(idx);
    default: return z.a;
    }
}
static void zset_r(int r, u8 v, int idx) {
    switch (r) {
    case 0: z.b = v; break; case 1: z.c = v; break; case 2: z.d = v; break; case 3: z.e = v; break;
    case 4: if (idx == 0) z.h = v; else zset_hlx(idx, (u16)((zhlx(idx) & 0xFF) | (v << 8))); break;
    case 5: if (idx == 0) z.l = v; else zset_hlx(idx, (u16)((zhlx(idx) & 0xFF00) | v)); break;
    default: z.a = v; break;
    }
}
static void z_alu(int op, u8 v) {
    int a = z.a, r, c = z.f & FC;
    switch (op) {
    case 0: case 1: /* ADD ADC */
        if (op == 0) c = 0;
        r = a + v + c;
        z.f = (u8)(z_sz[r & 255] | ((r >> 8) & FC) | ((a ^ v ^ r) & FH) | (((~(a ^ v) & (a ^ r)) >> 5) & FP));
        z.a = (u8)r; break;
    case 2: case 3: case 7: /* SUB SBC CP */
        if (op != 3) c = 0;
        r = a - v - c;
        z.f = (u8)(z_sz[r & 255] | ((r >> 8) & FC) | FN | ((a ^ v ^ r) & FH) | ((((a ^ v) & (a ^ r)) >> 5) & FP));
        if (op == 7) z.f = (u8)((z.f & ~(FX | FY)) | (v & (FX | FY))); else z.a = (u8)r;
        break;
    case 4: z.a &= v; z.f = (u8)(z_szp[z.a] | FH); break;
    case 5: z.a ^= v; z.f = z_szp[z.a]; break;
    default: z.a |= v; z.f = z_szp[z.a]; break;
    }
}
static u8 z_inc(u8 v) { v++; z.f = (u8)((z.f & FC) | z_sz[v] | ((v & 15) == 0 ? FH : 0) | (v == 0x80 ? FP : 0)); return v; }
static u8 z_dec(u8 v) { v--; z.f = (u8)((z.f & FC) | z_sz[v] | FN | ((v & 15) == 15 ? FH : 0) | (v == 0x7F ? FP : 0)); return v; }
static u16 z_add16(u16 a, u16 b) {
    u32 r = (u32)a + b;
    z.f = (u8)((z.f & (FS | FZ | FP)) | ((r >> 16) & FC) | (((a ^ b ^ r) >> 8) & FH) | ((r >> 8) & (FX | FY)));
    return (u16)r;
}
static int z_cc(int c) {
    static const u8 m[4] = {FZ, FC, FP, FS};
    int t = (z.f & m[c >> 1]) != 0; return (c & 1) ? t : !t;
}
static u8 z_rot(int op, u8 v) {
    int c;
    switch (op) {
    case 0: c = v >> 7; v = (u8)((v << 1) | c); break;
    case 1: c = v & 1; v = (u8)((v >> 1) | (c << 7)); break;
    case 2: c = v >> 7; v = (u8)((v << 1) | (z.f & FC)); break;
    case 3: c = v & 1; v = (u8)((v >> 1) | ((z.f & FC) << 7)); break;
    case 4: c = v >> 7; v = (u8)(v << 1); break;
    case 5: c = v & 1; v = (u8)((v >> 1) | (v & 0x80)); break;
    case 6: c = v >> 7; v = (u8)((v << 1) | 1); break;
    default: c = v & 1; v >>= 1; break;
    }
    z.f = (u8)(z_szp[v] | c); return v;
}
static void z_cb(int idx) {
    u16 a = 0; u8 op, v; int x, y, r;
    if (idx) { s8 d = (s8)zf8(); a = (u16)(zhlx(idx) + d); op = zf8(); } else op = zf8();
    x = op >> 6; y = (op >> 3) & 7; r = op & 7;
    if (idx || r == 6) {
        if (!idx) a = ZHL;
        v = zr(a);
        if (x == 1) { z.f = (u8)((z.f & FC) | FH | (z_szp[v & (1 << y)] & (FS | FZ | FP))); z.cyc += idx ? 16 : 12; return; }
        v = x == 0 ? z_rot(y, v) : x == 2 ? (u8)(v & ~(1 << y)) : (u8)(v | (1 << y));
        zw(a, v); if (idx && r != 6) zset_r(r, v, 0);
        z.cyc += idx ? 19 : 15; return;
    }
    v = zget_r(r, 0); z.cyc += 8;
    if (x == 1) { z.f = (u8)((z.f & FC) | FH | (z_szp[v & (1 << y)] & (FS | FZ | FP)) | (v & (FX | FY))); return; }
    v = x == 0 ? z_rot(y, v) : x == 2 ? (u8)(v & ~(1 << y)) : (u8)(v | (1 << y));
    zset_r(r, v, 0);
}
static void z_ed(void) {
    u8 op = zf8(); int x = op >> 6, y = (op >> 3) & 7, zz = op & 7; u16 t;
    if (x == 1) switch (zz) {
    case 0: { u8 v = 0xFF; z.f = (u8)((z.f & FC) | z_szp[v]); if (y != 6) zset_r(y, v, 0); z.cyc += 12; return; } /* IN r,(C) */
    case 1: z.cyc += 12; return;                                                                                   /* OUT (C),r */
    case 2: { /* ADC/SBC HL,rr */
        u32 hl = ZHL, v = (y >> 1) == 0 ? ZBC : (y >> 1) == 1 ? ZDE : (y >> 1) == 2 ? ZHL : z.sp, c = z.f & FC, r;
        if (y & 1) { r = hl + v + c; z.f = (u8)(((r >> 16) & FC) | (((hl ^ v ^ r) >> 8) & FH) | (((~(hl ^ v) & (hl ^ r)) >> 13) & FP)); }
        else { r = hl - v - c; z.f = (u8)(((r >> 16) & FC) | FN | (((hl ^ v ^ r) >> 8) & FH) | ((((hl ^ v) & (hl ^ r)) >> 13) & FP)); }
        z.f |= (u8)((r >> 8) & (FS | FX | FY)); if (!(r & 0xFFFF)) z.f |= FZ;
        sHL((u16)r); z.cyc += 15; return; }
    case 3: t = zf16();
        if (y & 1) { u16 v = zr16(t); switch (y >> 1) { case 0: sBC(v); break; case 1: sDE(v); break; case 2: sHL(v); break; default: z.sp = v; } }
        else zw16(t, (y >> 1) == 0 ? ZBC : (y >> 1) == 1 ? ZDE : (y >> 1) == 2 ? ZHL : z.sp);
        z.cyc += 20; return;
    case 4: { u8 v = z.a; z.a = 0; z_alu(2, v); z.cyc += 8; return; }
    case 5: z.pc = zpop(); z.iff1 = z.iff2; z.cyc += 14; return;
    case 6: { static const u8 ims[8] = {0, 0, 1, 2, 0, 0, 1, 2}; z.im = ims[y]; z.cyc += 8; return; }
    default:
        switch (y) {
        case 0: z.i = z.a; z.cyc += 9; return;
        case 1: z.r = z.a; z.cyc += 9; return;
        case 2: z.a = z.i; z.f = (u8)((z.f & FC) | z_sz[z.a] | (z.iff2 ? FP : 0)); z.cyc += 9; return;
        case 3: z.a = z.r; z.f = (u8)((z.f & FC) | z_sz[z.a] | (z.iff2 ? FP : 0)); z.cyc += 9; return;
        case 4: { u8 v = zr(ZHL); zw(ZHL, (u8)((v >> 4) | (z.a << 4))); z.a = (u8)((z.a & 0xF0) | (v & 15)); z.f = (u8)((z.f & FC) | z_szp[z.a]); z.cyc += 18; return; }
        case 5: { u8 v = zr(ZHL); zw(ZHL, (u8)((v << 4) | (z.a & 15))); z.a = (u8)((z.a & 0xF0) | (v >> 4)); z.f = (u8)((z.f & FC) | z_szp[z.a]); z.cyc += 18; return; }
        default: z.cyc += 8; return;
        }
    }
    if (x == 2 && zz < 4 && y >= 4) {
        int dir = (y & 1) ? -1 : 1, rep = y >= 6;
        z.cyc += 16;
        switch (zz) {
        case 0: { u8 v = zr(ZHL); zw(ZDE, v); sHL((u16)(ZHL + dir)); sDE((u16)(ZDE + dir)); sBC((u16)(ZBC - 1));
            z.f = (u8)((z.f & (FS | FZ | FC)) | (ZBC ? FP : 0));
            if (rep && ZBC) { z.pc -= 2; z.cyc += 5; } return; }
        case 1: { u8 v = zr(ZHL); int r = z.a - v; sHL((u16)(ZHL + dir)); sBC((u16)(ZBC - 1));
            z.f = (u8)((z.f & FC) | (z_sz[r & 255] & (FS | FZ)) | FN | ((z.a ^ v ^ r) & FH) | (ZBC ? FP : 0));
            if (rep && ZBC && (r & 255)) { z.pc -= 2; z.cyc += 5; } return; }
        default: z.b--; sHL((u16)(ZHL + dir)); if (rep && z.b) { z.pc -= 2; z.cyc += 5; } return;
        }
    }
    z.cyc += 8;
}

static void z80_step(void) {
    int idx = 0, x, y, zz, p, q; u8 op;
    if (z.irq && z.iff1 && !z.ei_delay) {
        z.halted = 0; z.iff1 = z.iff2 = 0; z.irq = 0;
        zpush(z.pc); z.pc = 0x38; z.cyc += 13; return;
    }
    z.ei_delay = 0;
    if (z.halted) { z.cyc += 4; return; }
    op = zf8(); z.r++;
    while (op == 0xDD || op == 0xFD) { idx = op == 0xDD ? 1 : 2; z.cyc += 4; op = zf8(); }
    x = op >> 6; y = (op >> 3) & 7; zz = op & 7; p = y >> 1; q = y & 1;
#define IXD(cost) (z.cyc += (cost), (u16)(zhlx(idx) + (s8)zf8()))
#define MEMHL(cost) (idx ? IXD(cost) : ZHL)
    switch (x) {
    case 0:
        switch (zz) {
        case 0:
            if (y == 0) { z.cyc += 4; return; }
            if (y == 1) { u8 t = z.a; z.a = z.a_; z.a_ = t; t = z.f; z.f = z.f_; z.f_ = t; z.cyc += 4; return; }
            { s8 d = (s8)zf8();
              if (y == 2) { z.b--; if (z.b) { z.pc = (u16)(z.pc + d); z.cyc += 13; } else z.cyc += 8; return; }
              if (y == 3 || z_cc(y - 4)) { z.pc = (u16)(z.pc + d); z.cyc += 12; } else z.cyc += 7;
              return; }
        case 1:
            if (!q) { u16 v = zf16(); switch (p) { case 0: sBC(v); break; case 1: sDE(v); break; case 2: zset_hlx(idx, v); break; default: z.sp = v; } z.cyc += 10; }
            else { zset_hlx(idx, z_add16(zhlx(idx), p == 0 ? ZBC : p == 1 ? ZDE : p == 2 ? zhlx(idx) : z.sp)); z.cyc += 11; }
            return;
        case 2:
            switch (y) {
            case 0: zw(ZBC, z.a); z.cyc += 7; return;
            case 1: z.a = zr(ZBC); z.cyc += 7; return;
            case 2: zw(ZDE, z.a); z.cyc += 7; return;
            case 3: z.a = zr(ZDE); z.cyc += 7; return;
            case 4: { u16 a = zf16(); zw16(a, zhlx(idx)); z.cyc += 16; return; }
            case 5: { u16 a = zf16(); zset_hlx(idx, zr16(a)); z.cyc += 16; return; }
            case 6: { u16 a = zf16(); z.cyc += 13; zw(a, z.a); return; }
            default: { u16 a = zf16(); z.cyc += 13; z.a = zr(a); return; }
            }
        case 3: {
            u16 v = p == 0 ? ZBC : p == 1 ? ZDE : p == 2 ? zhlx(idx) : z.sp; v = q ? (u16)(v - 1) : (u16)(v + 1);
            switch (p) { case 0: sBC(v); break; case 1: sDE(v); break; case 2: zset_hlx(idx, v); break; default: z.sp = v; }
            z.cyc += 6; return; }
        case 4: case 5:
            if (y == 6) { u16 a = MEMHL(8); u8 v = zr(a); zw(a, zz == 4 ? z_inc(v) : z_dec(v)); z.cyc += 11; }
            else { u8 v = zget_r(y, idx); zset_r(y, zz == 4 ? z_inc(v) : z_dec(v), idx); z.cyc += 4; }
            return;
        case 6:
            if (y == 6) { u16 a = MEMHL(5); zw(a, zf8()); z.cyc += 10; } else { zset_r(y, zf8(), idx); z.cyc += 7; }
            return;
        default:
            z.cyc += 4;
            switch (y) {
            case 0: { u8 c = z.a >> 7; z.a = (u8)((z.a << 1) | c); z.f = (u8)((z.f & (FS | FZ | FP)) | (z.a & (FX | FY)) | c); return; }
            case 1: { u8 c = z.a & 1; z.a = (u8)((z.a >> 1) | (c << 7)); z.f = (u8)((z.f & (FS | FZ | FP)) | (z.a & (FX | FY)) | c); return; }
            case 2: { u8 c = z.a >> 7; z.a = (u8)((z.a << 1) | (z.f & FC)); z.f = (u8)((z.f & (FS | FZ | FP)) | (z.a & (FX | FY)) | c); return; }
            case 3: { u8 c = z.a & 1; z.a = (u8)((z.a >> 1) | ((z.f & FC) << 7)); z.f = (u8)((z.f & (FS | FZ | FP)) | (z.a & (FX | FY)) | c); return; }
            case 4: { /* DAA */
                int a = z.a, adj = 0, c = z.f & FC;
                if ((z.f & FH) || (a & 15) > 9) adj = 6;
                if (c || a > 0x99) { adj |= 0x60; c = 1; }
                { int r = (z.f & FN) ? a - adj : a + adj;
                  z.f = (u8)((z.f & FN) | z_szp[r & 255] | ((a ^ r) & FH) | c); z.a = (u8)r; }
                return; }
            case 5: z.a = (u8)~z.a; z.f = (u8)((z.f & (FS | FZ | FP | FC)) | FH | FN | (z.a & (FX | FY))); return;
            case 6: z.f = (u8)((z.f & (FS | FZ | FP)) | FC | (z.a & (FX | FY))); return;
            default: z.f = (u8)(((z.f & (FS | FZ | FP | FC)) | ((z.f & FC) << 4) | (z.a & (FX | FY))) ^ FC); return;
            }
        }
    case 1:
        if (op == 0x76) { z.halted = 1; z.cyc += 4; return; }
        if (y == 6) { u16 a = MEMHL(8); z.cyc += 7; zw(a, zget_r(zz, 0)); return; }
        if (zz == 6) { u16 a = MEMHL(8); z.cyc += 7; zset_r(y, zr(a), 0); return; }
        zset_r(y, zget_r(zz, idx), idx); z.cyc += 4; return;
    case 2:
        if (zz == 6) { u16 a = MEMHL(8); z_alu(y, zr(a)); z.cyc += 7; } else { z_alu(y, zget_r(zz, idx)); z.cyc += 4; }
        return;
    default:
        switch (zz) {
        case 0: if (z_cc(y)) { z.pc = zpop(); z.cyc += 11; } else z.cyc += 5; return;
        case 1:
            if (!q) { u16 v = zpop(); switch (p) { case 0: sBC(v); break; case 1: sDE(v); break; case 2: zset_hlx(idx, v); break; default: z.a = (u8)(v >> 8); z.f = (u8)v; } z.cyc += 10; return; }
            switch (p) {
            case 0: z.pc = zpop(); z.cyc += 10; return;
            case 1: { u8 t;
#define XCH(r) t = z.r; z.r = z.r##_; z.r##_ = t
                XCH(b); XCH(c); XCH(d); XCH(e); XCH(h); XCH(l);
#undef XCH
                z.cyc += 4; return; }
            case 2: z.pc = zhlx(idx); z.cyc += 4; return;
            default: z.sp = zhlx(idx); z.cyc += 6; return;
            }
        case 2: { u16 a = zf16(); if (z_cc(y)) z.pc = a; z.cyc += 10; return; }
        case 3:
            switch (y) {
            case 0: z.pc = zf16(); z.cyc += 10; return;
            case 1: z_cb(idx); return;
            case 2: zf8(); z.cyc += 11; return;
            case 3: zf8(); z.a = 0xFF; z.cyc += 11; return;
            case 4: { u16 t = zr16(z.sp); zw16(z.sp, zhlx(idx)); zset_hlx(idx, t); z.cyc += 19; return; }
            case 5: { u8 t = z.d; z.d = z.h; z.h = t; t = z.e; z.e = z.l; z.l = t; z.cyc += 4; return; }
            case 6: z.iff1 = z.iff2 = 0; z.cyc += 4; return;
            default: z.iff1 = z.iff2 = 1; z.ei_delay = 1; z.cyc += 4; return;
            }
        case 4: { u16 a = zf16(); if (z_cc(y)) { zpush(z.pc); z.pc = a; z.cyc += 17; } else z.cyc += 10; return; }
        case 5:
            if (!q) { zpush(p == 0 ? ZBC : p == 1 ? ZDE : p == 2 ? zhlx(idx) : (u16)((z.a << 8) | z.f)); z.cyc += 11; return; }
            if (p == 0) { u16 a = zf16(); zpush(z.pc); z.pc = a; z.cyc += 17; return; }
            if (p == 2) { z_ed(); return; }
            z.cyc += 4; return;
        case 6: z_alu(y, zf8()); z.cyc += 7; return;
        default: zpush(z.pc); z.pc = (u16)(y * 8); z.cyc += 11; return;
        }
    }
}
static void z80_reset(void) {
    s64 t = z.cyc; memset(&z, 0, sizeof z); z.cyc = t; z.sp = 0x2000; z.a = z.f = 0xFF;
}
