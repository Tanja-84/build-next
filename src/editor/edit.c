/*
 * edit.c — ядро редактора карт (см. bn_edit.h).
 *
 * Модель: секторы → контуры → стены (у каждой стены — её начальная точка, все свойства и
 * индекс в мире до правки). Операция меняет модель, затем мир собирается заново:
 *   - внешний контур — с наибольшей площадью, по часовой стрелке (площадь > 0 в координатах
 *     Build), острова — против; неверно ориентированный контур разворачивается, свойства
 *     стен остаются у своих рёбер;
 *   - порталы: старые взаимные связи сохраняются, если стены уцелели и совпадают
 *     геометрически; «свежие» стены (новые и изменённые) связываются с совпадающими
 *     встречными несвязанными стенами;
 *   - спрайты переходят в новые индексы своих секторов (разбитый сектор — по положению).
 */
#include "bn_edit.h"
#include "world/bn_portal.h"
#include "core/bn_fixed.h"
#include "world/bn_geom.h"
#include "world/bn_map_io.h"
#include "world/bn_map_validate.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_UNDO       256
#define MAX_UNDO_BYTES ((size_t)64 << 20)
#define MAX_LOOP       4096

typedef struct { uint8_t *data; size_t size; } snap;

struct bn_edit {
    bn_world *w;
    snap      undo[MAX_UNDO];
    int32_t   nundo;
    snap      redo[MAX_UNDO];
    int32_t   nredo;
    int32_t   group, group_pushed;
    snap      pre;                       /* снимок перед текущей операцией */
    int32_t   pre_errors;
    uint32_t  revision;
    char      err[256];
    int32_t   lvl_on;                    /* M12 (ADR-0020): этаж для операций */
    bn_coord  lvl_z;
};

/* ---- геометрия ---- */

static int64_t orient(int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t cx, int64_t cy)
{
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

static int sgn(int64_t v) { return (v > 0) - (v < 0); }

/* Отрезки пересекаются «по-настоящему»: внутренности в одной точке (не концы, не наложение). */
static int seg_cross(int64_t ax, int64_t ay, int64_t bx, int64_t by, int64_t cx, int64_t cy, int64_t dx, int64_t dy)
{
    const int o1 = sgn(orient(ax, ay, bx, by, cx, cy)), o2 = sgn(orient(ax, ay, bx, by, dx, dy));
    const int o3 = sgn(orient(cx, cy, dx, dy, ax, ay)), o4 = sgn(orient(cx, cy, dx, dy, bx, by));
    return o1 * o2 < 0 && o3 * o4 < 0;
}

static int on_seg(int64_t px, int64_t py, int64_t ax, int64_t ay, int64_t bx, int64_t by)
{
    if (orient(ax, ay, bx, by, px, py) != 0) return 0;
    return px >= (ax < bx ? ax : bx) && px <= (ax > bx ? ax : bx) && py >= (ay < by ? ay : by) && py <= (ay > by ? ay : by);
}

static int64_t area2_pts(const bn_point *p, int32_t n)
{
    int64_t a = 0;
    for (int32_t i = 0; i < n; ++i) {
        const bn_point *q = &p[(i + 1) % n];
        a += (int64_t)p[i].x * q->y - (int64_t)q->x * p[i].y;
    }
    return a;
}

/* Точка строго внутри многоугольника (на границе — не внутри). */
static int in_poly(int64_t x, int64_t y, const bn_point *p, int32_t n)
{
    int in = 0;
    for (int32_t i = 0; i < n; ++i) {
        const bn_point *a = &p[i], *b = &p[(i + 1) % n];
        if (on_seg(x, y, a->x, a->y, b->x, b->y)) return 0;
        if ((a->y > y) != (b->y > y)) {
            const int64_t lhs = (x - a->x) * ((int64_t)b->y - a->y), rhs = (y - a->y) * ((int64_t)b->x - a->x);
            if (b->y > a->y ? lhs < rhs : lhs > rhs) in = !in;
        }
    }
    return in;
}

static int on_any_wall(const bn_world *w, int64_t x, int64_t y)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if (on_seg(x, y, a->x, a->y, b->x, b->y)) return 1;
    }
    return 0;
}

/* ---- M12 (ADR-0020): этажи по высоте ---- */

void bn_edit_sector_zrange(const bn_world *w, int32_t s, bn_coord *top, bn_coord *bot)
{
    const bn_sector *sec = &w->sectors[s];
    bn_coord t = sec->ceiling.z, b = sec->floor.z;
    if (((sec->ceiling.stat | sec->floor.stat) & BN_PLANE_SLOPED) && sec->wallnum > 0) {
        for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
            bn_coord cz, fz;
            bn_getzsofslope(w, s, w->walls[i].x, w->walls[i].y, &cz, &fz);
            if (cz < t) t = cz;
            if (fz > b) b = fz;
        }
    }
    *top = t;
    *bot = b;
}

int bn_edit_on_level(const bn_world *w, int32_t s, bn_coord z)
{
    bn_coord t, b;
    bn_edit_sector_zrange(w, s, &t, &b);
    return t < z && (int64_t)b > (int64_t)z - BN_EDIT_LEVEL_H;
}

/* Секторы перекрываются по высоте (общий открытый промежуток). */
static int z_overlap(const bn_coord *zr, int32_t a, int32_t b)
{
    return zr[2 * a] < zr[2 * b + 1] && zr[2 * b] < zr[2 * a + 1];
}

/* Промежутки всех секторов: zr[2s] — верх, zr[2s+1] — низ. */
static bn_coord *zranges(const bn_world *w)
{
    bn_coord *zr = (bn_coord *)malloc((size_t)(w->numsectors ? w->numsectors : 1) * 2 * sizeof *zr);
    if (zr) for (int32_t s = 0; s < w->numsectors; ++s) bn_edit_sector_zrange(w, s, &zr[2 * s], &zr[2 * s + 1]);
    return zr;
}

/* Сектор каждой стены (без производных данных мира). */
static int32_t *wall_sectors(const bn_world *w)
{
    int32_t *ws = (int32_t *)malloc((size_t)(w->numwalls ? w->numwalls : 1) * sizeof *ws);
    if (!ws) return NULL;
    for (int32_t i = 0; i < w->numwalls; ++i) ws[i] = -1;
    for (int32_t s = 0; s < w->numsectors; ++s)
        for (int32_t i = w->sectors[s].wallptr; i < w->sectors[s].wallptr + w->sectors[s].wallnum && i < w->numwalls; ++i) ws[i] = s;
    return ws;
}

void bn_edit_set_level(bn_edit *ed, int on, bn_coord z) { ed->lvl_on = on != 0; ed->lvl_z = z; }

int bn_edit_level(const bn_edit *ed, bn_coord *z)
{
    if (z) *z = ed->lvl_z;
    return ed->lvl_on;
}

int32_t bn_edit_sector_at_level(const bn_world *w, bn_coord x, bn_coord y, int on, bn_coord z)
{
    int32_t best = -1, best_in = 0;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (!bn_inside(w, x, y, s)) continue;
        if (!on) return s;
        if (!bn_edit_on_level(w, s, z)) continue;
        bn_coord t, b;
        bn_edit_sector_zrange(w, s, &t, &b);
        const int in = t < z && b >= z;                 /* стоишь на полу этажа — ты в этом секторе */
        if (best < 0 || in > best_in) { best = s; best_in = in; }
    }
    return best;
}

/* Маска секторов этажа операции (NULL — этаж выключен: все секторы). */
static uint8_t *level_mask(const bn_edit *ed)
{
    const bn_world *w = ed->w;
    if (!ed->lvl_on) return NULL;
    uint8_t *m = (uint8_t *)malloc((size_t)(w->numsectors ? w->numsectors : 1));
    if (m) for (int32_t s = 0; s < w->numsectors; ++s) m[s] = (uint8_t)bn_edit_on_level(w, s, ed->lvl_z);
    return m;
}

/* ---- модель ---- */

typedef struct { bn_wall w; int32_t old; uint8_t fresh; } mwall;
typedef struct { mwall *v; int32_t n, cap; } mloop;
typedef struct { bn_sector s; int32_t old, origin, merged; mloop *loops; int32_t nloops, cap; } msec;
typedef struct { msec *secs; int32_t n, cap; } model;

static int loop_reserve(mloop *l, int32_t n)
{
    if (n <= l->cap) return 0;
    int32_t cap = l->cap ? l->cap : 8;
    while (cap < n) cap *= 2;
    mwall *v = (mwall *)realloc(l->v, (size_t)cap * sizeof *v);
    if (!v) return -1;
    l->v = v;
    l->cap = cap;
    return 0;
}

static int loop_insert(mloop *l, int32_t at, const mwall *mw)
{
    if (loop_reserve(l, l->n + 1)) return -1;
    memmove(&l->v[at + 1], &l->v[at], (size_t)(l->n - at) * sizeof *l->v);
    l->v[at] = *mw;
    l->n++;
    return 0;
}

static void loop_remove(mloop *l, int32_t at)
{
    memmove(&l->v[at], &l->v[at + 1], (size_t)(l->n - at - 1) * sizeof *l->v);
    l->n--;
}

static mloop *sec_add_loop(msec *s)
{
    if (s->nloops == s->cap) {
        const int32_t cap = s->cap ? s->cap * 2 : 4;
        mloop *v = (mloop *)realloc(s->loops, (size_t)cap * sizeof *v);
        if (!v) return NULL;
        s->loops = v;
        s->cap = cap;
    }
    mloop *l = &s->loops[s->nloops++];
    memset(l, 0, sizeof *l);
    return l;
}

static msec *model_add(model *m)
{
    if (m->n == m->cap) {
        const int32_t cap = m->cap ? m->cap * 2 : 64;
        msec *v = (msec *)realloc(m->secs, (size_t)cap * sizeof *v);
        if (!v) return NULL;
        m->secs = v;
        m->cap = cap;
    }
    msec *s = &m->secs[m->n++];
    memset(s, 0, sizeof *s);
    s->old = s->origin = s->merged = -1;
    return s;
}

static void sec_free(msec *s)
{
    for (int32_t i = 0; i < s->nloops; ++i) free(s->loops[i].v);
    free(s->loops);
    s->loops = NULL;
    s->nloops = s->cap = 0;
}

static void model_free(model *m)
{
    for (int32_t i = 0; i < m->n; ++i) sec_free(&m->secs[i]);
    free(m->secs);
    memset(m, 0, sizeof *m);
}

static void model_remove(model *m, int32_t i)
{
    sec_free(&m->secs[i]);
    memmove(&m->secs[i], &m->secs[i + 1], (size_t)(m->n - i - 1) * sizeof *m->secs);
    m->n--;
}

static int model_load(model *m, const bn_world *w)
{
    memset(m, 0, sizeof *m);
    uint8_t *vis = (uint8_t *)calloc((size_t)(w->numwalls ? w->numwalls : 1), 1);
    if (!vis) return -1;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        msec *ms = model_add(m);
        if (!ms) { free(vis); return -1; }
        ms->s = w->sectors[s];
        ms->old = ms->origin = s;
        const int32_t a = w->sectors[s].wallptr, b = a + w->sectors[s].wallnum;
        for (int32_t i = a; i < b; ++i) {
            if (vis[i]) continue;
            mloop *l = sec_add_loop(ms);
            if (!l) { free(vis); return -1; }
            int32_t j = i, guard = 0;
            do {
                mwall mw;
                mw.w = w->walls[j];
                mw.old = j;
                mw.fresh = 0;
                vis[j] = 1;
                if (loop_insert(l, l->n, &mw)) { free(vis); return -1; }
                j = w->walls[j].point2;
            } while (j != i && j >= a && j < b && ++guard < b - a + 1);
        }
    }
    free(vis);
    return 0;
}

static int64_t loop_area2(const mloop *l)
{
    int64_t a = 0;
    for (int32_t i = 0; i < l->n; ++i) {
        const bn_wall *p = &l->v[i].w, *q = &l->v[(i + 1) % l->n].w;
        a += (int64_t)p->x * q->y - (int64_t)q->x * p->y;
    }
    return a;
}

static int64_t abs64(int64_t v) { return v < 0 ? -v : v; }

/* Развернуть контур: точки в обратном порядке, свойства — у своих рёбер. */
static int loop_reverse(mloop *l)
{
    const int32_t n = l->n;
    mwall *t = (mwall *)malloc((size_t)n * sizeof *t);
    if (!t) return -1;
    for (int32_t k = 0; k < n; ++k) {
        const mwall *pt = &l->v[n - 1 - k], *attr = &l->v[((n - 2 - k) % n + n) % n];
        t[k] = *attr;
        t[k].w.x = pt->w.x;
        t[k].w.y = pt->w.y;
        t[k].fresh = 1;                         /* направление сменилось: порталы — заново */
    }
    memcpy(l->v, t, (size_t)n * sizeof *t);
    free(t);
    return 0;
}

/* M8 (ADR-0009): порталы стен и плоскостей после пересборки. Записи portals[] — на новые
 * индексы стен и секторов (old2new, map; сектор стены-цели — по самой стене), ссылки уцелевших
 * стен (wport) и секторов (sport: потолок, пол; только если сектор не разбит и не слит) — на
 * них. Пара, у которой пропала одна сторона, разрывается целиком; записи без ссылок
 * выбрасываются (номера остальных — по порядку). Геометрию шва проверяет валидатор после
 * операции: сдвинутый или развёрнутый край портала — ошибка, операция откатывается. */
static int keep_portals(bn_world *w, int32_t old_nw, int32_t old_ns, const int32_t *old2new, const int32_t *map,
                        const int32_t *wsec, const int32_t *wport, const int32_t *sport)
{
    const int32_t np = w->numportals;
    if (np <= 0) return 0;
    bn_portal *rec = (bn_portal *)malloc((size_t)np * sizeof *rec);
    int32_t *ok = (int32_t *)calloc((size_t)np, sizeof(int32_t));
    if (!rec || !ok) { free(rec); free(ok); return -1; }
    for (int32_t p = 0; p < np; ++p) {
        bn_portal r = w->portals[p];
        if (r.dst_wall >= 0) {
            const int32_t nw = r.dst_wall < old_nw ? old2new[r.dst_wall] : -1;
            if (nw >= 0) { r.dst_wall = nw; r.dst_sector = wsec[nw]; ok[p] = 1; }
        } else {
            const int32_t ns = r.dst_sector >= 0 && r.dst_sector < old_ns ? map[r.dst_sector] : -1;
            if (ns >= 0) { r.dst_sector = ns; ok[p] = 1; }
        }
        rec[p] = r;
    }
#define BN_PORTAL_REF_OK(p) ((p) >= 0 && (p) < np && ok[(p)])
    for (int32_t i = 0; i < w->numwalls; ++i)
        w->walls[i].portal = (BN_PORTAL_REF_OK(wport[i]) && rec[wport[i]].dst_wall >= 0 && w->walls[i].nextwall < 0) ? wport[i] : -1;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        bn_sector *sec = &w->sectors[s];
        const int whole = sport[2 * s] >= 0 || sport[2 * s + 1] >= 0;
        int32_t old = -1;                                    /* старый индекс, если сектор цел */
        for (int32_t k = 0; whole && k < old_ns; ++k) if (map[k] == s) { old = k; break; }
        sec->ceiling.portal = (old >= 0 && BN_PORTAL_REF_OK(sport[2 * s]) && rec[sport[2 * s]].dst_wall < 0) ? sport[2 * s] : -1;
        sec->floor.portal = (old >= 0 && BN_PORTAL_REF_OK(sport[2 * s + 1]) && rec[sport[2 * s + 1]].dst_wall < 0) ? sport[2 * s + 1] : -1;
    }
