/*
 * main_loop.c — точка входа и цикл кадра (ADR-0003, spec v2 §3.4).
 *
 *   bn_frame(): события → шаги симуляции по фиксированному часу (60 Гц) →
 *               SW8-кадр → present (палитра в шейдере) → swap.
 * Native: цикл while. Web: emscripten_set_main_loop (requestAnimationFrame).
 *
 * Аргументы командной строки (native):
 *   --headless             без окна и GL (CI)
 *   --seconds N            выйти через N секунд
 *   --expect-tps T         при выходе проверить, что темп симуляции ровно T тиков/с
 *   --dump-frame F.ppm     записать последний SW8-кадр (палитра на CPU)
 *   --dump-every N         с --dump-frame: ещё кадр SW8 каждые N тиков игры (F_ТИК.ppm; проверка оформления)
 *   --fx-stand             стенд оформления (M15.4): каждые полсекунды перед камерой — попадание по очереди
 *                          (стена из 7 материалов, вода, кровь, пинок, гибель, механизм); с --cam смотреть вблизи
 *   --screenshot F.ppm     записать то, что реально вывел GL (проверка present)
 *   --size WxH             размер окна (по умолчанию 960x720)
 *   --no-vsync             без ограничения кадров и вертикальной синхронизации (замеры; то же --no-fps-limit)
 *   --map F                карта: BNMAP или MAP v7/v8 (Build) — только native
 *   --testmap NAME         синтетическая карта: testbed (по умолчанию) | overlap | grid[:N]
 *   --view 3d|map|card     начальный вид: 3D (по умолчанию), карта сверху, тестовый кадр M0
 *   --cam x,y,z,ang,horiz  свободная камера в этой точке (единицы мира, угол Build 0..2047)
 *   --tilt                 начать с наклоном экрана (как клавиша T)
 *   --frame WxH            размер кадра SW8 (ADR-0012): по умолчанию 426x240 (16:9), 640x400 —
 *                          классика 4:3 (у редактора по умолчанию)
 *   --record F.bndemo      записать ввод в демо (при выходе) — только native
 *   --play F.bndemo        проиграть демо (ввод из файла) — только native
 *   --mod DIR              мод (M6): DIR/mod.txt — сценарии, пакеты тайлов, карта (mods.h);
 *                          в браузере — ?mod=NAME (оболочка скачивает mods/NAME)
 *   --content DIR|none     базовый контент игры (ADR-0018): DIR/base.bntiles — тайлы, DIR/base.bnsounds —
 *                          звуки и музыка поверх встроенных процедурных; по умолчанию content/ рядом с
 *                          программой (или в текущем каталоге); none — только процедурные (как до ADR-0018);
 *                          в браузере оболочка скачивает content/ и передаёт --content /content
 *   --scripts DIR          встроенные сценарии читать из DIR (game/scripts) — для правки на лету
 *   --dev                  режим разработки: F5 — перезагрузить сценарии и тайлы, раз в секунду
 *                          проверка, что сценарии не хранят состояние (в debug-сборке — всегда)
 *   --edit                 редактор карт (M7) для загруженной карты; F9 — играть, F9 в игре — назад
 *   --new-map              начать с пустой карты (вместе с --edit)
 *   --tutorial             «Мастерская» (M14, ADR-0022): обучение редактору по урокам (сам включает
 *                          --edit --new-map); F6 — список уроков, F2 — дальше, F3 — показать
 *   --lesson N             вместе с --tutorial (или вместо): сразу урок N (с 1)
 *   --save F.bnmap         куда редактор сохраняет (Ctrl+S); по умолчанию --map .bnmap или edited.bnmap
 *   --export F.bnmap       файл экспорта (Ctrl+E; в браузере — скачивание), по умолчанию export.bnmap
 *   --edit-macro F         проиграть журнал действий редактора (docs/editor.md)
 *   --macro-speed N        строк журнала за кадр (0 — весь журнал сразу, по умолчанию)
 *   --walkthrough          уровень проходит бот (срез; на --testmap portals — экскурсия)
 *   --takeover             вместе с --walkthrough: режим показа — бот ведёт (маршрут без выхода —
 *                          по кругу), игровая клавиша, колесо или мышь — управление игроку
 *   --autoplay N           DEVLOG #066: N секунд не трогали клавиатуру и мышь (последние 5 — отсчёт на экране) —
 *                          дальше играет осторожный бот «среза» с места игрока; клавиша, кнопка или движение мыши —
 *                          управление снова вам
 *   --renderer sw8|gpu|truecolor  3D-вид: SW8 (эталон, по умолчанию; меньшее разрешение — кадр SW8),
 *                          GPU «Millennium» палитрой (M9) или true color (M9.5: тень без ступенек, цветной
 *                          свет, свечение; большее разрешение — кадр ×--gpu-scale); F4 — меньшее ↔ большее
 *                          (SW8 ↔ true color), Shift+F4 — по кругу SW8 → палитра на GPU → true color
 *   --gpu-scale N          true color в N раз крупнее кадра SW8 (1..6, по умолчанию 3 → 1278x720) —
 *                          «большее разрешение» клавиши F4
 *   --tc-fx СПИСОК         эффекты true color через запятую (lights, shadows, fog, bloom; по умолчанию
 *                          все, none — ни одного): сравнить облик и цену
 *   --gpu-check            сравнить GPU с SW8 на тестовых картах (PSNR) и выйти (M9; нужно окно с GL)
 *   --gpu-bench            замер SW8, GPU палитрой и true color на всех картах (мс, вызовы) и выйти (M9.7)
 *   --orbit                с --cam: свободная камера поворачивается на месте; клавиша или мышь — играть героем (N — камера)
 *   (без режима)           только постоянные параметры (--config, --content, --size, --save-dir…) или ничего —
 *                          главное меню движка (DEVLOG #052): Games — режимы (src/ui/modes.c), Settings, Controls,
 *                          Quit; выбранный режим — следующая сессия в том же окне (браузер — Module.onStartMode)
 *   --title                главное меню (так запускает себя сама программа: --title --testmap voxels --cam … --orbit)
 *   --from-menu            режим запущен из главного меню: кончился (бот дошёл) — назад в него
 *   --switch-test A,B,…    проверка: режимы A, B… меню Games по очереди в одной программе (без окна, CTest)
 *   --host-menu            не нужен с DEVLOG #052 («Main menu» в меню по Esc есть всегда), принимается для старых страниц
 *   --fps                  счётчик кадров на экране с самого начала (F8 — вкл./выкл.; в полноэкранном режиме — сам)
 *   --net-local N          M10: игра на N игроков в этом процессе — остальные игроки боты, узлы связаны
 *                          имитатором сети (net_app.h); --net-view K — играть за игрока K (0 — хост)
 *   --net-delay D          задержка ввода в тиках (0 — по замеренной задержке, по умолчанию)
 *   --net-lat MS, --net-jitter MS, --net-loss ПРОМИЛЛЕ  — имитатор: задержка, разброс, потери (туда и обратно)
 *   --net-late MS          хост ждёт опоздавшего не дольше MS, потом подставляет его последний ввод
 *   --net-corrupt T        проверка: испортить своё состояние после тика T — рассинхронизация и дамп
 *   --host N               M10.3: игра по UDP на N игроков, этот компьютер — хост (ждёт N − 1 игроков; Enter —
 *                          начать, не дожидаясь); --port P — порт UDP (по умолчанию 27660)
 *   --join АДРЕС[:ПОРТ]    войти в игру хоста по UDP (адрес — IPv4 или имя компьютера); в браузере — по WebSocket
 *                          (ws://АДРЕС:ПОРТ/net; ?join=auto — к тому, кто отдал страницу)
 *   --web-root DIR         M10.4: хост отдаёт браузерам веб-сборку из DIR (http://адрес:порт/), по умолчанию — web
 *   --net-bot              в сетевой игре свой игрок — бот (проверка без людей)
 *   --log ФАЙЛ             вывод движка — в файл, а не в консоль
 * Клавиши игрока (M4): WASD — ходьба, стрелки ←/→ — поворот, мышь — обзор (клик — захват),
 * Shift — бег, пробел — прыжок, C/Ctrl — присесть, E — «использовать», J — джетпак,
 * PgUp/PgDn — наклон взгляда, Home — горизонт; N — свободная камера (там E/пробел и Q/C —
 * вверх/вниз); F2 — сканлайны, F3 — вид, F4 — разрешение (меньшее ↔ большее), F8 — счётчик кадров,
 * T — наклон экрана, F11/Alt+Enter — полный экран,
 * Esc — отпустить мышь / выход.
 * HUD (M3): прицел и панель — через bn_sw8_rotatesprite; экраны камер наблюдения
 * (спрайты lotag 101) перерисовываются каждый кадр перед 3D-видом.
 *
 * Игрок (M4) живёт в симуляции и получает только bn_input за тик (ADR-0007). Поворот мышью
 * применяется к камере сразу, в кадре (look_ang), а в симуляцию уходит квантованным углом
 * следующего тика. Позиция камеры — из реестра интерполяции (bn_interp) между двумя тиками;
 * телепорт игрока сбрасывает интерполяцию. Свободная камера (N) — состояние приложения, не
 * симуляции.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bn_platform.h"
#include "bn_file.h"
#include "bn_app.h"
#include "core/bn_clock.h"
#include "core/bn_pacer.h"
#include "core/bn_hash.h"
#include "core/bn_fixed.h"
#include "sim/bn_sim.h"
#include "sim/bn_demo.h"
#include "sim/bn_walk.h"
#include "sim/bn_save.h"
#include "config/bn_settings.h"
#include "ui/bn_menu.h"
#include "net_tunnel.h"
#include "render/gl/bn_gpu.h"
#include <math.h>
#include "core/bn_interp.h"
#include "render/palette.h"
#include "render/present.h"
#include "render/sw8/sw8.h"
#include "render/bn_gl.h"
#include "render/sw8/sw8_map2d.h"
#include "render/sw8/sw8_render.h"
#include "render/sw8/sw8_water.h"
#include "render/sw8/sw8_tiles.h"
#include "render/sw8/sw8_pal.h"
#include "render/sw8/sw8_hud.h"
#include "render/sw8/sw8_vox.h"
#include "fps_overlay.h"
#include "fx/bn_wfx.h"
#include "net_app.h"
#include "render/vis/bn_camera.h"
#include "world/bn_world.h"
#include "world/bn_geom.h"
#include "world/bn_ray.h"
#include "world/bn_portal.h"
#include "world/bn_map_io.h"
#include "world/bn_map_validate.h"
#include "world/bn_testmaps.h"
#include "world/bn_pics.h"
#include "game_ui.h"
#include "mods.h"
#include "sim/bn_scripts.h"
#include "edit_app.h"
#include "ui/bn_modes.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#endif
#if defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#endif

#define NS_PER_SEC UINT64_C(1000000000)

/* --tc-fx: эффекты true color (M9.5) */
enum { TC_FX_LIGHTS = 1, TC_FX_SHADOWS = 2, TC_FX_FOG = 4, TC_FX_BLOOM = 8, TC_FX_ALL = 15 };

typedef struct {
    int32_t     headless;
    uint32_t    seconds;        /* 0 — без ограничения */
    uint32_t    expect_tps;     /* 0 — без проверки */
    const char *dump_frame;
    uint32_t    dump_every;       /* DEVLOG #057: с --dump-frame — ещё и кадр каждые N тиков (ИМЯ_ТИК.ppm) */
    int32_t     fx_stand;         /* DEVLOG #057: стенд оформления — попадания перед камерой по кругу */
    const char *screenshot;
    int32_t     win_w, win_h;
    int32_t     fps_limit;      /* DEVLOG #051: не больше 60 кадров/с + вертикальная синхронизация */
    const char *map_path;
    const char *testmap;
    int32_t     view;           /* VIEW_* */
    int32_t     have_cam;
    long        cam[5];         /* x, y, z, угол Build, horiz */
    int32_t     tilt;           /* --tilt: начать с наклоном экрана */
    const char *record;         /* --record */
    const char *play;           /* --play */
    int32_t     walkthrough;    /* --walkthrough: уровень проходит бот (приёмка M5, видно в окне) */
    int32_t     takeover;       /* --takeover: бот ведёт, пока игрок не нажмёт клавишу (режим показа) */
    int32_t     autoplay;       /* --autoplay N (DEVLOG #066): N с не трогали клавиатуру и мышь — играет бот (последние 5 — отсчёт) */
    int32_t     gpu;            /* --renderer: 0 — sw8, 1 — gpu (палитра), 2 — truecolor (M9.5); F4 — sw8 ↔ truecolor */
    int32_t     gpu_scale;      /* --gpu-scale N: true color — в N раз крупнее кадра SW8 (по умолчанию 3) */
    int32_t     tc_fx;          /* --tc-fx: биты TC_FX_* (по умолчанию все) */
    int32_t     gpu_check;      /* --gpu-check: сравнить GPU с SW8 на картах и выйти (M9) */
    int32_t     gpu_bench;      /* --gpu-bench: замер SW8 и GPU на всех картах и выйти (M9.7) */
    int32_t     orbit;          /* --orbit: свободная камера поворачивается на месте (показ, M9.7) */
    int32_t     host_menu;      /* --host-menu (DEVLOG #048): с #052 не нужен — «Main menu» есть всегда */
    int32_t     title;          /* --title (DEVLOG #052): главное меню движка — Games, Settings (запуск без аргументов) */
    int32_t     from_menu;      /* --from-menu: режим запущен из главного меню — кончился, назад в него */
    const char *switch_test;    /* --switch-test A,B,…: проверка смены сессий — по 30 тиков каждый режим */
    int32_t     fps;            /* --fps: счётчик кадров на экране с самого начала (F8 — вкл./выкл.) */
    const char *mod;            /* --mod DIR (M6) */
    const char *content;        /* --content DIR|none (ADR-0018): базовый контент игры; по умолчанию content/ */
    const char *scripts;        /* --scripts DIR */
    int32_t     dev;            /* --dev: F5 и проверка сценариев */
    int32_t     edit;           /* --edit (M7) */
    int32_t     new_map;        /* --new-map */
    int32_t     tutorial;       /* --tutorial (M14) */
    int32_t     lesson;         /* --lesson N: с 1; 0 — список уроков */
    const char *save;           /* --save */
    const char *export_path;    /* --export */
    const char *edit_macro;     /* --edit-macro */
    int32_t     macro_speed;    /* --macro-speed */
    int32_t     frame_w, frame_h; /* --frame WxH: размер кадра SW8 (ADR-0012; по умолчанию 426×240, редактор — 640×400) */
    int32_t     net_local;      /* --net-local N (M10): игроков в процессе, 0 — без сети */
    int32_t     net_view;       /* --net-view K: свой игрок */
    int32_t     net_delay;      /* --net-delay D: 0 — авто */
    int32_t     net_lat, net_jitter, net_loss, net_late;
    uint32_t    net_corrupt;    /* --net-corrupt T: испортить своё состояние после тика T (проверка дампа) */
    int32_t     host;           /* --host N (M10.3): хост игры по UDP на N игроков */
    const char *join;           /* --join АДРЕС[:ПОРТ] */
    int32_t     port;           /* --port P */
    int32_t     net_bot;        /* --net-bot: свой игрок — бот */
    const char *log;            /* --log ФАЙЛ */
    const char *web_root;       /* --web-root DIR (M10.4) */
    const char *save_dir;       /* --save-dir DIR (M11.1): быстрое сохранение — DIR/quick.bnsave (по умолчанию saves) */
    const char *load;           /* --load ФАЙЛ: начать с сохранения */
    uint32_t    save_at;        /* --save-at T: быстрое сохранение после тика T (проверки) */
    const char *config;         /* --config ФАЙЛ (M11.2): настройки; по умолчанию settings.cfg, без окна — нет */
    int32_t     gpu_given;      /* --renderer задан: настройки его не меняют */
    int32_t     fps_limit_given;/* --no-vsync задан: настройка fps_limit на этот запуск не действует */
    int32_t     fov;            /* --fov N (M11.4): угол обзора на этот запуск (0 — из настроек), в файл не пишется */
    int32_t     tunnel;         /* --tunnel (ADR-0016, шаг 1): пока заглушка — отвечает «пока нет» */
    const char *net_password;   /* --net-password (ADR-0016): пока заглушка */
} bn_args;

enum { VIEW_3D = 0, VIEW_MAP = 1, VIEW_CARD = 2, VIEW_COUNT = 3 };
/* DEVLOG #070: кто держит темп кадров (frame_gate) — проверка VSync, VSync (кадр раз в N обновлений экрана), свой таймер */
enum { PACE_PROBE = 0, PACE_VSYNC = 1, PACE_TIMER = 2 };

static struct {
    bn_args       args;
    bn_clock      clock;
    bn_sim_state  sim;
    bn_input      inputs[BN_MAX_PLAYERS];
    bn_palette    pal;
    bn_frame8     frame;
    bn_present   *present;
    int32_t       running;
    int32_t       to_host;        /* DEVLOG #048: остановиться и отдать страницу её главному меню (2 — режим, #052) */
    int32_t       session_frames; /* DEVLOG #052: кадров в этой сессии (--switch-test) */
    char          host_addr[24];  /* DEVLOG #052: адрес хоста в лобби — его набирают остальные (меню, без консоли) */
    int32_t       scanlines;
    int32_t       fullscreen;
    /* мир (M1); M5: map — карта как загружена, world — рабочая копия (эффекты её меняют) */
    bn_world     *map;
    bn_world     *world;
    char          map_label[40];
    int32_t       view;             /* VIEW_* (F3) */
    /* 3D (M2) */
    bn_tileset    tiles;
    bn_sw8_water  water;            /* DEVLOG #054: волна на тайле воды (кадр — свой буфер) */
    bn_voxset     voxels;           /* M9.6 (ADR-0014): модели вокселей тайлов (встроенные + мода) */
    bn_paldata   *paldata;          /* базовая палитра и таблицы 3D-вида (M3) */
    int32_t       shown_pal;        /* какая палитра сейчас загружена в present: 0 — тестовая, 1 — базовая */
    bn_sw8_renderer *renderer;
    bn_camera     cam, cam_prev;    /* свободная камера: текущий и прошлый тик */
    uint32_t      keys;
    bn_sw8_stats  rstats;
    uint64_t      render_ns_win;    /* время 3D-рендера за секундное окно */
    uint32_t      render_n_win;
    uint32_t      render_us;        /* среднее время 3D-кадра за прошлую секунду, мкс */
    int32_t       tilt_on;          /* T: наклон экрана */
    /* игрок (M4) */
    int32_t       noclip;           /* 1 — свободная камера, игрок стоит */
    bn_angle      look_ang;         /* взгляд: применяется к камере сразу */
    int32_t       look_horiz;
    bn_interp     interp;
    int32_t       ip_x, ip_y, ip_z, ip_eye, ip_vdz, ip_wdz;
    uint32_t      seen_teleports;
    int32_t       me;               /* M10: свой игрок (0 без сети) */
    bn_player     view_pl;          /* игрок для камеры: свой из симуляции, в сети — с предсказанием на D тиков */
    bn_netapp     net;              /* M10: сеть (--net-local) */
    int32_t       net_started;
    uint64_t      net_start_ns;     /* когда игра началась (темп игры в итоге) */
    uint32_t      net_restarts;
    /* точность предсказания: где свой игрок окажется после тика T (предсказано) и где оказался */
    int64_t       pred_x[256], pred_y[256];
    uint32_t      pred_tick[256];
    uint32_t      pred_cmp, pred_exact;
    int64_t       pred_err_max, pred_err_sum;
    bn_demo       demo;             /* запись или проигрывание */
    uint32_t      play_pos;
    uint8_t      *tilt_pixels;      /* кадр 3D-вида до поворота */
    /* M5: игровой интерфейс, звук */
    bn_ui         ui;
    /* M15.4: оформление мира (следы попаданий, кровь) и его спрайты-добавки кадра */
    bn_wfx        wfx;
    bn_xsprites   xspr;
    uint32_t      dump_next;        /* --dump-every: следующий тик снимка */
    uint32_t      prev_keys;
    int32_t       shown_flash;      /* в present сейчас палитра со вспышкой */
    bn_walker     walker;           /* --walkthrough */
    bn_bot        bot;              /* M10.3 --net-bot: свой игрок — бот */
    int32_t       net_seen_drop[BN_MAX_PLAYERS];   /* хост: о каком отключении уже сказали */
    uint32_t      net_minute;       /* хост: последняя минута игры, о которой напечатано состояние */
    int32_t       net_said_closed;
    uint32_t      walk_done_tick;   /* M8: тик, когда кончился маршрут без выхода (0 — нет) */
    int32_t       taken;            /* --takeover: управление у игрока (бот больше не ведёт) */
    int32_t       auto_bot;         /* --autoplay: сейчас играет бот (DEVLOG #066) */
    uint64_t      kbd_ns;           /* --autoplay: когда последний раз трогали клавиатуру */
    uint32_t      auto_back_tick;   /* --autoplay: тик, когда управление вернулось игроку (надпись) */
    bn_gpu       *gpu;              /* M9: GPU-бэкенд (есть, если есть GL) */
    int32_t       use_gpu;          /* 3D-вид рисует GPU (F4): 0 — SW8, 1 — палитра, 2 — true color (M9.5) */
    char          notice[48];       /* надпись на пару секунд по центру сверху (F4: «TRUE COLOR 1278x720») */
    uint64_t      notice_until_ns;
    int32_t       notice_frames;    /* и не меньше стольких кадров: у медленного WebGL первые кадры после
                                     * переключения на экран не попадают */
    int32_t       orbit_stopped;    /* M9.7 --orbit: человек взял управление камерой */
    bn_fps_meter  fpsm;             /* счётчик кадров на экране (F8, --fps, полноэкранный режим) */
    int32_t       fps_overlay, fps_before_fs;
    bn_gpu_stats  gstats;
    int32_t       gpu_overlay;      /* кадр этого вывода — слой HUD поверх текстуры GPU (без чтения обратно) */
    int32_t       gpu_readback;     /* нужен 3D-кадр в памяти (--dump-frame при выходе) */
    uint32_t      taken_tick;       /* когда игрок взял управление — подсказка гаснет через 3 с */
    int32_t       laps;             /* --takeover: сколько раз бот прошёл маршрут по кругу */
    /* M6: мод и сценарии */
    bn_mod        mod;
    int32_t       have_mod;
    char          content_dir[600];  /* базовый контент (ADR-0018): пусто — только процедурный */
    struct { int32_t kind; char file[128]; int32_t done; } content_files[32];   /* content.txt: что в нём */
    int32_t       ncontent;
    int32_t       map_music;          /* дорожка музыки карты (map_music_track) */
    uint32_t      content_poll;       /* кадров до следующей проверки музыки, которая ещё не пришла */
    bn_soundpack_loader music_ld;     /* DEVLOG #070: музыка, пришедшая посреди игры, — распаковка частями по кадрам */
    uint8_t      *music_ld_data;      /* её файл (живёт до конца распаковки); NULL — распаковки нет */
    int32_t       music_ld_file;      /* номер в content_files */
    char          mod_map[640];
    bn_scripts   *scripts;          /* набор текущей игры (встроенный или с модом) */
    int32_t       scripts_warned;
    /* M7: редактор */
    int32_t       editing;          /* 1 — кадр редактора; 0 — игра */
    int32_t       from_editor;      /* игра запущена из редактора (F9 — назад) */
    bn_world     *edworld;          /* редактируемая карта */
    char          save_path[512];
    /* M11.1: сохранения */
    int32_t       save_at_done;
    /* M11.2: настройки и привязки клавиш */
    bn_settings   cfg;
    char          cfg_path[600];    /* пусто — без файла (без окна и без --config) */
    int32_t       tc_by_default;    /* DEVLOG #068: true color браузера — умолчание этого запуска (не выбор игрока) */
    uint64_t      ctl_prev;         /* действия прошлого кадра (нажатие — фронт) */
    uint32_t      keys_latch;       /* нажатое с прошлого тика: тик видит и короткое нажатие, и колесо */
    /* M11.3: меню по Esc */
    bn_menu       menu;
    uint32_t      menu_held_prev[BN_KEYSET_WORDS];   /* нажатое прошлого кадра (фронт — для назначения клавиш) */
    int32_t       prev_captured;    /* мышь была захвачена (браузер: потеря pointer lock — меню) */
    uint64_t      menu_auto_ns;     /* меню открылось само (потеря захвата): Esc вслед его не закрывает */
    int32_t       menu_ptr_x, menu_ptr_y;   /* где был указатель: выбор строки — только если мышь двинулась */
    uint64_t      paused_ns;        /* сколько игра стояла на паузе (итог темпа) */
    int32_t       mouse_rem_y;      /* M11.4: остаток движения мыши по вертикали × 100 (чувствительность) */
    bn_tunnel     tunnel;           /* ADR-0016: заглушка */
    int32_t       demo_end_said;    /* --play: хэш на последнем тике демо напечатан */
    /* статистика */
    uint64_t      run_start_ns;     /* первый вызов часов */
    uint64_t      last_clock_ns;    /* время последнего кадра, учтённого часами */
    uint64_t      next_frame_ns;    /* DEVLOG #051: свой таймер (VSync не держит темп): когда пора следующий кадр */
    bn_pacer      pacer;            /* DEVLOG #070: время кадра по сетке периода экрана, кадр раз в N обновлений */
    int32_t       pace_mode;        /* PACE_*: кто держит темп кадров */
    int32_t       pace_left;        /* PACE_PROBE: кадров проверки VSync осталось */
    uint32_t      pace_grid0;       /* кадров на сетке у пейсера на начало окна (проверка и контроль VSync) */
    uint32_t      pace_frames;      /* кадров в окне контроля VSync */
    int32_t       pace_div;         /* делитель, о котором сказано в журнале */
    uint64_t      frame_ns;         /* время этого кадра: часы симуляции, интерполяция, статистика */
    int64_t       last_sim_q16;     /* время симуляции на этом кадре: (tick << 16) + alpha */
    uint64_t      win_start_ns;     /* начало текущего секундного окна */
    int32_t       win_start_alpha;  /* доля тика на начале окна, Q16 */
    uint32_t      win_ticks, win_frames;
    uint32_t      run_ticks;        /* тиков за запуск (тик симуляции сбрасывают перезапуск уровня и загрузка) */
    uint32_t      tps, fps, frames;
    uint32_t      tps_min, tps_max, windows;
    int32_t       exit_code;
} g;

/* ---- DEVLOG #052: сессии — главное меню и режимы в одном окне ----
 * Native: режим, выбранный в меню (Games, Main menu), — следующая «сессия» той же программы: всё, что держала
 * прежняя (мир, карта, тайлы, звук, видеокарта, редактор, сеть), освобождается, окно и настройки остаются, и
 * программа стартует с аргументами режима (bn_modes.h). Браузер: выбор передаётся странице (Module.onStartMode),
 * она запускает новый экземпляр движка с файлами режима (мод, журнал, IndexedDB) — как в DEVLOG #048.
 * Эти переменные — вне g: g обнуляется между сессиями. */
static int    g_quit;                 /* выход из программы (Quit), а не смена режима */
static int    g_switch;               /* после этой сессии — следующая (g_argv) */
static int    g_orig_argc;
static char **g_orig_argv;
static char   g_argbuf[2048];
static char  *g_argv[96];
static int    g_argc;
static char   g_next_id[32], g_next_args[600];
static char   g_title_note[96];       /* главному меню: почему режим не запустился */
static int    g_switch_step;          /* --switch-test: какой режим из списка следующий */
static int    g_exit;                 /* код выхода программы: сессия, не сумевшая начаться, — 1 */
#define SWITCH_TEST_FRAMES 45

/* Аргументы следующей сессии: постоянные параметры первого запуска (настройки, контент, окно, сохранения,
 * проверка без окна) + аргументы режима. «@/путь» — путь от каталога программы. */
static void build_session_argv(const char *mode_args, int from_menu)
{
    static const char *const keep_v[] = { "--config", "--save-dir", "--log", "--content", "--web-root", "--gpu-scale", "--size",
                                          "--port", "--tc-fx", "--scripts", "--switch-test", NULL };
    static const char *const keep_f[] = { "--no-vsync", "--no-fps-limit", "--dev", "--fps", "--headless", NULL };
    size_t used = 0;
    g_argc = 0;
    g_argv[g_argc++] = g_orig_argc > 0 ? g_orig_argv[0] : (char *)"build_next";
    for (int i = 1; i < g_orig_argc && g_argc < 80; ++i) {
        const char *s = g_orig_argv[i];
        int keep = 0, with_value = 0;
        for (int k = 0; keep_f[k]; ++k) if (!strcmp(s, keep_f[k])) keep = 1;
        for (int k = 0; keep_v[k]; ++k) if (!strcmp(s, keep_v[k]) && i + 1 < g_orig_argc) keep = with_value = 1;
        if (!keep) continue;
        g_argv[g_argc++] = g_orig_argv[i];
        if (with_value) g_argv[g_argc++] = g_orig_argv[++i];
    }
    if (from_menu && g_argc < 94) g_argv[g_argc++] = (char *)"--from-menu";
    const char *base = bn_plat_base_dir();
    for (const char *p = mode_args; p && *p && g_argc < 94;) {
        while (*p == ' ') ++p;
        if (!*p) break;
        const char *e = p;
        while (*e && *e != ' ') ++e;
        const int rel = e - p > 2 && p[0] == '@' && p[1] == '/';
        const size_t tl = (size_t)(e - p) - (rel ? 2 : 0);
        /* DEVLOG #054: «@/путь» — сначала от текущего каталога (двойной щелчок по .exe, ярлык, cd — каталог
         * программы): так открывается и папка с русскими буквами; нет там — от каталога программы */
        char relpath[600];
        snprintf(relpath, sizeof relpath, "%.*s", (int)(tl < sizeof relpath ? tl : sizeof relpath - 1), p + (rel ? 2 : 0));
        const char *pre = rel && !bn_path_exists(relpath) ? base : "";
        const size_t pl = strlen(pre);
        if (used + pl + tl + 1 > sizeof g_argbuf) break;
        char *t = g_argbuf + used;
        memcpy(t, pre, pl);
        memcpy(t + pl, p + (rel ? 2 : 0), tl);
        t[pl + tl] = 0;
        used += pl + tl + 1;
        g_argv[g_argc++] = t;
        p = e;
    }
    g_argv[g_argc] = NULL;
}

/* Выбор в меню: запустить режим id с аргументами args (native — следующая сессия, браузер — страница). */
static void start_session(const char *id, const char *args)
{
    printf("[bn] menu: start %s (%s)\n", id, args);
    snprintf(g_next_id, sizeof g_next_id, "%s", id);
    snprintf(g_next_args, sizeof g_next_args, "%s", args);
    if (bn_plat_is_web()) g.to_host = 2;                 /* bn_frame → web_leave → Module.onStartMode */
    else g_switch = 1;                                    /* argv — после освобождения сессии: g.args смотрит в g_argbuf */
    g.running = 0;
}

/* --switch-test A,B,…: проверка смены сессий без окна — каждый режим по SWITCH_TEST_FRAMES кадров, потом выход. */
static void switch_test_next(void)
{
    const char *p = g.args.switch_test;
    for (int i = 0; i < g_switch_step && p; ++i) if ((p = strchr(p, ',')) != NULL) ++p;
    if (!p || !*p) {
        printf("[bn] switch-test: done\n");
        g_quit = 1;
        g.running = 0;
        return;
    }
    char id[32];
    const size_t n = strcspn(p, ",");
    snprintf(id, sizeof id, "%.*s", (int)(n < sizeof id ? n : sizeof id - 1), p);
    ++g_switch_step;
    if (!strcmp(id, "title")) { start_session("title", BN_MODE_TITLE_ARGS); return; }
    const bn_game_mode *m = bn_modes_get(bn_modes_find(id));
    const char *args = m ? (bn_plat_is_web() ? m->web : m->native) : NULL;
    if (!args || !*args) {
        printf("[bn] switch-test: no mode %s\n", id);
        g_exit = 1;
        g_quit = 1;
        g.running = 0;
        return;
    }
    start_session(m->id, args);
}

/* «lights,shadows,fog,bloom» → биты TC_FX_*; none — 0; −1 — ошибка */
static int32_t parse_tc_fx(const char *v)
{
    static const char *const names[4] = { "lights", "shadows", "fog", "bloom" };
    if (!strcmp(v, "none")) return 0;
    int32_t fx = 0;
    while (*v) {
        const size_t n = strcspn(v, ",");
        int k = 0;
        while (k < 4 && !(strlen(names[k]) == n && !strncmp(v, names[k], n))) ++k;
        if (k == 4) { fprintf(stderr, "[bn] --tc-fx: lights, shadows, fog, bloom or none\n"); return -1; }
        fx |= 1 << k;
        v += n;
        if (*v == ',') ++v;
    }
    return fx;
}

