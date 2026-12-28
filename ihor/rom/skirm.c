/* skirm.c — схватка: любая армия против любых, на любой из шести карт. */
#include "game.h"
#include "ui.h"
typedef struct { const char *name, *hint; u32 off; u8 w, h, biome, music, np; u16 st[4]; } SkMap;
#define SM(k, nm, hn, mus, n, a, b, c, d) {nm, hn, MAP_##k, MAP_##k##_W, MAP_##k##_H, MAP_##k##_B, mus, n, {a, b, c, d}}
static const SkMap maps[] = {
    SM(SK1, "Два брода", "Двое. Река, два моста и соседи.", MUS_CALM, 2, SK1_A, SK1_B, 0, 0),
    SM(SK2, "Красное блюдце", "Трое. Ихор — посередине. Опарыш — тоже.", MUS_TRIBAL, 3, SK2_A, SK2_B, SK2_C, 0),
    SM(SK3, "Белая тишина", "Двое. Узкие ущелья. Громко не кричать.", MUS_CALM2, 2, SK3_A, SK3_B, 0, 0),
    SM(SK4, "Гиблая вода", "Четверо в одном болоте. Болото — пятое.", MUS_ALIEN, 4, SK4_A, SK4_B, SK4_C, SK4_D),
    SM(SK5, "Четыре острова", "Четверо. Без флота вы — вид с берега.", MUS_WAR, 4, SK5_A, SK5_B, SK5_C, SK5_D),
    SM(SK6, "Арена Златоглава", "Четверо на площади. Зрителей эвакуировали.", MUS_BOSS, 4, SK6_A, SK6_B, SK6_C, SK6_D)};
