/* battle.c — бой целиком: подготовка, кадр, пауза, итог; и слова сценария. */
#include "battle.h"
#include "hero.h"
#include "ui.h"
#include "script.h"

u8 b_result, b_pause; u32 b_frame; u16 b_time; u8 difficulty = 1, hide_cursor; const Battle *cur_battle;
const char *goal_line[7]; static char goal_txt[6][20];
Pt pts[6]; Pt *ptp = pts; s16 ms_var[8]; u16 ms_flag;
static u8 cine;                                              /* сценка: управление отобрано */
static const char *lose_why;

const u16 uni_pal[16] = {0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0, 0, 0, 0x48E, 0xEC4};
static void side_pal(u16 line, u8 fac) { u16 c[16], i; copy_words(c, uni_pal, 16); for (i = 0; i < 3; i++) c[11 + i] = team_ramp[fac][i]; pal_set(line, c); }

/* один кадр мира; ввод — по желанию */
void dbg_tick(void);
static void step(int input) {
    dbg_tick();
    if (input) ctrl_tick();
    units_tick(); blds_tick(); fx_tick(); heroes_tick(); ai_tick();
    map_view();
    spr_begin(); panel_sprites(); scene_draw();
    panel_tick(); if (b_frame & 1) mini_tick();
    path_idle();
    frame_end();
    b_frame++; if (!(b_frame % 60)) b_time++;
}
void run_frames(u16 n) { u8 h = hide_cursor; hide_cursor = 1; while (n-- && !b_result) step(0); hide_cursor = h; pad_down = pad_up = 0; mouse_dx = mouse_dy = 0; mouse_down = 0; }
void cam_pan(u16 c, u8 sp) {
    s16 tx = (s16)(CX(c) * 16 + 8 - 160), ty = (s16)(CY(c) * 16 + 8 - 80); u16 guard = 600; u8 h = hide_cursor; hide_cursor = 1;
    while (guard-- && !b_result) {
        s16 ox = cam_x, oy = cam_y, dx = tx - cam_x, dy = ty - cam_y, sx = dx >> 4, sy = dy >> 4; if (dx > 0 && !sx) sx = 1; if (dy > 0 && !sy) sy = 1;
        if (sx > sp) sx = sp; if (sx < -(s16)sp) sx = -(s16)sp; if (sy > sp) sy = sp; if (sy < -(s16)sp) sy = -(s16)sp;
        cam_x += sx; cam_y += sy; cam_clamp(); step(0); if (cam_x == ox && cam_y == oy) break;
        if (pad_down & K_START) { pad_down = 0; cam_x = tx; cam_y = ty; cam_clamp(); }
    }
    hide_cursor = h; pad_down = pad_up = 0;
}
void letterbox(int on) { cine = (u8)on; hide_cursor = (u8)on; }
void script_reset(void) { memset(pts, 0, sizeof pts); memset(ms_var, 0, sizeof ms_var); ms_flag = 0; cine = 0; hide_cursor = 0; lose_why = NULL; }
void victory(void) { if (!b_result) b_result = BR_WIN; }
void defeat(const char *w) { if (!b_result) { b_result = BR_LOSE; lose_why = w; } }

/* ---------- цели ---------- */
void goals_clear(void) { u16 i; for (i = 0; i < 7; i++) goal_line[i] = NULL; panel_refresh(); }
void goal_set(u8 i, const char *s) { char *d = goal_txt[i]; u16 n = 0; *d++ = 0x95; while (*s && n < 17) { *d++ = *s++; n++; } *d = 0; goal_line[i] = goal_txt[i]; panel_refresh(); }
void goal_done(u8 i) { goal_txt[i][0] = '+'; panel_refresh(); sfx(SFX_LEVEL); msg("ЦЕЛЬ ВЫПОЛНЕНА"); }
void goal_fail(u8 i) { goal_txt[i][0] = '-'; panel_refresh(); }