/* M9.6 (ADR-0014): встроенные модели вокселей + модели мода; набор — к тайлам. 0 — успех. */
static int load_voxels(void)
{
    char err[512];
    bn_voxset_free(&g.voxels);
    if (bn_voxset_make_builtin(&g.voxels)) { fprintf(stderr, "[bn] voxels: built-in models failed\n"); return -1; }
    if (g.have_mod && bn_mod_load_voxels(&g.mod, &g.voxels, &g.paldata->pal, err, sizeof err)) {
        fprintf(stderr, "[bn] mod: %s\n", err);
        return -1;
    }
    g.tiles.vox = &g.voxels;
    return 0;
}

static void apply_tc_fx(void)
{
    if (!g.gpu) return;
    bn_gpu_set_lights(g.gpu, (g.args.tc_fx & TC_FX_LIGHTS) != 0);
    bn_gpu_set_shadows(g.gpu, (g.args.tc_fx & TC_FX_SHADOWS) != 0);
    bn_gpu_set_fog(g.gpu, (g.args.tc_fx & TC_FX_FOG) != 0);
    bn_gpu_set_bloom(g.gpu, (g.args.tc_fx & TC_FX_BLOOM) != 0);
}

/* Приёмка M4 в браузере: 10 минут игры двух ботов на карте traps — та же свёртка хэшей,
 * что в tests/unit/test_replay.c (BN_REPLAY_TRAPS_FNV). */
uint64_t bn_app_replay_traps(uint32_t ticks)
{
    static bn_sim_state rs;
    bn_world *w = bn_world_create();
    if (!w || bn_testmap_build(w, BN_TESTMAP_TRAPS, 0)) { bn_world_destroy(w); return 0; }
    const uint64_t fold = bn_replay_record_bots(&rs, w, UINT64_C(0x4D34), 2, ticks, NULL, NULL, NULL, NULL);
    bn_world_destroy(w);
    return fold;
}

uint64_t bn_app_slice_walkthrough(uint32_t max_ticks, int32_t *done, uint32_t *ticks)
{
    static bn_sim_state ws;
    bn_walk_result r;
    memset(&r, 0, sizeof r);
    bn_world *m = bn_world_create();
    uint64_t fold = 0;
    if (m && bn_testmap_build(m, BN_TESTMAP_SLICE, 0) == 0) fold = bn_walkthrough_run(&ws, m, 5, max_ticks, NULL, NULL, &r);
    bn_world_destroy(m);
    *done = r.level_done && !r.dead;
    *ticks = r.ticks;
    return fold;
}

/* M9.2: GPU «Millennium» против SW8 — тестовые карты × 6 видов со старта (4 стороны, взгляд
 * вверх и вниз). PSNR — по цветам базовой палитры, плюс доля совпавших индексов; спрайты и решётки
 * — тоже (M9.3). 0 — все виды не хуже порога. */
/* Пороги сверены на Mesa llvmpipe (мин. 46 дБ, 99,7 %) и Chromium SwiftShader (мин. 37,6 дБ, 99,1 %):
 * отличия — «ничьи» на границах текселей и алиасинг вдали, разные у разных реализаций float. */
#define BN_GPU_PSNR_MIN 35.0
#define BN_GPU_SAME_MIN 98.0
/* M9.4: кадр сверки по маршруту бота — каждые 24 тика (и на каждом переходе через стену-портал); в
 * браузере — каждые 96: WebGL2 в CI — программный SwiftShader, 224 кадра там шли до минуты, а весь
 * маршрут и так проходит native-задание CI на Mesa */
#if defined(__EMSCRIPTEN__)
#define BN_GPU_TOUR_STEP 96
#else
#define BN_GPU_TOUR_STEP 24
#endif
/* Порог кадра в движении ниже: ракурсы вдоль осей карты чаще попадают на «ничью» строки потолочной
 * сетки (вся строка на шве текселя — тёмная линия сдвигается на пиксель; Chromium SwiftShader — до
 * 35,5 дБ). Ошибки видимости (чужой сектор, нет окна портала) дают 15–28 дБ — их порог ловит. */
#define BN_GPU_TOUR_PSNR_MIN 32.0
/* M9.7: бюджет кадра GPU (приёмка M9) — вызовов отрисовки и треугольников на кадр (наибольший кадр
 * среди видов сверки, маршрутов ботов и замера; true color — со всеми эффектами) */
#define BN_GPU_DRAWS_MAX 300
#define BN_GPU_TRIS_MAX  600000

/* PSNR по цветам базовой палитры и доля совпавших индексов (%). */
static double frame_psnr(const uint8_t *pa, const uint8_t *pb, int32_t n, double *same_pct)
{
    double se = 0.0;
    int64_t same = 0;
    for (int32_t p = 0; p < n; ++p) {
        const uint8_t *ca = g.paldata->pal.rgb[pa[p]], *cb = g.paldata->pal.rgb[pb[p]];
        same += pa[p] == pb[p];
        for (int ch = 0; ch < 3; ++ch) { const double d = (double)ca[ch] - (double)cb[ch]; se += d * d; }
    }
    *same_pct = 100.0 * (double)same / (double)n;
    const double mse = se / (3.0 * n);
    return mse <= 0.0 ? 99.0 : 10.0 * log10(255.0 * 255.0 / mse);
}

/* То же для кадра true color (rgb — W·H·3): «совпал» — каждый канал не дальше 2 от цвета палитры. */
static double frame_psnr_rgb(const uint8_t *pa, const uint8_t *rgb, int32_t n, double *same_pct)
{
    double se = 0.0;
    int64_t same = 0;
    for (int32_t p = 0; p < n; ++p) {
        const uint8_t *ca = g.paldata->pal.rgb[pa[p]], *cb = rgb + 3 * (size_t)p;
        int ok = 1;
        for (int ch = 0; ch < 3; ++ch) {
            const double d = (double)ca[ch] - (double)cb[ch];
            se += d * d;
            if (d > 2.0 || d < -2.0) ok = 0;
        }
        same += ok;
    }
    *same_pct = 100.0 * (double)same / (double)n;
    const double mse = se / (3.0 * n);
    return mse <= 0.0 ? 99.0 : 10.0 * log10(255.0 * 255.0 / mse);
}

/* M9.4: сверка на ходу — бот проходит экскурсию по порталам (будка, петля, этажи, бассейн), на
 * каждом BN_GPU_TOUR_STEP-м тике и на тиках перехода через стену-портал кадр GPU сравнивается с SW8
 * (камера — глаза игрока, как в игре; своё тело невидимо). */
/* M9.7: наибольший кадр GPU среди видов сверки и маршрутов — вызовы, треугольники, виды, спрайты */
typedef struct { int32_t draws, tris, views, sprites; char where[64]; } gpu_peak;
static gpu_peak g_peak;

static void peak_add(const bn_gpu_stats *st, const char *what, int32_t v)
{
    if (st->draws > g_peak.draws) {
        g_peak.draws = st->draws;
        snprintf(g_peak.where, sizeof g_peak.where, "%s %d", what, (int)v);
    }
    if (st->triangles > g_peak.tris) g_peak.tris = st->triangles;
    if (st->views > g_peak.views) g_peak.views = st->views;
    if (st->sprites > g_peak.sprites) g_peak.sprites = st->sprites;
}

typedef struct {
    bn_frame8 fa, fb;
    int32_t   frames, bad, gl_fail, worst_tick, dumped;
    uint32_t  tp;                 /* счётчик переходов игрока на прошлом тике */
    double    worst, sum, same_sum;
    const char *label;            /* M9.7: маршрут (portals, slice) — для файлов и бюджета */
} gpu_tour_ctx;

static void gpu_tour_check(void *ctx, const bn_sim_state *s, uint32_t tick)
{
    gpu_tour_ctx *t = (gpu_tour_ctx *)ctx;
    const bn_player *pl = &s->players[0];
    const int seam = pl->teleports != t->tp;
    t->tp = pl->teleports;
    if (!seam && tick % BN_GPU_TOUR_STEP != 0) return;
    bn_world *w = (bn_world *)s->world;
    bn_camera c;
    c.x = (bn_coord)(pl->x_q8 >> 8);
    c.y = (bn_coord)(pl->y_q8 >> 8);
    c.z = bn_player_eye_z(pl);
    c.ang = pl->ang;
    c.horiz = pl->horiz;
    int64_t ex = bn_shl64(c.x, 8), ey = bn_shl64(c.y, 8);
    int32_t ez = c.z;
    bn_xform acc;
    const int32_t hint = bn_portal_settle_z(w, pl->sector, &ex, &ey, &ez, &acc);
    if (!bn_xform_is_identity(&acc)) {
        c.x = (bn_coord)(ex >> 8);
        c.y = (bn_coord)(ey >> 8);
        c.z = ez;
        c.ang = bn_xform_angle(&acc, c.ang);
    }
    int32_t sc = bn_updatesector_z(w, c.x, c.y, c.z, hint);
    if (sc < 0) sc = bn_updatesector(w, c.x, c.y, hint);
    c.sector = sc >= 0 ? sc : hint;
    if (c.sector < 0) return;
    const int32_t body = pl->body;
    uint16_t cs = 0;
    if (body >= 0) { cs = w->sprites[body].cstat; w->sprites[body].cstat |= BN_SPR_INVISIBLE; }
    bn_sw8_render_view(g.renderer, &t->fa, w, &c, NULL, NULL);
    bn_gpu_stats gst;
    memset(&gst, 0, sizeof gst);
    const int ok = bn_gpu_render_view(g.gpu, &t->fb, w, &c, &gst) == 0;
    if (ok) peak_add(&gst, t->label, (int32_t)tick);
    if (body >= 0) w->sprites[body].cstat = cs;
    if (!ok) { t->gl_fail++; return; }
    double same;
    const double psnr = frame_psnr(t->fa.pixels, t->fb.pixels, t->fa.width * t->fa.height, &same);
    if (psnr < t->worst) { t->worst = psnr; t->worst_tick = (int32_t)tick; }
    /* BN_GPU_DUMP и BN_GPU_TOUR_TICK=N — кадры SW8 и GPU этого тика маршрута (PPM) */
    const char *dump = getenv("BN_GPU_DUMP"), *want = getenv("BN_GPU_TOUR_TICK");
    if (dump && *dump && want && (uint32_t)atoi(want) == tick && !t->dumped) {
        for (int kind = 0; kind < 2; ++kind) {
            char path[512];
            snprintf(path, sizeof path, "%s/tour-%s-%u-%s.ppm", dump, t->label, tick, kind ? "gpu" : "sw8");
            FILE *fp = bn_fopen(path, "wb");
            if (!fp) continue;
            fprintf(fp, "P6 %d %d 255\n", (int)t->fa.width, (int)t->fa.height);
            const uint8_t *px = kind ? t->fb.pixels : t->fa.pixels;
            for (int32_t p = 0; p < t->fa.width * t->fa.height; ++p) fwrite(g.paldata->pal.rgb[px[p]], 1, 3, fp);
            fclose(fp);
        }
        t->dumped = 1;
    }
    if (psnr < BN_GPU_TOUR_PSNR_MIN) {
        t->bad++;
        printf("[bn] gpu-check tour %s tick %u: PSNR %.1f dB, same pixels %.1f%% (camera %d,%d,%d angle %d horiz %d sector %d)\n",
               t->label, tick, psnr, same, (int)c.x, (int)c.y, (int)c.z, (int)bn_angle_to_build(c.ang), (int)c.horiz, (int)c.sector);
    }
    t->sum += psnr;
    t->same_sum += same;
    t->frames++;
}

/* Маршрут бота по карте: на ходу кадр GPU сверяется с SW8 (M9.4 — порталы, M9.7 — весь «срез»:
 * двери, лифты, враги, снаряды, взрывы, вода, телепорт). Возвращает число нарушений. */
static int32_t gpu_tour(bn_world *w, const char *label, const char *what, bn_testmap_id map, const bn_walk_step *route,
                        int32_t nsteps, uint32_t max_ticks, bn_frame8 fa, bn_frame8 fb)
{
    gpu_tour_ctx tour;
    memset(&tour, 0, sizeof tour);
    tour.fa = fa;
    tour.fb = fb;
    tour.worst = 99.0;
    tour.label = label;
    static bn_sim_state ws;
    bn_walk_result r;
    memset(&r, 0, sizeof r);
    int32_t bad = 0;
    if (bn_testmap_build(w, map, 0) == 0)
        (void)bn_walkthrough_route(&ws, w, route, nsteps, 8, max_ticks, NULL, NULL, &r, gpu_tour_check, &tour);
    const int done = (r.route_done || r.level_done) && !r.dead && !r.failed;   /* экскурсия — до END, уровень — до выхода */
    printf("[bn] gpu-check tour (%s, %u ticks, done %d, kills %d/%d): %d frames, PSNR min %.1f dB, "
           "mean %.1f dB, same pixels %.2f%% on average (thresholds %.0f dB, %.0f%%), below threshold %d; worst at tick %d\n",
           what, r.ticks, done, (int)r.kills, (int)r.kills_total, (int)tour.frames, tour.frames ? tour.worst : 0.0,
           tour.frames ? tour.sum / tour.frames : 0.0, tour.frames ? tour.same_sum / tour.frames : 0.0,
           BN_GPU_TOUR_PSNR_MIN, BN_GPU_SAME_MIN, (int)tour.bad, (int)tour.worst_tick);
    if (!done || tour.frames == 0) bad++;
    bad += tour.bad + tour.gl_fail;
    if (tour.frames && tour.same_sum / tour.frames < BN_GPU_SAME_MIN) bad++;
    return bad;
}

/* M9.7: замер кадра одной камеры — SW8, GPU палитрой (кадр W×H) и true color (×gpu_scale, все
 * эффекты): прогрев, затем frames кадров; «CPU» — подготовка кадра на CPU (сетка и таблицы, оракул
 * SW8, спрайты, свет — без растеризации), «кадр» — до glFinish (у программных растеризаторов Mesa
 * llvmpipe и SwiftShader это работа CPU, не видеокарты). */
typedef struct { double sw8, cpu[2], total[2], frag[2]; bn_gpu_stats st[2]; int32_t w[2], h[2]; } gpu_bench_row;

static void gpu_bench_cam(bn_world *w, const bn_camera *c, int32_t W, int32_t H, int32_t frames, bn_frame8 *fa,
                          gpu_bench_row *row)
{
    memset(row, 0, sizeof *row);
    uint64_t t0 = bn_plat_time_ns();
    for (int32_t i = 0; i < frames; ++i) bn_sw8_render_view(g.renderer, fa, w, c, NULL, NULL);
    row->sw8 = (double)(bn_plat_time_ns() - t0) / 1e6 / frames;
    for (int mode = 0; mode < 2; ++mode) {
        const int32_t s = mode ? g.args.gpu_scale : 1;
        bn_gpu_set_truecolor(g.gpu, mode, 0);
        row->w[mode] = W * s;
        row->h[mode] = H * s;
        bn_gpu_stats st;
        (void)bn_gpu_render(g.gpu, w, c, W * s, H * s, &st);              /* прогрев: сетки, таблицы, шейдеры */
        glFinish();
        uint64_t prep = 0, total = 0;
        bn_gpu_set_clock(g.gpu, bn_plat_time_ns);
        for (int32_t i = 0; i < frames; ++i) {
            const uint64_t a = bn_plat_time_ns();
            (void)bn_gpu_render(g.gpu, w, c, W * s, H * s, &row->st[mode]);
            glFinish();
            const uint64_t e = bn_plat_time_ns();
            prep += (uint64_t)row->st[mode].prep_us;
            total += e - a;
        }
        bn_gpu_set_clock(g.gpu, NULL);
        row->cpu[mode] = (double)prep / 1e3 / frames;
        row->total[mode] = (double)total / 1e6 / frames;
        /* DEVLOG #070: перерисовка — вызовов фрагментного шейдера прохода мира на пиксель кадра (native, если есть счётчик) */
        bn_gpu_set_frag_stats(g.gpu, 1);
        (void)bn_gpu_render(g.gpu, w, c, W * s, H * s, NULL);
        row->frag[mode] = (double)bn_gpu_frag_world(g.gpu) / ((double)W * s * (double)H * s);
        bn_gpu_set_frag_stats(g.gpu, 0);
    }
    bn_gpu_set_truecolor(g.gpu, g.use_gpu == 2, 0);
}

/* Замер на всех картах (камера старта) и прицельных видах — таблица в журнал. */
static void gpu_bench_all(bn_world *w, int32_t W, int32_t H, int32_t frames, bn_frame8 *fa)
{
    static const struct { const char *name; bn_testmap_id id; int32_t x, y, z, ang, horiz; } cams[] = {
        { "testbed", BN_TESTMAP_TESTBED, 0, 0, 0, -1, 0 }, { "showcase", BN_TESTMAP_SHOWCASE, 0, 0, 0, -1, 0 },
        { "traps", BN_TESTMAP_TRAPS, 0, 0, 0, -1, 0 }, { "zoo", BN_TESTMAP_ZOO, 0, 0, 0, -1, 0 },
        { "slice", BN_TESTMAP_SLICE, 0, 0, 0, -1, 0 }, { "portals", BN_TESTMAP_PORTALS, 0, 0, 0, -1, 0 },
        { "spiral", BN_TESTMAP_SPIRAL, 1300, 768, -10240, 1024, 0 }, { "voxels", BN_TESTMAP_VOXELS, 0, 0, 0, -1, 0 },
        { "mirrors", BN_TESTMAP_SHOWCASE, -1280, 2800, -8192, 1536, 0 },
        { "atrium", BN_TESTMAP_PORTALS, 2300, 2560, -10240, 0, 180 },
        { "vox-close", BN_TESTMAP_VOXELS, 1700, 2900, -4000, 1350, -40 },
    };
    printf("[bn] gpu-bench: %d frame(s) per camera after warm-up; CPU = frame preparation on the CPU (tables, SW8 "
           "visibility, sprites, lights), frame = until glFinish (%s)\n", (int)frames, (const char *)glGetString(GL_RENDERER));
    for (int32_t k = 0; k < (int32_t)(sizeof cams / sizeof cams[0]); ++k) {
        if (bn_testmap_build(w, cams[k].id, 0)) continue;
        bn_camera c;
        if (cams[k].ang < 0) {
            c.x = w->start.x; c.y = w->start.y; c.z = w->start.z; c.ang = w->start.ang; c.horiz = 0;
        } else {
            c.x = cams[k].x; c.y = cams[k].y; c.z = cams[k].z; c.ang = bn_angle_from_build(cams[k].ang); c.horiz = cams[k].horiz;
        }
        c.sector = bn_updatesector_z(w, c.x, c.y, c.z, w->start.sector);
        if (c.sector < 0) continue;
        gpu_bench_row r;
        gpu_bench_cam(w, &c, W, H, frames, fa, &r);
        printf("[bn] gpu-bench %-10s SW8 %dx%d %6.2f ms | palette: %3d draws %6d tris %2d views, CPU %6.2f ms, frame %6.2f ms"
               " | true color %dx%d: %3d draws %6d tris, CPU %6.2f ms, frame %7.2f ms | fragments per pixel %.2f / %.2f\n",
               cams[k].name, (int)W, (int)H, r.sw8, (int)r.st[0].draws, (int)r.st[0].triangles, (int)r.st[0].views, r.cpu[0],
               r.total[0], (int)r.w[1], (int)r.h[1], (int)r.st[1].draws, (int)r.st[1].triangles, r.cpu[1], r.total[1],
               r.frag[0], r.frag[1]);
        peak_add(&r.st[1], "bench true color", k);
    }
}

uint32_t bn_app_net_tick(void)
{
    return g.net.active ? bn_netapp_session(&g.net)->next_sim : g.sim.tick;
}

int32_t bn_app_set_fps_overlay(int32_t on)
{
    const int32_t was = g.fps_overlay;
    if (on >= 0) g.fps_overlay = on ? 1 : 0;         /* −1 — только узнать */
    return was;
}

int bn_app_gpu_bench(int32_t fw, int32_t fh, int32_t frames)
{
    if (!g.gpu || !g.renderer) return -1;
    bn_world *w = bn_world_create();
    const int32_t W = fw > 0 ? fw : g.frame.width, H = fh > 0 ? fh : g.frame.height;
    uint8_t *pa = (uint8_t *)malloc((size_t)W * (size_t)H);
    if (!w || !pa) { bn_world_destroy(w); free(pa); return -1; }
    bn_frame8 fa = { pa, W, H, W };
    gpu_bench_all(w, W, H, frames, &fa);
    bn_world_destroy(w);
    free(pa);
    return 0;
}

int bn_app_gpu_check(int32_t fw, int32_t fh, int32_t *min_psnr_x100, int32_t *nviews)
{
    static const struct { const char *name; bn_testmap_id id; int32_t param; } maps[] = {
        { "testbed", BN_TESTMAP_TESTBED, 0 }, { "showcase", BN_TESTMAP_SHOWCASE, 0 }, { "traps", BN_TESTMAP_TRAPS, 0 },
        { "zoo", BN_TESTMAP_ZOO, 0 }, { "slice", BN_TESTMAP_SLICE, 0 }, { "grid:8", BN_TESTMAP_GRID, 8 },
        { "portals", BN_TESTMAP_PORTALS, 0 }, { "voxels", BN_TESTMAP_VOXELS, 0 },
    };
    /* M9.4: прицельные виды — перекрывающиеся секторы (два «этажа» с одним контуром; «спираль» —
     * коридор в той же комнате на той же высоте), зеркала (зал:
     * зеркало в зеркале), порталы M8 (будка, тамбур, петля, этажи TROR сверху и снизу, бассейн сверху
     * и из-под воды); x, y, z, угол Build, horiz */
    static const struct { const char *name; bn_testmap_id id; int32_t x, y, z, ang, horiz; } spots[] = {
        { "overlap-lo", BN_TESTMAP_OVERLAP, 512, 512, -4096, 0, 0 },
        { "overlap-hi", BN_TESTMAP_OVERLAP, 512, 512, -20000, 0, 0 },
        { "overlap-up", BN_TESTMAP_OVERLAP, 512, 512, -4096, 0, 150 },
        { "spiral-a", BN_TESTMAP_SPIRAL, 1300, 768, -10240, 1024, 0 },
        { "spiral-a2", BN_TESTMAP_SPIRAL, 1400, 1400, -10240, 1200, 0 },
        { "spiral-c5", BN_TESTMAP_SPIRAL, -256, 768, -10240, 0, 0 },
        { "spiral-c4", BN_TESTMAP_SPIRAL, -768, 2200, -10240, 1536, 0 },
        { "mirrors", BN_TESTMAP_SHOWCASE, -1280, 2800, -8192, 1536, 0 },
        { "house", BN_TESTMAP_SHOWCASE, 2048, -300, -8192, 1536, 0 },
        { "booth", BN_TESTMAP_PORTALS, -2560, 3200, -10240, 1536, 0 },
        { "hall", BN_TESTMAP_PORTALS, -14336, 800, -10240, 1536, 0 },
        { "loop-j", BN_TESTMAP_PORTALS, -1400, -256, -10240, 0, 0 },
        { "loop-c1", BN_TESTMAP_PORTALS, 1280, -2400, -10240, 512, 0 },
        { "floor3", BN_TESTMAP_PORTALS, 1600, 2560, -43008, 0, -120 },
        { "atrium", BN_TESTMAP_PORTALS, 2300, 2560, -10240, 0, 180 },
        { "pool", BN_TESTMAP_PORTALS, -2560, 5300, -9000, 512, -110 },
        { "underwater", BN_TESTMAP_PORTALS, -2560, 6000, 4000, 512, 120 },
        /* M9.6 (ADR-0014): воксели — вплотную, полупрозрачная модель и ключ, ниша (срез по потолку),
         * зеркало, сверху вниз (верхние грани и AO) */
        { "vox-close", BN_TESTMAP_VOXELS, 1700, 2900, -4000, 1350, -40 },
        { "vox-crates", BN_TESTMAP_VOXELS, 3000, 1200, -6000, 512, -30 },
        { "vox-alcove", BN_TESTMAP_VOXELS, 3800, 1500, -6000, 0, 0 },
        { "vox-mirror", BN_TESTMAP_VOXELS, 2048, 1000, -6000, 1536, 0 },
        { "vox-top", BN_TESTMAP_VOXELS, 1300, 2700, -9000, 1600, -140 },
    };
    const int32_t nmaps = (int32_t)(sizeof maps / sizeof maps[0]), nspots = (int32_t)(sizeof spots / sizeof spots[0]);
    if (min_psnr_x100) *min_psnr_x100 = 0;
    if (nviews) *nviews = 0;
    if (!g.gpu || !g.renderer) return -1;
    bn_world *w = bn_world_create();
    const int32_t W = fw > 0 ? fw : g.frame.width, H = fh > 0 ? fh : g.frame.height;
    printf("[bn] gpu-check: frame %dx%d\n", (int)W, (int)H);
    uint8_t *tc_rgb = (uint8_t *)malloc((size_t)W * (size_t)H * 3);
    double tc_worst = 99.0, tc_sum = 0.0, tc_same_sum = 0.0;
    int32_t tc_n = 0;
    uint8_t *pa = (uint8_t *)malloc((size_t)W * (size_t)H), *pb = (uint8_t *)malloc((size_t)W * (size_t)H);
    if (!w || !pa || !pb) { bn_world_destroy(w); free(pa); free(pb); return -1; }
    bn_frame8 fa = { pa, W, H, W }, fb = { pa, W, H, W };
    fb.pixels = pb;
    double worst = 1e9, sum = 0.0, same_sum = 0.0;
    int32_t n = 0, bad = 0, skipped = 0;
    for (int32_t k = 0; k < nmaps + nspots; ++k) {
        const int spot = k >= nmaps;
        const char *name = spot ? spots[k - nmaps].name : maps[k].name;
        if (bn_testmap_build(w, spot ? spots[k - nmaps].id : maps[k].id, spot ? 0 : maps[k].param)) continue;
        bn_coord cz, fz;
        const int32_t ss = w->start.sector >= 0 ? w->start.sector : bn_updatesector(w, w->start.x, w->start.y, -1);
        if (ss < 0) continue;
        bn_getzsofslope(w, ss, w->start.x, w->start.y, &cz, &fz);
        for (int v = 0; v < (spot ? 1 : 6); ++v) {
            bn_camera c;
            if (spot) {
                c.x = spots[k - nmaps].x;
                c.y = spots[k - nmaps].y;
                c.z = spots[k - nmaps].z;
                c.ang = bn_angle_from_build(spots[k - nmaps].ang);
                c.horiz = spots[k - nmaps].horiz;
                c.sector = bn_updatesector_z(w, c.x, c.y, c.z, -1);
                if (c.sector < 0) continue;
            } else {
                c.x = w->start.x;
                c.y = w->start.y;
                c.z = fz - 10240;
                if (c.z < cz + 512) c.z = cz + 512;
                c.ang = w->start.ang + (bn_angle)(v < 4 ? v : 0) * BN_ANG_90;
                c.horiz = v == 4 ? -100 : (v == 5 ? 100 : 0);
                c.sector = bn_updatesector_z(w, c.x, c.y, c.z, ss);
            }
            bn_sw8_stats sst;
            bn_sw8_render_view(g.renderer, &fa, w, &c, NULL, &sst);
            const int nested = sst.mirrors > 0;            /* вложенные виды SW8 (порталы, зеркала) — с M9.4 считаются */
            bn_gpu_stats gst;
            memset(&gst, 0, sizeof gst);
            if (bn_gpu_render_view(g.gpu, &fb, w, &c, &gst)) { bad++; continue; }
            peak_add(&gst, name, v);
            /* карта владельцев, развёрнутая GPU, — та же, что у SW8 (ADR-0011) */
            const int32_t own_bad = bn_gpu_owner_mismatch(g.gpu);
            if (own_bad != 0) {
                printf("[bn] gpu-check %s view %d: owner map differs from SW8 in %d pixels\n", name, v, (int)own_bad);
                bad++;
            }
            double same_pct;
            const double psnr = frame_psnr(pa, pb, W * H, &same_pct);
            printf("[bn] gpu-check %-10s view %d: PSNR %5.1f dB, same pixels %5.1f%%%s\n", name, v, psnr, same_pct,
                   nested ? " (portals or mirrors)" : "");
            /* M9.5: true color в точном режиме (тень Build ступенями, без тона) — цвета SW8. В браузере
             * (CI — программный SwiftShader) — первый вид карты и прицельные, все — у native */
#if defined(__EMSCRIPTEN__)
            const int tc_this = spot || v == 0;
#else
            const int tc_this = 1;
#endif
            if (tc_rgb && tc_this) {
                bn_gpu_set_truecolor(g.gpu, 1, 1);
                double tc_same = 0.0;
                if (bn_gpu_render(g.gpu, w, &c, W, H, NULL) == 0 && bn_gpu_read_rgb(g.gpu, tc_rgb) == 0) {
                    const double tp = frame_psnr_rgb(pa, tc_rgb, W * H, &tc_same);
                    const char *dump = getenv("BN_GPU_DUMP");
                    if (dump && *dump) {                       /* кадр true color рядом с кадрами SW8 и GPU */
                        char path[512];
                        snprintf(path, sizeof path, "%s/%s-%d-tc.ppm", dump, name[0] == 'g' ? "grid" : name, v);
                        FILE *fp = bn_fopen(path, "wb");
                        if (fp) { fprintf(fp, "P6 %d %d 255\n", (int)W, (int)H); fwrite(tc_rgb, 1, (size_t)W * (size_t)H * 3, fp); fclose(fp); }
                    }
                    if (tp < tc_worst) tc_worst = tp;
                    if (tp < BN_GPU_PSNR_MIN) {
                        printf("[bn] gpu-check %s view %d: true color %.1f dB, same pixels %.1f%%\n", name, v, tp, tc_same);
                        bad++;
                    }
                    tc_sum += tp;
                    tc_same_sum += tc_same;
                    tc_n++;
                } else bad++;
                bn_gpu_set_truecolor(g.gpu, 0, 0);
            }
            if (nested) skipped++;
            /* BN_GPU_DUMP=каталог — кадры SW8, GPU и отличия (красным) в PPM для разбора */
            const char *dump = getenv("BN_GPU_DUMP");
            if (dump && *dump) {
                for (int kind = 0; kind < 3; ++kind) {
                    char path[512];
                    snprintf(path, sizeof path, "%s/%s-%d-%s.ppm", dump, name[0] == 'g' ? "grid" : name, v,
                             kind == 0 ? "sw8" : (kind == 1 ? "gpu" : "diff"));
                    FILE *fp = bn_fopen(path, "wb");
                    if (!fp) continue;
                    fprintf(fp, "P6 %d %d 255\n", (int)W, (int)H);
                    for (int32_t p = 0; p < W * H; ++p) {
                        uint8_t rgb[3];
                        const uint8_t *src = g.paldata->pal.rgb[kind == 1 ? pb[p] : pa[p]];
                        rgb[0] = src[0]; rgb[1] = src[1]; rgb[2] = src[2];
                        if (kind == 2) {
                            const uint8_t gray = (uint8_t)((src[0] + src[1] + src[2]) / 6);
                            rgb[0] = rgb[1] = rgb[2] = gray;
                            if (pa[p] != pb[p]) { rgb[0] = 255; rgb[1] = 0; rgb[2] = 0; }
                        }
                        fwrite(rgb, 1, 3, fp);
                    }
                    fclose(fp);
                }
            }
            if (psnr < worst) worst = psnr;
            if (psnr < BN_GPU_PSNR_MIN) bad++;
            sum += psnr;
            same_sum += same_pct;
            n++;
        }
    }
    /* M9.4: на ходу — экскурсия бота по порталам; M9.7 (приёмка): прохождение «среза» ботом целиком */
    {
        int32_t nsteps = 0;
        const bn_walk_step *route = bn_walk_route_portals(&nsteps);
        bad += gpu_tour(w, "portals", "bot through the portals", BN_TESTMAP_PORTALS, route, nsteps, 8000, fa, fb);
        route = bn_walk_route_slice(&nsteps);
        bad += gpu_tour(w, "slice", "bot through the slice level", BN_TESTMAP_SLICE, route, nsteps, 21600, fa, fb);   /* DEVLOG #066: осторожный бот — ~10000 тиков */
    }
    if (tc_n)
        printf("[bn] gpu-check true color (exact Build shading): %d views, PSNR min %.1f dB, mean %.1f dB, same pixels %.2f%% "
               "on average\n", (int)tc_n, tc_worst, tc_sum / tc_n, tc_same_sum / tc_n);
    if (tc_n && tc_same_sum / tc_n < BN_GPU_SAME_MIN) bad++;
    /* M9.5 свет, тени, свечение и туман (ADR-0013): «витрина» со старта (фонари, навес «тревога»):
     * источники найдены, со светом кадр светлее, тени свет только отнимают (но не весь), со свечением
     * ещё светлее; туман окрашивает навес в красный */
    if (tc_rgb && bn_testmap_build(w, BN_TESTMAP_SHOWCASE, 0) == 0) {
        bn_camera c;
        c.x = 2048; c.y = 3800; c.z = -8192; c.ang = bn_angle_from_build(1536); c.horiz = 0;
        c.sector = bn_updatesector_z(w, c.x, c.y, c.z, -1);
        enum { TC_STEPS = 5 };
        static const char *const step_name[TC_STEPS] = { "flat", "lights", "shadows", "bloom", "fog" };
        double lum[TC_STEPS] = { 0.0, 0.0, 0.0, 0.0, 0.0 }, red = 0.0, green = 0.0;
        int32_t nl = 0, ns = 0, fogged = 0;
        uint8_t *prev = (uint8_t *)malloc((size_t)W * H * 3);
        const char *dump = getenv("BN_GPU_DUMP");
        bn_gpu_set_truecolor(g.gpu, 1, 0);
        for (int k = 0; k < TC_STEPS && prev; ++k) {
            bn_gpu_set_lights(g.gpu, k > 0);
            bn_gpu_set_shadows(g.gpu, k > 1);
            bn_gpu_set_bloom(g.gpu, k > 2);
            bn_gpu_set_fog(g.gpu, k > 3);
            if (bn_gpu_render(g.gpu, w, &c, W, H, NULL) || bn_gpu_read_rgb(g.gpu, tc_rgb)) { bad++; break; }
            if (k == 1) nl = bn_gpu_light_count(g.gpu);
            if (k == 2) ns = bn_gpu_shadow_count(g.gpu);
            for (int32_t p = 0; p < W * H; ++p) {
                const uint8_t *q = tc_rgb + 3 * p;
                lum[k] += 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2];
                if (k == 4 && memcmp(q, prev + 3 * p, 3) != 0) {
                    fogged++;
                    red += (double)q[0] - prev[3 * p];
                    green += (double)q[1] - prev[3 * p + 1];
                }
            }
            lum[k] /= (double)(W * H);
            memcpy(prev, tc_rgb, (size_t)W * H * 3);
            if (dump && *dump) {
                char path[512];
                snprintf(path, sizeof path, "%s/tc-%d-%s.ppm", dump, k, step_name[k]);
                FILE *fp = bn_fopen(path, "wb");
                if (fp) { fprintf(fp, "P6 %d %d 255\n", (int)W, (int)H); fwrite(tc_rgb, 1, (size_t)W * H * 3, fp); fclose(fp); }
            }
        }
        free(prev);
        bn_gpu_set_lights(g.gpu, 1);
        bn_gpu_set_shadows(g.gpu, 1);
        bn_gpu_set_bloom(g.gpu, 1);
        bn_gpu_set_fog(g.gpu, 1);
        printf("[bn] gpu-check true color light: %d light(s), %d with shadows, mean luminance %.2f -> %.2f with lights "
               "-> %.2f with shadows -> %.2f with bloom\n", (int)nl, (int)ns, lum[0], lum[1], lum[2], lum[3]);
        printf("[bn] gpu-check true color fog: %d pixel(s) changed, mean change R %+.1f G %+.1f\n", (int)fogged,
               fogged ? red / fogged : 0.0, fogged ? green / fogged : 0.0);
        if (nl <= 0 || lum[1] <= lum[0] * 1.002 || lum[3] <= lum[2]) bad++;
        if (ns != (nl < 4 ? nl : 4) || lum[2] > lum[1] || lum[2] <= lum[0]) bad++;
        if (fogged < W * H / 200 || red <= green) bad++;
    }
    /* M9.5 тени: «стенд», комната A затемнена (shade 24), фонарь в углу: колонна бросает клин тени
     * на пол и стены к противоположному углу (спрайты карты убраны) */
    if (tc_rgb && bn_testmap_build(w, BN_TESTMAP_TESTBED, 0) == 0) {
        for (int32_t i = 0; i < BN_MAXSPRITES; ++i) if (bn_sprite_is_used(w, i)) (void)bn_sprite_delete(w, i);   /* только фонарь */
        const int32_t sect = bn_updatesector(w, 450, 450, -1), j = sect >= 0 ? bn_sprite_insert(w, sect, 0) : -1;
        uint8_t *lit = (uint8_t *)malloc((size_t)W * H * 3);
        if (j >= 0 && lit) {
            bn_sprite *sp = &w->sprites[j];
            sp->x = 450; sp->y = 450; sp->z = 0;
            bn_sector *sc = &w->sectors[sect];
            sc->floor.shade = sc->ceiling.shade = 24;
            for (int32_t i = sc->wallptr; i < sc->wallptr + sc->wallnum; ++i) w->walls[i].shade = 24;
            sp->picnum = BN_PIC_LAMP;
            sp->xrepeat = sp->yrepeat = 56;
            bn_camera c;
            c.x = 1950; c.y = 150; c.z = -15000; c.ang = bn_angle_from_build(688); c.horiz = -160;
            c.sector = bn_updatesector_z(w, c.x, c.y, c.z, -1);
            int32_t darker = 0, brighter = 0, ns = 0;
            const char *dump = getenv("BN_GPU_DUMP");
            bn_gpu_set_truecolor(g.gpu, 1, 0);
            bn_gpu_set_bloom(g.gpu, 0);
            for (int k = 0; k < 2; ++k) {
                bn_gpu_set_shadows(g.gpu, k);
                if (bn_gpu_render(g.gpu, w, &c, W, H, NULL) || bn_gpu_read_rgb(g.gpu, k ? tc_rgb : lit)) { bad++; break; }
                if (k) ns = bn_gpu_shadow_count(g.gpu);
                if (dump && *dump) {
                    char path[512];
                    snprintf(path, sizeof path, "%s/tc-shadow-%d.ppm", dump, k);
                    FILE *fp = bn_fopen(path, "wb");
                    if (fp) { fprintf(fp, "P6 %d %d 255\n", (int)W, (int)H); fwrite(k ? tc_rgb : lit, 1, (size_t)W * H * 3, fp); fclose(fp); }
                }
            }
            for (int32_t p = 0; p < W * H; ++p) {
                const int32_t d = (lit[3 * p] + lit[3 * p + 1] + lit[3 * p + 2]) - (tc_rgb[3 * p] + tc_rgb[3 * p + 1] + tc_rgb[3 * p + 2]);
                if (d >= 12) darker++;
                if (d <= -3) brighter++;
            }
            /* M9.7: кэш атласа — тот же кадр без перерисовки ячеек; сдвиг источника — перерисовка;
             * источник на место — снова тот же кадр */
            bn_gpu_stats cs[3];
            int32_t same_again = 0, same_back = 0;
            for (int step = 0; step < 3; ++step) {
                if (step == 1) sp->x += 64;
                if (step == 2) sp->x -= 64;
                memset(&cs[step], 0, sizeof cs[step]);
                if (bn_gpu_render(g.gpu, w, &c, W, H, &cs[step]) || bn_gpu_read_rgb(g.gpu, lit)) { bad++; break; }
                if (step == 0) same_again = !memcmp(lit, tc_rgb, (size_t)W * H * 3);
                if (step == 2) same_back = !memcmp(lit, tc_rgb, (size_t)W * H * 3);
            }
            bn_gpu_set_shadows(g.gpu, 1);
            bn_gpu_set_bloom(g.gpu, 1);
            printf("[bn] gpu-check true color shadows: %d light(s) with shadows, %.2f%% pixels darker in shadow, "
                   "%d brighter; atlas cache: same frame %d cells redrawn (frame equal %d), light moved %d, "
                   "moved back %d (frame equal %d)\n", (int)ns, 100.0 * darker / (W * H), (int)brighter,
                   (int)cs[0].shadow_redraw, same_again, (int)cs[1].shadow_redraw, (int)cs[2].shadow_redraw, same_back);
            if (ns < 1 || darker < W * H / 50 || brighter > W * H / 1000) bad++;
            if (cs[0].shadow_redraw != 0 || !same_again || cs[1].shadow_redraw != 1 || cs[2].shadow_redraw != 1 || !same_back) bad++;
        } else bad++;
        free(lit);
    }
    /* M9.7: тени от моделей вокселей — галерея у фонаря-модели: модели рядом рисуются в атлас, с тенями
     * кадр темнее */
    if (tc_rgb && bn_testmap_build(w, BN_TESTMAP_VOXELS, 0) == 0) {
        uint8_t *nosh = (uint8_t *)malloc((size_t)W * H * 3);
        bn_camera c;
        c.x = 1400; c.y = 2950; c.z = -7000; c.ang = bn_angle_from_build(1280); c.horiz = -60;
        c.sector = bn_updatesector_z(w, c.x, c.y, c.z, -1);
        bn_gpu_stats vs;
        memset(&vs, 0, sizeof vs);
        int32_t darker = 0;
        bn_gpu_set_truecolor(g.gpu, 1, 0);
        bn_gpu_set_bloom(g.gpu, 0);
        if (nosh && c.sector >= 0) {
            bn_gpu_set_shadows(g.gpu, 0);
            if (bn_gpu_render(g.gpu, w, &c, W, H, NULL) || bn_gpu_read_rgb(g.gpu, nosh)) bad++;
            bn_gpu_set_shadows(g.gpu, 1);
            if (bn_gpu_render(g.gpu, w, &c, W, H, &vs) || bn_gpu_read_rgb(g.gpu, tc_rgb)) bad++;
            for (int32_t p = 0; p < W * H; ++p)
                darker += (nosh[3 * p] + nosh[3 * p + 1] + nosh[3 * p + 2]) - (tc_rgb[3 * p] + tc_rgb[3 * p + 1] + tc_rgb[3 * p + 2]) >= 12;
            const char *dump = getenv("BN_GPU_DUMP");
            if (dump && *dump) {
                char path[512];
                for (int k = 0; k < 2; ++k) {
                    snprintf(path, sizeof path, "%s/tc-voxshadow-%d.ppm", dump, k);
                    FILE *fp = bn_fopen(path, "wb");
                    if (fp) { fprintf(fp, "P6 %d %d 255\n", (int)W, (int)H); fwrite(k ? tc_rgb : nosh, 1, (size_t)W * H * 3, fp); fclose(fp); }
                }
            }
        } else bad++;
        bn_gpu_set_bloom(g.gpu, 1);
        printf("[bn] gpu-check true color voxel shadows: %d model draw(s) into the atlas, %.2f%% pixels darker with shadows\n",
               (int)vs.shadow_casters, 100.0 * darker / (W * H));
        if (vs.shadow_casters <= 0 || darker < W * H / 200) bad++;
        peak_add(&vs, "voxel shadows (atlas redrawn)", 0);            /* кадр с перерисовкой атласа — в бюджет */
        free(nosh);
    }
    if (g.gpu) bn_gpu_set_truecolor(g.gpu, g.use_gpu == 2, 0);
    apply_tc_fx();
    free(tc_rgb);
    /* M9.7: замер на всех картах и бюджет кадра (наибольший кадр среди видов, маршрутов и замера) */
