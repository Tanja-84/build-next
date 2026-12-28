/* script.c — разговоры в бою: портрет, пропорциональный текст на битовом холсте, выбор ответа. */
#include "script.h"
#include "vwf.h"
#include "pic.h"


static const Seg seg_battle[4] = {{T_ICON, 72}, {T_MINI, 80}, {T_FREE2, 16}, {T_FREE3, 40}};
static u8 talk_open, cvx = 10; u8 cine_skip;
static void talk_layout(u8 x0) { /* рамка и сетка холста; рассказчику портрет не нужен — текст стоит по центру */
    u16 x, y; cvx = x0;
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL));
    vram_fill(T_FREE3 * 32, 0x2222, 40 * 16); vram_fill(T_FREE2 * 32, 0x2222, 16 * 16);
    vwf_init(29, 7, seg_battle, 4, 1, 2, NULL);
    for (y = 0; y < 7; y++) for (x = 0; x < 29; x++) plane_put(VRAM_WINDOW, x0 + x, 21 + y, ATTR(0, 1, vwf_tile(y * 29 + x)));
}
static void talk_port(u8 who, u8 fr) { if (who != NARR) port_char(who, fr); }
static u8 cur_who; const char *talk_cap;                    /* подпись золотом над словами рассказчика */
static void idle(void) { spr_begin(); idle_draw(); frame_end(); }
static int pressed(void) { int p; if (cine_on && (pad_down & K_START)) cine_skip = 1; p = (pad_down & (K_A | K_C | K_START | K_B)) || (mouse_down & (MB_L | MB_R)); pad_down = pad_up = 0; mouse_down = 0; mouse_dx = mouse_dy = 0; return p; }
static void talk_begin(u8 who) {
    u16 x, y; u8 x0 = who == NARR ? 5 : 10;
    if (!talk_open) { talk_open = 1; mus_duck(1); hide_cursor = 1; port_forget(); pal_panel[48 + 4] = 0x0CE; cvx = 0; }
    if (cvx != x0) { talk_layout(x0); cur_who = 254; }
    if (who == NARR) { if (cur_who != who && talk_cap) txt8n(VRAM_WINDOW, 5, 20, talk_cap, 3, 34); cur_who = who; return; }
    if (who != cur_who) {
        plane_rect(VRAM_WINDOW, 1, 21, 6, 6, ATTR(0, 1, T_UI + UIT_FILL)); port_char(who, 0); cur_who = who; idle();
        for (y = 0; y < 6; y++) for (x = 0; x < 6; x++) plane_put(VRAM_WINDOW, 1 + x, 21 + y, ATTR(1, 1, T_PORT + y * 6 + x));
        txt8n(VRAM_WINDOW, 10, 20, chars[who].name, 3, 29);
    }
}
static void talk_end(void) { if (!talk_open) return; talk_open = 0; cvx = 0; hide_cursor = 0; plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL)); mus_duck(0); if (!cine_on) { pal_panel[48 + 4] = 0xCCC; panel_restore(); } }
void talk_hush(void) { talk_end(); }                          /* кино: убрать слова, панель пуста */

/* набор текста: перенос по словам, постранично; '|' — новая страница, '\n' — новая строка */
static void type_text(u8 who, const char *s, u8 lines, int hold) {
    u16 blip = 0, blink = 60; u8 fast = 0; 
    vwf_clear();
    while (*s) {
        if (*s == '|') { s++; goto page; }
        if (*s == '\n') { s++; if (!vwf_nl(lines)) goto page; continue; }
        if (*s == ' ') { vwf_put(' '); s++; continue; }
        { const char *e = s; u16 w = 0; while (*e && *e != ' ' && *e != '\n' && *e != '|') { w += vwf_w((u8)*e); e++; } if (vwf_x() + w > vwf_wd() && vwf_x()) if (!vwf_nl(lines)) goto page;
          while (s < e) {
              u8 c = (u8)*s++; vwf_put(c);
              if (!fast) { vwf_flush(); if (!(blip++ & 1)) { if (who != NARR) blip_voice(who, c); else if (blip & 2) sfx(SFX_TYPE); } talk_port(who, (blip >> 1) & 1); idle(); if (pressed()) fast = 1; if (c == '.' || c == '!' || c == '?' || c == 0x85) { u16 k; talk_port(who, 0); for (k = 0; k < 9 && !fast; k++) { idle(); if (pressed()) fast = 1; } } }
          } }
        continue;
    page:
        vwf_flush(); talk_port(who, 0); { u16 t = 0; while (!pressed()) { plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, (t++ & 16) ? T_UI + UIT_FILL : T_UI + UIT_VRIVET)); idle(); } } plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, vwf_tile(6 * 29 + 28)));
        if (cine_skip && cine_on) return; vwf_clear(); fast = 0; sfx(SFX_PAGE);
    }
    vwf_flush(); talk_port(who, 0); idle();
    if (hold) { u16 t = 0; while (!pressed()) { if (!--blink) { blink = (u16)(90 + (rnd() & 127)); talk_port(who, 2); } else if (blink > 80 && !(blink & 7)) talk_port(who, 0); plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, (t++ & 16) ? T_UI + UIT_FILL : T_UI + UIT_VRIVET)); idle(); } plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, vwf_tile(6 * 29 + 28))); }
}
void say(u8 who, const char *t) { u8 k; if (cine_on && cine_skip) return; talk_begin(who); type_text(who, t, 5, 1); k = script_next(); if (!k && !cine_on) talk_end(); }
u8 ask(u8 who, const char *t, const char *a, const char *b, const char *c) {
    const char *op[3]; u8 n = c ? 3 : 2, cur = 0, i, y0, dr = 1; cine_skip = 0; op[0] = a; op[1] = b; op[2] = c; talk_begin(who); type_text(who, t, (u8)(5 - n), 0); y0 = (u8)(5 - n);
    for (;;) {
        if (dr) { for (i = 0; i < n; i++) { const char *s = op[i]; vwf_at(0, (u8)(y0 + i)); vwf_line_clear(); vwf_put(i == cur ? 0xBB : ' '); vwf_at(9, (u8)(y0 + i)); while (*s) vwf_put((u8)*s++); } vwf_flush(); dr = 0; }
        idle(); if (pad_down & K_UP) { cur = (u8)((cur + n - 1) % n); dr = 1; sfx(SFX_CLICK); } if (pad_down & K_DOWN) { cur = (u8)((cur + 1) % n); dr = 1; sfx(SFX_CLICK); }
        if (mouse_dy) { static s16 acc; acc += mouse_dy; mouse_dy = 0; if (acc > 10) { acc = 0; if (cur < n - 1) { cur++; dr = 1; } } else if (acc < -10) { acc = 0; if (cur) { cur--; dr = 1; } } }
        if (pad_down & (K_A | K_C | K_START) || (mouse_down & MB_L)) { pad_down = 0; mouse_down = 0; break; }
        pad_down = 0; mouse_down = 0;
    }
    sfx(SFX_OK); if (!cine_on) talk_end(); return cur;
}
/* подряд идущие реплики не должны хлопать панелью: сценарий сам говорит, что разговор продолжается */
static u8 more_; void talk_more(void) { more_ = 1; } u8 script_next(void) { u8 m = more_; more_ = 0; return m; }
