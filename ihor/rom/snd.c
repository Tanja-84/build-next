/* snd.c — секвенсор: 5 каналов FM, 3 PSG, шум, ударные; эффекты отбирают канал у музыки и возвращают его.
 * Работает в VBlank. Записи в YM2612 копятся в кольце и уходят в Z80 порциями — прерывание никогда не ждёт. */
#include "hw.h"
#include "assets.h"
#include "snd.h"
u8 opt_music = 1, opt_sfx = 1, opt_voice = 1;
u16 mus_now, mus_beat;                                        /* что играет; счётчик долей (для анимаций в такт) */

/* ---------- кольцо команд Z80 ---------- */
#define CQ 1024
static u8 cq[CQ]; static u16 cq_w, cq_r;
INLINE void cmd(u8 t, u8 a, u8 b, u8 c) { u8 *q = &cq[cq_w]; q[0] = t; q[1] = a; q[2] = b; q[3] = c; cq_w = (cq_w + 4) & (CQ - 1); }
static void cq_send(void) { u16 room, n; if (cq_w == cq_r) return; room = z80_room(); while (room && cq_w != cq_r) { n = (u16)((cq_w > cq_r ? cq_w - cq_r : CQ - cq_r) >> 2); if (n > room) n = room; z80_put(&cq[cq_r], n); cq_r = (u16)((cq_r + n * 4) & (CQ - 1)); room -= n; } }

/* ---------- дорожка ---------- */
enum { C_FM1, C_FM2, C_FM3, C_FM4, C_FM5, C_DAC, C_P1, C_P2, C_P3, C_NOI, NCH };
typedef struct {
    const u8 *p, *loop;
    u8 on, ch, wait, len, gate, inst, vol, pan;
    u8 porta, vib_d, vib_s, vib_w, vib_c, vib_p, arp, arp_i;
    u8 env, env_i, env_v, key; s8 bend, det, tr; u8 sfx, dirty, cut, calm;      /* calm — нота ровная: до следующего события каналу ничего не нужно */
    s16 pit, tgt; u16 last;
    const u8 *ev;
} Trk;
#define NSFXT 4
static Trk mt[NCH], st[NSFXT]; static u8 own[NCH];             /* канал занят эффектом: номер+1 */
volatile u16 mus_pos; volatile u8 mus_rush = 1; static u16 tempo, tacc; static u8 fade, fade_on, duck, duck_v, att_now; static u8 mticks;
static u16 pcm_left; static u8 pcm_prio, voice_on;
static volatile u8 req_mus = 0xFF, req_stop, req_fade; static volatile u16 rq[8]; static volatile s8 rqp[8], rqv[8]; static volatile u8 rq_w, rq_r;
static u8 recent[4]; static u8 recent_t[4], recent_i;
static u32 srnd = 0x1234567; static u16 r16(void) { srnd = srnd * 0x41C64E6Dul + 12345; return (u16)(srnd >> 16); }

#define SND A8(SND_DATA)
#define RD16(p) ((u16)(((p)[0] << 8) | (p)[1]))
#define RD32(p) (((u32)RD16(p) << 16) | RD16((p) + 2))

static const u8 kc[5] = {0, 1, 2, 4, 5};
INLINE void fmw(u8 ch, u8 reg, u8 v) { if (ch < 3) cmd(0, (u8)(reg + ch), v, 0); else cmd(1, (u8)(reg + ch - 3), v, 0); }
static u8 can(const Trk *t) { return t->sfx || !own[t->ch]; }

