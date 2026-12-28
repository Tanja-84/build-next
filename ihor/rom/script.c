/* script.c — разговоры в бою: портрет, пропорциональный текст на битовом холсте, выбор ответа. */
#include "script.h"
#include "vwf.h"
#include "pic.h"
#include "page.h"


static const Seg seg_battle[4] = {{T_ICON, 72}, {T_MINI, 80}, {T_FREE2, 16}, {T_FREE3, 40}};
static u8 talk_open, cvx = 10; u8 cine_skip, talk_ask;
#define HASTE 24                                              /* окно открылось под занесённой рукой: столько кадров щелчок ещё предназначен полю, а не словам */
static u16 talk_t0;
static void talk_port(u8 who, u8 fr) { if (who < CH_N) port_char(who, fr); }
/* страница читает это прямо из памяти: крупные субтитры и кнопки ответов для телефона */
const char *volatile sub_name, *volatile sub_text, *volatile sub_op[3]; volatile u8 sub_cur;
static u8 cur_who; const char *talk_cap;                    /* подпись золотом над словами рассказчика */
static void idle_only(void) { if (reel_tick) { reel_tick(); return; } spr_begin(); idle_draw(); frame_end(); }
static void idle(void) { vwf_flush(); idle_only(); }   /* холст уходит в видеопамять порциями: досылаем, пока ждём */
static void cells(u8 on) { /* клетки холста: на свои тайлы или на пустой */ u16 x, y, b[29]; for (y = 0; y < 7; y++) { for (x = 0; x < 29; x++) b[x] = on ? vwf_tile(y * 29 + x) : T_UI + UIT_FLAT; plane_map(VRAM_WINDOW, cvx, 21 + y, 29, 1, b, ATTR(0, 1, 0)); } }
static u8 inked;                                              /* на холсте есть слова */
static void wipe(void) { /* старые слова гаснут разом: чистые тайлы едут в видеопамять два-три кадра, и обрывков видно быть не должно */
    u8 k; u16 i, n;
    if (!inked) return; cells(0); vwf_reset(); inked = 0;
    for (k = 0; k < 4; k++) for (i = 0; i < seg_battle[k].n; i += n) { n = (u16)(seg_battle[k].n - i); if (n > 36) n = 36; while (dma_room() < n * 16) idle_only(); dma_push(vwf_blank, (u16)((seg_battle[k].base + i) * 32), (u16)(n * 16)); }
    cells(1);                                                 /* свои клетки холст получит тем же гашением, что и последние чистые тайлы */
}
static void talk_layout(u8 x0) { /* рамка и сетка холста; рассказчику портрет не нужен — текст стоит по центру */
    cvx = x0; plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL)); vwf_setup(29, 7, seg_battle, 4, 1, 2, NULL); inked = 1; wipe();
}
u8 say_turn, say_tap; void (*say_page_cb)(void);
static int pressed(void) { int p; if (reel_tick) { p = say_tap; say_tap = 0; return p || b_result != BR_RUN; } if (cine_on && (say_auto ? pad_down || mouse_down : pad_down & K_START)) cine_skip = 1; p = (pad_down & (K_A | K_C | K_START | K_B)) || (mouse_down & (MB_L | MB_R)); pad_down = pad_up = 0; mouse_down = 0; mouse_dx = mouse_dy = 0; return p && (u16)(vbl_count - talk_t0) >= HASTE; }
static void talk_begin(u8 who) {
    u16 x, y; u8 x0 = who == NARR ? 5 : 10;
    if (!talk_open) { talk_open = 1; talk_t0 = vbl_count; if (!reel_tick) mus_duck(1); hide_cursor = 1; port_forget(); if (!cine_on) idle_only(); pal_panel[48 + 4] = 0x0CE; cvx = 0; }      /* сперва уходят метки с мини-карты, потом она сама */
    if (cvx != x0) { talk_layout(x0); cur_who = 254; } else wipe();
    if (who == CH_CAST) { cur_who = who; return; }
    if (who == NARR) { if (cur_who != who && talk_cap) txt8n(VRAM_WINDOW, 5, 20, talk_cap, 3, 34); cur_who = who; return; }
    if (who != cur_who) {
        while (dma_room() < 576 + 6 * 34) idle_only(); port_char(who, 0); cur_who = who;      /* новое лицо и клетки под него — разом */
        for (y = 0; y < 6; y++) for (x = 0; x < 6; x++) plane_put(VRAM_WINDOW, 1 + x, 21 + y, ATTR(1, 1, T_PORT + y * 6 + x));
        txt8n(VRAM_WINDOW, 10, 20, chars[who].name, 3, 29);
    }
}
static void talk_end(void) { if (!talk_open) return; talk_open = 0; sub_text = NULL; cvx = 0; hide_cursor = 0; plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL)); mus_duck(0); if (!cine_on) { pal_panel[48 + 4] = 0xCCC; panel_restore(1); } }
void talk_drop(void) { talk_open = 0; sub_text = NULL; cvx = 0; hide_cursor = 0; }      /* экран уже погашен: забыть разговор, ничего не рисуя */
void talk_hush(void) { talk_end(); }                          /* кино: убрать слова, панель пуста */

