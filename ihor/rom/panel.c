/* panel.c — нижняя панель (слой окна), курсор, выделение, приказы падом и мышью. */
#include "battle.h"
#include "hero.h"
#include "ui.h"
#include "page.h"

s16 cur_x = 160, cur_y = 80; u8 cur_kind, place_bt = 255, cmd_wait, sel_bld; u16 sel_n, event_cell;
typedef struct { u8 act, arg, icon, ok; } Btn;
static Btn btn[8]; static u16 icon_cur[8]; static u8 page, dirty, hot = 255, last_hot, pslot, tick8, smart_a;
#define use_mouse ptr_on                                      /* один признак на всю игру: в меню водили мышью — и в бой она войдёт живой */
static char mbuf[32]; static u16 mtime; static u8 mdirty, msg_top;      /* top — строка свежее взгляда на значок: ответ игры важнее цены, пока указатель не ушёл на другой */
static s16 dx0, dy0; static u8 dragging, held_a; static u16 last_tap, tap_unit; static u16 speed_t;
static struct { u16 cell; u8 t, kind; } mark;
u8 in_panel; static s16 field_x, field_y;           /* крестовина ходит по значкам; где курсор стоял в поле */
static void icons_in(u8 i) { if (!in_panel) { field_x = cur_x; field_y = cur_y; } in_panel = 1; pslot = i; }
static void icons_out(void) { u16 s = irq_save(); in_panel = 0; hot = 255; cur_x = field_x; cur_y = field_y; irq_restore(s); }
static u8 focus;                                  /* чей портрет и чьи значки: боец. Герой в отряде всегда впереди: его умения под рукой, когда выбрана вся рота */
#define ROWS 5                                    /* строк состава на экране; родов в отряде бывает больше — список едет за ведущим */
static u8 row_type[12], row_n, row_top;

/* Слова и значки стоят внутри золотой рамки: деньги в ряду 20, сведения в рядах 21..25, подсказка в ряду 26.
 * Слева слова, справа восемь значков; выбран кто-то один — между ними его лицо */
#define TX 9                                      /* слова: 9..26 */
#define PX 21                                     /* лицо: 21..26 */
#define IX 27                                     /* значки: 27..38 */
#define ICON_X(i) (s16)(IX * 8 + ((i) & 3) * 24)
#define ICON_Y(i) (s16)(160 + ((i) >> 2) * 24)
#define FLAT ATTR(0, 1, T_UI + UIT_FLAT)

/* ---------- события ---------- */
void msg(const char *s) { keyed(mbuf, s, 31); mtime = 260; mdirty = msg_top = 1; }
void msg_at(const char *s, u16 c) { msg(s); event_cell = c; }
/* Подсказка: строка внизу, а здание или значок, о котором речь, мигает уголками */
static u16 tip_t; static u8 tip_bld, tip_act, tip_arg;
void tip(const char *s, u8 bld, u8 act, u8 arg) { msg(s); tip_bld = bld; tip_act = act; tip_arg = arg; tip_t = mtime; sfx(SFX_PAGE); }
void tip_off(void) { if (tip_t && tip_t == mtime) { mtime = 0; mdirty = 1; } tip_t = 0; }     /* чужую строку, пришедшую следом, не трогаем */

/* ---------- выделение ---------- */
#define SEL_MAX 60                                /* столько бойцов слушает один приказ: больше на экран не влезет, а строй встанет в шесть колец */
void panel_refresh(void) { dirty = 1; look_dirty = 2; }
static u8 sq_lost;                                /* в отряде убыло: строки состава перечтём, когда дойдёт черёд, а не на каждую смерть */
void panel_lost(void) { if (sel_n > 1) sq_lost = 1; else panel_refresh(); }
static void drop(void) { place_bt = 255; cmd_wait = 0; }        /* недосказанный приказ и призрак стройки: выбрали другое — забыто */
void sel_clear(void) { u16 i; for (i = 1; i <= unit_hi; i++) units[i].sel = 0; sel_n = 0; sel_bld = 0; page = 0; dirty = 1; look_dirty = 2; drop(); }
void sel_add(Unit *u) { if (!u->sel && ALIVE(u) && u->act != ACT_INSIDE) { u->sel = 1; sel_n++; sel_bld = 0; if (!focus || !units[focus].sel || !units[focus].hero) focus = (u8)unit_id(u); page = 0; dirty = 1; look_dirty = 2; } }
static Unit *first_sel(void) { u16 i; if (!sel_n) return NULL; if (focus && units[focus].sel && ALIVE(&units[focus])) return &units[focus]; for (i = 1; i <= unit_hi; i++) if (units[i].sel && ALIVE(&units[i])) { focus = (u8)i; return &units[i]; } return NULL; }
u8 cursor_over(void) {
    s16 mx = cur_x + cam_x, my = cur_y + cam_y, m4 = (s16)((mx - 13) << 4); u16 best = 0; s16 bd = 200; u16 c; u8 b; const Unit *u = &units[1], *e = &units[unit_hi];
    if (cur_y >= FIELD_H) return 0;
    for (; u <= e; u++) {
        s16 dx, dy, r;
        if ((u16)(u->x - m4) > 27 * 16 || !u->vis) continue;               /* чаще всего отсев уже здесь */
        r = ugfx[u->type].sz == 3 ? 10 : ugfx[u->type].sz == 4 ? 13 : 9;
        if (!ALIVE(u) || u->act == ACT_INSIDE || (u->type == UG_N_MAGGOT && !u->frame) || ((u->buff & BF_HIDE) && u->side != SD_ME)) continue;
        dx = (s16)((u->x >> 4) - mx); dy = (s16)((u->y >> 4) - 5 - my); if (UTYPE(u)->fl & UF_FLY) dy -= 18;
        dx = ABS(dx); dy = ABS(dy); if (dx > r || dy > r + 2) continue;
        dx += dy; if (dx < bd) { bd = dx; best = unit_id(u); }
    }
    if (best) return (u8)best;
    c = CELL(mx >> 4, my >> 4); b = m_bld[c];
    if (b && !(b & BC_WALL) && (m_fog[c] & FOG_SEEN)) return (u8)(TB + (b & 63));
    return 0;
}
static void sel_box(s16 x0, s16 y0, s16 x1, s16 y1) {
    u16 i, army = 0; s16 t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    sel_clear();
    for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; if (ALIVE(u) && u->side == SD_ME && u->act != ACT_INSIDE && (u->x >> 4) >= x0 && (u->x >> 4) <= x1 && (u->y >> 4) >= y0 && (u->y >> 4) <= y1 && !(UTYPE(u)->fl & UF_HARV)) army++; }
    for (i = 1; i <= unit_hi && sel_n < SEL_MAX; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == SD_ME && (u->x >> 4) >= x0 && (u->x >> 4) <= x1 && (u->y >> 4) >= y0 && (u->y >> 4) <= y1 && (!army || !(UTYPE(u)->fl & UF_HARV))) sel_add(u); }
    if (sel_n) { sfx(SFX_SELECT); bark(0); }
}
static int on_screen(const Unit *u) { s16 x = (s16)((u->x >> 4) - cam_x), y = (s16)((u->y >> 4) - cam_y); return x >= 0 && x < 320 && y >= 0 && y < FIELD_H; }
static void sel_type(u8 type) { u16 i; sel_clear(); for (i = 1; i <= unit_hi && sel_n < SEL_MAX; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->side == SD_ME && u->type == type && on_screen(u)) sel_add(u); } }
/* X: сперва рота на экране; никого не видно, видимые уже выбраны или X нажат дважды подряд — вся рота, где бы она ни была. Взяли не всех — так и скажем */
static int soldier(const Unit *u) { return ALIVE(u) && u->side == SD_ME && !(UTYPE(u)->fl & (UF_HARV | UF_CIV)); }
static void sel_army(void) {
    static u16 last; u16 i, vis = 0, had = 0, n = 0; int all;
    for (i = 1; i <= unit_hi; i++) if (soldier(&units[i])) { n++; if (on_screen(&units[i])) { vis++; had += units[i].sel; } }
    all = !vis || (had == vis && sel_n == vis) || (u16)(vbl_count - last) < 40; last = vbl_count; sel_clear();
    for (i = 1; i <= unit_hi && sel_n < SEL_MAX; i++) if (soldier(&units[i]) && (all || on_screen(&units[i]))) sel_add(&units[i]);
    if (sel_n && sel_n < n && !all) { char s[40], *d = fmt_u(s, sel_n); d = fmt_s(d, " ИЗ "); d = fmt_u(d, n); fmt_s(d, ". ^X — ВСЯ РОТА"); msg(s); }
    sfx(sel_n ? SFX_SELECT : SFX_DENY);
}
static void next_hero(void) { static u8 h; u8 k; for (k = 0; k < NHERO; k++) { h = (u8)((h + 1) % NHERO); if (herob[h].unit) { sel_clear(); sel_add(&units[herob[h].unit]); cam_center(units[herob[h].unit].cell); sfx(SFX_SELECT); return; } } sfx(SFX_DENY); }

