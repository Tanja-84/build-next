/* script.h — сценарии миссий: «нити» на switch, диалоги, цели, расстановка. */
#ifndef SCRIPT_H
#define SCRIPT_H
#include "battle.h"
#include "hero.h"
#include "ui.h"
#include "chars.h"

/* нить сценария: функция зовётся каждый кадр и продолжает с места, где ждала. Переменные нити — только в ms_var */
typedef struct { u16 at; u32 until; } Pt;
extern Pt pts[6]; extern Pt *ptp;
#define BEGIN(k)  ptp = &pts[k]; switch (ptp->at) { case 0:
#define WAIT(c)   WAIT_(c, __COUNTER__ + 1)
#define WAIT_(c, n) do { ptp->at = n; /* fallthrough */ case n: if (!(c)) return; } while (0)
#define SLEEP(f)  do { ptp->until = b_frame + (f); WAIT((s32)(b_frame - ptp->until) >= 0); } while (0)
#define END       ptp->at = 0xFFFF; default: break; }
void script_reset(void);

extern s16 ms_var[8]; extern u16 ms_flag;                  /* переменные миссии */

/* ---------- цели: строка до 17 знаков ---------- */
void goal_set(u8 i, const char *s); void goal_done(u8 i); void goal_fail(u8 i); void goals_clear(void);
/* ---------- разговоры: бой стоит, пока говорят ---------- */
void say(u8 who, const char *text);
u8   ask(u8 who, const char *text, const char *a, const char *b, const char *c);     /* выбор: 0, 1, 2 */
void talk_hush(void); void talk_sweep(void); void panel_pal_reset(void); extern u8 cine_skip; extern const char *talk_cap;                  /* кино: замолчать; START пропускает сцену */
extern u8 talk_open;
#define HASTE 24                                              /* окно открылось под занесённой рукой: столько кадров нажатие ещё предназначено тому, что было до него */
extern u16 say_auto; extern u8 say_page; void talk_drop(void);     /* кинохроника (reel.c): слова листаются сами; какая страница реплики на экране */
#define CH_CAST 200                                           /* диктор парада говорит за кадром: портрет и имя в рамке ставит сам парад (parade.c) */
extern u8 say_turn, say_tap; extern void (*say_page_cb)(void);     /* парад: пора листать; нажали «дальше»; началась новая страница */
void letterbox(int on);                                     /* сценка: курсор спрятан, управление отобрано */
void cam_pan(u16 cell, u8 speed);                           /* плавно довести камеру, мир живёт */
void run_frames(u16 n);                                     /* мир живёт n кадров без управления */
void victory(void); void defeat(const char *why);

/* ---------- расстановка ---------- */
Unit *put(u8 type, u8 sd, u8 x, u8 y);                      /* боец */
void puts_n(u8 type, u8 sd, u8 x, u8 y, u8 n);              /* несколько рядом */
Bld *put_b(u8 type, u8 sd, u8 x, u8 y);                     /* готовое здание */
void put_wall(u8 sd, u8 x0, u8 y0, u8 x1, u8 y1);
void herd(u8 type, u8 x, u8 y, u8 n);
void squad(u8 sd, const char *spec, u8 x, u8 y, u8 tag);    /* "IIIRRMH": состав по буквам ролей */
void squad_go(u8 sd, u8 tag, u8 o, u8 x, u8 y, u8 target);
u16  count_near(u8 sd, u8 x, u8 y, u8 r);                   /* бойцы стороны рядом с точкой */
u16  count_tag(u8 tag); u16 count_type(u8 sd, u8 type);
u16  army_of(u8 sd);                                        /* все боевые */
void convert_all(u8 from, u8 to);
int  hero_near(u8 h, u8 x, u8 y, u8 r);
Unit *hero_unit(u8 h);
void mission_wave(u8 sd, const char *spec, u8 x, u8 y, u8 tx, u8 ty);     /* отряд с края карты в атаку; сложность меняет состав */
#define XY(p) (u8)CX(p), (u8)CY(p)
#define XYD(p, dx, dy) (u8)(CX(p) + (dx)), (u8)(CY(p) + (dy))
int  come(u8 bit, u16 cell, u8 r);                          /* герой впервые подошёл к месту (биты ms_flag) */
u16  mine_near(u16 cell, u8 r); u16 foes_near(u16 cell, u8 r);            /* свои и враги у места */
Unit *tag_unit(u8 tag); void tag_side(u8 tag, u8 sd); void tag_rm(u8 tag); u16 tag_near(u8 tag, u16 cell, u8 r); void tag_go(u8 tag, u8 o, u16 cell);
void team_colors(u8 ally, u8 foe);                          /* сменить цвета союзников и врагов посреди боя */
void gate_open(u16 cell, u8 w, u8 h);                       /* снести преграду: клетки становятся землёй */
void goal_num(u8 i, const char *s, u16 a, u16 b); void goal_time(u8 i, const char *s, u16 sec);
void feast(u16 cell);                                       /* накормить всех вокруг */
void base_put(u8 sd, u16 cell, const char *b, const char *army);           /* база: H цитадель, M бойня, B казарма, R куб, S стойла, W мастерская, T башня, A алтарь, F мачта, D верфь */
int  gone(u8 sd);                                           /* у стороны не осталось ни стен, ни людей */
#endif