#undef BN_PORTAL_REF_OK
    /* взаимность: стена A → B и B → A; пол S → потолок T и потолок T → пол S */
    uint8_t *drop_w = (uint8_t *)calloc((size_t)(w->numwalls ? w->numwalls : 1), 1);
    uint8_t *drop_s = (uint8_t *)calloc((size_t)(w->numsectors ? w->numsectors : 1), 1);
    if (!drop_w || !drop_s) { free(rec); free(ok); free(drop_w); free(drop_s); return -1; }
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const int32_t p = w->walls[i].portal;
        if (p < 0) continue;
        const int32_t j = rec[p].dst_wall, q = w->walls[j].portal;
        if (q < 0 || rec[q].dst_wall != i) drop_w[i] = 1;
    }
    for (int32_t s = 0; s < w->numsectors; ++s) {
        const int32_t pf = w->sectors[s].floor.portal, pc = w->sectors[s].ceiling.portal;
        if (pf >= 0) {
            const int32_t t = rec[pf].dst_sector, q = w->sectors[t].ceiling.portal;
            if (q < 0 || rec[q].dst_sector != s) drop_s[s] |= 2;
        }
        if (pc >= 0) {
            const int32_t t = rec[pc].dst_sector, q = w->sectors[t].floor.portal;
            if (q < 0 || rec[q].dst_sector != s) drop_s[s] |= 1;
        }
    }
    for (int32_t i = 0; i < w->numwalls; ++i) if (drop_w[i]) w->walls[i].portal = -1;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (drop_s[s] & 1) w->sectors[s].ceiling.portal = -1;
        if (drop_s[s] & 2) w->sectors[s].floor.portal = -1;
    }
    /* записи со ссылками — подряд, в прежнем порядке */
    int32_t *renum = ok;                                 /* ok больше не нужен: новый номер или −1 */
    for (int32_t p = 0; p < np; ++p) renum[p] = -1;
    for (int32_t i = 0; i < w->numwalls; ++i) if (w->walls[i].portal >= 0) renum[w->walls[i].portal] = 0;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (w->sectors[s].floor.portal >= 0) renum[w->sectors[s].floor.portal] = 0;
        if (w->sectors[s].ceiling.portal >= 0) renum[w->sectors[s].ceiling.portal] = 0;
    }
    int32_t n = 0;
    for (int32_t p = 0; p < np; ++p)
        if (renum[p] == 0) { w->portals[n] = rec[p]; renum[p] = n++; }
    w->numportals = n;
    for (int32_t i = 0; i < w->numwalls; ++i) if (w->walls[i].portal >= 0) w->walls[i].portal = renum[w->walls[i].portal];
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (w->sectors[s].floor.portal >= 0) w->sectors[s].floor.portal = renum[w->sectors[s].floor.portal];
        if (w->sectors[s].ceiling.portal >= 0) w->sectors[s].ceiling.portal = renum[w->sectors[s].ceiling.portal];
    }
    free(rec); free(ok); free(drop_w); free(drop_s);
    return 0;
}

/* Собрать мир из модели. fresh_out — флаги «свежих» стен нового мира (для проверки пересечений). */
static int model_emit(model *m, bn_world *w, uint8_t **fresh_out)
{
    const int32_t old_nw = w->numwalls, old_ns = w->numsectors;
    int32_t total = 0;
    for (int32_t s = 0; s < m->n; ++s)
        for (int32_t k = 0; k < m->secs[s].nloops; ++k) total += m->secs[s].loops[k].n;
    if (m->n > BN_MAXSECTORS || total > BN_MAXWALLS) return -1;
    int32_t *old2new = (int32_t *)malloc((size_t)(old_nw ? old_nw : 1) * sizeof(int32_t));
    int32_t *saved = (int32_t *)malloc((size_t)(total ? total : 1) * sizeof(int32_t));
    int32_t *oldof = (int32_t *)malloc((size_t)(total ? total : 1) * sizeof(int32_t));
    int32_t *map = (int32_t *)malloc((size_t)(old_ns ? old_ns : 1) * sizeof(int32_t));
    uint8_t *fresh = (uint8_t *)calloc((size_t)(total ? total : 1), 1);
    int32_t *wport = (int32_t *)malloc((size_t)(total ? total : 1) * sizeof(int32_t));          /* M8: старый портал стены */
    int32_t *sport = (int32_t *)malloc((size_t)(m->n ? m->n : 1) * 2 * sizeof(int32_t));        /* M8: потолок, пол */
    if (!old2new || !saved || !oldof || !map || !fresh || !wport || !sport) {
        free(old2new); free(saved); free(oldof); free(map); free(fresh); free(wport); free(sport);
        return -1;
    }
    for (int32_t i = 0; i < old_nw; ++i) old2new[i] = -1;
    for (int32_t i = 0; i < old_ns; ++i) map[i] = -1;
    const int32_t old_start = w->start.sector;

    int32_t cur = 0;
    for (int32_t s = 0; s < m->n; ++s) {
        msec *ms = &m->secs[s];
        /* внешний контур — первым */
        int32_t outer = 0;
        for (int32_t k = 1; k < ms->nloops; ++k)
            if (abs64(loop_area2(&ms->loops[k])) > abs64(loop_area2(&ms->loops[outer]))) outer = k;
        if (outer) { mloop t = ms->loops[0]; ms->loops[0] = ms->loops[outer]; ms->loops[outer] = t; }
        bn_sector *sec = &w->sectors[s];
        *sec = ms->s;
        sec->wallptr = cur;
        sport[2 * s] = ms->old >= 0 ? ms->s.ceiling.portal : -1;
        sport[2 * s + 1] = ms->old >= 0 ? ms->s.floor.portal : -1;
        sec->ceiling.portal = sec->floor.portal = -1;
        for (int32_t k = 0; k < ms->nloops; ++k) {
            mloop *l = &ms->loops[k];
            const int64_t a = loop_area2(l);
            if ((k == 0 && a < 0) || (k > 0 && a > 0)) { if (loop_reverse(l)) return -1; }
            const int32_t first = cur;
            for (int32_t i = 0; i < l->n; ++i, ++cur) {
                const mwall *mw = &l->v[i];
                bn_wall *wl = &w->walls[cur];
                *wl = mw->w;
                wl->point2 = i + 1 < l->n ? cur + 1 : first;
                wl->nextwall = wl->nextsector = -1;
                wl->portal = -1;
                oldof[cur] = mw->old;
                saved[cur] = (mw->fresh || mw->old < 0) ? -1 : mw->w.nextwall;
                wport[cur] = mw->old >= 0 ? mw->w.portal : -1;   /* и у «свежей»: сдвиг края решает валидатор */
                fresh[cur] = mw->fresh || mw->old < 0;
                if (mw->old >= 0 && mw->old < old_nw) old2new[mw->old] = cur;
            }
        }
        sec->wallnum = cur - sec->wallptr;
        if (ms->old >= 0 && ms->old < old_ns) map[ms->old] = map[ms->old] == -1 ? s : -2;
        if (ms->origin >= 0 && ms->origin < old_ns && ms->origin != ms->old) map[ms->origin] = -2;
        if (ms->merged >= 0 && ms->merged < old_ns) map[ms->merged] = s;
    }
    w->numsectors = m->n;
    w->numwalls = total;
    int32_t *wsec = (int32_t *)malloc((size_t)(total ? total : 1) * sizeof(int32_t));
    if (!wsec) { free(old2new); free(saved); free(oldof); free(map); free(fresh); free(wport); free(sport); return -1; }
    for (int32_t s = 0; s < w->numsectors; ++s)
        for (int32_t i = w->sectors[s].wallptr; i < w->sectors[s].wallptr + w->sectors[s].wallnum; ++i) wsec[i] = s;

    /* порталы: уцелевшие взаимные связи с той же геометрией */
    for (int32_t i = 0; i < total; ++i) {
        if (saved[i] < 0 || saved[i] >= old_nw) continue;
        const int32_t j = old2new[saved[i]];
        if (j < 0 || saved[j] != oldof[i] || w->walls[i].nextwall >= 0) continue;
        const bn_wall *a = &w->walls[i], *a2 = &w->walls[a->point2], *b = &w->walls[j], *b2 = &w->walls[b->point2];
        if (b->x != a2->x || b->y != a2->y || b2->x != a->x || b2->y != a->y) continue;
        w->walls[i].nextwall = j; w->walls[i].nextsector = wsec[j];
        w->walls[j].nextwall = i; w->walls[j].nextsector = wsec[i];
    }
    /* свежие стены — с совпадающими встречными несвязанными (M12: только у секторов, перекрывающихся по высоте) */
    bn_coord *zr = zranges(w);
    for (int32_t i = 0; i < total; ++i) {
        if (!fresh[i] || w->walls[i].nextwall >= 0) continue;
        const bn_wall *a = &w->walls[i], *a2 = &w->walls[a->point2];
        for (int32_t j = 0; j < total; ++j) {
            if (j == i || wsec[j] == wsec[i] || w->walls[j].nextwall >= 0 || wport[j] >= 0) continue;
            if (zr && !z_overlap(zr, wsec[i], wsec[j])) continue;
            const bn_wall *b = &w->walls[j], *b2 = &w->walls[b->point2];
            if (b->x != a2->x || b->y != a2->y || b2->x != a->x || b2->y != a->y) continue;
            w->walls[i].nextwall = j; w->walls[i].nextsector = wsec[j];
            w->walls[j].nextwall = i; w->walls[j].nextsector = wsec[i];
            fresh[j] = 1;
            break;
        }
    }
    free(zr);
    const int prc = keep_portals(w, old_nw, old_ns, old2new, map, wsec, wport, sport);
    free(wsec); free(wport); free(sport);
    if (prc) { free(old2new); free(saved); free(oldof); free(map); free(fresh); return -1; }
    w->derived_ok = 0;
    bn_world_rebuild_derived(w);
    bn_world_resector_sprites(w, map, old_ns);
    /* старт игрока */
    int32_t st = old_start >= 0 && old_start < old_ns ? map[old_start] : -1;
    if (st < 0) st = bn_updatesector(w, w->start.x, w->start.y, -1);
    w->start.sector = st >= 0 ? st : (w->numsectors > 0 ? 0 : -1);
    free(old2new); free(saved); free(oldof); free(map);
    if (fresh_out) *fresh_out = fresh;
    else free(fresh);
    return 0;
}

/* Пересечения стен: свежих (fresh != NULL) или всех — со всеми. Первая пара — в *a, *b.
 * M12 (ADR-0020): только у секторов, перекрывающихся по высоте (этажи друг над другом — не пересечение). */
static int32_t crossings(const bn_world *w, const uint8_t *fresh, int32_t *pa, int32_t *pb)
{
    int32_t n = 0;
    int32_t *ws = wall_sectors(w);
    bn_coord *zr = zranges(w);
    for (int32_t i = 0; i < w->numwalls; ++i) {
        if (fresh && !fresh[i]) continue;
        const bn_wall *a = &w->walls[i], *a2 = &w->walls[a->point2];
        const bn_coord ax0 = a->x < a2->x ? a->x : a2->x, ax1 = a->x > a2->x ? a->x : a2->x;
        const bn_coord ay0 = a->y < a2->y ? a->y : a2->y, ay1 = a->y > a2->y ? a->y : a2->y;
        for (int32_t j = fresh ? 0 : i + 1; j < w->numwalls; ++j) {
            if (j == i) continue;
            const bn_wall *b = &w->walls[j], *b2 = &w->walls[b->point2];
            if ((b->x < ax0 && b2->x < ax0) || (b->x > ax1 && b2->x > ax1) || (b->y < ay0 && b2->y < ay0) || (b->y > ay1 && b2->y > ay1)) continue;
            if (ws && zr && ws[i] >= 0 && ws[j] >= 0 && !z_overlap(zr, ws[i], ws[j])) continue;
            if (seg_cross(a->x, a->y, a2->x, a2->y, b->x, b->y, b2->x, b2->y)) {
                if (!n && pa) { *pa = i; *pb = j; }
                ++n;
            }
        }
    }
    free(ws);
    free(zr);
    return n;
}

/* ---- операции: снимок, проверка, откат ---- */

#if defined(__GNUC__) || defined(__clang__)
static int fail(bn_edit *ed, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#endif
static int fail(bn_edit *ed, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ed->err, sizeof ed->err, fmt, ap);
    va_end(ap);
    return -1;
}

static int take(const bn_world *w, snap *s)
{
    bn_wbuf b;
    bn_wbuf_init(&b);
    if (bn_bnmap_write(w, &b) != BN_MAPIO_OK || b.failed) { bn_wbuf_free(&b); return -1; }
    s->data = b.data;
    s->size = b.size;
    return 0;
}

static void restore(bn_world *w, const snap *s)
{
    bn_mapio_info info;
    bn_bnmap_read(w, s->data, s->size, &info);
    bn_world_rebuild_derived(w);
}

static int32_t count_errors(const bn_world *w)
{
    static bn_val_report r;
    return bn_map_validate(w, &r);
}

static int op_begin(bn_edit *ed)
{
    ed->err[0] = '\0';
    if (!ed->w->derived_ok) bn_world_rebuild_derived(ed->w);
    if (take(ed->w, &ed->pre)) return fail(ed, "out of memory (undo snapshot)");
    ed->pre_errors = count_errors(ed->w);
    return 0;
}

static void push(snap *stack, int32_t *n, snap s)
{
    if (*n == MAX_UNDO) { free(stack[0].data); memmove(&stack[0], &stack[1], (size_t)(MAX_UNDO - 1) * sizeof *stack); (*n)--; }
    stack[(*n)++] = s;
}

static void clear_stack(snap *stack, int32_t *n)
{
    for (int32_t i = 0; i < *n; ++i) free(stack[i].data);
    *n = 0;
}

static void trim_bytes(bn_edit *ed)
{
    size_t total = 0;
    for (int32_t i = 0; i < ed->nundo; ++i) total += ed->undo[i].size;
    while (ed->nundo > 1 && total > MAX_UNDO_BYTES) {
        total -= ed->undo[0].size;
        free(ed->undo[0].data);
        memmove(&ed->undo[0], &ed->undo[1], (size_t)(ed->nundo - 1) * sizeof *ed->undo);
        ed->nundo--;
    }
}

static int op_commit(bn_edit *ed)
{
    if (ed->group && ed->group_pushed) free(ed->pre.data);
    else {
        push(ed->undo, &ed->nundo, ed->pre);
        clear_stack(ed->redo, &ed->nredo);
        trim_bytes(ed);
        if (ed->group) ed->group_pushed = 1;
    }
    ed->pre.data = NULL;
    ed->revision++;
    return 0;
}

static int op_abort(bn_edit *ed)
{
    restore(ed->w, &ed->pre);
    free(ed->pre.data);
    ed->pre.data = NULL;
    return -1;
}

