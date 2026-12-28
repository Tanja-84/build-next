/* ym2612.inc — FM-синтезатор YM2612 (OPN2): 6 каналов по 4 оператора, огибающие, LFO, таймеры, ЦАП.
 * Написан по описаниям работы микросхемы: лог-синус и экспонента по 256 точек, огибающая 10 бит,
 * фаза 20 бит, ЦАП 9 бит с «лесенкой» дискретной YM2612. SSG-EG не поддержан (игре не нужен). */

typedef struct {
    u8 dt, mul, ks, ar, am, d1r, d2r, sl, rr; u16 tl;
    u32 phase, inc; int att; u8 state, key; int out;
} YmOp;
typedef struct {
    YmOp op[4]; u16 fnum; u8 block, fb, alg, ams, fms, panl, panr; int fb1, fb2; u8 latch;
} YmCh;
typedef struct {
    YmCh ch[6]; u16 sel; u8 regs[2][256]; u8 clean; /* clean: YM3438 без «лесенки» */
    u8 lfo_en, lfo_f; u16 lfo_t; u8 lfo_cnt;
    u8 ch3mode; u16 fn3[3]; u8 bl3[3], latch3;
    u32 egc; u8 egd;
    u8 dac_en; int dac;
    u16 ta; u8 tb; int tac, tbc; u8 tctl, status; u8 tbd;
    s64 busy_until; u32 busy_viol; s64 dac_last; u32 dac_cnt;
} YM;
static YM ym;
static u16 ym_sin[256], ym_exp[256];
static const u8 ym_dt[4][32] = {
    {0},
    {0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,8,8},
    {1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,16,16,16},
    {2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,17,19,20,22,22,22,22}
};
enum { EG_ATT, EG_DEC, EG_SUS, EG_REL };

static double ym_log2(double x) { /* без libm: ln через ряд atanh */
    int e = 0; double y, y2, s = 0, t; int k;
    while (x < 0.70710678118654752) { x *= 2; e--; }
    while (x > 1.41421356237309505) { x /= 2; e++; }
    y = (x - 1) / (x + 1); y2 = y * y; t = y;
    for (k = 1; k < 40; k += 2) { s += t / k; t *= y2; }
    return e + 2 * s / 0.69314718055994531;
}
static double ym_sinf(double x) { double t = x, s = 0; int k; for (k = 1; k < 24; k += 2) { s += t; t *= -x * x / ((k + 1) * (k + 2)); } return s; }
static double ym_pow2n(double x) { /* 2^-x, 0<=x<=1 */ double t = 1, s = 0, a = -x * 0.69314718055994531; int k; for (k = 1; k < 24; k++) { s += t; t *= a / k; } return s; }
static void ym_tables(void) {
    int i;
    for (i = 0; i < 256; i++) {
        double s = ym_sinf((i * 2 + 1) / 512.0 * 1.57079632679489662);
        ym_sin[i] = (u16)(-ym_log2(s) * 256.0 + 0.5);
        ym_exp[i] = (u16)(ym_pow2n((i + 1) / 256.0) * 2048.0 + 0.5);
    }
}
static inline int ym_kc(u32 fn, u32 bl) {
    u32 f11 = (fn >> 10) & 1, f10 = (fn >> 9) & 1, f9 = (fn >> 8) & 1, f8 = (fn >> 7) & 1;
    u32 n3 = f11 ? (f10 | f9 | f8) : (f10 & f9 & f8);
    return (int)((bl << 2) | (f11 << 1) | n3);
}
static u32 ym_pinc(const YmOp *o, u32 fn, u32 bl, int fms) {
    u32 f2 = fn << 1, inc; int kc = ym_kc(fn, bl), d;
    if (fms && ym.lfo_en) { /* ЧМ от LFO: треугольник, глубина в центах 3.4..80 */
        static const u16 depth[8] = {0, 8, 16, 24, 32, 47, 95, 190}; /* доли fnum / 4096 */
        int p = ym.lfo_cnt >> 2, t = p & 15, m; if (t & 8) t ^= 15;
        m = (int)((fn * depth[fms] * (u32)t) / (4096u * 7u / 2u));
        if (p & 16) f2 -= (u32)m; else f2 += (u32)m;
        f2 &= 0xFFF;
    }
    inc = (f2 << bl) >> 2;
    d = ym_dt[o->dt & 3][kc]; if (o->dt & 4) inc -= (u32)d; else inc += (u32)d;
    inc &= 0x1FFFF;
    return o->mul ? (inc * o->mul) & 0xFFFFF : inc >> 1;
}
static void ym_eg(YmOp *o, int kc) {
    int r, rate, sh, inc, idx;
    switch (o->state) { case EG_ATT: r = o->ar; break; case EG_DEC: r = o->d1r; break; case EG_SUS: r = o->d2r; break; default: r = o->rr * 2 + 1; }
    if (r == 0) return;
    rate = 2 * r + (kc >> (3 - o->ks)); if (rate > 63) rate = 63;
    if (rate < 2 && o->state != EG_REL) return;
    sh = rate < 48 ? 11 - (rate >> 2) : 0;
    if (ym.egc & ((1u << sh) - 1)) return;
    idx = (ym.egc >> sh) & 7;
    if (rate < 48) { static const u8 pat[4] = {0xAA, 0xBA, 0xEE, 0xFE}; inc = (pat[rate & 3] >> idx) & 1; }
    else if (rate >= 60) inc = 8;
    else { static const u8 pat[4] = {0x00, 0x88, 0xAA, 0xEE}; inc = (1 << ((rate >> 2) - 12)) << ((pat[rate & 3] >> idx) & 1); }
    if (!inc) return;
    if (o->state == EG_ATT) {
        if (rate < 62) o->att += ((~o->att) * inc) >> 4;
        if (o->att <= 0) { o->att = 0; o->state = EG_DEC; }
    } else {
        o->att += inc; if (o->att > 1023) o->att = 1023;
    }
}
static void ym_keyon(YmOp *o, int kc) {
    if (o->key) return;
    o->key = 1; o->phase = 0; o->state = EG_ATT;
    if (2 * o->ar + (kc >> (3 - o->ks)) >= 62) { o->att = 0; o->state = EG_DEC; }
}
static void ym_keyoff(YmOp *o) { if (o->key) { o->key = 0; o->state = EG_REL; } }

