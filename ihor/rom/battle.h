/* battle.h — бой: карта, бойцы, здания, снаряды, приказы. Время логики — кадр 1/60 с, бойцы думают через кадр. */
#ifndef BATTLE_H
#define BATTLE_H
#include "hw.h"
#include "assets.h"
#include "snd.h"

/* ---------- раскладка тайлов боя ---------- */
#define T_FONT   0            /* 88 */
#define T_FX     88           /* 95: курсоры, снаряды, полоски, тень, сетка */
#define T_UI     183          /* 36: плитки панели, начало */
#define T_SHROUD 219          /* 5 */
#define T_ICON   224          /* 8 значков по 9 */
#define T_TERR   296          /* 272 */
#define T_BLD    568          /* 320: здания по требованию */
#define T_BLD_N  320
#define T_S6     888          /* 29 ячеек по 6: кадры бойцов обрезаны по контуру */
#define T_S9     1062         /* 22 по 9 */
#define T_S16    1260         /* 17 по 16 */
#define T_MINI   1664         /* 64 + 12 запас: под неиспользуемыми рядами окна, 0..18 */
#define T_FREE2  1776         /* 16 */
#define T_FREE4  1948         /* 4: за таблицей строчной прокрутки */
#define T_PORT   1972         /* 36 */
#define T_FREE3  2008         /* 35 */
#define T_RAIL   2043         /* 4: плитки панели, хвост */
#define NS6  29
#define NS9  22
#define NS16 17
#define NSLOT (NS6 + NS9 + NS16)

/* ---------- карта ---------- */
#define MW 64
#define MCELLS 4096
#define CELL(x, y) ((u16)(((y) << 6) | (x)))
#define CX(c) ((c) & 63)
#define CY(c) ((c) >> 6)
extern u8 map_w, map_h, map_biome;
/* пять карт лежат подряд: вне боя это общий буфер на 20 КБ для экранов и распаковки */
extern u8 big_buf[MCELLS * 5];
#define m_ter  (big_buf)
#define m_unit (big_buf + MCELLS)
#define m_bld  (big_buf + MCELLS * 2)
#define m_fog  (big_buf + MCELLS * 3)
#define m_pass (big_buf + MCELLS * 4)
extern u8 m_dist[MCELLS] __attribute__((section(".bss.zhi")));
/* m_pass: кому клетка закрыта и что на ней */
enum { PB_FOOT = 0x80, PB_ELF = 0x40, PB_SHIP = 0x20, PB_SOFT = 0x10, PB_ICHOR = 8, PB_BUILD = 4, PB_BLD = 2, PB_HOVER = 1 };
/* m_bld: 0 пусто; 1..63 здание; +64 — его крыша над клеткой; 128+сторона — стена */
#define BC_OVER 0x40
#define BC_WALL 0x80
#define FOG_SEEN 0x80        /* разведано; младшие 7 бит — сколько глаз видит */
#define VISIBLE(c) (m_fog[c] & 0x7F)

void map_load(const u8 *cells, u8 w, u8 h, u8 biome);
void map_gfx_load(u8 biome);                   /* тайлы и палитра биома в VRAM; портит карты — звать до map_load */
void map_pass(u16 c);                          /* пересчитать проходимость клетки */
void ter_set(u16 c, u8 id);
void ichor_fix(u16 c);                         /* автотайл жилы вокруг клетки */
void fog_eye(u16 c, u8 r, s8 d); void fog_step(u16 from, u16 to, u8 r, u8 dir); void fog_shift(u16 from, u16 to, u8 r); void fog_reveal(u16 c, u8 r);
void map_dirty(s16 x0, s16 x1, s16 y);         /* перерисовать слой A в строке */
extern u8 rush;                                /* мир опаздывает: картине велено беречь время */
void map_view(void);                           /* подрисовать края прокрутки и грязные строки */
void map_redraw(void);                         /* вся видимая часть заново */
void mini_tick(void); void mini_show(void);
extern s16 cam_x, cam_y; extern u8 shake;
void cam_center(u16 c); void cam_clamp(void);

