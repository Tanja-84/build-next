/* path.c — поиск путей: одна волна на всех, заявки с общей целью обслуживаются разом. */
#include "battle.h"

typedef struct { u16 head, tail; u16 q[1024]; } BfsQ;
u8 m_dist[MCELLS] __attribute__((section(".bss.zhi"), aligned(4)));
static BfsQ bq __attribute__((section(".bss.zhi"), aligned(4)));
u16 bfs_run(BfsQ *q, u16 n); void grid_init(u32 *dst, const u32 *src, u16 shift, u16 n);
#define ENC(c) ((u16)(u32)&m_dist[c])

typedef struct { u16 goal; u8 cls, bld; } PathReq;
#define PQ 24
static PathReq pq[PQ]; static u8 pq_n;
static PathReq cur; static u8 run, have, spare, part;   /* работа: 1 — готовим сетку, 2 — идёт волна, 3 — раздаём пути; поле готово; такт проверки; доля */
static u16 fail_n;

static u8 cls_of(const Unit *u) { u8 m = pass_mask(UTYPE(u)); return m == PB_FOOT ? 0 : m == PB_ELF ? 1 : m == PB_SHIP ? 2 : 7; }
static const u8 cls_mask[8] = {PB_FOOT, PB_ELF, PB_SHIP, 0, 0, 0, 0, PB_HOVER};

void path_reset(void) { pq_n = 0; run = have = 0; bq.head = bq.tail = 0; }
u16 path_queue(void) { return pq_n; }
static void seed(u16 c) { if (c < MCELLS && !m_dist[c]) { m_dist[c] = 1; bq.q[bq.tail >> 1] = ENC(c); bq.tail = (bq.tail + 2) & 0x7FE; } }
static void start(void) { /* взять заявку; сетка собирается четвертями */
    u8 i; cur = pq[0]; pq_n--; for (i = 0; i < pq_n; i++) pq[i] = pq[i + 1];
    run = 1; have = 0; part = 0;
}
static void sow(void) { /* сетка готова — посеять цель */
    bq.head = bq.tail = 0; run = 2;
    if (cur.bld) { /* цель — здание: волна идёт от клеток вокруг него */
        const Bld *b = &blds[cur.bld]; u16 k;
        if (b->state != BS_FREE) {
            for (k = 0; k < b->w; k++) { seed((u16)(CELL(b->x + k, b->y) - MW)); seed(CELL(b->x + k, b->y + b->h)); }
            for (k = 0; k < b->h; k++) { seed((u16)(CELL(b->x, b->y + k) - 1)); seed(CELL(b->x + b->w, b->y + k)); }
        }
    } else { m_dist[cur.goal & (MCELLS - 1)] = 0; seed(cur.goal); }
}
/* снять путь с поля: до 32 шагов вниз по волне. Прямо — пока можно; на развилке — наискось и к цели */
static const u8 lean[9][8] = { /* строки: знак dy (-,0,+) по три знака dx (-,0,+) */
#define LN(sx, sy) {1 + ((sx) == 0) * 2 + ((sy) < 0) * 2, 7 + ((sx) > 0) * 2 + ((sy) < 0) * 2, 1 + ((sx) > 0) * 2 + ((sy) == 0) * 2, 7 + ((sx) > 0) * 2 + ((sy) > 0) * 2, \
                    1 + ((sx) == 0) * 2 + ((sy) > 0) * 2, 7 + ((sx) < 0) * 2 + ((sy) > 0) * 2, 1 + ((sx) < 0) * 2 + ((sy) == 0) * 2, 7 + ((sx) < 0) * 2 + ((sy) < 0) * 2}
    LN(-1, -1), LN(0, -1), LN(1, -1), LN(-1, 0), LN(0, 0), LN(1, 0), LN(-1, 1), LN(0, 1), LN(1, 1)};
