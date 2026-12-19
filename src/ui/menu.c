/*
 * menu.c — меню игры по Esc (bn_menu.h).
 *
 * Пункты экрана строятся заново по состоянию (items): навигация, щелчки и рисование видят один и
 * тот же список.
 */
#include "bn_menu.h"
#include "bn_modes.h"
#include "render/vis/bn_camera.h"
#include <stdio.h>
#include <string.h>

enum {
    IT_CONTINUE = 1, IT_SAVE, IT_LOAD, IT_SETTINGS, IT_CONTROLS, IT_INTERNET, IT_RESTART, IT_QUIT,
    IT_BACK, IT_RES, IT_FPS, IT_FULL, IT_SCAN, IT_RESET,
    IT_FPS_LIMIT, IT_FOV, IT_SUBS, IT_FLASH, IT_SHAKE, IT_SENS, IT_INVERT,     /* M11.4 */
    IT_MAINMENU,                      /* DEVLOG #048; #052 — в главное меню движка */
    IT_GAMES, IT_HOST, IT_JOIN,       /* DEVLOG #052 */
    IT_WEBFULL,                       /* DEVLOG #068: браузер — во весь экран с главного экрана */
    IT_MODE0 = 40,                    /* + номер режима (bn_modes_get) */
    IT_SLOT0 = 60,                    /* + номер ячейки (0 — быстрое сохранение); выше всех пунктов настроек */
    IT_CTL0 = 100                     /* + действие BN_CTL_* */
};

_Static_assert(IT_WEBFULL < IT_MODE0 && IT_MODE0 + 16 <= IT_SLOT0 && IT_SLOT0 + BN_MENU_SLOTS < IT_CTL0, "menu item ids overlap");

#define MAX_ITEMS (BN_CTL_COUNT + 4)

typedef struct { int32_t id; char text[48]; char value[48]; const char *why; const char *desc; int pulse; } item;

static const char k_internet_why[] = "COMING LATER: HOST OVER THE INTERNET THROUGH A TUNNEL (ADR-0016)";

static void add(item *it, int32_t *n, int32_t id, const char *text, const char *value, const char *why)
{
    item *t = &it[(*n)++];
    t->id = id;
    snprintf(t->text, sizeof t->text, "%s", text);
    snprintf(t->value, sizeof t->value, "%s", value ? value : "");
    t->why = why;
    t->desc = NULL;
    t->pulse = 0;
}

/* Корень меню: главное меню (в нём) или меню игры. */
static int32_t root_screen(const bn_menu *m) { return m->env.title ? BN_MENU_TITLE : BN_MENU_MAIN; }

/* DEVLOG #068–#069: браузер — во весь экран страницы (главное меню, меню игры и редактора, Settings); включённый
 * остаётся при смене режима, назад — этим же пунктом (или долгим Esc) */
static void add_web_full(item *it, int32_t *n, const bn_menu *m)
{
    add(it, n, IT_WEBFULL, "Fullscreen", m->env.web_fullscreen ? "on" : "off", NULL);
    it[*n - 1].desc = "the whole screen - in every game and the editor (again - back)";
}