/* ---------- расстановка ---------- */
Unit *put(u8 t, u8 sd, u8 x, u8 y) { return unit_new(t, sd, CELL(x, y)); }
void puts_n(u8 t, u8 sd, u8 x, u8 y, u8 n) { while (n--) unit_new(t, sd, CELL(x, y)); }
Bld *put_b(u8 t, u8 sd, u8 x, u8 y) { return bld_new(t, sd, x, y, 1); }
void put_wall(u8 sd, u8 x0, u8 y0, u8 x1, u8 y1) { u8 x, y; for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) wall_put(sd, CELL(x, y)); }
void herd(u8 t, u8 x, u8 y, u8 n) { while (n--) unit_new(t, UTYPE(&(Unit){.type = t})->fl & UF_NOATK ? SD_NEUT : SD_WILD, (u16)(CELL(x, y) + rnd_n(5) - 2 + ((s16)rnd_n(5) - 2) * MW)); }
void squad(u8 sd, const char *s, u8 x, u8 y, u8 tag) {
    static const char roles[] = "QIRMHSCFB"; u8 f = side[sd].fac;
    for (; *s; s++) { u8 r = 0, t; Unit *u; while (roles[r] && roles[r] != *s) r++; t = *s == 'Z' ? UG_N_ZOMBIE : *s == 'X' ? UG_N_BLOAT : *s == 'P' ? UG_N_PEASANT : *s == 'W' ? UG_N_WOLF : *s == 'D' ? UG_N_SPIDER : (u8)(f * 9 + r); u = unit_new(t, sd, CELL(x, y)); if (u) u->tag = tag; }
}
void squad_go(u8 sd, u8 tag, u8 o, u8 x, u8 y, u8 tg) { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && units[i].tag == tag) order(&units[i], o, CELL(x, y), tg); }
void mission_wave(u8 sd, const char *s, u8 x, u8 y, u8 tx, u8 ty) { squad(sd, s, x, y, 90); squad_go(sd, 90, O_AMOVE, tx, ty, 0); }
u16 count_near(u8 sd, u8 x, u8 y, u8 r) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && dist_cells(units[i].cell, CELL(x, y)) <= r) n++; return n; }
u16 count_tag(u8 t) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag == t) n++; return n; }
u16 count_type(u8 sd, u8 t) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && units[i].type == t) n++; return n; }
u16 army_of(u8 sd) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && !(UTYPE(&units[i])->fl & UF_NOATK)) n++; return n; }
void convert_all(u8 a, u8 b) { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == a) unit_convert(&units[i], b); for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].side == a) { Bld *q = &blds[i]; side[a].nbld--; side[b].nbld++; q->side = b; if (side[b].share) fog_eye(CELL(q->x + 1, q->y + 1), btype[q->type].sight, 1); { s16 j; for (j = -2; j <= q->h; j++) map_dirty(q->x, (s16)(q->x + q->w), (s16)(q->y + j)); } if (q->type == BT_HQ) { side[a].cap -= 12; side[b].cap += 12; } else if (q->type == BT_MEAT) { side[a].cap -= 10; side[b].cap += 10; } } blds_have(); }
Unit *hero_unit(u8 h) { return herob[h].unit ? &units[herob[h].unit] : NULL; }
int hero_near(u8 h, u8 x, u8 y, u8 r) { const Unit *u = hero_unit(h); return u && dist_cells(u->cell, CELL(x, y)) <= r; }

