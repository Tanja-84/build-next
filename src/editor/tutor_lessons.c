/*
 * tutor_lessons.c — курс «Мастерской» (M14, ADR-0022): уроки, стартовые карты, проверки шагов, показы.
 *
 * Карты уроков строятся операциями ядра редактора (как у пользователя), потом история отмены очищается.
 * Проверки смотрят на карту и состояние редактора, сравнивая с картой на начало шага (t->base): важен
 * результат, а не то, какими клавишами он получен. Показ — журнал редактора (bn_edui.h): координаты — карты
 * урока, после показа карта и вид возвращаются как были. Тексты свои (ADR-0001).
 */
#include "tutor_internal.h"
#include "world/bn_geom.h"
#include "world/bn_pics.h"
#include "world/bn_portal.h"
#include <stdio.h>
#include <string.h>

/* ---- стартовые карты ---- */

#define EYE 6144                         /* старт игрока — на высоте глаз над полом */

static int32_t room(bn_tutor *t, bn_coord x0, bn_coord y0, bn_coord x1, bn_coord y1, bn_coord fz, bn_coord cz,
                    int32_t wallpic, int32_t floorpic, int32_t ceilpic)
{
    const bn_point p[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    int32_t s = -1;
    if (bn_edit_add_sector(t->ed, p, 4, &s) || s < 0) return -1;
    if (bn_edit_set(t->ed, BN_EK_SECTOR, s, BN_EF_S_CEILZ, cz) || bn_edit_set(t->ed, BN_EK_SECTOR, s, BN_EF_S_FLOORZ, fz) ||
        bn_edit_set(t->ed, BN_EK_SECTOR, s, BN_EF_S_FLOORPIC, floorpic) || bn_edit_set(t->ed, BN_EK_SECTOR, s, BN_EF_S_CEILPIC, ceilpic))
        return -1;
    const bn_sector *sec = &t->w->sectors[s];
    for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum; ++i)
        if (bn_edit_set(t->ed, BN_EK_WALL, i, BN_EF_W_PICNUM, wallpic)) return -1;
    return s;
}

static int start_at(bn_tutor *t, bn_coord x, bn_coord y, bn_coord floorz, int32_t ang)
{
    return bn_edit_set_start(t->ed, x, y, floorz - EYE, ang);
}

