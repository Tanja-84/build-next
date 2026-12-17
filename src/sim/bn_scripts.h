/*
 * bn_scripts.h — сценарии игры (ADR-0008, spec v2 §7 M6): описания врагов, оружия и предметов
 * на Lua и их хуки.
 *
 * Набор сценариев загружается в свою VM (src/script), регистрирует описания (bn.actor,
 * bn.weapon, bn.item) и «замораживается». Дальше симуляция только вызывает хуки: «мозг» врага
 * (think), «проснулся» (wake), «больно» (pain), «погиб» (die), выстрел оружия (fire), подбор
 * предмета (pickup). Своего состояния у сценариев нет — всё в данных движка (bn_actor,
 * bn_pgame), поэтому хэш симуляции, сохранения и lockstep работают как раньше.
 *
 * Сценарии — содержимое, как карта: симуляция держит указатель (bn_sim_state.scripts), в хэш
 * он не входит; одинаковость набора у всех участников сверяет bn_scripts_hash. По умолчанию —
 * встроенные сценарии game/scripts (*.lua; они вшиты в исполняемый файл и одинаковы на native и web).
 *
 * Документация для сценариста — docs/scripting.md.
 */
#ifndef BN_SCRIPTS_H
#define BN_SCRIPTS_H

#include <stddef.h>
#include <stdint.h>

#define BN_SCRIPT_NAME      24
#define BN_MAX_ENEMY_DEFS   64
#define BN_MAX_WEAPON_DEFS  12     /* = BN_WPN_MAX (bn_game.h) */
#define BN_MAX_ITEM_DEFS    64

typedef struct { const char *name; const char *src; size_t len; } bn_script_src;

/* Описание врага (bn.actor): данные для движка; решения — в хуках. */
typedef struct {
    char    name[BN_SCRIPT_NAME];
    int32_t pic;              /* спрайт с этим тайлом на карте — этот враг */
    int32_t health, radius, height, repeat;
    int32_t step;             /* высота ступеньки при ходьбе (Z-единицы) */
    int32_t lift;             /* на карте у пола — поднять на столько (летающие) */
    int32_t flies;            /* не падает, «на земле» не бывает */
    int32_t falls;            /* гибель: падает и взрывается; иначе — труп */
    int32_t machine;          /* M15.4: механизм — от попаданий искры, а не кровь */
    int32_t die_pic, die_count;
    int32_t snd_die;
    int     hook_think, hook_wake, hook_pain, hook_die;   /* ссылки VM, 0 — нет */
    int     hook_release;     /* DEVLOG #059: захват кончился (release(a, shoved): отбросили — true) */
    /* DEVLOG #060: рост для попадания (hit = { radius, head, head_radius, head_mult }): пули и чужие тела видят спрайт
     * высотой height (yrepeat = height/256) и радиусом hit_radius, рисуется он с rep; голова — верхние head Z не дальше
     * head_radius от оси, урон в неё ×head_mult/100 */
    int32_t hit, hit_radius, head, head_radius, head_mult;
    int32_t low;              /* DEVLOG #062: лежит (ползун): пинок по нему — втрое (сверху ногой), сбивает с ноги */
} bn_enemy_def;

/* M15 (ADR-0023): анимация «в руках» — подряд идущие тайлы pic … pic + n − 1. Кадр k начинается на тике
 * at[k] от начала (если at не задан — равномерно: at[k] = len · k / n); len — длина последовательности. */
#define BN_WANIM_FRAMES 32
typedef struct {
    int32_t pic, n, len;
    int16_t at[BN_WANIM_FRAMES];
} bn_wanim;
enum {
    BN_WA_IDLE = 0, BN_WA_IDLE_EMPTY, BN_WA_EQUIP, BN_WA_FIRE, BN_WA_FIRE2, BN_WA_FIRE3, BN_WA_FIRE_LAST,
    BN_WA_RELOAD, BN_WA_RELOAD_EMPTY, BN_WA_INSPECT,
    BN_WA_SHELL_START, BN_WA_SHELL_INSERT, BN_WA_SHELL_END, BN_WA_PUMP,      /* M15.8: заряжание по патрону */
    BN_WA_AIM_IN, BN_WA_AIM, BN_WA_AIM_FIRE,                                   /* DEVLOG #060: к глазу, у глаза, выстрел */
    BN_WA_HEAVY_WIND, BN_WA_HEAVY_HOLD, BN_WA_HEAVY, BN_WA_BLOCK_HIT,          /* DEVLOG #061: холодное оружие */
    BN_WA_COUNT
};
/* звуки действий по тикам: перезарядки, достать, выстрел (тики после выстрела: накачка, затвор), заряжание */
enum { BN_WS_RELOAD = 0, BN_WS_RELOAD_EMPTY, BN_WS_EQUIP, BN_WS_FIRE, BN_WS_SHELL_START, BN_WS_SHELL_INSERT,
       BN_WS_SHELL_END, BN_WS_PUMP, BN_WS_COUNT };
