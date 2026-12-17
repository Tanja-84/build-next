/*
 * test_config.c — настройки игрока и переназначение клавиш (M11.2, src/config).
 *
 * Проверяется:
 *   - имена клавиш: у каждого кода с именем имя ↔ код туда и обратно, без учёта регистра;
 *   - клавиши по умолчанию — прежние (W/↑ вперёд, мышь/Ctrl огонь, F6/F7 — сохранение); с #056 F — пинок, R — перезарядка;
 *   - bn_bind_eval: набор нажатых клавиш → действия; Esc и F11 назначать нельзя;
 *   - файл: умолчания → текст → разбор → тот же текст; CRLF и LF; комментарии; «none»; лишние клавиши;
 *     незнакомые строки сохраняются при записи; плохие значения — предупреждения, остальное читается;
 *   - эталон текста настроек по умолчанию BN_CONFIG_FNV (native = wasm).
 */
#include "bn_test.h"
#include <stdio.h>
#include <string.h>
#include "config/bn_settings.h"
#include "core/bn_hash.h"

#define BN_CONFIG_FNV UINT64_C(0x78368538549c8173)

static int32_t K(const char *name) { return bn_key_by_name(name); }

static void test_key_names(void)
{
    int32_t named = 0;
    for (int32_t k = 1; k < BN_K_COUNT; ++k) {
        const char *n = bn_key_name(k);
        if (n[0] == '?') continue;
        ++named;
        BN_CHECK_EQ_I64(bn_key_by_name(n), k);
    }
    BN_CHECK_EQ_I64(named, 26 + 10 + 24 + 10 + 2 + 3 + 2 + 5 + 2);
    BN_CHECK_EQ_I64(K("mouse1"), BN_K_MOUSE1);
    BN_CHECK_EQ_I64(K("WheelUp"), BN_K_WHEEL_UP);
    BN_CHECK_EQ_I64(K("q"), BN_K_A + 'Q' - 'A');
    BN_CHECK_EQ_I64(K("NOPE"), BN_K_NONE);
    BN_CHECK_EQ_I64(K(""), BN_K_NONE);
}