static void key_off(Trk *t) {
    t->key = 0;
    if (!can(t)) return;
    if (t->ch < 5) cmd(0, 0x28, kc[t->ch], 0);
    else if (t->ch >= C_P1) psg_out((u8)(0x9F | ((t->ch - C_P1) << 5)));
}
static void fm_vol(Trk *t) { /* громкость — на несущих операторах */
    const u8 *in = A8(SND_INST) + t->inst * 32; u8 k, m = in[30]; s16 a = (s16)((127 - t->vol) + (t->sfx ? 0 : att_now));
    static const u8 ro[4] = {0x40, 0x44, 0x48, 0x4C};
    if (!can(t)) return;
    for (k = 0; k < 4; k++) if (m & (1 << k)) { s16 v = (s16)(in[2 + k * 7 + 1] + a); fmw(t->ch, ro[k], v > 127 ? 127 : (u8)v); }
}
static void fm_inst(Trk *t) {
    const u8 *in = A8(SND_INST) + t->inst * 32; u8 k, r;
    static const u8 reg[7] = {0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90};
    if (!can(t)) { t->dirty = 1; return; }
    t->dirty = 0; cmd(0, 0x28, kc[t->ch], 0);
    fmw(t->ch, 0xB0, in[0]);
    for (k = 0; k < 4; k++) for (r = 0; r < 7; r++) { u8 v = in[2 + k * 7 + r]; if (r == 1 && (in[30] & (1 << k))) continue; fmw(t->ch, (u8)(reg[r] + k * 4), v); }
    fmw(t->ch, 0xB4, (u8)(t->pan | in[1])); fm_vol(t);
}
static void freq(Trk *t, s16 p) {
    static const u8 oct[32] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10};
    u8 o; u16 v; const u16 *tab;
    if (p < 0) p = 0;
    o = oct[p >> 8]; p -= (s16)((o << 9) + (o << 8));
    if (t->ch < 5) {
        tab = A16(SND_FNUM); if (o > 7) o = 7;
        v = (u16)((o << 11) | tab[p >> 2]); if (v == t->last || !can(t)) return; t->last = v;
        fmw(t->ch, 0xA4, (u8)(v >> 8)); fmw(t->ch, 0xA0, (u8)v);
    } else {
        tab = A16(SND_PER); v = (u16)(tab[p >> 2] >> o); if (v > 1023) v = 1023; if (v == t->last || !can(t)) return; t->last = v;
        psg_out((u8)(0x80 | ((t->ch - C_P1) << 5) | (v & 15))); psg_out((u8)(v >> 4));
    }
}
static void psg_vol(Trk *t, u8 e) { s16 a = (s16)(e + ((127 - t->vol) >> 3) + (t->sfx ? 0 : att_now >> 2)); if (a > 15) a = 15; if (can(t)) psg_out((u8)(0x90 | ((t->ch - C_P1) << 5) | a)); }
static void pcm_play(u32 off, u16 frames, u8 prio) { u32 a = (u32)A8(off); cmd(3, (u8)a, (u8)(0x80 | ((a >> 8) & 0x7F)), (u8)(a >> 15)); pcm_left = (u16)(frames + 3); pcm_prio = prio; }

