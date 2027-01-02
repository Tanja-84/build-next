/* battle.c — бой целиком: подготовка, кадр, пауза, итог; и слова сценария. */
#include "battle.h"
#include "vwf.h"
#include "hero.h"
#include "ui.h"
#include "script.h"
#include "pic.h"
#include "page.h"
#include "game.h"

u8 b_result, b_pause; u32 b_frame; u16 b_time; u8 difficulty = 1, hide_cursor; const Battle *cur_battle;
const char *goal_line[7]; static char goal_txt[6][20];
Pt pts[6]; Pt *ptp = pts; s16 ms_var[8]; u16 ms_flag;
static u8 cine;                                              /* сценка: управление отобрано */
static const char *lose_why;

const u16 uni_pal[16] = {0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0, 0, 0, 0x48E, 0xEC4};
static void side_pal(u16 line, u8 fac) { u16 c[16], i; copy_words(c, uni_pal, 16); for (i = 0; i < 3; i++) c[11 + i] = team_ramp[fac][i]; pal_set(line, c); }

/* один кадр мира; ввод — по желанию */
void dbg_tick(void); void dish_pre(void); void dish_apply(void);
static void feed_tick(void) { u16 i; if ((side[SD_ME].b_fl & BFL_REGEN) && !(b_frame & 127)) for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == SD_ME && u->hp < u->maxhp) { u->hp += 2 + (u->maxhp >> 6); if (u->hp > u->maxhp) u->hp = u->maxhp; } } }
/* диктор: не частит и не перебивает живых */
void announce(u8 v) { static u32 at[3]; u8 k = v == VO_NOICHOR ? 1 : v == VO_NOMEAT ? 2 : 0; if (voice_busy() || (at[k] && b_frame >= at[k] && b_frame - at[k] < 480)) return; at[k] = b_frame + 1; voice(v); }
/* хозяйственный тупик: нет ни сборщика, ни денег на него — дают в долг */
/* ихор живой: жилы бьются, как пульс, — «тук-тук» и пауза */
static void pulse_tick(void) {
    static const u8 k[32] = {1, 2, 2, 1, 0, 0, 1, 1, 1, 0}; static const u16 tone[3] = {0x0AE, 0x0CE, 0x2EE}; u16 v = tone[k[(b_frame >> 2) & 31]];
    if ((b_frame & 3) || pal_busy() || pal_dst[14] == v) return;
    pal_dst[14] = pal_cur[14] = v; pal_dirty = 1;
}
static void credit_tick(void) {
    static u16 wait; Side *s = &side[SD_ME]; u16 i, q, ref = 0, hq = 0; u8 pend = 0, hv = (u8)(s->fac * 9 + R_HARV);
    if (b_frame & 255) return;
    if (b_frame < 1024) wait = 0;
    if (wait) { wait--; return; }
    if (s->ntype[R_HARV] || !(tech_mask & (1ul << BT_REF)) || !(tech_mask & TECH_ROLE(R_HARV))) return;
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; if (b->state == BS_FREE || b->side != SD_ME) continue; if (b->type == BT_HQ) hq = i; if (b->type == BT_REF) { if (b->state != BS_WORK) return; ref = i; } for (q = 0; q < b->qn; q++) if (b->queue[q] == hv) pend = 1; }
    if (pend || !hq) return;
    if (ref) { if (s->ichor >= utype[hv].cost) return; { const Bld *b = &blds[ref]; Unit *u = unit_new(hv, SD_ME, free_near(CELL(b->x + 1, b->y + b->h), PB_FOOT, 6)); if (u) { order(u, O_HARVEST, u->cell, 0); msg_at("СОСЕДИ ДАЛИ ТЕЛЕГУ В ДОЛГ", u->cell); sfx(SFX_COIN); wait = 20; } } }
    else if (s->ichor < btype[BT_REF].cost) { s->ichor = btype[BT_REF].cost; msg("БАНК ДАЛ В ДОЛГ. ПОД ГОЛОВУ"); sfx(SFX_COIN); wait = 60; }
}
/* Мир идёт 60 шагов в секунду. Не успели к лучу — следующий шаг не рисуем: картинка пожертвует кадром, время — нет.
 * Опоздавший кадр луча не ждёт: его заберёт ближайшее гашение, а мир тем временем считает дальше. */
