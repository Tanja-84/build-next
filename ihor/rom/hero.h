/* hero.h — герои игрока: уровни, умения, реликвии; находки на карте; Опарыш. */
#ifndef HERO_H
#define HERO_H
#include "battle.h"
enum { HR_VELENA, HR_ZHMYH, HR_SELIE, HR_OZRIK, HR_URGA, HR_COUNT, NHERO };
typedef struct { u8 on, level; u16 xp; u8 relic[2]; } HeroSt;      /* хранится между миссиями */
extern HeroSt heroes[NHERO];
typedef struct { u8 unit, dead; u16 revive; u16 cd[3]; u8 cry, falls; s16 down; u8 help; } HeroBt;    /* в бою; down — лежит и ждёт, пока поднимут */
extern HeroBt herob[NHERO];
typedef struct { const char *name, *hint; u8 mana, icon; u16 cd; } Skill;
extern const Skill skills[NHERO][3];
enum { RL_NONE, RL_RING, RL_BOOTS, RL_HEART, RL_LENS, RL_FLASK, RL_CROWN, RL_TOOTH, RL_CLOAK, RL_COIN, RL_SPOON, RL_CLOCK, RL_BAG, RL_SEAL = RL_BAG, RL_ACORN, RL_BUTTON, RL_KEY, RL_COUNT };      /* с RL_BAG — единственные: их не купить, только заслужить в байке */
typedef struct { const char *name, *hint; s8 dmg, hp, speed, range, mana, regen; } Relic;
extern const Relic relics[RL_COUNT];
Unit *hero_place(u8 h, u16 cell);
s16  hero_maxhp(const Unit *u); u16 hero_speed(const Unit *u); u8 hero_dmg(const Unit *u); u8 hero_range(const Unit *u, u8 r);
void hero_xp(Unit *u, u16 xp); void hero_down(Unit *u);
int  hero_think(Unit *u);                    /* 1 — занят умением */
int  hero_skill(Unit *u, u8 k);              /* применить: 0 — нельзя */
u16  hero_need(u8 level);
void heroes_tick(void); void heroes_reset(void);
extern u8 hero_alone;                         /* помочь некому: упал — значит упал */
int hero_fall(Unit *u);                       /* 1 — упал, но ещё жив */
#define HERO_LIES(u) ((u)->hero && herob[(u)->hero - 1].down)
extern u8 hero_must;                          /* маска героев, чья гибель — провал */
int  relic_give(u8 r);                        /* отдать первому свободному герою */

enum { IT_NONE, IT_ICHOR, IT_HEAL, IT_RELIC, IT_MAP, IT_FOOD, IT_MEN, IT_STORY };
typedef struct { u16 cell; u8 kind, arg; } Item;
#define MAXITEM 16
extern Item items[MAXITEM];
void item_put(u16 cell, u8 kind, u8 arg); void pickup(Unit *u);
extern u8 item_story;                         /* номер сюжетной находки, которую только что подняли */
extern const char *const ingr_caps[12]; extern u8 ingr[12];                           /* запас ингредиентов */

void bark_of(u8 g, u8 k); void maggot_put(u16 cell); void maggot_rise(u16 cell); void maggot_tick(Unit *u); void maggot_noise(u16 cell); extern u8 maggot_on;
#endif
