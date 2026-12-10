/*
 * edui_help_ru.c — справка редактора по F1 по-русски (DEVLOG #051): в «Мастерской» (ADR-0022) вместо
 * короткого английского списка клавиш — что делает каждая клавиша и что значат слова редактора.
 *
 * Шрифт 5×7 с кириллицей (sw8_font.c). Справка — на весь кадр, в две колонки (кадр редактора 640×400): слева
 * клавиша, справа — что она делает (с переносом по словам); разделы — по задачам. Своя у плана сверху (2D) и у
 * вида изнутри (3D); в конце — клавиши уроков и словарик. Цвета — как у панели урока (читаются и в палитре
 * плана, и в палитре игры). Код целочисленный, без часов (sim_purity): кадр одинаков на native и wasm.
 */
#include "edui_help_ru.h"
#include <stdio.h>
#include <string.h>

#define H_BG    ((uint8_t)1)
#define H_EDGE  ((uint8_t)9)
#define H_TITLE ((uint8_t)190)
#define H_KEY   ((uint8_t)126)
#define H_TEXT  ((uint8_t)15)
#define H_DIM   ((uint8_t)9)

#define KEY_COLS 13                     /* ширина колонки клавиш, символов */

typedef struct { const char *key, *text; } hrow;    /* key == NULL — заголовок раздела */
#define HDR(t) { NULL, t }

static const hrow k_2d[] = {
    HDR("Рисуем комнаты"),
    { "Пробел", "угол новой комнаты; на первом углу — замкнуть; от угла к углу внутри — разрезать" },
    { "Backspace", "убрать последний поставленный угол" },
    { "Esc", "отменить рисование, объединение или портал" },
    { "Левая кнопка", "тащить угол, стену, спрайт или комнату (взять внутри)" },
    { "Insert", "новый угол на стене под курсором" },
    { "Delete", "удалить угол или спрайт под курсором" },
    { "Ctrl+Delete", "удалить комнату под курсором" },
    { "J, потом J", "объединить две соседние комнаты в одну" },
    { "Ctrl+C / V", "копировать комнату / вставить у курсора" },
    HDR("Предметы и свойства"),
    { "S", "поставить спрайт (предмет, врага) — последний тайл" },
    { "P", "старт игрока — здесь; Shift+P — его свойства" },
    { "Tab или E", "свойства (числа) того, что под курсором; Shift+Tab — комнаты" },
    { "V", "текстура для стены, пола или спрайта под курсором (Shift — потолок, маска)" },
    HDR("Этажи, порталы, наклоны"),
    { "PgUp / PgDn", "этаж выше / ниже (остальные бледнее); L — все этажи сразу" },
    { "K, потом K", "портал между глухими стенами одной длины: вошёл в одну — вышел из другой (Ctrl — окно); Shift+K — убрать" },
    { "X", "новый этаж над комнатой, с проёмом (Shift+X — под ней)" },
    { "H", "ось наклона — стена под курсором" },
    { "T", "пандус до соседей; Shift+T — лестница (Ctrl — ступени ниже)" },
    { "U", "комната в два этажа высотой (лестничный пролёт)" },
    HDR("Вид и файл"),
    { "+ − колесо", "крупнее / мельче" },
    { "Стрелки", "сдвинуть план; Home — весь план на экран" },
    { "G", "шаг сетки: 8 … 1024, потом без сетки" },
    { "Enter", "в 3D — посмотреть изнутри" },
    { "F9", "сыграть на этой карте (F9 — назад); F10 — меню" },
    { "Ctrl+Z / Y", "отменить / вернуть" },
    { "Ctrl+S", "сохранить; Ctrl+E — выгрузить файл карты" },
    { NULL, NULL }
};