static void test_defaults_and_eval(void)
{
    bn_bindings b;
    bn_bind_default(&b);
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c) {
        BN_CHECK(b.key[c][0] != 0);                                   /* у каждого действия есть клавиша */
        BN_CHECK_EQ_I64(bn_ctl_by_name(bn_ctl_name(c)), c);
    }
    char t[96];
    bn_bind_keys_text(&b, BN_CTL_FORWARD, t, sizeof t);
    BN_CHECK(strcmp(t, "W, UP") == 0);
    bn_bind_keys_text(&b, BN_CTL_FIRE, t, sizeof t);
    BN_CHECK(strcmp(t, "MOUSE1, CTRL") == 0);
    bn_bind_keys_text(&b, BN_CTL_KICK, t, sizeof t);                 /* DEVLOG #056: пинок и перезарядка */
    BN_CHECK(strcmp(t, "F") == 0);
    bn_bind_keys_text(&b, BN_CTL_WEAPON_RELOAD, t, sizeof t);
    BN_CHECK(strcmp(t, "R") == 0);
    bn_bind_keys_text(&b, BN_CTL_WEAPON_NEXT, t, sizeof t);
    BN_CHECK(strcmp(t, "Q, WHEELUP, WHEELDOWN") == 0);
    BN_CHECK_EQ_I64(b.key[BN_CTL_QUICK_SAVE][0], BN_K_F6);
    BN_CHECK_EQ_I64(b.key[BN_CTL_QUICK_LOAD][0], BN_K_F7);
    BN_CHECK(!bn_bind_conflict(&b, NULL, NULL, NULL));               /* по умолчанию клавиши не делятся */

    uint32_t held[BN_KEYSET_WORDS] = { 0 };
    BN_CHECK_EQ_U64(bn_bind_eval(&b, held), 0);
    bn_keyset_add(held, K("UP"));
    bn_keyset_add(held, K("SHIFT"));
    bn_keyset_add(held, BN_K_WHEEL_DOWN);
    BN_CHECK_EQ_U64(bn_bind_eval(&b, held), BN_CTL_BIT(BN_CTL_FORWARD) | BN_CTL_BIT(BN_CTL_RUN) | BN_CTL_BIT(BN_CTL_WEAPON_NEXT));
    BN_CHECK((bn_bind_eval(&b, held) & ~BN_CTL_GAME_MASK) == 0);

    /* переназначение: огонь — только правая кнопка; F6 → K */
    const int32_t fire[] = { BN_K_MOUSE2 }, save[] = { K("K"), K("K") };
    BN_CHECK(bn_bind_set(&b, BN_CTL_FIRE, fire, 1) == 0);
    BN_CHECK(bn_bind_set(&b, BN_CTL_QUICK_SAVE, save, 2) == 0);     /* повтор отброшен */
    bn_bind_keys_text(&b, BN_CTL_QUICK_SAVE, t, sizeof t);
    BN_CHECK(strcmp(t, "K") == 0);
    memset(held, 0, sizeof held);
    bn_keyset_add(held, BN_K_MOUSE1);
    bn_keyset_add(held, K("K"));
    BN_CHECK_EQ_U64(bn_bind_eval(&b, held), BN_CTL_BIT(BN_CTL_QUICK_SAVE));
    const int32_t esc[] = { BN_K_ESC }, f11[] = { BN_K_F11 }, five[] = { 1, 2, 3, 4, 5 };
    BN_CHECK(bn_bind_set(&b, BN_CTL_JUMP, esc, 1) != 0);
    BN_CHECK(bn_bind_set(&b, BN_CTL_JUMP, f11, 1) != 0);
    BN_CHECK(bn_bind_set(&b, BN_CTL_JUMP, five, 5) != 0);
    BN_CHECK(bn_bind_set(&b, BN_CTL_COUNT, fire, 1) != 0);
    BN_CHECK_EQ_I64(b.key[BN_CTL_JUMP][0], BN_K_SPACE);              /* отказ ничего не меняет */
    const int32_t use_k[] = { K("K") };
    BN_CHECK(bn_bind_set(&b, BN_CTL_USE, use_k, 1) == 0);
    int32_t ck = 0, ca = 0, cb = 0;
    BN_CHECK(bn_bind_conflict(&b, &ck, &ca, &cb));
    BN_CHECK(ck == K("K") && ca == BN_CTL_USE && cb == BN_CTL_QUICK_SAVE);
}

static void write_text(const bn_settings *s, int crlf, bn_wbuf *b)
{
    bn_wbuf_init(b);
    bn_settings_write(s, b, crlf);
    BN_CHECK(!b->failed);
}

static uint64_t g_fold = BN_HASH_INIT;