/* боец в полушаге уже принадлежит клетке, куда шагает: считать от прежней — и весь путь съедет на шаг */
static u16 from_cell(const Unit *u) { return u->act == ACT_STEP ? u->next : u->cell; }
static int extract(Unit *u) {
    const u8 *p = &m_dist[from_cell(u)], *gp = &m_dist[cur.goal]; u8 *out = u->path, d = *p, last = 9; u16 n; s16 gx = (s16)CX(cur.goal), gy = (s16)CY(cur.goal);
    if (!d || (d & 0x80)) return 0;
    for (n = 0; n < 32 && p != gp; n++) {
        u8 d1 = (u8)(d == 1 ? 127 : d - 1), d2 = (u8)(d1 == 1 ? 127 : d1 - 1), k = last, no, ea, so, we;
        no = p[-64]; ea = p[1]; so = p[64]; we = p[-1];
        switch (k) { /* продолжить прямую */
        case 1: if (p[-63] == d2 && !((no | ea) & 0x80)) goto go; break;
        case 3: if (p[65] == d2 && !((so | ea) & 0x80)) goto go; break;
        case 5: if (p[63] == d2 && !((so | we) & 0x80)) goto go; break;
        case 7: if (p[-65] == d2 && !((no | we) & 0x80)) goto go; break; }
        { u16 c = (u16)(p - m_dist); s16 dx = gx - (s16)CX(c), dy = gy - (s16)CY(c); const u8 *ln = lean[(dy > 0 ? 6 : dy < 0 ? 0 : 3) + (dx > 0 ? 2 : dx < 0 ? 0 : 1)]; u8 bs = 0; k = 9;
#define TRY(i) { u8 v = ln[i]; if (i == last) v += 3; if (v > bs) { bs = v; k = i; } }
          if (p[-63] == d2 && !((no | ea) & 0x80)) TRY(1)
          if (p[65] == d2 && !((so | ea) & 0x80)) TRY(3)
          if (p[63] == d2 && !((so | we) & 0x80)) TRY(5)
          if (p[-65] == d2 && !((no | we) & 0x80)) TRY(7)
          if (no == d1) TRY(0)
          if (ea == d1) TRY(2)
          if (so == d1) TRY(4)
          if (we == d1) TRY(6)
        }
        if (k == 9) break;
    go: if (n & 1) *out++ |= (u8)(k << 4); else *out = k;
        p += dir_off[k]; d = *p; last = k;
    }
    u->pn = (u8)n; u->pi = 0;
    return 1;
}
/* раздать пути: по одному бойцу за вызов; 0 — всем роздано */
static u8 give_at, far_at;                       /* far_at — кого волна в прошлый раз ещё не достала */
static int give_one(void) {
    Unit *u = &units[give_at];
    for (; give_at <= unit_hi; u++) {
        give_at++; if (!u->pwait || u->act == ACT_FREE) continue;
        if (u->goal == cur.goal && cls_of(u) == cur.cls) { u->pwait = 0; if (!extract(u)) { u->pn = 0; u->pi = 0; u->stuck += 4; fail_n++; } return 1; }
    }
    return 0;
}
void path_cancel(Unit *u) { u->pwait = 0; u->pn = u->pi = 0; }
void path_ask(Unit *u, u16 goal, u8 bld) {
    u8 c = cls_of(u), i;
    u->goal = goal; u->pn = u->pi = 0;
    if (u->cell == goal) { u->pwait = 0; return; }
    if (!bld && (m_pass[goal] & cls_mask[c])) { u16 g = free_near(goal, cls_mask[c], 8); if (g != 0xFFFF) { goal = g; u->goal = g; } }
    if (have && cur.goal == goal && cur.cls == c && cur.bld == bld && m_dist[from_cell(u)] && !(m_dist[from_cell(u)] & 0x80)) { u->pwait = 0; extract(u); return; }
    u->pwait = 1;
    if (run && run < 3 && cur.goal == goal && cur.cls == c && cur.bld == bld) return;
    for (i = 0; i < pq_n; i++) if (pq[i].goal == goal && pq[i].cls == c && pq[i].bld == bld) return;
    if (pq_n >= PQ) { u->pwait = 0; u->stuck++; return; }
    pq[pq_n].goal = goal; pq[pq_n].cls = c; pq[pq_n].bld = bld; pq_n++;
}
/* волна дошла до всех, кто ждёт? Спрашивают часто, поэтому сперва — тот, до кого не дошла в прошлый раз */
static int unmet(const Unit *u) { return u->pwait && u->act != ACT_FREE && u->goal == cur.goal && cls_of(u) == cur.cls && !m_dist[from_cell(u)]; }
static int reached(void) {
    u16 i; const Unit *u;
    if (far_at && far_at <= unit_hi && unmet(&units[far_at])) return 0;
    for (i = 1, u = &units[1]; i <= unit_hi; i++, u++) if (u->pwait && unmet(u)) { far_at = (u8)i; return 0; }
    return 1;
}
void path_idle(int late) { /* всё время кадра, что осталось до 190-й строки; если мир опаздывает — не больше восьмидесяти строк */
    u16 guard = 90, line = vdp_line(), from = line;
    if ((!run && !pq_n) || (!late && line >= 190 && line <= 226)) return;
    do {
        switch (run) {
        case 0: if (!pq_n) return; start(); break;
        case 1: grid_init((u32 *)(void *)&m_dist[part * 512u], (const u32 *)(const void *)&m_pass[part * 512u], cur.cls, 32); if (++part == 8) sow(); break;
        case 2: if (!bfs_run(&bq, 24) || (!(++spare & 3) && reached())) { run = 3; have = 1; give_at = 1; } break;
        default: if (!give_one()) run = 0; }
        line = vdp_line(); if (late && (u16)(line >= from ? line - from : line + 262 - from) > 80) break;
    } while (--guard && (late || line < 190 || line > 226));     /* за 226-й — кадр уже опоздал, впереди целый запасной */
}
