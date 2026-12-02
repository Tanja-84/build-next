/*
 * settings.c — настройки игрока (bn_settings.h).
 */
#include "bn_settings.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LINE_MAX_LEN 512

static const char *const k_render[3] = { "classic", "gpu", "truecolor" };

const char *bn_settings_renderer_name(int32_t r) { return r >= 0 && r < 3 ? k_render[r] : "classic"; }

void bn_settings_default(bn_settings *s)
{
    memset(s, 0, sizeof *s);
    s->version = BN_SETTINGS_VERSION;
    s->renderer = BN_RENDER_CLASSIC;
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
    int line = 0;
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
            parse_bind(s, trim(name + 5), val, line, raw, warn, warncap, &nw);
            continue;
        }
        for (char *c = val; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        int f;
        if (!strcmp(name, "version")) {
            int v = 0;
            if (sscanf(val, "%d", &v) != 1 || v < 1) warnf(warn, warncap, &nw, "line %d: bad version '%s'", line, val);
            else if (v > BN_SETTINGS_VERSION) warnf(warn, warncap, &nw, "line %d: settings from a newer version (%s); unknown lines are kept", line, val);
            else s->version = v;
        } else if (!strcmp(name, "renderer")) {
            int found = 0;
            for (int32_t r = 0; r < 3; ++r) if (!strcmp(val, k_render[r])) { s->renderer = r; found = 1; }
            if (!found) warnf(warn, warncap, &nw, "line %d: renderer '%s' (classic, truecolor or gpu)", line, val);
        } else if (!strcmp(name, "fps_counter") || !strcmp(name, "fullscreen") || !strcmp(name, "scanlines")) {
            if ((f = parse_flag(val)) < 0) { warnf(warn, warncap, &nw, "line %d: %s = '%s' (0 or 1)", line, name, val); continue; }
            if (name[0] == 'f' && name[1] == 'p') s->fps_counter = f;
            else if (name[0] == 'f') s->fullscreen = f;
            else s->scanlines = f;
        } else {
            warnf(warn, warncap, &nw, "line %d: unknown setting '%s' (kept)", line, name);
            keep_extra(s, raw);
        }
    }
    return nw;
}

static void put(bn_wbuf *o, int crlf, const char *line)
{
    bn_wbuf_str(o, line);
    bn_wbuf_str(o, crlf ? "\r\n" : "\n");
}

void bn_settings_write(const bn_settings *s, bn_wbuf *o, int crlf)
{
    char line[256], keys[96];
    put(o, crlf, "# Build-Next settings. Edit with any text editor; the game rewrites this file when you");
    put(o, crlf, "# change something with keys (F2 scanlines, F4 resolution, F8 frame counter, F11 fullscreen).");
    put(o, crlf, "# Lines: name = value, or bind ACTION = KEY, KEY (up to 4 keys, none - no key). # - comment.");
    put(o, crlf, "# Keys: A-Z, 0-9, SPACE, ENTER, TAB, BACKSPACE, DELETE, INSERT, LEFT, RIGHT, UP, DOWN, PGUP,");
    put(o, crlf, "# PGDN, HOME, END, PLUS, MINUS, COMMA, PERIOD, SLASH, LBRACKET, RBRACKET, SEMICOLON, QUOTE,");
    put(o, crlf, "# BACKQUOTE, BACKSLASH, F1-F10, F12, SHIFT, CTRL, ALT, MOUSE1-MOUSE5, WHEELUP, WHEELDOWN.");
    put(o, crlf, "# Esc (release the mouse, quit) and F11 / Alt+Enter (fullscreen) are fixed.");
    snprintf(line, sizeof line, "version = %d", BN_SETTINGS_VERSION);
    put(o, crlf, line);
    put(o, crlf, "");
    put(o, crlf, "# Video");
    snprintf(line, sizeof line, "renderer = %-10s # classic (426x240) | truecolor (1278x720) | gpu (GPU, 256 colors)",
             bn_settings_renderer_name(s->renderer));
    put(o, crlf, line);
    snprintf(line, sizeof line, "fps_counter = %d", s->fps_counter ? 1 : 0);
    put(o, crlf, line);
    snprintf(line, sizeof line, "fullscreen = %d", s->fullscreen ? 1 : 0);
    put(o, crlf, line);
    snprintf(line, sizeof line, "scanlines = %d", s->scanlines ? 1 : 0);
    put(o, crlf, line);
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