static int32_t items(const bn_menu *m, item *it)
{
    int32_t n = 0;
    char num[16];
    const bn_settings *c = m->cfg;
    switch (m->screen) {
    case BN_MENU_TITLE:                                       /* DEVLOG #052: главное меню */
        add(it, &n, IT_GAMES, "Games", NULL, NULL);
        it[n - 1].desc = "levels, tours, mods, network, the workshop and the level editor";
        it[n - 1].pulse = 1;                                  /* DEVLOG #067: белый ↔ красный, как PLAY THE LEVEL STRIDER */
        add(it, &n, IT_SETTINGS, "Settings", NULL, NULL);
        add(it, &n, IT_CONTROLS, "Controls", NULL, NULL);
        if (m->env.web) add_web_full(it, &n, m);              /* DEVLOG #068: в браузере — во весь экран отсюда */
        if (!m->env.web) add(it, &n, IT_QUIT, "Quit", NULL, NULL);
        break;
    case BN_MENU_GAMES:
        for (int32_t i = 0; i < bn_modes_count() && i < 16; ++i) {
            const bn_game_mode *gm = bn_modes_get(i);
            if (!bn_modes_available(gm, m->env.web)) continue;
            add(it, &n, IT_MODE0 + i, gm->title, NULL, NULL);
            it[n - 1].desc = gm->desc;
            it[n - 1].pulse = gm->pulse;
        }
        add(it, &n, IT_BACK, "Back", NULL, NULL);
        break;
    case BN_MENU_NETGAME:
        snprintf(num, sizeof num, "%d players", (int)m->players);
        add(it, &n, IT_HOST, "Host a game", num, NULL);
        it[n - 1].desc = "others join with your address (shown in the console); enter starts without waiting";
        {
            char a[48];                                       /* как value пункта: адрес до 46 знаков и курсор */
            snprintf(a, sizeof a, "%.46s%s", m->addr, m->sel == n ? "_" : "");
            add(it, &n, IT_JOIN, "Join a game", a, NULL);
            it[n - 1].desc = "type the host address (digits and dots), then enter";
        }
        add(it, &n, IT_BACK, "Back", NULL, NULL);
        break;
    case BN_MENU_MAIN:
        if (!m->env.title) {                                  /* DEVLOG #052: всегда первым */
            add(it, &n, IT_MAINMENU, "Main menu", NULL, NULL);
            it[n - 1].pulse = 1;                              /* DEVLOG #067: пульсирует белый ↔ красный */
        }
        if (m->env.editor) {                                   /* F10 в редакторе: без сохранений игры */
            add(it, &n, IT_CONTINUE, "Back to the editor", NULL, NULL);
            add(it, &n, IT_SETTINGS, "Settings", NULL, NULL);
            add(it, &n, IT_CONTROLS, "Controls", NULL, NULL);
            if (m->env.web) add_web_full(it, &n, m);          /* DEVLOG #069: и в редакторе */
            if (!m->env.web) add(it, &n, IT_QUIT, "Quit", NULL, NULL);
            break;
        }
        add(it, &n, IT_CONTINUE, "Continue", NULL, NULL);
        add(it, &n, IT_SAVE, "Save game", NULL, m->env.no_save);
        add(it, &n, IT_LOAD, "Load game", NULL, m->env.no_load);
        add(it, &n, IT_SETTINGS, "Settings", NULL, NULL);
        add(it, &n, IT_CONTROLS, "Controls", NULL, NULL);
        if (m->env.web) add_web_full(it, &n, m);              /* DEVLOG #069: и в игре */
        add(it, &n, IT_INTERNET, "Internet game", "later", k_internet_why);   /* заглушка ADR-0016 */
        add(it, &n, IT_RESTART, "Restart level", NULL, m->env.no_restart);
        if (!m->env.web) add(it, &n, IT_QUIT, "Quit", NULL, NULL);
        break;
    case BN_MENU_SAVE:
    case BN_MENU_LOAD:
        for (int32_t k = m->screen == BN_MENU_SAVE ? 1 : 0; k <= BN_MENU_SLOTS; ++k) {
            char t[24];
            if (k == 0) snprintf(t, sizeof t, "Quick save");
            else snprintf(t, sizeof t, "Slot %d", (int)k);
            const bn_menu_slot *s = &m->env.slot[k];
            add(it, &n, IT_SLOT0 + k, t, s->used ? s->label : "empty",
                m->screen == BN_MENU_LOAD && !s->used ? "THIS SLOT IS EMPTY" : NULL);
        }
        add(it, &n, IT_BACK, "Back", NULL, NULL);
        break;
    case BN_MENU_SETTINGS:
        add(it, &n, IT_RES, "Resolution", m->env.res_name[c->renderer >= 0 && c->renderer < 3 ? c->renderer : 0],
            m->env.gpu ? NULL : "NO GPU: ONLY THE CLASSIC RESOLUTION");
        add(it, &n, IT_FPS_LIMIT, "Limit FPS to 60", c->fps_limit ? "on" : "off - unlimited", NULL);
        add(it, &n, IT_FPS, "Frame counter", c->fps_counter ? "on" : "off", NULL);
        if (m->env.web) add_web_full(it, &n, m);              /* DEVLOG #069: в браузере — полный экран страницы */
        else add(it, &n, IT_FULL, "Fullscreen", c->fullscreen ? "on" : "off", NULL);
        add(it, &n, IT_SCAN, "Scanlines", c->scanlines ? "on" : "off", NULL);
        snprintf(num, sizeof num, "%d", (int)c->fov);
        add(it, &n, IT_FOV, "Field of view", num, NULL);
        add(it, &n, IT_SUBS, "Subtitles for sounds", c->subtitles ? "on" : "off", NULL);
        add(it, &n, IT_FLASH, "Screen flashes", c->screen_flashes ? "on" : "off", NULL);
        add(it, &n, IT_SHAKE, "Screen shake", c->screen_shake ? "on" : "off", NULL);
        snprintf(num, sizeof num, "%d%%", (int)c->mouse_sens);
        add(it, &n, IT_SENS, "Mouse sensitivity", num, NULL);
        add(it, &n, IT_INVERT, "Invert mouse", c->invert_mouse ? "on" : "off", NULL);
        add(it, &n, IT_BACK, "Back", NULL, NULL);
        break;
    case BN_MENU_CONTROLS:
        for (int32_t a = 0; a < BN_CTL_COUNT; ++a) {
            char keys[48];
            if (m->capture && m->sel == n) snprintf(keys, sizeof keys, m->capture == 2 ? "press a key to add" : "press a key");
            else bn_bind_keys_text(&c->bind, a, keys, sizeof keys);
            add(it, &n, IT_CTL0 + a, bn_ctl_title(a), keys, NULL);
        }
        add(it, &n, IT_RESET, "Default keys", NULL, NULL);
        add(it, &n, IT_BACK, "Back", NULL, NULL);
        break;
    default:
        break;
    }
    return n;
}