static void note_on(Trk *t, u8 n, u8 legato) {
    s16 p = (s16)((n + t->tr) * 64);
    if (t->ch == C_DAC) { const u16 *k = A16(SND_KIT); if (n < k[0]) { u16 a = k[1 + n]; cmd(2, (u8)a, (u8)(a >> 8), 0); } return; }
    if (t->ch == C_NOI) { if (can(t)) psg_out((u8)(0xE0 | (n & 7))); t->env_i = 0; t->env_v = 0; t->ev = SND + RD16(SND + 4 + t->env * 2); t->key = 1; return; }
    t->tgt = p; if (!t->porta || !t->key) t->pit = p;
    t->vib_c = t->vib_w; if (!legato) t->vib_p = 0; t->arp_i = 0;
    if (t->ch < 5) {
        if (t->dirty) fm_inst(t);
        if (!legato && can(t)) cmd(0, 0x28, kc[t->ch], 0);
        t->last = 0xFFFF; freq(t, (s16)(t->pit + t->det));
        if (!legato && can(t)) cmd(0, 0x28, (u8)(0xF0 | kc[t->ch]), 0);
    } else { if (!legato) { t->env_i = 0; t->ev = SND + RD16(SND + 4 + t->env * 2); } t->last = 0xFFFF; freq(t, (s16)(t->pit + t->det)); }
    t->key = 1;
}
static void trk_end(Trk *t) { key_off(t); t->on = 0; if (t->sfx) { own[t->ch] = 0; mt[t->ch].dirty = 1; mt[t->ch].last = 0xFFFF; mt[t->ch].calm = 0; } }
static void trk_tick(Trk *t) {
    const u8 *p;
    if (--t->wait) { if (t->wait == t->gate && t->key) key_off(t); return; }
    p = t->p; t->calm = 0;
    for (;;) {
        u8 c = *p++;
        if (c < 0x60) { note_on(t, c, 0); break; }
        if (c & 0x80) {
            if (c < 0xC0) { t->len = (u8)((c & 63) + 1); continue; }
            switch (c) {
            case 0xC0: t->inst = *p++; if (t->ch < 5) fm_inst(t); break;
            case 0xC1: t->vol = *p++; if (t->ch >= 5) t->dirty = 1; else if (!t->dirty) fm_vol(t); break;
            case 0xC2: t->porta = *p++; break;
            case 0xC3: t->vib_d = p[0]; t->vib_s = p[1]; t->vib_w = p[2]; p += 3; break;
            case 0xC4: t->pan = *p++; if (t->ch < 5 && can(t)) fmw(t->ch, 0xB4, (u8)(t->pan | A8(SND_INST)[t->inst * 32 + 1])); break;
            case 0xC5: t->det = (s8)*p++; if (t->ch >= 5) t->dirty = 1; break;
            case 0xC6: t->arp = *p++; break;
            case 0xC7: t->env = *p++; break;
            case 0xC8: t->gate = *p++; break;
            case 0xC9: t->bend = (s8)*p++; break;
            case 0xCA: t->len = *p++; break;
            case 0xFD: t->loop = p; break;
            case 0xFE: if (t->loop) p = t->loop; else { trk_end(t); return; } break;
            default: trk_end(t); return;
            }
            continue;
        }
        if (c == 0x60) { if (t->key) key_off(t); } else if (c == 0x62) note_on(t, *p++, 1);
        break;
    }
    t->p = p; t->wait = t->len;
}
static u8 beat30, att_new;              /* дрожание FM-голосов считаем через кадр, по очереди: на слух то же, а время вдвое */
/* Кому в этом кадре делать нечего: FM тянет ровную ноту, PSG стоит на полке огибающей. Спрашивают до вызова — таких большинство */
INLINE int idle(Trk *t) {
    if (t->bend || t->arp || t->pit != t->tgt) return 0;
    if (t->ch < 5) {
        if (!t->vib_d) return t->last != 0xFFFF;
        if (t->sfx || !((beat30 ^ t->ch) & 1)) return 0;
        if (t->vib_c) t->vib_c--; else t->vib_p += t->vib_s;
        return 1;
    }
    return !t->vib_d && !t->dirty && !att_new && t->env_v < 15 && t->ev[t->env_i] == 0xFE && (t->last != 0xFFFF || t->ch == C_NOI);
}
static void trk_frame(Trk *t) {
    s16 p;
    if (t->ch != C_NOI) {
        if (t->pit != t->tgt) { s16 d = t->tgt - t->pit, s = t->porta; if (d > 0) { if (d > s) d = s; } else if (d < -s) d = -s; t->pit += d; }
        if (t->bend) { t->pit += t->bend; t->tgt = t->pit; }
        p = (s16)(t->pit + t->det);
        if (t->arp) { u8 k = (u8)(t->arp_i >> 1); if (++t->arp_i >= 6) t->arp_i = 0; if (k == 1) p += (t->arp >> 4) * 64; else if (k == 2) p += (t->arp & 15) * 64; }
        if (t->vib_d) { if (t->vib_c) t->vib_c--; else { s16 w; t->vib_p += t->vib_s; w = (s16)(t->vib_p & 127); w = w < 64 ? w - 32 : 96 - w; p += (s16)(w * t->vib_d) >> 5; } }
        if (t->ch < 5) { freq(t, p); return; }
        freq(t, p);
    }
    { u8 v = t->ev[t->env_i]; if (v == 0xFF) { t->env_i = t->ev[t->env_i + 1]; v = t->ev[t->env_i]; } if (v != 0xFE) { t->env_i++; t->env_v = v; } t->dirty = 0; psg_vol(t, t->env_v); if (t->env_v >= 15 && v == 0xFE) key_off(t); }
}