/* звук действия на тике действия (перезарядка: магазин вынут, вставлен, затвор) */
#define BN_WSND_MAX 6
typedef struct { int16_t tick; uint16_t snd; } bn_wsnd;

/* DEVLOG #061: удар холодным оружием (melee.light[k], melee.heavy): длина, окно удара (тики), с какого тика может
 * начаться следующий удар серии (open), дальность от глаз, полуугол конуса (BAM), урон, отброс цели (единиц в секунду),
 * сколько целей задевает */
typedef struct {
    int32_t len, hit_from, hit_to, open, range, cone, damage, push, targets;
} bn_blow;
#define BN_BLOWS_MAX 4

/* Описание оружия (bn.weapon): номер слота — порядок регистрации. */
typedef struct {
    char    name[BN_SCRIPT_NAME];  /* для HUD (латиница) */
    int32_t interval;         /* тиков между выстрелами */
    int32_t max_ammo;
    int32_t start_ammo;       /* ≥ 0 — есть с начала уровня с этим запасом; −1 — нет */
    int32_t view, view_fire;  /* тайлы «в руках»: покой и выстрел */
    int32_t fire_time;        /* сколько тиков после выстрела показывать view_fire */
    int32_t hide_empty;       /* без патронов в руках ничего нет (гранаты) */
    /* M15.2: магазин. mag > 0 — оружие стреляет из магазина; пустой — перезарядка (сама или по R) */
    int32_t mag;              /* патронов в магазине */
    int32_t chamber;          /* патрон в патроннике: тактическая перезарядка даёт mag + 1 */
    int32_t reload, reload_at;              /* тактическая: длина и тик, когда магазин вставлен */
    int32_t reload_empty, reload_empty_at;  /* пустого */
    int32_t inspect;          /* длина осмотра (0 — нет) */
    int32_t equip;            /* тиков, пока достаёт (0 — как раньше: пауза 12 тиков перед выстрелом) */
    /* M15.8: заряжание по одному патрону (shells): длины начала, вставки, конца; тик вставки, когда патрон в
     * магазине; накачка после заряжания пустого */
    int32_t shells;
    int32_t shell_start, shell_insert, shell_insert_at, shell_end, pump;
    /* M15.8: бросок с замахом (throw = { at, len }): огонь начинает действие, fire сценария — на тике at, после len —
     * достаёт следующую (equip), если есть */
    int32_t throw_at, throw_len;
    int32_t nsnd[BN_WS_COUNT];    /* звуки действий по тикам (BN_WS_*) */
    bn_wsnd snd[BN_WS_COUNT][BN_WSND_MAX];
    uint16_t snd_dry;         /* щелчок: огонь при пустом магазине */
    int32_t muzzle_x, muzzle_y;   /* M15.4: дуло на экране (виртуальные 320×200) — оттуда дымок после выстрелов; 0 — нет */
    bn_wanim anim[BN_WA_COUNT];   /* HUD; n = 0 — нет (вместо неё — view/view_fire) */
    int32_t body;             /* M15.7: как держит тело игрока (BN_BODY_*: «rifle», «pistol», «none») */
    /* DEVLOG #060: прицеливание (aim = { time, zoom, move, scope }): тиков к глазу (0 — не целится), приближение
     * ×zoom/100 (угол обзора приложения), шаг — move % от обычного, scope — оптика (приложение рисует прицел вместо
     * ствола) */
    int32_t aim_time, aim_zoom, aim_move, aim_scope;
    /* DEVLOG #061: холодное оружие (melee = { light = {удар, …}, heavy = удар, hold, wind, block, звуки }): патронов
     * не тратит; короткое нажатие огня — лёгкие удары серии по очереди (нажал во время удара — следующий с его open),
     * держать огонь hold тиков — замах (wind тиков), отпустил — тяжёлый удар; ПКМ (aim) — блок: урон спереди —
     * block % */
    int32_t melee, nblows;
    bn_blow blow[BN_BLOWS_MAX], heavy;
    int32_t hold, wind, block;
    uint16_t snd_swing, snd_heavy, snd_hit, snd_block;
    int     hook_fire;
} bn_weapon_def;
enum { BN_BODY_RIFLE = 0, BN_BODY_PISTOL, BN_BODY_NONE, BN_BODY_FAMILIES };