int32_t bn_menu_count(const bn_menu *m)
{
    item it[MAX_ITEMS];
    return items(m, it);
}

void bn_menu_item_text(const bn_menu *m, int32_t i, char *text, uint32_t tcap, char *value, uint32_t vcap)
{
    item it[MAX_ITEMS];
    const int32_t n = items(m, it);
    if (text && tcap) text[0] = 0;
    if (value && vcap) value[0] = 0;
    if (i < 0 || i >= n) return;
    if (text && tcap) snprintf(text, tcap, "%s", it[i].text);
    if (value && vcap) snprintf(value, vcap, "%s", it[i].value);
}

void bn_menu_init(bn_menu *m, bn_settings *cfg)
{
    memset(m, 0, sizeof *m);
    m->cfg = cfg;
    snprintf(m->env.res_name[0], sizeof m->env.res_name[0], "classic");
    snprintf(m->env.res_name[1], sizeof m->env.res_name[1], "gpu palette");
    snprintf(m->env.res_name[2], sizeof m->env.res_name[2], "true color");
    snprintf(m->addr, sizeof m->addr, "127.0.0.1");
    m->players = 2;
}

static void go(bn_menu *m, int32_t screen, int32_t sel)
{
    m->screen = screen;
    m->sel = sel;
    m->top = 0;
    m->capture = 0;
    m->note[0] = 0;
}

static int32_t index_of(const bn_menu *m, int32_t id)
{
    item it[MAX_ITEMS];
    const int32_t n = items(m, it);
    for (int32_t i = 0; i < n; ++i) if (it[i].id == id) return i;
    return 0;
}

/* Меню игры открывается на «Continue» (над ним — «Main menu»: Enter по привычке не уводит из игры). */
void bn_menu_open(bn_menu *m)
{
    go(m, root_screen(m), 0);
    if (m->screen == BN_MENU_MAIN) m->sel = index_of(m, IT_CONTINUE);
}
void bn_menu_close(bn_menu *m) { go(m, BN_MENU_CLOSED, 0); }
/* DEVLOG #068: курсор — на «Main menu» (меню открыли щелчком по подсказке редактора «MAIN MENU - F10») */
void bn_menu_select_main_menu(bn_menu *m)
{
    const int32_t i = index_of(m, IT_MAINMENU);
    if (i >= 0) m->sel = i;
}
void bn_menu_note(bn_menu *m, const char *text) { snprintf(m->note, sizeof m->note, "%s", text ? text : ""); }

