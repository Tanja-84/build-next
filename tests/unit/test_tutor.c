/*
 * test_tutor.c — «Мастерская» (M14, ADR-0022): курс проходится «как учеником» — у каждого шага его же показ
 * (F3), сыгранный без отката, засчитывает шаг; шаги без показа (F9, экзамен) — своими действиями. Показ с
 * откатом возвращает карту и вид. Кадры списка уроков и панели шага (эталон native = wasm).
 *
 * Эталоны BN_*_FNV меняются только намеренно и с записью в DEVLOG (CLAUDE.md, п. 7).
 */
#include "bn_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "core/bn_keys.h"
#include "editor/bn_edui.h"
#include "editor/tutor_internal.h"
#include "editor/edui_help_ru.h"
#include "render/sw8/sw8.h"
#include "render/sw8/sw8_pal.h"
#include "render/sw8/sw8_tiles.h"

#define BN_TUTOR_LIST_FNV  UINT64_C(0x4fb0d9d589e17f71)
#define BN_TUTOR_PANEL_FNV UINT64_C(0xfd0092cc2bae0f49)
/* DEVLOG #051: справка F1 по-русски — план (2D) и вид изнутри (3D) */
#define BN_HELP_RU_2D_FNV  UINT64_C(0x8f3faf71881ad8f9)
#define BN_HELP_RU_3D_FNV  UINT64_C(0x1fb725aa85285957)

#define OK_WAIT 60                        /* кадров с запасом: «✓ Готово» держится 50 */

static bn_world *g_w;
static bn_edui  *g_ui;
static bn_tutor *g_t;
static bn_tileset g_ts;

static uint64_t whash(const bn_world *w) { return bn_world_hash(BN_HASH_INIT, w); }

static void frames(int32_t n) { for (int32_t i = 0; i < n; ++i) bn_tutor_frame(g_t); }

/* Журнал по строке, кадр обучения после каждой («wait» — пропуск: шаг не должен уйти посреди действий). */
static int32_t play_lines(const char *text)
{
    int32_t bad = 0;
    char line[256];
    while (*text) {
        size_t k = 0;
        while (text[k] && text[k] != '\n') ++k;
        const size_t m = k < sizeof line - 1 ? k : sizeof line - 1;
        memcpy(line, text, m);
        line[m] = '\0';
        text += k + (text[k] == '\n');
        if (!line[0] || strncmp(line, "wait ", 5) == 0) continue;
        const uint32_t r0 = bn_edui_refusals(g_ui);
        if (bn_edui_play_line(g_ui, line) != 0) { fprintf(stderr, "bad line: %s\n", line); ++bad; }
        if (bn_edui_refusals(g_ui) != r0) fprintf(stderr, "refused: %s: %s\n", line, bn_edit_error(bn_edui_edit(g_ui)));
        bn_tutor_frame(g_t);
    }
    return bad;
}

/* Действия показа шага — как сделал бы ученик (тот же переход 2D ↔ 3D, что у F3). */
static int32_t do_like_demo(const tut_step *st)
{
    char pre[96] = "";
    const int mode = bn_edui_mode(g_ui);
    if (st->demo_mode == TD_3D && mode != BN_UI_MODE_3D) snprintf(pre, sizeof pre, "ptr %d %d\nkey ENTER\n", (int)st->demo_x, (int)st->demo_y);
    else if (st->demo_mode == TD_2D && mode != BN_UI_MODE_2D) snprintf(pre, sizeof pre, "key ENTER\n");
    const int32_t bad = play_lines(pre);                  /* сначала переход: порядок операндов «+» в C не задан */
    return bad + play_lines(st->demo);                    /* (MSVC вычислял правый первым — показ шёл до перехода) */
}

/* Экзамен: свой уровень с нуля — пять комнат и больше, лестница, этаж над комнатой (проём), три текстуры,
 * три предмета, старт. */