/* После перестройки: инварианты не хуже, чем были, и свежие стены ничего не пересекают. */
static int op_finish(bn_edit *ed, uint8_t *fresh)
{
    int32_t a = -1, b = -1;
    const int32_t x = fresh ? crossings(ed->w, fresh, &a, &b) : 0;
    free(fresh);
    if (x) { fail(ed, "walls %d and %d would cross", (int)a, (int)b); return op_abort(ed); }
    static bn_val_report r;
    const int32_t errs = bn_map_validate(ed->w, &r);
    if (errs > ed->pre_errors) {
        fail(ed, "the map would break: %s", r.stored ? r.issues[0].msg : "validator error");
        return op_abort(ed);
    }
    return op_commit(ed);
}

static int rebuild(bn_edit *ed, model *m)
{
    uint8_t *fresh = NULL;
    const int rc = model_emit(m, ed->w, &fresh);
    model_free(m);
    if (rc) { fail(ed, "out of memory or limits"); return op_abort(ed); }
    return op_finish(ed, fresh);
}

/* ---- жизненный цикл ---- */

bn_edit *bn_edit_create(bn_world *w)
{
    bn_edit *ed = (bn_edit *)calloc(1, sizeof *ed);
    if (!ed) return NULL;
    ed->w = w;
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    return ed;
}

void bn_edit_destroy(bn_edit *ed)
{
    if (!ed) return;
    clear_stack(ed->undo, &ed->nundo);
    clear_stack(ed->redo, &ed->nredo);
    free(ed->pre.data);
    free(ed);
}

bn_world *bn_edit_world(bn_edit *ed) { return ed->w; }
const char *bn_edit_error(const bn_edit *ed) { return ed->err; }
uint32_t bn_edit_revision(const bn_edit *ed) { return ed->revision; }
int32_t bn_edit_undo_count(const bn_edit *ed) { return ed->nundo; }
int32_t bn_edit_redo_count(const bn_edit *ed) { return ed->nredo; }
void bn_edit_group_begin(bn_edit *ed) { if (ed->group++ == 0) ed->group_pushed = 0; }
void bn_edit_group_end(bn_edit *ed) { if (ed->group > 0) ed->group--; }

void bn_edit_clear_redo(bn_edit *ed) { clear_stack(ed->redo, &ed->nredo); }

void bn_edit_reset_history(bn_edit *ed)
{
    clear_stack(ed->undo, &ed->nundo);
    clear_stack(ed->redo, &ed->nredo);
    ed->revision++;
    if (!ed->w->derived_ok) bn_world_rebuild_derived(ed->w);
}

static int step(bn_edit *ed, snap *from, int32_t *nfrom, snap *to, int32_t *nto)
{
    if (*nfrom == 0) return -1;
    snap cur;
    if (take(ed->w, &cur)) return fail(ed, "out of memory");
    snap s = from[--(*nfrom)];
    restore(ed->w, &s);
    free(s.data);
    push(to, nto, cur);
    ed->revision++;
    return 0;
}

int bn_edit_undo(bn_edit *ed) { return step(ed, ed->undo, &ed->nundo, ed->redo, &ed->nredo); }
int bn_edit_redo(bn_edit *ed) { return step(ed, ed->redo, &ed->nredo, ed->undo, &ed->nundo); }

/* ---- запросы ---- */

int32_t bn_edit_walls_at(const bn_world *w, bn_coord x, bn_coord y, int32_t *out, int32_t max)
{
    int32_t n = 0;
    for (int32_t i = 0; i < w->numwalls; ++i)
        if (w->walls[i].x == x && w->walls[i].y == y) { if (n < max) out[n] = i; ++n; }
    return n;
}

int32_t bn_edit_sector_at(const bn_world *w, bn_coord x, bn_coord y)
{
    for (int32_t s = 0; s < w->numsectors; ++s) if (bn_inside(w, x, y, s)) return s;
    return -1;
}

int32_t bn_edit_check(const bn_world *w, char *msg, size_t msglen)
{
    static bn_val_report r;
    const int32_t errs = bn_map_validate(w, &r);
    int32_t a = -1, b = -1;
    const int32_t x = crossings(w, NULL, &a, &b);
    if (msg && msglen) {
        if (errs) snprintf(msg, msglen, "%d error(s): %s", (int)errs, r.stored ? r.issues[0].msg : "?");
        else if (x) snprintf(msg, msglen, "%d wall crossing(s): walls %d and %d", (int)x, (int)a, (int)b);
        else snprintf(msg, msglen, "ok (%d warning(s))", (int)r.warnings);
    }
    return errs + x;
}

/* ---- новые стены ---- */

static void wall_defaults(mwall *mw, const bn_wall *like, bn_coord x, bn_coord y)
{
    memset(mw, 0, sizeof *mw);
    if (like) mw->w = *like;
    else { mw->w.yrepeat = 8; mw->w.xrepeat = 8; }
    mw->w.x = x;
    mw->w.y = y;
    mw->w.nextwall = mw->w.nextsector = -1;
    mw->w.portal = -1;
    mw->w.lotag = mw->w.hitag = 0;
    mw->w.extra = 0;
    mw->w.cstat = (uint16_t)(mw->w.cstat & ~(BN_WALL_MASKED | BN_WALL_ONEWAY | BN_WALL_TRANS | BN_WALL_TRANS_REV));
    mw->old = -1;
    mw->fresh = 1;
}

/* xrepeat по длине стены (как у построителя карт): 8 единиц мира на тексель */
static void fix_repeats(mloop *l)
{
    for (int32_t i = 0; i < l->n; ++i) {
        if (!l->v[i].fresh || l->v[i].old >= 0) continue;
        const bn_wall *a = &l->v[i].w, *b = &l->v[(i + 1) % l->n].w;
        const int32_t len = bn_length2d(b->x - a->x, b->y - a->y);
        l->v[i].w.xrepeat = (uint8_t)bn_clamp32((len + 32) / 64, 1, 255);
        if (!l->v[i].w.yrepeat) l->v[i].w.yrepeat = 8;
    }
}

/* Нормализовать многоугольник: без повтора первой точки и одинаковых соседних. */
static int32_t clean_pts(const bn_point *in, int32_t n, bn_point *out)
{
    int32_t m = 0;
    for (int32_t i = 0; i < n; ++i) {
        if (m > 0 && out[m - 1].x == in[i].x && out[m - 1].y == in[i].y) continue;
        out[m++] = in[i];
    }
    while (m > 1 && out[m - 1].x == out[0].x && out[m - 1].y == out[0].y) --m;
    return m;
}

static int simple_poly(const bn_point *p, int32_t n)
{
    for (int32_t i = 0; i < n; ++i)
        for (int32_t j = i + 1; j < n; ++j) {
            if (p[i].x == p[j].x && p[i].y == p[j].y) return 0;
            if (j == i + 1 || (i == 0 && j == n - 1)) continue;
            const bn_point *a = &p[i], *a2 = &p[(i + 1) % n], *b = &p[j], *b2 = &p[(j + 1) % n];
            if (seg_cross(a->x, a->y, a2->x, a2->y, b->x, b->y, b2->x, b2->y)) return 0;
        }
    return 1;
}

/* M12: стена на этаже операции (act — маска секторов этажа, NULL — все; производные данные мира готовы). */
static int wall_act(const bn_world *w, const uint8_t *act, int32_t k) { return !act || act[w->wall_sect[k]]; }

static int on_any_wall_a(const bn_world *w, const uint8_t *act, int64_t x, int64_t y)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        if (!wall_act(w, act, i)) continue;
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if (on_seg(x, y, a->x, a->y, b->x, b->y)) return 1;
    }
    return 0;
}

static int32_t sector_at_a(const bn_world *w, const uint8_t *act, bn_coord x, bn_coord y)
{
    for (int32_t s = 0; s < w->numsectors; ++s) if ((!act || act[s]) && bn_inside(w, x, y, s)) return s;
    return -1;
}

static int poly_crosses_world(const bn_world *w, const uint8_t *act, const bn_point *p, int32_t n, int closed)
{
    for (int32_t i = 0; i < (closed ? n : n - 1); ++i) {
        const bn_point *a = &p[i], *b = &p[(i + 1) % n];
        for (int32_t k = 0; k < w->numwalls; ++k) {
            if (!wall_act(w, act, k)) continue;
            const bn_wall *c = &w->walls[k], *d = &w->walls[c->point2];
            if (seg_cross(a->x, a->y, b->x, b->y, c->x, c->y, d->x, d->y)) return 1;
        }
    }
    return 0;
}

/* Стена мира (на этаже act), совпадающая с ребром (в любую сторону); −1 — нет. */
static int32_t wall_on_edge(const bn_world *w, const uint8_t *act, const bn_point *a, const bn_point *b)
{
    for (int32_t k = 0; k < w->numwalls; ++k) {
        if (!wall_act(w, act, k)) continue;
        const bn_wall *c = &w->walls[k], *d = &w->walls[c->point2];
        if ((c->x == a->x && c->y == a->y && d->x == b->x && d->y == b->y) ||
            (c->x == b->x && c->y == b->y && d->x == a->x && d->y == a->y)) return k;
    }
    return -1;
}

static int32_t sector_of_wall(const bn_world *w, int32_t wall)
{
    for (int32_t s = 0; s < w->numsectors; ++s)
        if (wall >= w->sectors[s].wallptr && wall < w->sectors[s].wallptr + w->sectors[s].wallnum) return s;
    return -1;
}

static void fresh_sector_props(bn_sector *s)
{
    s->lotag = s->hitag = 0;
    s->extra = 0;
    s->flags = 0;
    s->ceiling.portal = s->floor.portal = -1;
}

/* ---- сектор ---- */