static bn_menu_cmd cmd(int32_t c, int32_t arg) { bn_menu_cmd r = { c, arg }; return r; }

/* Назад: из экрана — в корень на тот пункт, из меню игры — в игру; главное меню не закрывается (некуда). */
static bn_menu_cmd back(bn_menu *m)
{
    static const int32_t from[] = { 0, 0, IT_SAVE, IT_LOAD, IT_SETTINGS, IT_CONTROLS, 0, IT_GAMES, 0 };
    if (m->screen == BN_MENU_MAIN) { bn_menu_close(m); return cmd(BN_MCMD_CLOSE, 0); }
    if (m->screen == BN_MENU_TITLE) return cmd(BN_MCMD_NONE, 0);
    if (m->screen == BN_MENU_NETGAME) {                     /* назад — в Games, на «сетевую игру» */
        go(m, BN_MENU_GAMES, 0);
        m->sel = index_of(m, IT_MODE0 + bn_modes_find("netgame"));
        return cmd(BN_MCMD_NONE, 0);
    }
    const int32_t id = m->screen > 0 && m->screen < 9 ? from[m->screen] : IT_CONTINUE;
    go(m, m->screen == BN_MENU_GAMES ? BN_MENU_TITLE : root_screen(m), 0);
    m->sel = index_of(m, id);
    return cmd(BN_MCMD_NONE, 0);
}

static void cycle(int32_t *v, int32_t n, int32_t dir) { *v = ((*v + dir) % n + n) % n; }

/* Число с шагом: ← → — до края; Enter (wrap) — по кругу. */
static int32_t step(int32_t v, int32_t dir, int32_t st, int32_t lo, int32_t hi, int wrap)
{
    v = (v + dir * st) / st * st;                         /* на сетку шага */
    if (v > hi) return wrap ? lo : hi;
    if (v < lo) return wrap ? hi : lo;
    return v;
}

/* Изменить значение настройки (Enter — по кругу, ← →). */
static bn_menu_cmd change(bn_menu *m, int32_t id, int32_t dir, int wrap)
{
    bn_settings *c = m->cfg;
    switch (id) {
    case IT_RES: {
        static const int32_t order[3] = { BN_RENDER_CLASSIC, BN_RENDER_TRUECOLOR, BN_RENDER_GPU };   /* как F4, потом Shift+F4 */
        int32_t i = 0;
        while (i < 3 && order[i] != c->renderer) ++i;
        if (i == 3) i = 0;
        cycle(&i, 3, dir);
        c->renderer = order[i];
        break;
    }
    case IT_FPS:  c->fps_counter = !c->fps_counter; break;
    case IT_FULL: c->fullscreen = !c->fullscreen; break;
    case IT_SCAN: c->scanlines = !c->scanlines; break;
    case IT_FPS_LIMIT: c->fps_limit = !c->fps_limit; break;
    case IT_SUBS:   c->subtitles = !c->subtitles; break;
    case IT_FLASH:  c->screen_flashes = !c->screen_flashes; break;
    case IT_SHAKE:  c->screen_shake = !c->screen_shake; break;
    case IT_INVERT: c->invert_mouse = !c->invert_mouse; break;
    case IT_FOV:  c->fov = step(c->fov, dir, 5, BN_FOV_MIN, BN_FOV_MAX, wrap); break;
    case IT_SENS: c->mouse_sens = step(c->mouse_sens, dir, 10, BN_SENS_MIN, BN_SENS_MAX, wrap); break;
    case IT_WEBFULL: return cmd(BN_MCMD_FULLSCREEN, 0);  /* ← → — как Enter */
    default: return cmd(BN_MCMD_NONE, 0);
    }
    return cmd(BN_MCMD_SETTINGS, 0);
}