static const char k_exam_answer[] =
    /* четыре комнаты в ряд: A, B, C (будущая лестница), D */
    "ptr 0 0\nkey SPACE\nptr 2048 0\nkey SPACE\nptr 2048 2048\nkey SPACE\nptr 0 2048\nkey SPACE\nptr 0 0\nkey SPACE\n"
    "ptr 2048 0\nkey SPACE\nptr 4096 0\nkey SPACE\nptr 4096 2048\nkey SPACE\nptr 2048 2048\nkey SPACE\nptr 2048 0\nkey SPACE\n"
    "ptr 4096 0\nkey SPACE\nptr 6144 0\nkey SPACE\nptr 6144 2048\nkey SPACE\nptr 4096 2048\nkey SPACE\nptr 4096 0\nkey SPACE\n"
    "ptr 6144 0\nkey SPACE\nptr 8192 0\nkey SPACE\nptr 8192 2048\nkey SPACE\nptr 6144 2048\nkey SPACE\nptr 6144 0\nkey SPACE\n"
    /* предметы и старт */
    "ptr 512 512\nkey S\nptr 3072 1536\nkey S\nptr 7168 1024\nkey S\nptr 1024 1024\nkey P\n"
    /* D ниже на 2048 (3D, PgDn), ось у левой стены коридора и лестница */
    "ptr 7168 1024\nkey ENTER\nlook 7168 1024 -8192 0 -200\nkey PGDN\nkey PGDN\nkey ENTER\n"
    "ptr 4200 512\nkey H\nkey T shift\n"
    /* текстуры: две стены другие (3D, набор тайлов), этаж над A (X — с проёмом) */
    "ptr 1024 1024\nkey ENTER\nlook 1024 1024 -8192 0 0\nkey V\nkey RIGHT\nkey ENTER\n"
    "look 1024 1024 -8192 1024 0\nkey V\nkey RIGHT\nkey RIGHT\nkey ENTER\n"
    "look 1024 1024 -8192 0 200\nkey X\nkey ENTER\n";

static void dump_world(void)
{
    for (int32_t s = 0; s < g_w->numsectors; ++s) {
        const bn_sector *sec = &g_w->sectors[s];
        fprintf(stderr, "  sector %d: walls %d loops %d floor %d%s ceil %d portals f%d c%d:", (int)s, (int)sec->wallnum, (int)tut_loops(g_w, s),
                (int)sec->floor.z, tut_sloped(&sec->floor) ? " sloped" : "", (int)sec->ceiling.z, (int)sec->floor.portal, (int)sec->ceiling.portal);
        for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i)
            fprintf(stderr, " (%d,%d)%s", (int)g_w->walls[i].x, (int)g_w->walls[i].y, g_w->walls[i].nextsector >= 0 ? "*" : "");
        fprintf(stderr, "\n");
    }
}

static void run_lesson(int32_t lesson)
{
    const tut_lesson *l = &bn_tut_course[lesson];
    BN_CHECK(bn_tutor_start(g_t, lesson) == 0);
    BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_STEP && bn_tutor_lesson(g_t) == lesson);
    for (int32_t s = 0; s < l->nsteps; ++s) {
        const tut_step *st = &l->steps[s];
        BN_CHECK_EQ_I64(bn_tutor_step(g_t), s);
        bn_tutor_frame(g_t);
        if (bn_tutor_step_ok(g_t)) fprintf(stderr, "lesson %d step %d: done before any action\n", (int)lesson + 1, (int)s + 1);
        BN_CHECK(!bn_tutor_step_ok(g_t));                    /* шаг не засчитан заранее */
        if (st->check == NULL) continue;
        if (l->exam) {
            BN_CHECK(play_lines(k_exam_answer) == 0);
            frames(20);
            BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_STEP);   /* без F9 не сдан */
            bn_tutor_note(g_t, BN_TUTOR_PLAYED);
            frames(20);
            if (bn_tutor_screen(g_t) != BN_TUTOR_DONE) {
                char lines[TUT_LIVE_MAX][TUT_LIVE_LEN];
                uint8_t ok[TUT_LIVE_MAX];
                const int32_t n = st->live(g_t, lines, ok, TUT_LIVE_MAX);
                for (int32_t i = 0; i < n; ++i) fprintf(stderr, "exam: %s %s\n", ok[i] ? "+" : "-", lines[i]);
                dump_world();
            }
            BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_DONE);
            break;
        }
        if (st->demo) BN_CHECK(do_like_demo(st) == 0);
        else bn_tutor_note(g_t, BN_TUTOR_PLAYED);           /* «сыграйте» — F9 */
        bn_tutor_frame(g_t);
        if (!bn_tutor_step_ok(g_t)) {
            fprintf(stderr, "lesson %d step %d \"%s\": not done (%s)\n", (int)lesson + 1, (int)s + 1, st->title, bn_edit_error(bn_edui_edit(g_ui)));
            dump_world();
        }
        BN_CHECK(bn_tutor_step_ok(g_t));
        frames(OK_WAIT);
    }
    BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_DONE);
    BN_CHECK((bn_tutor_done_mask(g_t) >> lesson) & 1u);
}

