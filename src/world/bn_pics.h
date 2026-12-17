/*
 * bn_pics.h — номера тайлов (picnum): контракт между картами, игрой (src/sim) и рендером.
 *
 * Карты ссылаются на тайлы по номеру, игра узнаёт по номеру тип объекта (враг, предмет,
 * эффектор) и выбирает кадры анимации, рендер рисует тайл с этим номером. Поэтому номера
 * закреплены: новые — только в конец, старые не переиспользуются (HANDBOOK §7.1).
 *
 * До своего художественного набора (M6, контент-пайплайн) все тайлы генерируются
 * процедурно (render/sw8/sw8_tiles.c). Тайл с флагом ROT5 и следующие 4 — кадры
 * «8 направлений» (анфас … спина), номер блока — первый из пяти.
 */
#ifndef BN_PICS_H
#define BN_PICS_H

enum {
    /* M2–M3: текстуры и спрайты тестового набора */
    BN_PIC_BRICK = 0, BN_PIC_FLOOR_TILE = 1, BN_PIC_CEIL_PANEL = 2, BN_PIC_MOSS = 3,
    BN_PIC_SKY = 4,                 /* панорама 256×128 */
    BN_PIC_CONCRETE = 5, BN_PIC_PLANKS = 6, BN_PIC_METAL = 7, BN_PIC_TEST_F = 8,
    BN_PIC_GRATE = 9,               /* решётка: маскированная стена с дырами */
    BN_PIC_GLASS = 10,              /* стекло: для прозрачной маскированной стены */
    BN_PIC_MIRROR = 11,             /* зеркало (BN_TILE_MIRROR) */
    BN_PIC_POSTER = 12,             /* плакат: спрайт-стена */
    BN_PIC_RUG = 13,                /* коврик: спрайт-пол */
    BN_PIC_LAMP = 14,               /* фонарь 32×64, светящаяся лампа (M5: разбивается выстрелом) */
    BN_PIC_BARREL = 15,             /* бочка 32×64 */
    BN_PIC_SENTRY = 16,             /* «часовой»: 16..20 — 5 кадров на 8 направлений (ROT5) */
    BN_PIC_TREE = 21,               /* дерево 64×128 */
    BN_PIC_CROSSHAIR = 22,          /* прицел 16×16 (HUD) */
    BN_PIC_VIEWSCREEN = 23,         /* экран 128×128: сюда рисует камера (M3) */
    BN_PIC_HUD_PANEL = 24,          /* панель HUD 128×32 */

    /* M5: маркеры и интерактивный мир (docs/formats/TAGS.md) */
    BN_PIC_EFFECTOR = 25,           /* маркер эффектора (lotag — тип SE); в игре невидим */
    BN_PIC_LOCATOR = 26,            /* маркер точки маршрута поезда; в игре невидим */
    BN_PIC_SWITCH_OFF = 27,         /* выключатель на стене: выкл. / вкл. (номер + 1) */
    BN_PIC_SWITCH_ON = 28,
    BN_PIC_DOOR = 29,               /* дверная панель */
    BN_PIC_DOOR_RED = 30,           /* дверь под красный ключ */
    BN_PIC_DOOR_BLUE = 31,          /* дверь под синий ключ */
    BN_PIC_CRACK = 32,              /* треснувшая стена (SE 13: подрыв) */
    BN_PIC_RUBBLE = 33,             /* разрушенная стена после подрыва */
    BN_PIC_WATER = 34,              /* поверхность воды */
    BN_PIC_CONVEYOR = 35,           /* лента конвейера */
    BN_PIC_TELEPAD = 36,            /* площадка телепорта */
    BN_PIC_EXIT = 37,               /* табличка и кнопка выхода */
    BN_PIC_LAMP_BROKEN = 38,        /* разбитый фонарь */
    BN_PIC_HAZARD = 39,             /* жёлто-чёрные полосы (края лифтов) */

    /* M5: враги (ROT5 — блок из 5 кадров) */
    BN_PIC_TROOPER_WALK_A = 40,     /* «пехотинец»: шаг, фаза A (ROT5) */
    BN_PIC_TROOPER_WALK_B = 45,     /* шаг, фаза B (ROT5) */
    BN_PIC_TROOPER_FIRE = 50,       /* выстрел (ROT5) */
    BN_PIC_TROOPER_PAIN = 55,       /* боль (один кадр) */
    BN_PIC_TROOPER_DIE = 56,        /* смерть: 56..59 */
    BN_PIC_DRONE = 60,              /* «дрон»: полёт (ROT5) */
    BN_PIC_DRONE_FIRE = 65,         /* выстрел (ROT5) */
    BN_PIC_DRONE_DIE = 70,          /* смерть: 70..72 */