int bn_edit_add_sector(bn_edit *ed, const bn_point *in, int32_t n_in, int32_t *out_sector)
{
    bn_world *w = ed->w;
    if (n_in < 3 || n_in > MAX_LOOP) return fail(ed, "a sector needs 3..%d points", MAX_LOOP);
    bn_point *p = (bn_point *)malloc((size_t)n_in * sizeof *p);
    if (!p) return fail(ed, "out of memory");
    const int32_t n = clean_pts(in, n_in, p);
    int rc = 0;
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    uint8_t *act = level_mask(ed);                      /* M12 (ADR-0020): только секторы этажа (NULL — все) */
    if (ed->lvl_on && !act) { free(p); return fail(ed, "out of memory"); }
    if (n < 3) rc = fail(ed, "a sector needs at least 3 different points");
    else if (!simple_poly(p, n)) rc = fail(ed, "the outline crosses itself");
    else if (area2_pts(p, n) == 0) rc = fail(ed, "the sector has zero area");
    else if (poly_crosses_world(w, act, p, n, 1)) rc = fail(ed, "the outline crosses existing walls");
    if (rc) { free(p); free(act); return rc; }
    /* внутри одного сектора или снаружи всех */
    int32_t host = -1, inside = 0, other = 0;
    for (int32_t i = 0; i < n && !rc; ++i) {
        if (on_any_wall_a(w, act, p[i].x, p[i].y)) { other++; continue; }
        const int32_t s = sector_at_a(w, act, p[i].x, p[i].y);
        if (s < 0) { other++; continue; }
        if (host >= 0 && s != host) rc = fail(ed, "the outline spans several sectors");
        host = s;
        inside++;
    }
    if (!rc && inside && other) rc = fail(ed, "the outline must lie entirely inside one sector or outside all; to add a room against a wall inside a sector, split the sector");
    if (!rc && !inside) {
        /* снаружи: рёбра не проходят по чужим секторам, внутри нет чужих вершин */
        for (int32_t i = 0; i < n && !rc; ++i) {
            const bn_point *a = &p[i], *b = &p[(i + 1) % n];
            const bn_coord mx = (bn_coord)(((int64_t)a->x + b->x) / 2), my = (bn_coord)(((int64_t)a->y + b->y) / 2);
            if (wall_on_edge(w, act, a, b) < 0 && !on_any_wall_a(w, act, mx, my) && sector_at_a(w, act, mx, my) >= 0)
                rc = fail(ed, "the outline passes through an existing sector (split it instead)");
        }
        for (int32_t k = 0; k < w->numwalls && !rc; ++k)
            if (wall_act(w, act, k) && in_poly(w->walls[k].x, w->walls[k].y, p, n)) rc = fail(ed, "the outline would contain existing walls");
    }
    if (rc) { free(p); free(act); return rc; }
    if (op_begin(ed)) { free(p); free(act); return -1; }
    model m;
    if (model_load(&m, w)) { free(p); free(act); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    msec *ns = model_add(&m);
    if (!ns) { free(p); free(act); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    const bn_wall *like = NULL;
    if (host >= 0) {
        ns->s = m.secs[host].s;
        like = m.secs[host].nloops && m.secs[host].loops[0].n ? &m.secs[host].loops[0].v[0].w : NULL;
    } else {
        int32_t nb = -1, nw = -1;
        for (int32_t i = 0; i < n && nw < 0; ++i) nw = wall_on_edge(w, act, &p[i], &p[(i + 1) % n]);
        if (nw >= 0) nb = sector_of_wall(w, nw);
        if (nb >= 0) { ns->s = w->sectors[nb]; like = &w->walls[nw]; }
        else {
            memset(&ns->s, 0, sizeof ns->s);
            ns->s.ceiling.z = ed->lvl_on ? ed->lvl_z - (BN_EDIT_DEFAULT_FLOORZ - BN_EDIT_DEFAULT_CEILZ) : BN_EDIT_DEFAULT_CEILZ;
            ns->s.floor.z = ed->lvl_on ? ed->lvl_z : BN_EDIT_DEFAULT_FLOORZ;
        }
    }
    fresh_sector_props(&ns->s);
    mloop *l = sec_add_loop(ns);
    int ok = l != NULL;
    for (int32_t i = 0; ok && i < n; ++i) {
        mwall mw;
        const int32_t ew = host < 0 ? wall_on_edge(w, act, &p[i], &p[(i + 1) % n]) : -1;
        wall_defaults(&mw, ew >= 0 ? &w->walls[ew] : like, p[i].x, p[i].y);
        ok = loop_insert(l, l->n, &mw) == 0;
    }
    if (ok) fix_repeats(l);
    if (ok && host >= 0) {
        /* внутренний сектор: у внешнего — остров по тому же контуру; острова внутри — к новому */
        msec *hs = &m.secs[host];
        ns = &m.secs[m.n - 1];
        int32_t houter = 0;
        for (int32_t k = 1; k < hs->nloops; ++k)
            if (abs64(loop_area2(&hs->loops[k])) > abs64(loop_area2(&hs->loops[houter]))) houter = k;
        for (int32_t k = hs->nloops - 1; k >= 0 && ok; --k) {
            if (k == houter) continue;
            const mwall *v0 = &hs->loops[k].v[0];
            if (!in_poly(v0->w.x, v0->w.y, p, n)) continue;
            mloop *dst = sec_add_loop(ns);
            if (!dst) { ok = 0; break; }
            *dst = hs->loops[k];
            hs->loops[k] = hs->loops[--hs->nloops];
            if (houter == hs->nloops) houter = k;
        }
        mloop *isl = ok ? sec_add_loop(hs) : NULL;
        ok = isl != NULL;
        for (int32_t i = 0; ok && i < n; ++i) {
            mwall mw;
            wall_defaults(&mw, like, p[i].x, p[i].y);
            ok = loop_insert(isl, isl->n, &mw) == 0;
        }
        if (ok) fix_repeats(isl);
    }
    free(p);
    free(act);
    if (!ok) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    const int32_t idx = m.n - 1;
    if (rebuild(ed, &m)) return -1;
    if (out_sector) *out_sector = idx;
    return 0;
}

static int32_t loop_find(const mloop *l, bn_coord x, bn_coord y)
{
    for (int32_t i = 0; i < l->n; ++i) if (l->v[i].w.x == x && l->v[i].w.y == y) return i;
    return -1;
}

int bn_edit_split_sector(bn_edit *ed, int32_t sector, const bn_point *path, int32_t n)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (n < 2 || n > MAX_LOOP) return fail(ed, "a split line needs 2..%d points", MAX_LOOP);
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    for (int32_t i = 1; i + 1 < n; ++i)
        if (on_any_wall(w, path[i].x, path[i].y) || !bn_inside(w, path[i].x, path[i].y, sector))
            return fail(ed, "split line points must be inside the sector");
    for (int32_t i = 0; i + 1 < n; ++i) {
        const bn_coord mx = (bn_coord)(((int64_t)path[i].x + path[i + 1].x) / 2), my = (bn_coord)(((int64_t)path[i].y + path[i + 1].y) / 2);
        if (path[i].x == path[i + 1].x && path[i].y == path[i + 1].y) return fail(ed, "repeated point in the split line");
        if (on_any_wall(w, mx, my) || !bn_inside(w, mx, my, sector)) return fail(ed, "the split line leaves the sector");
        for (int32_t j = i + 2; j + 1 < n; ++j)
            if (seg_cross(path[i].x, path[i].y, path[i + 1].x, path[i + 1].y, path[j].x, path[j].y, path[j + 1].x, path[j + 1].y))
                return fail(ed, "the split line crosses itself");
    }
    {                                                   /* M12: стены секторов, перекрывающихся по высоте */
        bn_coord *zr = zranges(w);
        uint8_t *act = (uint8_t *)malloc((size_t)(w->numsectors ? w->numsectors : 1));
        if (zr && act) for (int32_t k = 0; k < w->numsectors; ++k) act[k] = (uint8_t)z_overlap(zr, k, sector);
        const int bad = poly_crosses_world(w, zr && act ? act : NULL, path, n, 0);
        free(zr);
        free(act);
        if (bad) return fail(ed, "the split line crosses walls");
    }
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    msec *s = &m.secs[sector];
    int32_t li = -1, a = -1, b = -1;
    for (int32_t k = 0; k < s->nloops; ++k) {
        const int32_t ia = loop_find(&s->loops[k], path[0].x, path[0].y), ib = loop_find(&s->loops[k], path[n - 1].x, path[n - 1].y);
        if (ia >= 0 && ib >= 0) { li = k; a = ia; b = ib; break; }
    }
    int32_t outer = 0;
    for (int32_t k = 1; k < s->nloops; ++k) if (abs64(loop_area2(&s->loops[k])) > abs64(loop_area2(&s->loops[outer]))) outer = k;
    if (li < 0 || a == b) { model_free(&m); fail(ed, "the split line must start and end at corners of the same outline"); return op_abort(ed); }
    if (li != outer) { model_free(&m); fail(ed, "split along the outer outline (islands cannot be split)"); return op_abort(ed); }
    const mloop L = s->loops[li];
    const int32_t L_n = L.n;
    if (n == 2 && ((a + 1) % L_n == b || (b + 1) % L_n == a)) { model_free(&m); fail(ed, "these corners are already joined by a wall"); return op_abort(ed); }
    const bn_wall *like = &L.v[a].w;
    mloop A = { 0 }, B = { 0 };
    int ok = 1;
    for (int32_t i = a; ok && i != b; i = (i + 1) % L_n) ok = loop_insert(&A, A.n, &L.v[i]) == 0;
    for (int32_t k = n - 1; ok && k >= 1; --k) { mwall mw; wall_defaults(&mw, like, path[k].x, path[k].y); ok = loop_insert(&A, A.n, &mw) == 0; }
    for (int32_t i = b; ok && i != a; i = (i + 1) % L_n) ok = loop_insert(&B, B.n, &L.v[i]) == 0;
    for (int32_t k = 0; ok && k + 1 < n; ++k) { mwall mw; wall_defaults(&mw, like, path[k].x, path[k].y); ok = loop_insert(&B, B.n, &mw) == 0; }
    if (!ok) { free(A.v); free(B.v); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    fix_repeats(&A);
    fix_repeats(&B);
    /* острова — к той половине, в которой лежат */
    bn_point *pa = (bn_point *)malloc((size_t)A.n * sizeof *pa);
    if (!pa) { free(A.v); free(B.v); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    for (int32_t i = 0; i < A.n; ++i) { pa[i].x = A.v[i].w.x; pa[i].y = A.v[i].w.y; }
    msec half;
    memset(&half, 0, sizeof half);
    half.s = s->s;
    half.old = -1;
    half.origin = sector;
    half.merged = -1;
    mloop *hb = sec_add_loop(&half);
    ok = hb != NULL;
    if (ok) *hb = B;
    free(L.v);
    s->loops[li] = A;
    for (int32_t k = s->nloops - 1; ok && k >= 0; --k) {
        if (k == li) continue;
        const mwall *v0 = &s->loops[k].v[0];
        if (in_poly(v0->w.x, v0->w.y, pa, A.n)) continue;
        mloop *dst = sec_add_loop(&half);
        if (!dst) { ok = 0; break; }
        *dst = s->loops[k];
        s->loops[k] = s->loops[--s->nloops];
        if (li == s->nloops) li = k;
    }
    free(pa);
    msec *slot = ok ? model_add(&m) : NULL;
    if (!slot) { sec_free(&half); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    *slot = half;
    return rebuild(ed, &m);
}

typedef struct { mwall mw; bn_coord ex, ey; uint8_t used; } edge;

int bn_edit_join_sectors(bn_edit *ed, int32_t a, int32_t b)
{
    bn_world *w = ed->w;
    if (a < 0 || b < 0 || a >= w->numsectors || b >= w->numsectors || a == b) return fail(ed, "pick two different sectors");
    int shared = 0;
    for (int32_t i = w->sectors[a].wallptr; i < w->sectors[a].wallptr + w->sectors[a].wallnum; ++i) shared |= w->walls[i].nextsector == b;
    if (!shared) return fail(ed, "the sectors do not share a wall");
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    int32_t ne = 0;
    for (int32_t k = 0; k < 2; ++k) {
        const msec *s = &m.secs[k ? b : a];
        for (int32_t li = 0; li < s->nloops; ++li) ne += s->loops[li].n;
    }
    edge *e = (edge *)calloc((size_t)ne, sizeof *e);
    if (!e) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    int32_t cnt = 0;
    for (int32_t k = 0; k < 2; ++k) {
        const msec *s = &m.secs[k ? b : a];
        const int32_t other = k ? a : b;
        for (int32_t li = 0; li < s->nloops; ++li) {
            const mloop *l = &s->loops[li];
            for (int32_t i = 0; i < l->n; ++i) {
                if (l->v[i].w.nextsector == other) continue;          /* общая стена — исчезает */
                e[cnt].mw = l->v[i];
                e[cnt].ex = l->v[(i + 1) % l->n].w.x;
                e[cnt].ey = l->v[(i + 1) % l->n].w.y;
                cnt++;
            }
        }
    }
    msec joined;
    memset(&joined, 0, sizeof joined);
    joined.s = m.secs[a].s;
    joined.old = a;
    joined.origin = a;
    joined.merged = b;
    int ok = 1;
    for (int32_t i = 0; i < cnt && ok; ++i) {
        if (e[i].used) continue;
        mloop *l = sec_add_loop(&joined);
        if (!l) { ok = 0; break; }
        int32_t c = i;
        while (ok) {
            e[c].used = 1;
            if (loop_insert(l, l->n, &e[c].mw)) { ok = 0; break; }
            if (e[c].ex == e[i].mw.w.x && e[c].ey == e[i].mw.w.y) break;
            int32_t next = -1, cands = 0;
            for (int32_t j = 0; j < cnt; ++j)
                if (!e[j].used && e[j].mw.w.x == e[c].ex && e[j].mw.w.y == e[c].ey) { if (next < 0) next = j; cands++; }
            if (next < 0 || cands > 1) { ok = 0; fail(ed, cands > 1 ? "the joined outline touches itself at a corner" : "the joined outline does not close"); break; }
            c = next;
        }
    }
    free(e);
    if (!ok) { sec_free(&joined); model_free(&m); if (!ed->err[0]) fail(ed, "out of memory"); return op_abort(ed); }
    sec_free(&m.secs[a]);
    m.secs[a] = joined;
    model_remove(&m, b);
    return rebuild(ed, &m);
}

int bn_edit_delete_sector(bn_edit *ed, int32_t sector)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (w->numsectors == 1) return fail(ed, "cannot delete the last sector");
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    model_remove(&m, sector);
    return rebuild(ed, &m);
}

/* ---- точки ---- */

/* M12.3 (ADR-0020): перенос точки — в секторах mask (NULL — во всех) и по ту сторону порталов. */
#define MAX_PMOVES 16
typedef struct { bn_coord x, y, nx, ny; uint8_t *mask; } pmove;

static uint8_t *overlap_mask(const bn_world *w, const bn_coord *zr, int32_t t)
{
    uint8_t *m = (uint8_t *)malloc((size_t)(w->numsectors ? w->numsectors : 1));
    if (m) for (int32_t s = 0; s < w->numsectors; ++s) m[s] = (uint8_t)z_overlap(zr, s, t);
    return m;
}

/* Добавить перенос (тот же — объединить маски: NULL — все секторы). 0 — ок, −1 — нет места или памяти. */
static int pmove_add(pmove *mv, int32_t *n, bn_coord x, bn_coord y, bn_coord nx, bn_coord ny, uint8_t *mask, int32_t ns)
{
    for (int32_t k = 0; k < *n; ++k) {
        if (mv[k].x != x || mv[k].y != y || mv[k].nx != nx || mv[k].ny != ny) continue;
        if (!mv[k].mask || !mask) { free(mv[k].mask); free(mask); mv[k].mask = NULL; return 0; }
        for (int32_t s = 0; s < ns; ++s) mv[k].mask[s] |= mask[s];
        free(mask);
        return 0;
    }
    if (*n >= MAX_PMOVES) { free(mask); return -1; }
    mv[*n].x = x; mv[*n].y = y; mv[*n].nx = nx; mv[*n].ny = ny; mv[*n].mask = mask;
    (*n)++;
    return 0;
}

static int sector_has_vertex(const bn_world *w, int32_t s, bn_coord x, bn_coord y, int outer_only)
{
    const bn_sector *sec = &w->sectors[s];
    if (outer_only) {                                   /* внешний контур — первый (так собирает model_emit) */
        int32_t i = sec->wallptr, n = 0;
        do { if (w->walls[i].x == x && w->walls[i].y == y) return 1; i = w->walls[i].point2; } while (i != sec->wallptr && ++n < sec->wallnum);
        return 0;
    }
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) if (w->walls[i].x == x && w->walls[i].y == y) return 1;
    return 0;
}

/* Перенос точек pts на (dx, dy) в секторах этажа. moved_sector < 0 — точки тянут вершины по ту сторону
 * порталов; ≥ 0 — переносится этот сектор целиком: его спрайты едут с ним, преобразования его порталов
 * пересчитываются (дальний конец портала остаётся на месте). */
static int move_points(bn_edit *ed, const bn_point *pts, int32_t npts, bn_coord dx, bn_coord dy, int32_t moved_sector)
{
    bn_world *w = ed->w;
    if (dx == 0 && dy == 0) return 0;
    if (npts <= 0 || npts > MAX_LOOP) return fail(ed, "nothing to move");
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    for (int32_t k = 0; k < npts; ++k) {
        const int64_t nx = (int64_t)pts[k].x + dx, ny = (int64_t)pts[k].y + dy;
        if (nx <= -BN_COORD_HARD_LIMIT || nx >= BN_COORD_HARD_LIMIT || ny <= -BN_COORD_HARD_LIMIT || ny >= BN_COORD_HARD_LIMIT)
            return fail(ed, "outside the map limits");
    }
    uint8_t *m0 = level_mask(ed);
    if (ed->lvl_on && !m0) return fail(ed, "out of memory");
    for (int32_t k = 0; k < npts; ++k) {
        int has = 0, taken = 0;
        const bn_coord nx = pts[k].x + dx, ny = pts[k].y + dy;
        int self = 0;                                   /* место занято точкой, которая тоже уезжает */
        for (int32_t q = 0; q < npts; ++q) self |= pts[q].x == nx && pts[q].y == ny;
        for (int32_t i = 0; i < w->numwalls; ++i) {
            if (!wall_act(w, m0, i)) continue;
            has |= w->walls[i].x == pts[k].x && w->walls[i].y == pts[k].y;
            taken |= !self && w->walls[i].x == nx && w->walls[i].y == ny;
        }
        if (!has) { free(m0); return fail(ed, "no corner at this point"); }
        if (taken) { free(m0); return fail(ed, "another corner is already there"); }
    }
    pmove mv[MAX_PMOVES];
    int32_t n = 0;
    for (int32_t k = 0; k < npts && n < MAX_PMOVES; ++k) {
        uint8_t *mk = NULL;
        if (m0) { mk = (uint8_t *)malloc((size_t)(w->numsectors ? w->numsectors : 1)); if (mk) memcpy(mk, m0, (size_t)w->numsectors); }
        if (m0 && !mk) { free(m0); for (int32_t q = 0; q < n; ++q) free(mv[q].mask); return fail(ed, "out of memory"); }
        pmove_add(mv, &n, pts[k].x, pts[k].y, (bn_coord)(pts[k].x + dx), (bn_coord)(pts[k].y + dy), mk, w->numsectors);
    }
    free(m0);
    /* порталы: вершина края стены-портала и вершина внешнего контура с порталом плоскости — по ту сторону */
    bn_coord *zr = moved_sector < 0 ? zranges(w) : NULL;
    for (int32_t k = 0; k < n && zr; ++k)
        for (int32_t s = 0; s < w->numsectors; ++s) {
            if (mv[k].mask && !mv[k].mask[s]) continue;
            const bn_sector *sec = &w->sectors[s];
            for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
                const int32_t p = w->walls[i].portal;
                if (p < 0 || p >= w->numportals) continue;
                const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
                if (!((a->x == mv[k].x && a->y == mv[k].y) || (b->x == mv[k].x && b->y == mv[k].y))) continue;
                bn_xform t;
                bn_xform_of_portal(&w->portals[p], &t);
                bn_coord px, py, pnx, pny;
                bn_xform_xy(&t, mv[k].x, mv[k].y, &px, &py);
                bn_xform_xy(&t, mv[k].nx, mv[k].ny, &pnx, &pny);
                const int32_t ts = w->portals[p].dst_sector;
                if (ts >= 0 && ts < w->numsectors) pmove_add(mv, &n, px, py, pnx, pny, overlap_mask(w, zr, ts), w->numsectors);
            }
            for (int pl = 0; pl < 2; ++pl) {
                const int32_t p = pl ? sec->floor.portal : sec->ceiling.portal;
                if (p < 0 || p >= w->numportals || !sector_has_vertex(w, s, mv[k].x, mv[k].y, 1)) continue;
                bn_xform t;
                bn_xform_of_portal(&w->portals[p], &t);
                bn_coord px, py, pnx, pny;
                bn_xform_xy(&t, mv[k].x, mv[k].y, &px, &py);
                bn_xform_xy(&t, mv[k].nx, mv[k].ny, &pnx, &pny);
                const int32_t ts = w->portals[p].dst_sector;
                if (ts >= 0 && ts < w->numsectors) pmove_add(mv, &n, px, py, pnx, pny, overlap_mask(w, zr, ts), w->numsectors);
            }
        }
    free(zr);
    if (op_begin(ed)) { for (int32_t k = 0; k < n; ++k) free(mv[k].mask); return -1; }
    if (moved_sector >= 0 && moved_sector < w->numsectors) {
        /* порталы сектора: S→T при сдвиге S на m — перенос −R·m; обратная запись T→S — +m */
        const bn_sector *sec = &w->sectors[moved_sector];
        int32_t refs[2 + 1024];
        int32_t nr = 0;
        refs[nr++] = sec->floor.portal;
        refs[nr++] = sec->ceiling.portal;
        for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum && nr < 2 + 1024; ++i) refs[nr++] = w->walls[i].portal;
        for (int32_t k = 0; k < nr; ++k) {
            const int32_t p = refs[k];
            if (p < 0 || p >= w->numportals) continue;
            bn_portal *pr = &w->portals[p];
            if (pr->dst_sector == moved_sector || pr->dst_sector < 0 || pr->dst_sector >= w->numsectors) continue;
            int32_t r = -1;
            if (pr->dst_wall >= 0 && pr->dst_wall < w->numwalls) r = w->walls[pr->dst_wall].portal;
            else if (k == 0) r = w->sectors[pr->dst_sector].ceiling.portal;
            else if (k == 1) r = w->sectors[pr->dst_sector].floor.portal;
            int64_t rx, ry;
            bn_xform_rotate((int32_t)((uint32_t)pr->rot >> 30), dx, dy, &rx, &ry);
            pr->dx = (bn_coord)(pr->dx - rx);
            pr->dy = (bn_coord)(pr->dy - ry);
            if (r >= 0 && r < w->numportals) { w->portals[r].dx += dx; w->portals[r].dy += dy; }
        }
        for (int32_t j = w->head_sect[moved_sector]; j >= 0; j = w->next_sect[j]) {
            w->sprites[j].x += dx;
            w->sprites[j].y += dy;
        }
    }
    model m;
    if (model_load(&m, w)) { for (int32_t k = 0; k < n; ++k) free(mv[k].mask); model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    for (int32_t s = 0; s < m.n; ++s)
        for (int32_t k = 0; k < m.secs[s].nloops; ++k) {
            mloop *l = &m.secs[s].loops[k];
            for (int32_t i = 0; i < l->n; ++i)
                for (int32_t q = 0; q < n; ++q) {
                    if (l->v[i].w.x != mv[q].x || l->v[i].w.y != mv[q].y) continue;
                    if (mv[q].mask && (m.secs[s].old < 0 || !mv[q].mask[m.secs[s].old])) continue;
                    l->v[i].w.x = mv[q].nx;
                    l->v[i].w.y = mv[q].ny;
                    l->v[i].fresh = 1;
                    l->v[(i + l->n - 1) % l->n].fresh = 1;
                    break;
                }
        }
    for (int32_t k = 0; k < n; ++k) free(mv[k].mask);
    return rebuild(ed, &m);
}

int bn_edit_move_point(bn_edit *ed, bn_coord x, bn_coord y, bn_coord nx, bn_coord ny)
{
    if (nx <= -BN_COORD_HARD_LIMIT || nx >= BN_COORD_HARD_LIMIT || ny <= -BN_COORD_HARD_LIMIT || ny >= BN_COORD_HARD_LIMIT)
        return fail(ed, "outside the map limits");
    const bn_point p = { x, y };
    return move_points(ed, &p, 1, (bn_coord)((int64_t)nx - x), (bn_coord)((int64_t)ny - y), -1);
}

int bn_edit_move_wall(bn_edit *ed, int32_t wall, bn_coord dx, bn_coord dy)
{
    bn_world *w = ed->w;
    if (wall < 0 || wall >= w->numwalls) return fail(ed, "no such wall");
    const bn_point p[2] = { { w->walls[wall].x, w->walls[wall].y }, { w->walls[w->walls[wall].point2].x, w->walls[w->walls[wall].point2].y } };
    return move_points(ed, p, 2, dx, dy, -1);
}

int bn_edit_move_sector(bn_edit *ed, int32_t sector, bn_coord dx, bn_coord dy)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    const bn_sector *sec = &w->sectors[sector];
    if (sec->wallnum > MAX_LOOP) return fail(ed, "the sector is too big to move");
    bn_point *p = (bn_point *)malloc((size_t)(sec->wallnum ? sec->wallnum : 1) * sizeof *p);
    if (!p) return fail(ed, "out of memory");
    int32_t n = 0;
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) { p[n].x = w->walls[i].x; p[n].y = w->walls[i].y; ++n; }
    const int rc = move_points(ed, p, n, dx, dy, sector);
    free(p);
    return rc;
}

