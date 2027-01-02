/* hw.c — низкоуровневый слой: VDP, DMA, VBlank, палитры, пады и мышь, шина Z80, SRAM. */
#include "hw.h"
#include "snd.h"

volatile u16 vbl_count, frame_no;
SprEnt sat[80]; u16 sat_n;
extern s16 cur_x, cur_y; extern u8 ptr_on; u8 cur_next; static u8 cur_live, snd_busy;     /* курсор — нулевой спрайт: сдвиг его рисунка + 1; 0 — на этой картине его нет */
s16 scr_ax, scr_ay, scr_bx, scr_by;
u8 hs_mode; u16 hs_lines[224 * 2];
u16 pal_cur[64], pal_dst[64]; u8 pal_dirty;
static u16 pal_step, pal_wait, pal_every;
static volatile u8 frame_ready;
static u8 reg1 = 0x34;
u32 rnd_state = 0x1D2C3B4A;

/* Задание DMA — готовые слова для порта VDP: адреса регистров стоят с запуска, очередь дописывает только байты данных.
 * Поэтому в гашении на задание уходит пять пересылок (около ста тактов), а не расчёт. */
typedef struct { u8 r20, len_hi, r19, len_lo, r23, src_hi, r22, src_mid, r21, src_lo, r15, step; u32 cmd; } DmaJob;
#define DMAQ 104
static DmaJob dmaq[DMAQ], jfix[3]; static u16 dmaq_n, dmaq_words;   /* постоянные: спрайты, построчная прокрутка, палитра */
#define DMA_BUDGET 3250          /* слов за VBlank: 38 строк по 205 байт минус спрайты, палитра и вход в прерывание */
#define DMA_COST 28              /* накладные одного задания в словах: 124 такта — четверть строки */
static u16 arena[DMA_ARENA]; static u16 arena_n;
u8 pal_split; static u8 split_ln; u16 pal_panel[64];  /* вторая палитра: нижняя панель, включается по HInt */
static u16 pal_live[64];                                      /* её копия, которую берёт HInt: меняется после гашения, вместе с тайлами и клетками панели */

/* Кадр отдан, но гашение его ещё не забрало: всё, что пишет в списки кадра (спрайты, очередь DMA, копия панели), сперва ждёт здесь.
 * Поэтому опоздавший кадр можно оставить лучу (frame_post) и сразу считать следующий шаг мира. */
void frame_sync(void) { extern void idle_wait(volatile u8 *f); if (frame_ready) idle_wait(&frame_ready); }
void spr_begin(void) { frame_sync(); sat_n = 0; cur_next = 0; }

