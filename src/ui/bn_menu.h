/*
 * bn_menu.h — меню игры по Esc (M11.3).
 *
 * Экраны:
 *   главный — продолжить, сохранить, загрузить, настройки, клавиши, игра через интернет (пока нет,
 *     ADR-0016), уровень заново, главное меню (страница со своим меню режимов и модов — DEVLOG #048),
 *     выход (не в браузере);
 *   сохранить — ячейки 1–6 с подписью (карта и время игры);
 *   загрузить — быстрое сохранение (F6) и ячейки 1–6;
 *   настройки — разрешение, счётчик кадров, полный экран, сканлайны (меняются сразу и пишутся в
 *     settings.cfg);
 *   клавиши — 28 действий: Enter — назначить клавишу (вместо прежних), Insert — добавить ещё одну,
 *     Delete — убрать все, «по умолчанию». Клавиша, занятая другим действием, переходит к этому.
 *
 * DEVLOG #052 — главное меню движка (в .exe и в браузере одно и то же): Games (режимы — bn_modes.h; на компьютере
 * ещё сетевая игра: создать на N игроков или присоединиться по адресу), Settings, Controls, Quit. В игре по Esc
 * первый пункт — Main menu (назад в главное меню); в редакторе и «Мастерской» меню — по F10.
 *
 * Модуль без ОС: приложение передаёт клавиши навигации (очередь нажатий: стрелки, Enter, Esc, …),
 * нажатую клавишу при назначении (по физическому положению, с мышью и колесом — как привязки),
 * щелчки и указатель в пикселях кадра. Меню меняет настройки (bn_settings) само и отвечает
 * командой: закрыть, сохранить в ячейку, загрузить, уровень заново, выход, «настройки изменены».
 * Рисуется в кадр SW8 (поверх 3D-вида, карты; на GPU — слоем HUD), только заглавными буквами.
 */
#ifndef BN_MENU_H
#define BN_MENU_H

#include <stdint.h>
#include "config/bn_settings.h"
#include "render/sw8/sw8.h"

#define BN_MENU_SLOTS 6               /* ячейки 1..6; 0 — быстрое сохранение (только загрузка) */

enum { BN_MENU_CLOSED = 0, BN_MENU_MAIN, BN_MENU_SAVE, BN_MENU_LOAD, BN_MENU_SETTINGS, BN_MENU_CONTROLS,
       BN_MENU_TITLE, BN_MENU_GAMES, BN_MENU_NETGAME };          /* DEVLOG #052: главное меню, режимы, сеть */

enum {
    BN_MCMD_NONE = 0,
    BN_MCMD_CLOSE,                    /* продолжить игру */
    BN_MCMD_SAVE,                     /* сохранить в ячейку arg (1..6) */
    BN_MCMD_LOAD,                     /* загрузить ячейку arg (0 — быстрое) */
    BN_MCMD_RESTART,                  /* уровень заново */
    BN_MCMD_QUIT,                     /* выход из программы */
    BN_MCMD_SETTINGS,                 /* настройки изменены: применить и записать */
    BN_MCMD_SLOTS,                    /* открыт экран ячеек: обновить env.slot */
    BN_MCMD_MAIN_MENU,                /* DEVLOG #052: в главное меню движка (Games, Settings) */
    BN_MCMD_START,                    /* запустить режим arg (bn_modes_get) */
    BN_MCMD_HOST,                     /* сетевая игра: создать на arg игроков */
    BN_MCMD_JOIN,                     /* сетевая игра: присоединиться к адресу bn_menu.addr */
    BN_MCMD_FULLSCREEN                /* DEVLOG #068: браузер — страница во весь экран (или назад) */
};
typedef struct { int32_t cmd, arg; } bn_menu_cmd;

typedef struct { int32_t used; char label[64]; } bn_menu_slot;