int bn_edit_paste_sector(bn_edit *ed, const bn_point *pts, int32_t n, const bn_sector *look, const bn_wall *walls, int32_t *out_sector)
{
    bn_world *w = ed->w;
    int32_t s = -1;
    bn_edit_group_begin(ed);
    int rc = bn_edit_add_sector(ed, pts, n, &s);
    if (!rc && look && s >= 0) {
        rc = op_begin(ed);
        if (!rc) {
            bn_sector *sec = &w->sectors[s];
            const int32_t fp = sec->floor.portal, cp = sec->ceiling.portal;
            const bn_coord shift = ed->lvl_on ? ed->lvl_z - look->floor.z : 0;   /* на другом этаже — тот же вид, пол этажа */
            sec->ceiling = look->ceiling;
            sec->floor = look->floor;
            sec->ceiling.z += shift;
            sec->floor.z += shift;
            sec->ceiling.portal = cp;
            sec->floor.portal = fp;
            sec->visibility = look->visibility;
            sec->lotag = look->lotag;
            sec->hitag = look->hitag;
            for (int32_t i = sec->wallptr; walls && i < sec->wallptr + sec->wallnum; ++i) {
                bn_wall *wl = &w->walls[i];
                const bn_wall *e = &w->walls[wl->point2];
                for (int32_t k = 0; k < n; ++k) {
                    if (pts[k].x != wl->x || pts[k].y != wl->y) continue;
                    const int32_t kn = (k + 1) % n, kp = (k + n - 1) % n;
                    const bn_wall *src = (pts[kn].x == e->x && pts[kn].y == e->y) ? &walls[k]
                                       : (pts[kp].x == e->x && pts[kp].y == e->y) ? &walls[kp] : NULL;
                    if (!src) break;
                    wl->picnum = src->picnum; wl->overpicnum = src->overpicnum;
                    wl->shade = src->shade; wl->pal = src->pal;
                    wl->xrepeat = src->xrepeat; wl->yrepeat = src->yrepeat;
                    wl->xpan = src->xpan; wl->ypan = src->ypan;
                    wl->cstat = (uint16_t)(src->cstat & ~(wl->nextwall < 0 ? (BN_WALL_MASKED | BN_WALL_ONEWAY) : 0));
                    wl->lotag = src->lotag; wl->hitag = src->hitag;
                    break;
                }
            }
            rc = op_finish(ed, NULL);
        }
    }
    bn_edit_group_end(ed);
    if (!rc && out_sector) *out_sector = s;
    return rc;
}

/* ---- M12.3 (ADR-0020): порталы ---- */

/* Убрать записи portals[] без ссылок; ссылки — на новые номера. */
static void compact_portals(bn_world *w)
{
    const int32_t np = w->numportals;
    if (np <= 0) return;
    int32_t *renum = (int32_t *)malloc((size_t)np * sizeof *renum);
    if (!renum) return;
    for (int32_t p = 0; p < np; ++p) renum[p] = -1;
    for (int32_t i = 0; i < w->numwalls; ++i) if (w->walls[i].portal >= 0 && w->walls[i].portal < np) renum[w->walls[i].portal] = 0;
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (w->sectors[s].floor.portal >= 0 && w->sectors[s].floor.portal < np) renum[w->sectors[s].floor.portal] = 0;
        if (w->sectors[s].ceiling.portal >= 0 && w->sectors[s].ceiling.portal < np) renum[w->sectors[s].ceiling.portal] = 0;
    }
    int32_t n = 0;
    for (int32_t p = 0; p < np; ++p) if (renum[p] == 0) { w->portals[n] = w->portals[p]; renum[p] = n++; }
    w->numportals = n;
    for (int32_t i = 0; i < w->numwalls; ++i) if (w->walls[i].portal >= 0) w->walls[i].portal = renum[w->walls[i].portal];
    for (int32_t s = 0; s < w->numsectors; ++s) {
        if (w->sectors[s].floor.portal >= 0) w->sectors[s].floor.portal = renum[w->sectors[s].floor.portal];
        if (w->sectors[s].ceiling.portal >= 0) w->sectors[s].ceiling.portal = renum[w->sectors[s].ceiling.portal];
    }
    free(renum);
}

static int64_t wall_len2(const bn_world *w, int32_t i)
{
    const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
    const int64_t dx = (int64_t)b->x - a->x, dy = (int64_t)b->y - a->y;
    return dx * dx + dy * dy;
}

int bn_edit_link_walls(bn_edit *ed, int32_t a, int32_t b, uint16_t flags)
{
    bn_world *w = ed->w;
    if (a < 0 || a >= w->numwalls || b < 0 || b >= w->numwalls) return fail(ed, "no such wall");
    if (a == b) return fail(ed, "pick two different walls");
    if (w->walls[a].nextwall >= 0 || w->walls[b].nextwall >= 0) return fail(ed, "a portal wall must be solid (it is an opening now)");
    if (w->walls[a].portal >= 0 || w->walls[b].portal >= 0) return fail(ed, "the wall already has a portal (SHIFT+K removes it)");
    const int64_t la = wall_len2(w, a), lb = wall_len2(w, b);
    if (la != lb) return fail(ed, "the walls differ in length (%d and %d)", (int)bn_isqrt64((uint64_t)la), (int)bn_isqrt64((uint64_t)lb));
    if (op_begin(ed)) return -1;
    if (bn_mb_link_wall_portal(w, a, b, flags)) {
        fail(ed, "the walls cannot be matched by a turn by 90 degrees (or too many portals)");
        return op_abort(ed);
    }
    return op_finish(ed, NULL);
}

int bn_edit_link_planes(bn_edit *ed, int32_t upper, int32_t lower, uint16_t flags)
{
    bn_world *w = ed->w;
    if (upper < 0 || upper >= w->numsectors || lower < 0 || lower >= w->numsectors) return fail(ed, "no such sector");
    if (upper == lower) return fail(ed, "pick the floor of one sector and the ceiling of another");
    if (w->sectors[upper].floor.portal >= 0 || w->sectors[lower].ceiling.portal >= 0)
        return fail(ed, "the floor or ceiling already has a portal (SHIFT+K removes it)");
    if (((w->sectors[upper].floor.stat | w->sectors[lower].ceiling.stat) & BN_PLANE_SLOPED))
        return fail(ed, "a floor or ceiling portal must be flat (no slope)");
    if (op_begin(ed)) return -1;
    if (bn_mb_link_plane_portal(w, upper, lower, flags)) {
        fail(ed, "the outlines do not match (the same corners after a turn and a shift are needed)");
        return op_abort(ed);
    }
    return op_finish(ed, NULL);
}

int bn_edit_unlink_wall(bn_edit *ed, int32_t wall)
{
    bn_world *w = ed->w;
    if (wall < 0 || wall >= w->numwalls) return fail(ed, "no such wall");
    const int32_t p = w->walls[wall].portal;
    if (p < 0 || p >= w->numportals) return fail(ed, "no portal on this wall");
    if (op_begin(ed)) return -1;
    const int32_t q = w->portals[p].dst_wall;
    if (q >= 0 && q < w->numwalls && w->walls[q].portal >= 0 && w->walls[q].portal < w->numportals &&
        w->portals[w->walls[q].portal].dst_wall == wall) w->walls[q].portal = -1;
    w->walls[wall].portal = -1;
    compact_portals(w);
    return op_finish(ed, NULL);
}

int bn_edit_unlink_plane(bn_edit *ed, int32_t sector, int floor)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    bn_plane *pl = floor ? &w->sectors[sector].floor : &w->sectors[sector].ceiling;
    const int32_t p = pl->portal;
    if (p < 0 || p >= w->numportals) return fail(ed, floor ? "no portal in this floor" : "no portal in this ceiling");
    if (op_begin(ed)) return -1;
    const int32_t t = w->portals[p].dst_sector;
    if (t >= 0 && t < w->numsectors) {
        bn_plane *op = floor ? &w->sectors[t].ceiling : &w->sectors[t].floor;
        if (op->portal >= 0 && op->portal < w->numportals && w->portals[op->portal].dst_sector == sector) op->portal = -1;
    }
    pl->portal = -1;
    compact_portals(w);
    return op_finish(ed, NULL);
}

int bn_edit_extend_sector(bn_edit *ed, int32_t sector, int up, int32_t *out_sector)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    const bn_sector *src = &w->sectors[sector];
    const bn_plane *pl = up ? &src->ceiling : &src->floor;
    if (pl->portal >= 0) return fail(ed, up ? "the ceiling is already a portal" : "the floor is already a portal");
    if (pl->stat & BN_PLANE_SLOPED) return fail(ed, "only a flat floor or ceiling opens to another floor");
    const int64_t h = (int64_t)src->floor.z - src->ceiling.z;
    if (h <= 0) return fail(ed, "the sector has no height");
    const int64_t nf = up ? src->ceiling.z : (int64_t)src->floor.z + h, nc = up ? (int64_t)src->ceiling.z - h : src->floor.z;
    if (nc <= -(int64_t)BN_COORD_HARD_LIMIT * 16 || nf >= (int64_t)BN_COORD_HARD_LIMIT * 16) return fail(ed, "outside the map limits");
    bn_edit_group_begin(ed);
    int rc = op_begin(ed);
    model m = { NULL, 0, 0 };                                /* MSVC C4701: загрузка — только при !rc */
    if (!rc && model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); op_abort(ed); rc = -1; }
    if (!rc) {
        const msec *hs = &m.secs[sector];
        int32_t outer = 0;
        for (int32_t k = 1; k < hs->nloops; ++k)
            if (abs64(loop_area2(&hs->loops[k])) > abs64(loop_area2(&hs->loops[outer]))) outer = k;
        const mloop sl = hs->loops[outer];
        msec *ns = model_add(&m);
        mloop *l = ns ? sec_add_loop(ns) : NULL;
        int ok = l != NULL;
        if (ok) {
            ns->s = m.secs[sector].s;
            fresh_sector_props(&ns->s);
            ns->s.floor.z = (bn_coord)nf;
            ns->s.ceiling.z = (bn_coord)nc;
        }
        for (int32_t i = 0; ok && i < sl.n; ++i) {
            mwall mw;
            wall_defaults(&mw, &sl.v[i].w, sl.v[i].w.x, sl.v[i].w.y);
            ok = loop_insert(l, l->n, &mw) == 0;
        }
        if (!ok) { model_free(&m); fail(ed, "out of memory"); op_abort(ed); rc = -1; }
        else rc = rebuild(ed, &m);
    }
    const int added = rc == 0;
    const int32_t ns_index = w->numsectors - 1;
    if (!rc) rc = up ? bn_edit_link_planes(ed, ns_index, sector, 0) : bn_edit_link_planes(ed, sector, ns_index, 0);
    bn_edit_group_end(ed);
    if (rc) {
        char err[256];
        snprintf(err, sizeof err, "%s", ed->err);
        if (added) {                                     /* связать не вышло — и нового сектора нет */
            bn_edit_undo(ed);
            clear_stack(ed->redo, &ed->nredo);
        }
        fail(ed, "%s", err);
        return -1;
    }
    if (out_sector) *out_sector = ns_index;
    return 0;
}