static void test_course(void)
{
    BN_CHECK(bn_tutor_lessons() >= 9);
    for (int32_t i = 0; i < bn_tutor_lessons(); ++i) {
        BN_CHECK(bn_tutor_steps(i) >= 1 && bn_tutor_lesson_title(i)[0] != '\0');
        BN_CHECK(bn_sw8_text7_unknown(bn_tut_course[i].title) == 0 && bn_sw8_text7_unknown(bn_tut_course[i].intro) == 0 &&
                 bn_sw8_text7_unknown(bn_tut_course[i].learned) == 0);
        for (int32_t s = 0; s < bn_tut_course[i].nsteps; ++s) {
            const tut_step *st = &bn_tut_course[i].steps[s];
            BN_CHECK(st->title && st->text && st->check);
            if (bn_sw8_text7_unknown(st->title) || bn_sw8_text7_unknown(st->text))   /* все символы — со своим глифом */
                fprintf(stderr, "lesson %d step %d: a character without a glyph\n", (int)i + 1, (int)s + 1);
            BN_CHECK(bn_sw8_text7_unknown(st->title) == 0 && bn_sw8_text7_unknown(st->text) == 0);
            BN_CHECK(st->nmark >= 0 && st->nmark <= 8);
        }
    }
    for (int32_t i = 0; i < bn_tutor_lessons(); ++i) run_lesson(i);
    BN_CHECK_EQ_U64(bn_tutor_done_mask(g_t), (1u << bn_tutor_lessons()) - 1u);
}