static u16 due; static u8 skipped, mini_t, sec_t;
#ifdef DEBUG
extern volatile u16 dbg_sync;                                  /* стенд: каждый шаг мира рисуется, и ничто не зависит от скорости (tools/xcheck/frames.py) */
#define LATE (!dbg_sync && (s16)(vbl_count - due) >= 0)
#else
#define LATE ((s16)(vbl_count - due) >= 0)
#endif
static void step(int input) {
    dbg_tick(); talk_sweep();
    if (input) ctrl_tick();
    if (!puppets) units_tick();
    blds_tick(); fx_tick(); if (!puppets) { heroes_tick(); ai_tick(); feed_tick(); credit_tick(); } pulse_tick();
    due++;
    if (LATE && !skipped) { skipped = 1; if (!reel_tick) panel_tick(); }
    else {
        int late; skipped = 0; frame_sync(); rush = LATE; map_view(); rush = 0;
        spr_begin(); if (!reel_tick) panel_sprites(); scene_draw();
        if (!reel_tick) { panel_tick(); if (++mini_t & 1) mini_tick(); }          /* в хронике панель занята словами диктора */
        late = LATE; path_idle(late); if (late) frame_post(); else frame_end();
        { s16 debt = (s16)(vbl_count - due); if (debt > 2) due = (u16)(vbl_count - 2); else if (debt < 0) due = vbl_count; }     /* больше двух кадров не навёрстываем, но и не прощаем: лёгкий шаг после тяжёлого луча не ждёт */
    }
    b_frame++; if (++sec_t == 60) { sec_t = 0; b_time++; }
}
void run_frames(u16 n) { u8 h = hide_cursor; hide_cursor = 1; while (n-- && !b_result) step(0); hide_cursor = h; if (reel_tick) return; pad_down = pad_up = 0; mouse_dx = mouse_dy = 0; mouse_down = 0; }     /* хронике нажатия нужны: они её обрывают */
void cam_pan(u16 c, u8 sp) {
    s16 tx = (s16)(CX(c) * 16 + 8 - 160), ty = (s16)(CY(c) * 16 + 8 - FIELD_H / 2); u16 guard = 600; u8 h = hide_cursor; hide_cursor = 1;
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
void goal_set(u8 i, const char *s) { /* перерисовка — только если строка и правда другая */
    char *d = goal_txt[i]; u16 n = 0; u8 ch = goal_line[i] != goal_txt[i] || *d != (char)0x95; *d++ = (char)0x95;
    while (*s && n < 17) { if (*d != *s) { *d = *s; ch = 1; } d++; s++; n++; }
    if (*d) { *d = 0; ch = 1; }
    goal_line[i] = goal_txt[i]; if (ch) panel_goals();
}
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
void squad_go(u8 sd, u8 tag, u8 o, u8 x, u8 y, u8 tg) { u16 i, k = 1 << 8; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && units[i].tag == tag) { if (tg) order(&units[i], o, CELL(x, y), tg); else order_slot(&units[i], o, CELL(x, y), &k); } }
void mission_wave(u8 sd, const char *s, u8 x, u8 y, u8 tx, u8 ty) { char t[24]; u8 n = 0, i; for (i = 0; s[i] && n < 22; i++) { if (difficulty == 0 && (i & 3) == 3) continue; t[n++] = s[i]; if (difficulty == 2 && (i % 5) == 1) t[n++] = s[i]; } t[n] = 0; for (i = 1; i <= unit_hi; i++) if (units[i].tag == 91 && units[i].side == sd) units[i].tag = 90; squad(sd, t, x, y, 91); squad_go(sd, 91, O_AMOVE, tx, ty, 0); }
int come(u8 bit, u16 c, u8 r) { u8 h; if (ms_flag & (1 << bit)) return 0; for (h = 0; h < NHERO; h++) if (herob[h].unit && dist_cells(units[herob[h].unit].cell, c) <= r) { ms_flag |= (u16)(1 << bit); return 1; } return 0; }
INLINE int near_cell(u16 a, u16 b, u8 r) { s16 dx = (s16)((a & 63) - (b & 63)); if (dx > (s16)r || dx < -(s16)r) return 0; return dist_cells(a, b) <= r; }
u16 count_near(u8 sd, u8 x, u8 y, u8 r);
u16 mine_near(u16 c, u8 r) { return count_near(SD_ME, XY(c), r); }
u16 foes_near(u16 c, u8 r) { u16 n = 0; u8 foe = side[SD_ME].foe; const Unit *u = &units[1], *e = &units[unit_hi]; for (; u <= e; u++) if ((foe >> u->side & 1) && ALIVE(u) && near_cell(u->cell, c, r) && !(UTYPE(u)->fl & UF_NOATK)) n++; return n; }
Unit *tag_unit(u8 t) { Unit *u = &units[1], *e = &units[unit_hi]; for (; u <= e; u++) if (u->tag == t && ALIVE(u)) return u; return NULL; }
void tag_side(u8 t, u8 sd) { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag == t && units[i].side != sd) { unit_convert(&units[i], sd); units[i].tag = t; } }
void tag_rm(u8 t) { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag == t) unit_remove(&units[i]); }
u16 tag_near(u8 t, u16 c, u8 r) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag == t && dist_cells(units[i].cell, c) <= r) n++; return n; }
void tag_go(u8 t, u8 o, u16 c) { u16 i, k = 1 << 8; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag == t) order_slot(&units[i], o, c, &k); }
void team_colors(u8 a, u8 f) { u16 i; for (i = 0; i < 3; i++) { pal_dst[16 + 11 + i] = pal_cur[16 + 11 + i] = team_ramp[a][i]; pal_dst[48 + 11 + i] = pal_cur[48 + 11 + i] = team_ramp[f][i]; } pal_dirty = 1; }
void gate_open(u16 c, u8 w, u8 h) { u8 x, y; for (y = 0; y < h; y++) for (x = 0; x < w; x++) { u16 q = (u16)(c + x + y * MW); if (m_bld[q] & BC_WALL) m_bld[q] = 0; ter_set(q, rnd() & 1 ? CELL_RUBBLE0 : CELL_BASE1); map_pass(q); fx_cell(UG_FX_DUST, q, 5); } map_redraw(); sfx(SFX_CRUMBLE); }
void goal_num(u8 i, const char *s, u16 a, u16 b) { char t[24], *d = fmt_s(t, s); *d++ = ' '; d = fmt_u(d, a); *d++ = '/'; fmt_u(d, b); goal_set(i, t); }
void goal_time(u8 i, const char *s, u16 n) { char t[24], *d = fmt_s(t, s); *d++ = ' '; d = fmt_u(d, n / 60); *d++ = ':'; *d++ = (char)('0' + n % 60 / 10); *d++ = (char)('0' + n % 10); *d = 0; goal_set(i, t); }
void feast(u16 c) { u16 q; for (q = 0; q < ring_cnt[6]; q++) { u16 k = (u16)(c + ((const s16 *)A16(RING_OFF))[q]); if (k < MCELLS && m_unit[k] && (units[m_unit[k]].side == SD_ME || units[m_unit[k]].side == SD_ALLY)) { Unit *u = &units[m_unit[k]]; u->hp = u->maxhp; if (u->vis) fx_new(UG_FX_HEAL, u->x >> 4, u->y >> 4, 6, 2); } } sfx(SFX_HEAL); }
int gone(u8 sd) { return !side[sd].nbld && !side[sd].nunit; }
void base_put(u8 sd, u16 c, const char *b, const char *army) { /* ставит по спирали вокруг цитадели, оставляя проходы */
    static const char k[] = "HMBRSWTDFA"; static const u8 ty[10] = {BT_HQ, BT_MEAT, BT_BARR, BT_REF, BT_STAB, BT_WORK, BT_TOWER, BT_DOCK, BT_MAST, BT_ALTAR}; u8 x = (u8)CX(c), y = (u8)CY(c); const s16 *rg = (const s16 *)A16(RING_OFF); Unit *u; u8 seen = side[sd].share && sd == SD_ME;
    for (; *b; b++) { u8 i = 0, t; u16 q; while (k[i] && k[i] != *b) i++; if (!k[i]) continue; t = ty[i];
        if (t == BT_HQ) { put_b(t, sd, (u8)(x - 1), (u8)(y - 1)); continue; }
        for (q = ring_cnt[t == BT_TOWER ? 4 : 2]; q < ring_cnt[10]; q++) { u16 p = (u16)(c + rg[q]), a, bad = 0; s16 px, py; if (p >= MCELLS) continue; px = (s16)CX(p); py = (s16)CY(p); if (ABS(px - x) > 10 || px < 2 || py < 3) continue; if (seen) { u16 m; for (m = 0; m < 9; m++) m_fog[(CELL(px + m % 3, py + m / 3)) & 4095] |= FOG_SEEN; }
            if (!bld_can(sd, t, (u16)px, (u16)py)) continue; if (t != BT_DOCK) for (a = 0; a < 25; a++) { s16 qx = (s16)(px - 1 + a % 5), qy = (s16)(py - 1 + a / 5); if (qx > px + btype[t].w || qy > py + btype[t].h) continue; if (m_bld[CELL(qx, qy)]) bad = 1; } if (bad) continue;
            put_b(t, sd, (u8)px, (u8)py); break; }
        if (t == BT_REF && (u = unit_new((u8)(side[sd].fac * 9 + R_HARV), sd, (u16)(c + 3 * MW)))) order(u, O_HARVEST, u->cell, 0); }
    if (army) squad(sd, army, (u8)(x + 1), (u8)(y + 3), 0);
}
u16 count_near(u8 sd, u8 x, u8 y, u8 r) { u16 n = 0, c = CELL(x, y); const Unit *u = &units[1], *e = &units[unit_hi]; for (; u <= e; u++) if (u->side == sd && ALIVE(u) && near_cell(u->cell, c, r)) n++; return n; }
u16 count_tag(u8 t) { const Unit *u = &units[1], *e = &units[unit_hi]; u16 n = 0; for (; u <= e; u++) if (u->tag == t && ALIVE(u)) n++; return n; }
u16 count_type(u8 sd, u8 t) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && units[i].type == t) n++; return n; }
u16 army_of(u8 sd) { u16 i, n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == sd && !(UTYPE(&units[i])->fl & UF_NOATK)) n++; return n; }
void convert_all(u8 a, u8 b) { u16 i; blds_moved = 1; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == a) unit_convert(&units[i], b); for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].side == a) { Bld *q = &blds[i]; side[a].nbld--; side[b].nbld++; q->side = b; if (side[b].share) fog_eye(CELL(q->x + 1, q->y + 1), btype[q->type].sight, 1); { s16 j; for (j = -2; j <= q->h; j++) map_dirty(q->x, (s16)(q->x + q->w), (s16)(q->y + j)); } if (q->type == BT_HQ) { side[a].cap -= 12; side[b].cap += 12; } else if (q->type == BT_MEAT) { side[a].cap -= 10; side[b].cap += 10; } } blds_have(); }
Unit *hero_unit(u8 h) { return herob[h].unit ? &units[herob[h].unit] : NULL; }
int hero_near(u8 h, u8 x, u8 y, u8 r) { const Unit *u = hero_unit(h); return u && dist_cells(u->cell, CELL(x, y)) <= r; }