/* ---------- пауза: меню в нижней панели ---------- */
static void pause_menu(void) {
    static const char *const it[5] = {"ПРОДОЛЖИТЬ", "МУЗЫКА", "ЗВУКИ", "НАЧАТЬ ЗАНОВО", "ОТСТУПИТЬ"}; u8 cur = 0, i, redraw = 1; char s[24], *d;
    mus_duck(1); sfx(SFX_PAGE); pad_down = pad_up = 0; mouse_down = 0;
    for (;;) {
        if (redraw) {
            plane_rect(VRAM_WINDOW, 9, 21, 31, 7, ATTR(0, 1, T_UI + UIT_FLAT)); txt8n(VRAM_WINDOW, 10, 21, "ПАУЗА", 0, 9); txt8n(VRAM_WINDOW, 17, 21, cur_battle->title, 0, 22);
            for (i = 0; i < 5; i++) { d = fmt_s(s, i == cur ? "> " : "  "); d = fmt_s(d, it[i]); if (i == 1) fmt_s(d, opt_music ? ": ДА" : ": НЕТ"); if (i == 2) fmt_s(d, opt_sfx ? ": ДА" : ": НЕТ"); txt8n(VRAM_WINDOW, 10, 22 + i, s, i == cur ? 0 : 3, 20); }
            redraw = 0;
        }
        spr_begin(); scene_draw(); frame_end();
        if (pad_down & K_UP) { cur = (u8)((cur + 4) % 5); redraw = 1; sfx(SFX_CLICK); }
        if (pad_down & K_DOWN) { cur = (u8)((cur + 1) % 5); redraw = 1; sfx(SFX_CLICK); }
        if (mouse_dx || mouse_dy) { cur_x += mouse_dx; cur_y += mouse_dy; mouse_dx = mouse_dy = 0; cur_x = cur_x < 0 ? 0 : cur_x > 319 ? 319 : cur_x; cur_y = cur_y < 0 ? 0 : cur_y > 223 ? 223 : cur_y; if (cur_y >= 176 && cur_y < 216) { i = (u8)((cur_y - 176) >> 3); if (i != cur) { cur = i; redraw = 1; } } }
        if (pad_down & K_B) { pad_down = 0; break; }
        if ((pad_down & (K_A | K_START | K_C)) || (mouse_down & MB_L)) { u16 st = pad_down & K_START; pad_down = 0; mouse_down = 0; if (cur == 0 || st) break; if (cur == 1) { opt_music ^= 1; if (!opt_music) mus_stop(); else mus_play(cur_battle->music); } else if (cur == 2) opt_sfx ^= 1; else { b_result = cur == 3 ? BR_RESTART : BR_QUIT; break; } redraw = 1; sfx(SFX_CLICK); }
        pad_down = pad_up = 0; mouse_down = 0;
    }
    b_pause = 0; sfx(SFX_BACK); mus_duck(0); panel_restore(); pad_down = pad_up = 0; mouse_down = 0;
}

/* ---------- отклики ---------- */
static u32 alarm_at;
void ai_alarm(u16 c) { if (b_frame - alarm_at < 700 && alarm_at) return; alarm_at = b_frame + 1; msg_at("НАС БЬЮТ!", c); sfx(SFX_ALARM); voice(VO_ALARM); }