/* Что сейчас можно — ставит приложение (перед открытием и когда меняется). */
typedef struct {
    const char  *no_save, *no_load, *no_restart;   /* NULL — можно, иначе причина («NETWORK GAME») */
    int32_t      web;                              /* браузер: нет «выхода», полный экран — у браузера */
    int32_t      gpu;                              /* есть видеокарта: разрешение меняется */
    int32_t      net;                              /* сетевая игра: идёт дальше, пока открыто меню */
    int32_t      title;                            /* DEVLOG #052: это главное меню (корень — Games, Settings; не закрывается) */
    int32_t      editor;                           /* меню открыто в редакторе (F10): без сохранений и «уровень заново» */
    int32_t      web_fullscreen;                   /* DEVLOG #068: браузер — страница сейчас во весь экран */
    char         res_name[3][32];                  /* подписи BN_RENDER_* («CLASSIC 426X240») */
    bn_menu_slot slot[BN_MENU_SLOTS + 1];
} bn_menu_env;

/* DEVLOG #066: pulse — цвет пульсирующего названия режима (bn_game_mode.pulse); его меняет вызывающий от кадра к кадру */
typedef struct { uint8_t bg, edge, text, dim, sel_bg, sel_text, title, value, note, shadow, pulse; } bn_menu_colors;

typedef struct {
    int32_t      screen, sel, top;
    int32_t      capture;             /* клавиши: 0 — нет, 1 — ждём клавишу «вместо», 2 — «добавить» */
    char         note[96];            /* сообщение внизу (что сделано или почему нельзя) */
    bn_settings *cfg;
    bn_menu_env  env;
    char         addr[48];            /* DEVLOG #052: адрес для «Join a game» (вводится в меню) */
    int32_t      players;             /* «Host a game»: игроков, 2..8 */
    /* раскладка (bn_menu_layout) */
    int32_t      px, py, pw, ph, scale, row_h, list_y, rows;
} bn_menu;

void        bn_menu_init(bn_menu *m, bn_settings *cfg);
void        bn_menu_open(bn_menu *m);
void        bn_menu_close(bn_menu *m);
/* DEVLOG #068: курсор на пункт «Main menu» (если он есть на экране). */
void     bn_menu_select_main_menu(bn_menu *m);
void        bn_menu_note(bn_menu *m, const char *text);      /* сообщение внизу (например, «SAVE FAILED») */
static inline int bn_menu_is_open(const bn_menu *m) { return m->screen != BN_MENU_CLOSED; }
static inline int bn_menu_capturing(const bn_menu *m) { return m->screen == BN_MENU_CONTROLS && m->capture != 0; }
/* Клавиша навигации (BN_K_*: стрелки, Enter, пробел, Esc, Backspace, Delete, Insert, PgUp/PgDn, Home/End). */
bn_menu_cmd bn_menu_key(bn_menu *m, int32_t key);
/* Нажатая клавиша, пока меню ждёт её для действия (bn_menu_capturing). Esc — отмена. */
bn_menu_cmd bn_menu_bind_key(bn_menu *m, int32_t key);
/* Раскладка под кадр (вызывать перед рисованием и щелчками): панель, строки, прокрутка к выбранному. */
void        bn_menu_layout(bn_menu *m, int32_t frame_w, int32_t frame_h, int32_t scale);
/* Указатель над строкой — выбрать её; щелчок — выбрать и выполнить. Координаты — пиксели кадра. */
void        bn_menu_hover(bn_menu *m, int32_t x, int32_t y);
bn_menu_cmd bn_menu_click(bn_menu *m, int32_t x, int32_t y);
void        bn_menu_draw(const bn_menu *m, bn_frame8 *f, const bn_menu_colors *c);
/* Число пунктов текущего экрана и текст пункта i (для тестов и журнала). */
int32_t     bn_menu_count(const bn_menu *m);
void        bn_menu_item_text(const bn_menu *m, int32_t i, char *text, uint32_t tcap, char *value, uint32_t vcap);

#endif /* BN_MENU_H */