/* F3: показ играется и откатывается — карта, история и вид как до него, шаг не засчитан. */
static void test_demo_revert(void)
{
    BN_CHECK(bn_tutor_start(g_t, 2) == 0);                 /* «Краски и свет», шаг 1 — показ в 3D */
    frames(2);
    const uint64_t h = whash(g_w);
    const int32_t undo = bn_edit_undo_count(bn_edui_edit(g_ui));
    bn_edui_state s0, s1;
    bn_edui_get_state(g_ui, &s0);
    BN_CHECK(bn_tutor_take_demo(g_t) == NULL);
    BN_CHECK(bn_tutor_key(g_t, BN_K_F3, 0) == 1);
    const char *d = bn_tutor_take_demo(g_t);
    BN_CHECK(d != NULL && bn_tutor_demo_running(g_t));
    BN_CHECK(bn_tutor_take_demo(g_t) == NULL);              /* один раз */
    BN_CHECK(bn_tutor_key(g_t, BN_K_F2, 0) == 1);          /* во время показа клавиши — не редактору */
    if (d) BN_CHECK(play_lines(d) == 0);
    BN_CHECK(whash(g_w) != h);                              /* показ правда покрасил стену */
    BN_CHECK(!bn_tutor_step_ok(g_t));                       /* показ шаг не засчитывает */
    bn_tutor_demo_done(g_t);
    bn_tutor_frame(g_t);
    bn_edui_get_state(g_ui, &s1);
    BN_CHECK(!bn_tutor_demo_running(g_t) && !bn_tutor_step_ok(g_t) && bn_tutor_step(g_t) == 0);
    BN_CHECK_EQ_U64(whash(g_w), h);
    BN_CHECK_EQ_I64(bn_edit_undo_count(bn_edui_edit(g_ui)), undo);
    BN_CHECK(bn_edit_redo_count(bn_edui_edit(g_ui)) == 0);
    BN_CHECK(s1.mode == s0.mode && s1.view_cx == s0.view_cx && s1.view_scale_q16 == s0.view_scale_q16);
    /* Esc посреди показа — откат */
    BN_CHECK(bn_tutor_key(g_t, BN_K_F3, 0) == 1);
    d = bn_tutor_take_demo(g_t);
    if (d) { char part[64]; snprintf(part, sizeof part, "%.40s", d); play_lines(part); }
    bn_tutor_demo_stop(g_t);
    BN_CHECK_EQ_U64(whash(g_w), h);
    BN_CHECK(!bn_tutor_demo_running(g_t) && bn_tutor_step(g_t) == 0);
    /* F2 на невыполненном шаге — «сделать за меня»: показ без отката, потом следующий шаг; Shift+F2 — назад */
    BN_CHECK(bn_tutor_key(g_t, BN_K_F2, 0) == 1 && bn_tutor_step(g_t) == 0);
    d = bn_tutor_take_demo(g_t);
    BN_CHECK(d != NULL);
    if (d) BN_CHECK(play_lines(d) == 0);
    bn_tutor_demo_done(g_t);
    BN_CHECK(bn_tutor_step(g_t) == 1 && whash(g_w) != h && !bn_tutor_demo_running(g_t));
    BN_CHECK(bn_tutor_key(g_t, BN_K_F2, BN_KM_SHIFT) == 1 && bn_tutor_step(g_t) == 0);
    /* F4 — свернуть; F6 — список, Esc — обратно к уроку */
    BN_CHECK(bn_tutor_key(g_t, BN_K_F6, 0) == 1 && bn_tutor_screen(g_t) == BN_TUTOR_LIST);
    BN_CHECK(bn_tutor_key(g_t, BN_K_A, 0) == 1);           /* список открыт — клавиши ему */
    BN_CHECK(bn_tutor_key(g_t, BN_K_ESC, 0) == 1 && bn_tutor_screen(g_t) == BN_TUTOR_STEP && bn_tutor_lesson(g_t) == 2);
    BN_CHECK(bn_tutor_key(g_t, BN_K_A, 0) == 0);           /* обычные клавиши — редактору */
    /* список: ↓ и Enter — следующий урок */
    BN_CHECK(bn_tutor_key(g_t, BN_K_F6, 0) == 1 && bn_tutor_key(g_t, BN_K_DOWN, 0) == 1 && bn_tutor_key(g_t, BN_K_ENTER, 0) == 1);
    BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_STEP && bn_tutor_lesson(g_t) == 3 && bn_tutor_step(g_t) == 0);
    /* экзамен F2 не пропускает */
    BN_CHECK(bn_tutor_start(g_t, bn_tutor_lessons() - 1) == 0);
    BN_CHECK(bn_tutor_key(g_t, BN_K_F2, 0) == 1 && bn_tutor_take_demo(g_t) == NULL);
    frames(20);
    BN_CHECK(bn_tutor_screen(g_t) == BN_TUTOR_STEP && bn_tutor_step(g_t) == 0);
}

static uint64_t frame_hash(const bn_frame8 *f)
{
    uint64_t h = BN_HASH_INIT;
    for (int32_t y = 0; y < f->height; ++y) h = bn_hash_bytes(h, f->pixels + (size_t)y * (size_t)f->pitch, (size_t)f->width);
    return h;
}