/* отряд пёстрый: чьи значки показывать — решает строка состава (мышь) или Z в значках (пад) */
static void lead_type(u8 t) { u16 i; for (i = 1; i <= unit_hi; i++) if (units[i].sel && units[i].type == t && ALIVE(&units[i])) { focus = (u8)i; dirty = 1; sfx(SFX_CLICK); return; } }
static void lead_next(void) { u8 r;
    if (sel_bld) { /* в значках дома — следующий дом с делом: нанимать можно, не увозя карту с поля боя */
        u16 i = sel_bld, k; u8 out[8];
        for (k = bld_hi; k; k--) { const Bld *b; if (++i > bld_hi) i = 1; b = &blds[i]; if (b->side == SD_ME && b->state == BS_WORK && (b->type == BT_HQ || bld_units(b, out))) break; }
        if (k && i != sel_bld) { sel_clear(); sel_bld = (u8)i; pslot = 0; sfx(SFX_SELECT); }
        return;
    }
    if (sel_n < 2 || row_n < 2) return; for (r = 0; r < row_n && row_type[r] != units[focus].type; r++) ; lead_type(row_type[r + 1 < row_n ? r + 1 : 0]); }

/* ---------- приказ по точке ---------- */
static void give(u8 o, u16 c, u8 tg, u8 kind) {
    if (!sel_n) return;
    order_group(SD_ME, o, c, tg); sfx(SFX_ORDER); bark(o == O_ATTACK || o == O_AMOVE ? 2 : 1);
    mark.cell = c; mark.t = 18; mark.kind = kind;
}
static void smart(void) { /* «умный» щелчок */
    u8 t = cursor_over(); u16 c = CELL((cur_x + cam_x) >> 4, (cur_y + cam_y) >> 4); const Unit *f = first_sel();
    if (!f || f->side != SD_ME) return;
    if (t) {
        u8 sd = t < TB ? units[t].side : blds[t - TB].side;
        if (FOES(SD_ME, sd) || (t < TB && sd == SD_NEUT && UTYPE(&units[t])->fl & UF_BEAST) || (t >= TB && sd == SD_NEUT && blds[t - TB].type == BT_CAGE)) { give(O_ATTACK, c, t, 1); return; }
        if (t >= TB && sd == SD_ME && blds[t - TB].type == BT_REF) { u16 i, any = 0; for (i = 1; i <= unit_hi; i++) if (units[i].sel && (UTYPE(&units[i])->fl & UF_HARV)) { order(&units[i], O_RETURN, c, 0); any = 1; } if (any) { sfx(SFX_ORDER); return; } }
        if (t < TB && sd != SD_ME) { give(O_FOLLOW, c, t, 0); return; }
    }
    if (m_bld[c] & BC_WALL && FOES(SD_ME, m_bld[c] & 7)) { give(O_AMOVE, c, 0, 1); return; }
    give(O_MOVE, c, 0, 0);
}
void cmd_target(u8 w) { cmd_wait = w; }
static void poke(Unit *u) { /* животных и своих можно «достать» */
    static u8 who, n; u8 id = (u8)unit_id(u);
    if (who != id) { who = id; n = 0; }
    n++;
    if (UTYPE(u)->fl & UF_BEAST) {
        sfx(u->type == UG_N_SHEEP ? SFX_SHEEP : u->type == UG_N_COW ? SFX_COW : u->type == UG_N_CHICKEN ? SFX_CHICKEN : u->type == UG_N_WOLF ? SFX_WOLF : SFX_CROW);
        if (n >= 9 && (u->type == UG_N_SHEEP || u->type == UG_N_COW || u->type == UG_N_CHICKEN)) { u16 c = u->cell; n = 0; unit_kill(u, 2); splash(c, 1, 60, W_FIRE, SD_X, 0); shake = 16; sfx(SFX_BIGBOOM); msg("ВЫ САМИ ВИНОВАТЫ"); }
    } else if (n > 4 && u->side == SD_ME) { bark(3); n = 0; }
}
static void click(int right) {
    u16 c = CELL((cur_x + cam_x) >> 4, (cur_y + cam_y) >> 4); u8 t;
    if (cur_y >= FIELD_H) { panel_click(cur_x, cur_y, right); return; }
    if (place_bt != 255) {
        if (right) { place_bt = 255; sfx(SFX_BACK); return; }
        if (place_bt == BT_WALL) { if (side[SD_ME].ichor >= btype[BT_WALL].cost && wall_put(SD_ME, c)) { side[SD_ME].ichor -= btype[BT_WALL].cost; sfx(SFX_PLACE); } else sfx(SFX_DENY); return; }
        { u16 x = CX(c), y = CY(c); const BType *b = &btype[place_bt]; if (x >= (b->w >> 1)) x -= b->w >> 1; if (y >= (b->h >> 1)) y -= b->h >> 1;
          if (side[SD_ME].ichor < b->cost) { msg("НЕ ХВАТАЕТ ИХОРА"); sfx(SFX_DENY); return; }
          if (!bld_can(SD_ME, place_bt, x, y)) { msg(place_bt == BT_DOCK ? "ВЕРФЬ СТОИТ НА КРОМКЕ ВОДЫ" : "ЗДЕСЬ НЕ ПОСТРОИТЬ"); sfx(SFX_DENY); return; }
          if (!bld_new(place_bt, SD_ME, x, y, 0)) { sfx(SFX_DENY); return; }
          side[SD_ME].ichor -= b->cost; place_bt = 255; sfx(SFX_PLACE); dirty = 1; }
        return;
    }
    if (cmd_wait && !right) {
        u8 w = cmd_wait; cmd_wait = 0; t = cursor_over();
        if (w == PA_AMOVE) { if (t && (t < TB ? units[t].side : blds[t - TB].side) != SD_ME) give(O_ATTACK, c, t, 1); else give(O_AMOVE, c, 0, 1); }      /* своё не ломаем, даже если курсор над ним */
        else if (w == PA_MOVE) give(O_MOVE, c, 0, 0);
        else if (w == PA_PATROL) give(O_PATROL, c, 0, 0);
        else if (w == PA_HARVEST) give(O_HARVEST, c, 0, 0);
        else if (w == PA_RALLY && sel_bld) { blds[sel_bld].rally = c; mark.cell = c; mark.t = 24; mark.kind = 0; sfx(SFX_OK); }
        return;
    }
    if (cmd_wait) { cmd_wait = 0; sfx(SFX_BACK); return; }
    t = cursor_over();
    if (!right) {
        if (t && t < TB && units[t].side == SD_ME) {
            u16 now = vbl_count;
            if (tap_unit == t && (u16)(now - last_tap) < 24) { sel_type(units[t].type); sfx(SFX_SELECT); }
            else { poke(&units[t]); sel_clear(); sel_add(&units[t]); sfx(SFX_SELECT); bark(0); }
            tap_unit = t; last_tap = now; return;
        }
        if (t >= TB && blds[t - TB].side == SD_ME) {
            const Unit *f = first_sel(); if (sel_n && f && (UTYPE(f)->fl & UF_HARV) && blds[t - TB].type == BT_REF) { smart(); return; }
            sel_clear(); sel_bld = (u8)(t - TB); sfx(SFX_SELECT); dirty = 1; return;
        }
        if (sel_n && first_sel() && first_sel()->side == SD_ME && (!use_mouse || smart_a)) { smart(); return; }
        if (t && t < TB) { poke(&units[t]); if (ALIVE(&units[t])) { sel_clear(); units[t].sel = 1; sel_n = 1; focus = t; dirty = 1; } return; }
        if (t >= TB) { sel_clear(); sel_bld = (u8)(t - TB); dirty = 1; return; }
        if ((use_mouse && !smart_a) || sel_bld) { sel_clear(); }
    } else { if (sel_n) smart(); else if (sel_bld && blds[sel_bld].side == SD_ME) { blds[sel_bld].rally = c; mark.cell = c; mark.t = 24; mark.kind = 0; sfx(SFX_OK); } }
}

