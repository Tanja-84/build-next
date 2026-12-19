/*
 * test_menu.c — меню игры по Esc (M11.3, src/ui).
 *
 * Клавишами и щелчками проходится всё меню:
 *   - главный экран: недоступные пункты объясняют причину и ничего не делают («Internet game» —
 *     заглушка ADR-0016); в браузере нет «Quit»; Esc — назад в игру;
 *   - сохранить: ячейки 1–6 → команда «сохранить в ячейку»; загрузить: быстрое и ячейки, пустые — нет;
 *   - настройки: разрешение по кругу (classic → true color → gpu), без видеокарты — нельзя; флаги;
 *   - клавиши: назначить (вместо), добавить, убрать, забрать у другого действия, отмена, Esc и F11
 *     нельзя, «по умолчанию», 4 клавиши на действие;
 *   - прокрутка длинного списка, указатель и щелчок по строке;
 *   - M11.4: настройки VSync (в браузере — нет), угол обзора, чувствительность мыши, субтитры, вспышки,
 *     тряска, инверсия; субтитры звуков — направление, свои выстрелы, повтор, вытеснение, время;
 *   - DEVLOG #052: главное меню движка (Games, Settings, Controls, Quit), список режимов (bn_modes.h) с
 *     описаниями, сетевая игра (игроков ←/→, адрес набирается), «Main menu» первым в меню игры
 *     (открывается на «Continue»), меню редактора по F10;
 *   - кадры меню и субтитров 426×240 и 640×400 — эталон BN_MENU_FNV (native = wasm).
 */
#include "bn_test.h"
#include <stdio.h>
#include <string.h>
#include "core/bn_hash.h"
#include "ui/bn_menu.h"
#include "ui/bn_modes.h"
#include "ui/bn_captions.h"
#include "sim/bn_sounds.h"

#define BN_MENU_FNV UINT64_C(0x41910d63bee9200d)

static bn_settings g_cfg;
static bn_menu g_m;
static uint64_t g_fold = BN_HASH_INIT;
static uint8_t g_pix[640 * 400];

static int32_t K(const char *n) { return bn_key_by_name(n); }

static bn_menu_cmd key(int32_t k) { return bn_menu_key(&g_m, k); }

static void text_of(int32_t i, char *t, char *v)
{
    bn_menu_item_text(&g_m, i, t, 48, v, 48);
}

static int32_t find(const char *t)
{
    char a[48], b[48];
    for (int32_t i = 0; i < bn_menu_count(&g_m); ++i) {
        text_of(i, a, b);
        if (!strcmp(a, t)) return i;
    }
    return -1;
}

static void select_item(const char *t)
{
    const int32_t i = find(t);
    BN_CHECK(i >= 0);
    g_m.sel = i;
}

static void keys_of(int32_t ctl, char *out) { bn_bind_keys_text(&g_cfg.bind, ctl, out, 96); }

static void snap(int32_t w, int32_t h, int32_t scale)
{
    bn_frame8 f = { g_pix, w, h, w };
    memset(g_pix, 7, sizeof g_pix);
    bn_menu_layout(&g_m, w, h, scale);
    static const bn_menu_colors c = { 1, 2, 3, 4, 5, 6, 8, 9, 10, 0, 11 };
    bn_menu_draw(&g_m, &f, &c);
    g_fold = bn_hash_bytes(g_fold, g_pix, (size_t)w * (size_t)h);
}