static bn_menu_cmd activate(bn_menu *m)
{
    item it[MAX_ITEMS];
    const int32_t n = items(m, it);
    if (m->sel < 0 || m->sel >= n) return cmd(BN_MCMD_NONE, 0);
    const item *t = &it[m->sel];
    if (t->why) { bn_menu_note(m, t->why); return cmd(BN_MCMD_NONE, 0); }
    switch (t->id) {
    case IT_CONTINUE: bn_menu_close(m); return cmd(BN_MCMD_CLOSE, 0);
    case IT_SAVE:     go(m, BN_MENU_SAVE, 0); return cmd(BN_MCMD_SLOTS, 0);
    case IT_LOAD:     go(m, BN_MENU_LOAD, 0); return cmd(BN_MCMD_SLOTS, 0);
    case IT_SETTINGS: go(m, BN_MENU_SETTINGS, 0); return cmd(BN_MCMD_NONE, 0);
    case IT_CONTROLS: go(m, BN_MENU_CONTROLS, 0); return cmd(BN_MCMD_NONE, 0);
    case IT_RESTART:  return cmd(BN_MCMD_RESTART, 0);
    case IT_QUIT:     return cmd(BN_MCMD_QUIT, 0);
    case IT_MAINMENU: bn_menu_close(m); return cmd(BN_MCMD_MAIN_MENU, 0);
    case IT_GAMES:    go(m, BN_MENU_GAMES, 0); return cmd(BN_MCMD_NONE, 0);
    case IT_WEBFULL:  return cmd(BN_MCMD_FULLSCREEN, 0);
    case IT_HOST:     return cmd(BN_MCMD_HOST, m->players);
    case IT_JOIN:
        if (!m->addr[0]) { bn_menu_note(m, "TYPE THE HOST ADDRESS FIRST"); return cmd(BN_MCMD_NONE, 0); }
        return cmd(BN_MCMD_JOIN, 0);
    case IT_BACK:     return back(m);
    case IT_RESET:
        bn_bind_default(&m->cfg->bind);
        bn_menu_note(m, "ALL KEYS ARE BACK TO THE DEFAULTS");
        return cmd(BN_MCMD_SETTINGS, 0);
    case IT_RES: case IT_FPS: case IT_FULL: case IT_SCAN: case IT_FPS_LIMIT: case IT_FOV: case IT_SUBS:
    case IT_FLASH: case IT_SHAKE: case IT_SENS: case IT_INVERT:
        return change(m, t->id, 1, 1);
    default:
        break;
    }
    if (t->id >= IT_MODE0 && t->id < IT_MODE0 + 16) {
        const bn_game_mode *gm = bn_modes_get(t->id - IT_MODE0);
        if (gm && !strcmp(gm->id, "netgame")) { go(m, BN_MENU_NETGAME, 0); return cmd(BN_MCMD_NONE, 0); }
        return cmd(BN_MCMD_START, t->id - IT_MODE0);
    }
    if (t->id >= IT_SLOT0 && t->id <= IT_SLOT0 + BN_MENU_SLOTS)
        return cmd(m->screen == BN_MENU_SAVE ? BN_MCMD_SAVE : BN_MCMD_LOAD, t->id - IT_SLOT0);
    if (t->id >= IT_CTL0 && t->id < IT_CTL0 + BN_CTL_COUNT) {
        m->capture = 1;
        m->note[0] = 0;
    }
    return cmd(BN_MCMD_NONE, 0);
}

