/*
 * bn_tutor.h — «Мастерская»: обучение редактору карт (M14, ADR-0022).
 *
 * Курс — уроки по шагам. У шага: заголовок, что сделать (текст по-русски), метки на карте 2D (куда ставить
 * углы, какую стену выбрать), проверка выполнения по состоянию карты и редактора и показ — журнал действий,
 * который редактор проигрывает сам, а потом откатывает («теперь вы»). Выполнили — «✓ Готово», следующий шаг.
 * В конце урока — задание «сами», в конце курса — экзамен: свой уровень с нуля по списку требований, список
 * отмечается сам.
 *
 * Клавиши обучения (остальные — редактору): F2 — дальше (шаг не сделан — сделать за вас), Shift+F2 — шаг назад, F3 —
 * показать, F4 — свернуть панель, F6 — список уроков (в нём ↑ ↓, Enter; Esc или F6 — закрыть); в конце
 * урока Enter — следующий урок.
 *
 * Без SDL и без часов: приложение раз в кадр зовёт bn_tutor_frame и bn_tutor_draw, клавиши сначала даёт
 * bn_tutor_key. Код целочисленный (sim_purity): одни и те же действия дают один и тот же ход урока на native
 * и в браузере.
 */
#ifndef BN_TUTOR_H
#define BN_TUTOR_H

#include <stdint.h>
#include "editor/bn_edui.h"
#include "render/sw8/sw8.h"

typedef struct bn_tutor bn_tutor;

enum { BN_TUTOR_LIST = 0, BN_TUTOR_STEP, BN_TUTOR_DONE };   /* экраны */
#define BN_TUTOR_PLAYED (1u << 0)                             /* bn_tutor_note: сыграли на карте (F9) */

int32_t     bn_tutor_lessons(void);                           /* уроков в курсе (последний — экзамен) */
const char *bn_tutor_lesson_title(int32_t lesson);
int32_t     bn_tutor_steps(int32_t lesson);

/* w — мир редактора ui (bn_edui_create(w, …)); уроки заменяют в нём карту. Начинается со списка уроков. */
bn_tutor   *bn_tutor_create(bn_edui *ui, bn_world *w);
void        bn_tutor_destroy(bn_tutor *t);
int         bn_tutor_start(bn_tutor *t, int32_t lesson);     /* карта урока, шаг 0; 0 — успех */
void        bn_tutor_open_list(bn_tutor *t);
int         bn_tutor_key(bn_tutor *t, int32_t key, uint32_t mods);   /* 1 — клавиша обучения (редактору не давать) */
void        bn_tutor_frame(bn_tutor *t);                      /* раз в кадр: проверка шага, переходы */
void        bn_tutor_draw(bn_tutor *t, bn_frame8 *f);         /* панель, метки, список — поверх кадра редактора */
void        bn_tutor_note(bn_tutor *t, uint32_t what);        /* BN_TUTOR_PLAYED */
/* Показ (F3): журнал для приложения (один раз после F3, иначе NULL) — проиграть по строке за кадр
 * (bn_edapp_macro), по окончании — bn_tutor_demo_done: карта и вид возвращаются как были. F2 на невыполненном
 * шаге с показом — «сделать за меня»: тот же журнал, но без отката, потом следующий шаг. */
const char *bn_tutor_take_demo(bn_tutor *t);
void        bn_tutor_demo_done(bn_tutor *t);
void        bn_tutor_demo_stop(bn_tutor *t);              /* показ прерван (Esc): откат, шаг не засчитан */
int         bn_tutor_demo_running(const bn_tutor *t);
/* Состояние (тесты, журнал приложения). */
int32_t     bn_tutor_screen(const bn_tutor *t);
int32_t     bn_tutor_lesson(const bn_tutor *t);
int32_t     bn_tutor_step(const bn_tutor *t);
uint32_t    bn_tutor_done_mask(const bn_tutor *t);
int         bn_tutor_step_ok(const bn_tutor *t);              /* 1 — шаг выполнен (ждёт перехода) */

#endif /* BN_TUTOR_H */