static void test_main(void)
{
    bn_settings_default(&g_cfg);
    bn_menu_init(&g_m, &g_cfg);
    BN_CHECK(!bn_menu_is_open(&g_m));
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);           /* закрытое меню клавиш не берёт */
    bn_menu_open(&g_m);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_MAIN);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 9);
    /* DEVLOG #052: «Main menu» — первым, меню открывается на «Continue» под ним */
    BN_CHECK_EQ_I64(find("Main menu"), 0);
    BN_CHECK_EQ_I64(g_m.sel, find("Continue"));
    g_m.env.web = 1;
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 9);                        /* в браузере нет «Quit», есть «Fullscreen» */
    BN_CHECK_EQ_I64(find("Quit"), -1);
    BN_CHECK_EQ_I64(find("Main menu"), 0);
    BN_CHECK_EQ_I64(find("Fullscreen"), find("Controls") + 1);     /* DEVLOG #069: во весь экран — и из игры */
    select_item("Fullscreen");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_FULLSCREEN);
    BN_CHECK(bn_menu_is_open(&g_m) && g_m.screen == BN_MENU_MAIN);
    select_item("Main menu");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_MAIN_MENU);
    BN_CHECK(!bn_menu_is_open(&g_m));
    bn_menu_open(&g_m);
    g_m.env.web = 0;
    snap(426, 240, 1);
    /* недоступное: причина внизу, ничего не происходит */
    g_m.env.no_save = "NOT IN A NETWORK GAME";
    key(BN_K_DOWN);
    BN_CHECK_EQ_I64(g_m.sel, find("Save game"));
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_MAIN);
    BN_CHECK(strcmp(g_m.note, "NOT IN A NETWORK GAME") == 0);
    snap(426, 240, 1);
    select_item("Internet game");                                    /* ADR-0016: заглушка */
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK(strstr(g_m.note, "ADR-0016") != NULL);
    g_m.env.no_save = NULL;
    /* по кругу: вверх с первого — на последний */
    key(BN_K_HOME);
    key(BN_K_UP);
    char t[48], v[48];
    text_of(g_m.sel, t, v);
    BN_CHECK(strcmp(t, "Quit") == 0);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_QUIT);
    select_item("Restart level");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_RESTART);
    select_item("Continue");
    bn_menu_cmd c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_CLOSE && !bn_menu_is_open(&g_m));     /* «Continue» */
    bn_menu_open(&g_m);
    BN_CHECK_EQ_I64(key(BN_K_ESC).cmd, BN_MCMD_CLOSE);               /* Esc в главном — в игру */
}

static void test_slots(void)
{
    bn_menu_open(&g_m);
    select_item("Save game");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_SLOTS);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_SAVE);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), BN_MENU_SLOTS + 1);         /* 6 ячеек и «Back» */
    g_m.env.slot[2].used = 1;
    snprintf(g_m.env.slot[2].label, sizeof g_m.env.slot[2].label, "SLICE 1:23");
    char t[48], v[48];
    text_of(1, t, v);
    BN_CHECK(!strcmp(t, "Slot 2") && !strcmp(v, "SLICE 1:23"));
    snap(426, 240, 1);
    key(BN_K_DOWN);
    bn_menu_cmd c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_SAVE && c.arg == 2);
    BN_CHECK_EQ_I64(key(BN_K_ESC).cmd, BN_MCMD_NONE);                /* назад — в главный, на «Save game» */
    BN_CHECK(g_m.screen == BN_MENU_MAIN && g_m.sel == find("Save game"));
    key(BN_K_DOWN);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_SLOTS);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_LOAD);
    g_m.env.slot[0].used = 1;
    snprintf(g_m.env.slot[0].label, sizeof g_m.env.slot[0].label, "ZOO 0:10");
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), BN_MENU_SLOTS + 2);         /* быстрое, 6 ячеек, «Back» */
    key(BN_K_DOWN);                                                   /* ячейка 1 — пустая */
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK(strcmp(g_m.note, "THIS SLOT IS EMPTY") == 0);
    key(BN_K_DOWN);
    c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_LOAD && c.arg == 2);
    key(BN_K_HOME);
    c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_LOAD && c.arg == 0);                   /* быстрое сохранение */
    snap(426, 240, 1);
    key(BN_K_END);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);              /* «Back» */
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_MAIN);
}