bn_menu_cmd bn_menu_key(bn_menu *m, int32_t key)
{
    if (!bn_menu_is_open(m)) return cmd(BN_MCMD_NONE, 0);
    if (bn_menu_capturing(m)) return key == BN_K_ESC ? bn_menu_bind_key(m, key) : cmd(BN_MCMD_NONE, 0);
    item it[MAX_ITEMS];
    const int32_t n = items(m, it);
    const int32_t page = m->rows > 1 ? m->rows - 1 : 8;
    /* DEVLOG #052: адрес для «Join a game» печатается прямо в пункте (цифры, точки, буквы, минус) */
    if (m->screen == BN_MENU_NETGAME && m->sel < n && it[m->sel].id == IT_JOIN) {
        const size_t len = strlen(m->addr);
        char ch = 0;
        if (key >= BN_K_0 && key <= BN_K_9) ch = (char)('0' + key - BN_K_0);
        else if (key >= BN_K_A && key <= BN_K_Z) ch = (char)('a' + key - BN_K_A);
        else if (key == BN_K_PERIOD) ch = '.';
        else if (key == BN_K_MINUS) ch = '-';
        if (ch) {
            if (len + 1 < sizeof m->addr) { m->addr[len] = ch; m->addr[len + 1] = 0; }
            m->note[0] = 0;
            return cmd(BN_MCMD_NONE, 0);
        }
        if (key == BN_K_BACKSPACE || key == BN_K_DELETE) {
            if (len) m->addr[len - 1] = 0;
            return cmd(BN_MCMD_NONE, 0);
        }
    }
    switch (key) {
    case BN_K_UP:    m->sel = (m->sel + n - 1) % n; m->note[0] = 0; break;
    case BN_K_DOWN:  m->sel = (m->sel + 1) % n; m->note[0] = 0; break;
    case BN_K_PGUP:  m->sel = m->sel > page ? m->sel - page : 0; m->note[0] = 0; break;
    case BN_K_PGDN:  m->sel = m->sel + page < n ? m->sel + page : n - 1; m->note[0] = 0; break;
    case BN_K_HOME:  m->sel = 0; m->note[0] = 0; break;
    case BN_K_END:   m->sel = n - 1; m->note[0] = 0; break;
    case BN_K_ENTER: case BN_K_SPACE: return activate(m);
    case BN_K_ESC:   return back(m);
    case BN_K_LEFT: case BN_K_RIGHT:
        if (m->screen == BN_MENU_SETTINGS && !it[m->sel].why) return change(m, it[m->sel].id, key == BN_K_RIGHT ? 1 : -1, 0);
        if (m->screen == BN_MENU_NETGAME && it[m->sel].id == IT_HOST) {
            m->players = step(m->players, key == BN_K_RIGHT ? 1 : -1, 1, 2, 8, 0);
            return cmd(BN_MCMD_NONE, 0);
        }
        break;
    case BN_K_BACKSPACE: case BN_K_DELETE:
        if (m->screen == BN_MENU_CONTROLS && it[m->sel].id >= IT_CTL0) {
            const int32_t a = it[m->sel].id - IT_CTL0;
            bn_bind_set(&m->cfg->bind, a, NULL, 0);
            snprintf(m->note, sizeof m->note, "%s HAS NO KEY NOW", bn_ctl_title(a));
            return cmd(BN_MCMD_SETTINGS, 0);
        }
        if (key == BN_K_BACKSPACE) return back(m);
        break;
    case BN_K_INSERT: case BN_K_PLUS:
        if (m->screen == BN_MENU_CONTROLS && it[m->sel].id >= IT_CTL0) { m->capture = 2; m->note[0] = 0; }
        break;
    default:
        break;
    }
    return cmd(BN_MCMD_NONE, 0);
}

bn_menu_cmd bn_menu_bind_key(bn_menu *m, int32_t key)
{
    if (!bn_menu_capturing(m)) return cmd(BN_MCMD_NONE, 0);
    if (key == BN_K_ESC) { m->capture = 0; m->note[0] = 0; return cmd(BN_MCMD_NONE, 0); }
    if (!bn_bind_key_ok(key)) {
        snprintf(m->note, sizeof m->note, "%s CANNOT BE USED", bn_key_name(key));
        return cmd(BN_MCMD_NONE, 0);
    }
    item it[MAX_ITEMS];
    items(m, it);
    const int32_t a = it[m->sel].id - IT_CTL0;
    bn_bindings *b = &m->cfg->bind;
    m->note[0] = 0;
    /* клавиша у другого действия — забрать */
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c) {
        if (c == a) continue;
        int32_t keys[BN_BIND_KEYS], n = 0, had = 0;
        for (int32_t i = 0; i < BN_BIND_KEYS && b->key[c][i]; ++i) {
            if (b->key[c][i] == key) had = 1;
            else keys[n++] = b->key[c][i];
        }
        if (!had) continue;
        bn_bind_set(b, c, keys, n);
        snprintf(m->note, sizeof m->note, "%s WAS TAKEN FROM %s%s", bn_key_name(key), bn_ctl_title(c),
                 n ? "" : " - IT HAS NO KEY NOW");
    }
    int32_t keys[BN_BIND_KEYS], n = 0;
    if (m->capture == 2)
        for (int32_t i = 0; i < BN_BIND_KEYS && b->key[a][i]; ++i)
            if (b->key[a][i] != key) keys[n++] = b->key[a][i];
    if (n == BN_BIND_KEYS) { --n; snprintf(m->note, sizeof m->note, "4 KEYS AT MOST - THE LAST ONE WAS REPLACED"); }
    keys[n++] = key;
    bn_bind_set(b, a, keys, n);
    m->capture = 0;
    return cmd(BN_MCMD_SETTINGS, 0);
}

