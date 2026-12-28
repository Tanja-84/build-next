/* script.h — сценарии миссий: «нити» на switch, диалоги, цели, расстановка. */
#ifndef SCRIPT_H
#define SCRIPT_H
#include "battle.h"
#include "hero.h"
#include "ui.h"
#include "chars.h"

/* нить сценария: функция зовётся каждый кадр и продолжает с места, где ждала */
typedef struct { u16 at; u32 until; } Pt;
extern Pt pts[6]; extern Pt *ptp;
#define BEGIN(k)  ptp = &pts[k]; switch (ptp->at) { case 0:
#define WAIT(c)   do { ptp->at = __LINE__; /* fallthrough */ case __LINE__: if (!(c)) return; } while (0)
#define SLEEP(f)  do { ptp->until = b_frame + (f); WAIT((s32)(b_frame - ptp->until) >= 0); } while (0)
#define END       ptp->at = 0xFFFF; default: break; }
void script_reset(void);

extern s16 ms_var[8]; extern u16 ms_flag;                  /* переменные миссии */

/* ---------- цели: строка до 17 знаков ---------- */
void goal_set(u8 i, const char *s); void goal_done(u8 i); void goal_fail(u8 i); void goals_clear(void);
/* ---------- разговоры: бой стоит, пока говорят ---------- */
void say(u8 who, const char *text);
u8   ask(u8 who, const char *text, const char *a, const char *b, const char *c);     /* выбор: 0, 1, 2 */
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
void mission_wave(u8 sd, const char *spec, u8 x, u8 y, u8 tx, u8 ty);     /* отряд с края карты в атаку */
#endif