static void test_settings(void)
{
    bn_menu_open(&g_m);
    select_item("Settings");
    key(BN_K_ENTER);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_SETTINGS);
    g_m.env.gpu = 0;
    BN_CHECK_EQ_I64(key(BN_K_RIGHT).cmd, BN_MCMD_NONE);              /* без видеокарты — нельзя */
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK(strstr(g_m.note, "NO GPU") != NULL);
    BN_CHECK_EQ_I64(g_cfg.renderer, BN_RENDER_CLASSIC);
    g_m.env.gpu = 1;
    snprintf(g_m.env.res_name[BN_RENDER_TRUECOLOR], 32, "true color 1278x720");
    BN_CHECK_EQ_I64(key(BN_K_RIGHT).cmd, BN_MCMD_SETTINGS);
    BN_CHECK_EQ_I64(g_cfg.renderer, BN_RENDER_TRUECOLOR);
    char t[48], v[48];
    text_of(0, t, v);
    BN_CHECK(strcmp(v, "true color 1278x720") == 0);
    key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_cfg.renderer, BN_RENDER_GPU);
    key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_cfg.renderer, BN_RENDER_CLASSIC);
    key(BN_K_LEFT);
    BN_CHECK_EQ_I64(g_cfg.renderer, BN_RENDER_GPU);
    select_item("Frame counter");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_SETTINGS);
    BN_CHECK_EQ_I64(g_cfg.fps_counter, 1);
    g_m.env.web = 1;
    select_item("Fullscreen");                                       /* DEVLOG #069: в браузере — полный экран страницы */
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_FULLSCREEN);
    BN_CHECK_EQ_I64(g_cfg.fullscreen, 0);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_SETTINGS);
    BN_CHECK_EQ_I64(key(BN_K_RIGHT).cmd, BN_MCMD_FULLSCREEN);        /* в настройках ← → — как Enter */
    select_item("Limit FPS to 60");                                  /* DEVLOG #051: и в браузере тоже */
    BN_CHECK_EQ_I64(g_cfg.fps_limit, 1);
    text_of(g_m.sel, t, v);
    BN_CHECK(strcmp(v, "on") == 0);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_SETTINGS);
    BN_CHECK_EQ_I64(g_cfg.fps_limit, 0);
    text_of(g_m.sel, t, v);
    BN_CHECK(strcmp(v, "off - unlimited") == 0);
    g_m.env.web = 0;
    select_item("Fullscreen");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_SETTINGS);
    BN_CHECK_EQ_I64(g_cfg.fullscreen, 1);
    select_item("Scanlines");
    key(BN_K_LEFT);
    BN_CHECK_EQ_I64(g_cfg.scanlines, 1);
    /* угол обзора: шаг 5, ← → до края, Enter — по кругу */
    select_item("Field of view");
    key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_cfg.fov, 95);
    for (int i = 0; i < 20; ++i) key(BN_K_LEFT);
    BN_CHECK_EQ_I64(g_cfg.fov, 60);
    for (int i = 0; i < 12; ++i) key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_cfg.fov, 120);
    key(BN_K_ENTER);
    BN_CHECK_EQ_I64(g_cfg.fov, 60);
    select_item("Mouse sensitivity");
    key(BN_K_LEFT);
    text_of(g_m.sel, t, v);
    BN_CHECK(g_cfg.mouse_sens == 90 && strcmp(v, "90%") == 0);
    for (int i = 0; i < 40; ++i) key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_cfg.mouse_sens, 400);
    select_item("Subtitles for sounds");
    key(BN_K_ENTER);
    select_item("Screen flashes");
    key(BN_K_ENTER);
    select_item("Screen shake");
    key(BN_K_RIGHT);
    select_item("Invert mouse");
    key(BN_K_ENTER);
    BN_CHECK(g_cfg.subtitles == 1 && g_cfg.screen_flashes == 0 && g_cfg.screen_shake == 0 && g_cfg.invert_mouse == 1);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 12);
    snap(426, 240, 1);
    BN_CHECK_EQ_I64(key(BN_K_BACKSPACE).cmd, BN_MCMD_NONE);          /* Backspace — назад */
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_MAIN);
}

