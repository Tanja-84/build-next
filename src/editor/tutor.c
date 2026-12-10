/*
 * tutor.c — движок «Мастерской» (bn_tutor.h, M14, ADR-0022): ход урока, проверки, панель, метки, список
 * уроков, показ. Курс (тексты, карты, проверки, показы) — tutor_lessons.c.
 */
#include "tutor_internal.h"
#include "core/bn_fixed.h"
#include "world/bn_geom.h"
#include "world/bn_portal.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Цвета — одни индексы читаются и в тестовой палитре 2D, и в базовой 3D (DEVLOG #049). */
#define T_BG    ((uint8_t)1)
#define T_EDGE  ((uint8_t)9)
#define T_TITLE ((uint8_t)190)
#define T_STEP  ((uint8_t)126)
#define T_TEXT  ((uint8_t)15)
#define T_DIM   ((uint8_t)9)
#define T_OK    ((uint8_t)94)
#define T_MARK  ((uint8_t)28)
#define T_SEL   ((uint8_t)(8 * 16 + 5))

#define OK_FRAMES   50                   /* «✓ Готово» на экране до следующего шага */

/* ---- помощники проверок ---- */

int32_t tut_links(const bn_world *w)
{
    int32_t n = 0;
    for (int32_t i = 0; i < w->numwalls; ++i) n += w->walls[i].nextwall >= 0;
    return n;
}

int32_t tut_loops(const bn_world *w, int32_t s)
{
    const bn_sector *sec = &w->sectors[s];
    int32_t n = 0;
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i)
        n += w->walls[i].point2 < i || w->walls[i].point2 >= sec->wallptr + sec->wallnum;   /* замыкающая стена контура */
    return n;
}

int32_t tut_outer_walls(const bn_world *w, int32_t s)
{
    const bn_sector *sec = &w->sectors[s];
    int32_t n = 0, i = sec->wallptr;
    if (sec->wallnum <= 0) return 0;
    do { ++n; i = w->walls[i].point2; } while (i != sec->wallptr && n <= sec->wallnum);
    return n;
}

int tut_sloped(const bn_plane *p) { return (p->stat & BN_PLANE_SLOPED) && p->heinum != 0; }

static int on_seg(int64_t px, int64_t py, int64_t ax, int64_t ay, int64_t bx, int64_t by)
{
    if ((bx - ax) * (py - ay) - (by - ay) * (px - ax) != 0) return 0;
    return px >= (ax < bx ? ax : bx) && px <= (ax > bx ? ax : bx) && py >= (ay < by ? ay : by) && py <= (ay > by ? ay : by);
}

int tut_new_vertex_off_walls(const bn_world *w, const bn_world *base)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const int64_t x = w->walls[i].x, y = w->walls[i].y;
        int on = 0;
        for (int32_t j = 0; j < base->numwalls && !on; ++j) {
            const bn_wall *a = &base->walls[j], *b = &base->walls[a->point2];
            on = on_seg(x, y, a->x, a->y, b->x, b->y);
        }
        if (!on) return 1;
    }
    return 0;
}

int32_t tut_find_wall(const bn_world *w, bn_coord ax, bn_coord ay, bn_coord bx, bn_coord by)
{
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if ((a->x == ax && a->y == ay && b->x == bx && b->y == by) || (a->x == bx && a->y == by && b->x == ax && b->y == ay)) return i;
    }
    return -1;
}

/* Средняя точка вершин внешнего контура; если она снаружи (невыпуклый сектор) — середина первой стены,
 * сдвинутая внутрь. −1 — точки внутри не нашлось. */