/* ---------- стороны ---------- */
enum { SD_NEUT, SD_ME, SD_E1, SD_E2, SD_E3, SD_ALLY, SD_WILD, SD_X, NSIDE };
enum { FC_DOGS, FC_EMP, FC_HORDE, FC_COURT, FC_COLL, FC_HIVE, FC_NEUT };
typedef struct {
    u8 fac, pal, foe, share;                   /* фракция, палитра, маска врагов, делится ли зрением с игроком */
    s32 ichor; u16 meat, cap;                  /* казна, занято мяса, лимит */
    u8 up_atk, up_arm, up_eco, alive;
    u16 nunit, nbld, kills, lost, razed; u8 ntype[12];
    u16 mined; u8 ai, handicap; u16 have; s8 b_hp, b_dmg, b_spd; u8 b_fl; /* съеденное: проценты и BFL_* */       /* have — какие здания уже работают (биты) */
} Side;
enum { BFL_REGEN = 1, BFL_MANA = 2, BFL_XP = 4, BFL_COOL = 8 };
extern Side side[NSIDE];
#define FOES(a, b) (side[a].foe & (1 << (b)))

/* ---------- бойцы ---------- */
enum { R_HARV, R_INF, R_RNG, R_MNT, R_HVY, R_SIEGE, R_CAST, R_FLY, R_SHIP };
enum { UF_FLY = 1, UF_SHIP = 2, UF_HERO = 4, UF_HARV = 8, UF_CAST = 16, UF_BEAST = 32, UF_NOATK = 64, UF_BIG = 128, UF_ELF = 256, UF_HOVER = 512, UF_ANTIAIR = 1024, UF_REGEN = 2048, UF_BOOM = 4096, UF_CIV = 8192, UF_UNDEAD = 16384 };
enum { W_BLADE, W_ARROW, W_SHELL, W_MAGIC, W_FIRE, W_SPORE };
enum { A_LIGHT, A_MED, A_HEAVY, A_BLD, A_AIR, A_SHIP };
enum { PJ_NONE, PJ_ARROW, PJ_AXE, PJ_BALL, PJ_ROCK, PJ_SPORE, PJ_FIRE, PJ_BOLT, PJ_SHOT, PJ_ZAP, PJ_BOMB };
enum { SP_NONE, SP_TONIC, SP_PREACH, SP_RAGE, SP_ROOTS, SP_FIREBALL, SP_MIND };
typedef struct {
    u8 role, fac; u16 fl; u16 hp; u8 arm, wpn, dmg, range, reload, sight, speed, meat, proj, spell; u16 cost, time; const char *name;
} UType;
extern const UType utype[];
enum { ACT_FREE, ACT_STAND, ACT_STEP, ACT_SWING, ACT_DYING, ACT_CORPSE, ACT_INSIDE };
enum { O_NONE, O_MOVE, O_AMOVE, O_ATTACK, O_HOLD, O_PATROL, O_HARVEST, O_RETURN, O_FOLLOW, O_SKILL };
enum { BF_RAGE = 1, BF_ROOT = 2, BF_SHIELD = 4, BF_CURSE = 8, BF_HIDE = 16, BF_BURN = 32, BF_TEMP = 64, BF_STUN = 128 };
#define MAXU 120
typedef struct {
    u8 type, side, act, order;
    s16 x, y;                                  /* 1/16 точки, середина тела */
    u16 cell, next;                            /* клетка и клетка, куда шагаем */
    u16 goal, home;
    s16 hp, maxhp;
    u8 dir, frame, timer, reload;
    u8 target, atgt, rank, xp;                 /* цель приказа, цель по обстановке */
    u8 pwait, pn, pi, stuck;                   /* путь: ждём поиска, шагов, пройдено, упёрлись */
    u8 path[16];                               /* по два шага в байте */
    u8 slot, load, hero, vis;                  /* ячейка кадра; груз; герой 1..; виден игроку */
    u16 key; s8 vx, vy;
    u8 buff, buft, sel, tick;                  /* состояния, их время, выделен */
    u8 tag, sight, flash, lazy;                /* метка сценария; lazy: 1 — без дела можно не думать, 2 — летун, 0 — думает всегда; +4 — ждёт перезарядки у цели */
} Unit;
extern Unit units[MAXU + 1];                   /* с 1; 0 — «никто» */
extern u16 unit_hi;                            /* последний занятый номер */
#define UTYPE(u) (&utype[(u)->type])
#define ALIVE(u) ((u)->act != ACT_FREE && (u)->act < ACT_DYING)
#define ONMAP(u) ((u)->act != ACT_FREE && (u)->act < ACT_DYING)
#define TB 128                                 /* цель-здание: 128 + номер */