static void test_controls(void)
{
    bn_settings_default(&g_cfg);
    bn_menu_open(&g_m);
    select_item("Controls");
    key(BN_K_ENTER);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_CONTROLS);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), BN_CTL_COUNT + 2);
    char k[96];
    /* назначить «вперёд» = K (вместо W и ↑) */
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK(bn_menu_capturing(&g_m));
    BN_CHECK_EQ_I64(key(BN_K_DOWN).cmd, BN_MCMD_NONE);               /* пока ждём клавишу — навигации нет */
    BN_CHECK_EQ_I64(g_m.sel, 0);
    snap(426, 240, 1);
    BN_CHECK_EQ_I64(bn_menu_bind_key(&g_m, BN_K_F11).cmd, BN_MCMD_NONE);   /* F11 — полный экран */
    BN_CHECK(strstr(g_m.note, "F11 CANNOT BE USED") != NULL);
    BN_CHECK_EQ_I64(bn_menu_bind_key(&g_m, K("K")).cmd, BN_MCMD_SETTINGS);
    BN_CHECK(!bn_menu_capturing(&g_m));
    keys_of(BN_CTL_FORWARD, k);
    BN_CHECK(strcmp(k, "K") == 0);
    /* добавить ↑ */
    key(BN_K_INSERT);
    BN_CHECK_EQ_I64(g_m.capture, 2);
    bn_menu_bind_key(&g_m, K("UP"));
    keys_of(BN_CTL_FORWARD, k);
    BN_CHECK(strcmp(k, "K, UP") == 0);
    /* прыжок = Q: Q забирается у «следующего оружия» */
    select_item("Jump");
    key(BN_K_ENTER);
    bn_menu_bind_key(&g_m, K("Q"));
    keys_of(BN_CTL_JUMP, k);
    BN_CHECK(strcmp(k, "Q") == 0);
    keys_of(BN_CTL_WEAPON_NEXT, k);
    BN_CHECK(strcmp(k, "WHEELUP, WHEELDOWN") == 0);
    BN_CHECK(strcmp(g_m.note, "Q WAS TAKEN FROM Next weapon") == 0);
    snap(426, 240, 1);
    /* огонь — правая кнопка мыши; отмена Esc ничего не меняет */
    select_item("Fire");
    key(BN_K_ENTER);
    BN_CHECK_EQ_I64(bn_menu_key(&g_m, BN_K_ESC).cmd, BN_MCMD_NONE);
    BN_CHECK(!bn_menu_capturing(&g_m) && g_m.screen == BN_MENU_CONTROLS);
    keys_of(BN_CTL_FIRE, k);
    BN_CHECK(strcmp(k, "MOUSE1, CTRL") == 0);                 /* DEVLOG #056: F — пинок */
    /* 5-я клавиша на действие заменяет последнюю */
    key(BN_K_INSERT);
    bn_menu_bind_key(&g_m, BN_K_MOUSE4);
    key(BN_K_INSERT);
    bn_menu_bind_key(&g_m, BN_K_MOUSE2);
    keys_of(BN_CTL_FIRE, k);
    BN_CHECK(strcmp(k, "MOUSE1, CTRL, MOUSE4, MOUSE2") == 0);
    key(BN_K_INSERT);
    bn_menu_bind_key(&g_m, BN_K_MOUSE3);
    keys_of(BN_CTL_FIRE, k);
    BN_CHECK(strcmp(k, "MOUSE1, CTRL, MOUSE4, MOUSE3") == 0);
    BN_CHECK(strstr(g_m.note, "4 KEYS AT MOST") != NULL);
    /* убрать все: Delete */
    BN_CHECK_EQ_I64(key(BN_K_DELETE).cmd, BN_MCMD_SETTINGS);
    keys_of(BN_CTL_FIRE, k);
    BN_CHECK(strcmp(k, "none") == 0);
    /* прокрутка: последний пункт виден */
    bn_menu_layout(&g_m, 426, 240, 1);
    BN_CHECK(g_m.rows < bn_menu_count(&g_m));
    key(BN_K_END);
    bn_menu_layout(&g_m, 426, 240, 1);
    BN_CHECK(g_m.top > 0 && g_m.sel >= g_m.top && g_m.sel < g_m.top + g_m.rows);
    snap(426, 240, 1);
    snap(640, 400, 2);
    /* «по умолчанию» — щелчком мыши по строке */
    const int32_t reset = find("Default keys");
    bn_menu_layout(&g_m, 426, 240, 1);
    const int32_t y = g_m.list_y + (reset - g_m.top) * g_m.row_h + 2;
    bn_menu_hover(&g_m, g_m.px + 20, y);
    BN_CHECK_EQ_I64(g_m.sel, reset);
    BN_CHECK_EQ_I64(bn_menu_click(&g_m, g_m.px + 20, y).cmd, BN_MCMD_SETTINGS);
    bn_bindings d;
    bn_bind_default(&d);
    BN_CHECK(memcmp(&d, &g_cfg.bind, sizeof d) == 0);
    BN_CHECK_EQ_I64(bn_menu_click(&g_m, 1, 1).cmd, BN_MCMD_NONE);   /* мимо панели */
    /* назад и щелчок по «Continue» в главном */
    key(BN_K_ESC);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_MAIN);
    bn_menu_layout(&g_m, 640, 400, 2);
    snap(640, 400, 2);
    const bn_menu_cmd c = bn_menu_click(&g_m, g_m.px + 40, g_m.list_y + g_m.row_h * find("Continue") + 4);
    BN_CHECK(c.cmd == BN_MCMD_CLOSE && !bn_menu_is_open(&g_m));
}

