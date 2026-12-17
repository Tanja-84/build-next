/*
 * bn_game.h — игровой слой симуляции (M5, spec v2 §3.5 и §7 M5): эффекторы и теги секторов,
 * аниматоры, актёры (враги, снаряды, эффекты, предметы), оружие и здоровье игроков, события
 * для звука и сообщений, интерполяция подвижного мира для рендера.
 *
 * Правила те же, что у всей симуляции (HANDBOOK §6, ADR-0002): целые числа, порядок обхода
 * детерминирован (индексы, списки статусов), случайность — только ГПСЧ симуляции. Всё, что
 * влияет на игру, входит в bn_game_hash; события и записи интерполяции — выход для
 * приложения, в хэш не входят и после тика пересоздаются.
 *
 * Смысл тегов (какой lotag что делает) описан в docs/formats/TAGS.md. Номера — свои, по
 * смыслу близки к Duke3D (BUILD-REFERENCE §7.5–7.6), чтобы человеку, знакомому с Build,
 * было легко; код и точное поведение — свои (ADR-0001).
 *
 * bn_game живёт внутри bn_sim_state (≈ 0,7 МБ): состояние держите в static или в куче.
 */
#ifndef BN_GAME_H
#define BN_GAME_H

#include <stdint.h>
#include "bn_input.h"
#include "world/bn_world.h"

struct bn_sim_state;

/* ---- статусы спрайтов (statnum), как списки Duke3D (BUILD-REFERENCE §7.2) ---- */
enum {
    BN_STAT_DECOR   = 0,     /* неподвижное и декоративное */
    BN_STAT_ACTOR   = 1,     /* бодрствующие враги */
    BN_STAT_SLEEP   = 2,     /* спящие враги: проверяются редко, просыпаются по cansee */
    BN_STAT_EFFECT  = 3,     /* маркеры эффекторов (BN_PIC_EFFECTOR) */
    BN_STAT_PROJ    = 4,     /* снаряды */
    BN_STAT_FX      = 5,     /* взрывы, искры, обломки — живут недолго */
    BN_STAT_ITEM    = 6,     /* предметы */
    BN_STAT_LOCATOR = 7,     /* точки маршрута поезда (BN_PIC_LOCATOR) */
    BN_STAT_PLAYER  = 10     /* тела игроков */
};

/* ---- эффекторы: спрайт BN_PIC_EFFECTOR, тип в lotag, связь и канал — hitag ---- */
enum {
    BN_SE_ROTATE = 0,        /* вращение сектора-острова вокруг SE 1 (или себя) */
    BN_SE_PIVOT = 1,         /* опорная точка SE 0 */
    BN_SE_QUAKE = 2,         /* землетрясение по каналу */
    BN_SE_LIGHT_SHOT = 3,    /* свет гаснет, когда разбит фонарь с тем же hitag */
    BN_SE_LIGHT_FLICKER = 4, /* мерцание */
    BN_SE_TRAIN = 6,         /* поезд: сектор-остров идёт по локаторам с тем же hitag */
    BN_SE_TELEPORT = 7,      /* телепорт; в секторах ST 1/2 — переход вода ↔ поверхность */
    BN_SE_AUTOCLOSE = 10,    /* автозакрытие двери или возврат лифта: задержка в extra (тики) */
    BN_SE_SWING = 11,        /* распашная дверь (ST 23): ось вращения, угол в xvel */
    BN_SE_LIGHT_SWITCH = 12, /* выключатель света по каналу */
    BN_SE_DEMOLISH = 13,     /* подрыв: взрыв рядом или канал открывают сектор */
    BN_SE_TRAIN_CAR = 14,    /* вагон: двигается вместе с поездом того же hitag */
    BN_SE_SLIDE = 15,        /* раздвижная дверь (ST 25): направление ang, ход xvel */
    BN_SE_TELE_EXIT = 23,    /* выход одностороннего телепорта */
    BN_SE_CONVEYOR = 24      /* конвейер: направление ang, скорость xvel (единиц/с) */
};