/* ---------- DMA ---------- */
void dma_flush(const DmaJob *j, u16 n);                    /* boot.s */
static void job_set(DmaJob *j, u32 src, u16 words, u8 step, u32 cmd) {
    src >>= 1; j->len_hi = (u8)(words >> 8); j->len_lo = (u8)words; j->src_lo = (u8)src; j->src_mid = (u8)((u16)src >> 8); j->src_hi = (u8)(src >> 16); j->step = step; j->cmd = cmd | 0x80;
}
static void job_init(DmaJob *j) { j->r20 = 0x94; j->r19 = 0x93; j->r23 = 0x97; j->r22 = 0x96; j->r21 = 0x95; j->r15 = 0x8F; }
static void dma_init(void) {
    u16 i; for (i = 0; i < DMAQ; i++) job_init(&dmaq[i]);
    for (i = 0; i < 3; i++) job_init(&jfix[i]);
    job_set(&jfix[0], (u32)sat, 4, 2, CMD_VRAM_W(VRAM_SAT)); job_set(&jfix[1], (u32)hs_lines, 448, 2, CMD_VRAM_W(VRAM_HSCROLL)); job_set(&jfix[2], (u32)pal_cur, 64, 2, CMD_CRAM_W(0));
}
static void push(u32 src, u16 vram, u16 words, u8 step) {
    if (frame_ready) frame_sync();
    if (dmaq_n < DMAQ) { job_set(&dmaq[dmaq_n++], src, words, step, CMD_VRAM_W(vram)); dmaq_words += words + DMA_COST; }
}
void dma_push(const void *src, u16 vram, u16 words) {
    u32 s = (u32)src; u16 room = (u16)-(u16)(s >> 1);       /* источник не должен пересекать границу 128 КБ */
    if (room && words > room) { push(s, vram, room, 2); s += (u32)room * 2; vram += (u16)(room * 2); words -= room; }
    push(s, vram, words, 2);
}
void dma_push_col(const void *src, u16 vram, u16 words) { push((u32)src, vram, words, 128); }
static u16 win_cost;                                          /* сколько слов гашения ждут клетки панели */
u16 dma_room(void) { u16 have, used; if (frame_ready) frame_sync(); have = hs_mode ? DMA_BUDGET - 450 : DMA_BUDGET; used = dmaq_words + win_cost + DMA_COST; return (dmaq_n >= DMAQ - 12 || used >= have) ? 0 : (u16)(have - used); }
u16 *dma_alloc(u16 words) { u16 *p; if (frame_ready) frame_sync(); if (arena_n + words > DMA_ARENA) return NULL; p = &arena[arena_n]; arena_n += words; return p; }
void dma_now(const void *src, u16 vram, u16 words) {
    static DmaJob j; u32 a = (u32)src; u16 s = irq_save(); job_init(&j);
    while (words) { u16 room = (u16)-(u16)(a >> 1), n = room && words > room ? room : words; job_set(&j, a, n, 2, CMD_VRAM_W(vram)); dma_flush(&j, 1); a += (u32)n * 2; vram += (u16)(n * 2); words -= n; }
    irq_restore(s);
}
/* Закрыть прерывания для записи в VDP. Если экран делится на две палитры, сперва пропустить строку смены и начало гашения:
 * иначе панель на кадр вспыхнет красками поля, а поле — красками панели. Под замком — не больше сорока слов. */
u16 vdp_lock(void) {
    if (pal_split) for (;;) { u16 v = vdp_line(); if ((u16)(v - split_ln + 11) >= 13 && (u16)(v - 213) >= 13) break; }
    return irq_save();
}
void vram_fill(u16 vram, u16 val, u16 words) {
    u32 v = ((u32)val << 16) | val;
    if (reg1 == 0x34 && !pal_split && words > 64 && !((val ^ (val >> 8)) & 255)) {      /* экран погашен: заливает сам VDP, сто слов за строку. Под замком — не больше десяти строк */
        while (words) {
            u16 n = words > 512 ? 512 : words, b = (u16)(n * 2 - 1), s = irq_save();
            vdp_ctrl(0x8F01); vdp_ctrl((u16)(0x9300 | (b & 255))); vdp_ctrl((u16)(0x9400 | (b >> 8))); vdp_ctrl(0x9780); vdp_ctrl32(CMD_VRAM_W(vram) | 0x80); vdp_data(val);
            while (vdp_stat() & 2) {}
            vdp_ctrl(0x8F02); irq_restore(s); vram += (u16)(n * 2); words -= n;
        }
        return;
    }
    while (words) {
        u16 n = words > 32 ? 32 : words, k = n >> 1, s = vdp_lock();
        vdp_ctrl32(CMD_VRAM_W(vram)); while (k--) vdp_data32(v); if (n & 1) vdp_data(val);
        irq_restore(s); vram += (u16)(n * 2); words -= n;
    }
}
/* Нижняя панель, ряды 19..27: клетки копятся в копии и уходят в гашение последними, вслед за своими тайлами. Луч не застаёт
 * ни полстроки, ни старый рисунок в новой рамке. Пишется только то, что изменилось. */