int32_t tut_sector_center(const bn_world *w, int32_t s, bn_coord *x, bn_coord *y)
{
    const bn_sector *sec = &w->sectors[s];
    int64_t sx = 0, sy = 0;
    int32_t n = 0, i = sec->wallptr;
    if (sec->wallnum < 3) return -1;
    do { sx += w->walls[i].x; sy += w->walls[i].y; ++n; i = w->walls[i].point2; } while (i != sec->wallptr && n <= sec->wallnum);
    *x = (bn_coord)(sx / n);
    *y = (bn_coord)(sy / n);
    if (bn_inside(w, *x, *y, s)) return 0;
    for (int32_t k = sec->wallptr; k < sec->wallptr + sec->wallnum; ++k) {
        const bn_wall *a = &w->walls[k], *b = &w->walls[a->point2];
        const int64_t mx = ((int64_t)a->x + b->x) / 2, my = ((int64_t)a->y + b->y) / 2;
        const int64_t dx = (int64_t)b->x - a->x, dy = (int64_t)b->y - a->y;
        const int64_t len = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy));
        if (len == 0) continue;
        *x = (bn_coord)(mx - dy * 8 / len);
        *y = (bn_coord)(my + dx * 8 / len);
        if (bn_inside(w, *x, *y, s)) return 0;
    }
    return -1;
}

int tut_above(const bn_world *w, int32_t a, int32_t b)
{
    if (a == b) return 0;
    bn_coord ta, ba, tb, bb;
    bn_edit_sector_zrange(w, a, &ta, &ba);
    bn_edit_sector_zrange(w, b, &tb, &bb);
    if (ba > tb) return 0;                                  /* пол a ниже потолка b — не над ним */
    bn_coord x, y;
    if (tut_sector_center(w, a, &x, &y) == 0 && bn_inside(w, x, y, b)) return 1;
    return tut_sector_center(w, b, &x, &y) == 0 && bn_inside(w, x, y, a);
}

int32_t tut_chain_down(const bn_world *w, int32_t min_step)
{
    int32_t best = w->numsectors > 0 ? 1 : 0;
    int32_t *len = (int32_t *)malloc((size_t)(w->numsectors ? w->numsectors : 1) * sizeof *len);
    if (!len) return best;
    /* длина цепочки, кончающейся в s: полы растут вниз, поэтому хватает проходов по возрастанию пола */
    for (int32_t s = 0; s < w->numsectors; ++s) len[s] = 1;
    for (int32_t pass = 0; pass < w->numsectors && pass < 64; ++pass) {
        int changed = 0;
        for (int32_t i = 0; i < w->numwalls; ++i) {
            const int32_t o = w->walls[i].nextsector, s = w->wall_sect ? w->wall_sect[i] : -1;
            if (o < 0 || s < 0 || tut_sloped(&w->sectors[o].floor) || tut_sloped(&w->sectors[s].floor)) continue;
            if ((int64_t)w->sectors[o].floor.z - w->sectors[s].floor.z >= min_step && len[s] + 1 > len[o]) { len[o] = len[s] + 1; changed = 1; }
        }
        if (!changed) break;
    }
    for (int32_t s = 0; s < w->numsectors; ++s) if (len[s] > best) best = len[s];
    free(len);
    return best;
}

/* ---- ход урока ---- */

int32_t bn_tutor_lessons(void) { return bn_tut_ncourse; }
const char *bn_tutor_lesson_title(int32_t lesson) { return lesson >= 0 && lesson < bn_tut_ncourse ? bn_tut_course[lesson].title : ""; }
int32_t bn_tutor_steps(int32_t lesson) { return lesson >= 0 && lesson < bn_tut_ncourse ? bn_tut_course[lesson].nsteps : 0; }

bn_tutor *bn_tutor_create(bn_edui *ui, bn_world *w)
{
    bn_tutor *t = (bn_tutor *)calloc(1, sizeof *t);
    if (!t) return NULL;
    t->ui = ui;
    bn_edui_set_help_ru(ui, 1);                             /* DEVLOG #051: F1 — справка по-русски */
    t->ed = bn_edui_edit(ui);
    t->w = w;
    t->base = bn_world_create();
    if (!t->base) { free(t); return NULL; }
    t->screen = BN_TUTOR_LIST;
    t->lesson = -1;
    t->fw = 640;
    t->fh = 400;
    return t;
}