Unit *unit_new(u8 type, u8 sd, u16 cell);
u16  unit_id(const Unit *u);
void unit_kill(Unit *u, int gore);
void unit_remove(Unit *u);
void unit_hurt(Unit *u, s16 dmg, u8 from);
void units_tick(void); void units_spots(void); extern u8 *flyers, fly_n;
void order(Unit *u, u8 o, u16 cell, u8 target);
void order_group(u8 sd, u8 o, u16 cell, u8 target);          /* всем выделенным */
void order_slot(Unit *u, u8 o, u16 cell, u16 *form);          /* отряду: цель общая, место в строю у каждого своё; form = радиус << 8 */
u16  free_near(u16 c, u8 mask, u8 r);                         /* свободная клетка рядом или 0xFFFF */
u8   scan_foe(const Unit *u, u8 r); u8 scan_from(u16 c, u8 sd, u8 r, int air);
u16  dist_cells(u16 a, u16 b);
u16  target_cell(u8 t, u16 from);                             /* ближайшая клетка цели; 0xFFFF — цели нет */
s16  roll_dmg(u8 sd, u8 dmg, u8 rank, u8 wpn, u8 arm);
void hit_target(u8 t, s16 dmg, u8 from); void splash(u16 c, u8 r, s16 dmg, u8 wpn, u8 sd, u8 from);
u8   pass_mask(const UType *t); u8 arm_of(const UType *t);
void unit_stats(Unit *u);
void target_clear(u8 t);                                      /* цель исчезла: снять со всех */
int  spell_cast(Unit *u, u8 spell, u16 cell, u8 target);
void unit_convert(Unit *u, u8 sd); void units_reset(void);
extern const s8 dir_x[8], dir_y[8]; extern const s16 dir_off[8];
u8   dir_to(s16 dx, s16 dy);

/* ---------- пути ---------- */
void path_reset(void);
void path_ask(Unit *u, u16 goal, u8 bld);
void path_idle(int late);                                     /* считать, пока луч не дошёл до низа */
void path_cancel(Unit *u);
u16  path_queue(void);

/* ---------- здания ---------- */
enum { BT_HQ, BT_MEAT, BT_BARR, BT_REF, BT_STAB, BT_WORK, BT_TOWER, BT_DOCK, BT_MAST, BT_ALTAR, BT_WALL,
       BT_HOUSE, BT_HUT, BT_MILL, BT_CHURCH, BT_CAGE, BT_TENT, BT_CRYPT, BT_OBELISK, BT_TOTEM, BT_WELL, BT_GALLOWS, BT_STATUE, BT_CARAVAN, BT_HEART, BT_COUNT };