#if !defined(__EMSCRIPTEN__)
    gpu_bench_all(w, W, H, 3, &fa);     /* в браузере — отдельно: Module._bn_debug_gpu_bench() (true color на SwiftShader — минуты) */
#endif
    printf("[bn] gpu-check budget: peak %d draw calls (%s), %d triangles, %d views, %d sprites per frame "
           "(limits %d draws, %d triangles)\n", (int)g_peak.draws, g_peak.where, (int)g_peak.tris, (int)g_peak.views,
           (int)g_peak.sprites, BN_GPU_DRAWS_MAX, BN_GPU_TRIS_MAX);
    if (g_peak.draws > BN_GPU_DRAWS_MAX || g_peak.tris > BN_GPU_TRIS_MAX) bad++;
    const double same_mean = n ? same_sum / n : 0.0;
    printf("[bn] gpu-check: %d views (%d with portals or mirrors), PSNR min %.1f dB, mean %.1f dB (threshold %.0f dB), "
           "same pixels %.2f%% on average (threshold %.0f%%), below threshold %d\n", (int)n, (int)skipped, n ? worst : 0.0,
           n ? sum / n : 0.0, BN_GPU_PSNR_MIN, same_mean, BN_GPU_SAME_MIN, (int)bad);
    if (min_psnr_x100) *min_psnr_x100 = n ? (int32_t)(worst * 100.0) : 0;
    if (nviews) *nviews = n;
    bn_world_destroy(w);
    free(pa);
    free(pb);
    return bad == 0 && n > 0 && same_mean >= BN_GPU_SAME_MIN ? 0 : 1;
}

uint64_t bn_app_portals_tour(uint32_t max_ticks, int32_t *done, uint32_t *ticks)
{
    static bn_sim_state ws;
    bn_walk_result r;
    memset(&r, 0, sizeof r);
    bn_world *m = bn_world_create();
    uint64_t fold = 0;
    int32_t n = 0;
    const bn_walk_step *route = bn_walk_route_portals(&n);
    if (m && bn_testmap_build(m, BN_TESTMAP_PORTALS, 0) == 0)
        fold = bn_walkthrough_route(&ws, m, route, n, 8, max_ticks, NULL, NULL, &r, NULL, NULL);
    bn_world_destroy(m);
    *done = r.route_done && !r.failed && !r.dead;
    *ticks = r.ticks;
    return fold;
}

int32_t bn_app_edit_state(uint64_t *hash, int32_t *bad, uint32_t *refusals)
{
    if (!g.args.edit || !g.edworld) return -1;
    char msg[160];
    *hash = bn_edapp_world_hash();
    *bad = bn_edapp_macro_errors() + bn_edit_check(g.edworld, msg, sizeof msg);
    *refusals = bn_edui_refusals(bn_edapp_ui());
    return bn_edapp_macro_done();
}

uint64_t bn_app_edit_walkthrough(uint32_t max_ticks, int32_t *done, uint32_t *ticks)
{
    static bn_sim_state ws;
    bn_walk_result r;
    memset(&r, 0, sizeof r);
    *done = 0;
    *ticks = 0;
    if (!g.edworld) return 0;
    bn_world *m = bn_world_create();
    uint64_t fold = 0;
    if (m && bn_world_copy(m, g.edworld) == 0) fold = bn_walkthrough_run(&ws, m, 5, max_ticks, NULL, NULL, &r);
    bn_world_destroy(m);
    *done = r.level_done && !r.dead;
    *ticks = r.ticks;
    printf("[bn] editor walkthrough: %s in %u ticks, kills %d/%d\n", *done ? "LEVEL DONE" : "NOT DONE", r.ticks, (int)r.kills, (int)r.kills_total);
    return fold;
}

void bn_app_get_stats(bn_app_stats *out)
{
    out->tick     = g.sim.tick;
    out->tps      = g.tps;
    out->fps      = g.fps;
    out->frames   = g.frames;
    out->dropped  = g.clock.dropped;
    out->sim_hash = bn_sim_hash(&g.sim);
    out->sim_q16  = g.last_sim_q16;
    out->clock_ns = g.last_clock_ns;
    out->view     = g.view;
    out->render_us = g.render_us;
    if (g.noclip || !g.sim.world) {
        out->cam_x = g.cam.x;
        out->cam_y = g.cam.y;
        out->cam_sector = g.cam.sector;
    } else {
        out->cam_x = (int32_t)(g.sim.players[g.me].x_q8 >> 8);
        out->cam_y = (int32_t)(g.sim.players[g.me].y_q8 >> 8);
        out->cam_sector = g.sim.players[g.me].sector;
    }
}

static uint32_t rate_rounded(uint32_t count, uint64_t elapsed_ns)
{
    if (elapsed_ns == 0) return 0;
    return (uint32_t)(((uint64_t)count * NS_PER_SEC + elapsed_ns / 2) / elapsed_ns);
}

static int write_ppm(const char *path, const uint8_t *rgb, int32_t w, int32_t h, int32_t flip_y)
{
    FILE *f = bn_fopen(path, "wb");
    if (!f) { fprintf(stderr, "[bn] cannot write %s\n", path); return 0; }
    fprintf(f, "P6\n%d %d\n255\n", (int)w, (int)h);
    for (int32_t y = 0; y < h; ++y) {
        int32_t row = flip_y ? (h - 1 - y) : y;
        fwrite(rgb + (size_t)row * (size_t)w * 3u, 1, (size_t)w * 3u, f);
    }
    fclose(f);
    printf("[bn] wrote %s (%dx%d)\n", path, (int)w, (int)h);
    return 1;
}

static const bn_palette *view_palette(void);

static void dump_sw8_frame(const char *path)
{
    const bn_palette *pal = view_palette();
    size_t n = (size_t)g.frame.width * (size_t)g.frame.height;
    uint8_t *rgb = (uint8_t *)malloc(n * 3u);
    if (!rgb) return;
    for (int32_t y = 0; y < g.frame.height; ++y)
        for (int32_t x = 0; x < g.frame.width; ++x) {
            uint8_t idx = g.frame.pixels[y * g.frame.pitch + x];
            memcpy(rgb + ((size_t)y * (size_t)g.frame.width + (size_t)x) * 3u, pal->rgb[idx], 3);
        }
    write_ppm(path, rgb, g.frame.width, g.frame.height, 0);
    free(rgb);
}

static void screenshot_gl(const char *path)
{
    int32_t w, h;
    bn_plat_drawable_size(&w, &h);
    uint8_t *rgb = (uint8_t *)malloc((size_t)w * (size_t)h * 3u);
    if (!rgb) return;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    write_ppm(path, rgb, w, h, 1);
    free(rgb);
}

static void fmt_num(char *out, const char *label, int64_t v)
{
    /* "LABEL 123" без printf: SW8-шрифт понимает только заглавные буквы и цифры */
    char tmp[24];
    int n = 0;
    uint64_t u = v < 0 ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
    do { tmp[n++] = (char)('0' + (int)(u % 10u)); u /= 10u; } while (u);
    if (v < 0) tmp[n++] = '-';
    size_t l = strlen(label);
    memcpy(out, label, l);
    for (int i = 0; i < n; ++i) out[l + (size_t)i] = tmp[n - 1 - i];
    out[l + (size_t)n] = 0;
}

/* Масштаб надписей: 2 у кадра от 400 строк (640×400), 1 у меньших (426×240). */
static int32_t ui_scale(void) { return g.frame.height >= 400 ? 2 : 1; }

/* Вид карты сверху: вписанная карта, зонд — свободная камера, подсвечен её сектор. */
static void render_map_view(void)
{
    const bn_world *w = g.world;
    bn_sw8_fill_rect(&g.frame, 0, 0, g.frame.width, g.frame.height, (uint8_t)(14 * 16 + 1));
    bn_map2d_view v;
    bn_map2d_fit(w, &g.frame, 14 * ui_scale(), &v);
    v.probe_x = g.cam.x;
    v.probe_y = g.cam.y;
    v.show_probe = 1;
    v.highlight_sector = g.cam.sector;
    bn_sw8_map2d(&g.frame, w, &v);

    char line[48];
    const int32_t k = ui_scale(), W = g.frame.width, H = g.frame.height;
    bn_sw8_text(&g.frame, 8, 6, k, BN_TC_WHITE, g.map_label);
    fmt_num(line, "SECTORS ", w->numsectors);
    bn_sw8_text(&g.frame, 8, H - 15 * k, k, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "WALLS ", w->numwalls);
    bn_sw8_text(&g.frame, W * 150 / 640, H - 15 * k, k, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "SPRITES ", w->sprites_used);
    bn_sw8_text(&g.frame, W * 270 / 640, H - 15 * k, k, (uint8_t)(0 * 16 + 12), line);
    fmt_num(line, "CAMERA SECTOR ", g.cam.sector);
    bn_sw8_text(&g.frame, 8, H - 7 * k, k, (uint8_t)(3 * 16 + 15), line);
    fmt_num(line, "TPS ", g.tps);
    bn_sw8_text(&g.frame, W * 470 / 640, H - 7 * k, k, (uint8_t)(5 * 16 + 15), line);
    fmt_num(line, "FPS ", g.fps);
    bn_sw8_text(&g.frame, W * 560 / 640, H - 7 * k, k, (uint8_t)(7 * 16 + 15), line);
}

/* ---- свободная камера ---- */

#define CAM_MARGIN_Z 256          /* камера не ближе 16 единиц к полу и потолку */

static void cam_clamp_z(bn_camera *c)
{
    bn_coord cz, fz;
    bn_getzsofslope(g.world, c->sector, c->x, c->y, &cz, &fz);
    if (fz - cz <= 2 * CAM_MARGIN_Z) { c->z = (bn_coord)(((int64_t)cz + fz) / 2); return; }
    if (c->z < cz + CAM_MARGIN_Z) c->z = cz + CAM_MARGIN_Z;
    if (c->z > fz - CAM_MARGIN_Z) c->z = fz - CAM_MARGIN_Z;
}

#define CAM_WALL_GAP 8            /* до глухой стены не ближе 8 единиц (ближняя плоскость — 0,25) */

/* Точка ближе r к отрезку стены? Без возведения больших чисел в квадрат. */
static int near_segment(int64_t px, int64_t py, const bn_wall *a, const bn_wall *b, int64_t r)
{
    int64_t ex = (int64_t)b->x - a->x, ey = (int64_t)b->y - a->y;
    int64_t qx = px - a->x, qy = py - a->y;
    int64_t len2 = ex * ex + ey * ey, dot = ex * qx + ey * qy;
    if (len2 == 0 || dot <= 0) return qx * qx + qy * qy < r * r;
    if (dot >= len2) { int64_t rx = px - b->x, ry = py - b->y; return rx * rx + ry * ry < r * r; }
    int64_t cross = ex * qy - ey * qx;
    if (cross < 0) cross = -cross;
    return cross < r * (int64_t)bn_isqrt64((uint64_t)len2);
}

/* Можно ли стоять в (x, y) сектора s: не ближе CAM_WALL_GAP к его глухим стенам. */
static int cam_spot_ok(int32_t s, int64_t x, int64_t y)
{
    const bn_sector *sec = &g.world->sectors[s];
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i) {
        const bn_wall *a = &g.world->walls[i];
        if (a->nextsector >= 0) continue;
        if (near_segment(x, y, a, &g.world->walls[a->point2], CAM_WALL_GAP)) return 0;
    }
    return 1;
}

/* Сдвиг в (nx, ny), если точка внутри карты и не прижата к стене. Высота подстраивается
 * под новый сектор. 0 — сдвиг не выполнен. */
static int cam_try_move(bn_camera *c, int64_t nx, int64_t ny)
{
    if (nx < -BN_COORD_HARD_LIMIT || nx > BN_COORD_HARD_LIMIT || ny < -BN_COORD_HARD_LIMIT || ny > BN_COORD_HARD_LIMIT) return 0;
    int32_t s = bn_updatesector_z(g.world, (bn_coord)nx, (bn_coord)ny, c->z, c->sector);
    if (s < 0) s = bn_updatesector(g.world, (bn_coord)nx, (bn_coord)ny, c->sector);
    if (s < 0 || !cam_spot_ok(s, nx, ny)) return 0;
    c->x = (bn_coord)nx;
    c->y = (bn_coord)ny;
    c->sector = s;
    cam_clamp_z(c);
    return 1;
}

static void cam_tick(uint32_t keys)
{
    bn_camera *c = &g.cam;
    g.cam_prev = *c;
    if (c->sector < 0) return;
    /* M9.7 --orbit: камера поворачивается на месте (оборот за 30 с), пока человек не взял управление */
    if (g.args.orbit && !g.orbit_stopped) c->ang += (bn_angle)(BN_ANG_90 / 450u);
    const int32_t speed = (keys & BN_KEY_RUN) ? 40 : 16;     /* единиц за тик: 960 или 2400 в секунду */
    if (keys & BN_KEY_TURN_L) c->ang -= (bn_angle)24 << 21;
    if (keys & BN_KEY_TURN_R) c->ang += (bn_angle)24 << 21;
    int32_t fwd = !!(keys & BN_KEY_FORWARD) - !!(keys & BN_KEY_BACK);
    int32_t side = !!(keys & BN_KEY_RIGHT) - !!(keys & BN_KEY_LEFT);
    if (fwd || side) {
        int64_t cs = bn_cos_lerp(c->ang), sn = bn_sin_lerp(c->ang);
        int64_t dx = ((fwd * cs - side * sn) * speed) >> 30;
        int64_t dy = ((fwd * sn + side * cs) * speed) >> 30;
        /* упёрлись — скольжение вдоль стены по одной из осей */
        if (!cam_try_move(c, (int64_t)c->x + dx, (int64_t)c->y + dy) && !cam_try_move(c, (int64_t)c->x + dx, c->y))
            cam_try_move(c, c->x, (int64_t)c->y + dy);
    }
    int32_t up = !!(keys & BN_KEY_DOWN) - !!(keys & BN_KEY_UP);    /* Z вниз */
    if (up) { c->z += up * speed * 16; cam_clamp_z(c); }
    if (keys & BN_KEY_LOOK_UP) c->horiz += 4;
    if (keys & BN_KEY_LOOK_DOWN) c->horiz -= 4;
    if (keys & BN_KEY_CENTER) c->horiz = 0;
    c->horiz = bn_clamp32(c->horiz, -200, 200);   /* опорные пиксели (ADR-0012) */
}

/* DEVLOG #060: приближение прицела своего игрока, % (100 — нет): у глаза — aim.zoom оружия, по пути — доля */
static int32_t aim_zoom_pct(void)
{
    if (!g.sim.game.active || !g.sim.scripts || g.editing || g.noclip) return 100;
    const bn_pgame *pg = &g.sim.game.pl[g.me];
    const bn_weapon_def *d = bn_scripts_weapon(g.sim.scripts, pg->weapon);
    if (!d || d->aim_time <= 0 || pg->aim_t <= 0 || pg->dead) return 100;
    return 100 + (d->aim_zoom - 100) * pg->aim_t / d->aim_time;
}

/* Угол обзора с приближением zoom %: 1/tg(угол/2) больше в zoom/100 раз — ближайший угол таблицы (целые, кадр SW8
 * одинаков на native и web). */
static int32_t zoomed_fov(int32_t fov, int32_t zoom)
{
    if (zoom <= 100) return fov;
    const int64_t want = bn_fov_scale_q16(fov ? fov : BN_FOV_DEFAULT) * zoom / 100;
    int32_t best = BN_FOV_ZOOM_MIN;
    int64_t bd = INT64_MAX;
    for (int32_t a = BN_FOV_ZOOM_MIN; a <= BN_FOV_MAX; ++a) {
        const int64_t d = bn_fov_scale_q16(a) > want ? bn_fov_scale_q16(a) - want : want - bn_fov_scale_q16(a);
        if (d < bd) { bd = d; best = a; }
    }
    return best;
}

/* Мышь: поворот и наклон сразу в кадре (у обеих копий, чтобы интерполяция не дёргала). */
static void cam_mouse(int32_t dx, int32_t dy)
{
    if (!dx && !dy) return;
    /* M11.4: чувствительность (%) и инверсия; по вертикали доли копятся — медленная мышь не теряет движений;
     * DEVLOG #060: в прицеле — медленнее во столько же раз, во сколько ближе */
    const int32_t sens = (g.cfg.mouse_sens > 0 ? g.cfg.mouse_sens : 100) * 100 / aim_zoom_pct();
    if (g.cfg.invert_mouse) dy = -dy;
    const bn_angle da = (bn_angle)(uint32_t)((int64_t)dx * (2 << 21) * sens / 100);   /* 2 единицы Build на отсчёт при 100 % */
    g.mouse_rem_y += dy * sens;
    dy = g.mouse_rem_y / 100;
    g.mouse_rem_y -= dy * 100;
    if (!g.noclip) {
        g.look_ang += da;
        g.look_horiz = bn_clamp32(g.look_horiz - dy, -200, 200);   /* опорные пиксели (кадр 640×400, ADR-0012) */
        return;
    }
    g.cam.ang += da;
    g.cam_prev.ang += da;
    g.cam.horiz = bn_clamp32(g.cam.horiz - dy, -200, 200);
    g.cam_prev.horiz = g.cam.horiz;
}

/* Ведёт ли сейчас бот (--walkthrough, и при --takeover — пока игрок не взял управление). */
static int bot_driving(void)
{
    return (g.args.walkthrough && !g.taken) || g.auto_bot;
}

/* ---- DEVLOG #066: --autoplay N — N секунд никто не трогает ни клавиатуру, ни мышь (DEVLOG #067: движение и кнопки
 * мыши тоже сбрасывают счёт — играют одной мышью), и дальше играет осторожный бот маршрута с того места, где стоит
 * игрок; последние 5 из этих секунд на экране отсчёт. Клавиша, кнопка или движение мыши — управление снова игроку,
 * и счёт заново. Бот убит — сам начинает уровень заново; уровень пройден — управление игроку. ---- */
#define AUTOPLAY_COUNT 5

static int keyboard_active(const bn_plat_events *ev)
{
    if (ev->nkeys > 0) return 1;
    for (int32_t k = 1; k < BN_K_MOUSE1; ++k) if (bn_keyset_has(ev->held, k)) return 1;
    return 0;
}

static int mouse_button_active(const bn_plat_events *ev)
{
    for (int32_t k = BN_K_MOUSE1; k < BN_K_COUNT; ++k) if (bn_keyset_has(ev->held, k)) return 1;
    return ev->wheel != 0 || ev->nbuttons > 0;          /* DEVLOG #067: и первый щелчок, ещё до захвата мыши */
}

/* DEVLOG #067: мышь двигали — захваченную (поворот взгляда) или указатель над окном */
static int mouse_moved(const bn_plat_events *ev)
{
    static int32_t lx = -1, ly = -1;
    const int moved = ev->mouse_dx != 0 || ev->mouse_dy != 0 ||
                      (ev->ptr_x >= 0 && lx >= 0 && (ev->ptr_x != lx || ev->ptr_y != ly));
    lx = ev->ptr_x;
    ly = ev->ptr_y;
    return moved;
}

static void autoplay_start(void)
{
    int32_t n = 0;
    const bn_walk_step *route = bn_walk_route_slice(&n);
    bn_walker_init(&g.walker, route, n);
    bn_walker_resume(&g.walker, &g.sim, g.me);
    g.auto_bot = 1;
    printf("[bn] autoplay: nobody touched the keyboard or the mouse for %d s - the bot plays from route step %d at tick %u\n",
           (int)g.args.autoplay, (int)g.walker.cur, g.sim.tick);
    fflush(stdout);
}

static void autoplay_stop(const char *why)
{
    if (!g.auto_bot) return;
    g.auto_bot = 0;
    g.kbd_ns = bn_plat_time_ns();
    g.look_ang = g.sim.players[g.me].ang;
    g.look_horiz = g.sim.players[g.me].horiz;
    g.auto_back_tick = g.sim.tick + 1;
    printf("[bn] autoplay: %s at tick %u - you play\n", why, g.sim.tick);
    fflush(stdout);
}

/* Секунд до того, как заиграет бот (0 — отсчёта нет). */
static int32_t autoplay_countdown(void)
{
    if (g.args.autoplay <= 0 || g.auto_bot || !g.kbd_ns || !g.sim.world) return 0;
    const uint64_t idle = bn_plat_time_ns() - g.kbd_ns, all = (uint64_t)g.args.autoplay * NS_PER_SEC;
    const uint64_t count = (uint64_t)(g.args.autoplay < AUTOPLAY_COUNT ? g.args.autoplay : AUTOPLAY_COUNT) * NS_PER_SEC;
    if (idle + count < all) return 0;
    const int64_t left = (int64_t)all - (int64_t)idle;
    return left > 0 ? (int32_t)((left + NS_PER_SEC - 1) / NS_PER_SEC) : 0;
}

/* --takeover: игрок взял управление — дальше обычная игра с того же места. */
static void take_over(const char *why)
{
    if (!g.args.takeover || g.taken) return;
    g.taken = 1;
    g.taken_tick = g.sim.tick;
    g.look_ang = g.sim.players[g.me].ang;
    g.look_horiz = 0;
    printf("[bn] takeover: %s at tick %u (lap %d of the bot route)\n", why, g.sim.tick, (int)g.laps + 1);
}