static int32_t find_old(model *m, int32_t old, int32_t *ps, int32_t *pl)
{
    for (int32_t s = 0; s < m->n; ++s)
        for (int32_t k = 0; k < m->secs[s].nloops; ++k)
            for (int32_t i = 0; i < m->secs[s].loops[k].n; ++i)
                if (m->secs[s].loops[k].v[i].old == old) { *ps = s; *pl = k; return i; }
    return -1;
}

int bn_edit_insert_point(bn_edit *ed, int32_t wall, bn_coord x, bn_coord y)
{
    bn_world *w = ed->w;
    if (wall < 0 || wall >= w->numwalls) return fail(ed, "no such wall");
    const bn_wall *a = &w->walls[wall], *b = &w->walls[a->point2];
    if ((a->x == x && a->y == y) || (b->x == x && b->y == y)) return fail(ed, "the point is already a corner");
    const int32_t partner = a->nextwall;
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    const int32_t walls[2] = { wall, partner };
    for (int32_t k = 0; k < 2; ++k) {
        if (walls[k] < 0) continue;
        int32_t s, l;
        const int32_t i = find_old(&m, walls[k], &s, &l);
        if (i < 0) continue;
        mloop *lp = &m.secs[s].loops[l];
        mwall mw;
        wall_defaults(&mw, &lp->v[i].w, x, y);
        mw.w.lotag = lp->v[i].w.lotag;
        mw.w.hitag = lp->v[i].w.hitag;
        lp->v[i].fresh = 1;
        if (loop_insert(lp, i + 1, &mw)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
        fix_repeats(lp);
        const bn_wall *p0 = &lp->v[i].w, *p1 = &lp->v[(i + 1) % lp->n].w;
        lp->v[i].w.xrepeat = (uint8_t)bn_clamp32((bn_length2d(p1->x - p0->x, p1->y - p0->y) + 32) / 64, 1, 255);
    }
    return rebuild(ed, &m);
}

int bn_edit_delete_point(bn_edit *ed, bn_coord x, bn_coord y)
{
    bn_world *w = ed->w;
    int32_t tmp;
    if (bn_edit_walls_at(w, x, y, &tmp, 1) == 0) return fail(ed, "no corner at this point");
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    for (int32_t s = 0; s < m.n; ++s)
        for (int32_t k = 0; k < m.secs[s].nloops; ++k) {
            mloop *l = &m.secs[s].loops[k];
            const int32_t i = loop_find(l, x, y);
            if (i < 0) continue;
            if (l->n <= 3) { model_free(&m); fail(ed, "an outline needs at least 3 corners"); return op_abort(ed); }
            l->v[(i + l->n - 1) % l->n].fresh = 1;
            loop_remove(l, i);
        }
    return rebuild(ed, &m);
}

/* ---- спрайты ---- */

int bn_edit_add_sprite(bn_edit *ed, bn_coord x, bn_coord y, int32_t picnum, int32_t *out_sprite)
{
    bn_world *w = ed->w;
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const int32_t s = bn_updatesector(w, x, y, -1);
    if (s < 0) return fail(ed, "a sprite must be inside a sector");
    if (picnum < 0 || picnum > 32767) return fail(ed, "tile number out of range");
    if (op_begin(ed)) return -1;
    const int32_t i = bn_sprite_insert(w, s, 0);
    if (i < 0) { fail(ed, "too many sprites"); return op_abort(ed); }
    bn_sprite *sp = &w->sprites[i];
    bn_coord cz, fz;
    bn_getzsofslope(w, s, x, y, &cz, &fz);
    sp->x = x;
    sp->y = y;
    sp->z = fz;
    sp->picnum = picnum;
    sp->clipdist = 32;
    if (out_sprite) *out_sprite = i;
    return op_finish(ed, NULL);
}

int bn_edit_delete_sprite(bn_edit *ed, int32_t sprite)
{
    if (!bn_sprite_is_used(ed->w, sprite)) return fail(ed, "no such sprite");
    if (op_begin(ed)) return -1;
    bn_sprite_delete(ed->w, sprite);
    return op_finish(ed, NULL);
}

int bn_edit_move_sprite(bn_edit *ed, int32_t sprite, bn_coord x, bn_coord y, bn_coord z)
{
    if (!bn_sprite_is_used(ed->w, sprite)) return fail(ed, "no such sprite");
    if (op_begin(ed)) return -1;
    if (bn_sprite_set_pos(ed->w, sprite, x, y, z)) { fail(ed, "a sprite must be inside a sector"); return op_abort(ed); }
    return op_finish(ed, NULL);
}

/* ---- поля ---- */

static const char *const k_sfield[BN_EF_S_COUNT] = {
    "ceiling z", "floor z", "ceiling tile", "floor tile", "ceiling shade", "floor shade", "ceiling pal", "floor pal",
    "ceiling stat", "floor stat", "ceiling slope", "floor slope", "ceiling xpan", "ceiling ypan", "floor xpan",
    "floor ypan", "visibility", "lotag", "hitag", "extra"
};
static const char *const k_wfield[BN_EF_W_COUNT] = {
    "tile", "mask tile", "shade", "pal", "xrepeat", "yrepeat", "xpan", "ypan", "cstat", "lotag", "hitag", "extra"
};
static const char *const k_pfield[BN_EF_P_COUNT] = {
    "x", "y", "z", "tile", "cstat", "shade", "pal", "xrepeat", "yrepeat", "clipdist", "xoffset", "yoffset", "angle",
    "status", "lotag", "hitag", "extra", "xvel", "yvel", "zvel"
};
static const char *const k_tfield[BN_EF_T_COUNT] = { "start x", "start y", "start z", "start angle" };

int32_t bn_edit_field_count(int kind)
{
    switch (kind) {
    case BN_EK_SECTOR: return BN_EF_S_COUNT;
    case BN_EK_WALL:   return BN_EF_W_COUNT;
    case BN_EK_SPRITE: return BN_EF_P_COUNT;
    case BN_EK_START:  return BN_EF_T_COUNT;
    default:           return 0;
    }
}

const char *bn_edit_field_name(int kind, int field)
{
    if (field < 0 || field >= bn_edit_field_count(kind)) return "?";
    switch (kind) {
    case BN_EK_SECTOR: return k_sfield[field];
    case BN_EK_WALL:   return k_wfield[field];
    case BN_EK_SPRITE: return k_pfield[field];
    default:           return k_tfield[field];
    }
}

static int32_t build_ang(bn_angle a) { return (int32_t)((a + (1u << 20)) >> 21) & 2047; }

/* Указатель на поле и его диапазон. */
typedef struct { void *p; int size; int sign; int32_t lo, hi; } fref;

static int field_ref(bn_world *w, int kind, int32_t index, int field, fref *f)
{
    memset(f, 0, sizeof *f);
#define F(ptr, lo_, hi_) do { f->p = &(ptr); f->size = (int)sizeof(ptr); f->sign = (lo_) < 0; f->lo = (lo_); f->hi = (hi_); return 0; } while (0)
    if (kind == BN_EK_SECTOR) {
        if (index < 0 || index >= w->numsectors) return -1;
        bn_sector *s = &w->sectors[index];
        switch (field) {
        case BN_EF_S_CEILZ:      F(s->ceiling.z, -BN_COORD_HARD_LIMIT * 16 + 1, BN_COORD_HARD_LIMIT * 16 - 1);
        case BN_EF_S_FLOORZ:     F(s->floor.z, -BN_COORD_HARD_LIMIT * 16 + 1, BN_COORD_HARD_LIMIT * 16 - 1);
        case BN_EF_S_CEILPIC:    F(s->ceiling.picnum, 0, 32767);
        case BN_EF_S_FLOORPIC:   F(s->floor.picnum, 0, 32767);
        case BN_EF_S_CEILSHADE:  F(s->ceiling.shade, -128, 127);
        case BN_EF_S_FLOORSHADE: F(s->floor.shade, -128, 127);
        case BN_EF_S_CEILPAL:    F(s->ceiling.pal, 0, 255);
        case BN_EF_S_FLOORPAL:   F(s->floor.pal, 0, 255);
        case BN_EF_S_CEILSTAT:   F(s->ceiling.stat, 0, 65535);
        case BN_EF_S_FLOORSTAT:  F(s->floor.stat, 0, 65535);
        case BN_EF_S_CEILHEI:    F(s->ceiling.heinum, -32768, 32767);
        case BN_EF_S_FLOORHEI:   F(s->floor.heinum, -32768, 32767);
        case BN_EF_S_CEILXPAN:   F(s->ceiling.xpan, 0, 65535);
        case BN_EF_S_CEILYPAN:   F(s->ceiling.ypan, 0, 65535);
        case BN_EF_S_FLOORXPAN:  F(s->floor.xpan, 0, 65535);
        case BN_EF_S_FLOORYPAN:  F(s->floor.ypan, 0, 65535);
        case BN_EF_S_VISIBILITY: F(s->visibility, 0, 255);
        case BN_EF_S_LOTAG:      F(s->lotag, -32768, 32767);
        case BN_EF_S_HITAG:      F(s->hitag, -32768, 32767);
        case BN_EF_S_EXTRA:      F(s->extra, INT32_MIN, INT32_MAX);
        default: return -1;
        }
    }
    if (kind == BN_EK_WALL) {
        if (index < 0 || index >= w->numwalls) return -1;
        bn_wall *wl = &w->walls[index];
        switch (field) {
        case BN_EF_W_PICNUM:  F(wl->picnum, 0, 32767);
        case BN_EF_W_OVERPIC: F(wl->overpicnum, 0, 32767);
        case BN_EF_W_SHADE:   F(wl->shade, -128, 127);
        case BN_EF_W_PAL:     F(wl->pal, 0, 255);
        case BN_EF_W_XREPEAT: F(wl->xrepeat, 1, 255);
        case BN_EF_W_YREPEAT: F(wl->yrepeat, 1, 255);
        case BN_EF_W_XPAN:    F(wl->xpan, 0, 65535);
        case BN_EF_W_YPAN:    F(wl->ypan, 0, 65535);
        case BN_EF_W_CSTAT:   F(wl->cstat, 0, 65535);
        case BN_EF_W_LOTAG:   F(wl->lotag, -32768, 32767);
        case BN_EF_W_HITAG:   F(wl->hitag, -32768, 32767);
        case BN_EF_W_EXTRA:   F(wl->extra, INT32_MIN, INT32_MAX);
        default: return -1;
        }
    }
    if (kind == BN_EK_SPRITE) {
        if (!bn_sprite_is_used(w, index)) return -1;
        bn_sprite *sp = &w->sprites[index];
        switch (field) {
        case BN_EF_P_X:        F(sp->x, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        case BN_EF_P_Y:        F(sp->y, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        case BN_EF_P_Z:        F(sp->z, -BN_COORD_HARD_LIMIT * 16 + 1, BN_COORD_HARD_LIMIT * 16 - 1);
        case BN_EF_P_PICNUM:   F(sp->picnum, 0, 32767);
        case BN_EF_P_CSTAT:    F(sp->cstat, 0, 65535);
        case BN_EF_P_SHADE:    F(sp->shade, -128, 127);
        case BN_EF_P_PAL:      F(sp->pal, 0, 255);
        case BN_EF_P_XREPEAT:  F(sp->xrepeat, 0, 255);
        case BN_EF_P_YREPEAT:  F(sp->yrepeat, 0, 255);
        case BN_EF_P_CLIPDIST: F(sp->clipdist, 0, 255);
        case BN_EF_P_XOFFSET:  F(sp->xoffset, -128, 127);
        case BN_EF_P_YOFFSET:  F(sp->yoffset, -128, 127);
        case BN_EF_P_LOTAG:    F(sp->lotag, -32768, 32767);
        case BN_EF_P_HITAG:    F(sp->hitag, -32768, 32767);
        case BN_EF_P_EXTRA:    F(sp->extra, INT32_MIN, INT32_MAX);
        case BN_EF_P_XVEL:     F(sp->xvel, INT32_MIN, INT32_MAX);
        case BN_EF_P_YVEL:     F(sp->yvel, INT32_MIN, INT32_MAX);
        case BN_EF_P_ZVEL:     F(sp->zvel, INT32_MIN, INT32_MAX);
        default: return -1;
        }
    }
    if (kind == BN_EK_START) {
        switch (field) {
        case BN_EF_T_X: F(w->start.x, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        case BN_EF_T_Y: F(w->start.y, -BN_COORD_HARD_LIMIT + 1, BN_COORD_HARD_LIMIT - 1);
        case BN_EF_T_Z: F(w->start.z, -BN_COORD_HARD_LIMIT * 16 + 1, BN_COORD_HARD_LIMIT * 16 - 1);
        default: return -1;
        }
    }
#undef F
    return -1;
}

static int32_t fref_get(const fref *f)
{
    switch (f->size) {
    case 1: return f->sign ? *(const int8_t *)f->p : *(const uint8_t *)f->p;
    case 2: return f->sign ? *(const int16_t *)f->p : *(const uint16_t *)f->p;
    default: return *(const int32_t *)f->p;
    }
}

static void fref_set(const fref *f, int32_t v)
{
    switch (f->size) {
    case 1: if (f->sign) *(int8_t *)f->p = (int8_t)v; else *(uint8_t *)f->p = (uint8_t)v; break;
    case 2: if (f->sign) *(int16_t *)f->p = (int16_t)v; else *(uint16_t *)f->p = (uint16_t)v; break;
    default: *(int32_t *)f->p = v; break;
    }
}

int bn_edit_get(const bn_world *w, int kind, int32_t index, int field, int32_t *value)
{
    if (kind == BN_EK_SPRITE && field == BN_EF_P_ANG) {
        if (!bn_sprite_is_used(w, index)) return -1;
        *value = build_ang(w->sprites[index].ang);
        return 0;
    }
    if (kind == BN_EK_SPRITE && field == BN_EF_P_STATNUM) {
        if (!bn_sprite_is_used(w, index)) return -1;
        *value = w->sprites[index].statnum;
        return 0;
    }
    if (kind == BN_EK_START && field == BN_EF_T_ANG) { *value = build_ang(w->start.ang); return 0; }
    fref f;
    if (field_ref((bn_world *)(uintptr_t)w, kind, index, field, &f)) return -1;
    *value = fref_get(&f);
    return 0;
}

int bn_edit_set(bn_edit *ed, int kind, int32_t index, int field, int32_t value)
{
    bn_world *w = ed->w;
    int32_t cur;
    if (bn_edit_get(w, kind, index, field, &cur)) return fail(ed, "no such object or field");
    if (cur == value) return 0;
    if ((kind == BN_EK_SPRITE && field == BN_EF_P_ANG) || (kind == BN_EK_START && field == BN_EF_T_ANG)) {
        if (value < 0 || value > 2047) return fail(ed, "angle must be 0..2047");
        if (op_begin(ed)) return -1;
        if (kind == BN_EK_SPRITE) w->sprites[index].ang = bn_angle_from_build(value);
        else w->start.ang = bn_angle_from_build(value);
        return op_finish(ed, NULL);
    }
    if (kind == BN_EK_SPRITE && field == BN_EF_P_STATNUM) {
        if (value < 0 || value >= BN_MAXSTATUS) return fail(ed, "status must be 0..%d", BN_MAXSTATUS - 1);
        if (op_begin(ed)) return -1;
        bn_sprite_change_stat(w, index, (int16_t)value);
        return op_finish(ed, NULL);
    }
    fref f;
    if (field_ref(w, kind, index, field, &f)) return fail(ed, "no such object or field");
    if (value < f.lo || value > f.hi) return fail(ed, "%s must be %d..%d", bn_edit_field_name(kind, field), (int)f.lo, (int)f.hi);
    if (op_begin(ed)) return -1;
    if (kind == BN_EK_SPRITE && (field == BN_EF_P_X || field == BN_EF_P_Y)) {
        const bn_sprite *sp = &w->sprites[index];
        const bn_coord nx = field == BN_EF_P_X ? value : sp->x, ny = field == BN_EF_P_Y ? value : sp->y;
        if (bn_sprite_set_pos(w, index, nx, ny, sp->z)) { fail(ed, "a sprite must be inside a sector"); return op_abort(ed); }
        return op_finish(ed, NULL);
    }
    fref_set(&f, value);
    if (kind == BN_EK_START && field != BN_EF_T_Z) {
        const int32_t s = bn_updatesector(w, w->start.x, w->start.y, w->start.sector);
        if (s < 0) { fail(ed, "the start must be inside a sector"); return op_abort(ed); }
        w->start.sector = s;
    }
    return op_finish(ed, NULL);
}

int bn_edit_set_start(bn_edit *ed, bn_coord x, bn_coord y, bn_coord z, int32_t ang)
{
    bn_world *w = ed->w;
    if (ang < 0 || ang > 2047) return fail(ed, "angle must be 0..2047");
    if (z <= -BN_COORD_HARD_LIMIT * 16 || z >= BN_COORD_HARD_LIMIT * 16) return fail(ed, "start z out of range");
    if (op_begin(ed)) return -1;
    const int32_t s = bn_updatesector(w, x, y, w->start.sector);
    if (s < 0) { fail(ed, "the start must be inside a sector"); return op_abort(ed); }
    w->start.x = x;
    w->start.y = y;
    w->start.z = z;
    w->start.ang = bn_angle_from_build(ang);
    w->start.sector = s;
    return op_finish(ed, NULL);
}

/* ---- M13 (ADR-0021): наклоны, ступени, межэтажные пандусы ---- */

/* Плоскость «в абсолютной форме»: высота z0 в точке (x0, y0) и уклон h относительно направления (dx, dy) длины
 * len — та же формула, что у bn_plane_z_at. Не зависит от того, какая стена потом станет первой. */
typedef struct { int64_t z0, h, x0, y0, dx, dy, len; } pform;

static void pform_of(const bn_world *w, int32_t s, const bn_plane *pl, pform *f)
{
    memset(f, 0, sizeof *f);
    f->z0 = pl->z;
    f->dx = 1;
    f->len = 1;
    const bn_sector *sec = &w->sectors[s];
    if (!(pl->stat & BN_PLANE_SLOPED) || pl->heinum == 0 || sec->wallnum < 2) return;
    const bn_wall *a = &w->walls[sec->wallptr], *b = &w->walls[a->point2];
    const int64_t dx = (int64_t)b->x - a->x, dy = (int64_t)b->y - a->y;
    const int64_t len = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
    if (len == 0) return;
    f->h = pl->heinum;
    f->x0 = a->x; f->y0 = a->y;
    f->dx = dx; f->dy = dy;
    f->len = len;
}

static int64_t pform_z(const pform *f, int64_t x, int64_t y)
{
    if (!f->h) return f->z0;
    const int64_t cross = f->dx * (y - f->y0) - f->dy * (x - f->x0);
    return f->z0 + (f->h * cross) / (f->len * 256);
}

/* a·b/c с округлением к ближайшему (c > 0). */
static int64_t muldiv_round(int64_t a, int64_t b, int64_t c)
{
    const int64_t q2 = bn_muldiv64(a, b * 2, c);
    return q2 >= 0 ? (q2 + 1) / 2 : -((-q2 + 1) / 2);
}

static void set_heinum(bn_plane *pl, int64_t h)
{
    pl->heinum = (int16_t)(h < -32767 ? -32767 : (h > 32767 ? 32767 : h));
    pl->stat = (uint16_t)(pl->heinum ? (pl->stat | BN_PLANE_SLOPED) : (pl->stat & ~BN_PLANE_SLOPED));
}

/* Записать поверхность f в плоскость pl с первой стеной (ax, ay) → (bx, by): высота у начала стены и проекция
 * уклона на нормаль к ней (точно, если стена параллельна прежней оси). Ровная плоскость остаётся ровной. */
static void plane_fit(const pform *f, int64_t ax, int64_t ay, int64_t bx, int64_t by, bn_plane *pl)
{
    pl->z = (bn_coord)pform_z(f, ax, ay);
    if (!f->h) return;
    const int64_t dx = bx - ax, dy = by - ay;
    const int64_t len = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
    if (len == 0) return;
    set_heinum(pl, muldiv_round(f->h, f->dx * dx + f->dy * dy, f->len * len));
}

/* Как сектор o подходит соседом сектору s за стеной a → b: перекрытие промежутков потолок–пол (сумма по концам
 * и середине стены) и расстояние между полами там же. */
typedef struct { int64_t ov, df; } wfit;

static wfit wall_fit(const bn_world *w, int32_t s, int32_t o, const bn_wall *a, const bn_wall *b)
{
    wfit r = { 0, 0 };
    const int64_t px[3] = { a->x, ((int64_t)a->x + b->x) / 2, b->x };
    const int64_t py[3] = { a->y, ((int64_t)a->y + b->y) / 2, b->y };
    for (int k = 0; k < 3; ++k) {
        bn_coord cs, fs, co, fo;
        bn_getzsofslope(w, s, (bn_coord)px[k], (bn_coord)py[k], &cs, &fs);
        bn_getzsofslope(w, o, (bn_coord)px[k], (bn_coord)py[k], &co, &fo);
        const int64_t ov = (int64_t)(fs < fo ? fs : fo) - (cs > co ? cs : co);
        if (ov > 0) r.ov += ov;
        r.df += fs > fo ? (int64_t)fs - fo : (int64_t)fo - fs;
    }
    return r;
}

/* x лучше y: с перекрытием; ближе пол; при равных — больше перекрытие. */
static int wfit_better(wfit x, wfit y)
{
    if (x.ov <= 0) return 0;
    if (y.ov <= 0) return 1;
    if (x.df != y.df) return x.df < y.df;
    return x.ov > y.ov;
}

static int same_edge_rev(const bn_world *w, int32_t i, int32_t j)
{
    const bn_wall *a = &w->walls[i], *a2 = &w->walls[a->point2], *b = &w->walls[j], *b2 = &w->walls[b->point2];
    return b->x == a2->x && b->y == a2->y && b2->x == a->x && b2->y == a->y;
}

/* Проёмы (nextwall) стен сектора s — по высоте (ADR-0021): из совпадающих встречных стен без стенового портала —
 * сосед, который подходит лучше всего (wfit_better). Связь меняется, только если новый сосед строго лучше
 * нынешнего; занятую встречную стену перехватывает, только если для неё мы лучше её партнёра. Подходящего нет —
 * как было (закрытая дверь с нулевой высотой остаётся связанной). */
static void relink_best(bn_world *w, int32_t s)
{
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const bn_sector *sec = &w->sectors[s];
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
        bn_wall *a = &w->walls[i];
        if (a->portal >= 0) continue;
        const bn_wall *a2 = &w->walls[a->point2];
        const int32_t cur = a->nextwall;
        int32_t best = cur;
        wfit bf = { 0, 0 };
        if (cur >= 0) bf = wall_fit(w, s, w->wall_sect[cur], a, a2);
        for (int32_t j = 0; j < w->numwalls; ++j) {
            const int32_t o = w->wall_sect[j];
            if (o == s || j == cur || w->walls[j].portal >= 0 || !same_edge_rev(w, i, j)) continue;
            const wfit f = wall_fit(w, s, o, a, a2);
            if (best < 0 ? f.ov <= 0 : !wfit_better(f, bf)) continue;
            const int32_t k = w->walls[j].nextwall;
            if (k >= 0) {
                const bn_wall *kw = &w->walls[k];
                if (!wfit_better(f, wall_fit(w, w->wall_sect[k], o, kw, &w->walls[kw->point2]))) continue;
            }
            best = j;
            bf = f;
        }
        if (best < 0 || best == cur) continue;
        if (cur >= 0) w->walls[cur].nextwall = w->walls[cur].nextsector = -1;
        const int32_t k = w->walls[best].nextwall;
        if (k >= 0) w->walls[k].nextwall = w->walls[k].nextsector = -1;
        a->nextwall = best;
        a->nextsector = w->wall_sect[best];
        w->walls[best].nextwall = i;
        w->walls[best].nextsector = s;
    }
}

/* Собрать мир из модели, затем выбрать проёмы стен секторов secs по высоте. */
static int rebuild_relink(bn_edit *ed, model *m, const int32_t *secs, int32_t n)
{
    uint8_t *fresh = NULL;
    const int rc = model_emit(m, ed->w, &fresh);
    model_free(m);
    if (rc) { fail(ed, "out of memory or limits"); return op_abort(ed); }
    for (int32_t k = 0; k < n; ++k) if (secs[k] >= 0 && secs[k] < ed->w->numsectors) relink_best(ed->w, secs[k]);
    ed->w->derived_ok = 0;
    bn_world_rebuild_derived(ed->w);
    return op_finish(ed, fresh);
}

/* Сосед сектора s за его стеной i: сектор за совпадающей встречной стеной (связанной или нет, без стенового
 * портала), перекрывающийся с s по высоте. low — с самым нижним полом в середине стены (наибольшее z), иначе —
 * с самым верхним. −1 — никого. */
static int32_t end_neighbor(const bn_world *w, const bn_coord *zr, int32_t s, int32_t i, int low)
{
    const bn_wall *a = &w->walls[i], *a2 = &w->walls[a->point2];
    const bn_coord mx = (bn_coord)(((int64_t)a->x + a2->x) / 2), my = (bn_coord)(((int64_t)a->y + a2->y) / 2);
    int32_t best = -1;
    bn_coord bz = 0;
    for (int32_t j = 0; j < w->numwalls; ++j) {
        const int32_t o = w->wall_sect[j];
        if (o == s || w->walls[j].portal >= 0 || !same_edge_rev(w, i, j)) continue;
        if (a->nextwall != j && !z_overlap(zr, s, o)) continue;
        const bn_coord fz = bn_plane_z_at(w, o, &w->sectors[o].floor, mx, my);
        if (best < 0 || (low ? fz > bz : fz < bz)) { best = o; bz = fz; }
    }
    return best;
}

/* Внешний контур сектора — от первой стены по point2 (ADR-0006: он первый). */
static int32_t outer_walls(const bn_world *w, int32_t s, int32_t *out, int32_t max)
{
    const bn_sector *sec = &w->sectors[s];
    int32_t n = 0, i = sec->wallptr;
    do {
        if (n == max) return -1;
        out[n++] = i;
        i = w->walls[i].point2;
    } while (i != sec->wallptr && n <= sec->wallnum);
    return n;
}

static bn_coord wall_mid_x(const bn_world *w, int32_t i) { return (bn_coord)(((int64_t)w->walls[i].x + w->walls[w->walls[i].point2].x) / 2); }
static bn_coord wall_mid_y(const bn_world *w, int32_t i) { return (bn_coord)(((int64_t)w->walls[i].y + w->walls[w->walls[i].point2].y) / 2); }

int bn_edit_set_hinge(bn_edit *ed, int32_t wall)
{
    bn_world *w = ed->w;
    if (wall < 0 || wall >= w->numwalls) return fail(ed, "no such wall");
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const int32_t s = w->wall_sect[wall];
    if (s < 0) return fail(ed, "no such wall");
    if (w->sectors[s].wallptr == wall) return 0;
    pform fc, ff;
    pform_of(w, s, &w->sectors[s].ceiling, &fc);
    pform_of(w, s, &w->sectors[s].floor, &ff);
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    int32_t ms = -1, ml = -1;
    const int32_t i = find_old(&m, wall, &ms, &ml);
    msec *sec = ms >= 0 ? &m.secs[ms] : NULL;
    int32_t outer = 0;
    for (int32_t k = 1; sec && k < sec->nloops; ++k)
        if (abs64(loop_area2(&sec->loops[k])) > abs64(loop_area2(&sec->loops[outer]))) outer = k;
    if (i < 0 || ml != outer) { model_free(&m); fail(ed, "the slope axis must be a wall of the outer outline"); return op_abort(ed); }
    mloop *l = &sec->loops[ml];
    mwall *tmp = (mwall *)malloc((size_t)l->n * sizeof *tmp);
    if (!tmp) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    for (int32_t k = 0; k < l->n; ++k) tmp[k] = l->v[(i + k) % l->n];
    memcpy(l->v, tmp, (size_t)l->n * sizeof *tmp);
    free(tmp);
    if (ml != 0) { mloop t = sec->loops[0]; sec->loops[0] = sec->loops[ml]; sec->loops[ml] = t; l = &sec->loops[0]; }
    const bn_wall *p0 = &l->v[0].w, *p1 = &l->v[1 % l->n].w;
    plane_fit(&fc, p0->x, p0->y, p1->x, p1->y, &sec->s.ceiling);
    plane_fit(&ff, p0->x, p0->y, p1->x, p1->y, &sec->s.floor);
    return rebuild(ed, &m);
}

int bn_edit_set_slope(bn_edit *ed, int32_t sector, int floor, int32_t heinum)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (heinum < -32767 || heinum > 32767) return fail(ed, "the slope must be -32767..32767");
    const bn_plane *pl = floor ? &w->sectors[sector].floor : &w->sectors[sector].ceiling;
    const int32_t cur = (pl->stat & BN_PLANE_SLOPED) ? pl->heinum : 0;
    if (cur == heinum) return 0;
    if (heinum != 0 && pl->portal >= 0) return fail(ed, "a floor or ceiling with a portal stays flat (SHIFT+K removes the portal)");
    if (op_begin(ed)) return -1;
    bn_plane *wp = floor ? &w->sectors[sector].floor : &w->sectors[sector].ceiling;
    set_heinum(wp, heinum);
    relink_best(w, sector);
    return op_finish(ed, NULL);
}

int bn_edit_ramp(bn_edit *ed, int32_t sector, int floor)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const bn_sector *sec = &w->sectors[sector];
    const bn_plane *pl = floor ? &sec->floor : &sec->ceiling;
    if (pl->portal >= 0) return fail(ed, "a floor or ceiling with a portal stays flat (SHIFT+K removes the portal)");
    const bn_wall *a = &w->walls[sec->wallptr], *a2 = &w->walls[a->point2];
    const int64_t dx = (int64_t)a2->x - a->x, dy = (int64_t)a2->y - a->y;
    const int64_t len = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
    int32_t ow[MAX_LOOP];
    const int32_t n = outer_walls(w, sector, ow, MAX_LOOP);
    int32_t far = -1;
    int64_t fc = 0;
    for (int32_t k = 0; k < n; ++k) {
        const int64_t cross = dx * ((int64_t)wall_mid_y(w, ow[k]) - a->y) - dy * ((int64_t)wall_mid_x(w, ow[k]) - a->x);
        if (cross > fc) { fc = cross; far = ow[k]; }
    }
    if (len == 0 || far < 0) return fail(ed, "the sector has no depth from its slope axis");
    bn_coord *zr = zranges(w);
    if (!zr) return fail(ed, "out of memory");
    const int32_t lo = end_neighbor(w, zr, sector, sec->wallptr, 1), hi = end_neighbor(w, zr, sector, far, 0);
    free(zr);
    if (hi < 0) return fail(ed, "nothing behind the far wall: a ramp needs a neighbor at its far end");
    const bn_coord hx = wall_mid_x(w, sec->wallptr), hy = wall_mid_y(w, sec->wallptr);
    const bn_coord fx = wall_mid_x(w, far), fy = wall_mid_y(w, far);
    const int64_t zh = lo >= 0 ? bn_plane_z_at(w, lo, floor ? &w->sectors[lo].floor : &w->sectors[lo].ceiling, hx, hy)
                               : bn_plane_z_at(w, sector, pl, hx, hy);
    const int64_t zf = bn_plane_z_at(w, hi, floor ? &w->sectors[hi].floor : &w->sectors[hi].ceiling, fx, fy);
    const int64_t h = muldiv_round(zf - zh, len * 256, fc);
    if (h < -32767 || h > 32767) return fail(ed, "too steep: the far end is too close for this height");
    if (op_begin(ed)) return -1;
    bn_plane *wp = floor ? &w->sectors[sector].floor : &w->sectors[sector].ceiling;
    wp->z = (bn_coord)zh;
    set_heinum(wp, h);
    relink_best(w, sector);
    return op_finish(ed, NULL);
}

/* Точка k из n на отрезке a → b. */
static bn_point lerp_pt(bn_point a, bn_point b, int32_t k, int32_t n)
{
    bn_point p;
    p.x = (bn_coord)(a.x + ((int64_t)b.x - a.x) * k / n);
    p.y = (bn_coord)(a.y + ((int64_t)b.y - a.y) * k / n);
    return p;
}

static void wall_xrepeat(mloop *l, int32_t i)
{
    const bn_wall *p0 = &l->v[i].w, *p1 = &l->v[(i + 1) % l->n].w;
    l->v[i].w.xrepeat = (uint8_t)bn_clamp32((bn_length2d(p1->x - p0->x, p1->y - p0->y) + 32) / 64, 1, 255);
}

/* Разрезать стену old (во всех секторах модели, где она есть) точками pts[0..n) по порядку от её начала. */
static int split_old_wall(model *m, int32_t old, const bn_point *pts, int32_t n)
{
    int32_t s, l;
    const int32_t i = find_old(m, old, &s, &l);
    if (i < 0) return 0;
    mloop *lp = &m->secs[s].loops[l];
    const mwall like = lp->v[i];
    lp->v[i].fresh = 1;
    for (int32_t k = 0; k < n; ++k) {
        mwall mw;
        wall_defaults(&mw, &like.w, pts[k].x, pts[k].y);
        mw.w.lotag = like.w.lotag;
        mw.w.hitag = like.w.hitag;
        if (loop_insert(lp, i + 1 + k, &mw)) return -1;
    }
    fix_repeats(lp);
    wall_xrepeat(lp, i);
    return 0;
}

#define MAX_STEPS 64

int bn_edit_stairs(bn_edit *ed, int32_t sector, int32_t riser, int32_t *out_steps)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (riser < 16 || riser > 65536) return fail(ed, "the step height must be 16..65536");
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const bn_sector *sec = &w->sectors[sector];
    int32_t wl[4];
    if (sec->wallnum != 4 || outer_walls(w, sector, wl, 4) != 4)
        return fail(ed, "stairs need a sector of 4 walls: the slope axis and the wall opposite to it are the ends");
    if (sec->floor.portal >= 0 || sec->ceiling.portal >= 0) return fail(ed, "stairs: remove the floor and ceiling portals first");
    for (int32_t k = 0; k < 4; ++k) if (w->walls[wl[k]].portal >= 0) return fail(ed, "stairs: a wall of the sector is a portal");
    bn_coord *zr = zranges(w);
    if (!zr) return fail(ed, "out of memory");
    const int32_t lo = end_neighbor(w, zr, sector, wl[0], 1), hi = end_neighbor(w, zr, sector, wl[2], 0);
    free(zr);
    if (hi < 0) return fail(ed, "nothing behind the far wall: stairs need a neighbor at their far end");
    const bn_coord hx = wall_mid_x(w, wl[0]), hy = wall_mid_y(w, wl[0]);
    const int64_t z0 = lo >= 0 ? bn_plane_z_at(w, lo, &w->sectors[lo].floor, hx, hy) : bn_plane_z_at(w, sector, &sec->floor, hx, hy);
    const int64_t z1 = bn_plane_z_at(w, hi, &w->sectors[hi].floor, wall_mid_x(w, wl[2]), wall_mid_y(w, wl[2]));
    const int64_t dz = z1 - z0, adz = dz < 0 ? -dz : dz;
    if (dz == 0) return fail(ed, "the floors at both ends are level: nothing to climb");
    int64_t n64 = (adz + riser - 1) / riser;
    if (n64 < 2) n64 = 2;
    if (n64 > MAX_STEPS) return fail(ed, "too many steps (%d, at most %d): make the steps higher", (int)n64, MAX_STEPS);
    const int32_t n = (int32_t)n64;
    bn_point v[4], P[MAX_STEPS + 1], Q[MAX_STEPS + 1];
    for (int32_t k = 0; k < 4; ++k) { v[k].x = w->walls[wl[k]].x; v[k].y = w->walls[wl[k]].y; }
    for (int32_t k = 0; k <= n; ++k) { P[k] = lerp_pt(v[1], v[2], k, n); Q[k] = lerp_pt(v[0], v[3], k, n); }
    for (int32_t k = 0; k < n; ++k)
        if ((P[k].x == P[k + 1].x && P[k].y == P[k + 1].y) || (Q[k].x == Q[k + 1].x && Q[k].y == Q[k + 1].y))
            return fail(ed, "the sector is too short for %d steps", (int)n);
    /* встречные стены боков (связанные и совпадающие в других секторах, этажи друг над другом) режутся теми же
     * точками — у каждой ступени свой проём */
    int32_t cut1[16], cut3[16], nc1 = 0, nc3 = 0;
    for (int32_t j = 0; j < w->numwalls; ++j) {
        if (w->wall_sect[j] == sector || w->walls[j].portal >= 0) continue;
        if (same_edge_rev(w, wl[1], j) && nc1 < 16) cut1[nc1++] = j;
        if (same_edge_rev(w, wl[3], j) && nc3 < 16) cut3[nc3++] = j;
    }
    pform fc;
    pform_of(w, sector, &sec->ceiling, &fc);
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    mwall mw[4];
    for (int32_t k = 0; k < 4; ++k) {
        int32_t s, l;
        const int32_t i = find_old(&m, wl[k], &s, &l);
        if (i < 0 || s != sector) { model_free(&m); fail(ed, "internal: wall not found"); return op_abort(ed); }
        mw[k] = m.secs[s].loops[l].v[i];
    }
    bn_point rp[MAX_STEPS];
    int ok = 1;
    for (int32_t k = 0; k + 1 < n; ++k) rp[k] = P[n - 1 - k];               /* бок 1 обратно: P[n−1] … P[1] */
    for (int32_t c = 0; ok && c < nc1; ++c) ok = split_old_wall(&m, cut1[c], rp, n - 1) == 0;
    for (int32_t c = 0; ok && c < nc3; ++c) ok = split_old_wall(&m, cut3[c], &Q[1], n - 1) == 0;   /* Q[1] … Q[n−1] */
    mloop *strips = ok ? (mloop *)calloc((size_t)n, sizeof *strips) : NULL;
    ok = strips != NULL;
    for (int32_t k = 0; ok && k < n; ++k) {
        mloop *L = &strips[k];
        mwall e;
        if (k == 0) e = mw[0]; else wall_defaults(&e, &mw[0].w, Q[k].x, Q[k].y);                     /* Q[k] → P[k] */
        ok = loop_insert(L, L->n, &e) == 0;
        if (k == 0) { e = mw[1]; e.fresh = 1; }                                                      /* P[k] → P[k+1] */
        else { wall_defaults(&e, &mw[1].w, P[k].x, P[k].y); e.w.lotag = mw[1].w.lotag; e.w.hitag = mw[1].w.hitag; }
        ok = ok && loop_insert(L, L->n, &e) == 0;
        if (k == n - 1) e = mw[2]; else wall_defaults(&e, &mw[0].w, P[k + 1].x, P[k + 1].y);          /* P[k+1] → Q[k+1] */
        ok = ok && loop_insert(L, L->n, &e) == 0;
        if (k == n - 1) { e = mw[3]; e.fresh = 1; }                                                  /* Q[k+1] → Q[k] */
        else { wall_defaults(&e, &mw[3].w, Q[k + 1].x, Q[k + 1].y); e.w.lotag = mw[3].w.lotag; e.w.hitag = mw[3].w.hitag; }
        ok = ok && loop_insert(L, L->n, &e) == 0;
        if (ok) { fix_repeats(L); if (k == 0) wall_xrepeat(L, 1); if (k == n - 1) wall_xrepeat(L, 3); }
    }
    int32_t ids[MAX_STEPS];
    if (ok) {
        const bn_sector look = m.secs[sector].s;
        for (int32_t k = 0; ok && k < n; ++k) {
            msec *ms;
            if (k == 0) {
                ms = &m.secs[sector];
                sec_free(ms);
                ids[0] = sector;
            } else {
                ms = model_add(&m);
                if (!ms) { ok = 0; break; }
                ms->origin = sector;
                ids[k] = m.n - 1;
            }
            ms->s = look;
            ms->s.floor.z = (bn_coord)(z0 + dz * (k + 1) / n);
            set_heinum(&ms->s.floor, 0);
            plane_fit(&fc, Q[k].x, Q[k].y, P[k].x, P[k].y, &ms->s.ceiling);
            mloop *l = sec_add_loop(ms);
            if (!l) { ok = 0; break; }
            *l = strips[k];
            memset(&strips[k], 0, sizeof strips[k]);
        }
    }
    if (strips) { for (int32_t k = 0; k < n; ++k) free(strips[k].v); free(strips); }
    if (!ok) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    if (out_steps) *out_steps = n;
    return rebuild_relink(ed, &m, ids, n);
}