/* ---------- кнопки панели ---------- */
static void setb(u8 i, u8 act, u8 arg, u16 icon, u8 ok) { if (i < 8) { btn[i].act = act; btn[i].arg = arg; btn[i].icon = (u8)icon; btn[i].ok = ok; } }
static u8 unit_icon(u8 t) { return (u8)(t < UG_N_MAGGOT ? IC_U_DOGS_HARV + t : t < UG_N_DRAGON ? IC_U_DOGS_HARV + t - 1 : IC_U_N_SERPENT); }
static u8 bld_icon(u8 bt, u8 fac) { return (u8)(IC_B0_0 + (fac < 6 ? fac : 0) * 11 + bt); }
u8 icon_has(u8 act) { u8 i; for (i = 0; i < 8; i++) if (btn[i].act == act) return 1; return 0; }
static void rebuild(void) {
    u8 i, n = 0; const Unit *u = first_sel();
    memset(btn, 0, sizeof btn);
    if (sel_n && u && u->side == SD_ME) {
        const UType *t = UTYPE(u);
        if (t->fl & UF_HARV) { setb(0, PA_HARVEST, 0, IC_HARVEST, 1); setb(1, PA_RETURN, 0, IC_BACK, 1); setb(2, PA_STOP, 0, IC_STOP, 1); }
        else if (!(t->fl & UF_NOATK)) { setb(0, PA_AMOVE, 0, IC_ATTACK, 1); setb(1, PA_STOP, 0, IC_STOP, 1); setb(2, PA_HOLD, 0, IC_HOLD, 1); setb(3, PA_PATROL, 0, IC_PATROL, 1); }
        if (u->hero) for (i = 0; i < 3; i++) setb((u8)(4 + i), PA_SKILL, i, skills[u->hero - 1][i].icon, !herob[u->hero - 1].cd[i] && u->load >= skills[u->hero - 1][i].mana);
        else if (t->spell) setb(4, PA_SPELL, t->spell, (u16)(IC_SP_TONIC + t->spell - 1), u->load >= 60);
    } else if (sel_bld && blds[sel_bld].side == SD_ME && blds[sel_bld].state != BS_FREE) {
        const Bld *b = &blds[sel_bld]; u8 f = side[SD_ME].fac;
        if (b->state == BS_BUILD) { setb(7, PA_SELL, 0, IC_CANCEL, 1); return; }
        if (b->type == BT_HQ) {
            u8 list[10], c = 0; for (i = BT_MEAT; i <= BT_WALL; i++) if (tech_mask & (1ul << i)) list[c++] = i;
            if (c > 8) { u8 per = 7, st = (u8)(page * per); for (i = 0; i < per && st + i < c; i++) setb(i, PA_BUILD, list[st + i], bld_icon(list[st + i], f), (u8)(bld_avail(SD_ME, list[st + i]) && side[SD_ME].ichor >= btype[list[st + i]].cost)); setb(7, PA_PAGE, 0, page ? IC_BACK : IC_MOVE, 1); }
            else for (i = 0; i < c; i++) setb(i, PA_BUILD, list[i], bld_icon(list[i], f), (u8)(bld_avail(SD_ME, list[i]) && side[SD_ME].ichor >= btype[list[i]].cost));
        } else {
            u8 out[6]; n = bld_units(b, out);
            for (i = 0; i < n && i < 5; i++) { u16 cost = out[i] >= UPG_ATK ? upg_cost(SD_ME, out[i]) : utype[out[i]].cost; setb(i, PA_TRAIN, out[i], out[i] >= UPG_ATK ? (u16)(IC_UPG_ATK + out[i] - UPG_ATK) : unit_icon(out[i]), side[SD_ME].ichor >= cost); }
            if (b->qn) setb(5, PA_CANCEL, 0, IC_CANCEL, 1); else if (n) setb(5, PA_RALLY, 0, IC_RALLY, 1);
            setb(6, PA_REPAIR, 0, IC_REPAIR, b->hp < b->maxhp); setb(7, PA_SELL, 0, IC_CHEST, 1);
        }
    }
}
static void deny(int why) { static const char *const w[] = {"", "НЕ ХВАТАЕТ ИХОРА", "МАЛО МЯСА. НУЖНА БОЙНЯ", "ОЧЕРЕДЬ ПОЛНА", "ПОКА НЕДОСТУПНО", "ЗДЕСЬ НЕЛЬЗЯ", "СТОЛЬКО НЕ ПРОКОРМИТЬ"}; msg(w[why]); sfx(SFX_DENY); if (why == NO_ICHOR) announce(VO_NOICHOR); else if (why == NO_MEAT) announce(VO_NOMEAT); }
static int base_view(void) { /* строить можно только у своих стен: если их нет на экране, карта едет к цитадели */
    const Bld *b = &blds[1]; u16 i;
    for (i = bld_hi; i; i--, b++) if (b->side == SD_ME && b->state != BS_FREE && b->type < BT_WALL) { s16 x = (s16)((b->x << 4) - cam_x), y = (s16)((b->y << 4) - cam_y); if (x > -32 && x < 304 && y > -32 && y < FIELD_H - 16) return 0; }
    cam_center(CELL(blds[sel_bld].x + 1, blds[sel_bld].y + 1)); return 1;
}
void panel_key(u8 i) {
    const Btn *b = &btn[i & 7]; Unit *u = first_sel(); u16 k; int r;
    switch (b->act) {
    case PA_NONE: return;
    case PA_PAGE: page ^= 1; dirty = 1; sfx(SFX_PAGE); return;
    default: drop();
    }
    switch (b->act) {
    case PA_MOVE: case PA_AMOVE: case PA_PATROL: case PA_HARVEST: case PA_RALLY: cmd_wait = b->act; msg(b->act == PA_AMOVE ? "УКАЖИТЕ, КОГО БИТЬ" : b->act == PA_PATROL ? "ДОКУДА ХОДИТЬ?" : b->act == PA_HARVEST ? "ГДЕ КОПАТЬ?" : "ГДЕ СБОР?"); sfx(SFX_CLICK); if (in_panel) icons_out(); break;
    case PA_STOP: order_group(SD_ME, O_NONE, 0, 0); sfx(SFX_CLICK); break;
    case PA_HOLD: order_group(SD_ME, O_HOLD, 0, 0); sfx(SFX_CLICK); msg("СТОИМ НАСМЕРТЬ"); break;
    case PA_RETURN: for (k = 1; k <= unit_hi; k++) if (units[k].sel) order(&units[k], O_RETURN, 0, 0); sfx(SFX_CLICK); break;
    case PA_SKILL: if (u && u->hero) hero_skill(u, b->arg); break;
    case PA_SPELL: { u8 t = 0; if (!u || UTYPE(u)->spell != b->arg) break; if (u->load < 60) { msg("НЕ ХВАТАЕТ МАНЫ"); sfx(SFX_DENY); break; } if (b->arg != SP_TONIC && b->arg != SP_RAGE) { t = u->target ? u->target : u->atgt ? u->atgt : scan_foe(u, 6); if (!t || t >= TB) { msg("НЕКОГО"); sfx(SFX_DENY); break; } } else t = (u8)unit_id(u); if (spell_cast(u, b->arg, t ? units[t].cell : u->cell, t)) u->load -= 60; break; }
    case PA_BUILD: if (!bld_avail(SD_ME, b->arg)) { u16 q; for (q = 0; q < BT_WALL; q++) if ((btype[b->arg].need >> q) & 1) { char s[40], *d = fmt_s(s, "СНАЧАЛА: "); fmt_s(d, btype[q].name); msg(s); } sfx(SFX_DENY); break; } if (side[SD_ME].ichor < btype[b->arg].cost) { deny(NO_ICHOR); break; } place_bt = b->arg; sfx(SFX_CLICK); if (in_panel || !use_mouse) { in_panel = 0; cur_x = 160; cur_y = 90; } base_view(); msg(btype[b->arg].hint); break;
    case PA_TRAIN: r = bld_train(&blds[sel_bld], b->arg); if (r) deny(r); else sfx(SFX_OK); dirty = 1; break;
    case PA_CANCEL: bld_untrain(&blds[sel_bld]); sfx(SFX_BACK); dirty = 1; break;
    case PA_REPAIR: blds[sel_bld].repair ^= 1; sfx(SFX_CLICK); msg(blds[sel_bld].repair ? "ЧИНИМ" : "ТАК СОЙДЁТ"); break;
    case PA_SELL: { static u8 sure; static u16 when; if (sure != sel_bld || (u16)(vbl_count - when) > 120) { sure = sel_bld; when = vbl_count; msg("ПРОДАТЬ? ЕЩЁ РАЗ — ДА"); sfx(SFX_CLICK); break; } sure = 0; { u16 half = btype[blds[sel_bld].type].cost >> 1; char s[32]; fmt_u(fmt_s(s, "ПРОДАНО ЗА "), half); msg(s); side[SD_ME].ichor += half; } sfx(SFX_COIN); side[SD_ME].razed--; bld_destroy(sel_bld); break; }
    }
    dirty = 1;
}
static u8 slot_at(s16 x, s16 y) { if (x < IX * 8 || x >= IX * 8 + 96 || y < 160 || y >= 208) return 255; return (u8)(udiv((u16)(x - IX * 8), 24) + (y >= 184 ? 4 : 0)); }
int panel_click(s16 x, s16 y, int right) {
    u8 s;
    if (x < 64) { /* мини-карта */
        s16 mx = (s16)(x - (64 - map_w) / 2), my = (s16)(y - 160 - (64 - map_h) / 2);
        if (mx < 1) mx = 1;
        if (mx > map_w - 2) mx = map_w - 2;
        if (my < 1) my = 1;
        if (my > map_h - 2) my = map_h - 2;
        if (right && sel_n) give(O_MOVE, CELL(mx, my), 0, 0);
        else if (cmd_wait == PA_AMOVE) { cmd_wait = 0; give(O_AMOVE, CELL(mx, my), 0, 1); }
        else cam_center(CELL(mx, my));
        return 1;
    }
    s = slot_at(x, y); if (s != 255) { panel_key(s); return 1; }
    if (x >= PX * 8 && x < IX * 8 && y >= 160 && y < 208 && sel_n == 1 && first_sel()) { cam_center(first_sel()->cell); return 1; }
    if (x >= TX * 8 && x < IX * 8 && y >= 168 && y < 168 + ROWS * 8 && sel_n > 1 && ((y - 168) >> 3) + row_top < row_n) { lead_type(row_type[((y - 168) >> 3) + row_top]); return 1; }
    return 0;
}

