# Каталог склада ассетов (`assets/library/`)

> Собрано 2026-12-09 (DEVLOG [#043](../../DEVLOG.md#043)).
> Здесь всё под **CC0** или в **общественном достоянии** (Public Domain): ассеты можно менять, продавать и не указывать
> автора. Лицензия каждого пака проверена на странице источника и по файлам внутри архива.
> Это **склад кандидатов**, в сборку он не входит. Правила — в [README.md](README.md) и в
> [ADR-0018](../../docs/adr/ADR-0018-third-party-free-assets.md) (принято). Что уже перенесено в игру — [`game/content/README.md`](../../game/content/README.md).

## Сводка

| Категория | Паков | Файлов | Размер |
|---|---|---|---|
| Текстуры | 8 | 527 | 15.3 МБ |
| Спрайты | 11 | 598 | 4.6 МБ |
| 3D-модели (OBJ/MTL) | 6 | 273 | 6.1 МБ |
| Воксели (MagicaVoxel .vox) | 2 | 369 | 5.7 МБ |
| Звуки | 20 | 864 | 25.1 МБ |
| Музыка | 3 | 49 | 35.5 МБ |
| Превью (`_previews/`) | — | 23 | 5.1 МБ |
| **Всего** | **50** | **2703** | **97.5 МБ** |

Посмотреть картинки быстро: в [`_previews/`](_previews/) лежит по листу на каждый пак текстур и спрайтов.
- `models_spritebake_front_and_side.png` — модели Quaternius, запечённые штатным `spritebake` (вид спереди и сбоку).
- `engine_palette_check.png` — проверка конвейером движка: 11 текстур и спрайтов прошли через `tilepack`
  (палитра Build-Next), 3 модели — через `spritebake` (8 направлений).

## Что в движке сейчас → чем можно заменить

Номера тайлов — `src/world/bn_pics.h`, звуков — `src/sim/bn_sounds.h`. В таблице — подсказки, а не окончательный выбор.

### Тайлы

| Что в движке (процедурное) | Номер | Кандидаты из склада |
|---|---|---|
| кирпич `BN_PIC_BRICK` | 0 | `textures/knekko-oldschool-walls/Brick01.png`, `Brick04.png`; `sbs-tiny-texture-pack-2/Brick_*` |
| плитка пола `FLOOR_TILE` | 1 | `sbs-tiny-texture-pack-2/Tile_*`; `cptdrunkbear-gritty-scifi/floor_ship.png` |
| панель потолка `CEIL_PANEL` | 2 | `cptdrunkbear-gritty-scifi/ceiling.png`; `mutantleg-lab/tile1*.png` |
| мох `MOSS`, бетон `CONCRETE`, доски `PLANKS`, металл `METAL` | 3, 5, 6, 7 | `sbs-tiny-texture-pack-2/Stone_*`, `Plaster_*`, `Wood_*`, `Metal_*`; `mutantleg-nekkrobox/tile02.png` (бетон), `tile03.png` (доски), `tile07.png` (металл с заклёпками) |
| небо `SKY` (панорама) | 4 | `vladislavzh-retro-skies/sky_*_2048x512.png` — сжать до 1024×256: сторона тайла не больше 1024 |
| решётка `GRATE` | 9 | `mutantleg-lab2-alpha/tile005.png`, `tile007.png`, `tile008.png`, `tile009.png`, `tile015.png` (с прозрачностью), `cptdrunkbear-dark-military/bunker_grating.png` |
| двери `DOOR`, `DOOR_RED`, `DOOR_BLUE` | 29–31 | `mutantleg-lab/door0.png`, `door_red.png`, `door_blue.png` (есть и `door_green.png`); `knekko-oldschool-walls/Doors*.png` |
| выключатель `SWITCH_OFF/ON` | 27, 28 | `mutantleg-lab2-alpha/tile028.png`, `tile029.png` (рубильник красный / зелёный) |
| табличка выхода `EXIT` | 37 | `mutantleg-lab/tile050.png` (дверь с табличкой EXIT) |
| полосы опасности `HAZARD` | 39 | `mutantleg-lab/tile082.png`, `tile125.png`; `mutantleg-lab2-alpha/tile045.png`; `mutantleg-nekkrobox/tile15.png` |
| вода `WATER` | 34 | `sbs-tiny-texture-pack-2/Elements_*` (вода, лёд, лава) |
| фонарь `LAMP`, бочка `BARREL`, дерево `TREE` | 14, 15, 21 | `knekko-sprites/Lighting01.png`, `Barrel01.png`; `mutantleg-lab-sprites/d_lamp.png`, `d_tree.png`; `nmn-retro-fps-sheets/decorations_a_paletted.png`; бочка, факелы, ящики — и в `voxels/fuzzymanstudios-medieval/split/` |
| прицел `CROSSHAIR` | 22 | `kenney-crosshairs/*.png`, `hud-crosshairs-keys-icons/crosshairs64.png` |
| «пехотинец» `TROOPER_*` (ROT5) | 40–59 | `nmn-retro-fps-sheets/enforcer_palette.png` (охранник с дробовиком), `stability_officer_sheet_palette_0.png` (солдат); `knekko-sprites/guard_spritesheet.png`; `technopeasant-sprites/SLDU*`, `FADU*` (уже по кадрам) |
| «дрон» `DRONE_*` | 60–72 | `vk-eyebots/eyebot.png`; `mutantleg-lab-sprites/robot*.png`, `wasp*.png`; `nmn-retro-fps-sheets/droid_sheet_0.png` |
| искры, взрыв, плазма | 73–80 | `fx-explosions/*`; `mutantleg-lab-sprites/fireball0.png`, `plasmball.png`, `gib*.png` |
| аптечки, броня, патроны | 82–87 | `mutantleg-lab-sprites/i_health.png`, `i_armor.png`, `i_clip.png`, `i_ammobox.png`, `i_grenade.png`; `nmn-retro-fps-sheets/items_paletted.png` |
| оружие на полу | 88, 89 | `mutantleg-lab-sprites/i_rifle.png`, `i_pistol.png`; `models/quaternius-ultimate-guns` через `spritebake` |
| ключи `KEY_RED/BLUE` | 90, 91 | `mutantleg-lab-sprites/i_keyred.png`, `i_keyblue.png`; `hud-crosshairs-keys-icons/full_id*.png` (ключ-карты) |
| оружие в руках `VIEW_*` (покой и выстрел) | 92–97 | `mutantleg-lab-sprites/gun0…gun6*.png` (буквы b/c — кадры выстрела); `ragnar-random-sprites/pistol1…5.png`, `shotgun1…5.png`; `technopeasant-sprites/pistol_8.png`; `knekko-sprites/fps_weapons_0.png`; `palisades24-brn10` |

### Звуки

| Звук движка | Кандидаты |
|---|---|
| `PISTOL`, `TROOPER_SHOT` | **в игре (DEVLOG #050):** `author-saltline-weapons/pistol/shot*.wav`, `rifle/shot*.wav`; раньше — `kurt-gunshots/22 Pistol.ogg`, `22 Magnum.ogg`; `rubberduck-100-sfx/shot_01.ogg`; `rubberduck-bang-25/shot_*.ogg` |
| `LAUNCHER` | `rubberduck-scifi-50/rocket_01.ogg` |
| `THROW` | `rubberduck-100-sfx-2/sfx100v2_air_*.ogg` (свист) |
| `EXPLOSION`, `QUAKE`, `DEMOLISH` | `rubberduck-bang-25/bang_*.ogg`, `cannon_*.ogg`; `kenney-scifi-sounds/explosionCrunch_*.ogg`, `lowFrequency_explosion_*.ogg`; `rubberduck-metal-wood/wood_breaking_*.ogg` |
| `RICOCHET`, `BOUNCE` | `kenney-scifi-sounds/impactMetal_*.ogg`; `rubberduck-metal-wood/metal_hit_*.ogg` |
| `DOOR_MOVE`, `DOOR_STOP` | `kenney-scifi-sounds/doorOpen_*.ogg`, `doorClose_*.ogg`; `rubberduck-100-sfx/door_*.ogg`, `slam_*.ogg` |
| `LIFT_MOVE`, `TRAIN`, `HUM` | `kenney-scifi-sounds/spaceEngineLow_*.ogg`; `rubberduck-scifi-50/loop_machine_*.ogg`; `facadegaikan-residue-sfx/ventilator.ogg` |
| `SWITCH`, `LOCKED`, `STARTER`, `TUBE_ON` | `rubberduck-100-sfx/switch_*.ogg`; `rubberduck-metal-wood/lock_open_01.ogg`; `kenney-interface-sounds/*` |
| `PICKUP`, `PICKUP_WEAPON`, `PICKUP_KEY` | `facadegaikan-residue-sfx/ammopickup.ogg`, `healthpack.ogg`; `rubberduck-metal-wood/keys_*.ogg`; `kenney-digital-sfx/powerUp*.mp3`; `reload-sounds/*` |
| `EMPTY` | `facadegaikan-residue-sfx/emptyclip.ogg`; `reload-sounds/singlebullet1.wav` |
| `PLAYER_PAIN`, `PLAYER_DIE`, `TROOPER_ALERT/PAIN/DIE` | `exewin-death-sounds/*.ogg`; `haeldb-male-yelling/*yell*.ogg`, `3grunt*.ogg` |
| `DRONE_ALERT/DIE/SHOT`, `PLASMA_HIT` | `kenney-scifi-sounds/laserSmall_*.ogg`, `laserRetro_*.ogg`, `forceField_*.ogg`, `slime_*.ogg`; `kenney-digital-sfx/laser*.mp3`, `zap*.mp3` |
| голоса монстров (новые враги) | `ogrebane-monster-sfx-2/*.ogg`, `pauliuw-monsters-beasts/*.ogg` |
| `SPLASH`, `GLASS` | `rubberduck-100-sfx/splash_*.ogg`, `glass_*.ogg`; `rubberduck-100-sfx-2/sfx100v2_glass_*.ogg` |
| `TELEPORT`, `SECRET`, `LEVEL_DONE` | `rubberduck-scifi-50/teleport_*.ogg`; `kenney-digital-sfx/phaseJump*.mp3`, `threeTone*.mp3`; `music/opengameart-cc0/srg774_dark-scifi_victory.ogg` |
| шаги (в движке их пока нет) | `thimras-metal-footsteps/*`, `qubodup-fantozzi-footsteps/*`, `rubberduck-100-sfx-2/sfx100v2_footstep_*`, `yd-platformer-sounds/steps_*` |
| фон уровня | `ogrebane-dark-ambiences/*`; `rubberduck-100-sfx-2/sfx100v2_loop_*` |
| музыка | `music/` — 18 трекерных модулей и 20 треков OGG/MP3 (+1 MIDI), списки ниже |

## Как перенести в движок (кратко)

1. **Текстуры и спрайты.** Порядок такой:
   - PNG перевести в TGA (`convert a.png a.tga` или Python PIL);
   - написать манифест `tilepack`: номер тайла (`BN_PIC_*`) и файл;
   - собрать пакет: `tilepack build out.bntiles manifest.tiles` (формат — `docs/formats/BNTILES.md`).

   Пакет можно подключить **без пересборки движка** — модом. В `mod.txt` строка `tiles out.bntiles`, как в `mods/strider`.

   Ограничения:
   - у стен и полов стороны — степени двойки (64, 128);
   - тайл — не больше 1024 по стороне;
   - прозрачным `tilepack` считает пурпур (255, 0, 255) и альфу < 128.

   Листы спрайтов (`nmn-…`, `knekko-…`) сначала надо нарезать на кадры. Цвет фона — заменить на прозрачный:
   у nmn фон бирюзовый (0, 255, 255), у technopeasant — фиолетовый (152, 0, 136).
2. **Враги на 8 направлений.** Блок `ROT5` в Build-Next — 5 кадров от анфаса к спине, как кадры Doom `A1…A5`.
   Файлы `technopeasant-…` и `horrormovierei-…` названы как кадры Doom: `A2A8` — один рисунок на два угла,
   второй угол — зеркально. Их можно брать по порядку.
3. **3D-модели.** Команда: `spritebake model.obj --views 8 --size 64 --pic N --pack out.bntiles`.
   Проверено на моделях Quaternius: человек, робот, скелет, слизень.
   Особые случаи:
   - летучая мышь и дракон выходят почти чёрными: в MTL очень тёмные `Kd`, их надо поднять или задать `bn_ramp`;
   - причёски Quaternius — отдельные OBJ (`*_Hairstyle_*`), их надо объединить с телом;
   - дробовик из `quaternius-fps-guns` не поместился в 1024 px: нужен `--scale`;
   - цвета Kenney Blaster Kit лежат в текстуре-атласе (`map_Kd`). `spritebake` текстуры пока не читает: нужна
     доработка или перенос цветов в `Kd`.
4. **Воксели.** В `mod.txt` — строка `voxel ТАЙЛ файл.vox` (ADR-0014). Файлы берите из
   `voxels/fuzzymanstudios-medieval/split/`: движок читает из `.vox` только первую модель, а в `Models.vox` их 363.
   Модель — не больше 128 по каждой оси.
5. **Звук и музыка.** Сейчас движок синтезирует все звуки и музыку кодом (`src/audio`). Звуковых файлов он не
   загружает. Чтобы играли эти файлы, нужен новый код и отдельное решение (ADR):
   - `src/audio` детерминирован и без float: это проверяет тест `sim_purity`;
   - поэтому OGG, MP3 и трекерные модули разумно декодировать заранее, инструментом при сборке, в целочисленный PCM;
     микшер будет играть готовые отсчёты;
   - для MOD/XM/IT нужен свой проигрыватель или библиотека с разрешительной лицензией (например, libopenmpt —
     BSD-3-Clause), тоже вне детерминированного кода.
6. Перенос в игру — отдельным коммитом с записью в DEVLOG. Автор и источник ассета — в `THIRD-PARTY.md`
   (ADR-0018, п. 3).

## Паки

### Текстуры

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`knekko-oldschool-walls`](textures/knekko-oldschool-walls/) | **Old school fps wall textures** — стены 64×64: кирпич, камень, плитка, двери, дерево (BN_PIC_BRICK, DOOR, PLANKS…) | knekko | CC0 | 52 | 262 КБ | [OpenGameArt](https://opengameart.org/content/old-school-fps-wall-textures) |
| [`mutantleg-lab`](textures/mutantleg-lab/) | **LAB textures** — sci-fi стены 64×64: двери красная/синяя/зелёная, EXIT, жёлто-чёрные полосы, металл, вентиляция (BN_PIC_DOOR_RED/BLUE, EXIT, HAZARD, METAL) | mutantleg | CC0 | 77 | 75 КБ | [OpenGameArt](https://opengameart.org/content/lab-textures) |
| [`mutantleg-lab2-alpha`](textures/mutantleg-lab2-alpha/) | **Lab2 Alpha Textures** — ещё sci-fi стены 32–64 px, часть — с прозрачностью (решётки, BN_PIC_GRATE) | mutantleg | CC0 | 43 | 42 КБ | [OpenGameArt](https://opengameart.org/content/lab2-alpha-textures) |
| [`cptdrunkbear-gritty-scifi`](textures/cptdrunkbear-gritty-scifi/) | **Gritty Lowres Scifi Wall and Floor Textures** — грубые sci-fi стены, пол, потолок 64×64 (корабль, пустыня) | CptDrunkBear | CC0 | 14 | 21 КБ | [OpenGameArt](https://opengameart.org/content/gritty-lowres-scifi-wall-and-floor-textures) |
| [`cptdrunkbear-dark-military`](textures/cptdrunkbear-dark-military/) | **Dark Military Fantasy Textures** — бункер, город, собор, пляж, канализация, рельсы; плюс мелкие спрайты (бочка, ящик, фонарь, мешки с песком) | CptDrunkBear | CC0 | 152 | 1.8 МБ | [OpenGameArt](https://opengameart.org/content/dark-military-fantasy-textures) |
| [`mutantleg-nekkrobox`](textures/mutantleg-nekkrobox/) | **Nekkrobox world textures** — полуфото-текстуры 128–512 px: кирпич, бетон, доски, металл, плиты, полосы опасности | mutantleg | CC0 | 19 | 2.2 МБ | [OpenGameArt](https://opengameart.org/content/nekkrobox-world-textures) |
| [`sbs-tiny-texture-pack-2`](textures/sbs-tiny-texture-pack-2/) | **Tiny Texture Pack 2 (128×128)** — универсальные 160 текстур 128×128: кирпич, земля, стихии (лава, лёд, вода), металл, штукатурка, камень, плитка, дерево | Screaming Brain Studios | CC0 | 161 | 5.1 МБ | [OpenGameArt](https://opengameart.org/content/tiny-texture-pack-2) |
| [`vladislavzh-retro-skies`](textures/vladislavzh-retro-skies/) | **Retro Skyboxes Pack (панорамы)** — небо (BN_PIC_SKY): панорама 2048×512 = 4 боковые грани куба подряд (front, right, back, left), без масштабирования | vladislavzh | CC0 | 9 | 5.7 МБ | [OpenGameArt](https://opengameart.org/content/retro-skyboxes-pack) |

### Спрайты

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`mutantleg-lab-sprites`](sprites/mutantleg-lab-sprites/) | **LAB sprites** — почти полный комплект под тайлы движка: оружие в руках с кадрами выстрела (gun1…gun6), 7 врагов (cobra, fat, frog, insect, mutant, robot, wasp) с атакой и смертью, ключи (красный, синий, зелёный), аптечка, броня, патроны, гранаты, взрыв, плазма, обломки, декорации | mutantleg | CC0 | 123 | 170 КБ | [OpenGameArt](https://opengameart.org/content/lab-sprites) |
| [`nmn-retro-fps-sheets`](sprites/nmn-retro-fps-sheets/) | **Sprite-Based retro FPS (листы спрайтов)** — враги на 8 направлений (5 кадров + зеркало, как ROT5): охранник с дробовиком (enforcer), солдат (stability officer), мутанты, крысолюд, дроид-паук, жук и др.; предметы (броня, патроны, аптечки); декорации (факелы, лампы, деревья, бочки) | nmn | CC0 | 13 | 1.6 МБ | [1](https://opengameart.org/content/monster-mutant-grunt-for-fps-game), [2](https://opengameart.org/content/human-guard-for-sprite-based-fps), [3](https://opengameart.org/content/monster-close-combat-mutant-for-fps-game-using-sprites), [4](https://opengameart.org/content/monster-mutant-leader-for-fps-game), [5](https://opengameart.org/content/monster-mutant-for-fps-game), [6](https://opengameart.org/content/monster-rat-man-for-fps-game-of-25-kind), [7](https://opengameart.org/content/monster-for-3d-fps-based-on-sprites-harkubus), [8](https://opengameart.org/content/items-armor-health-ammo), [9](https://opengameart.org/content/decorations-torches-trees-some-corpses) |
| [`knekko-sprites`](sprites/knekko-sprites/) | **Guard, Vampyr, Dr. Doktor, FPS Weapons Overlay, Oldschool FPS decoration sprites** — охранник на 8 направлений, вампир, доктор; оружие в руках (нож, пистолет, автомат…); декорации и предметы (лампы, бочка, стол, ключи, оружие на полу) | knekko | CC0 | 43 | 109 КБ | [1](https://opengameart.org/content/the-guard), [2](https://opengameart.org/content/vampyr), [3](https://opengameart.org/content/dr-doktor), [4](https://opengameart.org/content/fps-weapons-overlay), [5](https://opengameart.org/content/oldschool-fps-decoration-sprites) |
| [`technopeasant-sprites`](sprites/technopeasant-sprites/) | **8 Directional Sprite Sets; Public Domain First Person Pistols** — враги в формате кадров Doom (имя = кадр + угол: A1, A2A8…): зомби, психопат, громила, полицейский; пистолет в руке с выстрелом | technopeasant (Charlie Vermin) | CC0 | 66 | 292 КБ | [1](https://opengameart.org/content/8-directional-sprite-sets), [2](https://opengameart.org/content/public-domain-first-person-pistols) |
| [`ragnar-random-sprites`](sprites/ragnar-random-sprites/) | **FPS Weapon Sprites; FPS Monster Enemies** — оружие в руках: пистолет (5 кадров), дробовик (5), кулак (3); три монстра (листы) | Ragnar Random | CC0 | 19 | 468 КБ | [1](https://opengameart.org/content/fps-weapon-sprites), [2](https://opengameart.org/content/fps-monster-enemies) |
| [`horrormovierei-monsters`](sprites/horrormovierei-monsters/) | **Psycho-man, Husk Mutant, Toad Monster** — ещё три врага в формате кадров Doom (5/8 направлений): психопат, мутант, жаба | horrormovierei | CC0 | 86 | 1.1 МБ | [1](https://opengameart.org/content/psycho-man), [2](https://opengameart.org/content/husk-mutant), [3](https://opengameart.org/content/toad-monster) |
| [`palisades24-brn10`](sprites/palisades24-brn10/) | **BRN-10 Sprite Sheet** — оружие в руках (лист кадров) | palisades24 | CC0 | 1 | 786 КБ | [OpenGameArt](https://opengameart.org/content/brn-10-sprite-sheet) |
| [`vk-eyebots`](sprites/vk-eyebots/) | **Eye Bot, Eye Lander** — два летающих робота-«глаза» (замена дрону BN_PIC_DRONE) | vk | CC0 | 2 | 1 КБ | [1](https://opengameart.org/content/eye-bot), [2](https://opengameart.org/content/eye-lander) |
| [`fx-explosions`](sprites/fx-explosions/) | **explosion animations; Explosion Animation; Explosion** — взрывы (BN_PIC_EXPLOSION, 4+ кадров), вспышки | Jetrel; den_yes; Sogomn | CC0 | 3 | 23 КБ | [1](https://opengameart.org/content/explosion-animations), [2](https://opengameart.org/content/explosion-animation-1), [3](https://opengameart.org/content/explosion-3) |
| [`hud-crosshairs-keys-icons`](sprites/hud-crosshairs-keys-icons/) | **64 crosshairs pack; Key/Credit Cards; Tiny gun icons (16x16)** — прицелы (BN_PIC_CROSSHAIR), ключ-карты (BN_PIC_KEY_RED/BLUE), значки оружия 16×16 для HUD | para; xcvg; congusbongus | CC0 | 40 | 105 КБ | [1](https://opengameart.org/content/64-crosshairs-pack), [2](https://opengameart.org/content/keycredit-cards), [3](https://opengameart.org/content/tiny-gun-icons-16x16) |
| [`kenney-crosshairs`](sprites/kenney-crosshairs/) | **Crosshair pack (200×)** — 200 прицелов (светлые, 64 px) для HUD | Kenney | CC0 | 202 | 80 КБ | [OpenGameArt](https://opengameart.org/content/crosshair-pack-200%C3%97) |

### 3D-модели (OBJ/MTL)

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`quaternius-posed-humans`](models/quaternius-posed-humans/) | **LowPoly Posed Humans** — люди в позах (стоит, идёт, бежит, машет…) — основа для врагов/NPC через spritebake (8 направлений) | Quaternius | CC0 | 57 | 1.7 МБ | [OpenGameArt](https://opengameart.org/content/lowpoly-posed-humans) |
| [`quaternius-animated-monsters`](models/quaternius-animated-monsters/) | **LowPoly Animated Monsters** — дракон, скелет, слизень, летучая мышь (OBJ — поза покоя) | Quaternius | CC0 | 9 | 304 КБ | [OpenGameArt](https://opengameart.org/content/lowpoly-animated-monsters) |
| [`quaternius-robot`](models/quaternius-robot/) | **Animated LowPoly Robot** — робот (OBJ — поза покоя); анимации — в FBX по ссылке | Quaternius | CC0 | 3 | 169 КБ | [OpenGameArt](https://opengameart.org/content/animated-lowpoly-robot) |
| [`quaternius-fps-guns`](models/quaternius-fps-guns/) | **Low Poly Animated Guns (FPS Pack)** — пистолет, револьвер, дробовик, винтовка, снайперка, P90 — для оружия в руках и на полу | Quaternius | CC0 | 12 | 397 КБ | [OpenGameArt](https://opengameart.org/content/low-poly-animated-guns) |
| [`quaternius-ultimate-guns`](models/quaternius-ultimate-guns/) | **Low Poly Guns Pack (Ultimate Gun Pack)** — 40+ стволов и обвес (прицелы, глушители) — оружие на полу (BN_PIC_WEAPON_*) и в руках | Quaternius | CC0 | 110 | 2.4 МБ | [OpenGameArt](https://opengameart.org/content/low-poly-guns-pack) |
| [`kenney-blaster-kit`](models/kenney-blaster-kit/) | **Blaster Kit 2.1** — игрушечные бластеры, гранаты, обоймы, ящики, мишени | Kenney | CC0 | 82 | 1.1 МБ | [OpenGameArt](https://opengameart.org/content/blaster-kit) |

### Воксели (MagicaVoxel .vox)

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`fuzzymanstudios-medieval`](voxels/fuzzymanstudios-medieval/) | **Medieval Theme Voxels Asset Pack** — 363 модели MagicaVoxel (бочки, ящики, факелы, оружие, мебель, растения…) | FuzzyManStudios | CC0 | 363 | 5.4 МБ | [OpenGameArt](https://opengameart.org/content/medieval-theme-voxels-asset-pack) |
| [`warlloyd-mech-sniper`](voxels/warlloyd-mech-sniper/) | **Voxel Mech & Sniper** — мех-снайпер 45×45×45 (MagicaVoxel) — враг или украшение | warlloyd | CC0 | 6 | 342 КБ | [OpenGameArt](https://opengameart.org/content/voxel-mech-sniper) |

### Звуки

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`kenney-scifi-sounds`](sounds/kenney-scifi-sounds/) | **Sci-Fi Sounds** — двери (BN_SND_DOOR_MOVE/STOP), взрывы, лазеры, силовое поле, гул машин (BN_SND_HUM), удары по металлу | Kenney | CC0 | 74 | 5.7 МБ | [OpenGameArt](https://opengameart.org/content/sci-fi-sounds) |
| [`kenney-interface-sounds`](sounds/kenney-interface-sounds/) | **Interface Sounds** — меню и HUD: щелчки, переключатели (BN_SND_SWITCH), подтверждения, ошибки | Kenney | CC0 | 101 | 939 КБ | [OpenGameArt](https://opengameart.org/content/interface-sounds) |
| [`kenney-digital-sfx`](sounds/kenney-digital-sfx/) | **63 Digital sound effects** — лазеры, фазеры, подборы (BN_SND_PICKUP), телепорт (BN_SND_TELEPORT), секрет | Kenney | CC0 | 63 | 1.1 МБ | [OpenGameArt](https://opengameart.org/content/63-digital-sound-effects-lasers-phasers-space-etc) |
| [`rubberduck-100-sfx`](sounds/rubberduck-100-sfx/) | **100 CC0 SFX** — двери, стекло (BN_SND_GLASS), металл, выключатели, взрыв, выстрелы, всплески (BN_SND_SPLASH), машины | rubberduck | CC0 | 100 | 3.0 МБ | [OpenGameArt](https://opengameart.org/content/100-cc0-sfx) |
| [`rubberduck-100-sfx-2`](sounds/rubberduck-100-sfx-2/) | **100 CC0 SFX #2** — шаги (бетон, дерево, мокро), двери, замки, стекло, фоновые петли (вода, машины, ветер) | rubberduck | CC0 | 100 | 2.5 МБ | [OpenGameArt](https://opengameart.org/content/100-cc0-sfx-2) |
| [`rubberduck-metal-wood`](sounds/rubberduck-metal-wood/) | **100 CC0 metal and wood SFX** — металлические двери и удары, замки (BN_SND_LOCKED), ключи (BN_SND_PICKUP_KEY), падения, ломание дерева | rubberduck | CC0 | 100 | 2.1 МБ | [OpenGameArt](https://opengameart.org/content/100-cc0-metal-and-wood-sfx) |
| [`rubberduck-scifi-50`](sounds/rubberduck-scifi-50/) | **50 CC0 Sci-Fi SFX** — выстрелы, ракета (BN_SND_LAUNCHER), телепорт, терминалы, взрывы, фоновые петли | rubberduck | CC0 | 50 | 2.4 МБ | [OpenGameArt](https://opengameart.org/content/50-cc0-sci-fi-sfx) |
| [`rubberduck-bang-25`](sounds/rubberduck-bang-25/) | **25 CC0 bang / firework SFX** — хлопки, пушки, выстрелы — взрывы гранат и ракет (BN_SND_EXPLOSION) | rubberduck | CC0 | 25 | 1.4 МБ | [OpenGameArt](https://opengameart.org/content/25-cc0-bang-firework-sfx) |
| [`kurt-gunshots`](sounds/kurt-gunshots/) | **Gunshots** — настоящие выстрелы: .22 пистолет и магнум (BN_SND_PISTOL) | kurt | CC0 | 2 | 108 КБ | [OpenGameArt](https://opengameart.org/content/gunshots) |
| [`author-saltline-weapons`](sounds/author-saltline-weapons/) | **Saltline weapons** — звуки оружия из другого проекта автора: выстрелы пистолета и винтовки, «хвосты» (помещение/улица), гильзы, попадания по материалу, рикошеты, свист пули, перезарядка (BN_SND_PISTOL…, TROOPER_SHOT, RIFLE*, SHELL*, IMPACT*, RICOCHET*, WHIZ*, EMPTY; DEVLOG #050) | автор Build-Next | свои (см. SOURCE.txt) | 58 | 1.2 МБ | архив автора |
| [`reload-sounds`](sounds/reload-sounds/) | **Gun reload sounds; Gun Reload Sound Effects** — перезарядка пистолета и автомата, затвор дробовика, патрон в обойму; пустой щелчок (BN_SND_EMPTY) | SpringySpringo; Brian MacIntosh (BMacZero) | CC0 | 6 | 688 КБ | [1](https://opengameart.org/content/gun-reload-sounds), [2](https://opengameart.org/content/gun-reload-sound-effects) |
| [`facadegaikan-residue-sfx`](sounds/facadegaikan-residue-sfx/) | **Residue-sfx** — подбор патронов и аптечки (BN_SND_PICKUP), пустая обойма, шаги, вентилятор, плевок, «пила» | facadegaikan | CC0 | 19 | 253 КБ | [OpenGameArt](https://opengameart.org/content/residue-sfx) |
| [`thimras-metal-footsteps`](sounds/thimras-metal-footsteps/) | **Metal footsteps on concrete** — 25 шагов (металл по бетону) — шаги игрока и врагов | thimras | CC0 | 25 | 179 КБ | [OpenGameArt](https://opengameart.org/content/metal-footsteps-on-concrete) |
| [`qubodup-fantozzi-footsteps`](sounds/qubodup-fantozzi-footsteps/) | **Fantozzi's Footsteps (Grass/Sand & Stone)** — шаги по песку/траве и камню (левая/правая нога) | Fantozzi, qubodup | CC0 | 12 | 103 КБ | [OpenGameArt](https://opengameart.org/content/fantozzis-footsteps-grasssand-stone) |
| [`exewin-death-sounds`](sounds/exewin-death-sounds/) | **Death sounds** — стоны боли и смерти (BN_SND_PLAYER_PAIN/DIE, TROOPER_PAIN/DIE) | Exewin | CC0 | 11 | 166 КБ | [OpenGameArt](https://opengameart.org/content/death-sounds-0) |
| [`haeldb-male-yelling`](sounds/haeldb-male-yelling/) | **Male Grunt/Yelling sounds** — крики, кряхтение, боль — голоса игрока и солдат (BN_SND_TROOPER_ALERT/PAIN) | haeldb | CC0 | 62 | 1.8 МБ | [OpenGameArt](https://opengameart.org/content/male-gruntyelling-sounds) |
| [`ogrebane-monster-sfx-2`](sounds/ogrebane-monster-sfx-2/) | **Monster Sound Effects 2** — рычание, крики монстров (тревога, боль, смерть) | ogrebane | CC0 | 17 | 238 КБ | [OpenGameArt](https://opengameart.org/content/monster-sound-effects-2) |
| [`pauliuw-monsters-beasts`](sounds/pauliuw-monsters-beasts/) | **Monster or beast sounds** — рык зверя, демон, умирающий зверь | pauliuw | CC0 | 21 | 857 КБ | [OpenGameArt](https://opengameart.org/content/monster-or-beast-sounds) |
| [`yd-platformer-sounds`](sounds/yd-platformer-sounds/) | **Platformer Sounds: Terminal, Interaction, Door, Shots, Bang and Footsteps** — терминал, дверь, взрыв, приземление, шаги по железу и лестнице | yd | CC0 | 13 | 180 КБ | [OpenGameArt](https://opengameart.org/content/platformer-sounds-terminal-interaction-door-shots-bang-and-footsteps) |
| [`ogrebane-dark-ambiences`](sounds/ogrebane-dark-ambiences/) | **Dark Ambiences** — тёмный фон для уровней (5 петель) | ogrebane | CC0 | 5 | 208 КБ | [OpenGameArt](https://opengameart.org/content/dark-ambiences) |

### Музыка

| Пак (папка) | Что внутри и для чего | Автор | Лицензия | Файлов | Размер | Источник |
|---|---|---|---|---|---|---|
| [`opengameart-cc0`](music/opengameart-cc0/) | **Подборка CC0-музыки с OpenGameArt (см. таблицу в CATALOG.md)** — музыка уровней, боя, меню | разные авторы | CC0 | 21 | 24.4 МБ | по трекам — ниже |
| [`modarchive-public-domain`](music/modarchive-public-domain/) | **Трекерные модули (MOD/XM/IT) с лицензией Public Domain** — ретро-музыка уровней в духе 90-х; файлы по десятки–сотни КБ | разные авторы | Public Domain (указано авторами на The Mod Archive) | 20 | 10.9 МБ | [The Mod Archive](https://modarchive.org/index.php?request=view_by_license&query=publicdomain) |
| [`sketchylogic-nes-shooter`](music/sketchylogic-nes-shooter/) | **NES Shooter Music (5 tracks, 3 jingles)** — чиптюн в FamiTracker (.ftm): 5 треков и 3 джингла (победа, смерть, уровень) | sketchylogic | CC0 | 8 | 150 КБ | [OpenGameArt](https://opengameart.org/content/nes-shooter-music-5-tracks-3-jingles) |

### Треки OpenGameArt (`music/opengameart-cc0/`)

| Файл | Трек | Автор | Источник |
|---|---|---|---|
| `johndekale_rocky-musicloop.ogg` | rocky musicloop | johndekale | [OpenGameArt](https://opengameart.org/content/rocky-musicloop) |
| `johndekale_rocky-musicloop.mid` | rocky musicloop (MIDI) | johndekale | [OpenGameArt](https://opengameart.org/content/rocky-musicloop) |
| `kiluaboy_psycho-punch.ogg` | Psycho Punch / Loop / FPS / Shoot 'em up | Kilua Boy (kiluaboy) | [OpenGameArt](https://opengameart.org/content/psycho-punch-loop-fps-shoot-em-up) |
| `yd_pressure.ogg` | Pressure | yd | [OpenGameArt](https://opengameart.org/content/pressure) |
| `jaggedstone_dark-theme.ogg` | Dark Theme | jaggedstone | [OpenGameArt](https://opengameart.org/content/dark-theme) |
| `section31_night-prowler.ogg` | Night Prowler | Section 31 - Tech (section31) | [OpenGameArt](https://opengameart.org/content/night-prowler) |
| `qubodup-yd_dark-shrine-loop.ogg` | Dark Shrine Loop | qubodup, yd | [OpenGameArt](https://opengameart.org/content/dark-shrine-loop) |
| `yd_enemy-ship-approaching.ogg` | Enemy Ship Approaching | yd | [OpenGameArt](https://opengameart.org/content/enemy-ship-approaching) |
| `bertsz_heavy-heist.ogg` | Heavy Heist | bertsz | [OpenGameArt](https://opengameart.org/content/heavy-heist) — перекодировано в OGG Vorbis q6 |
| `nene_evil-approach.ogg` | Evil Approach | nene | [OpenGameArt](https://opengameart.org/content/evil-approach) — перекодировано в OGG Vorbis q6 |
| `nene_boss-battle-2-metal_opening.ogg` | Boss Battle #2 [Symphonic Metal] — вступление | nene | [OpenGameArt](https://opengameart.org/content/boss-battle-2-symphonic-metal) — перекодировано в OGG Vorbis q6 |
| `nene_boss-battle-2-metal_loop.ogg` | Boss Battle #2 [Symphonic Metal] — петля | nene | [OpenGameArt](https://opengameart.org/content/boss-battle-2-symphonic-metal) — перекодировано в OGG Vorbis q6 |
| `srg774_dark-scifi_airy.ogg` | Dark Sci-Fi Audio Pack — airy | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `srg774_dark-scifi_pulse.ogg` | Dark Sci-Fi Audio Pack — pulse | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `srg774_dark-scifi_sector.ogg` | Dark Sci-Fi Audio Pack — sector | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `srg774_dark-scifi_urgent.ogg` | Dark Sci-Fi Audio Pack — urgent | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `srg774_dark-scifi_transmission.ogg` | Dark Sci-Fi Audio Pack — transmission | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `srg774_dark-scifi_victory.ogg` | Dark Sci-Fi Audio Pack — victory (джингл) | srg774 | [OpenGameArt](https://opengameart.org/content/dark-sci-fi-audio-pack) |
| `artisticdude_covert-operations.mp3` | Covert Operations | artisticdude | [OpenGameArt](https://opengameart.org/content/covert-operations) |
| `haeldb_loading-screen-loop.ogg` | Loading screen loop | haeldb | [OpenGameArt](https://opengameart.org/content/loading-screen-loop) — перекодировано в OGG Vorbis q6 |

### Трекерные модули (`music/modarchive-public-domain/`)

Выбраны из 917 модулей с лицензией Public Domain на The Mod Archive по жанрам: техно, метал, готика, тёмный
эмбиент, «игровой»; учтены оценки слушателей. Полный список с жанрами и оценками —
[`all_public_domain_modules.tsv`](music/modarchive-public-domain/all_public_domain_modules.tsv). По нему удобно
выбирать следующие.

| Файл | Трек | Автор | Жанр | Оценка | Источник |
|---|---|---|---|---|---|
| `drozerix_-_mecanum_overdrive.xm` | Mecanum Overdrive | Drozerix | Video Game | 10.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=175349) |
| `absolu.mod` | absolute xtc | m0d | Electronic - Techno | 8.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=32703) |
| `act_or_die.it` | CE - The panic area | Beyond | Electronic - Techno | 8.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=167932) |
| `occult.xm` | Occultism | JAM | Gothic | 7.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=168641) |
| `reddream.xm` | Red Dream | JAM | Metal (general) | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=170064) |
| `knight_of_fire_-_soul_chill.it` | soul chill | Eponasoft | Metal (general) | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=165622) |
| `mega_destruction.xm` | Mega Destruction | Zilly Mike | Rock - Hard | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=50252) |
| `drozerix_-_neon_techno.mod` | Neon Techno | Drozerix | Electronic - Techno | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=178172) |
| `electron_city.it` | Electron City | TheNextElectron | Electronic - Techno | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=191718) |
| `dystopwintr.xm` | Dystopian Winter | JAM | Electronic (general) | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=194101) |
| `hom.xm` | Haunted Occult Mans | JAM | n/a | 9.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=177399) |
| `the_dim_dungeon.xm` | The_Dim_Dungeon | Drozerix | n/a | 9.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=172732) |
| `beyond_-_thecleaner.it` | The Cleaner | Beyond | n/a | 9.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=177316) |
| `supernovaexplosion.it` | Supernova Explosion | Beyond | n/a | 9.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=178594) |
| `kc-basslinetech.xm` | Bassline Techno | Katie Cadet | Electronic - Techno | 9.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=175335) |
| `ghosttown.xm` | GhostTown | JAM | Electronic (general) | — | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=168691) |
| `ambient_starfield.xm` | Ambient Starfield | Drozerix | Electronic - Ambient | 7.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=174160) |
| `necromancers_castle.xm` | Necromancer's_Castle | Drozerix | n/a | 7.0 | [modarchive](https://modarchive.org/index.php?request=view_by_moduleid&query=172786) |

> Лицензию «Public Domain» на The Mod Archive выбирает сам автор модуля. Сэмплы внутри модуля авторы могли взять
> откуда угодно, поэтому перед переносом в игру модуль стоит прослушать и проверить имена сэмплов (ADR-0018, п. 5).

## Где взять ещё (найдено, но не скачано)

| Что | Лицензия | Почему не взяли сейчас |
|---|---|---|
| [Tiny Texture Pack 1](https://opengameart.org/content/tiny-texture-pack-1) (Screaming Brain Studios, 125 текстур × 3 размера) | CC0 | похож на пак 2; 10 МБ в 128×128 |
| [Zortch World Textures](https://opengameart.org/content/zortch-world-textures), [Zortch Unused 1](https://opengameart.org/content/zortch-unused-textures), [2](https://opengameart.org/content/zortch-unused-textures-2), [Zortch 2 Rejected](https://opengameart.org/content/zortch-2-rejected-textures) (mutantleg) | CC0 | 3–26 МБ каждый; стиль как у LAB |
| [Huge Texture-Resource-Pack 1–3](https://opengameart.org/content/huge-texture-resource-pack-part-1) (rubberduck), [ambientCG](https://ambientcg.com), [Poly Haven](https://polyhaven.com) | CC0 | фототекстуры высокого разрешения, сотни МБ; для режима true color, если понадобится |
| [Retro Skyboxes Pack](https://opengameart.org/content/retro-skyboxes-pack) целиком (20 небес) | CC0 | 147 МБ; взяли 8 панорам |
| [Dinosaur Mech Shooter Sprites and Tileset](https://opengameart.org/content/dinosaur-mech-shooter-sprites-and-tileset) (CptDrunkBear) | CC0 | другой жанр (вид сверху) |
| [Oldschool AFPS weapons](https://opengameart.org/content/oldschool-afps-weapons) (drummyfish): 3D-оружие с текстурами | CC0 | 27 МБ; `spritebake` пока без текстур |
| Quaternius: [Sci-Fi Essentials Kit](https://opengameart.org/content/sci-fi-essentials-kit), [Modular Sci-Fi MegaKit](https://opengameart.org/content/modular-sci-fi-megakit), [Animated Mech Pack](https://opengameart.org/content/animated-mech-pack), [Universal Animation Library](https://opengameart.org/content/universal-animation-library) | CC0 | 26–163 МБ; анимации — в FBX/glTF, для `spritebake` нужен экспорт поз в OBJ |
| Kenney: [Space Kit](https://opengameart.org/content/space-kit), [Modular Space Kit](https://opengameart.org/content/modular-space-kit), [Voxel pack](https://opengameart.org/content/voxel-pack) (2D-плитки) | CC0 | текстуры-атласы или 2D; kenney.nl не отдаёт файлы скрипту (403), брали зеркала Kenney на OpenGameArt |
| [The Free Firearm Sound Library](https://opengameart.org/content/the-free-firearm-sound-library) | CC0 | 189 МБ записей настоящего оружия — когда дойдёт до доводки выстрелов |
| [512 Sound Effects (8-bit style)](https://opengameart.org/content/512-sound-effects-8-bit-style) (Juhani Junkala) | CC0 | 20 МБ, стиль 8-бит |
| Juhani Junkala: [5 Chiptunes (Action)](https://opengameart.org/content/5-chiptunes-action), [Boss Battle](https://opengameart.org/content/boss-battle-music), [Post Apocalyptic Wastelands](https://opengameart.org/content/horror-atmosphere) | CC0 | 14–48 МБ |
| nene, cynicmusic: [Opening Theme](https://opengameart.org/content/opening-theme-actionsuspense), [Mysterious](https://opengameart.org/content/mysterious), [Dramatic Boss Encounter](https://opengameart.org/content/dramatic-boss-encounter), [Sinister Boss Appears!](https://opengameart.org/content/sinister-boss-appears) | CC0 | WAV по 7–22 МБ; при надобности перекодировать в OGG |
| [Haydenwoffle .it Soundtrack](https://opengameart.org/content/haydenwoffle-it-soundtrack) | CC0 | детский стиль, 11 МБ |
| Остальные модули Public Domain с The Mod Archive | Public Domain | список — `all_public_domain_modules.tsv` |

## Не брали и почему

- **Расхождение лицензий.** [Gunshot Sounds](https://opengameart.org/content/gunshot-sounds) (Tabasco): на странице
  указано CC0, а внутри архива — «Creative Commons Attribution 3.0» (Vincent Sevedge). Пак убран: при
  расхождении считаем лицензию строже.
- **CC-BY, нужно указывать автора** (ADR-0018, п. 1 — только отдельным решением автора):
  - [LowRes FPS Gun Sprites](https://opengameart.org/content/lowres-fps-gun-sprites);
  - [Retro FPS](https://opengameart.org/content/retro-fps) (phi);
  - [11 male human pain/death sounds](https://opengameart.org/node/2521) (Michel Baradari);
  - [Chaingun, pistol, rifle, shotgun shots](https://opengameart.org/content/chaingun-pistol-rifle-shotgun-shots);
  - библиотеки Little Robot Sound Factory: [Sci-Fi](https://opengameart.org/content/sci-fi-sound-effects-library),
    [Horror](https://opengameart.org/content/horror-sound-effects-library).
- **CC-BY-SA** (производные ассеты — под той же лицензией):
  - [Q009's weapon sounds](https://opengameart.org/content/q009s-weapon-sounds);
  - [DAMAGE](https://opengameart.org/node/163052) и [DEATH](https://opengameart.org/content/death-sounds-male-audio-pack)
    sounds (VoiceBosch).
- **Файлы для других движков:** `.wad` из ключ-карт и `.pk3` из «жабы». Взяты только PNG.
- **Не тот формат:** «Voxel creature pack1» — файлы с расширением `.vox` на деле в формате Qubicle, движок их не
  прочтёт. «Free Voxel Weapon Pack» — тоже Qubicle (`.qb`) и FBX.
- **Ассеты других игр под свободными лицензиями** (Freedoom — BSD, LibreQuake): по ADR-0018 — только отдельным
  решением автора, не брали.
- **Нельзя распространять или недоступно скрипту:**
  - Sonniss GDC Bundle: royalty-free, но не свободная лицензия;
  - FreePD: сайт закрыт;
  - itch.io и poly.pizza: загрузка только из браузера.