#define WROWS (28 - PAN_Y)
static u16 win[WROWS][40]; static u8 win_a[WROWS], win_b[WROWS];          /* a..b — изменённые столбцы ряда; a > b — ряд чист */
static void win_mark(u16 r, u16 a, u16 b) {
    if (win_a[r] > win_b[r]) { win_cost += (u16)(b - a + 1 + DMA_COST); win_a[r] = (u8)a; win_b[r] = (u8)b; return; }
    if (a < win_a[r]) { win_cost += (u16)(win_a[r] - a); win_a[r] = (u8)a; } if (b > win_b[r]) { win_cost += (u16)(b - win_b[r]); win_b[r] = (u8)b; }
}
void win_row(u16 x, u16 y, u16 w, const u16 *src, u16 base) { /* ряд клеток: base + src[i] */
    u16 *p = &win[y - PAN_Y][x], i, a = 99, b = 0; if (frame_ready) frame_sync(); if (x + w > 40) w = (u16)(40 - x);
    for (i = 0; i < w; i++, p++) { u16 v = (u16)(*src++ + base); if (*p != v) { *p = v; if (a == 99) a = i; b = i; } }
    if (a != 99) win_mark(y - PAN_Y, x + a, x + b);
}
void win_reset(void) { vram_fill(VRAM_WINDOW, 0, 0x800); memset(win, 0, sizeof win); memset(win_a, 1, WROWS); memset(win_b, 0, WROWS); win_cost = 0; }
static void win_send(void) {
    u16 r, have = hs_mode ? DMA_BUDGET - 450 : DMA_BUDGET;
    for (r = 0; r < WROWS; r++) { u16 a = win_a[r], b = win_b[r], n = (u16)(b - a + 1); if (a > b) continue; if (dmaq_words + n + DMA_COST > have) return; push((u32)&win[r][a], (u16)(VRAM_WINDOW + (PAN_Y + r) * 128 + a * 2), n, 2); win_cost -= (u16)(n + DMA_COST); win_a[r] = 1; win_b[r] = 0; }
}
void plane_put(u16 plane, u16 x, u16 y, u16 v) {
    if (plane == VRAM_WINDOW) { u16 *p = &win[y - PAN_Y][x]; if (*p != v) { if (frame_ready) frame_sync(); *p = v; win_mark(y - PAN_Y, x, x); } return; }
    u16 s = irq_save(); vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + (x & 63) * 2)); vdp_data(v); irq_restore(s);
}
void plane_rect(u16 plane, u16 x, u16 y, u16 w, u16 h, u16 v) {
    if (plane == VRAM_WINDOW) { if (frame_ready) frame_sync(); for (; h; h--, y++) { u16 *p = &win[y - PAN_Y][x], i, a = 99, b = 0; for (i = 0; i < w; i++, p++) if (*p != v) { *p = v; if (a == 99) a = i; b = i; } if (a != 99) win_mark(y - PAN_Y, x + a, x + b); } return; }
    while (h--) { u16 s = vdp_lock(), n = w; vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + x * 2)); while (n--) vdp_data(v); irq_restore(s); y++; }
}
void plane_map(u16 plane, u16 x, u16 y, u16 w, u16 h, const u16 *map, u16 base) {
    if (plane == VRAM_WINDOW) { for (; h; h--, y++, map += w) win_row(x, y, w, map, base); return; }
    while (h--) { u16 s = vdp_lock(), n = w; vdp_ctrl32(CMD_VRAM_W(plane + (y & 31) * 128 + x * 2)); while (n--) vdp_data((u16)(*map++ + base)); irq_restore(s); y++; }
}