/* ---------- рисование панели ---------- */
/* Плиток у панели сорок, а подряд для них нашлось тридцать шесть мест */
#define UIA(t) ATTR(0, 1, (t) < 36 ? T_UI + (t) : T_RAIL + (t) - 36)
_Static_assert(UI_NT == 36 + 4, "хвост плиток панели живёт в T_RAIL");
void ui_load(void) { dma_now(A16(UI_TILES), T_UI * 32, 36 * 16); dma_now(A16(UI_TILES + 36 * 32), T_RAIL * 32, (UI_NT - 36) * 16); }
/* Золотая рамка идёт по всему краю области со словами: от столбца x0 до правого края экрана, ряды 19..27.
 * Кольца — через два ряда и столбца от углов, дальше через равные промежутки */
static int ring(u16 x, u16 x0) { return x > x0 + 1 && !((u16)(x - x0 - 2) % (x0 ? 9 : 7)); }
static void rail(u16 x0, u16 y, u16 l, u16 m, u16 o, u16 r) { u16 b[40], x; for (x = x0; x < 40; x++) b[x] = x == x0 ? l : x == 39 ? r : ring(x, x0) ? o : m; win_row(x0, y, (u16)(40 - x0), &b[x0], 0); }
void rail_top(u16 x0) { rail(x0, PAN_Y, UIA(UIT_FTL), UIA(UIT_FT), UIA(UIT_FTO), UIA(UIT_FTR)); }
void rail_tag(u16 x0, u16 x, const char *t, u16 pal) { /* имя врезано в верхнюю рейку: она обрывается двумя кольцами, а соседние спилены, чтобы не рябило */
    u16 e = (u16)(x + slen(t)); if (e > 38) e = 38; if (ring((u16)(x - 2), x0)) plane_put(VRAM_WINDOW, (u16)(x - 2), PAN_Y, UIA(UIT_FT)); if (ring((u16)(e + 1), x0) && e < 38) plane_put(VRAM_WINDOW, (u16)(e + 1), PAN_Y, UIA(UIT_FT));
    plane_put(VRAM_WINDOW, (u16)(x - 1), PAN_Y, UIA(UIT_FCAP)); txt8n(VRAM_WINDOW, x, PAN_Y, t, pal, (u16)(e - x)); plane_put(VRAM_WINDOW, e, PAN_Y, UIA(UIT_FCAP) | T_HF);
}
void rail_box(u16 x0) {
    u16 y; rail_top(x0); rail(x0, 27, UIA(UIT_FBL), UIA(UIT_FB), UIA(UIT_FBO), UIA(UIT_FBR));
    for (y = 20; y < 27; y++) { int o = y == 21 || y == 25; plane_put(VRAM_WINDOW, x0, y, o ? UIA(UIT_FLO) : UIA(UIT_FL)); plane_rect(VRAM_WINDOW, (u16)(x0 + 1), y, (u16)(38 - x0), 1, FLAT); plane_put(VRAM_WINDOW, 39, y, o ? UIA(UIT_FRO) : UIA(UIT_FR)); }
}
void panel_side(u16 tile) { plane_rect(VRAM_WINDOW, 0, PAN_Y, 8, 1, ATTR(0, 1, T_SHROUD)); plane_rect(VRAM_WINDOW, 0, 20, 8, 8, ATTR(0, 1, tile)); }
static u8 icon_wait, icon_all;                                /* значки, которым не хватило места в гашении; рамку рисовали заново — нужны все */
static void icon_tiles(u8 i) { /* плашка значка: палитра 2 — доступен, 3 — тускло */
    u16 k = (u16)(T_ICON + i * 9), x = (u16)(IX + (i & 3) * 3), y = (u16)(20 + (i >> 2) * 3), a = ATTR(btn[i].ok ? 2 : 3, 1, k); icon_wait &= (u8)~(1 << i);
    if (!btn[i].act) { plane_rect(VRAM_WINDOW, x, y, 3, 3, FLAT); icon_cur[i] = 0xFFFF; return; }
    if (icon_cur[i] != btn[i].icon) { if (dma_room() < 144 + 3 * 31) { icon_wait |= (u8)(1 << i); return; } dma_push(A16(ICONS + (u32)btn[i].icon * 288), (u16)(k * 32), 144); icon_cur[i] = btn[i].icon; }
    { static const u16 q[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8}; plane_map(VRAM_WINDOW, x, y, 3, 3, q, a); }                    /* клетки уйдут тем же гашением, что и рисунок */
}
static void icons_show(void) { /* собрать команды заново и перерисовать только те плашки, что изменились */
    Btn old[8]; u8 i; memcpy(old, btn, sizeof btn); rebuild();
    for (i = 0; i < 8; i++) if (icon_all || old[i].act != btn[i].act || old[i].icon != btn[i].icon || old[i].ok != btn[i].ok) icon_tiles(i);
    icon_all = 0;
}
static void gauge(u16 x, u16 y, u16 n, s16 v, s16 mx, u16 t) { /* t — плитка с одной точкой: HP1, MP1 или PR1; пустая у всех общая */
    u16 row[17], k = (u16)(n * 8), i, a = ATTR(0, 1, T_UI - 1 + t), z = ATTR(0, 1, T_UI + UIT_HP0); k = v <= 0 || mx <= 0 ? 0 : v >= mx ? k : udiv((u32)(u16)v * k, (u16)mx);
    for (i = 0; i < n; i++) { u16 q = k > 8 ? 8 : k; row[i] = q ? (u16)(a + q) : z; k -= q; }
    win_row(x, y, n, row, 0);
}
static void stat(u16 y, s16 v, s16 mx, u16 t) { char s[8]; gauge(TX, y, 6, v, mx, t); s[0] = ' '; fmt_u(s + 1, (u32)(v > 0 ? v : 0)); txt8n(VRAM_WINDOW, TX + 6, y, s, 0, 6); }      /* полоска и число рядом */
static void info_clear(void) { plane_rect(VRAM_WINDOW, PX, 20, IX - PX, 1, FLAT); plane_rect(VRAM_WINDOW, TX, 21, IX - TX, 5, FLAT); }
/* Имя длиннее места — остаётся главное слово: «цветок-баллиста» → «баллиста» */
static const char *brief(const char *s, u16 n) { const char *p = s; if (slen(s) <= n) return s; while (*p != ' ' && *p != '-') p++; return p + 1; }
static u8 shown_port = 255, port_want = 255, port_fac;
static void port_try(void) { /* лицо и рамка под него приходят вместе; нет места — в следующий кадр */
    static const u16 q[36] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35};
    if (port_want == 255) return;
    if (shown_port != port_want) { if (dma_room() < 576 + 6 * 34 || !port_load(port_want, port_fac)) return; shown_port = port_want; }
    plane_map(VRAM_WINDOW, PX, 20, 6, 6, q, ATTR(1, 1, T_PORT)); port_want = 255;
}
static void portrait(u8 id, u8 fac, u8 on) { if (!on) { shown_port = port_want = 255; return; } port_want = id; port_fac = fac; port_try(); }
/* Состав отряда: род, число, > у ведущего. all — панель была занята другим; иначе переписываются только цифры, что изменились.
 * Порядок строк держится, пока род жив: от потерь список не прыгает. Полная перерисовка стоила полкадра на каждую смерть */