/* ---------- пауза: меню в нижней панели ---------- */
static void pause_menu(void) {
    static const char *const it[5] = {"ПРОДОЛЖИТЬ", "МУЗЫКА", "ЗВУКИ", "НАЧАТЬ ЗАНОВО", "ОТСТУПИТЬ"}; u8 cur = 0, i, redraw = 1, sure = 0, was = (u8)(opt_music * 2 + opt_sfx); char s[40], *d; s16 k; int go;
    mus_duck(1); sfx(SFX_PAGE); pad_down = pad_up = 0; mouse_down = 0;
    for (;;) {
        if (redraw) {
            plane_rect(VRAM_WINDOW, 21, 20, 18, 1, ATTR(0, 1, T_UI + UIT_FLAT)); plane_rect(VRAM_WINDOW, 9, 21, 30, 6, ATTR(0, 1, T_UI + UIT_FLAT)); d = fmt_s(s, "ПАУЗА. "); fmt_s(d, cur_battle->title); rail_tag(8, 10, s, 0);
            for (i = 0; i < 5; i++) { d = fmt_s(s, i == cur ? "> " : "  "); d = fmt_s(d, it[i]); if (i == 1) fmt_s(d, opt_music ? ": ДА" : ": НЕТ"); if (i == 2) fmt_s(d, opt_sfx ? ": ДА" : ": НЕТ"); if (i == cur && sure) fmt_s(d, "? ЕЩЁ РАЗ — ДА"); txt8n(VRAM_WINDOW, 10, 22 + i, s, i == cur ? 0 : 3, 29); }
            redraw = 0;
        }
        spr_begin(); menu_sprites(1); scene_draw(); frame_end();
        if (pad_down & (K_UP | K_DOWN)) { cur = (u8)((cur + (pad_down & K_UP ? 4 : 1)) % 5); sure = 0; redraw = 1; sfx(SFX_CLICK); }
        k = -1; if (ptr_move() || mouse_down) { if (cur_x >= 72 && cur_y >= 176 && cur_y < 216) { k = (s16)((cur_y - 176) >> 3); if (k != cur) { cur = (u8)k; sure = 0; redraw = 1; } } }
        go = (pad_down & (K_A | K_C)) || ((mouse_down & MB_L) && k >= 0);          /* щелчок мимо строк ничего не решает */
        if ((pad_down & (K_B | K_START)) || (mouse_down & (MB_R | MB_S)) || (go && !cur)) break;
        if (go) { redraw = 1; sfx(SFX_CLICK); if (cur == 1) { opt_music ^= 1; if (!opt_music) mus_stop(); else mus_play(cur_battle->music); } else if (cur == 2) opt_sfx ^= 1; else if (sure) { b_result = cur == 3 ? BR_RESTART : BR_QUIT; break; } else sure = 1; }
        pad_down = pad_up = 0; mouse_down = 0;
    }
    if (was != opt_music * 2 + opt_sfx) opts_save();
    b_pause = 0; sfx(SFX_BACK); mus_duck(0); panel_restore(0); pad_down = pad_up = 0; mouse_down = 0;
}