#define NMAP (sizeof maps / sizeof *maps)
static u8 o_map, o_fac, o_foe[3] = {2, 6, 6}, o_rich = 1, o_hero; static Battle sb; static u8 seat[4];
static const u16 rich[3] = {900, 2200, 6000}; static const char *const rich_n[3] = {"впроголодь", "прилично", "до отвала"}, *const hero_n[7] = {"Велена", "Жмых", "Сэлие", "Озрик", "Урга", "Счетовод", "без героя"}, *const fac_n[8] = {"Ржавые Псы", "Империя", "Каганат", "Двор", "Коллегиум", "Пришлые", "случайно", "никого"}, *const df[3] = {"Турист", "Наёмник", "Мясо"};
static void base(u8 sd, u16 c) {
    u8 x = (u8)CX(c), y = (u8)CY(c); Unit *u; put_b(BT_HQ, sd, (u8)(x - 1), (u8)(y - 1)); u = put((u8)(side[sd].fac * 9 + R_HARV), sd, x, (u8)(y + 3)); if (u) order(u, O_HARVEST, u->cell, 0); squad(sd, sd == SD_ME ? "IIIRR" : "IIRR", (u8)(x + 2), (u8)(y + 3), 0);
}
static void sk_setup(void) {
    const SkMap *m = &maps[o_map]; u8 i; base(SD_ME, m->st[seat[0]]); if (o_hero < 6) hero_place(o_hero, (u16)(m->st[seat[0]] + 3 + 2 * MW));
    for (i = 0; i < 3; i++) if (sb.fac[SD_E1 + i] != FC_NEUT) { u8 k; base((u8)(SD_E1 + i), m->st[seat[i + 1]]); side[SD_E1 + i].ichor = rich[o_rich] + 300; ai_side((u8)(SD_E1 + i), (u16)(200 + i * 70), (u16)(110 + i * 20), (u8)(5 + difficulty)); ai_free((u8)(SD_E1 + i), o_map == 4); for (k = 0; k < 3; k++) if (k != i) side[SD_E1 + i].foe |= (u8)(1 << (SD_E1 + k)); }
    for (i = 0; i < 10; i++) { u16 c = (u16)(CELL(4 + rnd_n((u16)(m->w - 8)), 4 + rnd_n((u16)(m->h - 8)))); u8 q; u16 far = 99; for (q = 0; q < m->np; q++) { u16 d = dist_cells(c, m->st[q]); if (d < far) far = d; } if (far < 11 || (m_pass[c] & PB_FOOT)) continue; if (i < 3) item_put(c, IT_FOOD, (u8)rnd_n(11)); else if (i < 5) item_put(c, IT_ICHOR, 30); else if (i == 5) item_put(c, IT_HEAL, 0); else if (i == 6) item_put(c, IT_RELIC, (u8)(2 + rnd_n(RL_COUNT - 2))); else { static const u8 an[6][2] = {{UG_N_WOLF, UG_N_SHEEP}, {UG_N_BOAR, UG_N_COW}, {UG_N_BEAR, UG_N_WOLF}, {UG_N_SPIDER, UG_N_CROW}, {UG_N_SPIDER, UG_N_ZOMBIE}, {UG_N_CROW, UG_N_CHICKEN}}; herd(an[m->biome][i & 1], (u8)CX(c), (u8)CY(c), 3); } }
    if (m->biome == 1) maggot_put(CELL(m->w / 2, m->h / 2));
    goal_set(0, "Остаться одному"); if (o_hero < 6) goal_set(1, "Сберечь лицо");
}
static void sk_script(void) {
    u8 i, left = 0; static const char *const bye[4] = {"ОДНИМ СОСЕДОМ МЕНЬШЕ", "СТАЛО ТИШЕ", "НАСЛЕДНИКОВ НЕТ", "ЗЕМЛЯ ОСВОБОДИЛАСЬ"}; if (b_frame & 31) return;
    for (i = 0; i < 3; i++) { u8 s = (u8)(SD_E1 + i); if (sb.fac[s] == FC_NEUT) continue;
        if (!side[s].nbld && side[s].nunit) { /* нет дома — нет и войска: искать последнего беглеца по кустам не придётся */
            u16 k; for (k = 1; k <= unit_hi; k++) { Unit *u = &units[k]; if (ALIVE(u) && u->side == s) { if (u->vis) fx_new(UG_FX_PUFF, u->x >> 4, u->y >> 4, 4, 1); unit_remove(u); } } }
        if (side[s].nbld || side[s].nunit) left++; else if (!(ms_var[0] & (1 << i))) { ms_var[0] |= (s16)(1 << i); msg(bye[rnd_n(4)]); sfx(SFX_WIN); } }
    if (!left) victory(); if (!side[SD_ME].nbld && army_of(SD_ME) == 0) defeat("Здесь были вы.");
}
static void line(u8 row, const char *a, const char *b) { vwf_pitch = 16; vwf_xy(0, (u16)(row * 8 + 4)); vwf_line_clear(); page_str(10, (u16)(row * 8 + 4), a); page_right(294, (u16)(row * 8 + 4), b); }
static void all(void) { const SkMap *m = &maps[o_map]; line(3, "Карта", m->name); line(5, "Ваша армия", fac_n[o_fac]); line(7, "Герой", hero_n[o_hero]); line(9, "Первый враг", fac_n[o_foe[0]]); line(11, "Второй враг", m->np > 2 ? fac_n[o_foe[1]] : "не поместится"); line(13, "Третий враг", m->np > 3 ? fac_n[o_foe[2]] : "не поместится"); line(15, "Ихор", rich_n[o_rich]); line(17, "Сложность", df[difficulty]); vwf_pitch = 11; vwf_xy(0, 180); vwf_line_clear(); page_mid(180, m->hint, 0); }
void skirmish(void) {
    static const u8 rw[10] = {3, 5, 7, 9, 11, 13, 15, 17, 19, 25}; u8 c = 8, was; 
    for (;;) {
        s16 st = 0; was = 255; mus_play(MUS_WORLD); page_open(NOPIC, 0, 0, 0, "СХВАТКА"); page_rule(2); all(); page_mid(156, "В бой!", 0); page_pal(22, 2, PP_DIM); page_show();
        while (!st) {
            s8 d = 0; if (was != c) { if (was != 255) page_rect(0, rw[was], 38, 2, PP_INK); page_rect(0, rw[c], 38, 2, PP_SEL); was = c; } vwf_flush(); page_idle();
            if (pad_down & K_UP) { c = (u8)((c + 8) % 9); sfx(SFX_CLICK); } if (pad_down & K_DOWN) { c = (u8)((c + 1) % 9); sfx(SFX_CLICK); }
            if (ptr_move() || mouse_down) { s16 k = (s16)((cur_y >> 3) - pg_y - 1); u8 i; for (i = 0; i < 9; i++) if (k == rw[i] || k == rw[i] + 1) { c = i; if (mouse_down & MB_L) d = i < 8 && cur_x < 160 ? -1 : 1; } }
            if (pad_down & K_LEFT) d = -1; if (pad_down & (K_RIGHT | K_A | K_C)) d = 1; if ((pad_down & K_B) || (mouse_down & MB_R)) st = -1; if ((pad_down & K_START) || (d && c == 8)) st = 1;
            pad_down = 0; mouse_down = 0;
            if (d && !st) { switch (c) { case 0: o_map = (u8)((o_map + NMAP + d) % NMAP); break; case 1: o_fac = (u8)((o_fac + 6 + d) % 6); break; case 2: o_hero = (u8)((o_hero + 7 + d) % 7); break; case 3: o_foe[0] = (u8)((o_foe[0] + 7 + d) % 7); break; case 4: o_foe[1] = (u8)((o_foe[1] + 8 + d) % 8); break; case 5: o_foe[2] = (u8)((o_foe[2] + 8 + d) % 8); break; case 6: o_rich = (u8)((o_rich + 3 + d) % 3); break; case 7: difficulty = (u8)((difficulty + 3 + d) % 3); break; } sfx(SFX_CLICK); all(); }
        }
        sfx(st > 0 ? SFX_OK : SFX_BACK); page_close(); if (st < 0) break;
        { const SkMap *m = &maps[o_map]; u8 i, k; HeroSt keep[NHERO]; u8 r; copy_words((u16 *)(void *)keep, (const u16 *)(const void *)heroes, sizeof keep / 2); memset(&sb, 0, sizeof sb);
          for (i = 0; i < 4; i++) seat[i] = i; for (i = 0; i < m->np; i++) { k = (u8)rnd_n(m->np); r = seat[i]; seat[i] = seat[k]; seat[k] = r; }
          sb.w = m->w; sb.h = m->h; sb.biome = m->biome; sb.music = m->music; sb.start = m->st[seat[0]]; sb.map_off = m->off; sb.tech = 0xFFFFFFFF; sb.ichor = rich[o_rich]; sb.setup = sk_setup; sb.script = sk_script; sb.title = "СХВАТКА"; for (i = 0; i < NSIDE; i++) sb.fac[i] = FC_NEUT; sb.fac[SD_ME] = o_fac;
          for (i = 0; i < m->np - 1; i++) { u8 f = o_foe[i]; if (f == 7) continue; if (f == 6) f = (u8)rnd_n(6); sb.fac[SD_E1 + i] = f; } sb.pal1 = FC_NEUT; for (i = 0; i < 3; i++) if (sb.fac[SD_E1 + i] != FC_NEUT) { sb.pal3 = sb.fac[SD_E1 + i]; break; } if (sb.pal3 == o_fac) sb.pal3 = (u8)(o_fac == FC_EMP ? FC_HORDE : FC_EMP);
          memset(heroes, 0, sizeof heroes); if (o_hero < 6) { heroes[o_hero].on = 1; heroes[o_hero].level = 3; } fed = 0; battle_run(&sb); copy_words((u16 *)(void *)heroes, (const u16 *)(const void *)keep, sizeof keep / 2); }
    }
    mus_fade();
}