void bn_menu_layout(bn_menu *m, int32_t fw, int32_t fh, int32_t scale)
{
    const int32_t s = scale < 1 ? 1 : scale;
    m->scale = s;
    const int32_t n = bn_menu_count(m);
    m->row_h = 8 * s;
    m->pw = fw - 16 * s < 360 * s ? fw - 16 * s : 360 * s;
    /* высота — по числу пунктов (заголовок 20, строки, низ 24 · s), не больше кадра */
    const int32_t need = 20 * s + (n > 0 ? n : 1) * m->row_h + 4 * s + 24 * s;
    m->ph = need < fh - 16 * s ? need : fh - 16 * s;
    m->px = (fw - m->pw) / 2;
    m->py = (fh - m->ph) / 2;
    m->list_y = m->py + 20 * s;
    m->rows = (m->ph - 20 * s - 24 * s) / m->row_h;
    if (m->rows < 1) m->rows = 1;
    if (m->sel >= n) m->sel = n > 0 ? n - 1 : 0;
    if (m->sel < m->top) m->top = m->sel;
    if (m->sel >= m->top + m->rows) m->top = m->sel - m->rows + 1;
    if (m->top > n - m->rows) m->top = n - m->rows > 0 ? n - m->rows : 0;
    if (m->top < 0) m->top = 0;
}

static int32_t row_at(const bn_menu *m, int32_t x, int32_t y)
{
    if (!bn_menu_is_open(m) || m->row_h <= 0 || x < m->px || x >= m->px + m->pw || y < m->list_y) return -1;
    const int32_t r = (y - m->list_y) / m->row_h;
    const int32_t i = m->top + r;
    return r < m->rows && i < bn_menu_count(m) ? i : -1;
}

void bn_menu_hover(bn_menu *m, int32_t x, int32_t y)
{
    if (bn_menu_capturing(m)) return;
    const int32_t i = row_at(m, x, y);
    if (i >= 0 && i != m->sel) { m->sel = i; m->note[0] = 0; }
}

bn_menu_cmd bn_menu_click(bn_menu *m, int32_t x, int32_t y)
{
    if (bn_menu_capturing(m)) return cmd(BN_MCMD_NONE, 0);
    const int32_t i = row_at(m, x, y);
    if (i < 0) return cmd(BN_MCMD_NONE, 0);
    m->sel = i;
    return activate(m);
}

/* ---- рисование ---- */
static void upper(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    for (; src[i] && i + 1 < cap; ++i) dst[i] = (char)(src[i] >= 'a' && src[i] <= 'z' ? src[i] - 'a' + 'A' : src[i]);
    dst[i] = 0;
}

static void text(bn_frame8 *f, int32_t x, int32_t y, int32_t s, uint8_t c, uint8_t sh, const char *str)
{
    char u[128];
    upper(u, sizeof u, str);
    bn_sw8_text(f, x + s, y + s, s, sh, u);
    bn_sw8_text(f, x, y, s, c, u);
}

static int32_t width_of(const char *s, int32_t scale) { return (int32_t)strlen(s) * 4 * scale; }