    /* M5: снаряды и эффекты */
    BN_PIC_PUFF = 73,               /* искры от пули */
    BN_PIC_ROCKET = 74,
    BN_PIC_PLASMA = 75,             /* сгусток дрона */
    BN_PIC_GRENADE = 76,
    BN_PIC_EXPLOSION = 77,          /* взрыв: 77..80 */
    BN_PIC_DEBRIS = 81,             /* обломок */

    /* M5: предметы */
    BN_PIC_HEALTH = 82,             /* аптечка малая */
    BN_PIC_MEDKIT = 83,             /* аптечка большая */
    BN_PIC_ARMOR = 84,
    BN_PIC_AMMO_PISTOL = 85,
    BN_PIC_AMMO_ROCKETS = 86,
    BN_PIC_AMMO_GRENADES = 87,
    BN_PIC_WEAPON_LAUNCHER = 88,    /* ракетница */
    BN_PIC_WEAPON_GRENADES = 89,    /* ящик гранат (даёт оружие) */
    BN_PIC_KEY_RED = 90,
    BN_PIC_KEY_BLUE = 91,

    /* M5: оружие в руках (HUD): покой и выстрел */
    BN_PIC_VIEW_PISTOL = 92,
    BN_PIC_VIEW_PISTOL_FIRE = 93,
    BN_PIC_VIEW_LAUNCHER = 94,
    BN_PIC_VIEW_LAUNCHER_FIRE = 95,
    BN_PIC_VIEW_GRENADE = 96,
    BN_PIC_VIEW_GRENADE_THROW = 97,

    /* DEVLOG #054: портал над площадкой телепорта — спрайт-пол, полупрозрачный, кадры 98..101
     * (сходящиеся к центру разряды); кадр меняет игра (effects.c) */
    BN_PIC_PORTAL = 98,

    BN_PIC_COUNT = 102,

    /* M15 (ADR-0023): пак автора ROOFRUN — только в пакете контента (game/content/roofrun.tiles); встроенного
     * процедурного арта у этих номеров нет (без контента HUD рисует VIEW_*, враги — свои кадры) */
    /* (с 2048: 1000… заняты модом-примером «Шагоход», моды берут номера от 1000) */
    BN_PIC_HUD_PISTOL = 2048,       /* пистолет в руках: 137 кадров, раскладка — game/scripts/weapons.lua */
    BN_PIC_HUD_KICK = 2192,         /* пинок: 12 кадров ноги */
    BN_PIC_HUD_SHOVE = 2208,        /* толчок руками: 9 кадров */
    BN_PIC_ZOMBIE = 2304,           /* зомби: кадры ROT5, раскладка — game/scripts/enemies.lua */

    /* M15.4: оформление попаданий и крови (src/fx/wfx.c; кадры — game/content/src/roofrun/rr_fx.py). Материалы —
     * в порядке BN_MAT_* (bn_game.h): бетон, кирпич, плитка, грунт, металл, дерево, стекло, плоть */
    BN_PIC_FX_DUST = 2400,          /* пыль попадания: 4 оттенка (серый, кирпичный, светлый, бурый) × 6 кадров */
    BN_PIC_FX_CHIP = 2424,          /* осколки: 8 материалов × 4 */
    BN_PIC_FX_SPARK = 2456,         /* искры: 4 (светятся) */
    BN_PIC_FX_GLINT = 2460,         /* блик-звезда на металле и стекле: 3 кадра (светятся) */
    BN_PIC_FX_HOLE = 2464,          /* след пули: 8 материалов × 2 */
    BN_PIC_FX_SPLASH = 2480,        /* брызги крови: 4 варианта × 4 кадра */
    BN_PIC_FX_JET = 2496,           /* струи крови: 8 (голова слева, хвост вправо) */
    BN_PIC_FX_DROP = 2504,          /* капли: 8 */
    BN_PIC_FX_CHUNK = 2512,         /* ошмётки: 16 */
    BN_PIC_FX_BLOOD = 2528,         /* пятна крови: 4 больших (лужи, брызги на стене) + 4 малых (капли) */
    BN_PIC_FX_WATER = 2536,         /* всплеск воды: 4 кадра */
    BN_PIC_FX_GUNSMOKE = 2544,      /* дымок из ствола (HUD): 8 кадров */
    BN_PIC_FX_END = 2552,