/* ---- теги секторов (lotag) ---- */
enum {
    BN_ST_WATER_SURFACE = 1, /* поверхность воды: присесть — нырнуть (с SE 7) */
    BN_ST_UNDERWATER = 2,    /* под водой (BN_LOTAG_WATER в bn_player.h) */
    BN_ST_TRANSPORT = 15,    /* транспортный лифт: USE внутри — в сектор ST 15 того же hitag */
    BN_ST_PLAT_DOWN = 16,    /* платформа: пол вниз до соседнего */
    BN_ST_PLAT_UP = 17,      /* платформа: пол вверх до соседнего */
    BN_ST_LIFT_DOWN = 18,    /* лифт: пол и потолок вместе вниз */
    BN_ST_LIFT_UP = 19,      /* лифт: пол и потолок вместе вверх */
    BN_ST_DOOR_UP = 20,      /* дверь: потолок поднимается */
    BN_ST_DOOR_DOWN = 21,    /* дверь: пол опускается */
    BN_ST_DOOR_SPLIT = 22,   /* дверь: потолок вверх, пол вниз */
    BN_ST_DOOR_SWING = 23,   /* распашная дверь (с SE 11) */
    BN_ST_DOOR_SLIDE = 25,   /* раздвижная дверь (с SE 15) */
    BN_ST_SOUND_FIRST = 10000, BN_ST_SOUND_LAST = 16382,   /* разовый звук lotag − 10000 */
    BN_ST_SECRET = 32767,    /* секрет */
    BN_ST_EXIT = -1          /* конец уровня */
};

/* lotag стены или спрайта-стены: выключатель (USE включает канал hitag) и кнопка выхода */
#define BN_WT_SWITCH 1
#define BN_WT_EXIT   2
/* sector.extra: какой ключ нужен, чтобы открыть дверь рукой */
#define BN_KEY_RED   1u
#define BN_KEY_BLUE  2u
#define BN_DOOR_SWITCH_ONLY 256    /* sector.extra: рукой не открыть, только выключателем (канал) */

/* ---- кнопки (продолжение BN_BTN_* из bn_player.h) ---- */
#define BN_BTN_WEAPON1  (1u << 6)
#define BN_BTN_WEAPON2  (1u << 7)
#define BN_BTN_WEAPON3  (1u << 8)
#define BN_BTN_WEAPON_NEXT (1u << 9)
#define BN_BTN_RELOAD   (1u << 10)   /* M15.2: перезарядить (магазин полон — осмотреть оружие) */
#define BN_BTN_KICK     (1u << 11)   /* M15.3: пинок ногой */
/* M15.8 (DEVLOG #058): слоты 4…9 — стволы пака ROOFRUN (клавиши 4…9); BN_BTN_WEAPON1 << k — слот k */
#define BN_BTN_WEAPON4  (1u << 12)
#define BN_BTN_WEAPON5  (1u << 13)
#define BN_BTN_WEAPON6  (1u << 14)
#define BN_BTN_WEAPON7  (1u << 15)
#define BN_BTN_WEAPON8  (1u << 16)
#define BN_BTN_WEAPON9  (1u << 17)
#define BN_BTN_AIM      (1u << 18)   /* DEVLOG #060: прицеливание (ПКМ): у оружия с aim — к глазу, у снайперской — оптика */
#define BN_BTN_MELEE    (1u << 19)   /* DEVLOG #061: холодное оружие (V): мачете → топор → ствол, что был в руках */

/* ---- оружие: описывают сценарии (bn.weapon), слот — порядок описания (M6) ---- */
#define BN_WPN_MAX 12      /* M15.8: 8 → 12 (три своих и шесть стволов пака, запас) */
enum { BN_WPN_PISTOL = 0, BN_WPN_LAUNCHER = 1, BN_WPN_GRENADE = 2 };   /* слоты встроенных сценариев */