void bn_menu_draw(const bn_menu *m, bn_frame8 *f, const bn_menu_colors *c)
{
    if (!bn_menu_is_open(m) || m->pw <= 0) return;
    const int32_t s = m->scale, x0 = m->px, y0 = m->py, w = m->pw, h = m->ph;
    bn_sw8_fill_rect(f, x0, y0, w, h, c->edge);
    bn_sw8_fill_rect(f, x0 + s, y0 + s, w - 2 * s, h - 2 * s, c->bg);

    static const char *const titles[] = { "", "paused", "save game", "load game", "settings", "controls", "build-next",
                                          "games", "network game" };
    const char *title = m->screen == BN_MENU_MAIN && m->env.net ? "menu - the game goes on"
                      : m->screen == BN_MENU_MAIN && m->env.editor ? "editor menu" : titles[m->screen];
    text(f, x0 + (w - width_of(title, 2 * s)) / 2, y0 + 5 * s, 2 * s, c->title, c->shadow, title);

    item it[MAX_ITEMS];
    const int32_t n = items(m, it);
    if (n > m->rows) {
        char pos[32];
        snprintf(pos, sizeof pos, "%d/%d", (int)(m->sel + 1), (int)n);
        text(f, x0 + w - 6 * s - width_of(pos, s), y0 + 7 * s, s, c->dim, c->shadow, pos);
    }
    for (int32_t r = 0; r < m->rows && m->top + r < n; ++r) {
        const int32_t i = m->top + r, y = m->list_y + r * m->row_h;
        const item *t = &it[i];
        const int sel = i == m->sel;
        if (sel) bn_sw8_fill_rect(f, x0 + 3 * s, y - s, w - 6 * s, m->row_h - s, c->sel_bg);
        const uint8_t tc = t->why ? c->dim : t->pulse ? c->pulse : (sel ? c->sel_text : c->text);
        text(f, x0 + 8 * s, y + s, s, tc, c->shadow, t->text);
        if (t->value[0]) {
            char u[64];
            upper(u, sizeof u, t->value);
            const int32_t maxw = w / 2 - 8 * s;
            while ((int32_t)strlen(u) > 1 && width_of(u, s) > maxw) u[strlen(u) - 1] = 0;
            const uint8_t vc = t->why ? c->dim : (sel && m->capture ? c->note : (sel ? c->sel_text : c->value));
            text(f, x0 + w - 8 * s - width_of(u, s), y + s, s, vc, c->shadow, u);
        }
    }
    /* внизу: сообщение или почему пункт недоступен; под ним — клавиши */
    const char *msg = m->note[0] ? m->note : (m->sel >= 0 && m->sel < n && it[m->sel].why ? it[m->sel].why : "");
    const int desc = !msg[0] && m->sel >= 0 && m->sel < n && it[m->sel].desc;    /* DEVLOG #052: что это за пункт */
    if (desc) msg = it[m->sel].desc;
    if (msg[0]) {
        char u[128];
        upper(u, sizeof u, msg);
        const int32_t maxc = (w - 16 * s) / (4 * s);
        if (maxc > 0 && maxc < (int32_t)sizeof u && (int32_t)strlen(u) > maxc) u[maxc] = 0;
        text(f, x0 + 8 * s, y0 + h - 21 * s, s, desc ? c->value : c->note, c->shadow, u);
    }
    const char *hint =
        m->screen == BN_MENU_CONTROLS ? (m->capture ? "press a key, mouse button or wheel - esc cancels"
                                                    : "enter - set key   insert - add key   delete - clear   esc - back")
        : m->screen == BN_MENU_SETTINGS ? "left right enter - change   esc - back"
        : m->screen == BN_MENU_MAIN ? (m->env.editor ? "up down - choose   enter - ok   esc - back to the editor"
                                                     : "up down - choose   enter - ok   esc - back to the game")
        : m->screen == BN_MENU_TITLE ? "up down - choose   enter - ok"
        : m->screen == BN_MENU_GAMES ? "up down - choose   enter - start   esc - back"
        : m->screen == BN_MENU_NETGAME ? "left right - players   type the address   enter - ok   esc - back"
        : "up down - choose   enter - ok   esc - back";
    text(f, x0 + 8 * s, y0 + h - 11 * s, s, c->dim, c->shadow, hint);
}