void bn_tutor_destroy(bn_tutor *t)
{
    if (!t) return;
    bn_world_destroy(t->base);
    free(t);
}

static const tut_lesson *cur_lesson(const bn_tutor *t) { return t->lesson >= 0 && t->lesson < bn_tut_ncourse ? &bn_tut_course[t->lesson] : NULL; }
static const tut_step *cur_step(const bn_tutor *t)
{
    const tut_lesson *l = cur_lesson(t);
    return l && t->step >= 0 && t->step < l->nsteps ? &l->steps[t->step] : NULL;
}

static void begin_step(bn_tutor *t)
{
    if (!t->w->derived_ok) bn_world_rebuild_derived(t->w);
    bn_world_copy(t->base, t->w);
    t->undo0 = t->undo_min = bn_edit_undo_count(t->ed);
    t->flags = 0;
    t->help_seen = 0;
    t->ok_timer = 0;
    t->exam_ok = 0;
    t->note[0] = '\0';
    bn_edui_get_state(t->ui, &t->st0);
    const tut_step *st = cur_step(t);
    if (st) printf("[bn] tutorial: lesson %d step %d: %s\n", (int)t->lesson + 1, (int)t->step + 1, st->title);
}

/* Вид 2D на прямоугольник мира в левой части кадра (справа — панель). */
static void fit_view(bn_tutor *t, const int32_t *box, int32_t fw, int32_t fh)
{
    bn_edui_state s;
    bn_edui_get_state(t->ui, &s);
    const int32_t pw = fw * 2 / 5 < 244 ? fw * 2 / 5 : 244;
    const int32_t aw = fw - pw - 24, ah = fh - 48;
    const int64_t bw = (int64_t)box[2] - box[0], bh = (int64_t)box[3] - box[1];
    if (aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) return;
    int64_t sx = (int64_t)aw * 65536 / bw, sy = (int64_t)ah * 65536 / bh;
    const int64_t sc = sx < sy ? sx : sy;
    s.view_scale_q16 = (int32_t)(sc < 16 ? 16 : sc);
    /* центр области — на (aw/2 + 12) от левого края: сдвиг центра вида на (pw + 12)/2 пикселей вправо */
    s.view_cx = (bn_coord)(((int64_t)box[0] + box[2]) / 2 + (int64_t)(pw + 12) / 2 * 65536 / s.view_scale_q16);
    s.view_cy = (bn_coord)(((int64_t)box[1] + box[3]) / 2 + (int64_t)12 * 65536 / s.view_scale_q16);
    s.cx = (bn_coord)(((int64_t)box[0] + box[2]) / 2);
    s.cy = (bn_coord)(((int64_t)box[1] + box[3]) / 2);
    bn_edui_set_state(t->ui, &s);
}

int bn_tutor_start(bn_tutor *t, int32_t lesson)
{
    if (lesson < 0 || lesson >= bn_tut_ncourse) return -1;
    const tut_lesson *l = &bn_tut_course[lesson];
    bn_world_clear(t->w);
    t->w->derived_ok = 0;
    bn_world_rebuild_derived(t->w);
    bn_edit_set_level(t->ed, 0, 0);
    t->lesson = lesson;
    if (l->setup && l->setup(t)) {
        printf("[bn] tutorial: lesson %d: the start map failed: %s\n", (int)lesson + 1, bn_edit_error(t->ed));
        return -1;
    }
    bn_edit_reset_history(t->ed);
    bn_edui_reset(t->ui);
    fit_view(t, l->view, t->fw, t->fh);
    t->screen = BN_TUTOR_STEP;
    t->step = 0;
    t->flags_lesson = 0;
    t->list_back = 0;
    t->demo_state = 0;
    printf("[bn] tutorial: lesson %d \"%s\": %d sectors\n", (int)lesson + 1, l->title, (int)t->w->numsectors);
    begin_step(t);
    return 0;
}