int bn_edit_merge_up(bn_edit *ed, int32_t sector)
{
    bn_world *w = ed->w;
    if (sector < 0 || sector >= w->numsectors) return fail(ed, "no such sector");
    if (!w->derived_ok) bn_world_rebuild_derived(w);
    const bn_sector *r = &w->sectors[sector];
    if ((r->ceiling.stat & BN_PLANE_SLOPED) && r->ceiling.heinum) return fail(ed, "the ceiling must be flat");
    int32_t ow[MAX_LOOP];
    const int32_t nr = outer_walls(w, sector, ow, MAX_LOOP);
    if (nr != r->wallnum) return fail(ed, "a sector with islands cannot open to the floor above");
    bn_point *rp = (bn_point *)malloc((size_t)nr * sizeof *rp);
    if (!rp) return fail(ed, "out of memory");
    for (int32_t k = 0; k < nr; ++k) { rp[k].x = w->walls[ow[k]].x; rp[k].y = w->walls[ow[k]].y; }
    int32_t best = -1, same = 0;
    for (int32_t u = 0; u < w->numsectors; ++u) {
        const bn_sector *us = &w->sectors[u];
        if (u == sector || ((us->floor.stat & BN_PLANE_SLOPED) && us->floor.heinum) || us->floor.z > r->ceiling.z) continue;
        if (best >= 0 && us->floor.z < w->sectors[best].floor.z) continue;
        int match = us->wallnum == nr;                       /* тот же контур (сектор над этим) */
        for (int32_t k = 0; match && k < nr; ++k) {
            int found = 0;
            for (int32_t i = us->wallptr; !found && i < us->wallptr + us->wallnum; ++i) found = w->walls[i].x == rp[k].x && w->walls[i].y == rp[k].y;
            match = found;
        }
        int inside = !match;                                 /* или контур строго внутри (проём в его полу) */
        for (int32_t k = 0; inside && k < nr; ++k) {
            if (!bn_inside(w, rp[k].x, rp[k].y, u)) inside = 0;
            for (int32_t i = us->wallptr; inside && i < us->wallptr + us->wallnum; ++i) {
                const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
                const bn_point *p = &rp[k], *q = &rp[(k + 1) % nr];
                if (on_seg(p->x, p->y, a->x, a->y, b->x, b->y) || seg_cross(p->x, p->y, q->x, q->y, a->x, a->y, b->x, b->y) ||
                    in_poly(a->x, a->y, rp, nr)) inside = 0;
            }
        }
        if (!match && !inside) continue;
        if (best >= 0 && us->floor.z == w->sectors[best].floor.z && same && !match) continue;
        best = u;
        same = match;
    }
    free(rp);
    if (best < 0) return fail(ed, "nothing above to open into: draw the room of the upper floor over this sector first");
    pform fc;
    pform_of(w, best, &w->sectors[best].ceiling, &fc);
    const bn_wall *a = &w->walls[r->wallptr], *a2 = &w->walls[a->point2];
    const bn_coord ax = a->x, ay = a->y, bx = a2->x, by = a2->y;
    if (op_begin(ed)) return -1;
    model m;
    if (model_load(&m, w)) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
    msec *mr = &m.secs[sector];
    const bn_plane up_ceil = m.secs[best].s.ceiling;
    mr->s.ceiling = up_ceil;
    plane_fit(&fc, ax, ay, bx, by, &mr->s.ceiling);
    int32_t id = sector;
    if (same) {                                              /* сектор над этим уходит, его потолок — наш */
        mr->merged = best;
        model_remove(&m, best);
        if (best < sector) id = sector - 1;
    } else {                                                 /* проём в полу верхнего: наш контур — его остров */
        mr->s.ceiling.portal = -1;
        msec *mu = &m.secs[best];
        const bn_wall like = mu->loops[0].v[0].w;
        mloop *isl = sec_add_loop(mu);
        int ok = isl != NULL;
        const msec *mr2 = &m.secs[sector];
        const mloop *rl = &mr2->loops[0];
        for (int32_t k = rl->n - 1; ok && k >= 0; --k) {
            mwall e;
            wall_defaults(&e, &like, rl->v[k].w.x, rl->v[k].w.y);
            ok = loop_insert(isl, isl->n, &e) == 0;
        }
        if (!ok) { model_free(&m); fail(ed, "out of memory"); return op_abort(ed); }
        fix_repeats(isl);
    }
    return rebuild_relink(ed, &m, &id, 1);
}