/* ---------- экран ---------- */
void display_on(void)  { u16 s = irq_save(); reg1 = 0x74; vdp_ctrl(0x8174); irq_restore(s); }
void display_off(void) { u16 s = irq_save(); reg1 = 0x34; vdp_ctrl(0x8134); irq_restore(s); }
/* Две палитры на экране: строка line гаснет, пока HInt (boot.s) меняет 64 цвета; ниже неё — краски панели. */
u16 split_cmd[5]; volatile u8 hint_go;
void split_on(u8 line) {
    u32 a = (u32)pal_live >> 1; u16 s = irq_save(); copy_words(pal_live, pal_panel, 64);
    split_cmd[0] = (u16)(0x9500 | (a & 0xFF)); split_cmd[1] = (u16)(0x9600 | ((a >> 8) & 0xFF)); split_cmd[2] = (u16)(0x9700 | ((a >> 16) & 0x7F)); split_cmd[3] = 0xC000; split_cmd[4] = 0x0080;
    pal_split = 1; split_ln = line; hint_go = 0; vdp_ctrl((u16)(0x8A00 | line)); vdp_ctrl(0x8014); irq_restore(s);
    __asm__ volatile("nop\n\tnop"); s = irq_save(); hint_go = 1; irq_restore(s);      /* прерывание могло висеть с прошлых кадров: пусть уйдёт вхолостую */
}
void split_off(void) { u16 s = irq_save(); pal_split = 0; hint_go = 0; vdp_ctrl(0x8004); vdp_ctrl(0x8AFF); irq_restore(s); }
void sh_mode(int on) { u16 s = irq_save(); vdp_ctrl(on ? 0x8C89 : 0x8C81); irq_restore(s); }
/* Место курсору пишет каждый обратный ход, даже когда картина опаздывает: рука не должна чувствовать, что миру тяжело */
static void cursor_put(void) {
    s16 x = cur_x, y = cur_y; u16 o = (u16)(129 - cur_live);
    if (!(mouse_held & MB_M) && (mouse_dx | mouse_dy)) {
        u16 pad = ptr_on ? 0 : 6;                             /* курсор под стиком дальше поля не ходит */
        x += mouse_dx; y += mouse_dy; if (x < (s16)pad) x = (s16)pad; if (x > 319 - (s16)pad) x = (s16)(319 - pad); if (y < (s16)pad) y = (s16)pad; if (y > (pad ? FIELD_H - 7 : 223)) y = pad ? FIELD_H - 7 : 223;
    }
    vdp_ctrl32(CMD_VRAM_W(VRAM_SAT)); vdp_data((u16)(y + o)); vdp_ctrl32(CMD_VRAM_W(VRAM_SAT + 6)); vdp_data((u16)(x + o));
}
void vint_c(void) {
    u8 fresh = frame_ready;
    vbl_count++;
    if (fresh) {
        u16 n = (u16)((sat_n ? sat_n : 1) * 4); jfix[0].len_hi = (u8)(n >> 8); jfix[0].len_lo = (u8)n;
        dma_flush(jfix, hs_mode ? 2 : 1); dma_flush(dmaq, dmaq_n); vdp_ctrl(0x8F02);
        dmaq_n = 0; dmaq_words = 0; arena_n = 0;
        if (pal_dirty) { dma_flush(&jfix[2], 1); pal_dirty = 0; }
        vdp_ctrl32(CMD_VSRAM_W(0)); vdp_data((u16)scr_ay); vdp_data((u16)scr_by);
        if (!hs_mode) { vdp_ctrl32(CMD_VRAM_W(VRAM_HSCROLL)); vdp_data((u16)-scr_ax); vdp_data((u16)-scr_bx); }
        frame_ready = 0; frame_no++; cur_live = cur_next;
    }
    if (pal_split) dma_flush(&jfix[2], 1);               /* верх кадра снова в своей палитре, даже если кадр опоздал */
    input_poll();                                        /* до курсора: рука видна в этом же кадре, а не в следующем */
    if (cur_live) cursor_put();
    if (pal_split) {
        if (fresh) copy_words(pal_live, pal_panel, 64);  /* панель сменит краски вместе со своими плитками; после DMA — гашение дорого */
        hint_go = 0; __asm__ volatile("move.w #0x2300,%sr\n\tnop\n\tnop\n\tmove.w #0x2600,%sr");      /* повторы ниже по кадру уходят вхолостую */
        hint_go = 1;                                     /* взведено на один раз */
    }
    /* Звук — с открытыми прерываниями: пока заводится мелодия, он занимает три четверти кадра, а палитра панели ждать не может.
       Не уложился в кадр — следующий обратный ход сделает картину сам и вернётся сюда, звук доиграет один такт позже */
    if (!snd_busy) { snd_busy = 1; __asm__ volatile("move.w #0x2300,%%sr" : : : "memory"); snd_tick(); __asm__ volatile("move.w #0x2600,%%sr" : : : "memory"); snd_busy = 0; }
}