/* Ввод игрока на тик из клавиш (повороты клавишами — здесь, мышь — в cam_mouse). */
static void player_input(uint32_t keys, bn_input *in)
{
    memset(in, 0, sizeof *in);
    if (keys & BN_KEY_TURN_L) g.look_ang -= (bn_angle)24 << 21;
    if (keys & BN_KEY_TURN_R) g.look_ang += (bn_angle)24 << 21;
    if (keys & BN_KEY_LOOK_UP) g.look_horiz += 4;
    if (keys & BN_KEY_LOOK_DOWN) g.look_horiz -= 4;
    if (keys & BN_KEY_CENTER) g.look_horiz = 0;
    /* DEVLOG #062: ползун держит за ногу — взгляд тянет к нему: вниз (как LegGrab пака, понемногу за тик) и
     * поворотом, если он сбоку или сзади. Мышью смотреть можно по-прежнему. Это ввод игрока — в повторах и по
     * сети он тот же. */
    const bn_pgame *mp = &g.sim.game.pl[g.me];
    if (mp->grab_by && mp->grab_leg && !mp->dead && g.sim.world && mp->grab_spr >= 0 &&
        bn_sprite_is_used(g.sim.world, mp->grab_spr)) {
        const bn_sprite *cs = &g.sim.world->sprites[mp->grab_spr];
        const bn_player *pp = &g.sim.players[g.me];
        const bn_angle want = bn_atan2((int64_t)cs->y - (pp->y_q8 >> 8), (int64_t)cs->x - (pp->x_q8 >> 8));
        const int32_t d = (int32_t)(want - g.look_ang);          /* −½ … +½ оборота */
        const int32_t step = (int32_t)((bn_angle)12 << 21);      /* ≈ 2° за тик */
        if (d > step * 8 || d < -step * 8) g.look_ang += (bn_angle)(d > 0 ? step : -step);
        if (g.look_horiz > -170) g.look_horiz -= 3;
    }
    g.look_horiz = bn_clamp32(g.look_horiz, -200, 200);
    in->fvel = (int16_t)((!!(keys & BN_KEY_FORWARD) - !!(keys & BN_KEY_BACK)) * BN_INPUT_MAX);
    in->svel = (int16_t)((!!(keys & BN_KEY_RIGHT) - !!(keys & BN_KEY_LEFT)) * BN_INPUT_MAX);
    in->ang = (uint16_t)(g.look_ang >> 16);
    in->horiz = (int16_t)g.look_horiz;
    if (keys & BN_KEY_SPACE) in->buttons |= BN_BTN_JUMP;
    if (keys & BN_KEY_C) in->buttons |= BN_BTN_CROUCH;
    if (keys & BN_KEY_RUN) in->buttons |= BN_BTN_RUN;
    if (keys & BN_KEY_E) in->buttons |= BN_BTN_USE;
    if (keys & BN_KEY_J) in->buttons |= BN_BTN_JETPACK;
    if (keys & BN_KEY_FIRE) in->buttons |= BN_BTN_FIRE;
    if (keys & BN_KEY_1) in->buttons |= BN_BTN_WEAPON1;
    if (keys & BN_KEY_2) in->buttons |= BN_BTN_WEAPON2;
    if (keys & BN_KEY_3) in->buttons |= BN_BTN_WEAPON3;
    if (keys & BN_KEY_4) in->buttons |= BN_BTN_WEAPON4;
    if (keys & BN_KEY_5) in->buttons |= BN_BTN_WEAPON5;
    if (keys & BN_KEY_6) in->buttons |= BN_BTN_WEAPON6;
    if (keys & BN_KEY_7) in->buttons |= BN_BTN_WEAPON7;
    if (keys & BN_KEY_8) in->buttons |= BN_BTN_WEAPON8;
    if (keys & BN_KEY_9) in->buttons |= BN_BTN_WEAPON9;
    if (keys & BN_KEY_Q) in->buttons |= BN_BTN_WEAPON_NEXT;      /* M11.2: колесо — клавиша привязки */
    if (keys & BN_KEY_RELOAD) in->buttons |= BN_BTN_RELOAD;       /* M15.2 */
    if (keys & BN_KEY_KICK) in->buttons |= BN_BTN_KICK;           /* M15.3 */
    if (keys & BN_KEY_AIM) in->buttons |= BN_BTN_AIM;             /* DEVLOG #060 */
    if (keys & BN_KEY_MELEE) in->buttons |= BN_BTN_MELEE;         /* DEVLOG #061 */
}

static void update_view_player(void);
static const char *net_closed_why(const bn_net_session *ns);
static void net_peers_line(const bn_net_session *ns, char *out, size_t cap);

static void interp_register(void)
{
    update_view_player();
    bn_player *pl = &g.view_pl;
    bn_interp_clear(&g.interp);
    g.ip_x = bn_interp_add64(&g.interp, &pl->x_q8);
    g.ip_y = bn_interp_add64(&g.interp, &pl->y_q8);
    g.ip_z = bn_interp_add64(&g.interp, &pl->z_q8);
    g.ip_eye = bn_interp_add32(&g.interp, &pl->eye);
    g.ip_vdz = bn_interp_add32(&g.interp, &pl->view_dz);
    g.ip_wdz = bn_interp_add32(&g.interp, &pl->water_dz);   /* DEVLOG #050: глаза у воды — плавно и между тиками */
    g.seen_teleports = pl->teleports;
}

/* M8: игрок за тик прошёл стену-портал из сектора sec0: перенести прошлые значения реестра
 * (x, y, z) в новое пространство. 1 — перенесли (переход — портал, сдвиг не больше хода). */
static int carry_through_portal(int32_t sec0)
{
    const bn_world *w = g.sim.world;
    const bn_player *pl = &g.view_pl;
    bn_xform t;
    if (!w || w->numportals <= 0 || sec0 < 0 || g.ip_x < 0 || g.ip_y < 0 || g.ip_z < 0) return 0;
    if (bn_portal_path(w, sec0, pl->sector, 64, &t) != 0 || bn_xform_is_identity(&t)) return 0;
    bn_interp_entry *ex = &g.interp.e[g.ip_x], *ey = &g.interp.e[g.ip_y], *ez = &g.interp.e[g.ip_z];
    int64_t px, py;
    bn_xform_q8(&t, ex->prev, ey->prev, &px, &py);
    const int64_t dx = (px - ex->cur) >> 8, dy = (py - ey->cur) >> 8;
    if (dx * dx + dy * dy > (int64_t)1024 * 1024) return 0;
    ex->prev = px;
    ey->prev = py;
    ez->prev += bn_shl64(t.dz, 8);
    return 1;
}

/* Камера из игрока: позиция между тиками (реестр), угол и наклон — сразу из look_*. */
static void player_camera(bn_camera *c)
{
    const bn_player *pl = &g.view_pl;
    const int32_t a = bn_clock_alpha_q16(&g.clock);
    c->x = (bn_coord)(bn_interp_value(&g.interp, g.ip_x, a) >> 8);
    c->y = (bn_coord)(bn_interp_value(&g.interp, g.ip_y, a) >> 8);
    c->z = (bn_coord)((bn_interp_value(&g.interp, g.ip_z, a) >> 8) - bn_interp_value(&g.interp, g.ip_eye, a) +
                      bn_interp_value(&g.interp, g.ip_vdz, a) + bn_interp_value(&g.interp, g.ip_wdz, a));
    c->ang = g.args.play ? pl->ang : g.look_ang;
    c->horiz = g.args.play ? pl->horiz : g.look_horiz;
    /* землетрясение и взрывы рядом: камера дрожит (только вид, не симуляция) */
    const int32_t q = g.sim.game.active && g.cfg.screen_shake ? g.sim.game.pl[g.me].quake : 0;   /* M11.4: можно выключить */
    if (q > 0) {
        const uint32_t t = g.sim.tick * 2654435761u;
        c->x += (bn_coord)((int32_t)((t >> 8) & 15) - 8) * q / 4;
        c->y += (bn_coord)((int32_t)((t >> 12) & 15) - 8) * q / 4;
        c->z += (bn_coord)((int32_t)((t >> 16) & 15) - 8) * q * 4;
    }
    /* M8: глаза над потолком-порталом (под полом-порталом) — камера на этаже выше (ниже) */
    int32_t hint = pl->sector;
    if (hint >= 0 && g.world->numportals > 0) {
        int64_t ex = bn_shl64(c->x, 8), ey = bn_shl64(c->y, 8);
        int32_t ez = c->z;
        bn_xform acc;
        hint = bn_portal_settle_z(g.world, hint, &ex, &ey, &ez, &acc);
        if (!bn_xform_is_identity(&acc)) {
            c->x = (bn_coord)(ex >> 8);
            c->y = (bn_coord)(ey >> 8);
            c->z = ez;
            c->ang = bn_xform_angle(&acc, c->ang);
        }
    }
    int32_t s = bn_updatesector_z(g.world, c->x, c->y, c->z, hint);
    if (s < 0) s = bn_updatesector(g.world, c->x, c->y, hint);
    c->sector = s >= 0 ? s : hint;
}

/* Текст поверх 3D: белый с тёмной тенью, чтобы читался на любой текстуре. */
/* Кто рисует 3D-вид и в каком разрешении: «SW8 426x240», «GPU 426x240», «TC 1278x720». */
static void view_res_label(char *out, size_t cap)
{
    const int32_t tc = g.gpu && g.use_gpu == 2, k = tc ? g.args.gpu_scale : 1;
    snprintf(out, cap, "%s %dx%d", tc ? "TC" : (g.gpu && g.use_gpu ? "GPU" : "SW8"),
             (int)(g.frame.width * k), (int)(g.frame.height * k));
}

/* Надпись на 2 секунды по центру сверху (переключение разрешения). */
static void show_notice(const char *s)
{
    snprintf(g.notice, sizeof g.notice, "%s", s);
    g.notice_until_ns = bn_plat_time_ns() + 2 * NS_PER_SEC;
    g.notice_frames = 10;
}

static void hud_text(int32_t x, int32_t y, const char *str)
{
    const int32_t k = ui_scale();
    bn_sw8_text(&g.frame, x + 1, y + 1, k, BN_TC_BLACK, str);
    bn_sw8_text(&g.frame, x, y, k, BN_TC_WHITE, str);
}

/* Вывод кадра: обычный (SW8 и всё остальное) или слой HUD поверх текстуры GPU (M9). */
static void present_current(int32_t w, int32_t h)
{
    if (g.gpu_overlay && g.gpu && bn_gpu_color_is_rgb(g.gpu)) {
        /* M9.5: кадр true color; вспышка урона, бонуса, воды — та же, что у палитры HUD */
        const int32_t *fk = g.ui.flash_rgbk;
        const float flash[4] = { (float)fk[0] / 255.0f, (float)fk[1] / 255.0f, (float)fk[2] / 255.0f, (float)fk[3] / 256.0f };
        bn_present_frame_over_rgb(g.present, bn_gpu_color_texture(g.gpu), flash, &g.frame, w, h);
    } else if (g.gpu_overlay && g.gpu) bn_present_frame_over(g.present, bn_gpu_color_texture(g.gpu), &g.frame, w, h);
    else bn_present_frame(g.present, &g.frame, w, h);
}

/* 3D-вид в кадр: SW8 (эталон) или GPU «Millennium» (M9, F4). Сбой GPU — кадр рисует SW8. */
static void render_world(bn_frame8 *f, const bn_camera *c)
{
    /* кадр в память (наклон, --dump-frame) — только палитрой; у true color — SW8 */
    if (g.use_gpu == 1 && g.gpu && bn_gpu_render_view(g.gpu, f, g.world, c, &g.gstats) == 0) return;
    bn_sw8_render_view(g.renderer, f, g.world, c, NULL, &g.rstats);
}

static void render_3d_view(void)
{
    /* позиция интерполируется между тиками, угол и горизонт — текущие */
    bn_camera c = g.cam;
    if (!g.noclip && g.sim.world) {
        player_camera(&c);
    } else {
        int64_t a = bn_clock_alpha_q16(&g.clock);
        c.x = (bn_coord)(g.cam_prev.x + ((((int64_t)g.cam.x - g.cam_prev.x) * a) >> 16));
        c.y = (bn_coord)(g.cam_prev.y + ((((int64_t)g.cam.y - g.cam_prev.y) * a) >> 16));
        c.z = (bn_coord)(g.cam_prev.z + ((((int64_t)g.cam.z - g.cam_prev.z) * a) >> 16));
        int32_t s = bn_updatesector_z(g.world, c.x, c.y, c.z, g.cam.sector);
        if (s < 0) s = bn_updatesector(g.world, c.x, c.y, g.cam.sector);
        c.sector = s >= 0 ? s : g.cam.sector;
    }

    uint64_t t0 = bn_plat_time_ns();
    /* M5: мир между тиками (двери, лифты, враги) */
    bn_game_lerp_apply(&g.sim.game, g.world, bn_clock_alpha_q16(&g.clock));
    /* DEVLOG #054: вода в движении — тайл воды к времени кадра (тики с долей, как у HUD). Атлас GPU — заново, даже
     * когда кадр рисует SW8: иначе после F4 или в сверке GPU с SW8 (--gpu-check) у GPU была бы старая вода */
    if (g.sim.world && bn_sw8_water_animate(&g.water, &g.tiles, BN_PIC_WATER,
                                            ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock)) > 0 && g.gpu)
        bn_gpu_tile_updated(g.gpu, BN_PIC_WATER);
    /* «камера в тайл» рисует SW8 (своё тело на экране камеры видно); GPU заливает обновлённые тайлы-экраны в атлас */
    if (bn_sw8_update_viewscreens(g.renderer, &g.tiles, g.world) > 0 && g.use_gpu && g.gpu)
        for (int32_t i = 0; i < BN_MAXSPRITES; ++i)
            if (bn_sprite_is_used(g.world, i) && g.world->sprites[i].lotag == BN_LOTAG_VIEWCAM)
                bn_gpu_tile_updated(g.gpu, g.world->sprites[i].hitag);
    /* своё тело (DEVLOG #048): глаза внутри него — в основном виде не рисуется, в зеркалах и сквозь порталы видно,
     * как в Duke3D. Показ со свободной камерой (--orbit, галерея) — тело у камеры: подмена только для рендера */
    const int32_t body = g.sim.world ? g.sim.players[g.me].body : -1;
    bn_sprite avatar;
    const bn_sprite *avatar_at = NULL;
    int32_t self = -1;
    if (body >= 0 && !g.noclip) self = body;
    else if (body >= 0 && g.args.orbit && c.sector >= 0 && c.sector < g.world->numsectors) {
        avatar = g.world->sprites[body];
        avatar.x = c.x;
        avatar.y = c.y;
        avatar.z = (bn_coord)(c.z + g.sim.players[g.me].eye);           /* ноги — на рост глаз ниже камеры */
        avatar.sectnum = c.sector;
        avatar.ang = c.ang;
        avatar.cstat = (uint16_t)(avatar.cstat & ~BN_SPR_INVISIBLE);
        avatar_at = &avatar;
        self = body;
    }
    bn_sw8_set_self(g.renderer, self, avatar_at);
    if (g.gpu) bn_gpu_set_self(g.gpu, self, avatar_at);
    /* M15.4: следы попаданий, кровь — спрайты-добавки кадра (мир не меняется) */
    const bn_xsprites *xs = NULL;
    if (g.sim.world && g.sim.world == g.world) {
        bn_wfx_build(&g.wfx, g.world, &c, bn_clock_alpha_q16(&g.clock), &g.xspr);
        if (g.xspr.n > 0) xs = &g.xspr;
    }
    bn_sw8_set_extra(g.renderer, xs);
    if (g.gpu) bn_gpu_set_extra(g.gpu, xs);
    if (g.tilt_on && g.tilt_pixels) {
        /* наклон: вид в отдельный кадр, затем поворот с запасом по масштабу (углы не видны) */
        bn_frame8 tf = { g.tilt_pixels, g.frame.width, g.frame.height, g.frame.width };
        render_world(&tf, &c);
        int64_t t_q16 = ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock);
        bn_angle osc = (bn_angle)(((uint64_t)t_q16 * UINT64_C(23860929)) >> 16);    /* период 3 с */
        bn_angle tilt = (bn_angle)(((int64_t)bn_sin_lerp(osc) * (int64_t)(BN_ANG_90 / 15)) >> 30);   /* ±6° */
        bn_sw8_fill_rect(&g.frame, 0, 0, g.frame.width, g.frame.height, 0);
        bn_sw8_src src = bn_sw8_src_frame(&tf);
        bn_sw8_rotatesprite(&g.frame, &src, g.paldata, g.frame.width << 15, g.frame.height << 15, 75366, tilt,
                            0, 0, BN_RS_NOSCALE | BN_RS_NOSHADE | BN_RS_NOMASK, NULL);
    } else if (g.use_gpu && g.gpu && !g.gpu_readback &&
               bn_gpu_render(g.gpu, g.world, &c, g.frame.width * (g.use_gpu == 2 ? g.args.gpu_scale : 1),
                             g.frame.height * (g.use_gpu == 2 ? g.args.gpu_scale : 1), &g.gstats) == 0) {
        /* M9: кадр остаётся в GPU; в память — только слой HUD (255 — прозрачно), present
         * накладывает его на текстуру кадра */
        memset(g.frame.pixels, 255, (size_t)g.frame.pitch * (size_t)g.frame.height);
        g.gpu_overlay = 1;
    } else {
        render_world(&g.frame, &c);
    }
    bn_game_lerp_restore(&g.sim.game, g.world);
    bn_sw8_set_self(g.renderer, -1, NULL);
    if (g.gpu) bn_gpu_set_self(g.gpu, -1, NULL);
    bn_sw8_set_extra(g.renderer, NULL);
    if (g.gpu) bn_gpu_set_extra(g.gpu, NULL);
    g.render_ns_win += bn_plat_time_ns() - t0;
    g.render_n_win++;

    if (g.args.title) return;                     /* DEVLOG #052: за главным меню — только сцена, без надписей */
    /* HUD (M5): оружие в руках, здоровье, патроны, ключи, сообщения; в свободной камере — прицел */
    if (!g.noclip && g.sim.world) {
        const int64_t t_q16 = ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock);
        bn_ui_draw_hud(&g.ui, &g.frame, &g.tiles, g.paldata, &g.sim, g.me, t_q16);
    } else {
        bn_sw8_src cross = bn_sw8_src_tile(&g.tiles.tiles[BN_PIC_CROSSHAIR]);
        bn_sw8_rotatesprite(&g.frame, &cross, g.paldata, 160 << 16, 100 << 16, 65536, 0, 0, 0, 0, NULL);
    }

    char line[48];
    bn_sw8_text(&g.frame, 7, 7, 1, BN_TC_BLACK, g.map_label);
    bn_sw8_text(&g.frame, 6, 6, 1, BN_TC_WHITE, g.map_label);
    const int32_t uk = ui_scale();
    if (g.noclip) hud_text(6, 22, "NOCLIP");
    else if (g.sim.world) {
        const bn_player *pl = &g.sim.players[g.me];
        char st[48];
        int n = 0;
        if (g.args.play) { memcpy(st + n, "DEMO ", 5); n += 5; }
        if (pl->flags & BN_PL_JETPACK) { memcpy(st + n, "JETPACK ", 8); n += 8; }
        if (pl->flags & BN_PL_IN_WATER) { memcpy(st + n, "WATER ", 6); n += 6; }
        if (pl->flags & BN_PL_CROUCH) { memcpy(st + n, "CROUCH ", 7); n += 7; }
        st[n] = 0;
        if (n) hud_text(6, 22, st);
    }
    if (g.net.active) {                           /* M10: игрок, задержка ввода, RTT */
        const bn_net_session *ns = bn_netapp_session(&g.net);
        char nl[96];
        int32_t rtt = ns->rtt_ms;
        for (int32_t p = 1; ns->role == BN_NET_HOST && p < ns->cfg.nplayers; ++p)
            if (ns->peer[p].rtt_ms > rtt) rtt = ns->peer[p].rtt_ms;
        if (ns->state == BN_NET_LOBBY && ns->role == BN_NET_HOST) {
            int32_t in = 1;
            for (int32_t p = 1; p < ns->cfg.nplayers; ++p) in += ns->peer[p].conn >= 0 && ns->peer[p].joined;
            if (g.net.active == BN_NETAPP_UDP && g.host_addr[0])   /* DEVLOG #052: адрес — на экране */
                snprintf(nl, sizeof nl, "NET LOBBY %d/%d - JOIN %s:%u - ENTER STARTS", (int)in, (int)ns->cfg.nplayers,
                         g.host_addr, (unsigned)bn_udp_port(g.net.udp));
            else if (g.net.active == BN_NETAPP_UDP)
                snprintf(nl, sizeof nl, "NET LOBBY %d/%d PORT %u - ENTER STARTS", (int)in, (int)ns->cfg.nplayers,
                         (unsigned)bn_udp_port(g.net.udp));
            else snprintf(nl, sizeof nl, "NET LOBBY %d/%d", (int)in, (int)ns->cfg.nplayers);
        }
        else if (ns->state == BN_NET_LOBBY) snprintf(nl, sizeof nl, ns->me < 0 ? "NET CONNECTING..." : "NET JOINED, WAITING FOR HOST");
        else if (ns->state == BN_NET_DESYNC) snprintf(nl, sizeof nl, "NET DESYNC AT %u", (unsigned)ns->desync_tick);
        else if (ns->state == BN_NET_CLOSED) snprintf(nl, sizeof nl, "NET %s", net_closed_why(ns));
        else snprintf(nl, sizeof nl, "NET P%d/%d D%d RTT %d", (int)g.me + 1, (int)ns->cfg.nplayers, (int)ns->cfg.delay, (int)rtt);
        hud_text(6, 22 + 8 * uk, nl);
    }
    if (!g.fps_overlay) {                         /* со счётчиком на экране мелкая строка не нужна */
        fmt_num(line, g.use_gpu && g.gpu ? (g.use_gpu == 2 ? "TC FPS " : "GPU FPS ") : "FPS ", g.fps);
        bn_sw8_text(&g.frame, 6, 16, 1, BN_TC_WHITE, line);
    }
    /* --takeover: подсказка, пока ведёт бот, и 3 с после того, как управление перешло игроку */
    if (g.args.takeover && g.sim.world && !g.noclip) {
        const char *tip = bot_driving() ? "BOT TOUR - PRESS ANY KEY TO PLAY"
                                        : (g.sim.tick - g.taken_tick < 180 ? "YOU HAVE CONTROL" : NULL);
        if (tip) hud_text((g.frame.width - 4 * uk * (int32_t)strlen(tip)) / 2, 20 * uk, tip);
    }
    if (g.args.autoplay > 0 && g.sim.world && !g.noclip) {          /* DEVLOG #066: отсчёт и «играет бот» */
        char at[64];
        const int32_t left = autoplay_countdown();
        at[0] = 0;
        if (g.auto_bot) snprintf(at, sizeof at, "THE BOT PLAYS - PRESS ANY KEY TO PLAY");
        else if (left > 0) snprintf(at, sizeof at, "THE BOT PLAYS IN %d - PRESS ANY KEY", (int)left);
        else if (g.auto_back_tick && g.sim.tick - g.auto_back_tick < 180) snprintf(at, sizeof at, "YOU HAVE CONTROL");
        /* ниже сообщений игры (подбор — 24, уведомления — 30), чтобы не наползать на них */
        if (at[0]) hud_text((g.frame.width - 4 * uk * (int32_t)strlen(at)) / 2, 44 * uk, at);
    }
    if (g.notice[0] && (g.notice_frames > 0 || bn_plat_time_ns() < g.notice_until_ns)) {
        hud_text((g.frame.width - 4 * uk * (int32_t)strlen(g.notice)) / 2, 30 * uk, g.notice);
        if (g.notice_frames > 0) g.notice_frames--;
    }
    if (g.noclip) {
        fmt_num(line, "SECTOR ", c.sector);
        hud_text(6, g.frame.height - 8 * uk, line);
        fmt_num(line, "RENDER US ", g.render_us);
        hud_text(110 * uk, g.frame.height - 8 * uk, line);
    }
}

/* 3D-вид рисуется в базовой палитре (M3), карта и тестовый кадр — в тестовой палитре M0. */
static const bn_palette *view_palette(void)
{
    if (g.editing) return bn_edapp_palette();
    return (g.view == VIEW_3D && g.renderer) ? &g.paldata->pal : &g.pal;
}

/* Камера под водой (сектор lotag 2): синяя палитра и глухой звук. M8: по сектору глаз, а не
 * тела — у поверхности воды-портала глаза могут быть уже над водой. */
static int32_t camera_underwater(void)
{
    if (g.noclip || !g.sim.world) return 0;
    bn_camera c;
    player_camera(&c);
    const int32_t s = c.sector;
    return s >= 0 && g.world->sectors[s].lotag == BN_LOTAG_WATER;
}

static void sync_palette(void)
{
    int32_t want = view_palette() == &g.pal ? 0 : 1;
    const bn_palette *p = view_palette();
    int32_t flash = 0;
    if (want == 1 && !g.noclip && g.sim.world && !g.editing) {
        p = bn_ui_palette(&g.ui, &g.sim, g.me, camera_underwater(), p);
        flash = g.ui.flash_on;
    }
    if (g.present && (want != g.shown_pal || flash || g.shown_flash)) {
        bn_present_set_palette(g.present, p);
        g.shown_pal = want;
        g.shown_flash = flash;
    }
}

/* Счётчик кадров поверх кадра (F8, --fps, полноэкранный режим): кто рисует — SW8 или GPU. */
static void draw_fps_overlay(void)
{
    char label[32];
    if (g.editing) snprintf(label, sizeof label, "EDIT %dx%d", (int)g.frame.width, (int)g.frame.height);
    else if (g.view != VIEW_3D) snprintf(label, sizeof label, "2D %dx%d", (int)g.frame.width, (int)g.frame.height);
    else view_res_label(label, sizeof label);
    bn_fps_overlay_draw(&g.fpsm, &g.frame, view_palette(), ui_scale(), label);
}

static void render_frame(void)
{
    g.gpu_overlay = 0;
    if (g.editing) { bn_edapp_render(); return; }
    if (g.view == VIEW_3D && g.world && g.renderer) { render_3d_view(); return; }
    if (g.view == VIEW_MAP && g.world) { render_map_view(); return; }
    bn_testcard_params tp;
    tp.tick      = g.sim.tick;
    tp.alpha_q16 = bn_clock_alpha_q16(&g.clock);
    tp.tps       = g.tps;
    tp.fps       = g.fps;
    tp.build_id  = (uint32_t)bn_plat_is_web();
    bn_sw8_testcard(&g.frame, &tp);
}

static void finish(void)
{
    /* Интервал — до последнего кадра, учтённого часами, а не до «сейчас»: иначе в замер
     * попадает работа после цикла (скриншот, запись файла), и тиков «не хватает»
     * (CI 2026-11-28: glReadPixels на llvmpipe+ASan ≈40 мс → diff=-2). */
    uint64_t elapsed = g.last_clock_ns - g.run_start_ns - g.paused_ns;   /* без паузы в меню */
    /* Ожидаемое число шагов за прошедшее время; отклонение больше 1 — ошибка часов. */
    uint64_t expect_ticks = elapsed * BN_SIM_HZ / NS_PER_SEC;
    int64_t  diff = (int64_t)g.run_ticks - (int64_t)expect_ticks;
    uint32_t avg_tps = rate_rounded(g.run_ticks, elapsed);
    printf("[bn] done: ticks=%u elapsed_ms=%llu expected_ticks=%llu diff=%lld avg_tps=%u "
           "tps_range=[%u..%u] frames=%u dropped=%u hash=0x%016llx\n",
           g.run_ticks, (unsigned long long)(elapsed / 1000000u), (unsigned long long)expect_ticks,
           (long long)diff, avg_tps, g.tps_min, g.tps_max, g.frames, g.clock.dropped,
           (unsigned long long)bn_sim_hash(&g.sim));
    if (g.args.expect_tps) {
        int ok = avg_tps == g.args.expect_tps && diff >= -1 && diff <= 1 && g.clock.dropped == 0;
        printf("[bn] expect-tps %u: %s\n", g.args.expect_tps, ok ? "PASS" : "FAIL");
        if (!ok) g.exit_code = 1;
    }
    if (!g.args.headless && g.pacer.frames > 1) {      /* DEVLOG #070: темп кадров за запуск */
        const uint32_t mhz = bn_pacer_refresh_mhz(&g.pacer);
        const uint32_t pct = (uint32_t)((uint64_t)g.pacer.on_grid * 100u / (uint32_t)(g.pacer.frames - 1));
        printf("[bn] frame pacing: %s, display %u.%03u Hz, frames on the refresh grid %u%%, resyncs %u, skipped %u\n",
               !g.args.fps_limit ? "no limit" : bn_plat_is_web() ? "browser frames" :
               g.pace_mode == PACE_VSYNC ? "vertical sync" : g.pace_mode == PACE_TIMER ? "own timer" : "probe",
               (unsigned)(mhz / 1000u), (unsigned)(mhz % 1000u), (unsigned)pct, (unsigned)g.pacer.resyncs,
               (unsigned)g.pacer.skipped);
    }
    if (g.args.dump_frame) { g.gpu_readback = 1; render_frame(); dump_sw8_frame(g.args.dump_frame); }
    if (!g.args.headless && g.sim.world)                          /* M15.4: оформление мира (проверка) */
        printf("[bn] world fx: art %d, events %u, particles %d, bullet marks %d, blood stains %d, no room %u\n", (int)g.wfx.art,
               (unsigned)g.wfx.events, (int)g.wfx.nparts, (int)g.wfx.nholes, (int)g.wfx.nstains, (unsigned)g.wfx.dropped);
    if (g.args.record) {
        bn_wbuf b;
        bn_wbuf_init(&b);
        bn_demo_write(&g.demo, &b);
        FILE *f = bn_fopen(g.args.record, "wb");
        if (!f || b.failed || fwrite(b.data, 1, b.size, f) != b.size) { fprintf(stderr, "[bn] cannot write %s\n", g.args.record); g.exit_code = 1; }
        else printf("[bn] demo: %u ticks -> %s (%zu bytes)\n", g.demo.ticks, g.args.record, b.size);
        if (f) fclose(f);
        bn_wbuf_free(&b);
    }
    if (g.net.active) {
        const bn_net_session *ns = bn_netapp_session(&g.net), *host = &g.net.nodes[0].net;
        printf("[bn] net: player %d of %d, input delay %d, ticks", (int)g.me, (int)ns->cfg.nplayers, (int)ns->cfg.delay);
        for (int32_t i = 0; i < g.net.nnodes; ++i) printf("%s%u", i ? "/" : " ", (unsigned)g.net.nodes[i].net.next_sim);
        if (host->role == BN_NET_HOST) {          /* сверяет хэши хост; у клиента в UDP узел 0 — он сам */
            printf(", host checks ok %u, desync %s", (unsigned)host->checks_ok, host->desync_tick == BN_NET_NO_TICK ? "none" : "YES");
            if (host->desync_tick != BN_NET_NO_TICK) printf(" at tick %u (player %d)", (unsigned)host->desync_tick, (int)host->desync_player);
        } else {
            printf(", hash checks by the host, desync %s", ns->desync_tick == BN_NET_NO_TICK ? "none" : "YES");
            if (ns->desync_tick != BN_NET_NO_TICK) printf(" at tick %u", (unsigned)ns->desync_tick);
        }
        const uint64_t play_ns = g.net_started && g.last_clock_ns > g.net_start_ns ? g.last_clock_ns - g.net_start_ns : 0;
        const uint32_t tempo = play_ns ? (uint32_t)((uint64_t)ns->next_sim * NS_PER_SEC * 100u / BN_SIM_HZ / play_ns) : 0;
        const uint32_t secs = play_ns / NS_PER_SEC ? (uint32_t)(play_ns / NS_PER_SEC) : 1u;
        printf(", tempo %u%%, restarts %u, sent %llu B/s, received %llu B/s\n", (unsigned)tempo, (unsigned)g.net_restarts,
               (unsigned long long)(ns->sent_bytes / secs), (unsigned long long)(ns->recv_bytes / secs));
        if (ns->role == BN_NET_HOST && ns->cfg.nplayers > 1) {
            char peers[256];
            net_peers_line(ns, peers, sizeof peers);
            printf("[bn] net: players: %s\n", peers);
        }
        if (g.pred_cmp)
            printf("[bn] net: prediction checked on %u ticks: exact %u%%, error avg %lld max %lld units\n", (unsigned)g.pred_cmp,
                   (unsigned)(g.pred_exact * 100u / g.pred_cmp), (long long)(g.pred_err_sum / g.pred_cmp), (long long)g.pred_err_max);
        if (host->desync_tick != BN_NET_NO_TICK || ns->state == BN_NET_DESYNC) g.exit_code = 1;
        if (g.net.active == BN_NETAPP_UDP || g.net.active == BN_NETAPP_WS) {
            /* выход: BYE всем; ошибка — игра не началась, связь с хостом потеряна или отказ */
            bn_netapp_leave(&g.net, (uint32_t)((g.last_clock_ns - g.run_start_ns) / 1000000u));
            if (!g.net_started || (ns->state == BN_NET_CLOSED && ns->reject_reason != BN_NET_REJ_HOST_LEFT)) {
                printf("[bn] net: FAILED (%s)\n", g.net_started ? net_closed_why(ns) :
                       (ns->state == BN_NET_CLOSED ? net_closed_why(ns) : "the game did not start"));
                g.exit_code = 1;
            }
        }
    }
    if (g.args.walkthrough && g.args.takeover) {
        printf("[bn] walkthrough: %s at tick %u, bot laps %d\n", g.taken ? "TAKEN OVER" : "BOT DRIVING", g.sim.tick, (int)g.laps);
    } else if (g.args.walkthrough) {
        const int route = bn_walker_route_done(&g.walker) && !g.walker.failed;
        const int ok = (g.sim.game.level_done || route) && !g.sim.game.pl[g.me].dead;
        printf("[bn] walkthrough: %s at tick %u, kills %d/%d, health %d\n",
               ok ? (g.sim.game.level_done ? "LEVEL DONE" : "ROUTE DONE") : "NOT DONE", g.sim.tick,
               (int)g.sim.game.pl[g.me].kills, (int)g.sim.game.kills_total, (int)g.sim.game.pl[g.me].health);
        if (!ok) g.exit_code = 1;
    }
    if (g.args.walkthrough) printf("[bn] footsteps: own %d, others %d, landings %d; gunfire: shots %d (tails %d, shells %d), "
                                   "impacts %d, whiz %d; music track %d\n", (int)g.ui.steps_own, (int)g.ui.steps_world,
                                   (int)g.ui.landings, (int)g.ui.shots, (int)g.ui.tails, (int)g.ui.shells, (int)g.ui.impacts,
                                   (int)g.ui.whizzes, (int)g.ui.mixer.music.track_next);
    if (g.args.play) printf("[bn] demo played: %u of %u ticks, sim hash 0x%016llx\n", g.play_pos < g.demo.ticks ? g.play_pos : g.demo.ticks,
                            g.demo.ticks, (unsigned long long)bn_sim_hash(&g.sim));
    if (g.args.edit) {
        char msg[160];
        const int32_t bad = bn_edit_check(g.edworld, msg, sizeof msg);
        printf("[bn] editor: macro %s, %d sectors, %d walls, %d sprites, check %d, world hash 0x%016llx\n",
               bn_edapp_macro_done() ? "done" : "NOT DONE", (int)g.edworld->numsectors, (int)g.edworld->numwalls,
               (int)g.edworld->sprites_used, (int)bad, (unsigned long long)bn_edapp_world_hash());
        if (g.args.edit_macro && (!bn_edapp_macro_done() || bn_edapp_macro_errors() || bad)) g.exit_code = 1;
        const bn_tutor *t = bn_edapp_tutor();
        if (t) printf("[bn] tutorial: screen %d, lesson %d, step %d, done mask 0x%x\n", (int)bn_tutor_screen(t),
                      (int)bn_tutor_lesson(t) + 1, (int)bn_tutor_step(t) + 1, (unsigned)bn_tutor_done_mask(t));
    }
}