static void squad(int all) {
    static u8 was[ROWS], sign[ROWS], num[ROWS]; u8 cnt[sizeof row_type]; u16 i, k, at = 0, n = all ? 0 : row_n; const Unit *q = &units[1], *lead = first_sel(); char s[24], *d;
    memset(cnt, 0, sizeof cnt);
    for (i = unit_hi; i; i--, q++) {
        u8 t; if (!q->sel || !ALIVE(q)) continue;
        t = q->type; for (k = 0; k < n && row_type[k] != t; k++) {}
        if (k == n) { if (n == sizeof row_type) continue; row_type[n++] = t; }
        cnt[k]++;
    }
    for (i = k = 0; i < n; i++) if (cnt[i]) { if (lead && row_type[i] == lead->type) at = k; row_type[k] = row_type[i]; cnt[k++] = cnt[i]; }
    row_n = (u8)k; if (at >= row_top + ROWS) row_top = (u8)(at - ROWS + 1); if (row_top + ROWS > row_n) row_top = row_n > ROWS ? (u8)(row_n - ROWS) : 0; if (at < row_top) row_top = (u8)at;      /* ведущий всегда на виду */
    for (k = 0; k < ROWS; k++) {
        u16 r = (u16)(k + row_top); u8 t = r < row_n ? (u8)(row_type[r] + 1) : 0, c = t ? cnt[r] : 0, m = row_n > 1 && lead && t == (u8)(lead->type + 1) ? '>' : ' '; const char *more = (k == 0 && row_top) || (k == ROWS - 1 && r + 1 < row_n) ? "…" : "";
        if (*more) m |= 0x80;
        if (!all && was[k] == t && sign[k] == m) { if (num[k] != c) { fmt_u(s, c); txt8n(VRAM_WINDOW, TX + 1, (u16)(21 + k), s, 0, 2); } }
        else if (t) { d = s; *d++ = (char)(m & 0x7F); d = fmt_u(d, c); d = fmt_s(d, c < 10 ? "  " : " "); fmt_s(d, brief(utype[t - 1].name, 13)); txt8n(VRAM_WINDOW, TX, (u16)(21 + k), s, 0, 17); txt8n(VRAM_WINDOW, TX + 17, (u16)(21 + k), more, 0, 1); }
        else plane_rect(VRAM_WINDOW, TX, (u16)(21 + k), IX - TX, 1, FLAT);
        was[k] = t; sign[k] = m; num[k] = c;
    }
}
static void info(int full) {
    const Unit *u = first_sel(); char s[24], *d;
    if (sel_n == 1 && u) {
        const UType *t = UTYPE(u); u16 y = 24;
        if (full) { info_clear(); portrait(u->type, side[u->side].fac, 1); txt8n(VRAM_WINDOW, TX, 21, brief(t->name, 12), 0, 12); }
        stat(22, u->hp, u->maxhp, UIT_HP1);
        if (u->hero || t->spell) stat(23, u->load, 100, UIT_MP1); else if (t->fl & UF_HARV) stat(23, u->load, 200, UIT_PR1); else y = 23;
        if (u->hero) {
            const HeroSt *h = &heroes[u->hero - 1]; gauge(TX, 24, 6, h->level < 10 ? (s16)h->xp : 1, h->level < 10 ? (s16)hero_need(h->level) : 1, UIT_PR1);      /* третья полоска — опыт до следующего уровня */
            d = fmt_s(s, " УР "); fmt_u(d, h->level); txt8n(VRAM_WINDOW, TX + 6, 24, s, 0, 6);
            d = fmt_s(s, "УРОН "); fmt_u(d, hero_dmg(u)); txt8n(VRAM_WINDOW, TX, 25, s, 0, 12);
        } else if (full) {
            static const char *const rk[4] = {"НОВОБРАНЕЦ", "БЫВАЛЫЙ", "МАТЁРЫЙ", "ЛЕГЕНДА"};
            static const char *const an[6] = {"ЛЁГКАЯ", "СРЕДНЯЯ", "ТЯЖЁЛАЯ", "ЗДАНИЕ", "ВОЗДУХ", "КОРАБЛЬ"};
            if (!(t->fl & UF_NOATK)) { d = fmt_s(s, "УРОН "); fmt_u(d, t->dmg); txt8n(VRAM_WINDOW, TX, y++, s, 0, 12); txt8n(VRAM_WINDOW, TX, y++, rk[u->rank & 3], 0, 12); }
            if (y < 26) txt8n(VRAM_WINDOW, TX, y, an[t->arm], 0, 12);
        }
    } else if (sel_n > 1) {
        if (full) { plane_rect(VRAM_WINDOW, PX, 20, IX - PX, 1, FLAT); portrait(0, 0, 0); squad(1); }
    } else if (sel_bld && blds[sel_bld].state != BS_FREE) {
        const Bld *b = &blds[sel_bld];
        if (full) { info_clear(); portrait(0, 0, 0); txt8n(VRAM_WINDOW, TX, 21, btype[b->type].name, 0, 18); if (b->type < BT_WALL) txt8n(VRAM_WINDOW, TX, 22, fac_name[side[b->side].fac], 0, 18); }
        gauge(TX, 23, 11, b->hp, b->maxhp, UIT_HP1); fmt_u(s, (u32)(b->hp > 0 ? b->hp : 0)); txt8n(VRAM_WINDOW, TX + 12, 23, s, 0, 5);
        if (b->state == BS_BUILD) { txt8n(VRAM_WINDOW, TX, 24, "СТРОИТСЯ", 0, 18); gauge(TX, 25, 17, (s16)b->prog, (s16)b->need, UIT_PR1); }
        else if (b->qn && b->side == SD_ME) { u8 q = b->queue[0]; d = fmt_s(s, q == UPG_ATK ? "КЛИНКИ" : q == UPG_ARM ? "БРОНЯ" : q == UPG_ECO ? "ДОБЫЧА" : utype[q].name); if (b->qn > 1) { d = fmt_s(d, " +"); fmt_u(d, b->qn - 1); } txt8n(VRAM_WINDOW, TX, 24, s, 0, 18); gauge(TX, 25, 17, (s16)b->prog, (s16)b->need, UIT_PR1); }
        else if (full && b->side == SD_ME) plane_rect(VRAM_WINDOW, TX, 24, 18, 2, FLAT);
    } else if (full) { /* ничего не выбрано: цели задания. Гвоздь — дело впереди, плюс — сделано */
        u16 i, n = 0, y; info_clear(); portrait(0, 0, 0); while (n < 5 && goal_line[n]) n++;
        for (i = 0, y = n < 5 ? 22 : 21; i < n; i++, y += n < 3 ? 2 : 1) { txt8n(VRAM_WINDOW, TX, y, goal_line[i], 0, 18); if (goal_line[i][0] == (char)0x95) plane_put(VRAM_WINDOW, TX, y, UIA(UIT_BULL)); }
    }
}
static void hint_line(void) {
    char s[48], *d = s; const Btn *b; u16 cost = 0;
    if (hot != last_hot) msg_top = 0;
    if (hot > 7 || !btn[hot].act || (msg_top && mtime)) { txt8n(VRAM_WINDOW, TX, 26, mtime ? mbuf : "", 0, 30); return; }
    b = &btn[hot];
    switch (b->act) {
    case PA_BUILD: cost = btype[b->arg].cost; d = fmt_s(d, btype[b->arg].name); break;
    case PA_TRAIN: if (b->arg >= UPG_ATK) { cost = upg_cost(SD_ME, b->arg); d = fmt_s(d, b->arg == UPG_ATK ? "ОСТРЕЕ КЛИНКИ" : b->arg == UPG_ARM ? "КРЕПЧЕ БРОНЯ" : "БОЛЬШЕ ИХОРА"); } else { cost = utype[b->arg].cost; d = fmt_s(d, brief(utype[b->arg].name, 12)); d = fmt_s(d, "  МЯСО "); d = fmt_u(d, utype[b->arg].meat); } break;
    case PA_SKILL: { const Unit *u = first_sel(); if (!u || !u->hero) return; d = fmt_s(d, skills[u->hero - 1][b->arg].name); d = fmt_s(d, "  МАНА "); d = fmt_u(d, skills[u->hero - 1][b->arg].mana); break; }
    case PA_SPELL: { static const char *const sn[] = {"", "ТОНИК ОТ ВСЕГО", "ПРОПОВЕДЬ", "ЯРОСТЬ", "КОРНИ", "ОГНЕННЫЙ ШАР", "ЧУЖАЯ ВОЛЯ"}; d = fmt_s(d, sn[b->arg]); break; }
    default: { static const char *const an[] = {"", "ИДТИ", "АТАКОВАТЬ", "СТОЯТЬ", "ДЕРЖАТЬ МЕСТО", "ПАТРУЛЬ", "", "", "", "", "ОТМЕНИТЬ", "ЧИНИТЬ", "ПРОДАТЬ ЗА ПОЛЦЕНЫ", "ТОЧКА СБОРА", "ЕЩЁ ЗДАНИЯ", "ДОБЫВАТЬ ИХОР", "ВЕРНУТЬСЯ С ГРУЗОМ"}; d = fmt_s(d, an[b->act]); } }
    if (cost) { d = fmt_s(d, "  ИХОР "); d = fmt_u(d, cost); }
    txt8n(VRAM_WINDOW, TX, 26, s, 0, 30);
}
static s32 ichor_shown; static u16 meat_shown;
void panel_pal(u8 fac) {
    static const u16 ui_pal[16] = {0x000, 0x000, 0x422, 0x644, 0xCEE, 0x024, 0x046, 0x28C, 0x062, 0x0A2, 0x0CE, 0x620, 0xE84, 0x22C, 0x866, 0x000};
    static const u16 uni[16] = {0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0, 0, 0, 0x48E, 0xEC4};
    u16 i;
    copy_words(&pal_panel[0], ui_pal, 16); copy_words(&pal_panel[16], uni, 16); copy_words(&pal_panel[32], uni, 16);
    for (i = 0; i < 3; i++) pal_panel[32 + 11 + i] = pal_panel[16 + 11 + i] = team_ramp[fac][i];
    for (i = 0; i < 16; i++) { u16 c = pal_panel[32 + i], g = (u16)((((c >> 1) & 7) + ((c >> 5) & 7) * 2 + ((c >> 9) & 7)) >> 3); pal_panel[48 + i] = (u16)((g << 1) | (g << 5) | ((g + (g > 0 && g < 7)) << 9)); }
}
void panel_init(void) {
    memset(icon_cur, 255, sizeof icon_cur); memset(btn, 0, sizeof btn); panel_pal(side[SD_ME].fac);
    ui_load(); panel_side(T_SHROUD); { u16 i; for (i = 0; i < 64; i++) plane_put(VRAM_WINDOW, i & 7, (u16)(20 + (i >> 3)), ATTR(0, 1, T_MINI + i)); } rail_box(8); page = 0; dirty = 1; place_bt = 255; cmd_wait = 0; sel_bld = 0; sel_n = 0; hot = last_hot = 255; in_panel = 0; mtime = 0; tip_t = 0; mark.t = 0; shown_port = port_want = 255; icon_wait = 0; icon_all = 1; sq_lost = 0; ichor_shown = -1; meat_shown = 0xFFFF; mdirty = 1; cur_x = 160; cur_y = FIELD_H / 2; row_top = 0; dragging = held_a = 0; event_cell = 0;
}
void panel_restore(int lost) { /* lost — разговор занимал тайлы значков, лица и мини-карты; пауза — только верхнюю рейку и всё, что ниже счёта */
    if (lost) { memset(icon_cur, 255, sizeof icon_cur); shown_port = 255; mini_show(); ichor_shown = -1; meat_shown = 0xFFFF; }
    if (!lost) { rail_top(8); plane_rect(VRAM_WINDOW, TX, 21, 30, 6, FLAT); }
    port_want = 255; dirty = 1; mdirty = 1; icon_all = 1; if (!lost) panel_tick();      /* луч ещё идёт по полю боя: успеваем всё */
}
static u8 gdirty;
void panel_goals(void) { gdirty = 1; }
void panel_tick(void) {
    char s[24], *d; u8 i;
    if (sel_n && !first_sel()) { sel_n = 0; dirty = 1; }
    if (dirty) { icons_show(); info(1); dirty = sq_lost = 0; if (hot < 8) mdirty = 1; }
    else if (gdirty && !sel_n && !sel_bld) info(1);
    else if (sq_lost && !(b_frame & 7)) { sq_lost = 0; tick8 = 2; if (sel_n > 1) squad(0); else dirty = 1; }      /* команды ведущего сверим следующим кадром */
    else { tick8++; if ((tick8 & 15) == 3) icons_show(); else if ((tick8 & 15) == 11) info(0); }
    if (icon_wait) for (i = 0; i < 8; i++) if ((icon_wait >> i) & 1) icon_tiles(i);
    port_try(); gdirty = 0;
    if (side[SD_ME].ichor != ichor_shown && (!(b_frame & 3) || ichor_shown < 0)) { /* счётчик бежит к новому числу пятнадцать раз в секунду */
        s32 v = side[SD_ME].ichor, q = v - ichor_shown; ichor_shown = ichor_shown < 0 ? v : ichor_shown + (q > 8 || q < -8 ? q >> 1 : q);
        fmt_u(s, (u32)(ichor_shown > 99999 ? 99999 : ichor_shown)); txt8n(VRAM_WINDOW, TX + 1, 20, s, 0, 5);
    }
    { u16 v = (u16)(side[SD_ME].meat * 256 + CAP_OF(&side[SD_ME])); if (v != meat_shown) { meat_shown = v; d = fmt_u(s, v >> 8); d = fmt_s(d, "/"); fmt_u(d, v & 255); txt8n(VRAM_WINDOW, TX + 7, 20, s, 0, 5); } }
    if (hot != last_hot || mdirty) { mdirty = 0; hint_line(); last_hot = hot; }
    if (mtime && !--mtime) mdirty = 1;
    if (tip_t) tip_t--;
}