/* ---------- бой ---------- */
static void banner(int win) { /* крупная строка на слое A поверх поля */
    const char *s = win ? "ПОБЕДА" : "ПОРАЖЕНИЕ", *q = win ? "ВЫЖИВШИЕ ПОЛУЧАТ ЕЩЁ ОДНУ ВОЙНУ" : lose_why ? lose_why : "ЗАТО КАКИЕ БЫЛИ ПЛАНЫ"; u16 i, n = slen(s), m = slen(q), y = (u16)((cam_y >> 3) + 9), x = (u16)((cam_x >> 3) + 20);
    for (i = 0; i < 40; i++) { plane_put(VRAM_PLANE_A, x - 20 + i, y - 1, ATTR(0, 1, T_SHROUD)); plane_put(VRAM_PLANE_A, x - 20 + i, y, ATTR(0, 1, T_SHROUD)); plane_put(VRAM_PLANE_A, x - 20 + i, y + 1, ATTR(0, 1, T_SHROUD)); plane_put(VRAM_PLANE_A, x - 20 + i, y + 2, ATTR(0, 1, T_SHROUD)); }
    { char t[2] = {0, 0}; for (i = 0; i < n; i++) { t[0] = s[i]; txt8(VRAM_PLANE_A, (u16)(x - n + i * 2), y, t, 2); } } txt8(VRAM_PLANE_A, (u16)(x - (m >> 1)), (u16)(y + 1), q, 2);
}
BStat bstat;
u8 battle_run(const Battle *b) {
    u16 i; static const u8 col[7] = {2, 3, 3, 3, 3, 3, 1};
    pal_black(); pal_fade(14); while (pal_busy()) { spr_begin(); frame_end(); }
again:
    cur_battle = b; display_off(); split_off(); hs_mode = 0; vdp_ctrl(0x9200); spr_begin();
    vram_fill(VRAM_PLANE_A, 0, 0x800); vram_fill(VRAM_PLANE_B, 0, 0x800); vram_fill(VRAM_WINDOW, 0, 0x800);
    font_load(2); txt_blank = T_UI + UIT_FLAT; dma_now(A16(FX_TILES), T_FX * 32, FX_TILES_SIZE / 2); dma_now(A16(SHROUD_TILES), T_SHROUD * 32, SHROUD_TILES_SIZE / 2);
    b_result = BR_RUN; b_frame = 0; b_time = 0; b_pause = 0; alarm_at = 0; shake = 0; maggot_on = 0;
    script_reset(); goals_clear(); tech_mask = b->tech; memset(side, 0, sizeof side);
    for (i = 0; i < NSIDE; i++) { side[i].fac = b->fac[i]; side[i].pal = i == SD_ME ? 2 : i >= SD_E1 && i <= SD_E3 ? 3 : 1; side[i].cap = i == SD_ME ? 4 : 60; side[i].handicap = 8; }
    side[SD_WILD].pal = side[SD_NEUT].pal = side[SD_ALLY].pal = 1; side[SD_X].pal = 3; side[SD_ME].share = side[SD_ALLY].share = 1;
    side[SD_ME].foe = 1 << SD_E1 | 1 << SD_E2 | 1 << SD_E3 | 1 << SD_WILD | 1 << SD_X; side[SD_ALLY].foe = side[SD_ME].foe;
    side[SD_E1].foe = side[SD_E2].foe = side[SD_E3].foe = 1 << SD_ME | 1 << SD_ALLY | 1 << SD_X; side[SD_WILD].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_X].foe = 0x3E; side[SD_ME].ichor = b->ichor;
    if (difficulty == 0) side[SD_ME].ichor += b->ichor >> 1;
    (void)col;
    map_gfx_load(b->biome); side_pal(1, b->pal1); side_pal(2, b->fac[SD_ME]); side_pal(3, b->pal3);
    heroes_reset(); units_reset(); blds_reset(); gfx_reset(); look_reset(); bld_tiles_reset(); memset(fxs, 0, sizeof fxs); memset(shots, 0, sizeof shots);
    map_load(A8(b->map_off), b->w, b->h, b->biome);
    ai_init(); cam_center(b->start); ctrl_init(); panel_init();
    b->setup();
    vdp_ctrl(0x9294); sh_mode(1); split_on(158); map_redraw(); pal_now(); { u16 k; for (k = 0; k < 64; k++) pal_cur[k] = 0; } pal_fade(21);
    for (i = 0; i < 40; i++) { mini_tick(); }
    for (i = 0; i < 12; i++) { map_view(); spr_begin(); scene_draw(); panel_tick(); mini_tick(); frame_end(); if (i == 3) display_on(); }
    mus_play(b->music);
    while (!b_result) { step(!cine); if (b->script && !b_result) b->script(); if (b_pause) pause_menu(); }
    if (b_result == BR_RESTART) { pal_black(); pal_fade(14); while (pal_busy()) { spr_begin(); scene_draw(); frame_end(); } goto again; }
    if (b_result != BR_QUIT) {
        mus_play(b_result == BR_WIN ? MUS_WIN : MUS_LOSE); voice(b_result == BR_WIN ? VO_WIN : VO_LOSE); sel_clear(); place_bt = 255; cmd_wait = 0; hide_cursor = 1; run_quiet(30); banner(b_result == BR_WIN); pad_down = 0; mouse_down = 0;
        for (i = 0; i < 420; i++) { spr_begin(); fx_tick(); scene_draw(); frame_end(); if (i > 60 && ((pad_down & (K_A | K_START | K_C)) || (mouse_down & MB_L))) break; }
    }
    bstat.kills = side[SD_ME].kills; bstat.lost = side[SD_ME].lost; bstat.razed = side[SD_E1].razed + side[SD_E2].razed + side[SD_E3].razed; bstat.mined = side[SD_ME].mined; bstat.time = b_time;
    mus_fade(); pal_black(); pal_fade(21); while (pal_busy()) { spr_begin(); scene_draw(); frame_end(); }
    display_off(); split_off(); sh_mode(0); vdp_ctrl(0x9200); spr_begin(); hide_cursor = 0; pad_down = pad_up = 0; txt_blank = 0;
    return b_result;
}
void run_quiet(u16 n) { while (n--) { units_tick(); fx_tick(); map_view(); spr_begin(); scene_draw(); panel_tick(); frame_end(); b_frame++; } }