/* Враги уровня по видам (из описаний в сценариях) — видно, что мод подключился. */
static void log_enemies(void)
{
    const bn_scripts *sc = g.sim.scripts;
    int32_t n[BN_MAX_ENEMY_DEFS];
    memset(n, 0, sizeof n);
    for (int32_t i = 0; i < g.sim.game.nactors_hi; ++i) {
        const bn_actor *a = &g.sim.game.actors[i];
        const int32_t d = bn_game_enemy_def(a);
        if (d >= 0 && d < BN_MAX_ENEMY_DEFS) n[d]++;
    }
    char line[512];
    int len = snprintf(line, sizeof line, "[bn] enemies: %d total", (int)g.sim.game.kills_total);
    for (int32_t d = 0; d < bn_scripts_enemy_count(sc) && len > 0 && (size_t)len < sizeof line; ++d)
        len += snprintf(line + len, sizeof line - (size_t)len, ", %s %d", bn_scripts_enemy(sc, d)->name, (int)n[d]);
    printf("%s\n", line);
}

/* Базовый контент (ADR-0018, ADR-0019): каталог с content.txt — состав по строкам «tiles ФАЙЛ», «sounds ФАЙЛ»,
 * «music ФАЙЛ» (# — комментарий; без content.txt — base.bntiles и base.bnsounds). Тайлы и звуки грузятся при
 * старте, музыка — когда файл есть: в браузере оболочка докачивает её после запуска (content_poll_music).
 * --content DIR — только этот каталог, none — без контента; иначе content/ в текущем каталоге, затем рядом с
 * программой. */
enum { CF_TILES = 0, CF_SOUNDS = 1, CF_MUSIC = 2 };
/* Дорожки музыки базового контента (game/content/README.md): уровень, меню, карты */
enum { MUSIC_LEVEL = 0, MUSIC_MENU = 1, MUSIC_PORTALS = 2, MUSIC_ZOO = 3, MUSIC_TRAPS = 4, MUSIC_TESTMAPS = 5 };

static int file_exists(const char *path)
{
    FILE *f = bn_fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = bn_fopen(path, "rb");
    if (!f) return NULL;
    size_t cap = 1 << 16, n = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    while (buf) {
        n += fread(buf + n, 1, cap - n, f);
        if (n < cap) break;
        uint8_t *nb = (uint8_t *)realloc(buf, cap * 2);
        if (!nb) { free(buf); buf = NULL; break; }
        buf = nb;
        cap *= 2;
    }
    fclose(f);
    *size = n;
    return buf;
}

static void content_add(int32_t kind, const char *file)
{
    if (g.ncontent >= (int32_t)(sizeof g.content_files / sizeof g.content_files[0])) return;
    g.content_files[g.ncontent].kind = kind;
    g.content_files[g.ncontent].done = 0;
    snprintf(g.content_files[g.ncontent].file, sizeof g.content_files[0].file, "%s", file);
    g.ncontent++;
}

/* content.txt → список файлов. 0 — ошибка (текст выведен). */
static int read_content_txt(const char *dir)
{
    char path[700];
    size_t size = 0;
    snprintf(path, sizeof path, "%s/content.txt", dir);
    char *text = (char *)read_file(path, &size);
    g.ncontent = 0;
    if (!text) { content_add(CF_TILES, "base.bntiles"); content_add(CF_SOUNDS, "base.bnsounds"); return 1; }
    char *tmp = (char *)realloc(text, size + 1);
    if (!tmp) { free(text); return 0; }
    text = tmp;
    text[size] = '\0';
    int ok = 1, line = 0;
    for (char *p = text; *p && ok;) {
        char *e = strchr(p, '\n');
        if (e) *e = '\0';
        ++line;
        char *hash = strchr(p, '#');
        if (hash) *hash = '\0';
        char key[16] = "", val[128] = "";
        const int got = sscanf(p, "%15s %127s", key, val);
        p = e ? e + 1 : p + strlen(p);
        if (got <= 0) continue;
        const int bad_name = got < 2 || val[0] == '/' || val[0] == '\\' || strstr(val, "..") || strchr(val, ':');
        const int32_t kind = !strcmp(key, "tiles") ? CF_TILES : !strcmp(key, "sounds") ? CF_SOUNDS : !strcmp(key, "music") ? CF_MUSIC : -1;
        if (kind < 0 || bad_name) { fprintf(stderr, "[bn] content: %s:%d: expected 'tiles|sounds|music FILE' inside the folder\n", path, line); ok = 0; }
        else content_add(kind, val);
    }
    free(text);
    return ok;
}

static void find_content(void)
{
    char path[700];
    g.content_dir[0] = '\0';
    g.ncontent = 0;
    if (g.args.content && !strcmp(g.args.content, "none")) { printf("[bn] content: none (built-in procedural tiles and sounds)\n"); return; }
    const char *base = bn_plat_base_dir();
    char cand[2][600];
    int32_t n = 0;
    if (g.args.content) snprintf(cand[n++], sizeof cand[0], "%s", g.args.content);
    else {
        snprintf(cand[n++], sizeof cand[0], "content");
        if (base && base[0]) snprintf(cand[n++], sizeof cand[0], "%scontent", base);
    }
    for (int32_t i = 0; i < n; ++i) {
        /* «%.599s» — строка кандидата короче 600 (GCC -O3 иначе видит путь до конца всего массива cand) */
        snprintf(path, sizeof path, "%.599s/content.txt", cand[i]);
        const int has_txt = file_exists(path);
        snprintf(path, sizeof path, "%.599s/base.bntiles", cand[i]);
        if (!has_txt && !file_exists(path)) continue;
        snprintf(g.content_dir, sizeof g.content_dir, "%.599s", cand[i]);
        if (!read_content_txt(g.content_dir)) g.ncontent = 0;
        return;
    }
    if (g.args.content) fprintf(stderr, "[bn] content: %s: no content.txt or base.bntiles — built-in procedural tiles and sounds\n", g.args.content);
    else printf("[bn] content: not found (content/) — built-in procedural tiles and sounds\n");
}

/* Тайлы базового контента поверх процедурных (до тайлов мода). 0 — успех или контента нет. */
static int load_content_tiles(void)
{
    for (int32_t i = 0; i < g.ncontent; ++i) {
        if (g.content_files[i].kind != CF_TILES) continue;
        char path[800], err[256];
        size_t size = 0;
        snprintf(path, sizeof path, "%s/%s", g.content_dir, g.content_files[i].file);
        uint8_t *d = read_file(path, &size);
        if (!d) { fprintf(stderr, "[bn] content: %s: cannot read\n", path); return -1; }
        const int rc = bn_tileset_load_pack(&g.tiles, d, size, err, sizeof err);
        free(d);
        if (rc) { fprintf(stderr, "[bn] content: %s: %s\n", path, err); return -1; }
    }
    return 0;
}

/* Звуки и музыка базового контента (ADR-0019) поверх синтезированного банка. Музыка, которой ещё нет
 * (браузер докачивает её после запуска), — позже: content_poll_music. */
static void load_content_sounds(int32_t kinds_mask, int verbose)
{
    for (int32_t i = 0; i < g.ncontent; ++i) {
        const int32_t kind = g.content_files[i].kind;
        if (kind == CF_TILES || g.content_files[i].done || !(kinds_mask & (1 << kind))) continue;
        char path[800], err[256];
        size_t size = 0;
        snprintf(path, sizeof path, "%s/%s", g.content_dir, g.content_files[i].file);
        uint8_t *d = read_file(path, &size);
        if (!d) {
            if (kind == CF_SOUNDS) { printf("[bn] content: %s: none (synthesized sounds)\n", path); g.content_files[i].done = 1; }
            continue;                                /* музыка: ещё не пришла */
        }
        if (bn_ui_load_sounds(&g.ui, d, size, err, sizeof err)) fprintf(stderr, "[bn] content: %s: %s\n", path, err);
        else if (verbose || kind == CF_MUSIC)
            printf("[bn] content: %s: sounds %d, music tracks %d (%.0f s in all packs)\n", g.content_files[i].file,
                   (int)g.ui.bank.pack_sounds, (int)g.ui.bank.music_tracks, (double)g.ui.bank.pack_samples / BN_SFX_RATE);
        g.content_files[i].done = 1;
        free(d);
    }
}

/* DEVLOG #070: работа распаковки музыки на кадр — байт суммы или отсчётов (≈ 0,5–1 мс в wasm; пакет целиком —
 * до 22 мс, кадр терялся). Самый большой пакет (≈ 3,3 млн отсчётов) — за ≈ 0,5 с. */
#define MUSIC_STEP_BUDGET 131072u

static void music_loader_free(void)
{
    if (!g.music_ld_data) return;
    bn_soundpack_loader_free(&g.music_ld);
    free(g.music_ld_data);
    g.music_ld_data = NULL;
}

static void content_poll_music(void)
{
    if (g.music_ld_data) {                           /* идёт распаковка — шаг на кадр */
        char err[256];
        const int rc = g.ui.bank_ok ? bn_soundpack_loader_step(&g.music_ld, &g.ui.bank, MUSIC_STEP_BUDGET, err, sizeof err) : -1;
        if (rc == 1) return;
        const int32_t i = g.music_ld_file;
        if (rc) fprintf(stderr, "[bn] content: %s/%s: %s\n", g.content_dir, g.content_files[i].file, g.ui.bank_ok ? err : "no sound bank");
        else printf("[bn] content: %s: sounds %d, music tracks %d (%.0f s in all packs)\n", g.content_files[i].file,
                    (int)g.ui.bank.pack_sounds, (int)g.ui.bank.music_tracks, (double)g.ui.bank.pack_samples / BN_SFX_RATE);
        g.content_files[i].done = 1;
        music_loader_free();
        return;
    }
    if (!g.content_dir[0] || g.content_poll-- > 0) return;
    g.content_poll = 30;                             /* раз в ~полсекунды */
    for (int32_t i = 0; i < g.ncontent; ++i) {       /* музыка, которая уже пришла: начать распаковку частями */
        if (g.content_files[i].kind != CF_MUSIC || g.content_files[i].done) continue;
        char path[800];
        size_t size = 0;
        snprintf(path, sizeof path, "%s/%s", g.content_dir, g.content_files[i].file);
        uint8_t *d = read_file(path, &size);
        if (!d) continue;                            /* ещё не пришла */
        g.music_ld_data = d;
        g.music_ld_file = i;
        bn_soundpack_loader_init(&g.music_ld, d, size);
        return;
    }
}

/* Дорожка музыки карты: «срез» и карты из файлов (моды) — уровень; порталы, «Зоопарк», ловушки — свои;
 * остальные тестовые карты — одна общая. */
static int32_t map_music_track(int from_file)
{
    const char *l = g.map_label;
    if (from_file) return MUSIC_LEVEL;
    if (!strncmp(l, "SLICE", 5)) return MUSIC_LEVEL;
    if (!strncmp(l, "PORTALS", 7)) return MUSIC_PORTALS;
    if (!strncmp(l, "ZOO", 3)) return MUSIC_ZOO;
    if (!strncmp(l, "TRAPS", 5)) return MUSIC_TRAPS;
    return MUSIC_TESTMAPS;
}

/* Мод и сценарии (M6): до подключения мира — мод может задать карту. 0 — ошибка. */
static int setup_content(void)
{
    char err[512];
    if (g.args.mod) {
        if (bn_mod_open(&g.mod, g.args.mod, err, sizeof err)) { fprintf(stderr, "[bn] mod: %s\n", err); return 0; }
        g.have_mod = 1;
        if (g.mod.map[0] && !g.args.map_path && !g.args.testmap) {
            bn_mod_path(&g.mod, g.mod.map, g.mod_map, sizeof g.mod_map);
            g.args.map_path = g.mod_map;
        }
    }
    if (g.have_mod || g.args.scripts) {
        bn_scripts *sc = bn_mod_load_scripts(g.have_mod ? &g.mod : NULL, g.args.scripts, err, sizeof err);
        if (!sc) { fprintf(stderr, "[bn] scripts: %s\n", err); return 0; }
        bn_scripts_set_active(sc);
        g.scripts = sc;
    } else {
        g.scripts = bn_scripts_builtin();
    }
    return 1;
}

static int same_layout(const bn_scripts *a, const bn_scripts *b)
{
    if (bn_scripts_enemy_count(a) != bn_scripts_enemy_count(b) || bn_scripts_weapon_count(a) != bn_scripts_weapon_count(b)) return 0;
    for (int32_t i = 0; i < bn_scripts_enemy_count(a); ++i)
        if (strcmp(bn_scripts_enemy(a, i)->name, bn_scripts_enemy(b, i)->name) != 0) return 0;
    return 1;
}

static int dev_mode(void)
{
#if defined(NDEBUG)
    return g.args.dev;
#else
    return 1;
#endif
}

static void restart_level(void);
static void pace_reset(const char *why);

/* Ввод своего игрока на тик: бот маршрута (--walkthrough), клавиатура или свободная камера (стоим). */
static void sample_local_input(bn_input *in)
{
    memset(in, 0, sizeof *in);
    if (g.args.net_bot && g.sim.world) {                 /* M10.3: проверка сети без людей */
        bn_bot_input(&g.bot, g.world, &g.sim.players[g.me], in);
        if (g.sim.game.pl[g.me].dead > 90) in->buttons |= BN_BTN_USE;
        g.look_ang = (bn_angle)in->ang << 16;
    } else if (bot_driving() && g.sim.world) {
        bn_walker_input(&g.walker, &g.sim, g.me, in);
        if (g.auto_bot && g.sim.game.pl[g.me].dead > 90) in->buttons |= BN_BTN_USE;   /* DEVLOG #066: убит — заново */
        g.look_ang = (bn_angle)in->ang << 16;
        g.look_horiz = in->horiz;                         /* DEVLOG #066: бот наклоняет взгляд на цель */
        if (!g.args.takeover && !g.walk_done_tick && bn_walker_route_done(&g.walker)) g.walk_done_tick = g.sim.tick + 1;
    } else if (!g.noclip && g.sim.world) {
        player_input(g.keys | g.keys_latch, in);
    } else {
        in->ang = (uint16_t)(g.sim.players[g.me].ang >> 16);
        cam_tick(g.keys | g.keys_latch);
    }
    g.keys_latch = 0;                                     /* дальше в этом кадре — только удерживаемое */
}

/* Игрок для камеры: свой из симуляции; в сети (M10) — ещё его ввод, отданный на будущие тики
 * (D тиков): только движение, по миру последнего подтверждённого тика (как fakedomovethings). */
static void update_view_player(void)
{
    g.view_pl = g.sim.players[g.me];
    if (!g.net.active || !g.net_started || !g.sim.world || g.sim.game.pl[g.me].dead) return;
    const bn_net_session *ns = bn_netapp_session(&g.net);
    for (uint32_t t = ns->next_sim; t < ns->local_next; ++t) {
        const bn_input *in = bn_net_pending_local(ns, t);
        if (in) bn_player_tick(&g.view_pl, g.world, &g.sim.tuning, in);
    }
    const uint32_t k = ns->local_next & 255u;          /* предсказано: после тиков [0, local_next) */
    g.pred_x[k] = g.view_pl.x_q8;
    g.pred_y[k] = g.view_pl.y_q8;
    g.pred_tick[k] = ns->local_next;
}

/* Сверка предсказания: подтверждённое положение после тика next_sim против предсказанного D тиков назад. */
static void check_prediction(const bn_net_session *ns)
{
    const uint32_t k = ns->next_sim & 255u;
    if (g.pred_tick[k] != ns->next_sim || g.sim.game.pl[g.me].dead) return;
    const bn_player *pl = &g.sim.players[g.me];
    const int64_t dx = (pl->x_q8 - g.pred_x[k]) >> 8, dy = (pl->y_q8 - g.pred_y[k]) >> 8;
    const int64_t e = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
    g.pred_cmp++;
    if (e == 0) g.pred_exact++;
    if (e > g.pred_err_max) g.pred_err_max = e;
    g.pred_err_sum += e;
}

/* DEVLOG #057: стенд оформления — каждые 30 тиков перед камерой событие BN_EV_FX по кругу: пуля в стену
 * (материалы — по очереди, а не по тайлу), в воду, в тело; пинок; гибель; механизм. Симуляцию не трогает. */
static void fx_stand_tick(const bn_camera *c)
{
    if (g.sim.tick % 30 != 0 || c->sector < 0) return;
    const int32_t k = (int32_t)(g.sim.tick / 30) % 12;
    const int32_t vx = bn_cos_lerp(c->ang) >> 16, vy = bn_sin_lerp(c->ang) >> 16;
    bn_event e;
    memset(&e, 0, sizeof e);
    e.type = BN_EV_FX;
    e.ang = c->ang;
    e.sprite = -1;
    e.where = -1;
    bn_rayhit h;
    bn_hitscan(g.world, c->x, c->y, c->z, c->sector, vx, vy, 800, 0, 8192, &h);
    if (k < 8) {                                   /* пуля в то, что перед камерой (чуть ниже центра) */
        if (h.type == BN_HIT_NONE || h.sky) return;
        e.id = BN_FX_BULLET;
        e.x = h.x; e.y = h.y; e.z = h.z;
        e.vz = 800;
        e.mat = (uint8_t)(k == 7 ? BN_MAT_WATER : k);   /* бетон, кирпич, плитка, грунт, металл, дерево, стекло, вода */
        if (h.type == BN_HIT_WALL) { e.surf = BN_SURF_WALL; e.where = h.wall; }
        else { e.surf = h.plane == BN_PLANE_CEIL ? BN_SURF_CEIL : BN_SURF_FLOOR; e.where = h.sector; }
        bn_wfx_event(&g.wfx, g.world, &e);
        return;
    }
    /* тело перед камерой — на 3/5 пути до стены (брызги за ним — на стену), не дальше 640: пуля, пинок, гибель
     * (у ног), механизм */
    int64_t dist = h.type != BN_HIT_NONE ? (int64_t)bn_isqrt64((uint64_t)(((int64_t)h.x - c->x) * ((int64_t)h.x - c->x) +
                                                                       ((int64_t)h.y - c->y) * ((int64_t)h.y - c->y))) * 3 / 5 : 320;
    if (dist > 640) dist = 640;
    const int32_t px = c->x + (int32_t)(vx * dist / 16384), py = c->y + (int32_t)(vy * dist / 16384);
    const int32_t s = bn_updatesector(g.world, px, py, c->sector);
    if (s < 0) return;
    bn_coord cz, fz;
    bn_getzsofslope(g.world, s, px, py, &cz, &fz);
    e.x = px; e.y = py; e.z = c->z + 160 * 16;          /* чуть ниже глаз */
    if (e.z > fz - 200 * 16) e.z = fz - 200 * 16;
    e.surf = BN_SURF_SPRITE;
    e.where = s;
    e.mat = BN_MAT_FLESH;
    if (k == 8) e.id = BN_FX_BULLET;
    else if (k == 9) { e.id = BN_FX_MELEE; e.where = 0; }
    else if (k == 10) { e.id = BN_FX_DEATH; e.z = fz; }
    else { e.id = BN_FX_BULLET; e.mat = BN_MAT_METAL; }
    /* у тела нет спрайта: сектор берётся из where (см. bn_wfx_event) */
    bn_wfx_event(&g.wfx, g.world, &e);
}

/* После тика: переход через стену-портал (камера без рывка), события для звука и HUD. */
static void after_local_tick(int32_t sec0)
{
    if (g.sim.world && g.view_pl.teleports != g.seen_teleports) {
        /* M8: прошёл стену-портал — прошлое положение переносится тем же преобразованием
         * (камера между тиками едет без рывка); телепорт-эффектор — скачок */
        if (!carry_through_portal(sec0))
            for (int32_t k = 0; k < g.interp.n; ++k) bn_interp_reset(&g.interp, k);
        g.seen_teleports = g.view_pl.teleports;
        g.look_ang = g.view_pl.ang;                 /* телепорт задаёт и направление взгляда */
    }
    if (g.sim.world) {
        bn_camera lc;
        player_camera(&lc);
        bn_ui_tick_events(&g.ui, &g.sim, g.me, &lc);
        bn_ui_tick_steps(&g.ui, &g.sim, g.me, &lc);  /* шаги — по движению после тика (DEVLOG #045) */
        if (!g.args.headless) bn_wfx_tick(&g.wfx, &g.sim, g.noclip ? -1 : g.sim.players[g.me].body);   /* M15.4 */
        if (!g.args.headless && g.args.fx_stand) fx_stand_tick(g.noclip ? &g.cam : &lc);
    }
}

/* Почему сеть закрылась — для экрана и консоли. */
static const char *net_closed_why(const bn_net_session *ns)
{
    switch (ns->reject_reason) {
    case BN_NET_REJ_CONTENT:   return "REJECTED: OTHER MAP, MOD OR VERSION";
    case BN_NET_REJ_FULL:      return "REJECTED: GAME FULL OR STARTED";
    case BN_NET_REJ_PROTO:     return "REJECTED: OTHER NETWORK VERSION";
    case BN_NET_REJ_HOST_LEFT: return "HOST LEFT THE GAME";
    case BN_NET_REJ_TIMEOUT:   return "HOST NOT RESPONDING";
    default:                   return "CLOSED";
    }
}

/* M10.5: игроки у хоста одной строкой — соединение (UDP, браузер, в процессе), RTT, подставленные тики. */
static void net_peers_line(const bn_net_session *ns, char *out, size_t cap)
{
    size_t n = 0;
    out[0] = 0;
    for (int32_t p = 1; p < ns->cfg.nplayers && n < cap; ++p) {
        const bn_net_peer *P = &ns->peer[p];
        const char *kind = g.net.active == BN_NETAPP_LOCAL ? "local" : (P->conn >= BN_NETAPP_WS_CONN ? "browser" : "udp");
        const int w = snprintf(out + n, cap - n, "%sp%d %s rtt %d ms%s%s", n ? ", " : "", (int)p + 1, kind, (int)P->rtt_ms,
                               P->late_ticks ? " late" : "", P->dropped ? (P->left ? " left" : " lost") : "");
        if (w < 0) break;
        n += (size_t)w;
    }
}

/* M10.3: события сети на экран — игрок ушёл или пропал (хост), игра закрылась (клиент). */
static void net_events(void)
{
    const bn_net_session *ns = bn_netapp_session(&g.net);
    char msg[48];
    if (ns->role == BN_NET_HOST && ns->state == BN_NET_RUNNING)
        for (int32_t p = 1; p < ns->cfg.nplayers; ++p)
            if (ns->peer[p].dropped && ns->peer[p].conn >= 0 && !g.net_seen_drop[p]) {
                g.net_seen_drop[p] = 1;
                snprintf(msg, sizeof msg, "PLAYER %d %s", (int)p + 1, ns->peer[p].left ? "LEFT" : "LOST");
                show_notice(msg);
                printf("[bn] net: player %d %s\n", (int)p + 1, ns->peer[p].left ? "left the game" : "lost (no packets)");
            }
    if (ns->role == BN_NET_HOST && ns->state == BN_NET_RUNNING && ns->next_sim / 3600u > g.net_minute) {
        char peers[256];                          /* M10.5: состояние раз в минуту игры */
        g.net_minute = ns->next_sim / 3600u;
        net_peers_line(ns, peers, sizeof peers);
        printf("[bn] net: minute %u: tick %u, host checks ok %u, desync %s; %s\n", (unsigned)g.net_minute,
               (unsigned)ns->next_sim, (unsigned)ns->checks_ok, ns->desync_tick == BN_NET_NO_TICK ? "none" : "YES", peers);
    }
    if (ns->state == BN_NET_CLOSED && !g.net_said_closed) {
        g.net_said_closed = 1;
        show_notice(net_closed_why(ns));
        printf("[bn] net: %s\n", net_closed_why(ns));
    }
}

/* M10: игра началась — свой номер, симуляция с сидом и числом игроков игры. */
static void net_start(void)
{
    const bn_net_session *ns = bn_netapp_session(&g.net);
    g.me = ns->me;
    g.net_started = 1;
    g.net_start_ns = g.last_clock_ns;
    bn_netapp_restart_sim(&g.sim, g.world, g.map, ns->cfg.seed, ns->cfg.nplayers);
    g.look_ang = g.sim.players[g.me].ang;
    g.look_horiz = 0;
    interp_register();
    bn_ui_reset(&g.ui);
    bn_bot_init(&g.bot, ns->cfg.seed + (uint64_t)g.me);
    show_notice(g.me == 0 ? "GAME STARTED - YOU HOST" : "GAME STARTED");
    printf("[bn] net: game started, player %d of %d, input delay %d ticks\n", (int)g.me, (int)ns->cfg.nplayers,
           (int)ns->cfg.delay);
}

/* M10: тики по кадрам хоста. Кадра нет — игра стоит, и долг часов больше 4 тиков не копится. */
static void net_ticks(uint64_t now, int32_t due)
{
    bn_net_session *ns = bn_netapp_session(&g.net);
    const uint32_t now_ms = (uint32_t)((now - g.run_start_ns) / 1000000u);
    bn_netapp_receive(&g.net, now_ms);
    if (!g.net_started && ns->state == BN_NET_RUNNING && ns->me >= 0) net_start();
    net_events();
    int32_t i = 0;
    for (; i < due && g.net_started && ns->state == BN_NET_RUNNING; ++i) {
        bn_input in[BN_MAX_PLAYERS];
        if (!bn_net_pop(ns, in)) break;
        const int32_t sec0 = g.view_pl.sector;
        bn_interp_before_tick(&g.interp);
        bn_sim_tick(&g.sim, in);
        const uint32_t t = ns->next_sim;
        if (g.args.net_corrupt && t == g.args.net_corrupt) g.sim.players[g.me].x_q8 += 1;   /* проверка дампа */
        if (t % ns->cfg.hash_every == 0) {
            bn_netapp_remember(&g.net.nodes[g.net.view], t, &g.sim);
            bn_net_report_hash(ns, t, bn_sim_hash(&g.sim));
        }
        check_prediction(ns);
        if (bn_netapp_restart_due(&g.sim, in)) { restart_level(); g.net_restarts++; memset(g.pred_tick, 0, sizeof g.pred_tick); }
        bn_input mine;
        sample_local_input(&mine);
        bn_net_push_local(ns, &mine);
        update_view_player();
        bn_interp_after_tick(&g.interp);
        after_local_tick(sec0);
        bn_clock_consume(&g.clock);
        g.win_ticks++;
        g.run_ticks++;
    }
    if (i < due && g.clock.acc > UINT64_C(4) * NS_PER_SEC) g.clock.acc = UINT64_C(4) * NS_PER_SEC;
    bn_netapp_send(&g.net, now_ms);
    if (ns->state == BN_NET_DESYNC && !g.net.nodes[g.net.view].dumped) {
        bn_netapp_dump(&g.net.nodes[g.net.view], &g.sim, NULL);
        g.exit_code = 1;
    }
}

/* F5 (разработка): сценарии и тайлы мода заново с диска. Описания те же — игра идёт дальше
 * с новым «мозгом»; изменились — уровень заново. */
static void reload_content(void)
{
    if (!dev_mode()) { printf("[bn] F5: hot reload is for development (debug build or --dev)\n"); return; }
    if (g.args.record || g.args.play) { printf("[bn] F5: not while a demo is recorded or played\n"); return; }
    char err[512];
    bn_scripts *sc = bn_mod_load_scripts(g.have_mod ? &g.mod : NULL, g.args.scripts, err, sizeof err);
    if (!sc) { printf("[bn] F5: %s (old scripts stay)\n", err); return; }
    if (g.have_mod || g.content_dir[0]) {
        bn_sw8_water_free(&g.water, &g.tiles);
        bn_tileset_free(&g.tiles);
        if (bn_tileset_make_test(&g.tiles) || load_content_tiles() || bn_mod_load_tiles(&g.mod, &g.tiles, err, sizeof err))
            printf("[bn] F5: tiles: %s\n", err);
        if (load_voxels()) printf("[bn] F5: voxels failed\n");
        bn_gpu_tiles_changed(g.gpu);                 /* M9: атлас GPU — заново */
        bn_wfx_init(&g.wfx, &g.tiles);               /* M15.4: кадры оформления — из нового набора */
    }
    bn_scripts *old = g.scripts;
    const int same = same_layout(old, sc);
    g.scripts = sc;
    g.scripts_warned = 0;
    bn_scripts_set_active(sc);
    if (same) g.sim.scripts = sc;
    else restart_level();
    if (old != bn_scripts_builtin()) bn_scripts_free(old);
    printf("[bn] F5: scripts reloaded (%s)\n", same ? "game continues" : "definitions changed: level restarted");
}

void bn_app_reload(void) { reload_content(); }

/* Уровень заново: свежая копия карты, новая симуляция (M5). */
static void restart_level(void)
{
    if (g.net.active) {                           /* M10: у всех узлов — на одном тике, с сидом игры */
        const bn_net_session *ns = bn_netapp_session(&g.net);
        bn_netapp_restart_sim(&g.sim, g.world, g.map, ns->cfg.seed, ns->cfg.nplayers);
    } else {
        bn_world_copy(g.world, g.map);
        bn_sim_init(&g.sim, UINT64_C(0xB0175EED), 1);
        bn_sim_attach_world(&g.sim, g.world, NULL);
    }
    g.look_ang = g.sim.players[g.me].ang;
    g.look_horiz = 0;
    if (g.auto_bot) {                                     /* DEVLOG #066: бот начинает уровень сначала */
        int32_t n = 0;
        const bn_walk_step *route = bn_walk_route_slice(&n);
        bn_walker_init(&g.walker, route, n);
    }
    interp_register();
    bn_ui_reset(&g.ui);
    printf("[bn] level restarted\n");
    log_enemies();
}

/* ---- M11.1: сохранения (src/sim/bn_save.h) ----
 * F6 — быстрое сохранение в <--save-dir>/quick.bnsave (по умолчанию saves/, в браузере — /save в
 * IndexedDB), F7 — загрузка. Не в сетевой игре (состояние там общее) и не в редакторе; загрузка — и не
 * во время записи или проигрывания демо. Сохранение привязано к содержимому: карта, сценарии, мод. */