static const hrow k_3d[] = {
    HDR("Полёт"),
    { "W A S D", "лететь (стрелки — тоже); E / Q — вверх / вниз; Shift — быстрее" },
    { "Правая кнопка", "держать и вести мышь — осмотреться" },
    HDR("Поверхность под прицелом"),
    { "PgUp / PgDn", "поднять / опустить пол или потолок (с Ctrl — мельче шаг)" },
    { "+ / −", "светлее / темнее" },
    { ", / .", "предыдущая / следующая текстура" },
    { "[ / ]", "сдвинуть текстуру (Shift — по вертикали)" },
    { "; / '", "повтор текстуры: реже / чаще" },
    { "F", "отразить" },
    { "B", "сделать непроходимой (стену, спрайт) или снова проходимой" },
    { "M", "маска: стена-решётка или стекло, сквозь неё видно" },
    { "P", "небо вместо пола или потолка" },
    { "R", "вид спрайта: лицом к игроку → на стене → на полу → объёмный" },
    { "/", "выровнять текстуру по соседним стенам" },
    { "Ctrl+C / V", "копировать / вставить вид поверхности" },
    HDR("Текстуры и кисть"),
    { "V", "текстура для поверхности под прицелом (Shift — маска); она же — в кисть" },
    { "Левая кнопка", "покрасить кистью то, что под прицелом" },
    { "G", "пипетка: взять текстуру под прицелом в кисть" },
    HDR("Этажи, порталы, наклоны"),
    { "K, потом K", "портал: стена + стена или пол + потолок (Ctrl — окно, вода); Shift+K — убрать" },
    { "X", "новый этаж над потолком (под полом) под прицелом, с проёмом" },
    { "H", "ось наклона: стена (или ближайшая к прицелу)" },
    { "Home / End", "наклонить пол или потолок (Ctrl — мельче, Shift — снова ровно)" },
    { "T", "пандус к соседям; Shift+T — лестница (Ctrl — ступени ниже)" },
    { "U", "проём на этаж выше" },
    HDR("Прочее"),
    { "Tab", "свойства (числа) того, что под прицелом" },
    { "Enter", "на план (2D); F9 — сыграть" },
    { "Ctrl+Z / Y", "отменить / вернуть" },
    { NULL, NULL }
};

static const hrow k_tutor[] = {
    HDR("Уроки Мастерской"),
    { "F2", "дальше (не выходит — сделаю шаг за вас); Shift+F2 — назад" },
    { "F3", "показать, как сделать этот шаг" },
    { "F4 / F6", "свернуть панель урока / список уроков" },
    { NULL, NULL }
};

static const hrow k_words[] = {
    HDR("Словарик"),
    { "Сектор", "комната: многоугольник со своим полом и потолком" },
    { "Стена", "сторона сектора; общая стена двух секторов — проход" },
    { "Спрайт", "предмет, враг, лампа, дерево, плакат" },
    { "Тайл", "картинка: текстура стены, пола, потолка или спрайта" },
    { "Портал", "проход в другое место карты: окно, этаж, «будка больше внутри»" },
    { "Этаж", "комнаты одна над другой; план показывает по этажу" },
    { NULL, NULL }
};

/* Одна запись справки, разложенная по строкам. */
typedef struct { const hrow *r; int32_t h; } hitem;

static int32_t text_cols(int32_t px) { return px / BN_FONT7_ADV; }

/* Высота записи (заголовок — строка и отступ; строка — столько строк, сколько у переноса описания). */
static int32_t item_h(const hrow *r, int32_t dcols)
{
    if (!r->key) return BN_FONT7_LINE + 6;
    int32_t st[16], ln[16];
    const int32_t n = bn_sw8_wrap7(r->text, dcols, st, ln, 16);
    return (n > 0 ? n : 1) * BN_FONT7_LINE + 1;
}

static int32_t collect(hitem *it, int32_t n, const hrow *rows, int32_t dcols)
{
    for (; rows->text; ++rows) { it[n].r = rows; it[n].h = item_h(rows, dcols); ++n; }
    return n;
}

