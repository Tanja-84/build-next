/* game.h — поход целиком: сохранение, экраны между боями, кампания. */
#ifndef GAME_H
#define GAME_H
#include "hero.h"
#include "pic.h"
#include "page.h"
#include "script.h"
#define NMIS 13
enum { GF_VILLAGE = 1,        /* М1: деревню пощадили */
       GF_LIBRARY = 2,        /* М7: спасли библиотеку, а не учеников */
       GF_GROB = 4,           /* М6: Мамаша Гроб — союзница */
       GF_URGA = 8,           /* М10: с нами орки, а не эльфы */
       GF_LORENZ = 16,        /* М12: Лоренц прощён */
       GF_LETTER = 32,        /* нашли письмо Лоренца */
       GF_CAGE = 64, GF_COUNT = 128, GF_PIT = 256, GF_CASINO = 512, GF_EXAM = 1024, GF_PAPER = 2048, GF_WARNED = 4096, GF_COOKIE = 8192, GF_CHEAT = 16384 };
typedef struct {
    u16 magic; u8 ver, diff; u8 mission, talk; u16 flags; u16 gold; HeroSt hero[NHERO]; u8 ingr[12]; u8 dish[3], end; u32 recipes; u32 codex[2]; u8 bag[RL_BAG]; u8 quests, bonus; u16 kills, lost; u32 time; u8 contracts, heard; u8 brews, met; u8 stock[6]; u8 tale[2], fresh, rare; u16 sum;      /* tale — исходы баек, по два бита; fresh — о какой ещё не писала газета (номер + 1); rare — единственные реликвии в мешке */
} Save;
extern Save g; extern u8 g_slot;
int  save_ok(u8 slot, Save *out); void save_put(u8 slot); void save_get(u8 slot); void game_new(void); void opts_load(void); void opts_save(void);
/* ---------- экраны ---------- */
extern volatile u16 tv_off;              /* страница пишет сюда единицу, пока зритель не включил телевизор: звать к кнопке START ещё рано */
void logo_screen(void); u8 title_screen(void); void intro(void); void options_screen(void); int slot_screen(int load); int diff_screen(void); void skirmish(void);
void map_screen(u8 mission); void news_screen(u8 mission); void camp(void); void codex_screen(void); void result_screen(u8 mission); int defeat_screen(void); void ending(void); void credits(void);
void parade(void);                                            /* парад участников в финале */
void reel_show(u8 n);                                         /* кинохроника: показательный бой номер n */
void council(void); void tavern(void); extern u8 go_title;
u8 camp_pic(void); u16 camp_fx(void);                         /* костёр роты: своё место и свои люди в каждой главе */
typedef struct { const char *name, *text; u8 kind; u16 n, pay; } Contract; extern const Contract contracts[NMIS]; int contract_ok(u8 mission); extern u16 now_pay;
u8   cauldron(void); void market(void); void quest_run(u8 id);
u8   bag_n(u8 r); void bag_add(u8 r); void bag_del(u8 r);     /* мешок с реликвиями */
enum { TL_PIT, TL_CASINO, TL_EXAM, TL_PAPER, TL_VOTE, TL_COURT, TL_TRUCE, TL_TUESDAY, NTALE };
u8   tale_of(u8 id); u8 tale_now(void); void tale_ends(void); const char *tale_news(void);    /* исход байки 1..4 или 0 — ещё не было; какая ждёт в таверне; что с ними стало; строка в газету */
extern const char *const tale_name[NTALE];
void campaign(void); int has_camp(u8 mission);
/* ---------- кампания ---------- */
typedef struct { const char *place, *title, *line; u8 pt; const Battle *b; void (*brief)(void); void (*after)(void); } Mission;
extern const Mission missions[NMIS];
typedef struct { const char *head, *lead, *side_h, *side, *ad; u8 photo; } News;
typedef struct { u8 ichor, meat, bread; const char *what, *price; } Rate; extern const Rate rate_of[12]; extern const char *const ads[24];
const News *news_of(u8 mission);                              /* номер зависит от того, что вы натворили */
/* ---------- котёл ---------- */
typedef struct { const char *name, *eff; u8 a, b, c; s8 hp, dmg, spd; u8 what; } Dish;
enum { DW_NONE, DW_REGEN, DW_MANA, DW_XP, DW_COOL, DW_ICHOR, DW_EYE, DW_DEAD, DW_LATE, DW_MEN };
enum { BN_ICHOR = 1, BN_MEN = 2, BN_LATE = 4 };               /* куплено на один бой */
extern const Dish dishes[]; extern const u8 ndish; extern const char *const ingr_name[12]; extern const char *const ingr_hint[12];
void dish_name(const u8 *k, char *d); void dish_pre(void); void dish_apply(void);                   /* в начале боя: съеденное и купленное действует */
extern u8 fed;                                                /* 1 — идёт бой похода, котёл и рынок в силе */
#endif