static uint8_t *read_file(const char *path, size_t *size);

static uint64_t content_hash(void)
{
    uint64_t h = bn_demo_map_hash(g.map);                  /* карта как загружена: рабочая копия меняется в игре */
    h = bn_hash_u64(h, g.scripts ? bn_scripts_hash(g.scripts) : 0);
    return bn_hash_bytes(h, g.have_mod ? g.mod.name : "", g.have_mod ? strlen(g.mod.name) : 0);
}

static const char *save_dir(void) { return g.args.save_dir ? g.args.save_dir : "saves"; }

static void quick_save_path(char *out, size_t cap) { snprintf(out, cap, "%s/quick.bnsave", save_dir()); }

#if defined(__EMSCRIPTEN__)
/* Браузер: каталог /save смонтирован оболочкой в IndexedDB — записать его туда (сохранение, настройки).
 * Записи по очереди: пока одна идёт, следующие копятся и уходят одной (меню меняет настройки часто). */
EM_JS(void, bn_js_idb_sync, (const char *what_c), {
    var q = Module.bnIdb || (Module.bnIdb = { busy: false, next: [] });
    q.next.push(UTF8ToString(what_c));
    function run() {
        if (q.busy || !q.next.length) return;
        var batch = q.next;
        q.next = [];
        q.busy = true;
        FS.syncfs(false, function (err) {
            q.busy = false;
            batch.forEach(function (what, i) {
                if (err) { if (!i) console.error('[shell] IndexedDB: ' + err); }
                else console.log('[bn] ' + what + ': stored in IndexedDB');
                if (what === 'save' && Module.onGameSaved) Module.onGameSaved(!err);
                if (what === 'settings' && Module.onSettingsSaved) Module.onSettingsSaved(!err);
            });
            run();
        });
    }
    run();
})
#endif

static const char *save_err_short(int rc)
{
    switch (rc) {
    case BN_SAVE_ERR_FORMAT:  return "NOT A SAVED GAME";
    case BN_SAVE_ERR_VERSION: return "SAVED BY A NEWER VERSION";
    case BN_SAVE_ERR_ENGINE:  return "SAVED BY ANOTHER VERSION";
    case BN_SAVE_ERR_CONTENT: return "SAVED ON ANOTHER MAP OR MOD";
    case BN_SAVE_ERR_CORRUPT: return "SAVE FILE DAMAGED";
    default:                  return "SAVE DOES NOT MATCH";
    }
}

static void say_refused(const char *what, const char *why)
{
    char m[48];
    snprintf(m, sizeof m, "CANNOT %s: %s", what, why);
    show_notice(m);
    printf("[bn] %s: refused: %s\n", what[0] == 'S' ? "save" : "load", m);
}

static const char *no_save_why(void)
{
    return !g.sim.world || g.editing ? "IN THE EDITOR" : g.net.active ? "NETWORK GAME"
         : g.sim.game.pl[g.me].dead ? "YOU ARE DEAD" : NULL;
}

static const char *no_load_why(int at_start)
{
    return !g.sim.world || g.editing ? "IN THE EDITOR" : g.net.active ? "NETWORK GAME"
         : g.args.record ? "RECORDING A DEMO" : (g.args.play && !at_start) ? "PLAYING A DEMO"
         : (bot_driving() && !g.args.takeover) ? "THE BOT PLAYS" : NULL;
}

/* M11.3: ячейки меню 1..6 — <save-dir>/slotN.bnsave; 0 — быстрое сохранение. */
static void slot_path(int32_t slot, char *out, size_t cap)
{
    if (slot <= 0) quick_save_path(out, cap);
    else snprintf(out, cap, "%s/slot%d.bnsave", save_dir(), (int)slot);
}

/* Сохранить игру в path. 0 — записано. */
static int save_game(const char *path, const char *done_notice)
{
    const char *why = no_save_why();
    if (why) { say_refused("SAVE", why); return -1; }
    char label[BN_SAVE_LABEL_MAX + 1];
    const uint32_t secs = g.sim.tick / BN_SIM_HZ;
    snprintf(label, sizeof label, "%s %u:%02u", g.map_label, secs / 60u, secs % 60u);
    bn_wbuf b;
    bn_wbuf_init(&b);
    int ok = bn_save_write(&g.sim, content_hash(), label, &b) == BN_SAVE_OK;
    if (ok) {
        bn_mkdir(save_dir());
        FILE *f = bn_fopen(path, "wb");
        ok = f && fwrite(b.data, 1, b.size, f) == b.size;
        if (f && fclose(f) != 0) ok = 0;
    }
    if (!ok) {
        show_notice("SAVE FAILED");
        printf("[bn] save: FAILED to write %s\n", path);
        if (g.args.save_at) g.exit_code = 1;
    } else {
        show_notice(done_notice);
        printf("[bn] save: tick %u -> %s (%zu bytes, sim hash 0x%016llx)\n", g.sim.tick, path, b.size,
               (unsigned long long)bn_sim_hash(&g.sim));
#if defined(__EMSCRIPTEN__)
        bn_js_idb_sync("save");
#endif
    }
    bn_wbuf_free(&b);
    return ok ? 0 : -1;
}

static void quick_save(void)
{
    char path[600];
    quick_save_path(path, sizeof path);
    save_game(path, "GAME SAVED");
}

/* Загрузить сохранение. at_start — --load при запуске: тогда можно и с --play (демо идёт дальше с тика
 * сохранения). 0 — загружено. */
static int load_game(const char *path, int at_start)
{
    const char *why = no_load_why(at_start);
    if (why) { say_refused("LOAD", why); return -1; }
    size_t size = 0;
    uint8_t *data = read_file(path, &size);
    if (!data) {
        show_notice("NO SAVED GAME");
        printf("[bn] load: no saved game %s\n", path);
        return -1;
    }
    bn_save_info info;
    const int rc = bn_save_read(data, size, content_hash(), &g.sim, g.world, &info);
    free(data);
    if (rc) {
        if (rc == BN_SAVE_ERR_STATE) restart_level();    /* игра уже переписана и не сошлась — уровень заново */
        char m[48];
        snprintf(m, sizeof m, "LOAD FAILED: %s", save_err_short(rc));
        show_notice(m);
        printf("[bn] load: %s: %s\n", path, bn_save_error(rc));
        return -1;
    }
    if (bot_driving()) take_over("load");
    autoplay_stop("load");
    g.look_ang = g.sim.players[g.me].ang;
    g.look_horiz = g.sim.players[g.me].horiz;
    g.walk_done_tick = 0;
    interp_register();
    bn_ui_reset(&g.ui);
    if (g.args.play) g.play_pos = g.sim.tick;
    show_notice("GAME LOADED");
    printf("[bn] load: %s: \"%s\", tick %u, %u player(s), sim hash 0x%016llx\n", path, info.label, info.tick,
           info.nplayers, (unsigned long long)bn_sim_hash(&g.sim));
    return 0;
}

/* ---- M11.2: настройки (config/bn_settings.h) ----
 * settings.cfg рядом с игрой (--config ФАЙЛ; в браузере — /save/settings.cfg в IndexedDB). Нет файла —
 * пишутся умолчания, чтобы было что править. Без окна (тесты, сервер) файла нет, если не задан --config. */
static void settings_save(void)
{
    if (!g.cfg_path[0]) return;
    bn_wbuf b;
    bn_wbuf_init(&b);
#if defined(_WIN32)
    bn_settings_write(&g.cfg, &b, 1);                      /* CRLF: Блокнот Windows 7 */
#else
    bn_settings_write(&g.cfg, &b, 0);
#endif
    FILE *f = bn_fopen(g.cfg_path, "wb");
    int ok = f && !b.failed && fwrite(b.data, 1, b.size, f) == b.size;
    if (f && fclose(f) != 0) ok = 0;
    bn_wbuf_free(&b);
    if (!ok) { printf("[bn] settings: cannot write %s\n", g.cfg_path); return; }
    printf("[bn] settings: saved %s\n", g.cfg_path);
#if defined(__EMSCRIPTEN__)
    bn_js_idb_sync("settings");
#endif
}

static void settings_load(void)
{
    bn_settings_default(&g.cfg);
    /* DEVLOG #053: программа с окном на компьютере — по умолчанию true color 1278×720 (720p, видеокарта; нет её —
     * сама классика) и во весь экран. DEVLOG #068 (автор: «для веб версии… по умолчанию было разрешение то, что
     * больше»): и браузер — true color (во весь экран там — кнопкой страницы). Запуски без окна (проверки) —
     * классика 426×240, как было. */
    const int pc = !bn_plat_is_web() && !g.args.headless, web = bn_plat_is_web() && !g.args.headless;
    if (pc || web) g.cfg.renderer = BN_RENDER_TRUECOLOR;
    if (pc) g.cfg.fullscreen = 1;
    const char *path = g.args.config ? g.args.config : (g.args.headless || bn_plat_is_web() ? NULL : "settings.cfg");
    if (!path) {                                /* браузер без файла настроек (редактор, «Мастерская», второй движок */
        g.tc_by_default = web;                  /* на странице): тот же выбор по WebGL, только без записи */
        return;
    }
    snprintf(g.cfg_path, sizeof g.cfg_path, "%s", path);
    size_t size = 0;
    uint8_t *data = read_file(path, &size);
    if (!data) {
        printf("[bn] settings: %s not found, writing the defaults\n", path);
        settings_save();
        g.tc_by_default = web;                  /* DEVLOG #068: WebGL на процессоре — классика (сразу после запуска GL) */
        return;
    }
    char warn[2048];
    const int32_t nw = bn_settings_parse(&g.cfg, (const char *)data, size, warn, sizeof warn);
    free(data);
    printf("[bn] settings: %s, renderer %s, %d warning(s)\n", path, bn_settings_renderer_name(g.cfg.renderer), (int)nw);
    for (char *l = warn, *e; *l; l = e + 1) {
        e = strchr(l, '\n');
        if (!e) break;
        *e = 0;
        printf("[bn] settings: %s\n", l);
    }
    if (pc && g.cfg.version < 2) {              /* файл прежней версии: classic и окно там — прежние умолчания */
        if (g.cfg.renderer == BN_RENDER_CLASSIC) {
            g.cfg.renderer = BN_RENDER_TRUECOLOR;
            printf("[bn] settings: version 1 -> 2: the default view on a computer is true color 1278x720 now (F4 - classic)\n");
        }
        if (!g.cfg.fullscreen) {
            g.cfg.fullscreen = 1;
            printf("[bn] settings: version 1 -> 2: full screen by default on a computer now (F11 - a window)\n");
        }
        settings_save();                        /* version = 2: дальше выбор игрока (F4, F11, меню) не трогается */
    }
    if (web && g.cfg.version < BN_SETTINGS_VERSION) {   /* файл браузера прежней версии — новые умолчания, один раз */
        if (g.cfg.version < 3 && g.cfg.renderer == BN_RENDER_CLASSIC) {   /* DEVLOG #068: был classic, теперь true color */
            g.cfg.renderer = BN_RENDER_TRUECOLOR;
            g.tc_by_default = 1;
            printf("[bn] settings: version %d -> 3: the default view in a browser is true color 1278x720 now (F4 - classic)\n",
                   (int)g.cfg.version);
        }
        if (g.cfg.version < 4 && g.cfg.subtitles) {   /* DEVLOG #069: субтитры в браузере — по умолчанию выключены */
            g.cfg.subtitles = 0;
            printf("[bn] settings: version %d -> 4: subtitles for sounds are off by default in a browser (Settings - on)\n",
                   (int)g.cfg.version);
        }
        settings_save();                        /* version = BN_SETTINGS_VERSION: дальше выбор игрока не трогается */
    }
    int32_t key, a, b;
    if (bn_bind_conflict(&g.cfg.bind, &key, &a, &b))
        printf("[bn] settings: key %s does both %s and %s\n", bn_key_name(key), bn_ctl_name(a), bn_ctl_name(b));
    if (nw) {
        char m[48];
        snprintf(m, sizeof m, "SETTINGS: %d PROBLEM(S) - SEE LOG", (int)nw);
        show_notice(m);
    }
}

/* Действия → клавиши-биты BN_KEY_* (ими пользуются ввод игрока и свободная камера). */
static uint32_t keys_of(uint64_t ctl, uint64_t ctl_no_wheel)
{
    static const struct { uint8_t ctl; uint32_t key; } map[] = {
        { BN_CTL_FORWARD, BN_KEY_FORWARD }, { BN_CTL_BACK, BN_KEY_BACK }, { BN_CTL_STRAFE_LEFT, BN_KEY_LEFT },
        { BN_CTL_STRAFE_RIGHT, BN_KEY_RIGHT }, { BN_CTL_TURN_LEFT, BN_KEY_TURN_L }, { BN_CTL_TURN_RIGHT, BN_KEY_TURN_R },
        { BN_CTL_LOOK_UP, BN_KEY_LOOK_UP }, { BN_CTL_LOOK_DOWN, BN_KEY_LOOK_DOWN }, { BN_CTL_RUN, BN_KEY_RUN },
        { BN_CTL_LOOK_CENTER, BN_KEY_CENTER }, { BN_CTL_JUMP, BN_KEY_SPACE }, { BN_CTL_USE, BN_KEY_E },
        { BN_CTL_WEAPON_NEXT, BN_KEY_Q }, { BN_CTL_CROUCH, BN_KEY_C }, { BN_CTL_JETPACK, BN_KEY_J },
        { BN_CTL_FIRE, BN_KEY_FIRE }, { BN_CTL_WEAPON1, BN_KEY_1 }, { BN_CTL_WEAPON2, BN_KEY_2 }, { BN_CTL_WEAPON3, BN_KEY_3 },
        { BN_CTL_WEAPON_RELOAD, BN_KEY_RELOAD }, { BN_CTL_KICK, BN_KEY_KICK },
        { BN_CTL_WEAPON4, BN_KEY_4 }, { BN_CTL_WEAPON5, BN_KEY_5 }, { BN_CTL_WEAPON6, BN_KEY_6 },
        { BN_CTL_WEAPON7, BN_KEY_7 }, { BN_CTL_WEAPON8, BN_KEY_8 }, { BN_CTL_WEAPON9, BN_KEY_9 },
        { BN_CTL_AIM, BN_KEY_AIM }, { BN_CTL_MELEE, BN_KEY_MELEE },
    };
    uint32_t k = 0;
    for (size_t i = 0; i < sizeof map / sizeof map[0]; ++i)
        if (ctl & BN_CTL_BIT(map[i].ctl)) k |= map[i].key;
    /* свободная камера: вверх — прыжок или «использовать», вниз — присесть или «следующее оружие» (без колеса) */
    if (ctl & (BN_CTL_BIT(BN_CTL_JUMP) | BN_CTL_BIT(BN_CTL_USE))) k |= BN_KEY_UP;
    if (ctl_no_wheel & (BN_CTL_BIT(BN_CTL_CROUCH) | BN_CTL_BIT(BN_CTL_WEAPON_NEXT))) k |= BN_KEY_DOWN;
    return k;
}

/* ---- M11.3: меню по Esc (ui/bn_menu.h) ----
 * Esc (или потеря захвата мыши в браузере — Esc там у браузера) открывает меню. Одиночная игра стоит
 * (часы держатся, долга нет), сетевая идёт дальше: свой игрок стоит. Мышь в меню свободна: щелчок по
 * строке, колесо — по списку. Клавиши игры, пока меню открыто, не действуют. */
#if defined(__EMSCRIPTEN__)
/* DEVLOG #068: пункт «Fullscreen» главного меню в браузере — страница во весь экран или назад. Страница решает, что
 * растянуть (Module.onFullscreen: демо и shell — блок с картинкой); без неё — родитель холста. Нажатие Enter или
 * щелчок по пункту — жест пользователя: браузер ещё несколько секунд разрешает полный экран. */
EM_JS(void, bn_js_fullscreen, (void), {
    try {
        if (Module.onFullscreen) { Module.onFullscreen(); return; }
        var d = document;
        if (d.fullscreenElement || d.webkitFullscreenElement) { (d.exitFullscreen || d.webkitExitFullscreen).call(d); return; }
        var c = Module.canvas, el = (c && c.parentElement) || d.documentElement;
        var f = el.requestFullscreen || el.webkitRequestFullscreen;
        if (f) { var r = f.call(el); if (r && r.catch) r.catch(function () {}); }
    } catch (e) {}
})
EM_JS(int, bn_js_is_fullscreen, (void), {
    return (document.fullscreenElement || document.webkitFullscreenElement) ? 1 : 0;
})
/* DEVLOG #068: WebGL рисует процессор (SwiftShader, llvmpipe…) — true color там идёт по кадру в секунду. Имя устройства —
 * через WEBGL_debug_renderer_info (без него — то, что браузер называет сам). */
EM_JS(int, bn_js_software_webgl, (void), {
    try {
        var gl = (typeof GLctx !== 'undefined') ? GLctx : null;
        if (!gl) return 0;
        var ext = gl.getExtension('WEBGL_debug_renderer_info');
        var name = String(ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER));
        (Module.print || console.log)('[bn] WebGL device: ' + name);
        return /swiftshader|llvmpipe|softpipe|software|basic render|lavapipe/i.test(name) ? 1 : 0;
    } catch (e) { return 0; }
})
#endif

static int32_t web_fullscreen_now(void)
{
#if defined(__EMSCRIPTEN__)
    return bn_js_is_fullscreen();
#else
    return 0;
#endif
}

static void menu_env(void)
{
    static char ns[64], nl[64], nr[64];
    bn_menu_env *e = &g.menu.env;
    const char *w = no_save_why();
    if (w) snprintf(ns, sizeof ns, "CANNOT SAVE: %s", w);
    e->no_save = w ? ns : NULL;
    w = no_load_why(0);
    if (w) snprintf(nl, sizeof nl, "CANNOT LOAD: %s", w);
    e->no_load = w ? nl : NULL;
    w = g.net.active ? "NETWORK GAME" : g.args.play ? "PLAYING A DEMO" : bot_driving() ? "THE BOT PLAYS" : NULL;
    if (w) snprintf(nr, sizeof nr, "CANNOT RESTART: %s", w);
    e->no_restart = w ? nr : NULL;
    e->web = bn_plat_is_web();
    e->gpu = g.gpu != NULL;
    e->net = g.net.active != 0;
    e->title = g.args.title;                     /* DEVLOG #052: главное меню — корень Games, Settings */
    e->editor = g.editing;                       /* меню по F10 в редакторе */
    e->web_fullscreen = web_fullscreen_now();    /* DEVLOG #068 */
    const int32_t fw = g.frame.width, fh = g.frame.height, k = g.args.gpu_scale;
    snprintf(e->res_name[BN_RENDER_CLASSIC], sizeof e->res_name[0], "classic %dx%d", (int)fw, (int)fh);
    snprintf(e->res_name[BN_RENDER_GPU], sizeof e->res_name[0], "gpu palette %dx%d", (int)fw, (int)fh);
    snprintf(e->res_name[BN_RENDER_TRUECOLOR], sizeof e->res_name[0], "true color %dx%d", (int)(fw * k), (int)(fh * k));
}

static void menu_slots(void)
{
    for (int32_t k = 0; k <= BN_MENU_SLOTS; ++k) {
        bn_menu_slot *sl = &g.menu.env.slot[k];
        char path[600];
        slot_path(k, path, sizeof path);
        size_t size = 0;
        uint8_t *data = read_file(path, &size);
        sl->used = data != NULL;
        sl->label[0] = 0;
        if (data) {
            bn_save_info info;
            if (bn_save_peek(data, size, &info) == BN_SAVE_OK) snprintf(sl->label, sizeof sl->label, "%s", info.label);
            else snprintf(sl->label, sizeof sl->label, "unreadable");
        }
        free(data);
    }
}

static void menu_open(int auto_open)
{
    menu_env();                                  /* до открытия: корень меню (TITLE или MAIN) — по env.title */
    bn_menu_open(&g.menu);
    menu_env();
    bn_plat_set_menu(1);
    g.menu_auto_ns = auto_open ? bn_plat_time_ns() : 0;
    printf("[bn] menu: open%s%s\n", auto_open ? " (the mouse was released)" : "",
           g.args.title ? " (main menu)" : g.net.active ? ", the network game goes on" : ", paused");
}

static void menu_close(void)
{
    bn_menu_close(&g.menu);
    bn_plat_set_menu(0);
    g.ctl_prev = UINT64_MAX;                       /* удерживаемое не считается нажатием */
    if (bn_plat_is_web() && !g.editing) show_notice("CLICK TO PLAY");
    printf("[bn] menu: closed\n");
}

static void menu_apply_settings(void)
{
    if (g.gpu && g.cfg.renderer != g.use_gpu) {
        g.use_gpu = g.cfg.renderer;
        bn_gpu_set_truecolor(g.gpu, g.use_gpu == 2, 0);
        char res[32];
        view_res_label(res, sizeof res);
        printf("[bn] renderer: %s, %s\n", g.use_gpu == 2 ? "GPU (Millennium, true color)"
                                          : (g.use_gpu ? "GPU (Millennium, palette mode)" : "SW8"), res);
    }
    g.fps_overlay = g.cfg.fps_counter;
    if (!g.args.headless && g.cfg.fps_limit != g.args.fps_limit) {   /* M11.4, DEVLOG #051 */
        g.args.fps_limit = g.cfg.fps_limit;
        bn_plat_set_vsync(g.args.fps_limit);
        printf("[bn] fps limit: %s\n", g.args.fps_limit ? "60 (and vertical sync)" : "off");
        pace_reset("the limit is changed");
    }
    if (!bn_plat_is_web() && !g.args.headless && g.cfg.fullscreen != g.fullscreen) {
        g.fullscreen = g.cfg.fullscreen;
        bn_plat_set_fullscreen(g.fullscreen);
        pace_reset("fullscreen is changed");
    }
    if (g.present) {
        g.scanlines = g.cfg.scanlines ? 60 : 0;
        bn_present_set_scanlines(g.present, g.scanlines);
    }
    settings_save();
}

static void menu_command(bn_menu_cmd c)
{
    char path[600], done[48];
    switch (c.cmd) {
    case BN_MCMD_CLOSE:    menu_close(); break;
    case BN_MCMD_SLOTS:    menu_slots(); break;
    case BN_MCMD_SETTINGS: menu_apply_settings(); break;
    case BN_MCMD_SAVE:
        slot_path(c.arg, path, sizeof path);
        snprintf(done, sizeof done, "GAME SAVED IN SLOT %d", (int)c.arg);
        if (save_game(path, done) == 0) menu_close();
        else bn_menu_note(&g.menu, g.notice);
        break;
    case BN_MCMD_LOAD:
        slot_path(c.arg, path, sizeof path);
        if (load_game(path, 0) == 0) menu_close();
        else bn_menu_note(&g.menu, g.notice);
        break;
    case BN_MCMD_RESTART:
        restart_level();
        menu_close();
        show_notice("LEVEL RESTARTED");
        break;
    case BN_MCMD_QUIT:
        printf("[bn] menu: quit\n");
        g_quit = 1;
        g.running = 0;
        break;
    case BN_MCMD_MAIN_MENU:                      /* DEVLOG #052: в главное меню движка */
        start_session("title", BN_MODE_TITLE_ARGS);
        break;
    case BN_MCMD_START: {
        const bn_game_mode *m = bn_modes_get(c.arg);
        const char *args = m ? (bn_plat_is_web() ? m->web : m->native) : NULL;
        if (args) start_session(m->id, args);
        break;
    }
    case BN_MCMD_HOST: {
        char a[64];
        snprintf(a, sizeof a, "--host %d", (int)c.arg);
        start_session("host", a);
        break;
    }
    case BN_MCMD_JOIN: {
        char a[96];
        snprintf(a, sizeof a, "--join %s", g.menu.addr);
        start_session("join", a);
        break;
    }
    case BN_MCMD_FULLSCREEN:                     /* DEVLOG #068: браузер — во весь экран с главного экрана */
#if defined(__EMSCRIPTEN__)
        bn_js_fullscreen();
        printf("[bn] menu: fullscreen %s\n", web_fullscreen_now() ? "off" : "on");
#endif
        break;
    default:
        break;
    }
}

/* Ввод меню за кадр. 1 — меню открыто: игре клавиш и мыши не давать. */
/* Клавиша назначена какому-нибудь действию (Settings → Controls)? */
static int key_bound(int32_t key)
{
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c)
        for (int32_t k = 0; k < BN_BIND_KEYS; ++k)
            if (g.cfg.bind.key[c][k] == key) return 1;
    return 0;
}

static int menu_frame(const bn_plat_events *ev)
{
    if (g.args.headless) { g.prev_captured = ev->mouse_captured; return 0; }
    if (g.args.title && !bn_menu_is_open(&g.menu)) menu_open(0);   /* главное меню не закрывается */
    int esc = 0, f10 = 0, hint = 0;
    for (int32_t i = 0; i < ev->nkeys; ++i) { esc |= ev->keyq[i].key == BN_K_ESC; f10 |= ev->keyq[i].key == BN_K_F10; }
    if (g.editing && !bn_menu_is_open(&g.menu) && ev->nbuttons > 0) {   /* DEVLOG #068: щелчок по «MAIN MENU - F10» */
        int32_t ww = 0, wh = 0;
        bn_plat_drawable_size(&ww, &wh);
        for (int32_t i = 0; i < ev->nbuttons; ++i)
            if (ev->btnq[i].button == 1 && ev->btnq[i].down && bn_edapp_hint_hit(ev->btnq[i].x, ev->btnq[i].y, ww, wh)) hint = 1;
        f10 |= hint;
    }
    const int lost = g.prev_captured && !ev->mouse_captured && !g.editing;
    g.prev_captured = ev->mouse_captured;
    if (!bn_menu_is_open(&g.menu)) {
        /* игра — Esc (или мышь отпущена); редактор и «Мастерская» — F10 (Esc там — отмена действия, DEVLOG #052) */
        /* DEVLOG #069: в игре и F10 (если не назначена действию) — во весь экран Firefox и Safari Esc отдают себе */
        if (!g.editing && f10 && key_bound(BN_K_F10)) f10 = 0;
        if (g.editing ? !f10 : (!esc && !f10 && !lost)) return 0;
        menu_open(!esc && !f10 && !g.editing);
        if (hint) {                                  /* курсор — сразу на «Main menu»: Enter или щелчок — туда */
            bn_menu_select_main_menu(&g.menu);
            printf("[bn] menu: opened by a click on MAIN MENU - F10\n");
        }
        memcpy(g.menu_held_prev, ev->held, sizeof g.menu_held_prev);
        g.menu_ptr_x = ev->ptr_x;
        g.menu_ptr_y = ev->ptr_y;
        return 1;
    }
    bn_menu_layout(&g.menu, g.frame.width, g.frame.height, ui_scale());
    /* Нажатия — по порядку очереди, и когда назначается клавиша (DEVLOG #052): на медленном кадре в одном кадре
     * приходят и Enter («назначить»), и клавиша, и Esc — каждое делает своё. Клавиша назначается по месту на
     * клавиатуре (phys, как held). */
    const int capture0 = bn_menu_capturing(&g.menu);
    const uint64_t now = bn_plat_time_ns();
    for (int32_t i = 0; i < ev->nkeys && bn_menu_is_open(&g.menu); ++i) {
        /* браузер: Esc снял захват и открыл меню, само нажатие может прийти кадром позже */
        if (ev->keyq[i].key == BN_K_ESC && g.menu_auto_ns && now - g.menu_auto_ns < 500000000u) continue;
        if (bn_menu_capturing(&g.menu) && ev->keyq[i].key != BN_K_ESC && ev->keyq[i].phys) {
            menu_command(bn_menu_bind_key(&g.menu, ev->keyq[i].phys));
            continue;
        }
        menu_command(bn_menu_key(&g.menu, ev->keyq[i].key));
    }
    if (capture0 && bn_menu_capturing(&g.menu)) {
        /* назначение шло с начала кадра, а очередь его не закончила: кнопка мыши, колесо или клавиша без символа
         * в раскладке (буквы на русской) — первая нажатая в этом кадре по месту (held) */
        for (int32_t k = 1; k < BN_K_COUNT; ++k)
            if (bn_keyset_has(ev->held, k) && !bn_keyset_has(g.menu_held_prev, k)) {
                menu_command(bn_menu_bind_key(&g.menu, k));
                break;
            }
    } else if (!capture0 && !bn_menu_capturing(&g.menu)) {
        if (bn_menu_is_open(&g.menu) && ev->wheel)
            menu_command(bn_menu_key(&g.menu, ev->wheel > 0 ? BN_K_UP : BN_K_DOWN));
        int32_t w = 0, h = 0, r[4];
        bn_plat_drawable_size(&w, &h);
        bn_present_fit(g.frame.width, g.frame.height, w, h, r);
        if (r[2] > 0 && r[3] > 0 && bn_menu_is_open(&g.menu)) {
            if (g.menu_ptr_x == INT32_MIN) {      /* первый кадр главного меню: запомнить, где указатель */
                g.menu_ptr_x = ev->ptr_x;
                g.menu_ptr_y = ev->ptr_y;
            }
            if ((ev->ptr_x != g.menu_ptr_x || ev->ptr_y != g.menu_ptr_y) && ev->ptr_x >= 0) {
                bn_menu_hover(&g.menu, (int32_t)(((int64_t)ev->ptr_x - r[0]) * g.frame.width / r[2]),
                              (int32_t)(((int64_t)ev->ptr_y - r[1]) * g.frame.height / r[3]));
                g.menu_ptr_x = ev->ptr_x;
                g.menu_ptr_y = ev->ptr_y;
            }
            for (int32_t i = 0; i < ev->nbuttons && bn_menu_is_open(&g.menu); ++i)
                if (ev->btnq[i].button == 1 && ev->btnq[i].down)
                    menu_command(bn_menu_click(&g.menu, (int32_t)(((int64_t)ev->btnq[i].x - r[0]) * g.frame.width / r[2]),
                                               (int32_t)(((int64_t)ev->btnq[i].y - r[1]) * g.frame.height / r[3])));
        }
    }
    memcpy(g.menu_held_prev, ev->held, sizeof g.menu_held_prev);
    if (bn_menu_is_open(&g.menu)) menu_env();     /* «мёртв», «бот ведёт» меняются и при открытом меню */
    return bn_menu_is_open(&g.menu);
}

static void draw_menu(void)
{
    const bn_palette *p = view_palette();
    bn_menu_colors c;
    c.bg = bn_pal_nearest(p, 14, 16, 22, BN_PAL_TRANSPARENT);
    c.edge = bn_pal_nearest(p, 72, 82, 98, BN_PAL_TRANSPARENT);
    c.text = bn_pal_nearest(p, 220, 220, 220, BN_PAL_TRANSPARENT);
    c.dim = bn_pal_nearest(p, 110, 116, 128, BN_PAL_TRANSPARENT);
    c.sel_bg = bn_pal_nearest(p, 60, 90, 150, BN_PAL_TRANSPARENT);
    c.sel_text = bn_pal_nearest(p, 255, 255, 255, BN_PAL_TRANSPARENT);
    c.title = bn_pal_nearest(p, 240, 200, 60, BN_PAL_TRANSPARENT);
    c.value = bn_pal_nearest(p, 150, 200, 240, BN_PAL_TRANSPARENT);
    c.note = bn_pal_nearest(p, 240, 170, 60, BN_PAL_TRANSPARENT);
    c.shadow = bn_pal_nearest(p, 0, 0, 0, BN_PAL_TRANSPARENT);
    c.pulse = bn_app_pulse_color(p);     /* DEVLOG #066–#067: PLAY THE LEVEL STRIDER, Games, Main menu */
    g.menu.env.web_fullscreen = web_fullscreen_now();   /* DEVLOG #068: «Fullscreen on/off» — как сейчас у страницы */
    bn_menu_layout(&g.menu, g.frame.width, g.frame.height, ui_scale());
    bn_menu_draw(&g.menu, &g.frame, &c);
}

int32_t bn_app_menu_open(void) { return bn_menu_is_open(&g.menu); }

/* DEVLOG #066: плавно белый ↔ красный (треугольник 1,6 с; плавность — по ближайшим цветам палитры на каждом шаге) */
uint8_t bn_app_pulse_color(const bn_palette *p)
{
    const uint32_t ms = (uint32_t)(bn_plat_time_ns() / 1000000u) % 1600u;
    const int32_t k = (int32_t)(ms < 800u ? ms : 1600u - ms);           /* 0 — белый, 800 — красный */
    return bn_pal_nearest(p, 255, (uint8_t)(255 - k * 215 / 800), (uint8_t)(255 - k * 215 / 800), BN_PAL_TRANSPARENT);
}

#if defined(__EMSCRIPTEN__)
EM_JS(void, bn_js_main_menu, (void), {
    if (Module.onMainMenu) setTimeout(function () { Module.onMainMenu(); }, 0);
})