/* ---- события (выход для приложения: звук, сообщения, оформление) ---- */
enum { BN_EV_SOUND = 1, BN_EV_MESSAGE = 2, BN_EV_FX = 3 };
/* M15.4: BN_EV_FX — что случилось для оформления (частицы, следы рисует приложение; на симуляцию не влияет) */
enum { BN_FX_BULLET = 1,      /* пуля попала: материал, точка, поверхность, направление выстрела */
       BN_FX_MELEE,           /* удар ногой или рукой достал тело: where — 0 пинок, 1 толчок */
       BN_FX_DEATH,           /* враг погиб: точка — ноги, направление — от убийцы */
       BN_FX_EXPLOSION,       /* M15.8: взрыв — точка, where — сектор, vz — радиус */
       BN_FX_HEADSHOT };      /* DEVLOG #060: пуля в голову — как BN_FX_BULLET, крови больше */
/* материал попадания (из тайла поверхности или вида тела) */
enum { BN_MAT_CONCRETE = 0, BN_MAT_BRICK, BN_MAT_TILE, BN_MAT_DIRT, BN_MAT_METAL, BN_MAT_WOOD, BN_MAT_GLASS,
       BN_MAT_FLESH, BN_MAT_WATER, BN_MAT_COUNT };
enum { BN_SURF_NONE = 0, BN_SURF_WALL, BN_SURF_FLOOR, BN_SURF_CEIL, BN_SURF_SPRITE };
typedef struct {
    uint16_t type, id;       /* BN_EV_*, номер звука (bn_sounds.h), сообщения или BN_FX_* */
    int32_t  x, y, z;        /* где (звук, попадание) */
    int32_t  sprite;         /* источник (−1) — звук «следует» за ним; у BN_EV_FX — тело-цель */
    int32_t  player;         /* кому (сообщение), −1 — всем */
    /* BN_EV_FX */
    uint8_t  mat, surf;      /* BN_MAT_*, BN_SURF_* */
    uint32_t ang;            /* направление выстрела или удара (bn_angle) */
    int32_t  vz;             /* его наклон: Z на 16384 по XY (как у луча) */
    int32_t  where;          /* стена (BN_SURF_WALL) или сектор (пол, потолок); у BN_FX_MELEE — вид удара */
} bn_event;

/* ---- лимиты ---- */
#define BN_GAME_MAX_ACTORS  2048
#define BN_GAME_MAX_FX       512
#define BN_GAME_MAX_ANIMS    256
#define BN_GAME_MAX_MVERTS  8192
#define BN_GAME_MAX_MSECT   1024
#define BN_GAME_MAX_EVENTS   256
#define BN_GAME_MAX_LERP    8192

/* ---- состояния врагов (в сценариях — bn.state.*) ---- */
enum { BN_ES_SLEEP = 0, BN_ES_CHASE, BN_ES_ATTACK, BN_ES_PAIN, BN_ES_DYING };

/* ---- актёр: игровое состояние спрайта (враг, снаряд, эффект, предмет, тело игрока) ---- */
typedef struct {
    int32_t  sprite;          /* −1 — слот свободен */
    uint8_t  kind;            /* BN_ACT_* (bn_actors.h) */
    uint8_t  state;
    uint16_t flags;
    int32_t  health;
    int32_t  timer, timer2;
    int32_t  owner;           /* кто выпустил (спрайт), −1 */
    int32_t  target;          /* игрок-цель, −1 */
    int64_t  x_q8, y_q8, z_q8;
    int64_t  vx_q8, vy_q8, vz_q8;
    uint32_t born;            /* тик появления */
    int32_t  gx, gy;          /* куда идёт (враг: где последний раз видел цель) */
    int32_t  cooldown;        /* до следующей атаки, тиков */
    int32_t  unseen;          /* тиков без прямой видимости цели */
    int32_t  wander, wander_ang;   /* обход препятствия: тиков и направление (BAM) */
    int32_t  timer3, mode;    /* DEVLOG #059: свободные поля сценария (рывок, бег, «отброшен» и т. п.) */
} bn_actor;