static int has(const bn_captions *c, const char *t)
{
    for (int32_t i = 0; i < BN_CAPTIONS; ++i)
        if (c->line[i].ticks > 0 && !strcmp(c->line[i].text, t)) return 1;
    return 0;
}

static int32_t count(const bn_captions *c)
{
    int32_t n = 0;
    for (int32_t i = 0; i < BN_CAPTIONS; ++i) n += c->line[i].ticks > 0;
    return n;
}

static void test_captions(void)
{
    static bn_captions c;
    bn_captions_clear(&c);
    /* слушатель в (0, 0) смотрит вдоль +X: вправо — +Y (bn_camera.h) */
    bn_captions_sound(&c, BN_SND_EXPLOSION, 2000, 100, 0, 0, 0);
    bn_captions_sound(&c, BN_SND_TROOPER_ALERT, 300, 2000, 0, 0, 0);
    bn_captions_sound(&c, BN_SND_DOOR_MOVE, -3000, 200, 0, 0, 0);
    bn_captions_sound(&c, BN_SND_DRONE_ALERT, 100, -1500, 0, 0, 0);
    BN_CHECK(has(&c, "EXPLOSION") && has(&c, "TROOPER SHOUTS >") && has(&c, "DOOR MOVING (BEHIND)") && has(&c, "< DRONE BUZZES"));
    /* повёрнут на 90° (смотрит вдоль +Y): взрыв на +X теперь слева */
    bn_captions_clear(&c);
    bn_captions_sound(&c, BN_SND_EXPLOSION, 2000, 0, 0, 0, (bn_angle)1 << 30);
    BN_CHECK(has(&c, "< EXPLOSION"));
    bn_captions_clear(&c);
    bn_captions_sound(&c, BN_SND_PISTOL, 10, 10, 0, 0, 0);                  /* свой выстрел — без подписи */
    bn_captions_sound(&c, BN_SND_HUM, 500, 0, 0, 0, 0);                     /* фоновый гул — без подписи */
    bn_captions_sound(&c, BN_SND_GLASS, 30000, 0, 0, 0, 0);                 /* далеко — не слышно */
    BN_CHECK_EQ_I64(count(&c), 0);
    bn_captions_sound(&c, BN_SND_PICKUP, 50, 0, 0, 0, 0);                   /* рядом — без стрелки */
    bn_captions_sound(&c, BN_SND_PISTOL, 4000, 0, 0, 0, 0);                 /* чужой выстрел */
    BN_CHECK(has(&c, "PICKUP") && has(&c, "PISTOL SHOT"));
    for (int i = 0; i < 60; ++i) bn_captions_tick(&c);
    bn_captions_sound(&c, BN_SND_PICKUP, 50, 0, 0, 0, 0);                   /* повтор: время заново, строка одна */
    BN_CHECK_EQ_I64(count(&c), 2);
    bn_captions_sound(&c, BN_SND_SPLASH, 50, 0, 0, 0, 0);
    bn_captions_sound(&c, BN_SND_TELEPORT, 50, 0, 0, 0, 0);
    bn_captions_sound(&c, BN_SND_SECRET, 50, 0, 0, 0, 0);                   /* пятая — вытесняет самую старую */
    BN_CHECK(count(&c) == BN_CAPTIONS && !has(&c, "PISTOL SHOT") && has(&c, "PICKUP") && has(&c, "SECRET CHIME"));
    bn_frame8 f = { g_pix, 426, 240, 426 };
    memset(g_pix, 7, sizeof g_pix);
    bn_captions_draw(&c, &f, 1, 1, 15);
    g_fold = bn_hash_bytes(g_fold, g_pix, 426 * 240);
    bn_frame8 f2 = { g_pix, 640, 400, 640 };
    memset(g_pix, 7, sizeof g_pix);
    bn_captions_draw(&c, &f2, 2, 1, 15);
    g_fold = bn_hash_bytes(g_fold, g_pix, 640 * 400);
    for (int i = 0; i < BN_CAPTION_TICKS; ++i) bn_captions_tick(&c);
    BN_CHECK_EQ_I64(count(&c), 0);                                           /* 2 с — исчезли */
    BN_CHECK(bn_caption_name(BN_SND_HUM) == NULL && bn_caption_name(BN_SND_COUNT) == NULL);
    BN_CHECK(bn_caption_name(BN_SND_STEP) == NULL && bn_caption_name(BN_SND_LAND) == NULL);   /* шаги — без подписей */
    for (int32_t i = 1; i < BN_SND_COUNT; ++i)
        if (i != BN_SND_HUM && (i < BN_SND_STEP || i > BN_SND_LAND))
            BN_CHECK(bn_caption_name(i) != NULL);                                /* новый звук — нужна подпись */
}

