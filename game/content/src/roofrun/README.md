# ROOFRUN → пиксель-арт (`game/content/src/roofrun/`)

Конвейер, который делает спрайты Build-Next из пака автора **ROOFRUN Arena** (Unity 6.3, URP; ADR-0023,
DEVLOG #055). Unity не нужен: префаб и клипы Unity читаются как YAML, модели — FBX через Blender.

| Файл | Что делает |
|---|---|
| `rr_unity.py` | префаб Unity (иерархия Transform, поля компонентов), клипы `.anim` (кривые вращения, позиции, масштаба, эйлеровы; эрмитовы сплайны Unity), позы → мировые матрицы |
| `rr_render.py` | сцена в Blender: руки `SK_RoofrunArms_Manny.fbx` (скиннинг в numpy: поза привязки — из FBX, движение — из клипа), детали оружия жёстко по своим Transform; затвор и магазин следуют за затвором и магазином пака, как `PackRigAdapter`; камера |
| `rr_pixel.py` | рендер 4× → разрешение игры (усреднение 4×4), жёсткая альфа, общая палитра набора (median cut, без дизеринга), тёмный контур по краю силуэта |
| `rr_pistol.py` | пистолет: достать, покой, выстрел, последний выстрел, перезарядка пустая и тактическая, осмотр → `px_*.png` и `frames.json` |
| `rr_game.py` | **кадры для игры** (M15, DEVLOG #056): пистолет — все последовательности (достать, покой, покой с пустым магазином, выстрел ×3, последний выстрел, перезарядка тактическая и пустая, осмотр) с гильзой в рендере; пинок (нога `KickAbility`), толчок руками (`GrabEscape`) → `raw_*.png`, `meta_*.json` (дуло, окно выброса, вспышка) |
| `rr_tiles.py` | рендер `rr_game.py` → тайлы HUD 2048… (`bn_pics.h`): вспышка из `muzzle_atlas` пака у дула, палитра игры (ближайший цвет в Lab), обрезка с привязкой к низу кадра, `xoff`, `fullbright` у кадров со вспышкой → `art/roofrun/*.tga` и `roofrun.tiles` |
| `rr_zombie.py` | зомби (Tripo + клипы ARDY `z_*`, перенос по мировым поворотам костей) → 5 ракурсов ROT5, ортокамера 8° сверху: ходьба, удар, боль, крик, гибель; DEVLOG #059 — пять видов (Office, Paramedic, YoungWoman, Soldier, Brute; у каждого свои клипы ходьбы, бега, удара, крика, гибели) и у всех бег, захват (держит и кусает в шею) и «отброшен»; у Brute — клипы `*_heavy`. Клипы `vid_*` пака (видеозахват, лицензия некоммерческая) не берутся; DEVLOG #062 — ползун (OldWoman): ползёт на брюхе (`z_crawl_belly`), хватает за ногу и кусает (`z_ground_grab_leg`, `z_ground_bite_leg`), гибель — `z_roll_back_to_belly` задом наперёд |
| `rr_ztiles.py` | рендер `rr_zombie.py` → тайлы-спрайты 128×128: первые 67 (ходьба, удар, боль, крик, гибель) — с первого номера, бег, захват и «отброшен» — с `--ext` (у Office — 2304 и 3264, `BN_PIC_ZOMBIE`, `BN_PIC_ZOMBIE_EXT`; остальные — подряд с 3328, 3456, 3584, 3712; ползун — 65 тайлов с 4004, `BN_PIC_ZOMBIE_CRAWLER`); заменяет свои строки `roofrun.tiles` |
| `rr_hero.py` | M15.7 (DEVLOG #059): **герой** — тело игрока (Tripo `hero_commando`, вид A, клипы ARDY героя `h_*`): ноги — из клипа движения, корпус и руки — из клипа оружия (как слои `HeroBody.controller`), ствол пака в правой ладони (`rifle_v2`, `pistol_v2`, точка `GripR`); семейства rifle, pistol, none × стоит, бег ×6, присел, огонь, в воздухе; пинок и гибель — 5 ракурсов ROT5; DEVLOG #065 — корпус и руки во всех позах (стоит, бег, присел, огонь, в воздухе) — из клипа прицеливания `aim`: в зеркале герой держит ствол прямо, как игрок (было `ready` — ствол к полу) |
| `rr_htiles.py` | рендер `rr_hero.py` → тайлы тела игрока 3840…4001 (`BN_PIC_HERO`, `art/roofrun/hero/`), раскладка — `bn.body` в `weapons.lua` |
| `rr_fx.py` | эффекты пака (`Kit/Art/FX`: атласы попаданий и следов пуль, кровь, ошмётки, пятна, дым ствола) → тайлы оформления 2400…2551 (`BN_PIC_FX_*`, рисует `src/fx/wfx.c`, DEVLOG #057): пиксель-арт, палитра игры в Lab, светящиеся — только искры и блик; осколки — по цветам материалов `ImpactFx.cs` |
| `rr_gun.py` | M15.8 (DEVLOG #058): **риг любого ствола пака** (`<ствол>_FPSMC.prefab`, у дробовика `shotgun_ufps_kit.prefab`): руки Manny на клипах пака и наш ствол; перенос `PackRigAdapter` — магазин, помпа, затвор, «повторители», левая рука на цевьё двухзвенным IK, дорожки касаний (кадр — функция состояния и времени, как `Preview()` в Unity) |
| `rr_guns.py` | кадры одного ствола (`smg`, `rifle`, `kr47`, `sniper`, `p19`, `shotgun`): достать, покой, выстрел, перезарядки, осмотр (у дробовика — начало, вставка патрона, конец, накачка; у P-19 — покой и выстрел с пустым) → `raw_<ствол>_*.png`, `meta_*.json`; гильзы в рендере; DEVLOG #060: прицеливание `aim_in`, `aim`, `aim_fire` (`--only aim_in,aim,aim_fire`): риг поворачивается вокруг гнезда прицела пака (`aimSocket`) к линии взгляда в `aimEyeDistance` перед глазом, камера — в глаз с углом `aimViewModelFov` (как ADS пака); у пистолета то же в `rr_game.py`; DEVLOG #065 — в кадрах прицеливания линза коллиматора (деталь `Lens` у GRD-7 и VX-9) прозрачна (материал holdout): сквозь неё виден мир; в метаданных — точка прицела `dot` (ось `Sight`, 1 м вперёд) |
| `rr_grenade.py` | руки с гранатой (`GrenadeRig_Own.prefab`): клипы Start (чека — в левую руку на 0,3 с), Idle, Throw (граната уходит на 0,2 с) |
| `rr_gtiles.py` | рендер `rr_guns.py` и `rr_grenade.py` → тайлы HUD 2560…3199 (`BN_PIC_HUD_SMG…GRENADE`), 8-битные TGA с палитрой игры, вспышка пака по размеру ствола; печатает раскладку для `weapons.lua`; `--aim DIR` — ещё кадры прицеливания всех стволов и пистолета (его рендер переименован в `raw_pistol_*`) → 4096…4319 (`BN_PIC_HUD_AIM_*`, по 32 на ствол); `--melee DIR` — мачете и топор (`rr_melee.py`) → 4320…4447 (`BN_PIC_HUD_MACHETE`, `HUD_AXE`, по 64); DEVLOG #065 — в прицеливании вспышка в 1,7 раза крупнее и только позади ствола (где кадр прозрачен), красная точка коллиматора (светящиеся 243/251) — в окне линзы |
| `rr_melee.py` | DEVLOG #061: **мачете и пожарный топор** в руках (`MeleeRig_machete`, `MeleeRig_fire_axe` из `Player_Arena.prefab`: руки Manny под `ViewModel`, оружие — в правой кисти), клипы `Demo/WeaponRigs/Melee/<оружие>/`: достать, покой, три лёгких удара, замах, держит, тяжёлый удар, блок (к лицу, держит, принял удар) — 62 кадра; длины — `MeleeAbility` пака; угол камеры 60° (`viewModelFov`). Текстур оружия в паке нет — материалы по частям (по узлам префаба: рукоять мачете — резина, головка топора от `HeadCenter` — красная, лезвие у `BladeStart…BladeEnd` — сталь, топорище — жёлтое); `--item файл,tw,th,ширина` — предмет на карте (оружие плашмя, ортокамера) |
| `rr_items.py` | предметы в мире: стволы (тайлы 64×16), патроны к ним (магазины, ящик `ammo_can`, гильзы `shell12`), гранаты (снаряд 76, ящики 87 и 89 — поверх базовых) → 3200…3211; `--melee-raw DIR` — ещё мачете (64×16) и топор (64×32) из рендера `rr_melee.py --item` → 4002, 4003 |
| `rr_boom.py` | взрыв пака (`Explosion_Grenade`): огненный шар 77…80 (поверх базового), остывающий шар, дым, копоть → 3216…3235 (`BN_PIC_FX_FIREBALL…SCORCH`); атласы пака — данные шейдера (альфа, плотность, температура), цвет — как в шейдере (чёрное тело) |
| `rr_sounds.py` | звуки пака → `sounds/roofrun/*.wav` и `roofrun.sounds` (выстрелы ×6, магазин, затвор, сухой щелчок, достать, пинок, толчок, голоса зомби; M15.8 — выстрелы шести стволов, их магазины, затворы, помпа, патрон, чека гранаты; DEVLOG #061 — свист клинка ×4, тяжёлый замах, удары мачете и топора по телу ×4, блок ×2); DEVLOG #065 — выстрел BREACH-12 — два слоя (`shotgun_*` и `Kit/Audio/Weapons/shotgun_shot_*`), мягкое насыщение `tanh`, 1,6 с: громче пистолета |

## Запуск

Нужны Python 3.13 и Blender как модуль (`bpy` 5.3 из PyPI, ~400 МБ) — только чтобы пересобрать спрайты; сборке
игры они не нужны (как ffmpeg для звуков):

```
python3 -m venv /tmp/bpyenv && /tmp/bpyenv/bin/pip install bpy==5.3.1 pillow pyyaml
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_pistol.py <распакованный пак>/Assets/RoofrunArena/ <выход>
```

Пак (архив автора, ~1 ГБ распакованным) в репозиторий не кладётся: конвейер читает его с диска.

Кадры и звуки игры (M15) пересобираются так (`P` — `…/Assets/RoofrunArena/`, `PAL` — палитра игры 256×RGB в
JSON, её даёт `palgen`; результат — в `game/content/`, его собирает CMake: `tilepack build … --rle`, `soundpack`):

```
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_game.py $P /tmp/rr_raw          # ~25 мин на CPU
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_tiles.py /tmp/rr_raw $P $PAL game/content
for z in Office Paramedic YoungWoman Soldier Brute; do                                  # зомби: ~5 мин на вид
  /tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_zombie.py $P $z /tmp/rr_z_$z; done
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_Office $PAL game/content 2304 --ext 3264 --name zombie
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_Paramedic $PAL game/content 3328 --name paramedic
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_YoungWoman $PAL game/content 3456 --name youngwoman
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_Soldier $PAL game/content 3584 --name soldier
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_Brute $PAL game/content 3712 --name brute
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_zombie.py $P OldWoman /tmp/rr_z_OldWoman   # ползун (#062)
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_ztiles.py /tmp/rr_z_OldWoman $PAL game/content 4004 --name crawler
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_hero.py $P /tmp/rr_hero                # герой: ~10 мин
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_htiles.py /tmp/rr_hero $PAL game/content
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_fx.py $P $PAL game/content          # эффекты (после rr_ztiles)
for g in smg rifle kr47 sniper p19 shotgun; do                                            # стволы: ~1 ч на CPU
  /tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_guns.py $P $g /tmp/rr_guns; done
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_grenade.py $P /tmp/rr_guns
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_game.py $P /tmp/rr_paim --only aim_in,aim,aim_fire   # прицел пистолета
for f in /tmp/rr_paim/*; do b=$(basename $f); cp $f /tmp/rr_guns/${b%%_*}_pistol_${b#*_}; done
for k in machete fire_axe; do                                                            # мачете и топор: ~10 мин
  /tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_melee.py $P $k /tmp/rr_melee; done
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_melee.py $P machete /tmp/rr_melee --item /tmp/rr_melee/item_machete.png,64,16,34
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_melee.py $P fire_axe /tmp/rr_melee --item /tmp/rr_melee/item_fire_axe.png,64,32,46
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_gtiles.py /tmp/rr_guns $P $PAL game/content --aim /tmp/rr_guns --melee /tmp/rr_melee
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_items.py $P $PAL game/content --melee-raw /tmp/rr_melee
/tmp/bpyenv/bin/python -I game/content/src/roofrun/rr_boom.py $P $PAL game/content
python3 game/content/src/roofrun/rr_sounds.py $P game/content                           # нужен ffmpeg
```

`rr_tiles.py` пишет `roofrun.tiles` заново, остальные заменяют в нём только свои номера — поэтому порядок такой.
Пакет `roofrun.bntiles` CMake собирает с `--rle --lz` (2,6 МБ вместо 6,9; с героем и пятью видами зомби, DEVLOG #059,
— 3,8 МБ).

## Как устроен кадр
- Камера: глаз рига (голова Manny — начало координат префаба), взгляд вдоль +Z Unity **без наклона**: в покое
  ствол смотрит прямо вперёд (±2°), поэтому сходится в прицел; угол обзора 48° (в Unity у видовой модели 60°),
  камера на 2 см ниже и на 8 см дальше — пистолет справа внизу, видна кисть (автор: «опустить, чтобы одна линия
  по стволу в точку прицела»).
- Перезарядка и осмотр подносят пистолет к лицу (+20 см): на время клипа весь риг плавно опускается на 7 см
  (осмотр — 5 см; вход и выход по 0,3 с), чтобы пистолет оставался в кадре.
- Скрутка предплечья: в клипах пака кости `lowerarm_twist` почти не идут за кистью (кисть доворачивается на ~100°,
  они — на 0–3°), и кожа у запястья перекручивается. Скрутка кисти от позы привязки делится между ними по месту на
  предплечье (`Rig.fix_twist`), как делит её `PackRigAdapter` после IK.
- Свет: три солнца (ключевой сверху справа, мягкий слева, контровой) и слабый фон; Cycles, 32 сэмпла.
- Рендер 1704×960 → 426×240 (кадр игры, ADR-0012); контур — 45 % темнее. Для игры (`rr_tiles.py`) цвета
  переводятся прямо в палитру игры, ближайший в Lab: промежуточные 40 цветов съедали латунь гильзы и рукава.
- Пистолет — корпус из `pistol_v2.fbx` без глушителя, как `pistol_body_nocan` в Unity: детали сетки дальше
  `MuzzleBare` удаляются целиком (срез плоскостью оставлял торец глушителя — «колпачок» на дуле).

## Что не повторено из Unity (и почему не видно)
- IK левой руки на нашу рукоять и «дорожки касаний» `PackRigAdapter`: расхождение — сантиметры, при 426×240 —
  пиксель-два.
- Покачивание при ходьбе и отдача камеры — это делает движок (HUD), а не кадры.