/* DEVLOG #052: режим из меню движка — странице: она запускает новый экземпляр с его аргументами и файлами.
 * Страница без onStartMode — в своё меню (onMainMenu), как раньше. */
EM_JS(void, bn_js_start_mode, (const char *id_c, const char *args_c), {
    var id = UTF8ToString(id_c), args = UTF8ToString(args_c);
    setTimeout(function () {
        if (Module.onStartMode) Module.onStartMode(id, args);
        else if (Module.onMainMenu) Module.onMainMenu();
    }, 0);
})

/* DEVLOG #048: страница возвращается в своё главное меню (выбор режима и мода) без перезагрузки. Движок
 * освобождает видеокарту, звук и обработчики событий (SDL_Quit снимает их со страницы), чтобы новый
 * экземпляр в той же вкладке начал с чистого листа; этот больше не работает. */
static void web_leave(void)
{
    static int left;
    if (left) return;
    left = 1;
    emscripten_exit_pointerlock();
    bn_gpu_destroy(g.gpu);
    g.gpu = NULL;
    bn_present_destroy(g.present);
    g.present = NULL;
    bn_plat_shutdown();
    printf("[bn] main menu: engine stopped\n");
    if (g.to_host == 2) bn_js_start_mode(g_next_id, g_next_args);
    else bn_js_main_menu();
}
#endif

/* Кнопка страницы «☰»: в главное меню движка (DEVLOG #052; страница без onStartMode — в своё). */
void bn_app_main_menu(void)
{
#if defined(__EMSCRIPTEN__)
    printf("[bn] main menu (page)\n");
    if (g.running) {                             /* остановится в конце кадра (bn_frame → web_leave) */
        start_session("title", BN_MODE_TITLE_ARGS);
    } else {
        snprintf(g_next_id, sizeof g_next_id, "title");
        snprintf(g_next_args, sizeof g_next_args, "%s", BN_MODE_TITLE_ARGS);
        g.to_host = 2;
        web_leave();                             /* уже стоит — освободить сейчас */
    }
#endif
}

/* M7: F9 в редакторе — играть на редактируемой карте (после проверки); F9 в игре — назад. */
static void edit_play(void)
{
    char msg[160];
    const int32_t bad = bn_edit_check(g.edworld, msg, sizeof msg);
    if (bad || g.edworld->numsectors == 0 || g.edworld->start.sector < 0) {
        char m[200];
        snprintf(m, sizeof m, "! cannot play: %s", bad ? msg : "no sectors or no player start");
        bn_edapp_message(m);
        return;
    }
    if (bn_world_copy(g.map, g.edworld)) { bn_edapp_message("! out of memory"); return; }
    restart_level();
    g.editing = 0;
    g.from_editor = 1;
    g.view = VIEW_3D;
    g.noclip = 0;
    bn_plat_set_editor(0);
    bn_edapp_note_played();                              /* M14: шаг «сыграйте» засчитан */
    printf("[bn] editor: playing the edited map (F9 - back to the editor)\n");
}

static void edit_resume(void)
{
    g.editing = 1;
    bn_plat_set_editor(1);
    bn_edapp_message("editor (F9 - play again)");
    printf("[bn] editor: back to editing\n");
}

/* Темп кадров (DEVLOG #051, #070; docs/perf/PERFORMANCE.md §3).
 *
 * «Limit FPS to 60» — не больше ≈ 60 кадров в секунду (вентиляторы тише), но ровным темпом: кадр раз в N обновлений
 * экрана, N — наибольшее, при котором кадров ещё не меньше 57 в секунду (bn_pacer_divisor): 60 Гц — каждый кадр
 * экрана, 75–100 Гц — тоже, 120/144/165 Гц — каждый второй (60/72/82 кадра), 240 Гц — каждый четвёртый. Прежний
 * таймер «ровно 1/60 с» (DEVLOG #051) на экране не ровно 60 Гц давал биения: при 60,05 Гц — пропущенный кадр раз в
 * несколько секунд, при 75/144 Гц — интервалы 13 и 27, 14 и 21 мс вперемешку.
 * Время кадра для часов и интерполяции — на сетке периода экрана (bn_pacer: DLL второго порядка), а не «сейчас»
 * с шумом планировщика и огрублением таймера браузера: движение без дрожания.
 *  - браузер: темп задаёт requestAnimationFrame, метка — время его кадра (document.timeline); кадр не на своём
 *    обновлении экрана пропускается целиком;
 *  - native: сначала проверка — держит ли VSync темп (PACE_PROBE: кадры идут через период экрана). Да — кадры
 *    по экрану (PACE_VSYNC: при N ≥ 2 сон до середины периода перед нужным обновлением, SwapWindow дождётся его);
 *    нет (драйвер не включил VSync, окно свёрнуто) — свой таймер 1/60 с, как в DEVLOG #051 (PACE_TIMER: сон до
 *    срока, SDL_DelayPrecise). Проверка — заново при смене экрана, полного экрана и настройки.
 * Без окна (тесты, сервер) — не ограничивает, время — bn_plat_time_ns. */
#define PACE_CAP_HZ       60
#define PACE_PROBE_FRAMES 60      /* проверка VSync: из последних 30 кадров на сетке — не меньше 24 */
#define PACE_WINDOW       120     /* контроль VSync: меньше 3/4 кадров окна на сетке — свой таймер */
#define FRAME_LIMIT_NS (NS_PER_SEC / 60)

static void pace_reset(const char *why)
{
    uint32_t den = 0;
    const uint32_t num = bn_plat_is_web() ? 0 : bn_plat_refresh_rate(&den);
    bn_pacer_init(&g.pacer, bn_pacer_period_from_rate(num, den));
    /* браузер: темп — requestAnimationFrame; native без VSync или без частоты экрана — свой таймер */
    g.pace_mode = bn_plat_is_web() ? PACE_VSYNC : (g.pacer.fixed ? PACE_PROBE : PACE_TIMER);
    g.pace_left = PACE_PROBE_FRAMES;
    g.pace_grid0 = 0;
    g.pace_frames = 0;
    g.pace_div = 0;
    g.next_frame_ns = 0;
    if (g.args.headless || !why || bn_plat_is_web()) return;
    if (g.pacer.fixed)
        printf("[bn] frame pacing: %s, the display mode says %u.%03u Hz - checking vertical sync\n", why,
               (unsigned)(bn_pacer_refresh_mhz(&g.pacer) / 1000u), (unsigned)(bn_pacer_refresh_mhz(&g.pacer) % 1000u));
    else printf("[bn] frame pacing: %s, no vertical sync or no display rate - own timer, 60 fps\n", why);
}

/* Журнал: частота экрана и делитель — когда делитель стал известен или сменился. */
static void pace_say(int32_t n)
{
    if (n <= 0 || n == g.pace_div) return;
    g.pace_div = n;
    const uint32_t mhz = bn_pacer_refresh_mhz(&g.pacer), fps10 = (mhz + 50u * (uint32_t)n) / (100u * (uint32_t)n);
    printf("[bn] frame pacing: display %u.%02u Hz, a frame every %d refresh(es) - %u.%u fps, even\n", (unsigned)(mhz / 1000u),
           (unsigned)(mhz % 1000u / 10u), (int)n, (unsigned)(fps10 / 10u), (unsigned)(fps10 % 10u));
}

/* Свой таймер (DEVLOG #051): срок следующего кадра — ровно через 1/60 с (без накопления ошибки); отстали больше
 * чем на кадр — отсчёт заново. Native спит до срока. */
static void timer_gate(void)
{
    const uint64_t now = bn_plat_time_ns();
    if (!g.next_frame_ns || now > g.next_frame_ns + FRAME_LIMIT_NS) g.next_frame_ns = now;
    if (now < g.next_frame_ns) bn_plat_sleep_ns(g.next_frame_ns - now);
    g.next_frame_ns += FRAME_LIMIT_NS;
}

/* Время кадра (g.frame_ns) и решение, рисовать ли его: 0 — пропустить (браузер: не его обновление экрана). */
static int frame_gate(void)
{
    if (g.args.headless) { g.frame_ns = bn_plat_time_ns(); return 1; }
    g.frame_ns = bn_pacer_frame(&g.pacer, bn_plat_frame_time_ns());
    if (!g.args.fps_limit) return 1;
    if (bn_plat_is_web()) {
        const int32_t n = bn_pacer_divisor(&g.pacer, PACE_CAP_HZ);
        pace_say(n);
        return bn_pacer_due(&g.pacer, n > 0 ? n : 1);
    }
    if (g.pace_mode == PACE_PROBE) {                     /* держит ли VSync темп: кадры — на сетке периода экрана */
        if (g.pace_left == PACE_PROBE_FRAMES / 2) g.pace_grid0 = g.pacer.on_grid;
        if (--g.pace_left > 0) return 1;
        const uint32_t on = g.pacer.on_grid - g.pace_grid0;
        if (g.pacer.period_q16 && on * 5u >= (uint32_t)(PACE_PROBE_FRAMES / 2) * 4u) {
            g.pace_mode = PACE_VSYNC;
            g.pace_grid0 = g.pacer.on_grid;
            g.pace_frames = 0;
            pace_say(bn_pacer_divisor(&g.pacer, PACE_CAP_HZ));
        } else {
            g.pace_mode = PACE_TIMER;
            printf("[bn] frame pacing: vertical sync does not pace the frames - own timer, 60 fps\n");
        }
        return 1;
    }
    if (g.pace_mode == PACE_VSYNC) {
        if (++g.pace_frames >= PACE_WINDOW) {            /* VSync перестал держать темп (окно свёрнуто, другой экран) */
            const uint32_t on = g.pacer.on_grid - g.pace_grid0;
            if (on * 4 < g.pace_frames * 3) {
                g.pace_mode = PACE_TIMER;
                printf("[bn] frame pacing: vertical sync stopped pacing the frames - own timer, 60 fps\n");
                timer_gate();
                return 1;
            }
            g.pace_grid0 = g.pacer.on_grid;
            g.pace_frames = 0;
        }
        const int32_t n = bn_pacer_divisor(&g.pacer, PACE_CAP_HZ);
        pace_say(n);
        if (n >= 2) {                                    /* сон до середины периода перед нужным обновлением экрана */
            const uint64_t wake = bn_pacer_wake_at(&g.pacer, n), now = bn_plat_time_ns();
            if (wake > now && wake - now < NS_PER_SEC) bn_plat_sleep_ns(wake - now);
        }
        bn_pacer_due(&g.pacer, 1);                       /* кадр показан: от него — следующий срок */
        return 1;
    }
    timer_gate();
    return 1;
}

static void bn_frame(void)
{
    if (!frame_gate()) return;
    bn_plat_events ev;
    bn_plat_poll(&ev);
    if (ev.quit) { g.running = 0; g_quit = 1; }
    if (ev.display_changed && !g.args.headless) pace_reset("the display is changed");   /* DEVLOG #070 */
    /* M11.3: меню по Esc — пока открыто, клавиши и мышь у него */
    const int in_menu = menu_frame(&ev);
    /* M11.4: доступность и угол обзора — из настроек (редактор — со своим обзором 90°, его указатель по нему) */
    g.ui.subtitles = g.cfg.subtitles;
    g.ui.flashes = g.cfg.screen_flashes;
    const int32_t fov = g.editing ? 0 : zoomed_fov(g.args.fov ? g.args.fov : g.cfg.fov, aim_zoom_pct());   /* #060 */
    if (g.renderer) bn_sw8_renderer_set_fov(g.renderer, fov);
    if (g.gpu) bn_gpu_set_fov(g.gpu, fov);
    /* M11.2: в игре клавиши — по привязкам (settings.cfg); в редакторе — его постоянные клавиши */
    uint64_t ctl = 0, ctl_nw = 0;
    if (!g.editing && !in_menu) {
        ctl = bn_bind_eval(&g.cfg.bind, ev.held);
        uint32_t nw[BN_KEYSET_WORDS];
        memcpy(nw, ev.held, sizeof nw);
        nw[BN_K_WHEEL_UP >> 5] &= ~(1u << (BN_K_WHEEL_UP & 31));
        nw[BN_K_WHEEL_DOWN >> 5] &= ~(1u << (BN_K_WHEEL_DOWN & 31));
        ctl_nw = bn_bind_eval(&g.cfg.bind, nw);
    }
    const uint64_t ctl_pressed = ctl & ~g.ctl_prev;
    g.ctl_prev = ctl;
    if (!g.editing) {
        ev.toggle_view = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_VIEW));
        ev.toggle_tilt = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_TILT));
        ev.toggle_noclip = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_FREE_CAMERA));
        ev.toggle_fps = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_FPS));
        ev.toggle_scanlines = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_SCANLINES));
        ev.reload = !!(ctl_pressed & BN_CTL_BIT(BN_CTL_RELOAD));
        ev.keys = keys_of(ctl, ctl_nw);
    }
    if (in_menu) { ev.keys = 0; ev.wheel = 0; ev.mouse_dx = ev.mouse_dy = 0; }
    if (ev.toggle_fullscreen) {
        g.fullscreen = !g.fullscreen;
        bn_plat_set_fullscreen(g.fullscreen);
        /* в полноэкранном режиме счётчик кадров — сам; на выходе — как было до него */
        if (g.fullscreen) { g.fps_before_fs = g.fps_overlay; g.fps_overlay = 1; }
        else g.fps_overlay = g.fps_before_fs;
        if (!bn_plat_is_web()) { g.cfg.fullscreen = g.fullscreen; settings_save(); }   /* браузер: только по жесту */
        pace_reset("fullscreen is changed");             /* DEVLOG #070: другой режим экрана — проверить темп заново */
    }
    if (ev.toggle_fps) {
        g.fps_overlay = !g.fps_overlay;
        printf("[bn] fps counter: %s\n", g.fps_overlay ? "on" : "off");
        g.cfg.fps_counter = g.fps_overlay;
        settings_save();
    }
    if (g.editing && !in_menu) {
        int32_t w = 0, h = 0;
        bn_plat_drawable_size(&w, &h);
        bn_edapp_events(&ev, w, h);
        const uint32_t r = bn_edapp_requests();
        if (r & BN_UI_REQ_QUIT) g.running = 0;
        if (r & BN_UI_REQ_PLAY) edit_play();
    } else if (g.from_editor) {
        for (int32_t i = 0; i < ev.nkeys; ++i)
            if (ev.keyq[i].key == BN_K_F9) { edit_resume(); break; }
    }
    if (ev.toggle_view) g.view = (g.view + 1) % VIEW_COUNT;
    /* F4 — разрешение 3D-вида: меньшее (кадр SW8, 426×240) ↔ большее (true color на GPU, кадр
     * ×--gpu-scale, 1278×720); Shift+F4 — по кругу SW8 → GPU палитрой (для сверки) → true color */
    if (!g.editing && (ctl_pressed & BN_CTL_BIT(BN_CTL_RESOLUTION))) {
        if (!g.gpu) {
            show_notice("NO GPU - ONLY SW8");
            printf("[bn] renderer: GPU unavailable, SW8 only\n");
        } else {
            if (bn_keyset_has(ev.held, BN_K_SHIFT)) g.use_gpu = (g.use_gpu + 1) % 3;
            else g.use_gpu = g.use_gpu == 2 ? 0 : 2;
            bn_gpu_set_truecolor(g.gpu, g.use_gpu == 2, 0);
            char res[32], msg[48];
            view_res_label(res, sizeof res);
            const int32_t k = g.use_gpu == 2 ? g.args.gpu_scale : 1;
            snprintf(msg, sizeof msg, "%s %dx%d", g.use_gpu == 2 ? "HIGH RES - TRUE COLOR"
                     : (g.use_gpu ? "GPU PALETTE" : "LOW RES - CLASSIC"),
                     (int)(g.frame.width * k), (int)(g.frame.height * k));
            show_notice(msg);
            printf("[bn] renderer: %s, %s\n", g.use_gpu == 2 ? "GPU (Millennium, true color)"
                                              : (g.use_gpu ? "GPU (Millennium, palette mode)" : "SW8"), res);
            g.cfg.renderer = g.use_gpu;                   /* M11.2: следующий запуск — в нём же */
            settings_save();
        }
    }
    /* M11.1: F6 — быстрое сохранение, F7 — загрузка (M11.2: клавиши — по привязкам) */
    if (!g.editing && (ctl_pressed & BN_CTL_BIT(BN_CTL_QUICK_SAVE))) quick_save();
    if (!g.editing && (ctl_pressed & BN_CTL_BIT(BN_CTL_QUICK_LOAD))) {
        char path[600];
        quick_save_path(path, sizeof path);
        load_game(path, 0);
    }
    /* M10.3: хост в лобби — Enter начинает игру, не дожидаясь всех (недостающие стоят) */
    if (g.net.active == BN_NETAPP_UDP && bn_netapp_session(&g.net)->role == BN_NET_HOST &&
        bn_netapp_session(&g.net)->state == BN_NET_LOBBY)
        for (int32_t i = 0; i < ev.nkeys; ++i)
            if (ev.keyq[i].key == BN_K_ENTER && bn_net_host_start(bn_netapp_session(&g.net)) == 0)
                printf("[bn] net: the host started the game without waiting for everyone\n");
    if (ev.toggle_tilt) g.tilt_on = !g.tilt_on;
    if (ev.reload) reload_content();
    if (ev.toggle_noclip && g.sim.world) {
        g.noclip = !g.noclip;
        if (g.noclip) {                            /* свободная камера — из глаз игрока */
            player_camera(&g.cam);
            g.cam_prev = g.cam;
        }
    }
    const uint32_t pressed_keys = ev.keys & ~g.prev_keys;
    g.prev_keys = ev.keys;
    g.keys = ev.keys;
    /* --orbit: клавиша, колесо или мышь (захваченная) — поворот камеры прекращается, управление человеку */
    if (g.args.orbit && !g.orbit_stopped && g.noclip &&
        (pressed_keys || ev.wheel || (ev.mouse_captured && (ev.mouse_dx || ev.mouse_dy)))) {
        g.orbit_stopped = 1;
        if (!g.args.title && g.sim.world && !g.args.walkthrough) {
            /* DEVLOG #064: галерея — дальше играет человек героем: оружие, стрельба, своё отражение в зеркале;
             * N — снова свободная камера */
            g.noclip = 0;
            g.look_ang = g.sim.players[g.me].ang;
            g.look_horiz = 0;
            printf("[bn] orbit: stopped, you play the hero (N - free camera)\n");
        } else {
            printf("[bn] orbit: stopped, free camera is yours\n");
        }
    }
    /* --takeover: игровая клавиша, колесо или мышь (захваченная) — управление игроку */
    if (bot_driving() && g.sim.world && !g.editing) {
        if (pressed_keys) take_over("key");
        else if (ev.wheel) take_over("mouse wheel");
        else if (ev.mouse_captured && (ev.mouse_dx || ev.mouse_dy)) take_over("mouse");
    }
    if (g.args.autoplay > 0 && g.sim.world && !g.editing && !g.net.active && !g.args.walkthrough && !g.args.play) {
        const uint64_t tnow = bn_plat_time_ns();
        const int kbd = keyboard_active(&ev);
        const int mbtn = !in_menu && mouse_button_active(&ev), mmove = !in_menu && mouse_moved(&ev);
        if (!g.kbd_ns) g.kbd_ns = tnow;
        if (g.auto_bot) {
            if (kbd || mbtn || mmove) autoplay_stop(kbd ? "a key" : mbtn ? "a mouse button" : "the mouse");
        } else if (kbd || mbtn || mmove || in_menu || g.noclip || g.sim.game.level_done) {
            g.kbd_ns = tnow;              /* клавиатура, мышь (DEVLOG #067), меню, свободная камера, уровень пройден */
        } else if (tnow - g.kbd_ns >= (uint64_t)g.args.autoplay * NS_PER_SEC) {
            autoplay_start();
        }
    }
    if (!bot_driving()) cam_mouse(ev.mouse_dx, ev.mouse_dy);
    if (ev.toggle_scanlines && g.present) {
        g.scanlines = g.scanlines ? 0 : 60;
        bn_present_set_scanlines(g.present, g.scanlines);
        g.cfg.scanlines = g.scanlines != 0;
        settings_save();
    }
    g.keys_latch |= g.keys;

    uint64_t now = g.frame_ns;                       /* DEVLOG #070: время кадра на сетке экрана (frame_gate) */
    if (!g.clock.started) { g.run_start_ns = now; g.win_start_ns = now; g.win_start_alpha = 0; }
    int32_t due;
    if (in_menu && !g.net.active && g.clock.started && !g.args.title) {   /* M11.3: пауза (главное меню — без паузы) */
        g.paused_ns += now - g.last_clock_ns;
        bn_clock_hold(&g.clock, now);
        due = 0;
    } else {
        due = bn_clock_steps_due(&g.clock, now);
    }
    g.last_clock_ns = now;
    if (g.net.active) { net_ticks(now, due); due = 0; }    /* M10: тики — по кадрам хоста */
    for (int32_t i = 0; i < due; ++i) {
        if (g.editing) {                       /* редактор: симуляция стоит, тик двигает камеру 3D */
            bn_edapp_tick(g.keys);
            bn_clock_consume(&g.clock);
            g.win_ticks++;
            g.run_ticks++;
            continue;
        }
        /* --takeover (режим показа): маршрут без выхода бот проходит по кругу; уровень пройден,
         * смерть или сбой маршрута — управление игроку */
        if (g.args.takeover && bot_driving() && g.sim.world && !g.args.play) {
            if (g.sim.game.level_done || g.sim.game.pl[0].dead || g.walker.failed) take_over("bot finished");
            else if (bn_walker_route_done(&g.walker)) {
                bn_walker_init(&g.walker, g.walker.steps, g.walker.nsteps);
                g.laps++;
                printf("[bn] tour: lap %d done, the bot goes round again\n", (int)g.laps);
            }
        }
        if (g.auto_bot && g.sim.world) {                  /* DEVLOG #066: уровень пройден или маршрут не идёт — игроку */
            if (g.sim.game.level_done) autoplay_stop("the bot finished the level");
            else if (g.walker.failed || bn_walker_route_done(&g.walker)) autoplay_stop("the bot lost the route");
        }
        /* Ввод тика: в демо — из файла, иначе свой (бот маршрута, клавиатура или свободная камера) */
        memset(g.inputs, 0, sizeof g.inputs);
        if (g.args.play) {
            if (g.play_pos < g.demo.ticks)
                memcpy(g.inputs, g.demo.inputs + (size_t)g.play_pos * g.demo.nplayers, g.demo.nplayers * sizeof(bn_input));
            else
                g.inputs[0].ang = (uint16_t)(g.sim.players[0].ang >> 16);   /* демо кончилось: стоим */
            g.play_pos++;
        } else {
            sample_local_input(&g.inputs[0]);
        }
        if (g.args.record) bn_demo_append(&g.demo, g.inputs);
        const int32_t sec0 = g.view_pl.sector;
        bn_interp_before_tick(&g.interp);
        bn_sim_tick(&g.sim, g.inputs);
        update_view_player();
        bn_interp_after_tick(&g.interp);
        after_local_tick(sec0);
        bn_clock_consume(&g.clock);
        g.win_ticks++;
        g.run_ticks++;
        if (g.args.play && !g.demo_end_said && g.play_pos == g.demo.ticks) {   /* для сверки с записью */
            g.demo_end_said = 1;
            printf("[bn] demo end: tick %u, sim hash 0x%016llx\n", g.sim.tick, (unsigned long long)bn_sim_hash(&g.sim));
        }
        if (g.args.save_at && !g.save_at_done && g.sim.tick >= g.args.save_at) {
            g.save_at_done = 1;
            quick_save();
        }
    }
    g.last_sim_q16 = ((int64_t)g.sim.tick << 16) + bn_clock_alpha_q16(&g.clock);

    /* M5: перезапуск уровня — игрок погиб и нажал E, или уровень пройден и нажата E */
    if (g.sim.world && !g.args.play && !g.editing && !g.net.active &&
        (g.sim.game.restart || (g.sim.game.level_done && g.sim.tick > g.sim.game.level_done + 60 && (pressed_keys & BN_KEY_E))))
        restart_level();
    content_poll_music();                            /* ADR-0019: музыка, докачанная после запуска */
    if (g.sim.world && !g.editing)                   /* меню — своя музыка, карта — своя */
        bn_mixer_set_track(&g.ui.mixer, bn_menu_is_open(&g.menu) ? MUSIC_MENU : g.map_music);
    if (g.sim.world && !g.args.headless && !g.editing) {
        bn_camera lc;
        if (g.noclip) lc = g.cam; else player_camera(&lc);
        bn_ui_audio_frame(&g.ui, &g.sim, &lc, camera_underwater());
    }

    if (!g.args.headless && g.present) {
        int32_t w, h;
        bn_fps_meter_frame(&g.fpsm, now);
        render_frame();
        if (g.args.dump_frame && g.args.dump_every && g.sim.world && !g.gpu_overlay && g.sim.tick >= g.dump_next) {
            char path[600];
            snprintf(path, sizeof path, "%s_%06u.ppm", g.args.dump_frame, (unsigned)g.sim.tick);
            dump_sw8_frame(path);
            g.dump_next = g.sim.tick + g.args.dump_every;
        }
        if (g.fps_overlay) draw_fps_overlay();
        if (bn_menu_is_open(&g.menu)) draw_menu();
        sync_palette();
        bn_plat_drawable_size(&w, &h);
        present_current(w, h);
        if (g.args.screenshot && g.args.seconds && now - g.run_start_ns >= (uint64_t)g.args.seconds * NS_PER_SEC)
            screenshot_gl(g.args.screenshot);
        bn_plat_swap();
    }
    g.frames++;
    g.win_frames++;

    /* секундное окно статистики */
    if (now - g.win_start_ns >= NS_PER_SEC) {
        uint64_t el = now - g.win_start_ns;
        /* Темп симуляции = прирост времени симуляции (целые тики + изменение доли alpha)
         * за реальное время окна. Без учёта alpha граница окна, попавшая между двумя
         * тиками, давала бы 59/61 при точных 60. */
        int32_t  alpha = bn_clock_alpha_q16(&g.clock);
        int64_t  sim_q16 = ((int64_t)g.win_ticks << 16) + alpha - g.win_start_alpha;
        g.tps = sim_q16 <= 0 ? 0 : (uint32_t)(((uint64_t)sim_q16 * NS_PER_SEC + (el << 15)) / (el << 16));
        g.win_start_alpha = alpha;
        g.fps = rate_rounded(g.win_frames, el);
        if (g.windows == 0 || g.tps < g.tps_min) g.tps_min = g.tps;
        if (g.windows == 0 || g.tps > g.tps_max) g.tps_max = g.tps;
        g.windows++;
        g.render_us = g.render_n_win ? (uint32_t)(g.render_ns_win / g.render_n_win / 1000u) : 0;
        g.render_ns_win = 0;
        g.render_n_win = 0;
        printf("[bn] t=%us tick=%u tps=%u fps=%u render_us=%u\n", g.windows, g.sim.tick, g.tps, g.fps, g.render_us);
        /* разработка: сценарии не хранят своего состояния (ADR-0008, п. 3) */
        if (dev_mode() && g.sim.scripts && !g.scripts_warned && bn_scripts_check(g.sim.scripts) != 0) {
            printf("[bn] WARNING: scripts changed their own state — replays and network games will desync (ADR-0008)\n");
            g.scripts_warned = 1;
        }
        g.win_ticks = g.win_frames = 0;
        g.win_start_ns = now;
    }

    if (g.args.seconds && now - g.run_start_ns >= (uint64_t)g.args.seconds * NS_PER_SEC)
        g.running = 0;
    /* --walkthrough: бот дошёл (или погиб, или сбился) — через 2 с выход */
    if (g.args.walkthrough && !g.args.takeover && g.sim.world &&
        ((g.sim.game.level_done && g.sim.tick > g.sim.game.level_done + 120) || g.sim.game.pl[g.me].dead > 120 || g.walker.failed ||
         (g.walk_done_tick && g.sim.tick > g.walk_done_tick + 120)))
        g.running = 0;
    if (g.args.switch_test && g.running && ++g.session_frames == SWITCH_TEST_FRAMES) switch_test_next();
    /* DEVLOG #052: режим из меню кончился сам (бот дошёл) — назад в главное меню */
    if (!g.running && g.args.from_menu && !g_switch && !g_quit && !g.to_host) start_session("title", BN_MODE_TITLE_ARGS);

#if defined(__EMSCRIPTEN__)
    if (!g.running) {
        finish();
        emscripten_cancel_main_loop();
        if (g.to_host) web_leave();
    }
#endif
}

/* Загрузить карту (файл или синтетическую), проверить валидатором. */
static int load_world(void)
{
    g.map = bn_world_create();
    g.world = bn_world_create();
    if (!g.map || !g.world) { fprintf(stderr, "[bn] out of memory (world)\n"); return 0; }
    bn_world *loaded = g.world;
    const char *label;
    if (g.args.new_map) {
        label = "new";
    } else if (g.args.map_path) {
        size_t size = 0;
        uint8_t *data = read_file(g.args.map_path, &size);
        if (!data) { fprintf(stderr, "[bn] cannot read %s\n", g.args.map_path); return 0; }
        bn_mapio_info info;
        bn_mapio_status st = bn_map_read_any(g.world, data, size, &info);
        free(data);
        if (st != BN_MAPIO_OK) {
            fprintf(stderr, "[bn] %s: %s (%s)\n", g.args.map_path, bn_mapio_status_name(st), info.message);
            return 0;
        }
        label = strrchr(g.args.map_path, '/');
        label = label ? label + 1 : g.args.map_path;
    } else {
        bn_testmap_id id;
        int32_t param;
        label = g.args.testmap ? g.args.testmap : "slice";
        if (bn_testmap_parse(label, &id, &param) || bn_testmap_build(g.world, id, param)) {
            fprintf(stderr, "[bn] unknown test map: %s\n", label);
            return 0;
        }
    }
    size_t k = 0;
    for (; label[k] && k + 1 < sizeof g.map_label; ++k) {
        char c = label[k];
        g.map_label[k] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
    }
    g.map_label[k] = 0;
    g.map_music = map_music_track(g.args.map_path != NULL);
    printf("[bn] map %s: music track %d\n", g.map_label, (int)g.map_music);

    if (bn_world_copy(g.map, loaded) != 0) { fprintf(stderr, "[bn] cannot copy the map\n"); return 0; }
    bn_val_report r;
    bn_map_validate(g.world, &r);
    printf("[bn] map %s: sectors=%d walls=%d sprites=%d, validate: %d error(s) %d warning(s)\n", label,
           (int)g.world->numsectors, (int)g.world->numwalls, (int)g.world->sprites_used, (int)r.errors, (int)r.warnings);
    for (int32_t i = 0; i < r.stored && i < 5; ++i)
        printf("[bn]   %s %s\n", r.issues[i].level == BN_VAL_ERROR ? "ERROR" : "warn ", r.issues[i].msg);
#if !defined(NDEBUG)
    /* debug-сборка: карта с ошибками инвариантов не загружается (HANDBOOK §6) */
    if (r.errors && !g.args.new_map) { fprintf(stderr, "[bn] map has invariant errors (debug build refuses it)\n"); return 0; }
#endif
    return 1;
}

/* M7: редактор — своя копия карты, путь сохранения, макрос. */
static int edit_setup(void)
{
    g.edworld = bn_world_create();
    if (!g.edworld || bn_world_copy(g.edworld, g.map)) { fprintf(stderr, "[bn] out of memory (editor)\n"); return 0; }
    const char *mp = g.args.map_path;
    const size_t ml = mp ? strlen(mp) : 0;
    const char *sp = g.args.save ? g.args.save : g.args.tutorial ? "tutorial.bnmap"   /* M14: экзамен — свой файл */
                   : (ml > 6 && !strcmp(mp + ml - 6, ".bnmap") ? mp : "edited.bnmap");
    snprintf(g.save_path, sizeof g.save_path, "%s", sp);
    bn_edapp_cfg ec;
    ec.frame = &g.frame;
    ec.renderer = g.renderer;
    ec.paldata = g.paldata;
    ec.pal2d = &g.pal;
    ec.save_path = g.save_path;
    ec.export_name = g.args.export_path ? g.args.export_path : "export.bnmap";
    ec.tiles = &g.tiles;                                 /* M12: браузер тайлов — все тайлы игры (контент, мод) */
    ec.tutorial = g.args.tutorial;                       /* M14: «Мастерская» */
    ec.lesson = g.args.lesson - 1;
    if (bn_edapp_init(&ec, g.edworld)) { fprintf(stderr, "[bn] out of memory (editor)\n"); return 0; }
    if (g.args.edit_macro) {
        size_t size = 0;
        uint8_t *data = read_file(g.args.edit_macro, &size);
        if (!data) { fprintf(stderr, "[bn] cannot read %s\n", g.args.edit_macro); return 0; }
        const int rc = bn_edapp_macro((const char *)data, size, g.args.macro_speed);
        free(data);
        if (rc) return 0;
        printf("[bn] editor macro %s: %u bytes, %d line(s) per frame\n", g.args.edit_macro, (unsigned)size, (int)g.args.macro_speed);
    }
    g.editing = 1;
    bn_plat_set_editor(1);
    printf("[bn] editor: %d sectors, save to %s (F1 - help, F9 - play, F10 - menu)\n", (int)g.edworld->numsectors, g.save_path);
    return 1;
}