/* DEVLOG #052: главное меню движка — Games (режимы), Settings, Controls, Quit; сетевая игра; меню редактора. */
static void test_title(void)
{
    char t[48], v[48];
    bn_menu_close(&g_m);
    g_m.env.title = 1;
    bn_menu_open(&g_m);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_TITLE);
    BN_CHECK_EQ_I64(g_m.sel, 0);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 4);
    text_of(0, t, v);
    BN_CHECK(!strcmp(t, "Games"));
    text_of(1, t, v);
    BN_CHECK(!strcmp(t, "Settings"));
    BN_CHECK_EQ_I64(find("Main menu"), -1);
    snap(426, 240, 1);
    BN_CHECK_EQ_I64(key(BN_K_ESC).cmd, BN_MCMD_NONE);                /* главное меню не закрывается */
    BN_CHECK(bn_menu_is_open(&g_m) && g_m.screen == BN_MENU_TITLE);
    g_m.env.web = 1;
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 4);                        /* в браузере нет «Quit», есть «Fullscreen» (#068) */
    BN_CHECK_EQ_I64(find("Quit"), -1);
    select_item("Fullscreen");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_FULLSCREEN);       /* страница во весь экран */
    BN_CHECK(bn_menu_is_open(&g_m) && g_m.screen == BN_MENU_TITLE);
    g_m.env.web = 0;
    BN_CHECK_EQ_I64(find("Fullscreen"), -1);                        /* программа: полный экран — в Settings, F11 */
    select_item("Quit");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_QUIT);
    /* настройки из главного меню — назад в него же */
    select_item("Settings");
    key(BN_K_ENTER);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_SETTINGS);
    key(BN_K_ESC);
    BN_CHECK(g_m.screen == BN_MENU_TITLE && g_m.sel == find("Settings"));
    /* Games: все режимы, у каждого описание; в браузере нет «сетевой игры» (хостом браузер быть не может) */
    select_item("Games");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_GAMES);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), bn_modes_count() + 1);
    for (int32_t i = 0; i < bn_modes_count(); ++i) {
        const bn_game_mode *gm = bn_modes_get(i);
        BN_CHECK(gm && gm->id && gm->title && gm->desc && gm->desc[0]);
        BN_CHECK_EQ_I64(bn_modes_find(gm->id), i);
        BN_CHECK_EQ_I64(find(gm->title), i);
    }
    BN_CHECK_EQ_I64(bn_modes_find("no such mode"), -1);
    BN_CHECK(bn_modes_find("tutor") >= 0 && bn_modes_find("editor") >= 0 && bn_modes_find("play") == -1);
    /* DEVLOG #066: первым — игра с шагоходами (пульсирует, бот — после 10 с без клавиатуры), последним — «уровень
     * строит себя»; отдельного «бот на уровне с шагоходами» нет */
    BN_CHECK(bn_modes_find("strider") == 0 && bn_modes_get(0)->pulse);
    BN_CHECK_EQ_I64(bn_modes_find("build"), bn_modes_count() - 1);
    BN_CHECK_EQ_I64(bn_modes_find("strider_bot"), -1);
    BN_CHECK_EQ_I64(find("PLAY THE LEVEL STRIDER"), 0);
    snap(426, 240, 1);
    snap(640, 400, 2);
    g_m.env.web = 1;
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), bn_modes_count());
    BN_CHECK_EQ_I64(find(bn_modes_get(bn_modes_find("netgame"))->title), -1);
    g_m.env.web = 0;
    key(BN_K_HOME);
    bn_menu_cmd c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_START && c.arg == 0);
    select_item(bn_modes_get(bn_modes_find("tutor"))->title);
    c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_START && c.arg == bn_modes_find("tutor"));
    /* сетевая игра: игроков 2..8, адрес набирается с клавиатуры */
    select_item(bn_modes_get(bn_modes_find("netgame"))->title);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);
    BN_CHECK_EQ_I64(g_m.screen, BN_MENU_NETGAME);
    text_of(0, t, v);
    BN_CHECK(!strcmp(t, "Host a game") && !strcmp(v, "2 players"));
    key(BN_K_LEFT);
    BN_CHECK_EQ_I64(g_m.players, 2);
    for (int i = 0; i < 9; ++i) key(BN_K_RIGHT);
    BN_CHECK_EQ_I64(g_m.players, 8);
    key(BN_K_LEFT);
    c = key(BN_K_ENTER);
    BN_CHECK(c.cmd == BN_MCMD_HOST && c.arg == 7);
    key(BN_K_DOWN);
    text_of(1, t, v);
    BN_CHECK(!strcmp(t, "Join a game") && !strcmp(v, "127.0.0.1_"));
    for (int i = 0; i < 20; ++i) key(BN_K_BACKSPACE);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_NONE);             /* пустой адрес — подсказка */
    BN_CHECK(g_m.note[0] != 0);
    for (const char *p = "192.168.0.7"; *p; ++p) key(*p == '.' ? BN_K_PERIOD : BN_K_0 + (*p - '0'));
    BN_CHECK(!strcmp(g_m.addr, "192.168.0.7"));
    snap(426, 240, 1);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_JOIN);
    key(BN_K_ESC);                                                   /* назад — в Games, на «сетевую игру» */
    BN_CHECK(g_m.screen == BN_MENU_GAMES && g_m.sel == bn_modes_find("netgame"));
    key(BN_K_ESC);
    BN_CHECK(g_m.screen == BN_MENU_TITLE && g_m.sel == find("Games"));
    g_m.env.title = 0;
    /* редактор (F10): назад в редактор, настройки, клавиши, выход — сохранений игры нет */
    g_m.env.editor = 1;
    bn_menu_open(&g_m);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 5);
    BN_CHECK_EQ_I64(find("Main menu"), 0);
    BN_CHECK_EQ_I64(g_m.sel, find("Back to the editor"));
    BN_CHECK_EQ_I64(find("Save game"), -1);
    snap(640, 400, 2);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_CLOSE);
    /* DEVLOG #068: щелчок по «MAIN MENU - F10» — меню с курсором на «Main menu»; Enter — в главное меню */
    bn_menu_open(&g_m);
    bn_menu_select_main_menu(&g_m);
    BN_CHECK_EQ_I64(g_m.sel, 0);
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_MAIN_MENU);
    /* DEVLOG #069: в браузере в меню редактора — «Fullscreen» (полный экран страницы), «Quit» нет */
    g_m.env.web = 1;
    bn_menu_open(&g_m);
    BN_CHECK_EQ_I64(bn_menu_count(&g_m), 5);
    BN_CHECK_EQ_I64(find("Quit"), -1);
    BN_CHECK_EQ_I64(find("Fullscreen"), find("Controls") + 1);
    select_item("Fullscreen");
    BN_CHECK_EQ_I64(key(BN_K_ENTER).cmd, BN_MCMD_FULLSCREEN);
    BN_CHECK(bn_menu_is_open(&g_m));
    bn_menu_close(&g_m);
    g_m.env.web = 0;
    g_m.env.editor = 0;
}

int main(void)
{
    test_main();
    test_title();
    test_slots();
    test_settings();
    test_controls();
    test_captions();
    printf("menu: frames fold FNV=0x%016llx\n", (unsigned long long)g_fold);
    BN_CHECK_EQ_U64(g_fold, BN_MENU_FNV);
    BN_TEST_MAIN_END();
}