static void test_frames(void)
{
    static bn_paldata pd;
    bn_pal_make_base(&pd);
    bn_sw8_renderer *r = bn_sw8_renderer_create(&g_ts, &pd);
    bn_frame8 f;
    f.width = 640;
    f.height = 400;
    f.pitch = 640;
    f.pixels = (uint8_t *)calloc((size_t)f.pitch * (size_t)f.height, 1);
    bn_world *w = bn_world_create();
    bn_edui *ui = w ? bn_edui_create(w, f.width, f.height) : NULL;
    bn_tutor *t = ui ? bn_tutor_create(ui, w) : NULL;
    BN_CHECK(r && f.pixels && t);
    if (r && f.pixels && t) {
        bn_edui_draw(ui, &f, r, &pd);
        bn_tutor_draw(t, &f);
        const uint64_t hl = frame_hash(&f);
        BN_CHECK(bn_tutor_start(t, 1) == 0);                /* «Первая комната», шаг 1: метки углов, панель */
        bn_edui_draw(ui, &f, r, &pd);
        bn_tutor_draw(t, &f);
        const uint64_t hp = frame_hash(&f);
        printf("frames: list FNV=0x%016llx, panel FNV=0x%016llx\n", (unsigned long long)hl, (unsigned long long)hp);
        BN_CHECK(hl != hp);
        BN_CHECK_EQ_U64(hl, BN_TUTOR_LIST_FNV);
        BN_CHECK_EQ_U64(hp, BN_TUTOR_PANEL_FNV);
        /* свёрнутая панель и показ — другие кадры */
        bn_tutor_key(t, BN_K_F4, 0);
        bn_edui_draw(ui, &f, r, &pd);
        bn_tutor_draw(t, &f);
        BN_CHECK(frame_hash(&f) != hp);
        /* DEVLOG #051: F1 — справка по-русски на весь кадр, панель урока её не закрывает; всё помещается */
        bn_tutor_key(t, BN_K_F4, 0);
        bn_ui_event e;
        memset(&e, 0, sizeof e);
        e.type = BN_UI_KEY;
        e.key = BN_K_F1;
        bn_edui_event(ui, &e);
        BN_CHECK(bn_edui_help_open(ui));
        bn_edui_draw(ui, &f, r, &pd);
        bn_tutor_draw(t, &f);
        const uint64_t h2 = frame_hash(&f);
        BN_CHECK_EQ_I64(bn_edhelp_ru_draw(&f, 0, 1), 0);
        BN_CHECK_EQ_I64(bn_edhelp_ru_draw(&f, 1, 1), 0);
        const uint64_t h3 = frame_hash(&f);
        int32_t unknown = 0, long_keys = 0;
        const int32_t rows = bn_edhelp_ru_check(&unknown, &long_keys);
        printf("help (ru): %d rows, unknown glyphs %d, keys wider than the column %d; 2D FNV=0x%016llx, 3D FNV=0x%016llx\n",
               (int)rows, (int)unknown, (int)long_keys, (unsigned long long)h2, (unsigned long long)h3);
        BN_CHECK(rows > 50 && unknown == 0 && long_keys == 0);
        BN_CHECK(h2 != h3 && h2 != hp);
        BN_CHECK_EQ_U64(h2, BN_HELP_RU_2D_FNV);
        BN_CHECK_EQ_U64(h3, BN_HELP_RU_3D_FNV);
        bn_edui_event(ui, &e);
        BN_CHECK(!bn_edui_help_open(ui));
    }
    bn_tutor_destroy(t);
    bn_edui_destroy(ui);
    bn_world_destroy(w);
    free(f.pixels);
    bn_sw8_renderer_destroy(r);
}

/* Шрифт: UTF-8, строчные — как прописные, перенос по словам. */
static void test_font(void)
{
    BN_CHECK(bn_sw8_text7_len("Шаг 1") == 5);
    BN_CHECK(bn_sw8_text7_len("ёЁ—«»") == 5);
    int32_t st[8], ln[8];
    const char *s = "один два три четыре";
    const int32_t n = bn_sw8_wrap7(s, 9, st, ln, 8);
    BN_CHECK(n == 3);
    BN_CHECK(n == 3 && strncmp(s + st[0], "один два", (size_t)ln[0]) == 0 && strncmp(s + st[2], "четыре", (size_t)ln[2]) == 0);
    BN_CHECK(bn_sw8_wrap7("а\nб", 20, st, ln, 8) == 2);
    BN_CHECK(bn_sw8_text7_unknown("Ёлка − «ёж» №5 ✓") == 0 && bn_sw8_text7_unknown("日") == 1);
}

int main(void)
{
    BN_CHECK(bn_tileset_make_test(&g_ts) == 0);
    g_w = bn_world_create();
    g_ui = g_w ? bn_edui_create(g_w, 640, 400) : NULL;
    if (g_ui) bn_edui_set_tiles(g_ui, &g_ts);
    g_t = g_ui ? bn_tutor_create(g_ui, g_w) : NULL;
    BN_CHECK(g_t != NULL);
    if (!g_t) BN_TEST_MAIN_END();
    BN_RUN(test_font);
    BN_RUN(test_course);
    BN_RUN(test_demo_revert);
    BN_RUN(test_frames);
    bn_tutor_destroy(g_t);
    bn_edui_destroy(g_ui);
    bn_world_destroy(g_w);
    BN_TEST_MAIN_END();
}