typedef struct { u16 hp, cost, time; u8 w, h, ov, sight; u16 need; const char *name; const char *hint; } BType;
extern const BType btype[BT_COUNT];
#define MAXB 63
enum { BS_FREE, BS_BUILD, BS_WORK };
typedef struct {
    u8 type, side, state, x; u8 y, w, h, ov;
    s16 hp, maxhp; const u16 *map;
    u8 rows, gfx, reload, target;              /* построенные ряды тайлов, номер графики */
    u16 prog, need;                            /* стройка или производство */
    u8 queue[5], qn; u16 rally;
    u8 repair, flash, tag, busy;               /* busy: в воротах сборщик */
} Bld;
extern Bld blds[MAXB + 1]; extern u16 bld_hi; extern u8 blds_moved;       /* blds_moved — дом появился, пропал или сменил хозяина */
extern const char *const fac_name[7]; extern const char *const bname_fac[6][11];
int  bld_can(u8 sd, u8 type, u16 x, u16 y); int bld_airy(u8 type, u16 x, u16 y);
Bld *bld_new(u8 type, u8 sd, u16 x, u16 y, int ready);
int  bld_avail(u8 sd, u8 type);                               /* открыто ли по технологиям */
void bld_hurt(u8 b, s16 dmg, u8 from);
void bld_destroy(u8 b);
void blds_tick(void); void blds_reset(void);
int  wall_put(u8 sd, u16 c); void wall_hit(u16 c, s16 dmg);
int  bld_train(Bld *b, u8 ut);                                /* 0 — принято, иначе код отказа */
void bld_untrain(Bld *b); void blds_have(void);
u8   bld_units(const Bld *b, u8 *out);                        /* что умеет делать; число */
void bld_start(void);
u16  bld_near(u16 c, u8 sd, u8 type);                         /* ближайшее здание типа, 0 — нет */
extern u8 upg_prog;
extern u32 tech_mask;                                         /* что разрешено миссией: биты типов зданий и ролей */
#define TECH_ROLE(r) (1ul << (16 + (r)))
enum { NO_OK, NO_ICHOR, NO_MEAT, NO_QUEUE, NO_TECH, NO_PLACE, NO_FULL };
#define CAP_MAX 50                                            /* больше едоков не прокормит ни одна кухня (и ни один 68000) */
#define CAP_OF(s) ((s)->cap > CAP_MAX ? CAP_MAX : (s)->cap)
enum { UPG_ATK = 200, UPG_ARM, UPG_ECO };

/* ---------- картинка ---------- */
typedef struct { u16 fi; u8 sz, nw, na, nd, dirs; } UGfx;      /* fi — первый кадр в UNIT_FRM */
typedef struct { u16 at, size; s8 ox, oxf, oy; u8 nt; } UFrm;   /* кадр: плитка в UNIT_GFX, размер для VDP, сдвиги от бойца (oxf — отражённый), плиток */
#define FRM ((const UFrm *)(const void *)A16(UNIT_FRM))
extern const UGfx ugfx[UG_COUNT];
typedef struct { u32 off; u16 map, nt; u8 w, h, ov; } BGfx;
extern const BGfx bgfx[BG_COUNT];
void gfx_reset(void); void look_reset(void); extern u8 look_dirty;
extern u8 near_due;                                           /* 0 — список «кто рядом с экраном» собрать заново: кто-то появился или прыгнул */
extern u16 sd_at[NSIDE]; void sides_look(void);               /* палитра стороны на своём месте в слове плитки */
u16  gfx_frame(u16 gfx, u16 frame, u8 *slot);                 /* тайл в VRAM или 0 */
u16  bld_tiles(u8 gfx);                                       /* база тайлов здания (грузит по требованию) */
void bld_tiles_reset(void);
#define MAXFX 40
typedef struct { u8 gfx, frame, timer, rate; s16 x, y, z; u8 loops, slot, pal, own; } Fx;
extern Fx fxs[MAXFX];
Fx  *fx_new(u8 gfx, s16 px, s16 py, u8 rate, u8 loops);
void fx_cell(u8 gfx, u16 c, u8 rate);
#define MAXSHOT 32
typedef struct { u8 kind, ttl, total, wpn; s16 x, y, vx, vy; u16 cell; s16 dmg; u8 target, from, side, splash; } Shot;
extern Shot shots[MAXSHOT];
void shot_new(u8 kind, s16 px, s16 py, u8 target, u16 cell, s16 dmg, u8 wpn, u8 sd, u8 from, u8 spl);
void fx_tick(void);
void scene_draw(void);                                        /* спрайты кадра */