/* Затухание: за семь шагов каждый канал проходит свою долю пути. Цвет темнеет, а не сереет: у шага на единицу всё сперва одинаково серое */
#define MR(d, s) (((d) * (s) * 2 + 7) / 14)
#define MX(s) {-MR(7, s), -MR(6, s), -MR(5, s), -MR(4, s), -MR(3, s), -MR(2, s), -MR(1, s), 0, MR(1, s), MR(2, s), MR(3, s), MR(4, s), MR(5, s), MR(6, s), MR(7, s)}
static const s8 mix7[8][15] = {MX(0), MX(1), MX(2), MX(3), MX(4), MX(5), MX(6), MX(7)};
static u16 pal_from[64];
static u16 pal_mix(u16 a, u16 b, const s8 *m) { s16 r = (a >> 1) & 7, g = (a >> 5) & 7, l = (a >> 9) & 7; r += m[((b >> 1) & 7) - r]; g += m[((b >> 5) & 7) - g]; l += m[((b >> 9) & 7) - l]; return (u16)((r << 1) | (g << 5) | (l << 9)); }
static void pal_tick(void) {
    u16 i; const s8 *m;
    if (!pal_step) return;
    if (pal_wait) { pal_wait--; return; }
    pal_wait = pal_every; m = mix7[pal_step] + 7;
    for (i = 0; i < 64; i++) pal_cur[i] = pal_from[i] == pal_dst[i] ? pal_dst[i] : pal_mix(pal_from[i], pal_dst[i], m);
    pal_dirty = 1; if (++pal_step > 7) pal_step = 0;
}
void pal_set(u16 line, const u16 *c) { copy_words(&pal_dst[line * 16], c, 16); }
void pal_now(void) { copy_words(pal_cur, pal_dst, 64); pal_dirty = 1; pal_step = 0; }
/* Чёрное не гасят: если краски уже те самые, ждать нечего */
void pal_fade(u16 frames) { u16 i = 0; while (i < 64 && pal_cur[i] == pal_dst[i]) i++; if (i == 64) { pal_step = 0; return; } copy_words(pal_from, pal_cur, 64); pal_step = 1; pal_every = (u16)(frames / 7); pal_wait = 0; }
void pal_black(void) { fill_words(pal_dst, 0, 64); }
void pal_dim(u16 *o, const u16 *c, u16 m) { u16 k; const s8 *t = mix7[m] + 7; for (k = 0; k < 64; k++) { u16 v = *c++; *o++ = v ? pal_mix(0, v, t) : 0; } }
int pal_busy(void) { return pal_step; }

void frame_post(void) { /* отдать кадр и не ждать */
    if (!sat_n) { sat[0].y = 0; sat[0].size = 0; sat[0].attr = 0; sat[0].x = 0; }
    else sat[sat_n - 1].size &= 0xFF00;
    pal_tick(); if (win_cost) win_send();
    frame_ready = 1;
}
void frame_end(void) { frame_post(); frame_sync(); }
void frames_wait(u16 n) { while (n--) frame_end(); }