void bn_tutor_open_list(bn_tutor *t)
{
    if (t->screen == BN_TUTOR_LIST) return;
    t->list_back = t->lesson >= 0;
    t->list_prev = t->screen;
    t->sel = t->lesson >= 0 ? t->lesson : 0;
    t->screen = BN_TUTOR_LIST;
}

static void next_step(bn_tutor *t)
{
    const tut_lesson *l = cur_lesson(t);
    if (!l) return;
    if (t->step + 1 >= l->nsteps) {
        t->done_mask |= 1u << t->lesson;
        t->screen = BN_TUTOR_DONE;
        t->ok_timer = 0;
        printf("[bn] tutorial: lesson %d done\n", (int)t->lesson + 1);
        return;
    }
    t->step++;
    begin_step(t);
}

/* Показ шага: журнал в demo_buf (с переходом в нужный режим 2D/3D), запомнить вид и историю. keep — без отката. */
static void begin_demo(bn_tutor *t, const tut_step *st, int keep)
{
    size_t n = 0;
    t->demo_buf[0] = '\0';
    const int mode = bn_edui_mode(t->ui);
    if (st->demo_mode == TD_3D && mode != BN_UI_MODE_3D)
        n += (size_t)snprintf(t->demo_buf + n, sizeof t->demo_buf - n, "ptr %d %d\nwait 20\nkey ENTER\nwait 20\n", (int)st->demo_x, (int)st->demo_y);
    else if (st->demo_mode == TD_2D && mode != BN_UI_MODE_2D)
        n += (size_t)snprintf(t->demo_buf + n, sizeof t->demo_buf - n, "key ENTER\nwait 20\n");
    if (n < sizeof t->demo_buf) snprintf(t->demo_buf + n, sizeof t->demo_buf - n, "%s\nwait %d\n", st->demo, keep ? 30 : 60);
    bn_edui_get_state(t->ui, &t->demo_st);
    t->demo_undo = bn_edit_undo_count(t->ed);
    t->demo_state = 1;
    t->demo_keep = keep;
    printf("[bn] tutorial: %s lesson %d step %d\n", keep ? "doing for you" : "show", (int)t->lesson + 1, (int)t->step + 1);
}