static int parse_args(int argc, char **argv, bn_args *a)
{
    memset(a, 0, sizeof *a);
    a->gpu_scale = 3;
    a->net_lat = 20;
    a->net_jitter = 10;
    a->port = BN_NET_DEFAULT_PORT;
    a->tc_fx = TC_FX_ALL;
    a->win_w = 0;                   /* 0 — по кадру: 1280×720 у широкого (ADR-0012), 960×720 у классического */
    a->win_h = 0;
    a->fps_limit = 1;
    for (int i = 1; i < argc; ++i) {
        const char *s = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if      (!strcmp(s, "--headless"))            a->headless = 1;
        else if (!strcmp(s, "--no-vsync") || !strcmp(s, "--no-fps-limit")) { a->fps_limit = 0; a->fps_limit_given = 1; }
        else if (!strcmp(s, "--seconds") && v)      { a->seconds = (uint32_t)strtoul(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--expect-tps") && v)   { a->expect_tps = (uint32_t)strtoul(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--dump-frame") && v)   { a->dump_frame = v; ++i; }
        else if (!strcmp(s, "--dump-every") && v)   { a->dump_every = (uint32_t)atoi(v); ++i; }
        else if (!strcmp(s, "--fx-stand"))           a->fx_stand = 1;
        else if (!strcmp(s, "--screenshot") && v)   { a->screenshot = v; ++i; }
        else if (!strcmp(s, "--map") && v)          { a->map_path = v; ++i; }
        else if (!strcmp(s, "--testmap") && v)      { a->testmap = v; ++i; }
        else if (!strcmp(s, "--view") && v) {
            if (!strcmp(v, "3d")) a->view = VIEW_3D;
            else if (!strcmp(v, "map")) a->view = VIEW_MAP;
            else if (!strcmp(v, "card")) a->view = VIEW_CARD;
            else return 0;
            ++i;
        }
        else if (!strcmp(s, "--tilt"))                a->tilt = 1;
        else if (!strcmp(s, "--record") && v)       { a->record = v; ++i; }
        else if (!strcmp(s, "--play") && v)         { a->play = v; ++i; }
        else if (!strcmp(s, "--walkthrough"))         a->walkthrough = 1;
        else if (!strcmp(s, "--takeover"))            a->takeover = 1;
        else if (!strcmp(s, "--autoplay") && v)      { a->autoplay = atoi(v); ++i; }
        else if (!strcmp(s, "--renderer") && v)     { a->gpu = !strcmp(v, "gpu") ? 1 : (!strcmp(v, "truecolor") ? 2 : 0); a->gpu_given = 1; ++i; }
        else if (!strcmp(s, "--gpu-scale") && v)    { a->gpu_scale = atoi(v); if (a->gpu_scale < 1 || a->gpu_scale > 6) return 0; ++i; }
        else if (!strcmp(s, "--tc-fx") && v)        { if ((a->tc_fx = parse_tc_fx(v)) < 0) return 0; ++i; }
        else if (!strcmp(s, "--gpu-check"))           a->gpu_check = 1;
        else if (!strcmp(s, "--gpu-bench"))           a->gpu_bench = 1;
        else if (!strcmp(s, "--orbit"))               a->orbit = 1;
        else if (!strcmp(s, "--host-menu"))           a->host_menu = 1;
        else if (!strcmp(s, "--title"))               a->title = 1;
        else if (!strcmp(s, "--from-menu"))           a->from_menu = 1;
        else if (!strcmp(s, "--switch-test") && v)  { a->switch_test = v; ++i; }
        else if (!strcmp(s, "--fps"))                 a->fps = 1;
        else if (!strcmp(s, "--net-local") && v)      { a->net_local = atoi(v); if (a->net_local < 1 || a->net_local > BN_MAX_PLAYERS) return 0; ++i; }
        else if (!strcmp(s, "--net-view") && v)       { a->net_view = atoi(v); ++i; }
        else if (!strcmp(s, "--net-delay") && v)      { a->net_delay = atoi(v); if (a->net_delay < 0 || a->net_delay > 60) return 0; ++i; }
        else if (!strcmp(s, "--net-lat") && v)        { a->net_lat = atoi(v); ++i; }
        else if (!strcmp(s, "--net-jitter") && v)     { a->net_jitter = atoi(v); ++i; }
        else if (!strcmp(s, "--net-loss") && v)       { a->net_loss = atoi(v); ++i; }
        else if (!strcmp(s, "--net-late") && v)       { a->net_late = atoi(v); ++i; }
        else if (!strcmp(s, "--net-corrupt") && v)    { a->net_corrupt = (uint32_t)atoi(v); ++i; }
        else if (!strcmp(s, "--host") && v)           { a->host = atoi(v); if (a->host < 1 || a->host > BN_MAX_PLAYERS) return 0; ++i; }
        else if (!strcmp(s, "--join") && v)           { a->join = v; ++i; }
        else if (!strcmp(s, "--port") && v)           { a->port = atoi(v); if (a->port < 1 || a->port > 65535) return 0; ++i; }
        else if (!strcmp(s, "--net-bot"))             a->net_bot = 1;
        else if (!strcmp(s, "--log") && v)            { a->log = v; ++i; }
        else if (!strcmp(s, "--save-dir") && v)       { a->save_dir = v; ++i; }
        else if (!strcmp(s, "--load") && v)           { a->load = v; ++i; }
        else if (!strcmp(s, "--save-at") && v)      { a->save_at = (uint32_t)strtoul(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--config") && v)         { a->config = v; ++i; }
        else if (!strcmp(s, "--tunnel"))                a->tunnel = 1;
        else if (!strcmp(s, "--fov") && v)          { a->fov = (int32_t)strtol(v, NULL, 10); ++i;
                                                      if (a->fov < BN_FOV_MIN || a->fov > BN_FOV_MAX) { fprintf(stderr, "[bn] --fov: 60..120\n"); return 0; } }
        else if (!strcmp(s, "--net-password") && v)   { a->net_password = v; ++i; }
        else if (!strcmp(s, "--web-root") && v)       { a->web_root = v; ++i; }
        else if (!strcmp(s, "--mod") && v)          { a->mod = v; ++i; }
        else if (!strcmp(s, "--content") && v)      { a->content = v; ++i; }
        else if (!strcmp(s, "--scripts") && v)      { a->scripts = v; ++i; }
        else if (!strcmp(s, "--dev"))                 a->dev = 1;
        else if (!strcmp(s, "--edit"))                a->edit = 1;
        else if (!strcmp(s, "--new-map"))             a->new_map = 1;
        else if (!strcmp(s, "--tutorial"))            a->tutorial = 1;
        else if (!strcmp(s, "--lesson") && v)       { a->lesson = (int32_t)strtol(v, NULL, 10); a->tutorial = 1; ++i; }
        else if (!strcmp(s, "--save") && v)         { a->save = v; ++i; }
        else if (!strcmp(s, "--export") && v)       { a->export_path = v; ++i; }
        else if (!strcmp(s, "--edit-macro") && v)   { a->edit_macro = v; ++i; }
        else if (!strcmp(s, "--macro-speed") && v)  { a->macro_speed = (int32_t)strtol(v, NULL, 10); ++i; }
        else if (!strcmp(s, "--cam") && v) {
            if (sscanf(v, "%ld,%ld,%ld,%ld,%ld", &a->cam[0], &a->cam[1], &a->cam[2], &a->cam[3], &a->cam[4]) != 5) return 0;
            a->have_cam = 1;
            ++i;
        }
        else if (!strcmp(s, "--size") && v)         { if (sscanf(v, "%dx%d", &a->win_w, &a->win_h) != 2) return 0; ++i; }
        else if (!strcmp(s, "--frame") && v) {
            if (sscanf(v, "%dx%d", &a->frame_w, &a->frame_h) != 2 || a->frame_w < 64 || a->frame_h < 48 ||
                a->frame_w > BN_SW8_MAXW || a->frame_h > BN_SW8_MAXH) { fprintf(stderr, "[bn] --frame: WxH from 64x48 to 2048x2048\n"); return 0; }
            ++i;
        }
        else { fprintf(stderr, "[bn] unknown or incomplete argument: %s\n", s); return 0; }
    }
    if (a->screenshot && !a->seconds) { fprintf(stderr, "[bn] --screenshot requires --seconds\n"); return 0; }
    if (a->tutorial) {                                   /* M14: обучение — редактор на пустой карте */
        a->edit = 1;
        a->new_map = 1;
        if (a->lesson < 0 || a->lesson > bn_tutor_lessons()) { fprintf(stderr, "[bn] --lesson: 1..%d\n", (int)bn_tutor_lessons()); return 0; }
    }
    if ((a->new_map || a->edit_macro) && !a->edit) { fprintf(stderr, "[bn] --new-map and --edit-macro require --edit\n"); return 0; }
    return 1;
}

/* DEVLOG #052: одна сессия — режим с его картой, миром, тайлами, звуками, видеокартой и редактором. -1 — готова
 * (дальше цикл кадров), иначе код выхода (недоделанное освобождает session_free). */
static int session_start(void)
{
    bn_plat_set_menu(0);
    bn_plat_set_editor(0);
    bn_menu_init(&g.menu, &g.cfg);                /* M11.3: меню по Esc */
    if (!g.args.fps_limit_given && !g.args.headless && g.cfg.fps_limit != g.args.fps_limit) {   /* M11.4 */
        g.args.fps_limit = g.cfg.fps_limit;
        bn_plat_set_vsync(g.args.fps_limit);
        printf("[bn] fps limit: %s (settings)\n", g.args.fps_limit ? "60 (and vertical sync)" : "off");
    }
    pace_reset(g.args.fps_limit ? "the session starts" : NULL);   /* DEVLOG #070 */
    /* вид при запуске — из настроек; замер и сверка видеокарты (--gpu-bench, --gpu-check) начинают с палитры, как
     * рассчитаны (DEVLOG #053: с true color по умолчанию на компьютере первый вид сверки снимался в true color) */
    if (!g.args.gpu_given && !g.args.gpu_check && !g.args.gpu_bench) g.args.gpu = g.cfg.renderer;

    bn_clock_init(&g.clock, BN_SIM_HZ, BN_MAX_STEPS_PER_FRAME);
    bn_sim_init(&g.sim, UINT64_C(0xB0175EED), 1);
    memset(g.inputs, 0, sizeof g.inputs);

    if (!setup_content() || !load_world()) return 1;
    g.view = g.args.view;
    g.tilt_on = g.args.tilt;
    bn_palette_make_test(&g.pal);
    g.paldata = (bn_paldata *)malloc(sizeof *g.paldata);
    if (!g.paldata) return 1;
    bn_pal_make_base(g.paldata);
    if (bn_tileset_make_test(&g.tiles)) return 1;
    find_content();
    if (load_content_tiles()) return 1;
    if (g.content_dir[0]) printf("[bn] content: %s (tiles %d)\n", g.content_dir, (int)g.tiles.count);
    if (load_voxels()) return 1;
    if (g.have_mod) {
        char err[512];
        if (bn_mod_load_tiles(&g.mod, &g.tiles, err, sizeof err)) { fprintf(stderr, "[bn] mod: %s\n", err); return 1; }
        printf("[bn] mod %s: %d script(s), %d tile pack(s), tiles %d, map %s\n", g.mod.name, (int)g.mod.nscripts,
               (int)g.mod.ntiles, (int)g.tiles.count, g.mod.map[0] ? g.mod.map : "-");
    }
    g.renderer = bn_sw8_renderer_create(&g.tiles, g.paldata);
    if (!g.renderer) return 1;
    bn_wfx_init(&g.wfx, &g.tiles);                 /* M15.4: кадры оформления — из контента (без него — искры) */
    if (bn_ui_init(&g.ui, !g.args.headless)) fprintf(stderr, "[bn] sound bank failed (no sound)\n");
    if (g.content_dir[0] && g.ui.bank_ok) {       /* ADR-0019: звуки и музыка базового контента */
        for (int32_t i = 0; i < g.ncontent; ++i) if (g.content_files[i].kind == CF_MUSIC) g.ui.mixer.music_files = 1;
        load_content_sounds((1 << CF_SOUNDS) | (1 << CF_MUSIC), 1);
    }
    memset(&g.cam, 0, sizeof g.cam);
    if (g.args.have_cam) {
        g.cam.x = (bn_coord)g.args.cam[0];
        g.cam.y = (bn_coord)g.args.cam[1];
        g.cam.z = (bn_coord)g.args.cam[2];
        g.cam.ang = bn_angle_from_build((int32_t)g.args.cam[3]);
        g.cam.horiz = (int32_t)g.args.cam[4];
        g.cam.sector = bn_updatesector_z(g.world, g.cam.x, g.cam.y, g.cam.z, -1);
        if (g.cam.sector < 0) { fprintf(stderr, "[bn] --cam is outside the map\n"); return 2; }
    } else {
        g.cam.x = g.world->start.x;
        g.cam.y = g.world->start.y;
        g.cam.z = g.world->start.z;
        g.cam.ang = g.world->start.ang;
        g.cam.sector = g.world->start.sector >= 0 ? g.world->start.sector
                                                  : bn_updatesector(g.world, g.cam.x, g.cam.y, -1);
    }
    g.cam_prev = g.cam;

    /* игрок (M4): симуляция с миром; --cam — свободная камера; --play / --record — демо */
    const uint64_t map_hash = bn_demo_map_hash(g.world);
    if (g.args.play) {
        size_t size = 0;
        uint8_t *data = read_file(g.args.play, &size);
        if (!data || bn_demo_read(&g.demo, data, size)) { fprintf(stderr, "[bn] cannot read demo %s\n", g.args.play); free(data); return 1; }
        free(data);
        if (g.demo.map_hash != map_hash) fprintf(stderr, "[bn] warning: demo was recorded on another map\n");
        bn_sim_init(&g.sim, g.demo.seed, g.demo.nplayers);
        printf("[bn] demo %s: %u ticks, %u player(s)\n", g.args.play, g.demo.ticks, g.demo.nplayers);
    } else if (g.args.record) {
        bn_demo_init(&g.demo, UINT64_C(0xB0175EED), 1, map_hash);
    }
    if (!g.args.edit) bn_sim_attach_world(&g.sim, g.world, NULL);   /* редактор: мир — по F9 */
    g.look_ang = g.sim.players[0].ang;
    g.look_horiz = 0;
    g.noclip = g.args.have_cam && !g.args.play && !g.args.walkthrough;
    if (g.args.walkthrough) {
        int32_t n = 0;
        /* M8: на карте порталов — экскурсия по ней, иначе — маршрут вертикального среза */
        const int portals = !g.args.map_path && g.args.testmap && !strcmp(g.args.testmap, "portals");
        const bn_walk_step *route = portals ? bn_walk_route_portals(&n) : bn_walk_route_slice(&n);
        bn_walker_init(&g.walker, route, n);
    }
    interp_register();
    if (!g.args.edit) log_enemies();
    if (g.args.load) {                            /* M11.1: начать с сохранения */
        if (g.args.edit || g.args.record || g.args.net_local || g.args.host || g.args.join) {
            fprintf(stderr, "[bn] --load: not with --edit, --record, --net-local, --host, --join\n");
            return 2;
        }
        if (load_game(g.args.load, 1)) return 1;
    }
    if (g.args.net_local) {                       /* M10: игроки-боты в этом процессе, сеть — имитатор */
        if (g.args.edit || g.args.play || g.args.record) { fprintf(stderr, "[bn] --net-local: not with --edit, --play, --record\n"); return 2; }
        if (g.args.net_view < 0 || g.args.net_view >= g.args.net_local) { fprintf(stderr, "[bn] --net-view: 0..N-1\n"); return 2; }
        bn_net_config nc;
        bn_net_config_default(&nc);
        nc.session      = 0x4E455430u;
        nc.seed         = UINT64_C(0xB0175EED);
        nc.content_hash = map_hash;
        nc.nplayers     = (uint8_t)g.args.net_local;
        nc.delay        = (uint8_t)g.args.net_delay;
        nc.late_ms      = (uint16_t)g.args.net_late;
        if (bn_netapp_local(&g.net, g.args.net_local, g.args.net_view, &nc, g.map, g.args.net_lat, g.args.net_jitter,
                            g.args.net_loss)) { fprintf(stderr, "[bn] --net-local: out of memory\n"); return 1; }
        printf("[bn] net: %d players in this process (you are node %d, the host numbers the players), simulated network "
               "%d+0..%d ms, loss %d/1000, input delay %s\n", (int)g.args.net_local, (int)g.args.net_view, (int)g.args.net_lat, (int)g.args.net_jitter,
               (int)g.args.net_loss, g.args.net_delay ? "fixed" : "auto");
    }
    /* ADR-0016 (шаг 1 — позже): тоннель и пароль игры. Пока заглушка: честно говорим «пока нет». */
    if (g.args.tunnel && !g.args.host) { fprintf(stderr, "[bn] --tunnel: only with --host\n"); return 2; }
    if (g.args.net_password)
        printf("[bn] --net-password: not available yet (ADR-0016), ignored - anyone on your network can join, as before\n");
    if (g.args.host || g.args.join) {             /* M10.3: игра по UDP между компьютерами */
        if (g.args.net_local || (g.args.host && g.args.join)) { fprintf(stderr, "[bn] --host, --join, --net-local: only one\n"); return 2; }
        if (g.args.host && bn_plat_is_web()) { fprintf(stderr, "[bn] --host: a browser cannot host; host on a computer and open its address\n"); return 2; }
        if (g.args.edit || g.args.play || g.args.record) { fprintf(stderr, "[bn] --host/--join: not with --edit, --play, --record\n"); return 2; }
        /* содержимое у всех одно: карта, сценарии (с модом), мод, протокол — иначе хост отказывает */
        uint64_t content = bn_hash_u32(map_hash, BN_NET_PROTO);
        content = bn_hash_u64(content, g.scripts ? bn_scripts_hash(g.scripts) : 0);
        content = bn_hash_bytes(content, g.have_mod ? g.mod.name : "", g.have_mod ? strlen(g.mod.name) : 0);
        char err[256];
        if (g.args.host) {
            bn_net_config nc;
            bn_net_config_default(&nc);
            nc.session      = (uint32_t)(bn_plat_time_ns() ^ (bn_plat_time_ns() >> 32)) | 1u;   /* своя у каждой игры */
            nc.seed         = UINT64_C(0xB0175EED);
            nc.content_hash = content;
            nc.nplayers     = (uint8_t)g.args.host;
            nc.delay        = (uint8_t)g.args.net_delay;
            nc.late_ms      = (uint16_t)g.args.net_late;
            nc.drop_ms      = 4000;
            if (bn_netapp_udp_host(&g.net, &nc, (uint16_t)g.args.port, g.args.net_loss,
                                   g.args.web_root ? g.args.web_root : "web", err, sizeof err)) {
                fprintf(stderr, "[bn] --host: %s\n", err);
                return 1;
            }
            if (g.args.tunnel && bn_tunnel_start(&g.tunnel, (uint16_t)bn_udp_port(g.net.udp)) != 0)
                printf("[bn] --tunnel: %s\n", g.tunnel.error);
            char addrs[256];
            bn_udp_local_addrs(addrs, sizeof addrs);
            snprintf(g.host_addr, sizeof g.host_addr, "%.*s", (int)strcspn(addrs, ","), addrs);
            const char *addr0 = addrs[0] ? addrs : "<this computer's address>";
            const unsigned port = (unsigned)bn_udp_port(g.net.udp);
            printf("[bn] net: hosting a game for %d players on UDP port %u; others join with --join %s:%u "
                   "(Enter starts without waiting for everyone)\n", (int)g.args.host, port, addr0, port);
            if (g.net.wss && bn_wss_has_page(g.net.wss))
                printf("[bn] net: browsers: open http://%s:%u/ in a browser on the same network (this computer serves "
                       "the game page)\n", addr0, port);
            else if (g.net.wss)
                printf("[bn] net: browsers: join over WebSocket ws://%s:%u/net (no web build to serve here: --web-root DIR)\n",
                       addr0, port);
        } else if (bn_plat_is_web()) {            /* M10.4: браузер — по WebSocket к native-хосту */
            char url[300];
            if (!strncmp(g.args.join, "ws://", 5) || !strncmp(g.args.join, "wss://", 6)) snprintf(url, sizeof url, "%s", g.args.join);
            else if (strchr(g.args.join, ':')) snprintf(url, sizeof url, "ws://%s/net", g.args.join);
            else snprintf(url, sizeof url, "ws://%s:%u/net", g.args.join, (unsigned)BN_NET_DEFAULT_PORT);
            const uint32_t nonce = (uint32_t)(bn_plat_time_ns() * 2654435761u) | 1u;
            if (bn_netapp_ws_join(&g.net, url, content, nonce, err, sizeof err)) {
                fprintf(stderr, "[bn] --join: %s\n", err);
                return 1;
            }
            printf("[bn] net: joining %s over WebSocket\n", url);
        } else {
            const uint32_t nonce = (uint32_t)(bn_plat_time_ns() * 2654435761u) | 1u;
            if (bn_netapp_udp_join(&g.net, g.args.join, content, nonce, g.args.net_loss, err, sizeof err)) {
                fprintf(stderr, "[bn] --join: %s\n", err);
                return 1;
            }
            printf("[bn] net: joining %s over UDP (local port %u)\n", bn_udp_name(g.net.udp, g.net.host_conn),
                   (unsigned)bn_udp_port(g.net.udp));
        }
    }
    /* ADR-0012: кадр игры — 426×240 (16:9), редактора — 640×400 (его вёрстка — под классический кадр) */
    g.frame.width  = g.args.frame_w > 0 ? g.args.frame_w : (g.args.edit ? BN_SW8_CLASSIC_W : BN_SW8_DEFAULT_W);
    g.frame.height = g.args.frame_h > 0 ? g.args.frame_h : (g.args.edit ? BN_SW8_CLASSIC_H : BN_SW8_DEFAULT_H);
    g.frame.pitch  = g.frame.width;
    g.frame.pixels = (uint8_t *)calloc((size_t)g.frame.pitch * (size_t)g.frame.height, 1);
    g.tilt_pixels = (uint8_t *)malloc((size_t)g.frame.pitch * (size_t)g.frame.height);
    if (!g.frame.pixels) return 1;
    if (g.args.edit && !edit_setup()) return 1;

    if (!g.args.headless) {
        const char *missing = NULL;
        if (!bn_gl_load(bn_plat_gl_getproc, &missing)) {
            fprintf(stderr, "[bn] OpenGL function not available: %s\n", missing ? missing : "?");
            return 1;
        }
        printf("[bn] GL: %s | %s\n", (const char *)glGetString(GL_VERSION), (const char *)glGetString(GL_RENDERER));
        g.present = bn_present_create(g.frame.width, g.frame.height);
        if (!g.present) return 1;
        g.gpu = bn_gpu_create(&g.tiles, g.paldata);
        if (!g.gpu) fprintf(stderr, "[bn] GPU renderer is not available, SW8 only\n");
        g.use_gpu = g.gpu ? g.args.gpu : 0;
        g.fps_overlay = g.args.fps || g.cfg.fps_counter;
        if (g.cfg.scanlines) {
            g.scanlines = 60;
            bn_present_set_scanlines(g.present, g.scanlines);
        }
        if (g.cfg.fullscreen && !bn_plat_is_web()) {   /* DEVLOG #053: во весь экран по умолчанию — счётчик кадров по */
            g.fullscreen = 1;                           /* своей настройке (F8); F11 по-прежнему включает его сам */
            bn_plat_set_fullscreen(1);
            g.fps_before_fs = g.fps_overlay;
        }
        if (g.gpu) bn_gpu_set_truecolor(g.gpu, g.use_gpu == 2, 0);
        apply_tc_fx();
        if (g.args.gpu_bench && !g.args.gpu_check) {
            const int ok = g.gpu && bn_app_gpu_bench(0, 0, 10) == 0;
            g_quit = 1;                            /* проверка видеокарты — одна сессия */
            return ok ? 0 : 1;
        }
        if (g.args.gpu_check) {
            const int32_t fov = g.args.fov ? g.args.fov : g.cfg.fov;    /* M11.4: SW8 и GPU — с одним углом обзора */
            bn_sw8_renderer_set_fov(g.renderer, fov);
            bn_gpu_set_fov(g.gpu, fov);
            printf("[bn] gpu-check: field of view %d\n", (int)fov);
            const int ok = g.gpu && bn_app_gpu_check(0, 0, NULL, NULL) == 0;
            g_quit = 1;                            /* проверка видеокарты — одна сессия */
            return ok ? 0 : 1;
        }
        g.shown_pal = -1;

        /* Прогрев: драйверы (и WebGL) компилируют шейдеры и выделяют текстуры при
         * первой отрисовке. Это может занять сотни миллисекунд, и без прогрева часы
         * засчитали бы паузу как отставание и отбросили тики. Часы стартуют после прогрева. */
        for (int i = 0; i < 2; ++i) {
            int32_t w, h;
            render_frame();
            sync_palette();
            bn_plat_drawable_size(&w, &h);
            present_current(w, h);
            bn_plat_swap();
        }
    }
    printf("[bn] Build-Next M9: sim %d Hz, clock %d Hz, SW8 %dx%d, %s\n",
           BN_SIM_HZ, BN_CLOCK_HZ, (int)g.frame.width, (int)g.frame.height,
           g.args.headless ? "headless" : (bn_plat_is_web() ? "WebGL2" : "OpenGL 3.3"));

    g.running = 1;
    if (g.args.title && !g.args.headless) {          /* главное меню: Games, Settings… — сразу открыто */
        menu_open(0);
        g.menu_ptr_x = g.menu_ptr_y = INT32_MIN;     /* указатель выбирает пункт, только когда сдвинется */
        if (g_title_note[0]) bn_menu_note(&g.menu, g_title_note);
    }
    g_title_note[0] = '\0';
    return -1;
}

/* Всё, что держит сессия (окно, звуковое устройство и настройки — у программы). */
static void session_free(void)
{
    music_loader_free();                          /* DEVLOG #070: недораспакованная музыка */
    bn_netapp_free(&g.net);
    bn_tunnel_stop(&g.tunnel);
    bn_gpu_destroy(g.gpu);
    g.gpu = NULL;
    bn_present_destroy(g.present);
    g.present = NULL;
    bn_demo_free(&g.demo);
    bn_sw8_renderer_destroy(g.renderer);
    bn_sw8_water_free(&g.water, &g.tiles);
    bn_tileset_free(&g.tiles);
    bn_voxset_free(&g.voxels);
    free(g.paldata);
    free(g.tilt_pixels);
    bn_edapp_shutdown();
    bn_world_destroy(g.edworld);
    bn_world_destroy(g.world);
    bn_world_destroy(g.map);
    bn_ui_shutdown(&g.ui);
    bn_scripts_set_active(NULL);                  /* симуляция следующей сессии — со встроенными, пока не загрузит свои */
    if (g.scripts && g.scripts != bn_scripts_builtin()) bn_scripts_free(g.scripts);
    free(g.frame.pixels);
}

#if !defined(__EMSCRIPTEN__)
/* Следующая сессия начинается с чистого g: с собой — настройки (их файл) и полный экран окна. */
static int session_next(void)
{
    static bn_settings cfg;
    static char cfg_path[sizeof g.cfg_path];
    cfg = g.cfg;
    memcpy(cfg_path, g.cfg_path, sizeof cfg_path);
    const int32_t fullscreen = g.fullscreen;
    memset(&g, 0, sizeof g);
    g.cfg = cfg;
    memcpy(g.cfg_path, cfg_path, sizeof cfg_path);
    g.fullscreen = fullscreen;
    if (parse_args(g_argc, g_argv, &g.args)) return 1;
    fprintf(stderr, "[bn] mode %s: bad arguments (%s)\n", g_next_id, g_next_args);
    build_session_argv(BN_MODE_TITLE_ARGS, 0);
    return parse_args(g_argc, g_argv, &g.args);
}
#endif

/* Без режима в командной строке (только постоянные параметры: настройки, контент, окно…) — главное меню. */
static int no_mode_args(int argc)
{
    build_session_argv("", 0);
    return g_argc == argc || argc <= 1;
}

int main(int argc, char **argv)
{
    g_orig_argc = argc;
    g_orig_argv = argv;
    if (!parse_args(argc, argv, &g.args)) return 2;
    if (g.args.log && !freopen(g.args.log, "w", stdout)) { fprintf(stderr, "[bn] cannot write %s\n", g.args.log); return 2; }
    if (g.args.log) setvbuf(stdout, NULL, _IOLBF, 4096);
    snprintf(g_next_id, sizeof g_next_id, "command line");
    if (no_mode_args(argc)) {                  /* DEVLOG #052: запуск без режима — главное меню движка */
        build_session_argv(BN_MODE_TITLE_ARGS, 0);
        if (!parse_args(g_argc, g_argv, &g.args)) return 2;
        snprintf(g_next_id, sizeof g_next_id, "title");
    }

    if (g.args.win_w <= 0 || g.args.win_h <= 0) {
        const int32_t fw = g.args.frame_w > 0 ? g.args.frame_w : (g.args.edit ? BN_SW8_CLASSIC_W : BN_SW8_DEFAULT_W);
        const int32_t fh = g.args.frame_h > 0 ? g.args.frame_h : (g.args.edit ? BN_SW8_CLASSIC_H : BN_SW8_DEFAULT_H);
        g.args.win_w = bn_frame_wide(fw, fh) ? 1280 : 960;
        g.args.win_h = 720;
    }
    settings_load();                              /* M11.2: settings.cfg — клавиши, вид при запуске (до окна: полный экран) */
    const int fs = g.cfg.fullscreen && !bn_plat_is_web() && !g.args.headless;
    bn_plat_config cfg = { "Build-Next", g.args.win_w, g.args.win_h, g.args.headless, g.args.fps_limit, fs };
    if (!bn_plat_init(&cfg)) return 1;
#if defined(__EMSCRIPTEN__)
    /* DEVLOG #068: в браузере умолчание — true color; но если WebGL рисует процессор, умолчание — классика. Решается
     * сразу после создания контекста GL — до того, как сессия, редактор и уроки прочтут вид (выбор игрока не
     * трогается; --renderer и ?gfx= действуют на этот запуск поверх файла) */
    if (g.tc_by_default && bn_js_software_webgl()) {
        g.cfg.renderer = BN_RENDER_CLASSIC;
        printf("[bn] settings: WebGL is drawn by the processor - the classic 426x240 view by default (F4 - true color)\n");
        settings_save();                          /* без файла настроек (редактор) — ничего не пишет */
    }
    g.tc_by_default = 0;
    const int rc = session_start();
    if (rc >= 0) {                                /* не началась: из меню — назад в главное меню страницы */
        session_free();
        bn_plat_shutdown();
        if (g.args.from_menu) bn_js_start_mode("title", BN_MODE_TITLE_ARGS);
        return rc ? rc : g_exit;
    }
    emscripten_set_main_loop(bn_frame, 0, 1);   /* не возвращается */
    return 0;
#else
    for (int n = 1;; ++n) {
        if (n > 1 || g.args.switch_test) printf("[bn] session %d: %s\n", n, g_next_id);
        g_switch = 0;
        int rc = session_start();
        if (rc < 0) {
            while (g.running) {
                bn_frame();
                if (g.args.headless) bn_plat_sleep_ms(1);
            }
            finish();
            rc = g.exit_code;
        } else if (g.args.from_menu && !g_quit) {    /* режим из меню не начался — назад, с причиной */
            printf("[bn] session %d: mode %s could not start\n", n, g_next_id);
            snprintf(g_title_note, sizeof g_title_note, "COULD NOT START THIS MODE - SEE THE LOG");
            snprintf(g_next_id, sizeof g_next_id, "title");
            snprintf(g_next_args, sizeof g_next_args, "%s", BN_MODE_TITLE_ARGS);
            g_switch = 1;
            g_exit = 1;
        }
        if (rc && !g.args.switch_test) g_exit = rc;     /* проверка смены: режимы обрываются нарочно (журнал, сеть) */
        session_free();
        if (!g_switch || g_quit) break;
        build_session_argv(g_next_args, strcmp(g_next_id, "title") != 0);
        if (!session_next()) break;
    }
    bn_plat_shutdown();
    return g_exit;
#endif
}