/* M15.7 (DEVLOG #059): тело игрока (bn.body) — кадры ROT5 от pic: семейства rifle, pistol, none подряд по family
 * номеров, в каждом — stand, move (move_frames поз), crouch, fire, air; пинок (kick) и гибель (die, die_count
 * кадров, один ракурс) — от pic. Нет описания — тело как раньше (BN_PIC_SENTRY, растянутое по росту). */
typedef struct {
    int32_t pic, family, repeat;
    int32_t stand, move, move_frames, crouch, fire, air;
    int32_t kick, die, die_count;
} bn_body_def;

/* M15.3: ближний бой (bn.melee) — пинок и толчок руками; один на набор сценариев. */
typedef struct {
    int32_t len;              /* длина действия, тиков */
    int32_t hit_from, hit_to; /* окно удара: первая цель в нём получает удар */
    int32_t range;            /* дальность от глаз, единиц XY */
    int32_t cone;             /* полуугол конуса (BAM) */
    int32_t damage;
    int32_t push;             /* скорость отбрасывания цели, единиц в секунду */
    int32_t cooldown;         /* тиков после конца до следующего */
    uint16_t snd_swing, snd_hit;
    bn_wanim anim;            /* HUD: нога или руки (оружие на это время уходит вниз) */
} bn_melee_def;
enum { BN_MELEE_KICK = 0, BN_MELEE_SHOVE, BN_MELEE_COUNT };

/* Описание предмета (bn.item). */
typedef struct {
    int32_t pic;
    int     hook_pickup;
} bn_item_def;

typedef struct bn_scripts bn_scripts;

/* Загрузить набор (по порядку) и заморозить. При ошибке — NULL и текст в err. */
bn_scripts *bn_scripts_load(const bn_script_src *src, int32_t n, char *err, size_t errlen);
void        bn_scripts_free(bn_scripts *sc);

/* Встроенные сценарии (game/scripts), загружаются при первом обращении. */
bn_scripts *bn_scripts_builtin(void);
/* Их исходники — чтобы собрать набор «встроенные + мод» (bn_scripts_load по порядку). */
const bn_script_src *bn_scripts_builtin_sources(int32_t *n);
/* Набор для новых симуляций (bn_game_init): заданный bn_scripts_set_active или встроенный. */
bn_scripts *bn_scripts_active(void);
void        bn_scripts_set_active(bn_scripts *sc);

int32_t              bn_scripts_enemy_count(const bn_scripts *sc);
const bn_enemy_def  *bn_scripts_enemy(const bn_scripts *sc, int32_t i);
int32_t              bn_scripts_enemy_by_pic(const bn_scripts *sc, int32_t pic);   /* −1 — нет */
int32_t              bn_scripts_weapon_count(const bn_scripts *sc);
const bn_weapon_def *bn_scripts_weapon(const bn_scripts *sc, int32_t slot);
/* M15.3: пинок и толчок (bn.melee); NULL — не описаны (сценарии без ближнего боя) */
const bn_melee_def  *bn_scripts_melee(const bn_scripts *sc, int32_t kind);
int32_t              bn_scripts_item_by_pic(const bn_scripts *sc, int32_t pic);    /* −1 — нет */
/* M15.7: тело игрока (bn.body); NULL — не описано */
const bn_body_def   *bn_scripts_body(const bn_scripts *sc);

/* Хэш исходников набора (сверка содержимого у участников сетевой игры). */
uint64_t    bn_scripts_hash(const bn_scripts *sc);
/* Окружение не изменилось с загрузки: 0; сценарий сохранил состояние: −1 (ADR-0008, п. 3). */
int         bn_scripts_check(bn_scripts *sc);
/* Ошибки хуков во время игры (детерминированы: одинаковы на всех платформах). */
uint32_t    bn_scripts_errors(const bn_scripts *sc);
const char *bn_scripts_last_error(const bn_scripts *sc);
/* Вывод print и ошибок сценариев (NULL — stdout). */
void        bn_scripts_set_log(bn_scripts *sc, void (*fn)(void *ud, const char *msg), void *ud);

#endif /* BN_SCRIPTS_H */