/* ---------- панель и управление ---------- */
void panel_init(void); void panel_tick(void); void panel_refresh(void); void panel_lost(void); void panel_restore(int lost); void panel_goals(void);
void ui_load(void);                                           /* плитки панели — в видеопамять */
void rail_box(u16 x0); void rail_top(u16 x0);                 /* золотая рамка вокруг слов: столбцы x0..39, ряды 19..27; одна верхняя рейка */
void rail_tag(u16 x0, u16 x, const char *t, u16 pal);         /* врезать в верхнюю рейку надпись */
void panel_side(u16 tile);                                    /* место мини-карты: одна плитка на всё, ряд над ним чёрный */
void msg(const char *s);                                      /* строка событий */
enum { PA_NONE, PA_MOVE, PA_AMOVE, PA_STOP, PA_HOLD, PA_PATROL, PA_SKILL, PA_SPELL, PA_BUILD, PA_TRAIN, PA_CANCEL, PA_REPAIR, PA_SELL, PA_RALLY, PA_PAGE, PA_HARVEST, PA_RETURN };
void tip(const char *s, u8 bld, u8 act, u8 arg);               /* подсказка новичку: здание и значок с этим действием мигают */
void tip_off(void); u8 icon_has(u8 act);
void msg_at(const char *s, u16 cell);
extern s16 cur_x, cur_y; extern u8 cur_kind, in_panel; extern u8 place_bt; extern u16 event_cell;
void ctrl_init(void); void ctrl_tick(void);
extern u8 sel_bld; extern u16 sel_n;
void sel_clear(void); void sel_add(Unit *u);
int  panel_click(s16 x, s16 y, int right);
void panel_key(u8 slot);
u8   cursor_over(void);                                       /* что под курсором: боец, 128+здание, 0 */
void cmd_target(u8 what);                                     /* следующий щелчок — цель команды */
extern u8 cmd_wait;

/* ---------- бой целиком ---------- */
enum { BR_RUN, BR_WIN, BR_LOSE, BR_QUIT, BR_RESTART };
typedef struct { u16 kills, lost, razed, mined, time; } BStat; extern BStat bstat;
void announce(u8 v); void run_quiet(u16 n); extern u16 band_y, band_h; extern const u16 uni_pal[16];
extern u8 b_result; extern u16 b_time; extern u32 b_frame; extern u8 b_pause;
typedef struct Battle Battle;
struct Battle {
    const void *_; u8 w, h, biome, music; u16 start; u8 fac[NSIDE]; u8 pal1, pal2, pal3; u32 tech; u16 ichor;
    void (*setup)(void); void (*script)(void); const char *title; const char *const *goals; u32 map_off;
};
u8   battle_run(const Battle *b);
extern const Battle *cur_battle;
extern u8 puppets, pup_t;                                            /* парад: бойцы — куклы, мир за них не думает, шагают все в ногу */
extern void (*reel_tick)(void);                               /* не NULL — идёт кинохроника (reel.c): мир живёт под слова диктора, панель занята ими, нажатие обрывает */
void ai_init(void); void ai_tick(void); void ai_alarm(u16 cell);
void ai_side(u8 sd, u16 first_wave, u16 period, u8 size);     /* отдать сторону ИИ: первая волна и период в секундах, размер волны */
void ai_cap(u8 sd, u8 n);                                    /* потолок войска стороны */
void ai_target(u8 sd, u16 cell);                              /* куда ходят волны, 0 — сам выбирает */
void ai_free(u8 sd, u8 sea);                                 /* схватка: разорённый покупает сборщика в долг; sea — воюет флотом и авиацией */
extern u8 difficulty;                                         /* 0 турист, 1 наёмник, 2 мясо */
extern const u16 team_ramp[7][3];

/* ---------- текст ---------- */
void font_load(u8 bg); extern u16 txt_blank, txt_font; void font_copy(u16 tile, u8 fg);
void txt8(u16 plane, u16 x, u16 y, const char *s, u16 pal);
void txt8n(u16 plane, u16 x, u16 y, const char *s, u16 pal, u16 width);
extern const char key_name[8][12]; const char *keyed(char *d, const char *s, u16 n);      /* «нажмите ^C» → «нажмите RB» */
char *fmt_u(char *d, u32 v); char *fmt_s(char *d, const char *s);
u16  slen(const char *s);
#endif