static void test_file(void)
{
    bn_settings d, s;
    bn_settings_default(&d);
    bn_wbuf t0, t1;
    write_text(&d, 0, &t0);
    g_fold = bn_hash_bytes(g_fold, t0.data, t0.size);
    /* туда и обратно — тот же текст; с CRLF — то же после разбора */
    bn_settings_default(&s);
    char warn[1024];
    BN_CHECK_EQ_I64(bn_settings_parse(&s, (const char *)t0.data, t0.size, warn, sizeof warn), 0);
    write_text(&s, 0, &t1);
    BN_CHECK(t0.size == t1.size && memcmp(t0.data, t1.data, t0.size) == 0);
    bn_wbuf_free(&t1);
    write_text(&d, 1, &t1);
    BN_CHECK(t1.size > t0.size);
    bn_settings_default(&s);
    BN_CHECK_EQ_I64(bn_settings_parse(&s, (const char *)t1.data, t1.size, warn, sizeof warn), 0);
    BN_CHECK(memcmp(&s.bind, &d.bind, sizeof d.bind) == 0);
    bn_wbuf_free(&t1);

    /* правка руками: значения, привязки, ошибки, строки от новой версии */
    static const char edited[] =
        "# my settings\r\n"
        "version = 1\n"
        "  Renderer = TrueColor   # big\n"
        "fps_counter = on\n"
        "fullscreen = yes\r\n"
        "scanlines = maybe\n"
        "bind fire = mouse2, ctrl\n"
        "bind quick_save = K\n"
        "bind quick_load = none\n"
        "bind jump = space, esc\n"
        "bind use = E, R, T, Y, U\n"
        "bind dance = D\n"
        "voice_chat = 1\n"
        "this line has no equals sign\n"
        "bind crouch = C, NOSUCHKEY\n"
        "vsync = 0\n"                               /* M11.4; DEVLOG #051: старое имя fps_limit */
        "fov = 110\n"
        "subtitles = on\n"
        "screen_flashes = off\n"
        "mouse_sensitivity = 999\n"
        "invert_mouse = 1\n"
        "screen_shake = lots\n";
    bn_settings_default(&s);
    const int32_t nw = bn_settings_parse(&s, edited, sizeof edited - 1, warn, sizeof warn);
    printf("settings warnings (%d):\n%s", (int)nw, warn);
    BN_CHECK_EQ_I64(nw, 9);                     /* scanlines, esc, use (5 клавиш), dance, voice_chat, без «=», NOSUCHKEY,
                                                    * mouse_sensitivity вне пределов, screen_shake */
    BN_CHECK(strstr(warn, "mouse_sensitivity = 999 is out of 10-400, using 400") != NULL);
    BN_CHECK(s.fps_limit == 0 && s.fov == 110 && s.subtitles == 1 && s.screen_flashes == 0 && s.mouse_sens == 400 &&
             s.invert_mouse == 1 && s.screen_shake == 1);
    BN_CHECK(strstr(warn, "line 6: scanlines = 'maybe'") != NULL);
    BN_CHECK(strstr(warn, "line 12: unknown action 'dance' (kept)") != NULL);
    BN_CHECK_EQ_I64(s.renderer, BN_RENDER_TRUECOLOR);
    BN_CHECK(s.fps_counter == 1 && s.fullscreen == 1 && s.scanlines == 0);
    char t[96];
    bn_bind_keys_text(&s.bind, BN_CTL_FIRE, t, sizeof t);
    BN_CHECK(strcmp(t, "MOUSE2, CTRL") == 0);
    bn_bind_keys_text(&s.bind, BN_CTL_QUICK_LOAD, t, sizeof t);
    BN_CHECK(strcmp(t, "none") == 0);
    bn_bind_keys_text(&s.bind, BN_CTL_JUMP, t, sizeof t);
    BN_CHECK(strcmp(t, "SPACE") == 0);
    bn_bind_keys_text(&s.bind, BN_CTL_USE, t, sizeof t);
    BN_CHECK(strcmp(t, "E, R, T, Y") == 0);
    bn_bind_keys_text(&s.bind, BN_CTL_CROUCH, t, sizeof t);
    BN_CHECK(strcmp(t, "C") == 0);
    BN_CHECK(strstr(s.extra, "bind dance = D") && strstr(s.extra, "voice_chat = 1"));
    {   /* DEVLOG #056: настройки до пинка — F у огня; F уходит к пинку, конфликта нет. С «bind kick» — как записано */
        static const char old_fire[] = "bind fire = MOUSE1, CTRL, F\n";
        bn_settings o;
        bn_settings_default(&o);
        BN_CHECK_EQ_I64(bn_settings_parse(&o, old_fire, sizeof old_fire - 1, NULL, 0), 0);
        bn_bind_keys_text(&o.bind, BN_CTL_FIRE, t, sizeof t);
        BN_CHECK(strcmp(t, "MOUSE1, CTRL") == 0);
        bn_bind_keys_text(&o.bind, BN_CTL_KICK, t, sizeof t);
        BN_CHECK(strcmp(t, "F") == 0);
        BN_CHECK(!bn_bind_conflict(&o.bind, NULL, NULL, NULL));
        static const char both[] = "bind fire = MOUSE1, F\nbind kick = G\n";
        bn_settings_default(&o);
        bn_settings_parse(&o, both, sizeof both - 1, NULL, 0);
        bn_bind_keys_text(&o.bind, BN_CTL_FIRE, t, sizeof t);
        BN_CHECK(strcmp(t, "MOUSE1, F") == 0);
    }
    /* запись: непонятые строки — в конце, как были; повторный разбор даёт то же */
    write_text(&s, 0, &t1);
    g_fold = bn_hash_bytes(g_fold, t1.data, t1.size);
    BN_CHECK(strstr((const char *)t1.data, "renderer = truecolor") != NULL);
    BN_CHECK(strstr((const char *)t1.data, "# Not understood by this version (kept as is):\nbind dance = D\nvoice_chat = 1\n") != NULL);
    bn_settings s2;
    bn_settings_default(&s2);
    BN_CHECK_EQ_I64(bn_settings_parse(&s2, (const char *)t1.data, t1.size, NULL, 0), 2);   /* dance, voice_chat */
    bn_wbuf t2;
    write_text(&s2, 0, &t2);
    BN_CHECK(t1.size == t2.size && memcmp(t1.data, t2.data, t1.size) == 0);
    /* файл от новой версии */
    bn_settings_default(&s2);
    static const char newer[] = "version = 7\nbind jump = J\n";
    BN_CHECK_EQ_I64(bn_settings_parse(&s2, newer, sizeof newer - 1, warn, sizeof warn), 1);
    BN_CHECK(strstr(warn, "newer version") != NULL);
    BN_CHECK_EQ_I64(s2.bind.key[BN_CTL_JUMP][0], K("J"));
    /* файл M11.2 (без строк M11.4) — у новых настроек умолчания */
    bn_settings_default(&s2);
    static const char old[] = "version = 1\nrenderer = gpu\n";
    BN_CHECK_EQ_I64(bn_settings_parse(&s2, old, sizeof old - 1, warn, sizeof warn), 0);
    BN_CHECK(s2.renderer == BN_RENDER_GPU && s2.fps_limit == 1 && s2.fov == 90 && s2.mouse_sens == 100 &&
             s2.screen_flashes == 1 && s2.screen_shake == 1 && s2.subtitles == 0 && s2.invert_mouse == 0);
    static const char badfov[] = "fov = wide\nfov = 30\n";
    BN_CHECK_EQ_I64(bn_settings_parse(&s2, badfov, sizeof badfov - 1, warn, sizeof warn), 2);
    BN_CHECK_EQ_I64(s2.fov, 60);
    /* пустой файл — умолчания */
    bn_settings_default(&s2);
    BN_CHECK_EQ_I64(bn_settings_parse(&s2, "", 0, warn, sizeof warn), 0);
    BN_CHECK(memcmp(&s2.bind, &d.bind, sizeof d.bind) == 0);
    printf("--- default settings.cfg (%zu bytes) ---\n%.*s---\n", t0.size, (int)t0.size, (const char *)t0.data);
    bn_wbuf_free(&t0);
    bn_wbuf_free(&t1);
    bn_wbuf_free(&t2);
}

int main(void)
{
    test_key_names();
    test_defaults_and_eval();
    test_file();
    printf("config: %d actions, fold FNV=0x%016llx\n", (int)BN_CTL_COUNT, (unsigned long long)g_fold);
    BN_CHECK_EQ_U64(g_fold, BN_CONFIG_FNV);
    BN_TEST_MAIN_END();
}