u8 say_page;
/* набор текста: перенос по словам, постранично; '|' — новая страница, '\n' — новая строка */
static int turned(u16 t) { if (say_turn) { say_turn = 0; return 1; } return pressed() || (say_auto && t > say_auto); }       /* пора листать: нажали или, если листается само, вышло время */
static void more(u16 t) { if (!say_auto) plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, (t & 16) ? T_UI + UIT_FILL : T_UI + UIT_VRIVET)); }
static void type_text(u8 who, const char *s, u8 lines, int hold) {
    u16 blip = 0, blink = 60; u8 fast = 0;
    wipe(); inked = 1; say_page = 0; if (say_page_cb) say_page_cb();
    while (*s) {
        if (reel_tick && b_result) return;
        if (*s == '|') { s++; goto page; }
        if (*s == '\n') { s++; if (!vwf_nl(lines)) goto page; continue; }
        if (*s == ' ') { vwf_put(' '); s++; continue; }
        { const char *e = s; while (*e && *e != ' ' && *e != '\n' && *e != '|') e++; if (vwf_x() + vwf_word(s) > vwf_wd() && vwf_x()) if (!vwf_nl(lines)) goto page;
          while (s < e) {
              u8 c = (u8)*s++; vwf_put(c);
              if (!fast) { vwf_flush(); if (!(blip++ & 1)) { if (who != NARR) blip_voice(who == CH_CAST ? CH_NEWS : who, c); else if (blip & 2) sfx(SFX_TYPE); } talk_port(who, (blip >> 1) & 1); idle(); if (pressed()) fast = 1; if (c == '.' || c == '!' || c == '?' || c == 0x85) { u16 k; talk_port(who, 0); for (k = 0; k < 9 && !fast; k++) { idle(); if (pressed()) fast = 1; } } }
          } }
        continue;
    page:
        vwf_flush(); talk_port(who, 0); { u16 t = 0; while (!turned(t)) { more(t++); idle(); } } plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, vwf_tile(6 * 29 + 28)));
        if (cine_skip && cine_on) return; sfx(SFX_PAGE); wipe(); inked = 1; fast = 0; say_page++; if (say_page_cb) say_page_cb();
    }
    vwf_flush(); talk_port(who, 0); idle();
    if (hold) { u16 t = 0; while (!turned(t)) { if (!--blink) { blink = (u16)(90 + (rnd() & 127)); talk_port(who, 2); } else if (blink > 80 && !(blink & 7)) talk_port(who, 0); more(t++); idle(); } plane_put(VRAM_WINDOW, cvx + 28, 27, ATTR(0, 1, vwf_tile(6 * 29 + 28))); }
}
static void say_it(u8 who, const char *t) { talk_begin(who); sub_name = who == NARR ? talk_cap : chars[who == CH_CAST ? CH_NEWS : who].name; sub_text = t; type_text(who, t, 5, 1); sub_text = NULL; }
static NOINLINE void say_keys(u8 who, const char *t) { char b[256]; say_it(who, keyed(b, t, sizeof b)); }
void say(u8 who, const char *t) { const char *p; if (cine_on && cine_skip) return; for (p = t; *p; p++) if (*p == '^') { say_keys(who, t); return; } say_it(who, t); }
u8 ask(u8 who, const char *t, const char *a, const char *b, const char *c) {
    const char *op[3]; u8 n = c ? 3 : 2, cur = 0, i, y0, dr = 1, ok; u16 t0; cine_skip = 0; op[0] = a; op[1] = b; op[2] = c; talk_begin(who); sub_name = who == NARR ? talk_cap : chars[who].name; sub_text = t; type_text(who, t, (u8)(5 - n), 0); y0 = (u8)(5 - n);
    talk_ask = n; for (i = 0; i < 3; i++) sub_op[i] = i < n ? op[i] : NULL; if (cine_on) ptr_load();
    for (t0 = vbl_count;;) {
        if (dr) { for (i = 0; i < n; i++) { const char *s = op[i]; u8 keep[32 * 11]; vwf_at(0, (u8)(y0 + i)); vwf_edit(keep); vwf_put(i == cur ? 0xBB : ' '); vwf_at(9, (u8)(y0 + i)); while (*s) vwf_put((u8)*s++); vwf_done(); } vwf_flush(); sub_cur = cur; dr = 0; }
        vwf_flush(); spr_begin(); if (cine_on) ptr_draw(); else menu_sprites(0); idle_draw(); frame_end(); ok = (u16)(vbl_count - t0) >= HASTE;      /* ответ решает судьбы: нечаянным щелчком его не дают */
        if (pad_down & K_UP) { cur = (u8)((cur + n - 1) % n); dr = 1; sfx(SFX_CLICK); } if (pad_down & K_DOWN) { cur = (u8)((cur + 1) % n); dr = 1; sfx(SFX_CLICK); }
        if (ptr_move() || (mouse_down & MB_L)) { s16 k = (s16)(cur_y - 169 - y0 * 11); if (k >= 0 && (k /= 11) < n) { if (k != cur) { cur = (u8)k; dr = 1; sfx(SFX_CLICK); } if (mouse_down & MB_L && ok) { mouse_down = 0; break; } } }      /* указатель выбирает строку сам */
        if (pad_down & (K_A | K_C | K_START) && ok) { pad_down = 0; mouse_down = 0; break; }
        pad_down = 0; mouse_down = 0;
    }
    sub_text = NULL; for (i = 0; i < 3; i++) sub_op[i] = NULL;
    talk_ask = 0; sfx(SFX_OK); return cur;
}
/* в бою панель возвращается, когда сценарий отработал кадр: подряд идущие реплики ею не хлопают */
void talk_sweep(void) { if (talk_open && !cine_on && !reel_tick) talk_end(); }
