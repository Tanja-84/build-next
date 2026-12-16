/*
 * settings.c — настройки игрока (bn_settings.h).
 */
#include "bn_settings.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define LINE_MAX_LEN 512
#define FOV_MIN 60                    /* как BN_FOV_MIN / BN_FOV_MAX в render/vis/bn_camera.h */
#define FOV_MAX 120

/* Флаги «0 | 1» и числа с пределами — таблицей: имя в файле и поле. */
typedef struct { const char *name; size_t off; } flag_def;
#define FLAG(n, f) { n, offsetof(bn_settings, f) }
static const flag_def k_flags[] = {
    FLAG("fps_counter", fps_counter), FLAG("fullscreen", fullscreen), FLAG("scanlines", scanlines),
    FLAG("fps_limit", fps_limit), FLAG("subtitles", subtitles), FLAG("screen_flashes", screen_flashes),
    FLAG("screen_shake", screen_shake), FLAG("invert_mouse", invert_mouse),
};
typedef struct { const char *name; size_t off; int32_t lo, hi; } int_def;
static const int_def k_ints[] = {
    { "fov", offsetof(bn_settings, fov), FOV_MIN, FOV_MAX },
    { "mouse_sensitivity", offsetof(bn_settings, mouse_sens), BN_SENS_MIN, BN_SENS_MAX },
};
static int32_t *field(bn_settings *s, size_t off) { return (int32_t *)(void *)((char *)s + off); }

static const char *const k_render[3] = { "classic", "gpu", "truecolor" };

const char *bn_settings_renderer_name(int32_t r) { return r >= 0 && r < 3 ? k_render[r] : "classic"; }

void bn_settings_default(bn_settings *s)
{
    memset(s, 0, sizeof *s);
    s->version = BN_SETTINGS_VERSION;
    s->renderer = BN_RENDER_CLASSIC;
    s->fps_limit = 1;
    s->fov = 90;
    s->screen_flashes = 1;
    s->screen_shake = 1;
    s->mouse_sens = 100;
    bn_bind_default(&s->bind);
}