/* ---- действия с оружием в руках (M15, ADR-0023): bn_pgame.action (BN_HA_*) ---- */
enum {
    BN_HA_NONE = 0,
    BN_HA_EQUIP,            /* достаёт оружие (bn.weapon.equip тиков) */
    BN_HA_RELOAD,           /* тактическая перезарядка: в магазине ещё были патроны */
    BN_HA_RELOAD_EMPTY,     /* перезарядка пустого: затвор на задержке, после — досылает */
    BN_HA_INSPECT,          /* осмотр (R при полном магазине) */
    BN_HA_KICK,             /* пинок ногой (F) */
    BN_HA_SHOVE,            /* толчок руками: огонь, когда патронов нет совсем */
    /* M15.8: заряжание по одному патрону (дробовик): начало, вставка (повторяется на каждый патрон), конец;
     * накачка — дослать патрон после заряжания пустого */
    BN_HA_SHELL_START,
    BN_HA_SHELL_INSERT,
    BN_HA_SHELL_END,
    BN_HA_PUMP,
    BN_HA_THROW,            /* M15.8: бросок (граната): снаряд — на тике throw_at, после — достаёт следующую */
    /* DEVLOG #061: холодное оружие (bn.weapon.melee): лёгкий удар серии (pg->combo — какой), замах тяжёлого,
     * держит замах (огонь не отпущен), тяжёлый удар, удар пришёлся в блок */
    BN_HA_SWING,
    BN_HA_WIND,
    BN_HA_HOLD,
    BN_HA_HEAVY,
    BN_HA_BLOCK_HIT
};

/* ---- игровое состояние игрока (движение — в bn_player) ---- */
typedef struct {
    int32_t  health, armor;
    int32_t  ammo[BN_WPN_MAX];   /* всего патронов (у оружия с магазином — вместе с магазином) */
    int32_t  mag[BN_WPN_MAX];    /* M15.2: из них в магазине (и в патроннике); у оружия без магазина — 0 */
    uint32_t weapons;         /* маска 1 << BN_WPN_* */
    int32_t  weapon;          /* в руках */
    int32_t  fire_timer;      /* > 0 — перезарядка */
    int32_t  fire_anim;       /* > 0 — кадр выстрела (HUD) */
    int32_t  action;          /* M15: BN_HA_* — что делают руки */
    int32_t  action_t;        /* тиков с начала действия */
    int32_t  shot_t;          /* тиков после последнего выстрела (до 255; HUD: кадры выстрела) */
    int32_t  shots;           /* выстрелов из этого оружия (HUD: вариант отдачи) */
    int32_t  melee_hit;       /* удар этого действия уже пришёлся (пинок и толчок бьют один раз) */
    int32_t  shell_stop;      /* M15.8: огонь во время заряжания — дозарядить этот патрон и закончить */
    int32_t  shell_pump;      /* M15.8: заряжали пустое — в конце накачка */
    uint32_t keys;            /* BN_KEY_* */
    int32_t  dead;            /* тиков после смерти, 0 — жив */
    int32_t  hurt, bonus;     /* вспышки экрана: урон, подбор (тики) */
    int32_t  quake;           /* тряска камеры (тики) */
    int32_t  last_sector;     /* сектор на прошлом тике (события «вошёл») */
    int32_t  tp_lock;         /* сектор телепорта, в который только что попал (−1) */
    int32_t  swim, swim_t;    /* вода SE 7: BN_SWIM_* и тики (effects.c, DEVLOG #050) */
    int32_t  kills, secrets;
    uint32_t prev_buttons;
    /* DEVLOG #059: захват (зомби держит и кусает; отбиться — E, огонь или пинок, как GrabStruggle пака) */
    int32_t  grab_by;         /* актёр + 1, который держит; 0 — свободен */
    int32_t  grab_spr;        /* его спрайт (сверка: слот актёра мог освободиться) */
    int32_t  grab_t;          /* тиков захвата */
    int32_t  grab_need, grab_prog;   /* сколько толчков нужно и сколько набрано, Q8 (набранное тает) */
    int32_t  grab_bite;       /* урон укуса */
    int32_t  grab_push;       /* тиков с последнего толчка (HUD: руки отталкивают), до 255 */
    uint32_t grab_free;       /* тик, с которого можно схватить снова */
    int32_t  aim_t;           /* DEVLOG #060: прицеливание, тики к глазу (0 — от бедра, aim.time — у глаза) */
    /* DEVLOG #061: холодное оружие. hold_t — тиков огонь держат (дольше melee.hold — тяжёлый); combo — удар серии (0…);
     * queued — 1: нажал во время удара — следующий удар серии с его open, 2: отпустил на замахе — тяжёлый сразу после;
     * gun — оружие до холодного + 1 (V возвращает его), 0 — нет */
    int32_t  hold_t, combo, queued, gun;
    /* DEVLOG #062: захват за ногу (ползун, LegGrab пака): 1 — держит ногу, а не плечи: игрок ходит втрое медленнее,
     * без бега и прыжка, оружие и пинок — его; вырваться — пинок или удар посильнее */
    int32_t  grab_leg;
} bn_pgame;

