/*
 * tutor_internal.h — устройство «Мастерской» (M14, ADR-0022): шаги, уроки, состояние. Общее для движка
 * уроков (tutor.c) и курса (tutor_lessons.c).
 */
#ifndef BN_TUTOR_INTERNAL_H
#define BN_TUTOR_INTERNAL_H

#include "bn_tutor.h"
#include "editor/bn_edit.h"
#include "world/bn_world.h"

#define TUT_LIVE_MAX  10                 /* строк прогресса у шага (экзамен — список требований) */
#define TUT_LIVE_LEN  128

typedef struct bn_tutor bn_tutor;
/* Проверка шага: 1 — выполнено. */
typedef int     (*tut_check_fn)(bn_tutor *t);
/* Прогресс шага: строки и галочки (ok[i] = 1 — выполнено); возвращает число строк. */
typedef int32_t (*tut_live_fn)(bn_tutor *t, char lines[][TUT_LIVE_LEN], uint8_t *ok, int32_t max);

enum { TM_NONE = 0, TM_POINTS, TM_SEGMENTS };   /* метки 2D: точки (углы по порядку) или отрезки (стены) */
enum { TD_ANY = 0, TD_2D, TD_3D };             /* в каком режиме начинается показ */

typedef struct {
    const char  *title;
    const char  *text;
    tut_check_fn check;
    tut_live_fn  live;
    const char  *demo;                   /* журнал показа (F3) или NULL */
    int32_t      demo_mode;              /* TD_*: показ сам переходит в нужный режим */
    int32_t      demo_x, demo_y;         /* где войти в 3D (курсор 2D) */
    int32_t      mark, nmark;            /* TM_*, число точек (у отрезков — по две на отрезок) */
    int32_t      mx[8], my[8];
} tut_step;

typedef struct {
    const char     *title;
    const char     *intro;               /* одна строка в списке уроков */
    const char     *learned;             /* «вы научились…» — в конце урока */
    int           (*setup)(bn_tutor *t); /* стартовая карта (мир уже пуст); 0 — успех */
    int32_t         view[4];             /* что показать в 2D: x0, y0, x1, y1 */
    const tut_step *steps;
    int32_t         nsteps;
    int32_t         exam;                /* 1 — экзамен: проверка реже (тяжёлая), итог — «сдан» */
} tut_lesson;

extern const tut_lesson bn_tut_course[];
extern const int32_t    bn_tut_ncourse;

struct bn_tutor {
    bn_edui      *ui;
    bn_edit      *ed;
    bn_world     *w;
    bn_world     *base;                  /* карта на начало шага: с ней сравнивают проверки */
    int32_t       screen, lesson, step, sel;
    int32_t       list_back, list_prev;  /* список открыт поверх урока: Esc — назад к нему (на экран list_prev) */
    int32_t       fw, fh;                /* размер кадра с последнего bn_tutor_draw (вид урока) */
    uint32_t      done_mask;
    int32_t       ok_timer;              /* > 0 — шаг выполнен, кадров до перехода */
    int32_t       collapsed;
    uint32_t      flags;                 /* BN_TUTOR_* с начала шага */
    uint32_t      flags_lesson;          /* … с начала урока (экзамен) */
    int32_t       undo0, undo_min;       /* отмена: число шагов на начало шага и наименьшее с тех пор */
    int32_t       help_seen;             /* подсказку F1 открывали в этом шаге */
    bn_edui_state st0;                   /* вид на начало шага */
    int32_t       demo_state;            /* 0 — нет, 1 — ждёт приложения, 2 — идёт */
    int32_t       demo_keep;             /* F2: «сделать за меня» — показ без отката, потом следующий шаг */
    int32_t       demo_undo;
    bn_edui_state demo_st;
    char          demo_buf[4096];
    int32_t       frame_no;
    int32_t       exam_ok;               /* экзамен: последняя проверка (кэш, раз в 15 кадров) */
    char          note[96];
};

/* ---- помощники проверок (tutor.c) ---- */
int32_t tut_links(const bn_world *w);                                  /* стен с проёмом */
int32_t tut_loops(const bn_world *w, int32_t s);                       /* контуров у сектора */
int32_t tut_outer_walls(const bn_world *w, int32_t s);                 /* стен внешнего контура */
int     tut_sloped(const bn_plane *p);
int     tut_new_vertex_off_walls(const bn_world *w, const bn_world *base);   /* есть точка не на стенах прежней карты */
int32_t tut_find_wall(const bn_world *w, bn_coord ax, bn_coord ay, bn_coord bx, bn_coord by);   /* в любую сторону */
int32_t tut_sector_center(const bn_world *w, int32_t s, bn_coord *x, bn_coord *y);
int     tut_above(const bn_world *w, int32_t a, int32_t b);           /* сектор a — над b (выше и над той же точкой) */
int32_t tut_chain_down(const bn_world *w, int32_t min_step);           /* длина цепочки комнат, каждая ниже на min_step */

#endif /* BN_TUTOR_INTERNAL_H */