static inline int ym_opcalc(YmOp *o, int mod, int am) {
    u32 ph = ((o->phase >> 10) + (u32)mod) & 0x3FF, a, lv, idx = ph & 0xFF; int e = o->att + o->tl, v;
    if (am && o->am) e += am;
    if (e > 1023) e = 1023;
    if (ph & 0x100) idx ^= 0xFF;
    a = ym_sin[idx] + ((u32)e << 2);
    lv = a >> 8;
    v = lv > 13 ? 0 : (int)(((u32)ym_exp[a & 255] << 2) >> lv);
    return (ph & 0x200) ? -v : v;
}

static void ym_sample(int *outl, int *outr) {
    int i, k, L = 0, R = 0, am = 0;
    /* таймеры */
    if (ym.tctl & 1) { if (--ym.tac <= 0) { ym.tac = 1024 - ym.ta; if (ym.tctl & 4) ym.status |= 1; } }
    if (ym.tctl & 2) { if (++ym.tbd >= 16) { ym.tbd = 0; if (--ym.tbc <= 0) { ym.tbc = 256 - ym.tb; if (ym.tctl & 8) ym.status |= 2; } } }
    /* LFO */
    if (ym.lfo_en) {
        static const u8 per[8] = {108, 77, 71, 67, 62, 44, 8, 5};
        if (++ym.lfo_t >= per[ym.lfo_f]) { ym.lfo_t = 0; ym.lfo_cnt = (ym.lfo_cnt + 1) & 127; }
        am = ym.lfo_cnt < 64 ? ym.lfo_cnt * 2 : 126 - (ym.lfo_cnt & 63) * 2;
    }
    /* огибающие — раз в 3 отсчёта */
    if (++ym.egd >= 3) {
        ym.egd = 0; ym.egc++; if (ym.egc == 4096) ym.egc = 1;
        for (i = 0; i < 6; i++) for (k = 0; k < 4; k++) {
            YmOp *o = &ym.ch[i].op[k]; int kc;
            if (i == 2 && (ym.ch3mode) && k < 3) kc = ym_kc(ym.fn3[k], ym.bl3[k]); else kc = ym_kc(ym.ch[i].fnum, ym.ch[i].block);
            if (o->state == EG_DEC && o->att >= (o->sl == 15 ? 0x3E0 : o->sl << 5)) o->state = EG_SUS;
            ym_eg(o, kc);
        }
    }
    for (i = 0; i < 6; i++) {
        YmCh *c = &ym.ch[i]; YmOp *o = c->op; int s1, s2, s3, s4, out, a, fbv;
        static const u8 amsh[4] = {8, 3, 1, 0};
        a = am >> amsh[c->ams];
        fbv = c->fb ? (c->fb1 + c->fb2) >> (10 - c->fb) : 0;
        s1 = ym_opcalc(&o[0], fbv, a); c->fb2 = c->fb1; c->fb1 = s1;
        /* порядок операторов: S1 → S2 → S3 → S4 (o[0], o[1], o[2], o[3]) */
#define OP(n, m) ym_opcalc(&o[n], (m) >> 1, a)
        switch (c->alg) {
        case 0: s2 = OP(1, s1); s3 = OP(2, s2); s4 = OP(3, s3); out = s4; break;
        case 1: s2 = OP(1, 0); s3 = OP(2, s1 + s2); s4 = OP(3, s3); out = s4; break;
        case 2: s2 = OP(1, 0); s3 = OP(2, s2); s4 = OP(3, s1 + s3); out = s4; break;
        case 3: s2 = OP(1, s1); s3 = OP(2, 0); s4 = OP(3, s2 + s3); out = s4; break;
        case 4: s2 = OP(1, s1); s3 = OP(2, 0); s4 = OP(3, s3); out = s2 + s4; break;
        case 5: s2 = OP(1, s1); s3 = OP(2, s1); s4 = OP(3, s1); out = s2 + s3 + s4; break;
        case 6: s2 = OP(1, s1); s3 = OP(2, 0); s4 = OP(3, 0); out = s2 + s3 + s4; break;
        default: s2 = OP(1, 0); s3 = OP(2, 0); s4 = OP(3, 0); out = s1 + s2 + s3 + s4; break;
        }
#undef OP
        for (k = 0; k < 4; k++) {
            u32 inc;
            if (i == 2 && ym.ch3mode && k < 3) inc = ym_pinc(&o[k], ym.fn3[k], ym.bl3[k], c->fms);
            else inc = ym_pinc(&o[k], c->fnum, c->block, c->fms);
            o[k].phase = (o[k].phase + inc) & 0xFFFFF;
        }
        if (i == 5 && ym.dac_en) out = ym.dac;
        if (md_mute & (1u << i)) out = 0;
        if (out > 8191) out = 8191; else if (out < -8192) out = -8192;
        out >>= 5; /* 9-битный ЦАП */
        if (ym.clean) { if (c->panl) L += out * 3; if (c->panr) R += out * 3; continue; }
        /* «лесенка» дискретной YM2612: ступень вокруг нуля; у выключенной стороны остаётся её постоянная часть */
        if (out >= 0) { L += c->panl ? out * 3 + 12 : 12; R += c->panr ? out * 3 + 12 : 12; }
        else { L += c->panl ? (out + 1) * 3 - 12 : -12; R += c->panr ? (out + 1) * 3 - 12 : -12; }
    }
    *outl = L; *outr = R;
}