/* ---- эффект: дверь, лифт, свет, вращение, поезд… ---- */
typedef struct {
    uint8_t  type;            /* BN_FX_* (game_internal.h) */
    uint8_t  state;
    uint16_t flags;
    int16_t  channel;         /* hitag */
    int16_t  key;             /* нужный ключ (двери) */
    int32_t  switch_only;     /* дверь открывает только канал */
    int32_t  sector;
    int32_t  sprite;          /* SE-спрайт или −1 */
    int32_t  timer, delay, speed;
    int32_t  p0, p1, p2, p3;  /* параметры типа (высоты дверей, яркость, радиус…) */
    int32_t  pos, goal;       /* положение и цель (угол BAM, сдвиг) */
    int32_t  pivot_x, pivot_y;
    int32_t  dir_x, dir_y;    /* направление сдвига, Q14 */
    int32_t  vfirst, vcount;  /* вершины в mverts */
    int32_t  sfirst, scount;  /* затронутые секторы в msect */
    int32_t  link;            /* партнёр (телепорт), следующий вагон (поезд), −1 */
    int32_t  dx, dy;          /* сдвиг поезда или двери от исходного положения */
} bn_fx;

/* аниматор (как animateptr Build): плоскость сектора к цели со скоростью */
typedef struct {
    int32_t  sector;          /* −1 — свободен */
    int32_t  plane;           /* 0 — потолок, 1 — пол */
    int32_t  goal, vel;       /* Z-единицы, vel > 0 за тик */
    int32_t  fx;              /* владелец (−1) */
} bn_anim;

/* стена, которую двигает эффект: исходная позиция её начальной точки */
typedef struct { int32_t wall; bn_coord x0, y0; } bn_mvert;

/* запись интерполяции: значение поля мира на начало тика */
typedef struct { uint8_t kind; int32_t index; int32_t old; } bn_lerp;