/* ---------- ввод ---------- */
u16 pad_held, pad_down, pad_up;
s16 mouse_dx, mouse_dy; u8 mouse_held, mouse_down, mouse_up, mouse_on;
#define IOP ((volatile u8 *)0xA10003)
#define IOC ((volatile u8 *)0xA10009)
INLINE void io_wait(void) { __asm__ volatile("nop\n\tnop\n\tnop\n\tnop"); }
#define IS_MOUSE 0xFFFF
static u16 pad6(u16 p) { /* мышь в покое держит все четыре линии нулями: пад с четырьмя сторонами сразу так не нажать */
    volatile u8 *d = &IOP[p]; u16 a, b, c, r;
    IOC[p] = 0x40;
    *d = 0x40; io_wait(); a = *d; if (!(a & 15)) return IS_MOUSE;
    *d = 0x00; io_wait(); b = *d;
    *d = 0x40; io_wait(); *d = 0x00; io_wait(); *d = 0x40; io_wait(); *d = 0x00; io_wait(); c = *d;
    r = (u16)((a & 0x3F) | ((b & 0x30) << 2) | 0xF00);
    *d = 0x40; io_wait();
    if ((c & 15) == 0) { u8 e = *d; r = (u16)((r & 0xFF) | ((e & 15) << 8)); }
    *d = 0x00; io_wait(); *d = 0x40;
    return (u16)(~r & 0xFFF);
}
u16 mouse_nibs(volatile u8 *port, u8 *n);                /* bfs.s: девять полубайтов с рукопожатием; 0 — не отвечает */
void input_poll(void) {
    static u8 rat[4];                                    /* в этом гнезде мышь */
    u16 k = 0; s16 dx = 0, dy = 0; u8 b = 0, got = 0;
    u16 p;
    for (p = 0; p < 4; p += 2) {
        u8 n[10];
        if (!rat[p]) { u16 r = pad6(p); if (r != IS_MOUSE) { k |= r; continue; } rat[p] = 1; }
        IOC[p] = 0x60; IOP[p] = 0x60;
        if (!mouse_nibs(&IOP[p], n) || n[0] != 0xB || n[1] != 0xF) { rat[p] = 0; continue; }
        dx = (s16)((n[5] << 4) | n[6]); if (n[3] & 1) dx -= 256;
        dy = (s16)((n[7] << 4) | n[8]); if (n[3] & 2) dy -= 256;
        dy = -dy; b = n[4]; got = 1;
    }
    pad_down |= (u16)(k & ~pad_held); pad_up |= (u16)(~k & pad_held); pad_held = k;
    mouse_dx += dx; mouse_dy += dy; mouse_on = got;
    mouse_down |= (u8)(b & ~mouse_held); mouse_up |= (u8)(~b & mouse_held); mouse_held = b;
    rnd_state += (u32)k * 0x101u + (u32)(u16)dx + 0x9E37u;
}

/* ---------- Z80 ---------- */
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
void z80_stop(void) { Z_BUSREQ = 0x100; Z_RESET = 0; }         /* сброс Z80 глушит и YM2612: линия у них общая */
void z80_kit(const u8 *kit, u16 n) { u16 i, s = irq_save(); z80_take(); for (i = 0; i < n; i++) ZRAM[0x700 + i] = kit[i]; z80_give(); irq_restore(s); }
static u8 z_wr;
u16 z80_room(void) { u16 r; z80_take(); r = (u8)(ZRAM[0x601] - z_wr - 4); z80_give(); return (u16)(r >> 2); }
void z80_blast(const u8 *src, volatile u8 *dst, u16 n);        /* bfs.s: n команд по 4 байта */
void z80_put(const u8 *c, u16 n) { /* порциями: Z80 стоит не дольше отсчёта */
    while (n) {
        u16 k = (u16)((256 - z_wr) >> 2); if (k > n) k = n; if (k > 8) k = 8;
        z80_take(); z80_blast(c, &ZRAM[0x400 + z_wr], k); z_wr = (u8)(z_wr + k * 4); ZRAM[0x600] = z_wr; z80_give(); c += k * 4; n -= k;
    }
}

/* ---------- SRAM: 8 КБ на нечётных адресах, окно включается на время обращения ---------- */
void sram_read(u16 off, u8 *d, u16 n) { u16 s = irq_save(); volatile u8 *p = (volatile u8 *)0x200001 + (u32)off * 2; *(volatile u8 *)0xA130F1 = 1; while (n--) { *d++ = *p; p += 2; } *(volatile u8 *)0xA130F1 = 0; irq_restore(s); }
void sram_write(u16 off, const u8 *d, u16 n) { u16 s = irq_save(); volatile u8 *p = (volatile u8 *)0x200001 + (u32)off * 2; *(volatile u8 *)0xA130F1 = 1; while (n--) { *p = *d++; p += 2; } *(volatile u8 *)0xA130F1 = 0; irq_restore(s); }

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
    hint_go = 0; dma_init();
    vram_fill(0, 0, 0x7FFF); vdp_data(0);
    vdp_ctrl32(CMD_CRAM_W(0)); for (i = 0; i < 64; i++) vdp_data(0);
    vdp_ctrl32(CMD_VSRAM_W(0)); for (i = 0; i < 40; i++) vdp_data(0);
    psg_out(0x9F); psg_out(0xBF); psg_out(0xDF); psg_out(0xFF);
}