    /* M15.8 (DEVLOG #058): стволы пака в руках (по 96 номеров; раскладка — game/scripts/weapons.lua, кадры —
     * game/content/src/roofrun/rr_guns.py, rr_gtiles.py), граната в руках, предметы на карте, взрыв и копоть */
    BN_PIC_HUD_SMG = 2560,          /* VX-9 */
    BN_PIC_HUD_AR = 2656,           /* GRD-7 */
    BN_PIC_HUD_KR = 2752,           /* КР-47 */
    BN_PIC_HUD_SNIPER = 2848,       /* LONGSHOT */
    BN_PIC_HUD_P19 = 2944,          /* P-19 */
    BN_PIC_HUD_SHOTGUN = 3040,      /* BREACH-12 */
    BN_PIC_HUD_GRENADE = 3136,      /* граната пака: достать, бросок (до 64 кадров) */
    BN_PIC_ITEM_SHOTGUN = 3200,     /* стволы на карте: SHOTGUN, SMG, AR, KR, SNIPER, P19 (3200…3205) */
    BN_PIC_ITEM_SMG = 3201,
    BN_PIC_ITEM_AR = 3202,
    BN_PIC_ITEM_KR = 3203,
    BN_PIC_ITEM_SNIPER = 3204,
    BN_PIC_ITEM_P19 = 3205,
    BN_PIC_AMMO_SHELLS = 3206,      /* патроны к ним (3206…3211) */
    BN_PIC_AMMO_SMG = 3207,
    BN_PIC_AMMO_AR = 3208,
    BN_PIC_AMMO_KR = 3209,
    BN_PIC_AMMO_SNIPER = 3210,
    BN_PIC_AMMO_P19 = 3211,
    BN_PIC_GUNS_END = 3212,
    /* M15.8: взрыв пака (rr_boom.py; огненный шар 77…80 — поверх базовых) — слой оформления (src/fx) */
    BN_PIC_FX_FIREBALL = 3216,      /* шар остывает в дым: 8 кадров */
    BN_PIC_FX_SMOKE = 3224,         /* клуб дыма растёт: 8 кадров */
    BN_PIC_FX_SCORCH = 3232,        /* копоть на полу: 4 */
    BN_PIC_FX2_END = 3236,

    /* DEVLOG #059: зомби пака с бегом и захватом (rr_zombie.py, rr_ztiles.py) — по 122 кадра: ходьба 30, удар 20, боль 5,
     * крик 5, гибель 7 (как у ZOMBIE), бег 30, захват 15, «отброшен» 10; у ZOMBIE (Office) бег, захват и «отброшен» —
     * в ZOMBIE_EXT. Раскладка — game/scripts/enemies.lua */
    BN_PIC_ZOMBIE_EXT = 3264,       /* Office: бег, захват, «отброшен» (55) */
    BN_PIC_ZOMBIE_RUNNER = 3328,    /* Paramedic: бегун */
    BN_PIC_ZOMBIE_SPRINTER = 3456,  /* YoungWoman: бегунья (рывками, руки вразлёт) */
    BN_PIC_ZOMBIE_SOLDIER = 3584,   /* Soldier: идёт, заметив — бежит; крепкий */
    BN_PIC_ZOMBIE_BRUTE = 3712,     /* Brute: тяжёлый, бросается в рывки, бьёт сверху */
    /* M15.7 (DEVLOG #059): герой пака — тело игрока (зеркало, другие игроки): rr_hero.py, rr_htiles.py; раскладка —
     * bn.body в game/scripts/weapons.lua */
    BN_PIC_HERO = 3840,
    BN_PIC_HERO_END = 4002,
    /* DEVLOG #061: мачете и пожарный топор на карте (rr_melee.py --item, rr_items.py) */
    BN_PIC_ITEM_MACHETE = 4002,
    BN_PIC_ITEM_AXE = 4003,
    BN_PIC_MELEE_ITEMS_END = 4004,
    /* DEVLOG #062: ползун (OldWoman пака; rr_zombie.py, rr_ztiles.py): ползёт 30 (6 поз × 5 ракурсов), хватает за ногу 15,
     * кусает 15, гибель 5 (один ракурс) — раскладка в game/scripts/enemies.lua */
    BN_PIC_ZOMBIE_CRAWLER = 4004,
    BN_PIC_ZOMBIE_CRAWLER_END = 4069,
    /* DEVLOG #060: прицеливание — кадры HUD «к глазу» (4), «у глаза» (4), «выстрел у глаза» (8…17); номера за 4095
     * (BN_TILES_MAX 8192): кадры HUD в атлас GPU не идут, номеров мира они не занимают */
    BN_PIC_HUD_AIM_PISTOL = 4096,
    BN_PIC_HUD_AIM_SMG = 4128,
    BN_PIC_HUD_AIM_AR = 4160,
    BN_PIC_HUD_AIM_KR = 4192,
    BN_PIC_HUD_AIM_SNIPER = 4224,
    BN_PIC_HUD_AIM_P19 = 4256,
    BN_PIC_HUD_AIM_SHOTGUN = 4288,
    BN_PIC_HUD_AIM_END = 4320,
    /* DEVLOG #061: мачете и топор в руках (rr_melee.py, rr_gtiles.py --melee) — по 64: достать, покой, три лёгких удара,
     * замах, держит замах, тяжёлый удар, блок (к лицу, держит, принял удар); раскладка — game/scripts/weapons.lua */
    BN_PIC_HUD_MACHETE = 4320,
    BN_PIC_HUD_AXE = 4384,
    BN_PIC_HUD_MELEE_END = 4448
};

#define BN_PORTAL_FRAMES 4

#endif /* BN_PICS_H */