typedef struct {
    int32_t   active;                          /* мир подключён */
    uint32_t  tick;                            /* копия s->tick на время тика */
    bn_pgame  pl[BN_MAX_PLAYERS];
    int16_t   actor_of[BN_MAXSPRITES];         /* спрайт → актёр, −1 */
    bn_actor  actors[BN_GAME_MAX_ACTORS];
    int32_t   nactors_hi;                      /* 1 + наибольший занятый слот */
    int32_t   nfx;
    bn_fx     fx[BN_GAME_MAX_FX];
    bn_anim   anims[BN_GAME_MAX_ANIMS];
    int32_t   nmverts;
    bn_mvert  mverts[BN_GAME_MAX_MVERTS];
    int32_t   nmsect;
    int32_t   msect[BN_GAME_MAX_MSECT];
    int8_t    wall_shade0[BN_MAXWALLS];        /* исходные тени (свет) */
    int8_t    sect_shade0[BN_MAXSECTORS][2];   /* потолок, пол */
    int32_t   kills_total, secrets_total;
    uint32_t  level_done;                      /* тик завершения уровня, 0 — нет */
    int32_t   restart;                         /* 1 — игрок мёртв и просит перезапуск уровня */
    uint32_t  overflow;                        /* счётчик отказов из-за лимитов (диагностика) */

    /* ---- выход тика, не входит в хэш ---- */
    int32_t   nevents;
    bn_event  events[BN_GAME_MAX_EVENTS];
    int32_t   nlerp;
    bn_lerp   lerp[BN_GAME_MAX_LERP];
    int32_t   lerp_cur[BN_GAME_MAX_LERP];      /* текущие значения на время подмены */
    int32_t   lerp_applied;
    /* M15.7 (DEVLOG #059): вид тел игроков (bn.body). Размер спрайта тела — для столкновений и попаданий (repeat
     * под тайл 64, как у всех спрайтов симуляции); кадры героя — тайлы 128, им нужен свой repeat: lerp_apply
     * ставит body_rep на время кадра, lerp_restore возвращает. body_spr — спрайт тела + 1 (0 — нет). */
    int32_t   body_spr[BN_MAX_PLAYERS];
    int32_t   body_rep;
    uint8_t   body_keep[BN_MAX_PLAYERS][2];
    /* DEVLOG #060: враги с ростом для попадания (bn.actor{ hit = … }): yrepeat живого спрайта — по высоте тела (тайл 64:
     * столкновения и пули), а кадры (тайлы 128) рисуются с xrepeat — lerp_apply подменяет yrepeat на время кадра,
     * прежний — в act_keep[актёр] (0 — не подменён) */
    uint8_t   act_keep[BN_GAME_MAX_ACTORS];
} bn_game;

/* ---- жизненный цикл (вызывает bn_sim) ---- */
void     bn_game_reset(bn_game *g);
/* После bn_sim_attach_world: разобрать теги карты, создать эффекты, актёров и тела игроков. */
void     bn_game_init(struct bn_sim_state *s);
/* Тик мира: игроки, эффекты, актёры, снаряды. */
void     bn_game_tick(struct bn_sim_state *s, const bn_input inputs[BN_MAX_PLAYERS]);
uint64_t bn_game_hash(uint64_t h, const bn_game *g);

/* Актёр — враг (вид из описания в сценариях, bn_scripts_enemy). */
int      bn_game_is_enemy(const bn_actor *a);
/* Номер описания врага (bn_scripts_enemy), −1 — не враг (или уже труп). */
int32_t  bn_game_enemy_def(const bn_actor *a);

/* Включить канал (выключатель, триггер): все эффекты и двери с hitag == channel. */
void     bn_game_activate(struct bn_sim_state *s, int32_t channel, int32_t player);
/* «Использовать» сектор (дверь, лифт) от имени игрока: ключи проверяются. 1 — сработало. */
int      bn_game_operate_sector(struct bn_sim_state *s, int32_t sector, int32_t player);

/* ---- для рендера: мир между тиками (alpha Q16) и обратно ---- */
void     bn_game_lerp_apply(bn_game *g, bn_world *w, int32_t alpha_q16);
void     bn_game_lerp_restore(bn_game *g, bn_world *w);

#endif /* BN_GAME_H */