/* ---------- спрайты панели и курсора: зовётся первой, они выше всех ---------- */
static void corners(s16 x0, s16 y0, s16 x1, s16 y1, u16 t) { u16 a = ATTR(2, 1, T_FX + t); spr_put(x0, y0, SPR_SIZE(1, 1), a); spr_put((s16)(x1 - 8), y0, SPR_SIZE(1, 1), a | T_HF); spr_put(x0, (s16)(y1 - 8), SPR_SIZE(1, 1), a | T_VF); spr_put((s16)(x1 - 8), (s16)(y1 - 8), SPR_SIZE(1, 1), a | T_HF | T_VF); }
#define MINI_X0 (u16)((64 - map_w) >> 1)
#define MINI_Y0 (u16)(160 + ((64 - map_h) >> 1))
static void panel_marks(void) { /* капля, окорок и рамка обзора на мини-карте */
    s16 x = (s16)(cam_x >> 4), y = (s16)(cam_y >> 4);
    if (in_panel == 2) { /* пад на мини-карте: рамка — не где вы, а что откроется */
        x = (s16)(cur_x - MINI_X0 - 10); y = (s16)(cur_y - MINI_Y0 - 5); if (x > (s16)(map_w - 20)) x = (s16)(map_w - 20); if (y > (s16)(map_h - 10)) y = (s16)(map_h - 10); if (x < 0) x = 0; if (y < 0) y = 0;
    }
    x += (s16)MINI_X0; y += (s16)MINI_Y0;
    spr_put(TX * 8, 160, SPR_SIZE(1, 1), ATTR(2, 1, T_FX + FXT_DROP)); spr_put(TX * 8 + 48, 160, SPR_SIZE(1, 1), ATTR(2, 1, T_FX + FXT_MEAT));
    corners((s16)(x - 1), (s16)(y - 1), (s16)(x + 22), (s16)(y + 12), FXT_CORNER);
}
/* меню или вопрос поверх боя: указатель виден, только если играют мышью */
void menu_sprites(int marks) { if (ptr_on) spr_put(cur_x, cur_y, SPR_SIZE(2, 2), ATTR(2, 1, T_FX)); if (marks) panel_marks(); }
void panel_sprites(void) {
    s16 x, y; u8 k = cur_kind;
    if (!hide_cursor) { u16 o = (k == 0) ? 0 : 8; cur_next = (u8)(o + 1); spr_put((s16)(cur_x - o), (s16)(cur_y - o), SPR_SIZE(2, 2), ATTR(2, 1, T_FX + k * 4)); }
    panel_marks();
    if (in_panel == 1 || (hot < 8 && btn[hot].act)) { u8 i = in_panel ? pslot : hot; x = ICON_X(i); y = ICON_Y(i); corners(x, y, (s16)(x + 24), (s16)(y + 24), FXT_CORNER); }
    if (tip_t & 8 && tip_act) { u8 i; for (i = 0; i < 8; i++) if (btn[i].act == tip_act && btn[i].arg == tip_arg) { x = ICON_X(i); y = ICON_Y(i); corners(x, y, (s16)(x + 24), (s16)(y + 24), FXT_CORNER); } }
    if (event_cell && mtime > 160 && (mtime & 8)) spr_put((s16)(CX(event_cell) + (64 - map_w) / 2 - 4), (s16)(156 + CY(event_cell) + (64 - map_h) / 2), SPR_SIZE(1, 1), ATTR(2, 1, T_FX + FXT_CORNER_E));
}
static void bld_frame(const Bld *b, u16 t) { s16 x = (s16)(b->x * 16 - cam_x), y = (s16)(b->y * 16 - cam_y); if (x > -48 && x < 320 && y > -48 && y < FIELD_H) corners((s16)(x - 1), (s16)(y - 4), (s16)(x + b->w * 16 + 1), (s16)(y + b->h * 16 + 1), t); }
void field_sprites(void) { /* поверх поля: разметка стройки, рамка выделения, метка приказа */
    if (place_bt != 255 && cur_y < FIELD_H) {
        const BType *b = &btype[place_bt]; u16 x = (u16)((cur_x + cam_x) >> 4), y = (u16)((cur_y + cam_y) >> 4), i, j; int ok;
        if (x >= (b->w >> 1)) x -= b->w >> 1;
        if (y >= (b->h >> 1)) y -= b->h >> 1;
        ok = place_bt == BT_WALL ? (m_pass[CELL(x, y)] & PB_BUILD) && !m_bld[CELL(x, y)] : bld_can(SD_ME, place_bt, x, y);
        for (j = 0; j < b->h; j++) for (i = 0; i < b->w; i++) { u16 c = CELL(x + i, y + j); int g = ok || ((place_bt == BT_DOCK || (m_pass[c] & PB_BUILD)) && !(m_bld[c] & 0xBF) && !m_unit[c]); spr_put((s16)((x + i) * 16 - cam_x), (s16)((y + j) * 16 - cam_y), SPR_SIZE(2, 2), ATTR(2, 1, T_FX + (ok ? FXT_CELL_OK : g ? FXT_CELL_OK : FXT_CELL_NO))); }
    }
    if (dragging) { s16 x0 = (s16)(dx0 - cam_x), y0 = (s16)(dy0 - cam_y), x1 = cur_x, y1 = cur_y, t; if (x0 > x1) { t = x0; x0 = x1; x1 = t; } if (y0 > y1) { t = y0; y0 = y1; y1 = t; } if (x1 - x0 > 10 || y1 - y0 > 10) corners(x0, y0, (s16)(x1 < x0 + 16 ? x0 + 16 : x1), (s16)(y1 < y0 + 16 ? y0 + 16 : y1), FXT_CORNER); }
    if (mark.t) { mark.t--; spr_put((s16)(CX(mark.cell) * 16 - cam_x), (s16)(CY(mark.cell) * 16 - cam_y), SPR_SIZE(2, 2), ATTR(2, 1, T_FX + (mark.kind ? FXT_CUR_ATTACK : (mark.t & 8) ? FXT_CUR_MARK0 : FXT_CUR_MARK1))); }
    if (tip_t & 8 && tip_bld && blds[tip_bld].state != BS_FREE) bld_frame(&blds[tip_bld], FXT_CORNER);
    if (sel_bld && blds[sel_bld].state != BS_FREE) { const Bld *b = &blds[sel_bld]; bld_frame(b, b->side == SD_ME ? FXT_CORNER : FXT_CORNER_E); if (b->side == SD_ME && b->rally && b->type != BT_HQ && b->type < BT_WALL) { s16 rx = (s16)(CX(b->rally) * 16 - cam_x), ry = (s16)(CY(b->rally) * 16 - cam_y); if (rx > -16 && rx < 320 && ry > -16 && ry < FIELD_H && b->type != BT_MEAT && b->type != BT_TOWER) spr_put(rx, ry, SPR_SIZE(2, 2), ATTR(2, 1, T_FX + ((b_frame & 16) ? FXT_CUR_MARK0 : FXT_CUR_MARK1))); } }
}