#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
static void warnf(char *warn, size_t cap, int32_t *n, const char *fmt, ...)
{
    ++*n;
    if (!warn || !cap) return;
    const size_t used = strlen(warn);
    if (used + 1 >= cap) return;
    char m[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    snprintf(warn + used, cap - used, "%s\n", m);
}

static char *trim(char *p)
{
    while (*p == ' ' || *p == '\t') ++p;
    char *e = p + strlen(p);
    while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return p;
}

static void keep_extra(bn_settings *s, const char *raw)
{
    const size_t n = strlen(raw);
    if (s->extra_len + n + 2 > sizeof s->extra) return;
    memcpy(s->extra + s->extra_len, raw, n);
    s->extra_len += (uint32_t)n;
    s->extra[s->extra_len++] = '\n';
    s->extra[s->extra_len] = 0;
}

/* 0/1 из «0», «1», «on», «off», «yes», «no», «true», «false»; −1 — не то. */
static int parse_flag(const char *v)
{
    static const char *const on[] = { "1", "on", "yes", "true" }, *const off[] = { "0", "off", "no", "false" };
    for (int i = 0; i < 4; ++i) {
        if (!strcmp(v, on[i])) return 1;
        if (!strcmp(v, off[i])) return 0;
    }
    return -1;
}

static void parse_bind(bn_settings *s, const char *name, char *v, int line, const char *raw,
                       char *warn, size_t cap, int32_t *nw)
{
    const int32_t ctl = bn_ctl_by_name(name);
    if (ctl < 0) {
        warnf(warn, cap, nw, "line %d: unknown action '%s' (kept)", line, name);
        keep_extra(s, raw);
        return;
    }
    int32_t keys[BN_BIND_KEYS], n = 0;
    if (strcmp(v, "none") != 0) {
        for (char *t = strtok(v, ", \t"); t; t = strtok(NULL, ", \t")) {
            const int32_t k = bn_key_by_name(t);
            if (!bn_bind_key_ok(k)) { warnf(warn, cap, nw, "line %d: key '%s' cannot be bound (%s)", line, t, name); continue; }
            if (n == BN_BIND_KEYS) { warnf(warn, cap, nw, "line %d: more than 4 keys for %s, '%s' dropped", line, name, t); continue; }
            keys[n++] = k;
        }
    }
    bn_bind_set(&s->bind, ctl, keys, n);
}

int32_t bn_settings_parse(bn_settings *s, const char *text, size_t len, char *warn, size_t warncap)
{
    int32_t nw = 0;
    if (warn && warncap) warn[0] = 0;
    size_t pos = 0;
    int line = 0, saw_kick = 0;
    while (pos < len) {
        size_t e = pos;
        while (e < len && text[e] != '\n') ++e;
        ++line;
        char raw[LINE_MAX_LEN], buf[LINE_MAX_LEN];
        size_t n = e - pos;
        if (n >= LINE_MAX_LEN) { warnf(warn, warncap, &nw, "line %d: too long", line); pos = e + 1; continue; }
        memcpy(raw, text + pos, n);
        raw[n] = 0;
        pos = e + 1;
        if (n && raw[n - 1] == '\r') raw[--n] = 0;
        memcpy(buf, raw, n + 1);
        char *hash = strchr(buf, '#');
        if (hash) *hash = 0;
        char *p = trim(buf);
        if (!*p) continue;
        char *eq = strchr(p, '=');
        if (!eq) { warnf(warn, warncap, &nw, "line %d: expected 'name = value': %s", line, p); continue; }
        *eq = 0;
        char *name = trim(p), *val = trim(eq + 1);
        for (char *c = name; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        if (!strncmp(name, "bind ", 5) || !strncmp(name, "bind\t", 5)) {
            if (!strcmp(trim(name + 5), "kick")) saw_kick = 1;
            parse_bind(s, trim(name + 5), val, line, raw, warn, warncap, &nw);
            continue;
        }
        for (char *c = val; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        int f;
        if (!strcmp(name, "vsync")) name = "fps_limit";          /* M11.4 → DEVLOG #051: то же, новое имя */
        if (!strcmp(name, "version")) {
            int v = 0;
            if (sscanf(val, "%d", &v) != 1 || v < 1) warnf(warn, warncap, &nw, "line %d: bad version '%s'", line, val);
            else if (v > BN_SETTINGS_VERSION) warnf(warn, warncap, &nw, "line %d: settings from a newer version (%s); unknown lines are kept", line, val);
            else s->version = v;
        } else if (!strcmp(name, "renderer")) {
            int found = 0;
            for (int32_t r = 0; r < 3; ++r) if (!strcmp(val, k_render[r])) { s->renderer = r; found = 1; }
            if (!found) warnf(warn, warncap, &nw, "line %d: renderer '%s' (classic, truecolor or gpu)", line, val);
        } else {
            int done = 0;
            for (size_t i = 0; i < sizeof k_flags / sizeof k_flags[0] && !done; ++i) {
                if (strcmp(name, k_flags[i].name)) continue;
                done = 1;
                if ((f = parse_flag(val)) < 0) warnf(warn, warncap, &nw, "line %d: %s = '%s' (0 or 1)", line, name, val);
                else *field(s, k_flags[i].off) = f;
            }
            for (size_t i = 0; i < sizeof k_ints / sizeof k_ints[0] && !done; ++i) {
                if (strcmp(name, k_ints[i].name)) continue;
                done = 1;
                int v = 0;
                char tail = 0;
                if (sscanf(val, "%d%c", &v, &tail) != 1) {
                    warnf(warn, warncap, &nw, "line %d: %s = '%s' (a number)", line, name, val);
                } else if (v < k_ints[i].lo || v > k_ints[i].hi) {
                    const int32_t c = v < k_ints[i].lo ? k_ints[i].lo : k_ints[i].hi;
                    warnf(warn, warncap, &nw, "line %d: %s = %d is out of %d-%d, using %d", line, name, v,
                          (int)k_ints[i].lo, (int)k_ints[i].hi, (int)c);
                    *field(s, k_ints[i].off) = c;
                } else {
                    *field(s, k_ints[i].off) = v;
                }
            }
            if (done) continue;
            warnf(warn, warncap, &nw, "line %d: unknown setting '%s' (kept)", line, name);
            keep_extra(s, raw);
        }
    }
    /* M15 (DEVLOG #056): F теперь — пинок. В настройках, записанных до него, F стоит у огня — убрать её оттуда
     * (иначе одна клавиша на двух действиях), если пинок в файле не назначен */
    if (!saw_kick) {
        const uint8_t f = (uint8_t)(BN_K_A + 'F' - 'A');
        int32_t keys[BN_BIND_KEYS], n = 0, had = 0;
        for (int32_t i = 0; i < BN_BIND_KEYS && s->bind.key[BN_CTL_FIRE][i]; ++i) {
            if (s->bind.key[BN_CTL_FIRE][i] == f) had = 1;
            else keys[n++] = s->bind.key[BN_CTL_FIRE][i];
        }
        if (had) bn_bind_set(&s->bind, BN_CTL_FIRE, keys, n);
    }
    return nw;
}

static void put(bn_wbuf *o, int crlf, const char *line)
{
    bn_wbuf_str(o, line);
    bn_wbuf_str(o, crlf ? "\r\n" : "\n");
}

/* «имя = значение   # пояснение» — пояснения в одну колонку. */
static void kv(bn_wbuf *o, int crlf, const char *name, const char *value, const char *comment)
{
    char lhs[64], line[256];
    snprintf(lhs, sizeof lhs, "%s = %s", name, value);
    snprintf(line, sizeof line, "%-24s # %s", lhs, comment);
    put(o, crlf, line);
}

void bn_settings_write(const bn_settings *s, bn_wbuf *o, int crlf)
{
    char line[256], keys[96], num[16];
    put(o, crlf, "# Build-Next settings. Edit with any text editor; the game rewrites this file when you change");
    put(o, crlf, "# something in the menu (Esc) or with keys (F2 scanlines, F4 resolution, F8 counter, F11 fullscreen).");
    put(o, crlf, "# Lines: name = value, or bind ACTION = KEY, KEY (up to 4 keys, none - no key). # - comment.");
    put(o, crlf, "# Keys: A-Z, 0-9, SPACE, ENTER, TAB, BACKSPACE, DELETE, INSERT, LEFT, RIGHT, UP, DOWN, PGUP,");
    put(o, crlf, "# PGDN, HOME, END, PLUS, MINUS, COMMA, PERIOD, SLASH, LBRACKET, RBRACKET, SEMICOLON, QUOTE,");
    put(o, crlf, "# BACKQUOTE, BACKSLASH, F1-F10, F12, SHIFT, CTRL, ALT, MOUSE1-MOUSE5, WHEELUP, WHEELDOWN.");
    put(o, crlf, "# Esc (menu) and F11 / Alt+Enter (fullscreen) are fixed.");
    snprintf(line, sizeof line, "version = %d", BN_SETTINGS_VERSION);
    put(o, crlf, line);
    put(o, crlf, "");
    put(o, crlf, "# Video");
    kv(o, crlf, "renderer", bn_settings_renderer_name(s->renderer), "classic (426x240) | truecolor (1278x720) | gpu (GPU, 256 colors)");
    kv(o, crlf, "fps_counter", s->fps_counter ? "1" : "0", "frame counter on the screen (F8)");
    kv(o, crlf, "fullscreen", s->fullscreen ? "1" : "0", "F11 or Alt+Enter");
    kv(o, crlf, "scanlines", s->scanlines ? "1" : "0", "F2");
    kv(o, crlf, "fps_limit", s->fps_limit ? "1" : "0", "1 - at most 60 frames a second, vertical sync (quiet fans); 0 - as many as the PC can");
    snprintf(num, sizeof num, "%d", (int)s->fov);
    kv(o, crlf, "fov", num, "field of view, 60-120 degrees (4:3 horizontal; wide screens see more)");
    put(o, crlf, "");
    put(o, crlf, "# Accessibility");
    kv(o, crlf, "subtitles", s->subtitles ? "1" : "0", "captions for sounds, with direction");
    kv(o, crlf, "screen_flashes", s->screen_flashes ? "1" : "0", "red and gold flashes on damage and pickups");
    kv(o, crlf, "screen_shake", s->screen_shake ? "1" : "0", "camera shake from explosions and quakes");
    snprintf(num, sizeof num, "%d", (int)s->mouse_sens);
    kv(o, crlf, "mouse_sensitivity", num, "10-400 percent");
    kv(o, crlf, "invert_mouse", s->invert_mouse ? "1" : "0", "mouse up - look down");
    put(o, crlf, "");
    put(o, crlf, "# Controls: movement and combat");
    for (int32_t c = 0; c < BN_CTL_COUNT; ++c) {
        if (c == BN_CTL_GAME_COUNT) { put(o, crlf, ""); put(o, crlf, "# Controls: game and screen"); }
        bn_bind_keys_text(&s->bind, c, keys, sizeof keys);
        char lhs[40];
        snprintf(lhs, sizeof lhs, "bind %s", bn_ctl_name(c));
        snprintf(line, sizeof line, "%-20s = %-24s # %s", lhs, keys, bn_ctl_title(c));
        put(o, crlf, line);
    }
    if (s->extra_len) {
        put(o, crlf, "");
        put(o, crlf, "# Not understood by this version (kept as is):");
        const char *p = s->extra, *end = s->extra + s->extra_len;
        while (p < end) {
            const char *nl = memchr(p, '\n', (size_t)(end - p));
            const size_t n = nl ? (size_t)(nl - p) : (size_t)(end - p);
            char l[LINE_MAX_LEN];
            memcpy(l, p, n < LINE_MAX_LEN ? n : LINE_MAX_LEN - 1);
            l[n < LINE_MAX_LEN ? n : LINE_MAX_LEN - 1] = 0;
            put(o, crlf, l);
            p += n + 1;
        }
    }
}