/* ---------- отклики ---------- */
static u32 alarm_at;
void ai_alarm(u16 c) { if (b_frame - alarm_at < 700 && alarm_at) return; alarm_at = b_frame + 1; msg_at("НАС БЬЮТ!", c); sfx(SFX_ALARM); voice(VO_ALARM); }

/* ---------- бой ---------- */
static void banner(int win) { /* кинолента поперёк поля: крупное слово и приговор под ним */
    static const Seg sg[4] = {{T_ICON, 72}, {T_MINI, 76}, {T_FREE2, 16}, {T_FREE3, 16}}; const u16 bar = T_FREE3 + 16, line = T_FREE3 + 17;
    static const u8 rw[40] = {4, 4, 4, 4, 4, 4, 4, 10, 10, 10, 10, 10, 14, 14, 14, 7, 7, 6, 6, 6, 6, 6, 6, 6, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, rl[40] = {14, 14, 14, 14, 14, 14, 14, 14, 6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
    const char *s = win ? "ПОБЕДА" : "ПОРАЖЕНИЕ", *q = win ? "Выжившие получат ещё одну войну." : lose_why ? lose_why : "Зато какие были планы."; u16 i, j, x = (u16)((cam_x >> 3) & 63), y = (u16)((cam_y >> 3) + 6);
    port_forget(); rail_box(0); spr_begin(); scene_draw(); frame_end();      /* панель пуста — её тайлы берёт надпись */
    vwf_init(36, 5, sg, 4, 5, 1, NULL); vwf_ramp = win ? rw : rl; vwf_ramp_n = 5;
    vram_fill((u16)(bar * 32), 0x1111, 32); vram_fill((u16)(line * 32 + 24), win ? 0xAAAA : 0x5555, 2);
    band_y = (u16)(48 - (cam_y & 7)); band_h = 56;
    for (i = 0; i < 41; i++) { plane_put(VRAM_PLANE_A, x + i, y, ATTR(1, 1, line)); plane_put(VRAM_PLANE_A, x + i, y + 6, ATTR(1, 1, line) | T_VF); }
    for (j = 0; j < 5; j++) for (i = 0; i < 41; i++) plane_put(VRAM_PLANE_A, x + i, y + 1 + j, ATTR(1, 1, i >= 2 && i < 38 ? vwf_tile((u16)(j * 36 + i - 2)) : bar));
    vwf_xy((u16)(144 - vwf_len(s)), 2); vwf_big(s); vwf_xy((u16)(144 - (vwf_len(q) >> 1)), 26); vwf_puts(q); vwf_flush_all();
    { char t[44], *d = t; const Side *me = &side[SD_ME]; pal_panel[48 + 4] = 0x0CE; rail_tag(0, (u16)(20 - (slen(cur_battle->title) >> 1)), cur_battle->title, 3);
      d = fmt_s(d, "УБИТО "); d = fmt_u(d, me->kills); d = fmt_s(d, "   ПОТЕРЯНО "); d = fmt_u(d, me->lost); d = fmt_s(d, "   ВРЕМЯ "); d = fmt_u(d, b_time / 60); *d++ = ':'; *d++ = (char)('0' + b_time % 60 / 10); *d++ = (char)('0' + b_time % 10); *d = 0;
      txt8(VRAM_WINDOW, (u16)(20 - (slen(t) >> 1)), 23, t, 0); }
}
BStat bstat;
/* Занавес: поле и панель гаснут вместе */
static void curtain(void) { u16 keep[64]; u8 m = 21; pal_black(); pal_fade(21); copy_words(keep, pal_panel, 64); while (pal_busy() || m) { if (m) { m--; pal_dim(pal_panel, keep, m / 3); } spr_begin(); scene_draw(); frame_end(); } }
u8 battle_run(const Battle *b) {
    u16 i; static const u8 col[7] = {2, 3, 3, 3, 3, 3, 1};
    pal_black(); pal_fade(14); while (pal_busy()) { spr_begin(); frame_end(); }
again:
    cur_battle = b; idle_draw = scene_draw; cine_on = 0; cine_skip = 0; display_off(); split_off(); hs_mode = 0; vdp_ctrl(0x9200); spr_begin();
    vram_fill(VRAM_PLANE_A, 0, 0x800); vram_fill(VRAM_PLANE_B, 0, 0x800); win_reset();
    font_load(2); txt_blank = T_UI + UIT_FLAT; dma_now(A16(FX_TILES), T_FX * 32, FX_TILES_SIZE / 2); dma_now(A16(SHROUD_TILES), T_SHROUD * 32, SHROUD_TILES_SIZE / 2);
    b_result = BR_RUN; b_frame = 0; b_time = 0; sec_t = 0; b_pause = 0; alarm_at = 0; shake = 0; maggot_on = 0;
    script_reset(); goals_clear(); tech_mask = b->tech; memset(side, 0, sizeof side);
    for (i = 0; i < NSIDE; i++) { side[i].fac = b->fac[i]; side[i].pal = i == SD_ME ? 2 : i >= SD_E1 && i <= SD_E3 ? 3 : 1; side[i].cap = i == SD_ME ? 4 : 60; side[i].handicap = 8; }
    side[SD_WILD].pal = side[SD_NEUT].pal = side[SD_ALLY].pal = 1; side[SD_X].pal = 3; side[SD_ME].share = side[SD_ALLY].share = 1;
    side[SD_ME].foe = 1 << SD_E1 | 1 << SD_E2 | 1 << SD_E3 | 1 << SD_WILD | 1 << SD_X; side[SD_ALLY].foe = side[SD_ME].foe;
    side[SD_E1].foe = side[SD_E2].foe = side[SD_E3].foe = 1 << SD_ME | 1 << SD_ALLY | 1 << SD_X; side[SD_WILD].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_X].foe = 0x3E; side[SD_ME].ichor = b->ichor;
    if (difficulty == 0) side[SD_ME].ichor += b->ichor >> 1;
    (void)col;
    map_gfx_load(b->biome); side_pal(1, b->pal1); side_pal(2, b->fac[SD_ME]); side_pal(3, b->pal3);
    heroes_reset(); units_reset(); blds_reset(); gfx_reset(); look_reset(); bld_tiles_reset(); memset(fxs, 0, sizeof fxs); memset(shots, 0, sizeof shots); band_h = 0;
    map_load(A8(b->map_off), b->w, b->h, b->biome);
    ai_init(); cam_center(b->start); ctrl_init(); panel_init();
    dish_pre(); b->setup(); dish_apply(); units_spots();
    vdp_ctrl(0x9280 | PAN_Y); sh_mode(1); split_on(FIELD_H - 1); map_redraw(); pal_now(); { u16 k; for (k = 0; k < 64; k++) pal_cur[k] = 0; } pal_fade(21);
    for (i = 0; i < 64 && !reel_tick; i++) mini_tick();
    { u16 keep[64]; copy_words(keep, pal_panel, 64);            /* и вместе проявляются: семь шагов по четыре кадра, мир пока стоит */
      for (i = 0; i < 25; i++) { if (!(i & 3)) pal_dim(pal_panel, keep, (u16)((i >> 2) + 1)); map_view(); spr_begin(); scene_draw(); if (!reel_tick) { panel_tick(); mini_tick(); } frame_end(); if (i == 3) display_on(); } }
    mus_play(b->music);
    while (!b_result) { step(!cine && !reel_tick); if (b->script && !b_result && !(b_frame & 3)) { b->script(); talk_sweep(); } if (b_pause) pause_menu(); }
    if (b_result == BR_RESTART) { curtain(); goto again; }
    if (b_result != BR_QUIT) {
        mus_play(b_result == BR_WIN ? MUS_WIN : MUS_LOSE); voice(b_result == BR_WIN ? VO_WIN : VO_LOSE); sel_clear(); place_bt = 255; cmd_wait = 0; hide_cursor = 1; run_quiet(30); banner(b_result == BR_WIN); pad_down = 0; mouse_down = 0;
        for (i = 0; i < 420; i++) { spr_begin(); fx_tick(); scene_draw(); frame_end(); if (i > 60 && ((pad_down & (K_A | K_START | K_C)) || (mouse_down & MB_L))) break; }
    }
    bstat.kills = side[SD_ME].kills; bstat.lost = side[SD_ME].lost; bstat.razed = side[SD_E1].razed + side[SD_E2].razed + side[SD_E3].razed; bstat.mined = side[SD_ME].mined; bstat.time = b_time;
    mus_fade(); curtain();
    display_off(); split_off(); sh_mode(0); vdp_ctrl(0x9200); spr_begin(); hide_cursor = 0; pad_down = pad_up = 0; txt_blank = 0; band_h = 0;
    return b_result;
}
void run_quiet(u16 n) { while (n--) { units_tick(); fx_tick(); map_view(); spr_begin(); scene_draw(); panel_tick(); frame_end(); b_frame++; } }