/* ---------- ввод ---------- */
void ctrl_init(void) { if (reel_tick) return; pad_down = pad_up = 0; mouse_dx = mouse_dy = 0; mouse_down = mouse_up = 0; }
volatile s16 tv_pad[3];                                       /* геймпад на странице: [0] — курсор ведёт стик, а не мышь; [1], [2] — сдвиг карты правым стиком. На приставке здесь нули */
volatile u16 ctrl_vbl;                                        /* страница смотрит сюда: управление боем живо, жесты — боевые */
static u8 mini_new;                                          /* только что пришли на мини-карту: 2 — крестовину ещё не отпустили, 1 — отпустили, 3 — первым нажали вправо */
static void mini_in(void) { in_panel = mini_new = 2; hot = 255; speed_t = 0; msg(sel_n ? "^A — СМОТРЕТЬ, ^Z — В БОЙ" : "^A — СМОТРЕТЬ ТУДА"); cur_kind = FXT_CUR_MARK1 / 4; cur_x = (s16)(MINI_X0 + ((cam_x + 160) >> 4)); cur_y = (s16)(MINI_Y0 + ((cam_y + FIELD_H / 2) >> 4)); sfx(SFX_CLICK); }
static void show_sel(void) { /* C ещё раз: выбранный за краем экрана — карта едет к нему */
    const Bld *b = &blds[sel_bld]; const Unit *u = first_sel(); u16 c; s16 x, y; if (!sel_bld && !u) return;
    c = sel_bld ? CELL(b->x + (b->w >> 1), b->y + (b->h >> 1)) : u->cell; x = (s16)(CX(c) * 16 - cam_x); y = (s16)(CY(c) * 16 - cam_y);
    if (x < 0 || x > 304 || y < 0 || y > FIELD_H - 16) { cam_center(c); field_x = 160; field_y = FIELD_H / 2; }
}
void ctrl_tick(void) {
    ctrl_vbl = vbl_count;
    u16 k = pad_held, d = pad_down, up = pad_up; u8 md = mouse_down, mu = mouse_up, drag = mouse_held & MB_M; s16 mx = mouse_dx, my = mouse_dy, sx = 0, sy = 0; u8 pressed = 0, released = 0;
    pad_down = pad_up = 0; mouse_down = mouse_up = 0;
    if (mx || my) { s16 x = cur_x, y = cur_y; u16 s; if (!drag) { x += mx; y += my; } s = irq_save(); cur_x = x; cur_y = y; mouse_dx -= mx; mouse_dy -= my; irq_restore(s); }     /* одним махом: обратный ход складывает их сам; под замком — четыре команды, иначе опоздает смена палитры */
    if ((mx || my || md) && !drag) { use_mouse = !tv_pad[0]; in_panel = 0; }           /* стик — та же крестовина: край поля двигает карту, подсказки говорят о кнопках */
    if (tv_pad[1] | tv_pad[2]) { cam_x += tv_pad[1]; cam_y += tv_pad[2]; tv_pad[1] = tv_pad[2] = 0; cam_clamp(); }
    if (drag) { if (mx || my) { cam_x -= mx; cam_y -= my; cam_clamp(); } held_a = 0; dragging = 0; }     /* средняя кнопка (или палец): карта едет за рукой */
    if (d & K_A) smart_a = 1; if (md & MB_L) smart_a = 0;                                                                          /* А после движения указателя — всё равно приказ, как с пада */
    if (k & 15) use_mouse = 0;
    if (in_panel && (d & (K_X | K_Y | K_MODE) || (in_panel == 1 && !(sel_n | sel_bld)))) icons_out();      /* рота, герой и место боя — прямо из значков; а если выбранного не стало, значкам взяться неоткуда */
    if (in_panel) { /* пад ходит по кнопкам */
        if (in_panel == 2) { /* левее значков — карта: A смотреть туда, Z идти туда с боем, вправо за край — обратно к значкам */
            const u16 mx0 = MINI_X0, my0 = MINI_Y0; s16 v = 1;
            /* зашли нечаянно — короткое «вправо» тут же выводит обратно к значкам; подержали — повело курсор */
            if (mini_new == 2) { if (!(k & 15)) mini_new = 1; else if (++speed_t < 14) k &= ~15; else mini_new = speed_t = 0; }
            else if (mini_new == 1) { if (d & 15) mini_new = (k & 15) == K_RIGHT ? 3 : 0; }
            else if (mini_new) { if (!(k & 15)) { in_panel = 1; sfx(SFX_CLICK); return; } if ((k & 15) != K_RIGHT || speed_t > 10) mini_new = 0; }
            if (k & 15) { if (speed_t < 30) speed_t++; v = (s16)(1 + (speed_t >> 4)); } else speed_t = 0;
            if (d & K_RIGHT && cur_x >= (s16)(mx0 + map_w - 2)) { in_panel = 1; sfx(SFX_CLICK); return; }
            if (k & K_LEFT) cur_x -= v; if (k & K_RIGHT) cur_x += v; if (k & K_UP) cur_y -= v; if (k & K_DOWN) cur_y += v;
            if (cur_x < (s16)mx0 + 1) cur_x = (s16)(mx0 + 1); if (cur_x > (s16)(mx0 + map_w - 2)) cur_x = (s16)(mx0 + map_w - 2);
            if (cur_y < (s16)my0 + 1) cur_y = (s16)(my0 + 1); if (cur_y > (s16)(my0 + map_h - 2)) cur_y = (s16)(my0 + map_h - 2);
            if (d & (K_A | K_Z)) { if (d & K_Z && sel_n) cmd_wait = PA_AMOVE; else { field_x = 160; field_y = FIELD_H / 2; } panel_click(cur_x, cur_y, 0); icons_out(); }
            else if (d & (K_B | K_C)) { icons_out(); sfx(SFX_BACK); }
            if (d & K_START) b_pause = 1;
            return;
        }
        if (d & K_LEFT) {
            if (!(pslot & 3)) { mini_in(); return; }
            pslot--;
        }
        if (d & K_RIGHT) pslot = (pslot & 4) | ((pslot + 1) & 3);
        if (d & (K_UP | K_DOWN)) pslot ^= 4;
        if (d & 15) sfx(SFX_CLICK);
        hot = pslot; cur_kind = 0; cur_x = (s16)(ICON_X(pslot) + 14); cur_y = (s16)(ICON_Y(pslot) + 14);
        if (d & K_A) panel_key(pslot);
        if (d & (K_B | K_C)) { if (d & K_C) show_sel(); icons_out(); sfx(SFX_BACK); }
        if (d & K_Z) lead_next();
        if (d & K_START) b_pause = 1;
        return;
    }
    if (!use_mouse) {
        if (k & 15) { s16 v; if (speed_t < 40) speed_t++; v = (s16)(1 + (speed_t >> 3)); if (k & K_B) v += 3; if (k & K_LEFT) cur_x -= v; if (k & K_RIGHT) cur_x += v; if (k & K_UP) cur_y -= v; if (k & K_DOWN) cur_y += v; } else speed_t = 0;
        if (cur_x < 6) { sx = cur_x - 6; cur_x = 6; } if (cur_x > 313) { sx = cur_x - 313; cur_x = 313; }
        if (cur_y < 6) { sy = cur_y - 6; cur_y = 6; } if (cur_y > FIELD_H - 7) { sy = cur_y - (FIELD_H - 7); cur_y = FIELD_H - 7; }
        if (sx || sy) { if (speed_t > 20) { sx = (s16)(sx + (sx > 0) - (sx < 0)); sy = (s16)(sy + (sy > 0) - (sy < 0)); } }
    } else {
        if (cur_x < 0) cur_x = 0;
        if (cur_x > 319) cur_x = 319;
        if (cur_y < 0) cur_y = 0;
        if (cur_y > 223) cur_y = 223;
        if (cur_x < 4) sx = -6; else if (cur_x > 315) sx = 6;
        if (cur_y < 4) sy = -6; else if (cur_y > 219) sy = 6;
    }
    if (sx || sy) { if (sx > 8) sx = 8; if (sx < -8) sx = -8; if (sy > 8) sy = 8; if (sy < -8) sy = -8; cam_x += sx; cam_y += sy; cam_clamp(); }
    hot = cur_y >= FIELD_H ? slot_at(cur_x, cur_y) : 255;
    pressed = (u8)((d & K_A) != 0 || (md & MB_L)); released = (u8)((up & K_A) != 0 || (mu & MB_L));
    if (pressed) { held_a = 1; dx0 = cur_x + cam_x; dy0 = cur_y + cam_y; if (cur_y >= FIELD_H) { held_a = 0; click(0); } else if (cmd_wait || place_bt != 255) { held_a = place_bt == BT_WALL ? 2 : 0; click(0); } }
    if (held_a == 2 && place_bt == BT_WALL) { static u16 lw; u16 c = CELL((cur_x + cam_x) >> 4, (cur_y + cam_y) >> 4); if (c != lw && !m_bld[c]) { lw = c; if (side[SD_ME].ichor >= btype[BT_WALL].cost && wall_put(SD_ME, c)) { side[SD_ME].ichor -= btype[BT_WALL].cost; sfx(SFX_PLACE); } } }
    if (held_a == 1) { s16 ax = (s16)(cur_x + cam_x - dx0), ay = (s16)(cur_y + cam_y - dy0); if (ABS(ax) > 7 || ABS(ay) > 7) dragging = 1; }
    if (cur_x < 64 && cur_y >= FIELD_H && (mouse_held & MB_L)) panel_click(cur_x, cur_y, 0);
    if (released) { if (held_a == 1) { if (dragging) sel_box(dx0, dy0, cur_x + cam_x, cur_y + cam_y); else click(0); } held_a = 0; dragging = 0; }
    if (md & MB_R) click(1);
    if (d & K_B) { if (place_bt != 255 || cmd_wait) { place_bt = 255; cmd_wait = 0; sfx(SFX_BACK); } else if (sel_n || sel_bld) { sel_clear(); sfx(SFX_BACK); } }
    if (d & K_C) { if (btn[0].act || btn[5].act || btn[7].act) { drop(); icons_in(btn[0].act ? 0 : btn[5].act ? 5 : 7); sfx(SFX_CLICK); } else { u16 q = bld_near(CELL(cam_x >> 4, cam_y >> 4), SD_ME, BT_HQ); if (q) { sel_clear(); sel_bld = (u8)q; icons_in(0); sfx(SFX_SELECT); } else { icons_in(0); mini_in(); } } }      /* никто не выбран — стройка, а без базы — мини-карта; карта остаётся где была, домой везёт второе C */
    if (d & K_X) sel_army();
    if (d & K_Y) next_hero();
    if (d & K_Z && sel_n && cur_y < FIELD_H) { cmd_wait = PA_AMOVE; click(0); }
    if (d & K_MODE && event_cell) cam_center(event_cell);
    if (d & K_START || md & MB_S) b_pause = 1;
    /* вид курсора: проверка под ним дорогая — раз в 4 кадра */
    if ((b_frame & 3) && cur_y < FIELD_H && place_bt == 255 && !cmd_wait) return;
    if (cur_y >= FIELD_H || place_bt != 255) cur_kind = 0;
    else if (cmd_wait == PA_AMOVE) cur_kind = 3;
    else if (cmd_wait) cur_kind = 2;
    else {
        u8 t = cursor_over(); const Unit *f = sel_n ? first_sel() : NULL; u16 c = CELL((cur_x + cam_x) >> 4, (cur_y + cam_y) >> 4);
        if (t) { u8 sd = t < TB ? units[t].side : blds[t - TB].side; cur_kind = f && f->side == SD_ME && FOES(SD_ME, sd) ? 3 : 1; }
        else if (f && f->side == SD_ME) { u8 m = pass_mask(UTYPE(f)); cur_kind = (UTYPE(f)->fl & UF_HARV) && (m_pass[c] & PB_ICHOR) && (m_fog[c] & FOG_SEEN) ? 4 : (m_fog[c] & FOG_SEEN) && (m_pass[c] & m) ? 5 : 2; }
        else cur_kind = 0;
    }
}