static void draw_item(bn_frame8 *f, const hitem *it, int32_t x, int32_t y, int32_t cw, int32_t dcols)
{
    if (!it->r->key) {
        bn_sw8_text7(f, x, y + 3, H_TITLE, it->r->text);
        bn_sw8_fill_rect(f, x, y + BN_FONT7_LINE + 3, cw, 1, H_EDGE);
        return;
    }
    bn_sw8_text7(f, x, y, H_KEY, it->r->key);
    int32_t st[16], ln[16];
    const int32_t n = bn_sw8_wrap7(it->r->text, dcols, st, ln, 16);
    const int32_t dx = x + (KEY_COLS + 1) * BN_FONT7_ADV;
    for (int32_t i = 0; i < n; ++i) bn_sw8_text7n(f, dx, y + i * BN_FONT7_LINE, H_TEXT, it->r->text + st[i], ln[i]);
}

int32_t bn_edhelp_ru_draw(bn_frame8 *f, int32_t mode3d, int32_t tutorial)
{
    const int32_t x0 = 4, y0 = 4, w = f->width - 8, h = f->height - 8;
    const int32_t ncol = w >= 560 ? 2 : 1, gap = 12;
    const int32_t cw = (w - 16 - gap * (ncol - 1)) / ncol;
    const int32_t dcols = text_cols(cw) - KEY_COLS - 1;
    static hitem it[96];                                  /* не на стек: web — стек 64 КБ */
    int32_t n = collect(it, 0, mode3d ? k_3d : k_2d, dcols);
    if (tutorial) n = collect(it, n, k_tutor, dcols);
    n = collect(it, n, k_words, dcols);

    bn_sw8_fill_rect(f, x0, y0, w, h, H_BG);
    bn_sw8_fill_rect(f, x0, y0, w, 1, H_EDGE);
    bn_sw8_fill_rect(f, x0, y0 + h - 1, w, 1, H_EDGE);
    bn_sw8_fill_rect(f, x0, y0, 1, h, H_EDGE);
    bn_sw8_fill_rect(f, x0 + w - 1, y0, 1, h, H_EDGE);
    bn_sw8_text7(f, x0 + 8, y0 + 6, H_TITLE, mode3d ? "Справка редактора · 3D — вид изнутри"
                                                    : "Справка редактора · 2D — план сверху");
    const char *close = mode3d ? "F1 — закрыть · Enter — план" : "F1 — закрыть · Enter — 3D";
    bn_sw8_text7(f, x0 + w - 8 - bn_sw8_text7_len(close) * BN_FONT7_ADV, y0 + 6, H_DIM, close);
    bn_sw8_fill_rect(f, x0 + 4, y0 + 6 + BN_FONT7_LINE + 2, w - 8, 1, H_EDGE);

    const int32_t top = y0 + 6 + BN_FONT7_LINE + 7, bottom = y0 + h - 4;
    int32_t total = 0;
    for (int32_t i = 0; i < n; ++i) total += it[i].h;
    /* колонки поровну: первая берёт записи, пока не перевалит за половину; заголовок не остаётся в конце колонки */
    int32_t split = n;
    if (ncol == 2) {
        int32_t acc = 0;
        for (split = 0; split < n && acc + it[split].h <= (total + 1) / 2; ++split) acc += it[split].h;
        if (split > 0 && split < n && !it[split - 1].r->key) --split;
    }
    int32_t cut = 0;
    for (int32_t c = 0; c < ncol; ++c) {
        const int32_t x = x0 + 8 + c * (cw + gap);
        int32_t y = top;
        for (int32_t i = c == 0 ? 0 : split; i < (c == 0 ? split : n); ++i) {
            if (y + it[i].h > bottom) { ++cut; continue; }
            draw_item(f, &it[i], x, y, cw, dcols);
            y += it[i].h;
        }
    }
    return cut;
}

int32_t bn_edhelp_ru_check(int32_t *unknown, int32_t *long_keys)
{
    static const hrow *const all[4] = { k_2d, k_3d, k_tutor, k_words };
    int32_t rows = 0;
    *unknown = *long_keys = 0;
    for (int32_t t = 0; t < 4; ++t)
        for (const hrow *r = all[t]; r->text; ++r) {
            ++rows;
            *unknown += bn_sw8_text7_unknown(r->text);
            if (r->key) {
                *unknown += bn_sw8_text7_unknown(r->key);
                if (bn_sw8_text7_len(r->key) > KEY_COLS) ++*long_keys;
            }
        }
    return rows;
}