static void ym_write(int port, u8 v, s64 now) {
    if (now < ym.busy_until) ym.busy_viol++;
    if (!(port & 1)) { ym.sel = (u16)(((port >> 1) << 8) | v); ym.busy_until = now + 17; return; }
    {   /* адресная защёлка одна: данные идут по последнему выбранному адресу с любого порта */
        int pt = ym.sel >> 8, r = ym.sel & 0xFF, c = r & 3; YmCh *ch; YmOp *o;
        static const u8 opmap[4] = {0, 2, 1, 3}; /* регистры идут S1, S3, S2, S4 */
        ym.busy_until = now + ((r >= 0x21 && r < 0xA0) ? (r == 0x2A ? 32 : 83) : 47);
        ym.regs[pt][r] = v;
        if (r < 0x30) {
            if (pt) return;
            switch (r) {
            case 0x22: ym.lfo_en = (v >> 3) & 1; ym.lfo_f = v & 7; if (!ym.lfo_en) { ym.lfo_cnt = 0; ym.lfo_t = 0; } break;
            case 0x24: ym.ta = (u16)((ym.ta & 3) | (v << 2)); break;
            case 0x25: ym.ta = (u16)((ym.ta & 0x3FC) | (v & 3)); break;
            case 0x26: ym.tb = v; break;
            case 0x27:
                if ((v & 1) && !(ym.tctl & 1)) ym.tac = 1024 - ym.ta;
                if ((v & 2) && !(ym.tctl & 2)) { ym.tbc = 256 - ym.tb; ym.tbd = 0; }
                ym.tctl = v; ym.ch3mode = (v >> 6) & 3;
                if (v & 16) ym.status &= (u8)~1; if (v & 32) ym.status &= (u8)~2;
                break;
            case 0x28: {
                int n = v & 7, k; if ((n & 3) == 3) break; n = n < 4 ? n : n - 1; ch = &ym.ch[n];
                for (k = 0; k < 4; k++) if (v & (0x10 << k)) {
                    int kc = (n == 2 && ym.ch3mode && k < 3) ? ym_kc(ym.fn3[k], ym.bl3[k]) : ym_kc(ch->fnum, ch->block);
                    ym_keyon(&ch->op[k], kc);
                } else ym_keyoff(&ch->op[k]);
                break; }
            case 0x2A: ym.dac = ((int)v - 128) << 6; ym.dac_cnt++; ym.dac_last = now; break;
            case 0x2B: ym.dac_en = v >> 7; break;
            }
            return;
        }
        if (c == 3) return;
        ch = &ym.ch[pt * 3 + c]; o = &ch->op[opmap[(r >> 2) & 3]];
        switch (r >> 4) {
        case 3: o->dt = (v >> 4) & 7; o->mul = v & 15; break;
        case 4: o->tl = (u16)((v & 127) << 3); break;
        case 5: o->ks = v >> 6; o->ar = v & 31; break;
        case 6: o->am = v >> 7; o->d1r = v & 31; break;
        case 7: o->d2r = v & 31; break;
        case 8: o->sl = v >> 4; o->rr = v & 15; break;
        case 10:
            switch ((r >> 2) & 3) {
            case 0: ch->fnum = (u16)(((ch->latch & 7) << 8) | v); ch->block = (ch->latch >> 3) & 7; break;
            case 1: ch->latch = v; break;
            case 2: { static const u8 m[3] = {2, 0, 1}; if (!pt) { ym.fn3[m[c]] = (u16)(((ym.latch3 & 7) << 8) | v); ym.bl3[m[c]] = (ym.latch3 >> 3) & 7; } break; }
            default: if (!pt) ym.latch3 = v; break;
            }
            break;
        case 11:
            if (((r >> 2) & 3) == 0) { ch->alg = v & 7; ch->fb = (v >> 3) & 7; }
            else if (((r >> 2) & 3) == 1) { ch->panl = v >> 7; ch->panr = (v >> 6) & 1; ch->ams = (v >> 4) & 3; ch->fms = v & 7; }
            break;
        }
    }
}
static void ym_reset(void) {
    int i, k; u8 cl = ym.clean; memset(&ym, 0, sizeof ym); ym.clean = cl; ym.egc = 1; ym.dac = 0;
    for (i = 0; i < 6; i++) { ym.ch[i].panl = ym.ch[i].panr = 1; for (k = 0; k < 4; k++) { ym.ch[i].op[k].att = 1023; ym.ch[i].op[k].state = EG_REL; } }
    ym.tac = 1024; ym.tbc = 256;
}