INLINE void trk_run(Trk *t) { if (t->ch == C_DAC) return; if (!idle(t)) trk_frame(t); else if (!t->vib_d) t->calm = 1; }

/* ---------- запуск ---------- */
static void all_off(void) { u16 i; for (i = 0; i < 5; i++) if (!own[i]) cmd(0, 0x28, kc[i], 0); for (i = 0; i < 4; i++) if (!own[C_P1 + i]) psg_out((u8)(0x9F | (i << 5))); }
static void start_mus(u8 id) {
    const u8 *s; u16 i, n; const u8 *b = A8(SND_SONGS);
    for (i = 0; i < NCH; i++) mt[i].on = 0;
    all_off(); mus_now = id; fade_on = 0; fade = 0; mus_beat = 0; mticks = 0; mus_pos = 0; if (!id || !opt_music) return;
    s = b + RD32(b + id * 4u); if (s == b) return;
    tempo = RD16(s); n = s[2]; s += 4;
    for (i = 0; i < n; i++, s += 4) { Trk *t = &mt[s[0]]; memset(t, 0, sizeof *t); t->on = 1; t->ch = s[0]; t->p = b + ((u32)s[1] << 16 | RD16(s + 2)); t->wait = 1; t->len = 24; t->vol = 100; t->pan = 0xC0; t->dirty = 1; t->last = 0xFFFF; t->ev = SND + RD16(SND + 4); }
    tacc = 256;
}
static void start_sfx(u16 id, s8 pan, s8 semis) {
    const u8 *b = A8(SND_FX), *s; u16 i, n; u8 pr, fl;
    if (id >= RD16(b)) return;
    s = b + RD16(b + 2 + id * 2); if (s == b) return;
    pr = s[0]; fl = s[3];
    n = s[2];
    if (s[1] == 1) { if (!pcm_left || pcm_prio <= pr) pcm_play(RD32(s + 4), RD16(s + 8), pr); s += 8; }      /* цифровой звук; слои FM и шума — следом */
    for (i = 0; i < n; i++) {
        const u8 *h = s + 4 + i * 4; u8 ch = h[0], k, j = NSFXT; Trk *t; s8 tr = semis;
        if (own[ch]) { t = &st[own[ch] - 1]; if (t->cut > pr) continue; j = (u8)(own[ch] - 1); }
        else for (k = 0; k < NSFXT; k++) if (!st[k].on) { j = k; break; }
        if (j == NSFXT) continue;
        if (fl & 1) tr = (s8)((r16() % 5) - 2);
        t = &st[j]; if (own[ch]) key_off(t); memset(t, 0, sizeof *t); t->sfx = 1; t->on = 1; t->ch = ch; t->cut = pr; t->p = b + RD16(h + 2); t->wait = 1; t->len = 1; t->vol = 127; t->tr = tr; t->dirty = 1; t->last = 0xFFFF; t->ev = SND + RD16(SND + 4);
        t->pan = pan < 0 ? 0x80 : pan > 0 ? 0x40 : 0xC0; own[ch] = (u8)(j + 1);
    }
}
void snd_tick(void) {
    u16 i; u8 a;
    if (req_stop) { req_stop = 0; start_mus(0); }
    if (req_fade) { req_fade = 0; if (mus_now) fade_on = 1; }
    if (req_mus != 0xFF) { u8 m = req_mus; req_mus = 0xFF; start_mus(m); }
    while (rq_r != rq_w) { start_sfx(rq[rq_r], rqp[rq_r], rqv[rq_r]); rq_r = (rq_r + 1) & 7; }
    for (i = 0; i < 4; i++) if (recent_t[i]) recent_t[i]--;
    if (pcm_left && !--pcm_left) { pcm_prio = 0; if (voice_on) { voice_on = 0; } }
    if (fade_on) { if ((fade += 2) >= 60) { start_mus(0); } }
    { u8 want = (u8)((duck ? 9 : 0) + (voice_on ? 9 : 0)); if (duck_v < want) duck_v++; else if (duck_v > want) duck_v--; }
    a = (u8)(fade + duck_v); att_new = a != att_now; if (att_new) { att_now = a; for (i = 0; i < 5; i++) if (mt[i].on && !mt[i].dirty) fm_vol(&mt[i]); for (i = C_P1; i < NCH; i++) mt[i].calm = 0; for (i = 0; i < NSFXT; i++) st[i].calm = 0; }
    beat30++;
    if (mus_now) {
        tacc += mus_rush == 1 ? tempo : (u16)(tempo * mus_rush); mus_pos += mus_rush; while (tacc >= 256) { tacc -= 256; if (++mticks >= 24) { mticks = 0; mus_beat++; } for (i = 0; i < NCH; i++) if (mt[i].on) trk_tick(&mt[i]); }
        { Trk *t = mt; for (i = NCH; i; i--, t++) if (t->on && t->key && !t->calm) trk_run(t); }
    }
    for (i = 0; i < NSFXT; i++) if (st[i].on) { Trk *t = &st[i]; trk_tick(t); if (t->on && t->key && !t->calm) trk_run(t); }
    cq_send();
}