static int setup_tour(bn_tutor *t)                /* урок 1: две комнаты, колонна, предметы */
{
    if (room(t, 0, 0, 2048, 2048, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0 ||
        room(t, 2048, 0, 4096, 2048, 0, -16384, BN_PIC_CONCRETE, BN_PIC_PLANKS, BN_PIC_CEIL_PANEL) != 1) return -1;
    const bn_point col[4] = { { 896, 896 }, { 1152, 896 }, { 1152, 1152 }, { 896, 1152 } };
    int32_t c = -1, sp = -1;
    if (bn_edit_add_sector(t->ed, col, 4, &c) || bn_edit_delete_sector(t->ed, c)) return -1;
    if (bn_edit_add_sprite(t->ed, 3072, 512, BN_PIC_LAMP, &sp) || bn_edit_add_sprite(t->ed, 3500, 1500, BN_PIC_BARREL, &sp)) return -1;
    return start_at(t, 512, 1024, 0, 0);
}

static int setup_room(bn_tutor *t)                /* урок 3: одна комната, все стены кирпич */
{
    if (room(t, 0, 0, 3072, 2048, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0) return -1;
    return start_at(t, 1536, 1024, 0, 0);
}

static int setup_one(bn_tutor *t)                 /* урок 4: комната A */
{
    if (room(t, 0, 0, 2048, 2048, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0) return -1;
    return start_at(t, 1024, 1024, 0, 0);
}

static int setup_two(bn_tutor *t)                 /* урок 5: две комнаты и бочка */
{
    if (room(t, 0, 0, 2048, 2048, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0 ||
        room(t, 2048, 0, 4096, 2048, 0, -16384, BN_PIC_METAL, BN_PIC_CONCRETE, BN_PIC_CEIL_PANEL) != 1) return -1;
    int32_t sp = -1;
    if (bn_edit_add_sprite(t->ed, 1024, 512, BN_PIC_BARREL, &sp)) return -1;
    return start_at(t, 512, 1536, 0, 0);
}

static int setup_slope(bn_tutor *t)               /* урок 6: A (пол 0) — коридор — B (пол −4096) */
{
    if (room(t, 0, 0, 2048, 1024, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0 ||
        room(t, 2048, 0, 4096, 1024, 0, -16384, BN_PIC_CONCRETE, BN_PIC_PLANKS, BN_PIC_CEIL_PANEL) != 1 ||
        room(t, 4096, 0, 6144, 1024, -4096, -20480, BN_PIC_METAL, BN_PIC_CONCRETE, BN_PIC_CEIL_PANEL) != 2) return -1;
    return start_at(t, 512, 512, 0, 0);
}

static int setup_hall(bn_tutor *t)                /* урок 7: большой зал */
{
    if (room(t, 0, 0, 4096, 4096, 0, -16384, BN_PIC_CONCRETE, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0) return -1;
    return start_at(t, 2048, 3072, 0, 1536);
}

static int setup_far(bn_tutor *t)                 /* урок 8: две далёкие комнаты */
{
    if (room(t, 0, 0, 2048, 1024, 0, -16384, BN_PIC_BRICK, BN_PIC_FLOOR_TILE, BN_PIC_CEIL_PANEL) != 0 ||
        room(t, 6144, 0, 7168, 1024, 0, -16384, BN_PIC_METAL, BN_PIC_CONCRETE, BN_PIC_CEIL_PANEL) != 1) return -1;
    return start_at(t, 512, 512, 0, 0);
}

/* ---- общие проверки ---- */

static bn_edui_state state(bn_tutor *t) { bn_edui_state s; bn_edui_get_state(t->ui, &s); return s; }
static int in_3d(bn_tutor *t) { return bn_edui_mode(t->ui) == BN_UI_MODE_3D; }
static int in_2d(bn_tutor *t) { return bn_edui_mode(t->ui) == BN_UI_MODE_2D; }
static int played(bn_tutor *t) { return (t->flags & BN_TUTOR_PLAYED) != 0; }
static int32_t nmin(int32_t a, int32_t b) { return a < b ? a : b; }

static int32_t max_new_walls(bn_tutor *t)        /* наибольший внешний контур среди новых секторов */
{
    int32_t best = 0;
    for (int32_t s = t->base->numsectors; s < t->w->numsectors; ++s) {
        const int32_t n = tut_outer_walls(t->w, s);
        if (n > best) best = n;
    }
    return best;
}

static int32_t live_drawing(bn_tutor *t, char lines[][TUT_LIVE_LEN], uint8_t *ok, int32_t max, int32_t need)
{
    int32_t n = 0;
    const int32_t d = bn_edui_draw_points(t->ui), m = max_new_walls(t);
    if (n < max && d > 0) { snprintf(lines[n], TUT_LIVE_LEN, "углов в контуре: %d (замкнуть — ПРОБЕЛ в первом)", (int)d); ok[n++] = 0; }
    if (n < max) { snprintf(lines[n], TUT_LIVE_LEN, "новая комната: %d угл. из %d", (int)m, (int)need); ok[n++] = (uint8_t)(m >= need); }
    return n;
}

/* ---- урок 1: осмотримся ---- */

static int ck_zoom(bn_tutor *t)
{
    const int64_t s = state(t).view_scale_q16, s0 = t->st0.view_scale_q16;
    return in_2d(t) && (s * 2 >= s0 * 3 || s * 3 <= s0 * 2);
}
static int ck_pan(bn_tutor *t)
{
    const bn_edui_state s = state(t);
    const int64_t d = (int64_t)32 * 65536 / (s.view_scale_q16 > 0 ? s.view_scale_q16 : 1);
    const int64_t dx = (int64_t)s.view_cx - t->st0.view_cx, dy = (int64_t)s.view_cy - t->st0.view_cy;
    return in_2d(t) && s.view_scale_q16 == t->st0.view_scale_q16 && (dx > d || dx < -d || dy > d || dy < -d);
}
static int ck_3d(bn_tutor *t) { return in_3d(t); }
static int ck_fly(bn_tutor *t) { const bn_edui_state s = state(t); return in_3d(t) && s.cam.sector >= 0 && s.cam.x > 2048 + 256; }
static int ck_2d(bn_tutor *t) { return in_2d(t); }
static int ck_help(bn_tutor *t) { return t->help_seen && !bn_edui_help_open(t->ui); }

static const tut_step k_tour[] = {
    { "Вид сверху",
      "Это редактор карт, вид сверху (2D). Белые линии — стены, красные — проходы между комнатами, точки — предметы. "
      "Покрутите колесо мыши или нажимайте + и −: вид приблизится и отдалится.",
      ck_zoom, NULL, "key PLUS\nwait 25\nkey PLUS\nwait 25\nkey MINUS\nwait 25\nkey PLUS\nwait 20", TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Сдвиг вида",
      "Стрелки сдвигают вид, Home — снова вся карта на экране. Сдвиньте вид стрелками.",
      ck_pan, NULL, "key RIGHT\nwait 20\nkey RIGHT\nwait 20\nkey LEFT\nwait 20\nkey DOWN\nwait 20", TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Войти в комнату",
      "Наведите курсор мыши на левую комнату (метка) и нажмите Enter — вы окажетесь внутри, это вид 3D.",
      ck_3d, NULL, "ptr 1024 1500\nwait 30\nkey ENTER\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {1024}, {1500} },
    { "Полёт",
      "W A S D — лететь, стрелки — поворот, E и Q — вверх и вниз, Shift — быстрее. Обзор — двигайте мышь с "
      "зажатой правой кнопкой. Перелетите в правую комнату сквозь проход.",
      ck_fly, NULL,
      "look 700 1500 -8192 0 0\nwait 20\nlook 1100 1500 -8192 0 0\nwait 6\nlook 1500 1500 -8192 0 0\nwait 6\nlook 1900 1500 -8192 0 0\n"
      "wait 6\nlook 2300 1500 -8192 0 0\nwait 6\nlook 2700 1500 -8192 0 0\nwait 6\nlook 2700 1500 -8192 1800 0\nwait 30",
      TD_3D, 1024, 1500, TM_NONE, 0, {0}, {0} },
    { "Назад в 2D",
      "Enter — обратно в вид сверху. Курсор встанет там, где вы были.",
      ck_2d, NULL, "key ENTER\nwait 30", TD_3D, 1024, 1500, TM_NONE, 0, {0}, {0} },
    { "Подсказка",
      "F1 — все клавиши редактора на одном экране. Откройте подсказку, прочитайте и закройте её (F1 ещё раз).",
      ck_help, NULL, "key F1\nwait 120\nkey F1\nwait 20", TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 2: первая комната ---- */

static int ck_room(bn_tutor *t) { return t->w->numsectors > t->base->numsectors && max_new_walls(t) >= 3; }
static int32_t lv_room(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max) { return live_drawing(t, l, ok, max, 4); }
static int ck_undo_redo(bn_tutor *t)
{
    return t->undo_min < t->undo0 && bn_edit_undo_count(t->ed) >= t->undo0 && t->w->numsectors >= 1;
}
static int32_t lv_undo(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max)
{
    if (max < 2) return 0;
    snprintf(l[0], TUT_LIVE_LEN, "отменено (Ctrl+Z)");
    ok[0] = (uint8_t)(t->undo_min < t->undo0);
    snprintf(l[1], TUT_LIVE_LEN, "возвращено (Ctrl+Y)");
    ok[1] = (uint8_t)(ok[0] && bn_edit_undo_count(t->ed) >= t->undo0);
    return 2;
}
static int ck_inside(bn_tutor *t) { return in_3d(t) && state(t).cam.sector >= 0; }
static int ck_ceil_up(bn_tutor *t)
{
    for (int32_t s = 0; s < nmin(t->w->numsectors, t->base->numsectors); ++s)
        if ((int64_t)t->w->sectors[s].ceiling.z <= (int64_t)t->base->sectors[s].ceiling.z - 2048) return 1;
    return 0;
}
static int ck_floor_down(bn_tutor *t)
{
    for (int32_t s = 0; s < nmin(t->w->numsectors, t->base->numsectors); ++s)
        if ((int64_t)t->w->sectors[s].floor.z >= (int64_t)t->base->sectors[s].floor.z + 512) return 1;
    return 0;
}
static int ck_l_room(bn_tutor *t) { return t->w->numsectors > t->base->numsectors && max_new_walls(t) >= 6; }
static int32_t lv_l_room(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max) { return live_drawing(t, l, ok, max, 6); }

static const tut_step k_first[] = {
    { "Четыре угла",
      "Нарисуем комнату. Углы ставит ПРОБЕЛ, курсор прилипает к сетке. Поставьте углы на мигающие метки по порядку, "
      "а последний ПРОБЕЛ — снова в первом углу: контур замкнётся и станет комнатой. Ошиблись — Backspace.",
      ck_room, lv_room,
      "ptr 0 0\nwait 30\nkey SPACE\nwait 15\nptr 2048 0\nwait 30\nkey SPACE\nwait 15\nptr 2048 2048\nwait 30\nkey SPACE\nwait 15\n"
      "ptr 0 2048\nwait 30\nkey SPACE\nwait 15\nptr 0 0\nwait 30\nkey SPACE\nwait 30",
      TD_2D, 0, 0, TM_POINTS, 4, {0, 2048, 2048, 0}, {0, 0, 2048, 2048} },
    { "Отмена и возврат",
      "Любое действие можно отменить: Ctrl+Z. Вернуть отменённое — Ctrl+Y. Отмените комнату и верните её.",
      ck_undo_redo, lv_undo, "key Z ctrl\nwait 45\nkey Y ctrl\nwait 30", TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Загляните внутрь",
      "Наведите курсор в комнату и нажмите Enter.",
      ck_inside, NULL, "ptr 1024 1024\nwait 30\nkey ENTER\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {1024}, {1024} },
    { "Выше потолок",
      "Поднимите взгляд: зажмите правую кнопку мыши и ведите мышь вверх. Когда крестик на потолке, нажмите PgUp "
      "два раза — потолок поднимется.",
      ck_ceil_up, NULL, "look 1024 1024 -8192 0 200\nwait 40\nkey PGUP\nwait 25\nkey PGUP\nwait 30", TD_3D, 1024, 1024, TM_NONE, 0, {0}, {0} },
    { "Ниже пол",
      "Теперь пол: крестик на пол и PgDn — пол опустится (Ctrl+PgDn — мелкий шаг).",
      ck_floor_down, NULL, "look 1024 1024 -8192 0 -200\nwait 40\nkey PGDN\nwait 30", TD_3D, 1024, 1024, TM_NONE, 0, {0}, {0} },
    { "Сами: комната буквой Г",
      "Задание. Вернитесь в 2D (Enter) и нарисуйте ещё одну комнату — в форме буквы Г, с шестью углами. Если она "
      "коснётся первой, общая стена станет проходом.",
      ck_l_room, lv_l_room,
      "ptr 3072 0\nwait 20\nkey SPACE\nwait 10\nptr 5120 0\nwait 20\nkey SPACE\nwait 10\nptr 5120 1024\nwait 20\nkey SPACE\nwait 10\n"
      "ptr 4096 1024\nwait 20\nkey SPACE\nwait 10\nptr 4096 2048\nwait 20\nkey SPACE\nwait 10\nptr 3072 2048\nwait 20\nkey SPACE\n"
      "wait 10\nptr 3072 0\nwait 20\nkey SPACE\nwait 30",
      TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 3: краски и свет ---- */

static int ck_wall_tex(bn_tutor *t)
{
    for (int32_t i = 0; i < nmin(t->w->numwalls, t->base->numwalls); ++i)
        if (t->w->walls[i].picnum != t->base->walls[i].picnum) return 1;
    return 0;
}
static int32_t painted(bn_tutor *t)
{
    const int32_t b = bn_edui_brush(t->ui);
    int32_t n = 0;
    for (int32_t i = 0; b >= 0 && i < nmin(t->w->numwalls, t->base->numwalls); ++i)
        n += t->w->walls[i].picnum == b && t->base->walls[i].picnum != b;
    return n;
}
static int ck_brush(bn_tutor *t) { return painted(t) >= 2; }
static int32_t lv_brush(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max)
{
    if (max < 1) return 0;
    const int32_t n = painted(t);
    snprintf(l[0], TUT_LIVE_LEN, "покрашено стен кистью: %d из 2", (int)nmin(n, 2));
    ok[0] = (uint8_t)(n >= 2);
    return 1;
}
static int ck_floor_tex(bn_tutor *t)
{
    for (int32_t s = 0; s < nmin(t->w->numsectors, t->base->numsectors); ++s)
        if (t->w->sectors[s].floor.picnum != t->base->sectors[s].floor.picnum) return 1;
    return 0;
}
static int ck_eyedrop(bn_tutor *t)
{
    for (int32_t i = 0; i < nmin(t->w->numwalls, t->base->numwalls); ++i) {
        if (t->w->walls[i].picnum == t->base->walls[i].picnum) continue;
        for (int32_t s = 0; s < t->w->numsectors; ++s)
            if (t->w->walls[i].picnum == t->w->sectors[s].floor.picnum) return 1;
    }
    return 0;
}
static int ck_shade(bn_tutor *t)
{
    for (int32_t i = 0; i < nmin(t->w->numwalls, t->base->numwalls); ++i)
        if (t->w->walls[i].shade >= t->base->walls[i].shade + 4) return 1;
    return 0;
}
static int ck_repeat(bn_tutor *t)
{
    for (int32_t i = 0; i < nmin(t->w->numwalls, t->base->numwalls); ++i) {
        const bn_wall *a = &t->w->walls[i], *b = &t->base->walls[i];
        if (a->xrepeat != b->xrepeat || a->yrepeat != b->yrepeat || a->xpan != b->xpan || a->ypan != b->ypan) return 1;
    }
    return 0;
}

static const tut_step k_paint[] = {
    { "Текстура стены",
      "Enter — в 3D. Наведите крестик на стену и нажмите V: откроется набор всех текстур игры. Выберите стрелками "
      "или мышью и нажмите Enter (или щёлкните по картинке).",
      ck_wall_tex, NULL, "look 1536 1024 -8192 0 0\nwait 30\nkey V\nwait 45\nkey RIGHT\nwait 12\nkey RIGHT\nwait 12\nkey RIGHT\nwait 25\nkey ENTER\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
    { "Кисть",
      "Выбранная текстура теперь в кисти. Щёлкайте левой кнопкой мыши по другим стенам — они окрасятся так же. "
      "Покрасьте ещё две стены.",
      ck_brush, lv_brush,
      "look 1536 1024 -8192 512 0\nwait 30\nbtn 1 1\nbtn 1 0\nwait 30\nlook 1536 1024 -8192 1024 0\nwait 30\nbtn 1 1\nbtn 1 0\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
    { "Пол",
      "Так же для пола: крестик на пол, V, выберите плитку и Enter.",
      ck_floor_tex, NULL, "look 1536 1024 -8192 0 -200\nwait 30\nkey V\nwait 40\nkey DOWN\nwait 15\nkey ENTER\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
    { "Пипетка",
      "G — пипетка: берёт текстуру под прицелом в кисть. Наведитесь на пол, нажмите G и покрасьте этой текстурой "
      "стену (левая кнопка).",
      ck_eyedrop, NULL, "look 1536 1024 -8192 0 -200\nwait 30\nkey G\nwait 25\nlook 1536 1024 -8192 1536 0\nwait 30\nbtn 1 1\nbtn 1 0\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
    { "Свет и тень",
      "+ и − делают поверхность под прицелом светлее и темнее. Сделайте стену заметно темнее: − несколько раз.",
      ck_shade, NULL, "look 1536 1024 -8192 0 0\nwait 25\nkey MINUS\nwait 10\nkey MINUS\nwait 10\nkey MINUS\nwait 10\nkey MINUS\nwait 10\nkey MINUS\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
    { "Сдвиг и размер",
      "[ и ] сдвигают текстуру по стене, ; и ' меняют её размер (с Shift — по вертикали). Измените текстуру на стене.",
      ck_repeat, NULL, "look 1536 1024 -8192 0 0\nwait 25\nkey QUOTE\nwait 15\nkey QUOTE\nwait 15\nkey RBRACKET\nwait 15\nkey RBRACKET\nwait 30",
      TD_3D, 1536, 1024, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 4: комнаты и проходы ---- */

static int ck_neighbor(bn_tutor *t) { return t->w->numsectors >= 2 && tut_links(t->w) > tut_links(t->base); }
static int ck_step_down(bn_tutor *t)
{
    for (int32_t i = 0; i < t->w->numwalls; ++i) {
        const int32_t o = t->w->walls[i].nextsector, s = t->w->wall_sect[i];
        if (o < 0 || s < 0) continue;
        const int64_t d = (int64_t)t->w->sectors[o].floor.z - t->w->sectors[s].floor.z;
        if (d >= 512) return 1;
    }
    return 0;
}
static int ck_bend(bn_tutor *t) { return tut_new_vertex_off_walls(t->w, t->base); }
static int ck_column(bn_tutor *t)
{
    for (int32_t s = 0; s < t->w->numsectors; ++s) {
        if (tut_loops(t->w, s) < 2) continue;
        const int32_t outer = tut_outer_walls(t->w, s);
        const bn_sector *sec = &t->w->sectors[s];
        for (int32_t i = sec->wallptr + outer; i < sec->wallptr + sec->wallnum; ++i)
            if (t->w->walls[i].nextwall < 0) return 1;      /* остров без соседа — колонна */
    }
    return 0;
}
static int ck_split(bn_tutor *t) { return t->w->numsectors > t->base->numsectors; }
static int ck_chain(bn_tutor *t) { return tut_chain_down(t->w, 256) >= 3; }
static int32_t lv_chain(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max)
{
    if (max < 1) return 0;
    const int32_t n = tut_chain_down(t->w, 256);
    snprintf(l[0], TUT_LIVE_LEN, "комнат в цепочке ступенек: %d из 3", (int)nmin(n, 3));
    ok[0] = (uint8_t)(n >= 3);
    return 1;
}

static const tut_step k_rooms[] = {
    { "Соседняя комната",
      "Нарисуйте справа вторую комнату по меткам. Её левая стена совпадёт с правой стеной первой — общая стена станет "
      "проходом (красная линия).",
      ck_neighbor, NULL,
      "ptr 2048 0\nwait 25\nkey SPACE\nwait 10\nptr 4096 0\nwait 25\nkey SPACE\nwait 10\nptr 4096 2048\nwait 25\nkey SPACE\nwait 10\n"
      "ptr 2048 2048\nwait 25\nkey SPACE\nwait 10\nptr 2048 0\nwait 25\nkey SPACE\nwait 30",
      TD_2D, 0, 0, TM_POINTS, 4, {2048, 4096, 4096, 2048}, {0, 0, 2048, 2048} },
    { "Ступенька",
      "Enter — в 3D. Опустите пол одной из комнат: крестик на её пол, PgDn. Получится ступенька.",
      ck_step_down, NULL, "look 3072 1024 -8192 0 -200\nwait 30\nkey PGDN\nwait 30", TD_3D, 3072, 1024, TM_NONE, 0, {0}, {0} },
    { "Новый угол",
      "В 2D наведите курсор на стену (подсветится) и нажмите Insert — на стене появится угол. Потяните его мышью с "
      "зажатой левой кнопкой — стена изогнётся.",
      ck_bend, NULL, "ptr 1024 0\nwait 25\nkey INSERT\nwait 25\nbtn 1 1\nptr 1024 -256\nwait 10\nptr 1024 -512\nwait 10\nbtn 1 0\nwait 30",
      TD_2D, 0, 0, TM_SEGMENTS, 2, {0, 2048}, {0, 0} },
    { "Колонна",
      "Нарисуйте маленький квадрат внутри комнаты — это внутренний сектор. Наведите курсор в квадрат и нажмите "
      "Ctrl+Delete: сектор исчезнет, а на его месте останется колонна.",
      ck_column, NULL,
      "ptr 768 768\nwait 20\nkey SPACE\nwait 10\nptr 1280 768\nwait 20\nkey SPACE\nwait 10\nptr 1280 1280\nwait 20\nkey SPACE\nwait 10\n"
      "ptr 768 1280\nwait 20\nkey SPACE\nwait 10\nptr 768 768\nwait 20\nkey SPACE\nwait 30\nptr 1024 1024\nwait 20\nkey DELETE ctrl\nwait 30",
      TD_2D, 0, 0, TM_POINTS, 4, {768, 1280, 1280, 768}, {768, 768, 1280, 1280} },
    { "Разрез",
      "Комнату можно разрезать: ПРОБЕЛ в углу комнаты, потом (по желанию) ПРОБЕЛ в точках внутри и ПРОБЕЛ в другом "
      "углу той же комнаты — из одной станет две.",
      ck_split, NULL,
      "ptr 2048 2048\nwait 20\nkey SPACE\nwait 10\nptr 1536 1536\nwait 20\nkey SPACE\nwait 10\nptr 1536 512\nwait 20\nkey SPACE\nwait 10\n"
      "ptr 2048 0\nwait 20\nkey SPACE\nwait 30",
      TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Сами: анфилада",
      "Задание: цепочка из трёх комнат подряд, каждая следующая — на ступеньку ниже предыдущей (PgDn в 3D). Можно "
      "дорисовать новые или использовать те, что есть.",
      ck_chain, lv_chain,
      "look 1600 1024 -2048 0 -200\nwait 30\nkey PGDN\nwait 25\nlook 3072 1024 -8192 0 -200\nwait 30\nkey PGDN\nwait 30",
      TD_3D, 1792, 1024, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 5: предметы и игра ---- */

static int ck_sprite(bn_tutor *t) { return t->w->sprites_used > t->base->sprites_used; }
static int sprite_changed(bn_tutor *t, int what)
{
    for (int32_t i = 0; i < BN_MAXSPRITES; ++i) {
        if (!bn_sprite_is_used(t->w, i) || !bn_sprite_is_used(t->base, i)) continue;
        const bn_sprite *a = &t->w->sprites[i], *b = &t->base->sprites[i];
        if (what == 0 && a->picnum != b->picnum) return 1;
        if (what == 1 && (a->x != b->x || a->y != b->y)) return 1;
    }
    return 0;
}
static int ck_sprite_pic(bn_tutor *t) { return sprite_changed(t, 0); }
static int ck_sprite_move(bn_tutor *t) { return sprite_changed(t, 1); }
static int ck_start_b(bn_tutor *t)
{
    const bn_world *w = t->w;
    return (w->start.x != t->base->start.x || w->start.y != t->base->start.y) && w->start.sector >= 0 && w->start.x > 2048;
}
static int ck_played(bn_tutor *t) { return played(t); }

static const tut_step k_things[] = {
    { "Предмет",
      "В 2D нажмите S — в точке курсора появится предмет (спрайт). Он показан точкой.",
      ck_sprite, NULL, "ptr 1536 1536\nwait 25\nkey S\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {1536}, {1536} },
    { "Какой предмет",
      "Наведите курсор на предмет (точку) и нажмите V — выберите в наборе врага, аптечку или оружие. Враги в игре "
      "оживут, предметы можно будет подобрать.",
      ck_sprite_pic, NULL, "ptr 1024 512\nwait 25\nkey V\nwait 40\nkey RIGHT\nwait 15\nkey ENTER\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {1024}, {512} },
    { "Переставить",
      "Предмет можно перетащить: наведите курсор и тяните с зажатой левой кнопкой.",
      ck_sprite_move, NULL, "ptr 1024 512\nwait 20\nbtn 1 1\nptr 1300 700\nwait 10\nptr 1600 900\nwait 10\nbtn 1 0\nwait 30",
      TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Старт игрока",
      "P — старт игрока в точке курсора. Поставьте старт в правой комнате (метка).",
      ck_start_b, NULL, "ptr 3072 1024\nwait 25\nkey P\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {3072}, {1024} },
    { "Сыграть",
      "F9 — сыграть на этой карте, ещё раз F9 — назад в редактор. Попробуйте!",
      ck_played, NULL, NULL, TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 6: ступени и пандусы ---- */

static int ck_axis(bn_tutor *t)
{
    if (t->w->numsectors < 2) return 0;
    const bn_sector *c = &t->w->sectors[1];
    const bn_wall *a = &t->w->walls[c->wallptr], *b = &t->w->walls[a->point2];
    return a->x == 2048 && b->x == 2048;
}
static int ck_ramp(bn_tutor *t) { return t->w->numsectors >= 2 && tut_sloped(&t->w->sectors[1].floor); }
static int ck_tilt(bn_tutor *t)
{
    if (t->w->numsectors < 2 || t->base->numsectors < 2) return 0;
    const bn_plane *a = &t->w->sectors[1].floor, *b = &t->base->sectors[1].floor;
    return (tut_sloped(a) ? a->heinum : 0) != (tut_sloped(b) ? b->heinum : 0);
}
static int32_t steps_between(bn_tutor *t, bn_coord lo, bn_coord hi)
{
    int32_t n = 0;
    for (int32_t s = 0; s < t->w->numsectors; ++s) {
        const bn_plane *f = &t->w->sectors[s].floor;
        n += !tut_sloped(f) && f->z > lo && f->z < hi;
    }
    return n;
}
static int ck_stairs(bn_tutor *t) { return t->w->numsectors >= t->base->numsectors + 2 && steps_between(t, -4096, 0) >= 2; }

static const tut_step k_slopes[] = {
    { "Ось наклона",
      "Коридор посередине соединит комнаты разной высоты: пол правой — на 4096 ниже. Наклон всегда идёт от одной "
      "стены — оси. В 2D наведите курсор в коридор у левой стены (метка) и нажмите H — она станет осью.",
      ck_axis, NULL, "ptr 2200 512\nwait 30\nkey H\nwait 30", TD_2D, 0, 0, TM_SEGMENTS, 2, {2048, 2048}, {0, 1024} },
    { "Пандус",
      "T — пол коридора станет пандусом: у оси — высота пола левой комнаты, у дальнего конца — правой.",
      ck_ramp, NULL, "ptr 3072 512\nwait 20\nkey T\nwait 30", TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Круче или положе",
      "Enter — в 3D, крестик на пол коридора. Home — дальний край выше, End — ниже (с Ctrl — мельче), Shift+Home — "
      "ровно. Измените наклон.",
      ck_tilt, NULL, "look 2300 512 -9000 0 -120\nwait 30\nkey HOME\nwait 25\nkey HOME\nwait 25\nkey END\nwait 30",
      TD_3D, 2300, 512, TM_NONE, 0, {0}, {0} },
    { "Лестница",
      "Теперь лестница: Shift+T (в 2D — курсор в коридоре, в 3D — крестик на его полу). Коридор разделится на "
      "ступени, каждая не выше той, что перешагивает игрок.",
      ck_stairs, NULL, "ptr 3072 512\nwait 25\nkey T shift\nwait 40", TD_2D, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Пройдите",
      "F9 — сыграйте и пройдите по лестнице вниз и обратно вверх. F9 — назад в редактор.",
      ck_played, NULL, NULL, TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 7: этажи ---- */

static int has_above_hall(bn_tutor *t)
{
    for (int32_t a = 1; a < t->w->numsectors; ++a) if (tut_above(t->w, a, 0)) return 1;
    return 0;
}
static int ck_floor_up(bn_tutor *t) { return has_above_hall(t); }
static int ck_closed(bn_tutor *t) { return has_above_hall(t) && t->w->numportals == 0; }
static int ck_well(bn_tutor *t)
{
    if (t->w->numsectors <= t->base->numsectors || tut_loops(t->w, 0) < 2) return 0;
    for (int32_t s = 1; s < t->w->numsectors; ++s)
        if (t->w->sectors[s].floor.z >= -512 && t->w->sectors[s].ceiling.z >= -16384) return 1;
    return 0;
}
static int ck_tall(bn_tutor *t)
{
    for (int32_t s = 0; s < t->w->numsectors; ++s)
        if (t->w->sectors[s].floor.z >= -512 && t->w->sectors[s].ceiling.z <= -24576) return 1;
    return 0;
}
static int ck_upstairs(bn_tutor *t) { return steps_between(t, -16384, 0) >= 4; }
static int32_t lv_upstairs(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max)
{
    if (max < 1) return 0;
    const int32_t n = steps_between(t, -16384, 0);
    snprintf(l[0], TUT_LIVE_LEN, "ступеней между этажами: %d", (int)n);
    ok[0] = (uint8_t)(n >= 4);
    return 1;
}
static int ck_climb(bn_tutor *t) { return played(t) || (in_3d(t) && state(t).cam.z < -16384 - 2048); }

static const tut_step k_floors[] = {
    { "Этаж выше",
      "Enter — в 3D. Посмотрите на потолок зала (правая кнопка мыши) и нажмите X: над залом появится такой же "
      "этаж, связанный проёмом. Можно взлететь в него (E).",
      ck_floor_up, NULL, "look 2048 2048 -8192 0 200\nwait 35\nkey X\nwait 30\nlook 2048 2048 -20000 0 0\nwait 40",
      TD_3D, 2048, 3072, TM_NONE, 0, {0}, {0} },
    { "Закрыть проём",
      "Потолок зала сейчас — сквозной проём. Крестик на проём снизу и Shift+K: проём закроется, наверху останется "
      "отдельный этаж (в 2D его видно по PgUp, PgDn — назад вниз).",
      ck_closed, NULL, "look 2048 2048 -8192 0 200\nwait 30\nkey K shift\nwait 30", TD_3D, 2048, 3072, TM_NONE, 0, {0}, {0} },
    { "Лестничный проём",
      "Enter — в 2D. Теперь этажей два, и в 2D видны оба сразу. PgDn — показывать только нижний (зал), PgUp — "
      "верхний; номер этажа — в строке внизу. На нижнем нарисуйте внутри зала узкий прямоугольник у стены — "
      "будущую лестницу, например по меткам.",
      ck_well, NULL,
      "key PGDN\nwait 30\nptr 512 512\nwait 20\nkey SPACE\nwait 10\nptr 2560 512\nwait 20\nkey SPACE\nwait 10\nptr 2560 1024\nwait 20\nkey SPACE\nwait 10\n"
      "ptr 512 1024\nwait 20\nkey SPACE\nwait 10\nptr 512 512\nwait 20\nkey SPACE\nwait 30",
      TD_2D, 0, 0, TM_POINTS, 4, {512, 2560, 2560, 512}, {512, 512, 1024, 1024} },
    { "Сквозь потолок",
      "Наведите курсор в прямоугольник и нажмите U: он станет высотой в два этажа, а в полу верхнего этажа "
      "появится проём над ним.",
      ck_tall, NULL, "ptr 1536 768\nwait 25\nkey U\nwait 30", TD_2D, 0, 0, TM_POINTS, 1, {1536}, {768} },
    { "Лестница наверх",
      "Курсор у короткой стены прямоугольника, с которой начнётся подъём, — H (ось). Потом Shift+T: лестница на "
      "второй этаж готова.",
      ck_upstairs, lv_upstairs, "ptr 600 768\nwait 25\nkey H\nwait 25\nkey T shift\nwait 40", TD_2D, 0, 0, TM_SEGMENTS, 2, {512, 512}, {512, 1024} },
    { "Подняться",
      "Enter — в 3D и взлетите по лестнице наверх (E), или F9 — пройдите пешком.",
      ck_climb, NULL,
      "look 700 768 -6144 0 -20\nwait 20\nlook 1100 768 -9000 0 -20\nwait 10\nlook 1500 768 -12000 0 -20\nwait 10\nlook 1900 768 -15000 0 -20\n"
      "wait 10\nlook 2300 768 -19000 0 -20\nwait 10\nlook 2400 1600 -22000 512 0\nwait 40",
      TD_3D, 700, 768, TM_NONE, 0, {0}, {0} },
};

/* ---- урок 8: порталы ---- */

static int ck_portal(bn_tutor *t)
{
    for (int32_t i = 0; i < t->w->numwalls; ++i) if (t->w->walls[i].portal >= 0) return 1;
    return 0;
}
static int ck_window(bn_tutor *t)
{
    for (int32_t i = 0; i < t->w->numwalls; ++i) {
        const int32_t p = t->w->walls[i].portal;
        if (p >= 0 && p < t->w->numportals && (t->w->portals[p].flags & BN_PORTAL_BLOCK)) return 1;
    }
    return 0;
}

static const tut_step k_portals[] = {
    { "Две стены — одна дверь",
      "Портал связывает две далёкие стены одной длины: шагнёшь в одну — выйдешь из другой. Наведите курсор на "
      "правую стену левой комнаты, нажмите K, потом на левую стену правой комнаты — снова K.",
      ck_portal, NULL, "ptr 2048 512\nwait 30\nkey K\nwait 30\nptr 6144 512\nwait 30\nkey K\nwait 40", TD_2D, 0, 0, TM_SEGMENTS, 4,
      {2048, 2048, 6144, 6144}, {0, 1024, 0, 1024} },
    { "Пройти насквозь",
      "F9 — сыграйте и шагните в портал: окажетесь в правой комнате. F9 — назад.",
      ck_played, NULL, NULL, TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
    { "Окно",
      "Shift+K на стене-портале — убрать его. Потом K на одной стене и Ctrl+K на другой — окно: видно насквозь, "
      "а пройти нельзя.",
      ck_window, NULL, "ptr 2048 512\nwait 25\nkey K shift\nwait 25\nkey K\nwait 25\nptr 6144 512\nwait 25\nkey K ctrl\nwait 40",
      TD_2D, 0, 0, TM_SEGMENTS, 4, {2048, 2048, 6144, 6144}, {0, 1024, 0, 1024} },
};

/* ---- экзамен ---- */

static int32_t exam_items(bn_tutor *t, char l[][TUT_LIVE_LEN], uint8_t *ok, int32_t max)
{
    const bn_world *w = t->w;
    int32_t n = 0, pics[3] = { -1, -1, -1 }, npics = 0, sprites = 0, slope = 0, steps = 0, upper = 0, portal = 0;
    for (int32_t i = 0; i < w->numwalls && npics < 3; ++i) {
        const int32_t p = w->walls[i].picnum;
        if (p != pics[0] && p != pics[1] && p != pics[2]) pics[npics++] = p;
    }
    for (int32_t s = 0; s < w->numsectors; ++s) slope |= tut_sloped(&w->sectors[s].floor);
    for (int32_t i = 0; i < w->numwalls; ++i) {
        const int32_t o = w->walls[i].nextsector, s = w->wall_sect ? w->wall_sect[i] : -1;
        if (o < 0 || s < 0) continue;
        const int64_t d = (int64_t)w->sectors[o].floor.z - w->sectors[s].floor.z;
        steps += d >= 128 && d <= 1024;
    }
    for (int32_t a = 0; a < w->numsectors && !upper; ++a)
        for (int32_t b = 0; b < w->numsectors && !upper; ++b) upper = tut_above(w, a, b);
    for (int32_t i = 0; i < w->numwalls; ++i) portal |= w->walls[i].portal >= 0;
    for (int32_t s = 0; s < w->numsectors; ++s) portal |= w->sectors[s].floor.portal >= 0;
    for (int32_t i = 0; i < BN_MAXSPRITES; ++i) sprites += bn_sprite_is_used(w, i);
    char msg[8];
    const int good = w->numsectors > 0 && bn_edit_check(w, msg, sizeof msg) == 0;
#define ITEM(cond, ...) do { if (n < max) { snprintf(l[n], TUT_LIVE_LEN, __VA_ARGS__); ok[n] = (uint8_t)((cond) != 0); n++; } } while (0)
    ITEM(w->numsectors >= 5, "комнат 5 или больше (сейчас %d)", (int)w->numsectors);
    ITEM(npics >= 3, "три разные текстуры стен");
    ITEM(slope || steps >= 2, "пандус или лестница (две ступени и больше)");
    ITEM(upper, "второй этаж: комната над комнатой");
    ITEM(portal, "портал, окно или проём между этажами");
    ITEM(sprites >= 3, "три предмета или врага (сейчас %d)", (int)sprites);
    const int moved = w->start.x != t->base->start.x || w->start.y != t->base->start.y;   /* поставлен клавишей P */
    ITEM(w->start.sector >= 0 && w->numsectors > 0 && moved, "старт игрока в комнате (P)");
    ITEM(good, "карта без ошибок (как перед сохранением)");
    ITEM(t->flags_lesson & BN_TUTOR_PLAYED, "сыграно на этой карте (F9)");
#undef ITEM
    return n;
}
static int ck_exam(bn_tutor *t)
{
    char l[TUT_LIVE_MAX][TUT_LIVE_LEN];
    uint8_t ok[TUT_LIVE_MAX];
    const int32_t n = exam_items(t, l, ok, TUT_LIVE_MAX);
    for (int32_t i = 0; i < n; ++i) if (!ok[i]) return 0;
    return n > 0;
}

static const tut_step k_exam[] = {
    { "Свой уровень",
      "Постройте уровень с нуля. Список ниже отмечается сам. Забыли клавишу — F1, урок — F6. Порядок любой.",
      ck_exam, exam_items, NULL, TD_ANY, 0, 0, TM_NONE, 0, {0}, {0} },
};

/* ---- курс ---- */

#define N(a) ((int32_t)(sizeof (a) / sizeof (a)[0]))

const tut_lesson bn_tut_course[] = {
    { "Осмотримся", "вид сверху, 3D, полёт, подсказка",
      "Вы умеете: приближать и сдвигать вид, входить в 3D и летать, звать подсказку F1.",
      setup_tour, { -512, -512, 4608, 2560 }, k_tour, N(k_tour), 0 },
    { "Первая комната", "углы, отмена, высота пола и потолка",
      "Вы умеете: рисовать комнату по углам, отменять и возвращать, поднимать потолок и опускать пол.",
      NULL, { -512, -512, 5632, 2560 }, k_first, N(k_first), 0 },
    { "Краски и свет", "текстуры, кисть, пипетка, тень",
      "Вы умеете: ставить текстуры через прицел, красить кистью, брать пипеткой, менять тень, сдвиг и размер.",
      setup_room, { -512, -512, 3584, 2560 }, k_paint, N(k_paint), 0 },
    { "Комнаты и проходы", "соседи, ступенька, углы, колонна, разрез",
      "Вы умеете: пристраивать комнаты с проходом, делать ступеньку, гнуть стены, ставить колонны и резать комнаты.",
      setup_one, { -1024, -1024, 4608, 2560 }, k_rooms, N(k_rooms), 0 },
    { "Предметы и игра", "предметы, враги, старт, F9",
      "Вы умеете: ставить и менять предметы и врагов, переставлять их, ставить старт и играть на своей карте.",
      setup_two, { -512, -512, 4608, 2560 }, k_things, N(k_things), 0 },
    { "Ступени и пандусы", "ось наклона, пандус, наклон, лестница",
      "Вы умеете: выбирать ось наклона, делать пандус и лестницу между полами разной высоты, менять наклон.",
      setup_slope, { -512, -1024, 6656, 2048 }, k_slopes, N(k_slopes), 0 },
    { "Этажи", "этаж над этажом, проём, лестница наверх",
      "Вы умеете: строить этаж над этажом, закрывать и открывать проёмы, делать лестницу на второй этаж.",
      setup_hall, { -512, -512, 4608, 4608 }, k_floors, N(k_floors), 0 },
    { "Порталы", "дверь между далёкими стенами, окно",
      "Вы умеете: соединять далёкие стены порталом, убирать его и делать окна.",
      setup_far, { -512, -1024, 7680, 2048 }, k_portals, N(k_portals), 0 },
    { "Экзамен", "свой уровень с нуля по списку",
      "Ваш уровень готов: в нём комнаты, этажи, лестницы, порталы и враги. Сохраните его и покажите друзьям!",
      NULL, { -2048, -2048, 8192, 6144 }, k_exam, N(k_exam), 1 },
};
const int32_t bn_tut_ncourse = N(bn_tut_course);