int bn_tutor_key(bn_tutor *t, int32_t key, uint32_t mods)
{
    if (!t || t->demo_state) return t && t->demo_state ? 1 : 0;   /* во время показа клавиши не действуют */
    if (t->screen == BN_TUTOR_LIST) {
        switch (key) {
        case BN_K_UP:   t->sel = (t->sel + bn_tut_ncourse - 1) % bn_tut_ncourse; return 1;
        case BN_K_DOWN: t->sel = (t->sel + 1) % bn_tut_ncourse; return 1;
        case BN_K_ENTER: case BN_K_SPACE: bn_tutor_start(t, t->sel); return 1;
        case BN_K_ESC: case BN_K_F6:
            if (t->list_back) t->screen = t->list_prev;
            return 1;
        default:
            if (key >= BN_K_0 + 1 && key <= BN_K_9 && key - (BN_K_0 + 1) < bn_tut_ncourse) { t->sel = key - (BN_K_0 + 1); return 1; }
            return 1;                                       /* список открыт: клавиши — ему */
        }
    }
    switch (key) {
    case BN_K_F6: bn_tutor_open_list(t); return 1;
    case BN_K_F4: t->collapsed = !t->collapsed; return 1;
    case BN_K_F2:
        if (t->screen == BN_TUTOR_DONE) { if (t->lesson + 1 < bn_tut_ncourse) bn_tutor_start(t, t->lesson + 1); return 1; }
        if (mods & BN_KM_SHIFT) { if (t->step > 0) { t->step--; begin_step(t); } return 1; }
        {
            const tut_step *st = cur_step(t);
            const tut_lesson *l = cur_lesson(t);
            if (l && l->exam && t->ok_timer == 0) {          /* экзамен не пропускается: сдаётся только списком */
                snprintf(t->note, sizeof t->note, "экзамен сдаётся по списку выше · F6 — уроки");
                return 1;
            }
            if (st && st->demo && t->ok_timer == 0) begin_demo(t, st, 1);   /* не сделан — редактор сделает за вас */
            else next_step(t);
        }
        return 1;
    case BN_K_F3: {
        const tut_step *st = cur_step(t);
        if (t->screen != BN_TUTOR_STEP || !st || !st->demo) { snprintf(t->note, sizeof t->note, "для этого шага показа нет"); return 1; }
        begin_demo(t, st, 0);
        return 1;
    }
    case BN_K_ENTER:
        if (t->screen == BN_TUTOR_DONE) {
            if (t->lesson + 1 < bn_tut_ncourse) bn_tutor_start(t, t->lesson + 1);
            else bn_tutor_open_list(t);
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

const char *bn_tutor_take_demo(bn_tutor *t)
{
    if (!t || t->demo_state != 1) return NULL;
    t->demo_state = 2;
    return t->demo_buf;
}

int bn_tutor_demo_running(const bn_tutor *t) { return t && t->demo_state != 0; }

void bn_tutor_demo_stop(bn_tutor *t)
{
    if (!t || !t->demo_state) return;
    t->demo_keep = 0;                                       /* прерван (Esc, F3): откат и в «сделать за меня» */
    bn_tutor_demo_done(t);
}

void bn_tutor_demo_done(bn_tutor *t)
{
    if (!t || !t->demo_state) return;
    if (t->demo_keep) {                                     /* F2: сделано за вас — дальше, без отката */
        t->demo_state = 0;
        t->demo_keep = 0;
        printf("[bn] tutorial: done for you, lesson %d step %d\n", (int)t->lesson + 1, (int)t->step + 1);
        next_step(t);
        return;
    }
    while (bn_edit_undo_count(t->ed) > t->demo_undo && bn_edit_undo(t->ed) == 0) {}
    bn_edit_clear_redo(t->ed);
    bn_edui_set_state(t->ui, &t->demo_st);
    t->demo_state = 0;
    t->undo_min = t->undo0 < bn_edit_undo_count(t->ed) ? t->undo0 : bn_edit_undo_count(t->ed);
    snprintf(t->note, sizeof t->note, "теперь сами! (F3 — показать ещё раз)");
    printf("[bn] tutorial: show done, the map is back (%d undo steps)\n", (int)bn_edit_undo_count(t->ed));
    bn_edui_message(t->ui, "show done: now you");
}

void bn_tutor_note(bn_tutor *t, uint32_t what)
{
    if (!t) return;
    t->flags |= what;
    t->flags_lesson |= what;
}

void bn_tutor_frame(bn_tutor *t)
{
    if (!t) return;
    t->frame_no++;
    if (t->demo_state || t->screen != BN_TUTOR_STEP) return;
    const tut_step *st = cur_step(t);
    if (!st) return;
    const int32_t u = bn_edit_undo_count(t->ed);
    if (u < t->undo_min) t->undo_min = u;
    if (bn_edui_help_open(t->ui)) t->help_seen = 1;
    if (t->ok_timer > 0) {
        if (--t->ok_timer == 0) next_step(t);
        return;
    }
    if (!t->w->derived_ok) bn_world_rebuild_derived(t->w);
    int ok;
    const tut_lesson *l = cur_lesson(t);
    if (l->exam) {                                           /* экзамен: проверка тяжёлая — раз в 15 кадров */
        if (t->frame_no % 15 == 0) t->exam_ok = st->check(t);
        ok = t->exam_ok;
    } else {
        ok = st->check ? st->check(t) : 0;
    }
    if (ok) {
        t->ok_timer = l->exam ? 0 : OK_FRAMES;
        printf("[bn] tutorial: lesson %d step %d done\n", (int)t->lesson + 1, (int)t->step + 1);
        if (l->exam) next_step(t);
    }
}

int32_t  bn_tutor_screen(const bn_tutor *t) { return t->screen; }
int32_t  bn_tutor_lesson(const bn_tutor *t) { return t->lesson; }
int32_t  bn_tutor_step(const bn_tutor *t) { return t->step; }
uint32_t bn_tutor_done_mask(const bn_tutor *t) { return t->done_mask; }
int      bn_tutor_step_ok(const bn_tutor *t) { return t->ok_timer > 0; }

/* ---- рисование ---- */

typedef struct { uint8_t c; char s[1024]; int32_t wrap; } pline;   /* текст шага по-русски — до ~500 символов UTF-8 */
#define PL_MAX 24

#if defined(__GNUC__) || defined(__clang__)
static void add_line(pline *pl, int32_t *n, uint8_t c, int32_t wrap, const char *fmt, ...) __attribute__((format(printf, 5, 6)));
#endif
static void add_line(pline *pl, int32_t *n, uint8_t c, int32_t wrap, const char *fmt, ...)
{
    if (*n >= PL_MAX) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(pl[*n].s, sizeof pl[*n].s, fmt, ap);
    va_end(ap);
    pl[*n].c = c;
    pl[*n].wrap = wrap;
    (*n)++;
}

/* Текст с переносом: строки — в рамку шириной cols символов. Возвращает высоту. */
static int32_t draw_wrapped(bn_frame8 *f, int32_t x, int32_t y, int32_t cols, uint8_t c, const char *s, int draw)
{
    int32_t st[24], ln[24];
    const int32_t n = bn_sw8_wrap7(s, cols, st, ln, 24);
    for (int32_t i = 0; draw && i < n; ++i) bn_sw8_text7n(f, x, y + i * BN_FONT7_LINE, c, s + st[i], ln[i]);
    return n * BN_FONT7_LINE;
}

static void frame_box(bn_frame8 *f, int32_t x, int32_t y, int32_t w, int32_t h)
{
    bn_sw8_fill_rect(f, x, y, w, h, T_BG);
    bn_sw8_fill_rect(f, x, y, w, 1, T_EDGE);
    bn_sw8_fill_rect(f, x, y + h - 1, w, 1, T_EDGE);
    bn_sw8_fill_rect(f, x, y, 1, h, T_EDGE);
    bn_sw8_fill_rect(f, x + w - 1, y, 1, h, T_EDGE);
}

static void draw_marks(bn_tutor *t, bn_frame8 *f, const tut_step *st)
{
    if (!st || st->mark == TM_NONE || bn_edui_mode(t->ui) != BN_UI_MODE_2D) return;
    if ((t->frame_no / 16) % 2 && t->ok_timer == 0) return;            /* мигание */
    int32_t sx[8], sy[8];
    for (int32_t i = 0; i < st->nmark && i < 8; ++i) bn_edui_world_to_screen(t->ui, st->mx[i], st->my[i], &sx[i], &sy[i]);
    const uint8_t c = t->ok_timer > 0 ? T_OK : T_MARK;
    if (st->mark == TM_POINTS) {
        for (int32_t i = 0; i < st->nmark; ++i) {
            bn_sw8_fill_rect(f, sx[i] - 4, sy[i] - 4, 9, 2, c);
            bn_sw8_fill_rect(f, sx[i] - 4, sy[i] + 3, 9, 2, c);
            bn_sw8_fill_rect(f, sx[i] - 4, sy[i] - 4, 2, 9, c);
            bn_sw8_fill_rect(f, sx[i] + 3, sy[i] - 4, 2, 9, c);
            char num[12];
            snprintf(num, sizeof num, "%d", (int)i + 1);
            bn_sw8_text7(f, sx[i] + 7, sy[i] - 11, c, num);
        }
    } else {
        for (int32_t i = 0; i + 1 < st->nmark; i += 2)
            for (int32_t d = -1; d <= 1; ++d) {
                bn_sw8_line(f, sx[i] + d, sy[i], sx[i + 1] + d, sy[i + 1], c);
                bn_sw8_line(f, sx[i], sy[i] + d, sx[i + 1], sy[i + 1] + d, c);
            }
    }
}

static void draw_list(bn_tutor *t, bn_frame8 *f)
{
    const int32_t w = f->width - 40 < 440 ? f->width - 40 : 440;
    const int32_t cols = (w - 20) / BN_FONT7_ADV;
    const int32_t x = (f->width - w) / 2;
    static const char intro[] = "Курс по редактору: от первой комнаты до своего уровня. Каждый шаг проверяется сам; "
                                "F3 — показать, как сделать, F2 — сделать шаг за вас. В конце — экзамен.";
    const int32_t ih = draw_wrapped(f, 0, 0, cols, T_TEXT, intro, 0);
    const int32_t h = 14 + BN_FONT7_LINE * 2 + ih + 6 + bn_tut_ncourse * (BN_FONT7_LINE + 4) + 8 + BN_FONT7_LINE * 2;
    const int32_t y = (f->height - h) / 2 > 4 ? (f->height - h) / 2 : 4;
    frame_box(f, x, y, w, h);
    int32_t yy = y + 8;
    bn_sw8_text7(f, x + 10, yy, T_TITLE, "Мастерская: учимся строить уровни");
    yy += BN_FONT7_LINE * 2;
    yy += draw_wrapped(f, x + 10, yy, cols, T_TEXT, intro, 1) + 6;
    for (int32_t i = 0; i < bn_tut_ncourse; ++i) {
        char line[160];
        const int done = (t->done_mask >> i) & 1;
        snprintf(line, sizeof line, "%s %d. %s — %s", done ? "✓" : " ", (int)i + 1, bn_tut_course[i].title, bn_tut_course[i].intro);
        if (i == t->sel) bn_sw8_fill_rect(f, x + 4, yy - 2, w - 8, BN_FONT7_LINE + 2, T_SEL);
        int32_t st[2], ln[2];
        bn_sw8_wrap7(line, cols, st, ln, 1);
        bn_sw8_text7n(f, x + 10, yy, i == t->sel ? T_TEXT : (done ? T_OK : T_DIM), line + st[0], ln[0]);
        yy += BN_FONT7_LINE + 4;
    }
    yy += 6;
    bn_sw8_text7(f, x + 10, yy, T_STEP, t->list_back ? "↑ ↓ — выбрать · Enter — начать · Esc — назад к уроку"
                                                      : "↑ ↓ — выбрать · Enter — начать урок");
}

void bn_tutor_draw(bn_tutor *t, bn_frame8 *f)
{
    if (!t) return;
    t->fw = f->width;
    t->fh = f->height;
    if (t->screen == BN_TUTOR_LIST) { draw_list(t, f); return; }
    if (bn_edui_help_open(t->ui) && !t->demo_state) return;   /* справка F1 — на весь кадр, панель урока её не закрывает */
    const tut_lesson *l = cur_lesson(t);
    const tut_step *st = cur_step(t);
    if (!l) return;
    if (t->screen == BN_TUTOR_STEP) draw_marks(t, f, st);
    const int32_t pw = f->width * 2 / 5 < 244 ? f->width * 2 / 5 : 244;
    const int32_t x = f->width - pw - 4, cols = (pw - 14) / BN_FONT7_ADV;
    static pline pl[PL_MAX];                                 /* ~25 КБ — не на стек (web: стек 64 КБ) */
    int32_t n = 0;
    if (t->collapsed) {
        char s[96];
        if (t->screen == BN_TUTOR_DONE) snprintf(s, sizeof s, "%d. %s ✓ (F4)", (int)t->lesson + 1, l->title);
        else snprintf(s, sizeof s, "%d.%d %s%s (F4)", (int)t->lesson + 1, (int)t->step + 1, st ? st->title : "", t->ok_timer > 0 ? " ✓" : "");
        int32_t sl[1], ll[1];
        bn_sw8_wrap7(s, cols, sl, ll, 1);
        frame_box(f, x, 4, pw, BN_FONT7_LINE + 8);
        bn_sw8_text7n(f, x + 7, 8, t->ok_timer > 0 ? T_OK : T_STEP, s + sl[0], ll[0]);
        return;
    }
    add_line(pl, &n, T_TITLE, 1, "Урок %d из %d · %s", (int)t->lesson + 1, (int)bn_tut_ncourse, l->title);
    if (t->screen == BN_TUTOR_DONE) {
        add_line(pl, &n, T_OK, 1, l->exam ? "✓ Экзамен сдан!" : "✓ Урок пройден!");
        add_line(pl, &n, T_TEXT, 1, "%s", l->learned);
        add_line(pl, &n, T_STEP, 1, t->lesson + 1 < bn_tut_ncourse ? "Enter — следующий урок · F6 — список"
                                                                    : "Ctrl+S — сохранить · Ctrl+E — выгрузить · F9 — играть · F6 — список");
    } else if (st) {
        add_line(pl, &n, T_STEP, 1, "Шаг %d из %d: %s", (int)t->step + 1, (int)l->nsteps, st->title);
        add_line(pl, &n, T_TEXT, 1, "%s", st->text);
        if (st->live) {
            char lines[TUT_LIVE_MAX][TUT_LIVE_LEN];
            uint8_t ok[TUT_LIVE_MAX];
            memset(ok, 0, sizeof ok);
            const int32_t k = st->live(t, lines, ok, TUT_LIVE_MAX);
            for (int32_t i = 0; i < k; ++i) add_line(pl, &n, ok[i] ? T_OK : T_DIM, 1, "%s %s", ok[i] ? "✓" : "□", lines[i]);
        }
        if (t->ok_timer > 0) add_line(pl, &n, T_OK, 1, "✓ Готово!");
        else if (t->note[0]) add_line(pl, &n, T_DIM, 1, "%s", t->note);
        add_line(pl, &n, T_DIM, 1, st->demo ? "F2 дальше · F3 показать · F4 свернуть · F6 уроки" : "F2 дальше · F4 свернуть · F6 уроки");
    }
    int32_t h = 10;
    for (int32_t i = 0; i < n; ++i) h += draw_wrapped(f, 0, 0, cols, pl[i].c, pl[i].s, 0) + (i == 0 || i == 1 ? 4 : 3);
    if (h > f->height - 30) h = f->height - 30;
    frame_box(f, x, 4, pw, h);
    int32_t y = 9;
    for (int32_t i = 0; i < n && y < 4 + h - BN_FONT7_LINE; ++i) {
        y += draw_wrapped(f, x + 7, y, cols, pl[i].c, pl[i].s, 1) + (i == 0 || i == 1 ? 4 : 3);
        if (i == 0) bn_sw8_fill_rect(f, x + 4, y - 3, pw - 8, 1, T_EDGE);
    }
    if (t->demo_state) {                                    /* показ: плашка внизу кадра */
        const char *s = t->demo_keep ? "Делаю этот шаг за вас… (Esc — прервать)" : "Показ: смотрите, как это делается… (Esc — прервать)";
        const int32_t wpx = bn_sw8_text7_len(s) * BN_FONT7_ADV + 14;
        frame_box(f, (f->width - wpx) / 2, f->height - 46, wpx, BN_FONT7_LINE + 8);
        bn_sw8_text7(f, (f->width - wpx) / 2 + 7, f->height - 42, T_OK, s);
    }
}