/* ---------- снаружи ---------- */
void snd_init(void) {
    static const u8 setup[][3] = {{0, 0x22, 0x0B}, {0, 0x28, 0}, {0, 0x28, 1}, {0, 0x28, 2}, {0, 0x28, 4}, {0, 0x28, 5}, {0, 0x28, 6}, {1, 0xB6, 0xC0}}; u16 i;
    z80_kit(A8(SND_KITPCM), SND_KITPCM_SIZE);
    for (i = 0; i < ARRLEN(setup); i++) cmd(setup[i][0], setup[i][1], setup[i][2], 0);
    for (i = 0; i < 4; i++) psg_out((u8)(0x9F | (i << 5)));
}
void mus_play(u16 id) { if (id == mus_now && !fade_on && id) return; req_mus = (u8)id; }
void mus_restart(u16 id) { req_mus = (u8)id; }
void mus_stop(void) { req_stop = 1; } void mus_fade(void) { req_fade = 1; } void mus_duck(int on) { duck = (u8)on; }
static void push(u16 id, s8 pan, s8 vol) {
    u16 i; u8 n = (u8)((rq_w + 1) & 7);
    if (!id || !opt_sfx || n == rq_r) return;
    for (i = 0; i < 4; i++) if (recent[i] == id && recent_t[i]) return;
    recent[recent_i] = (u8)id; recent_t[recent_i] = 4; recent_i = (recent_i + 1) & 3;
    rq[rq_w] = id; rqp[rq_w] = pan; rqv[rq_w] = vol; rq_w = n;
}
void sfx(u16 id) { push(id, 0, 0); } void sfx_tr(u16 id, s8 semis) { push(id, 0, semis); }
extern s16 cam_x, cam_y;
void sfx_at(u16 id, s16 px, s16 py) { s16 x = (s16)(px - cam_x), y = (s16)(py - cam_y); if (x < -80 || x > 400 || y < -70 || y > 240) return; push(id, x < 70 ? -1 : x > 250 ? 1 : 0, 0); }
void voice(u16 id) { /* слова важнее эффектов; музыка на это время тише */
    const u8 *t = A8(SND_VOICES), *e; u16 s;
    if (!id || !opt_voice || id >= RD16(t)) return;
    e = t + 2 + id * 6; if (!RD16(e + 4)) return;
    s = irq_save(); pcm_play(RD32(e), RD16(e + 4), 9); voice_on = 1; irq_restore(s);
}
int voice_busy(void) { return voice_on; }
