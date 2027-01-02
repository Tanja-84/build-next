/* front.c — от включения до боя: студия, титул, вступление, настройки, ячейки. */
#include "game.h"
#include "ui.h"
#define T_MENU2 1420
static void plate(u8 sc, u16 x, u16 y, u16 base) { const u16 *h = A16((sc == SC_LOGO ? SCN_LOGO : SCN_KOTEL)); pic_load(sc, 0, (u8)h[1], VRAM_PLANE_A, (u8)x, (u8)y, base, ATTR(3, 1, 0)); }
void logo_screen(void) {
    u16 t; idle_draw = pic_draw; font_load(0); plate(SC_KOTEL, 9, 5, T_PIC); txt8(VRAM_PLANE_A, 14, 21, "ПРЕДСТАВЛЯЕТ", 3); pic_fx(0); display_on(); pal_fade(20); frames_wait(16); sfx(SFX_BUBBLE);
    for (t = 0; t < 190; t++) { spr_begin(); frame_end(); if (t == 34) voice(VO_LOGO); if (t == 30 || t == 80 || t == 120) sfx(SFX_BUBBLE); if (t > 12 && hit()) break; }
    screen_off();
}
/* ---------- титул ---------- */
volatile u16 tv_off;
u8 title_screen(void) {
    static const char *const it[5] = {"ПРОДОЛЖИТЬ", "НОВАЯ ИГРА", "СХВАТКА", "КОДЕКС", "НАСТРОЙКИ"}; u16 n, t, idle_t = 0; u8 i, cur, first = 1, was = 255; Save s;
    for (i = 0; i < 3; i++) if (save_ok(i, &s)) first = 0;
    cur = first; n = full_load(SC_TITLE); plate(SC_LOGO, 5, 1, (u16)(T_FULL + n)); font_load(0); font_copy(T_MENU2, 4); ptr_load();
    pic_fx(PF_EMBER | PF_FIRE | PF_GLINT); display_on(); mus_play(MUS_TITLE); pal_fade(50); pad_down = 0; mouse_down = 0;
    while (pal_busy()) { spr_begin(); pic_draw(); frame_end(); }
    for (t = 0;; t++) { /* жмите старт */
        if (!(t & 31)) { char b[24]; u16 k; keyed(b, (t & 32) || tv_off ? "" : "НАЖМИТЕ ^S", sizeof b); k = slen(b) >> 1; txt8n(VRAM_PLANE_A, 10, 23, "", 3, (u16)(10 - k)); txt8n(VRAM_PLANE_A, (u16)(20 - k), 23, b, 3, (u16)(10 + k)); }
        spr_begin(); pic_draw(); frame_end(); if (hit()) break; if (t > 1500) { screen_off(); mus_fade(); return 9; }
    }
    voice(VO_TITLE); sfx(SFX_OK);
    for (;;) {
        if (was != cur) { for (i = first; i < 5; i++) { u16 x = (u16)(20 - ((slen(it[i]) + 1) >> 1)), y = (u16)(17 + i * 2); plane_rect(VRAM_PLANE_A, 10, y, 20, 1, 0); txt8(VRAM_PLANE_A, x, y, it[i], 3); if (i == cur) { txt8(VRAM_PLANE_A, x - 2, y, ">", 3); txt8(VRAM_PLANE_A, (u16)(x + slen(it[i]) + 1), y, "<", 3); } } was = cur; }
        spr_begin(); ptr_draw(); pic_draw(); frame_end(); if (++idle_t > 3000) { screen_off(); mus_fade(); return 9; }
        if (pad_down & K_UP) { cur = cur == first ? 4 : (u8)(cur - 1); sfx(SFX_CLICK); idle_t = 0; } if (pad_down & K_DOWN) { cur = cur == 4 ? first : (u8)(cur + 1); sfx(SFX_CLICK); idle_t = 0; }
        if (ptr_move() || mouse_down) { s16 k = (s16)((cur_y - 132) >> 4); idle_t = 0; if (k >= first && k < 5) { if (k != cur) { cur = (u8)k; sfx(SFX_CLICK); } if (mouse_down & MB_L) { mouse_down = 0; break; } } }
        if (pad_down & (K_A | K_C | K_START)) { pad_down = 0; break; }
        pad_down = 0; mouse_down = 0;
    }
    sfx(SFX_OK); mus_fade(); screen_off(); return cur;
}
/* ---------- вступление ---------- */
void intro(void) {
    cine_skip = 0; mus_play(MUS_BRIEF);
    pic_show(SC_FALL, PF_FIRE | PF_EMBER); say(NARR, "Три тысячи лет назад на Твердь упал бог.|Он был мёртв. Или делал вид."); if (cine_skip) goto end; sfx(SFX_BIGBOOM);
    pic_show(SC_CORPSE, PF_FIRE | PF_DRIFT); say(NARR, "Его кровь назвали ихором. Она лечит раны, двигает корабли по небу и продлевает жизнь королям. В основном — королям."); if (cine_skip) goto end;
    pic_show(SC_WARS, PF_FIRE | PF_EMBER | PF_FLAME); sfx(SFX_HORN); say(NARR, "За неё стали убивать через неделю.|Через месяц научились делать это хорошо."); if (cine_skip) goto end;
    pic_show(SC_PUMPS, PF_FIRE | PF_FLAME); sfx(SFX_STEAM); say(NARR, "Теперь у крови есть вышки, биржа и министерство. Мы живём на трупе бога. Мы пьём его кровь. Мы называем это цивилизацией."); if (cine_skip) goto end;
    pic_show(SC_HILL, PF_FLAME); say(NARR, "А ещё на Тверди есть те, кому платят за чужие войны. Вольная рота «Ржавые Псы»: шесть мечей, один котёл и долг за прошлую зиму.|Это история о том, как они поссорились со всем миром. От старости в ней умрёт один человек. И тот — случайно.");
end: talk_hush(); mus_fade(); cine_close(); cine_skip = 0;
}
/* ---------- ячейки ---------- */
Save g; u8 g_slot;
#define SV_MAGIC 0x4948
#define SV_OFF(k) (64 + (k) * 256)
static u16 sum_of(const Save *s) { const u8 *p = (const u8 *)s; u16 n = sizeof(Save) - 2, a = 0x1234; while (n--) a = (u16)(((a << 1) | (a >> 15)) + *p++); return a; }
int save_ok(u8 k, Save *o) { sram_read((u16)SV_OFF(k), (u8 *)o, sizeof(Save)); return o->magic == SV_MAGIC && o->ver == 1 && o->sum == sum_of(o); }
void save_put(u8 k) { g.magic = SV_MAGIC; g.ver = 1; g.diff = difficulty; copy_words((u16 *)(void *)g.hero, (const u16 *)(const void *)heroes, sizeof heroes / 2); { u8 i; for (i = 0; i < 12; i++) g.ingr[i] = ingr[i]; } g.sum = sum_of(&g); sram_write((u16)SV_OFF(k), (const u8 *)&g, sizeof g); g_slot = k; }
void save_get(u8 k) { u8 i; if (!save_ok(k, &g)) return; g_slot = k; difficulty = g.diff; copy_words((u16 *)(void *)heroes, (const u16 *)(const void *)g.hero, sizeof heroes / 2); for (i = 0; i < 12; i++) ingr[i] = g.ingr[i]; }
void game_new(void) { memset(&g, 0, sizeof g); memset(heroes, 0, sizeof heroes); memset(ingr, 0, 12); heroes[HR_VELENA].on = 1; heroes[HR_VELENA].level = 1; g.gold = 120; ingr[4] = 2; ingr[5] = 3; ingr[8] = 1; }
typedef struct { u8 magic, music, sfx, voice, diff, chk; } Opts;
void opts_load(void) { Opts o; sram_read(0, (u8 *)&o, sizeof o); if (o.magic != 0x5A || o.chk != (u8)(o.music + o.sfx * 3 + o.voice * 7 + o.diff * 11 + 5)) return; opt_music = o.music; opt_sfx = o.sfx; opt_voice = o.voice; difficulty = o.diff > 2 ? 1 : o.diff; }
void opts_save(void) { Opts o; o.magic = 0x5A; o.music = opt_music; o.sfx = opt_sfx; o.voice = opt_voice; o.diff = difficulty; o.chk = (u8)(o.music + o.sfx * 3 + o.voice * 7 + o.diff * 11 + 5); sram_write(0, (const u8 *)&o, sizeof o); }
static const char *const diff_name[3] = {"Турист", "Наёмник", "Мясо"};
static char *two(char *d, u16 v) { *d++ = (char)('0' + v / 10 % 10); *d++ = (char)('0' + v % 10); *d = 0; return d; }
int slot_screen(int load) { /* → 1, если выбрана ячейка. Курсор сразу на нужной: новой игре — пустая, продолжению — занятая */
    static char ln[3][56]; const char *it[3]; u8 i, c, full = 255, none = 255, at = g_slot; Save s;
    page_open(SC_TAVERN, 4, 9, PF_FIRE | PF_FLAME, load ? "Какую из своих жизней вы хотите продолжить?" : "Куда записать эту глупость?");
    for (i = 0; i < 3; i++) {
        char *d = fmt_s(ln[i], ""); *d++ = (char)('1' + i); d = fmt_s(d, ".  ");
        if (!save_ok(i, &s)) { if (none == 255) none = i; fmt_s(d, "пусто"); if (load && at == i) at = 255; } else { if (full == 255) full = i; d = fmt_s(d, s.mission >= NMIS ? "Всё кончено" : missions[s.mission].title); d = fmt_s(d, "  ·  "); d = fmt_s(d, diff_name[s.diff]); d = fmt_s(d, "  ·  "); d = fmt_u(d, s.time / 3600); *d++ = ':'; two(d, (u16)(s.time / 60 % 60)); } it[i] = ln[i]; }
    if (!load && none != 255) at = none; if (at == 255) at = full == 255 ? 0 : full;
    page_str(10, 132 - 24, load ? "Пустая ячейка — тоже чья-то жизнь. Не ваша." : "Занятая ячейка будет стёрта. Как и всё."); page_pal(13, 2, PP_DIM);
    page_list(it, 3, 4, i = at, 2); page_show();
    for (;;) { c = page_menu(3, 4, i, 2); if (c == 255) break; if (load && !save_ok(c, &s)) { sfx(SFX_DENY); i = c; continue; } g_slot = c; break; }
    page_close(); return c != 255;
}
int diff_screen(void) {
    static const char *const it[3] = {"Турист", "Наёмник", "Мясо"}; u8 c, k;
    static const char *const tx[3] = {"Враги вежливы и ходят строем. Сюжет — целиком, смерть — в рассрочку.", "Как задумано. Война — это работа. Работу делают в поту.", "Армия называет солдат мясом официально. Вы узнаете почему."};
    page_open(SC_HILL, 6, 6, PF_FLAME, "Кем вы сюда пришли?");
    vwf_pitch = 11; for (k = 0; k < 3; k++) { page_str(16, (u16)(27 + k * 40), it[k]); page_para(16, (u16)(39 + k * 40), tx[k], 2); }
    page_rect(0, (u8)(3 + difficulty * 5), 38, 5, PP_SEL); page_show(); c = page_menu(3, 3, difficulty, 5); if (c != 255) difficulty = c; page_close(); return c != 255;
}
/* ---------- настройки ---------- */
static u8 snd_i, sfx_i = 1, vo_i;
static void opt_all(void) {
    static const char *const mn[MUS_COUNT] = {"тишина", "Титул", "Приказ", "Карта мира", "Лагерь", "Затишье", "Лес", "Война", "Барабаны", "Пришлые", "Плач", "Босс", "Конец", "Победа", "Поражение", "Байки"}; char t[8];
    page_line(3, "Музыка", opt_music ? "играет" : "молчит"); page_line(5, "Звуки", opt_sfx ? "есть" : "нет"); page_line(7, "Голоса", opt_voice ? "говорят" : "молчат"); page_line(9, "Сложность", diff_name[difficulty]);
    page_line(12, "Послушать музыку", mn[snd_i]); fmt_u(t, sfx_i); page_line(14, "Послушать звук", t); fmt_u(t, vo_i); page_line(16, "Послушать голос", t); page_line(19, "Назад", "");
}
void options_screen(void) {
    u8 c = 0; static const u8 rw[8] = {3, 5, 7, 9, 12, 14, 16, 19}; u8 was = 0;
    page_open(NOPIC, 0, 0, 0, "НАСТРОЙКИ"); page_rule(2); opt_all(); page_rect(0, rw[0], 38, 2, PP_SEL); page_str(10, 186, "Влево и вправо — менять. Можно по одному."); page_pal(23, 2, PP_DIM); page_show(); mus_play(MUS_CAMP);
    for (;;) {
        s8 d = 0; if (was != c) { page_rect(0, rw[was], 38, 2, PP_INK); page_rect(0, rw[c], 38, 2, PP_SEL); was = c; } vwf_flush(); page_idle();
        if (pad_down & K_UP) { c = (u8)((c + 7) & 7); sfx(SFX_CLICK); } if (pad_down & K_DOWN) { c = (u8)((c + 1) & 7); sfx(SFX_CLICK); }
        if (ptr_move() || mouse_down) { s16 k = (s16)((cur_y >> 3) - pg_y - 1); u8 i; for (i = 0; i < 8; i++) if (k == rw[i] || k == rw[i] + 1) { c = i; if (mouse_down & MB_L) d = cur_x < 160 ? -1 : 1; } }
        if (pad_down & K_LEFT) d = -1; if (pad_down & (K_RIGHT | K_A | K_C)) d = 1; if ((pad_down & (K_B | K_START)) || (mouse_down & MB_R) || (d && c == 7)) { pad_down = 0; mouse_down = 0; sfx(SFX_BACK); break; }
        if (d) { switch (c) { case 0: opt_music ^= 1; if (opt_music) mus_restart(MUS_CAMP); else mus_stop(); break; case 1: opt_sfx ^= 1; break; case 2: opt_voice ^= 1; if (opt_voice) voice(VO_LOGO); break; case 3: difficulty = (u8)((difficulty + (d > 0 ? 1 : 2)) % 3); break;
                 case 4: snd_i = (u8)((snd_i + MUS_COUNT + d) % MUS_COUNT); if (snd_i) mus_restart(snd_i); else mus_stop(); break; case 5: sfx_i = (u8)(sfx_i + d); if (sfx_i >= SFX_COUNT) sfx_i = 1; if (!sfx_i) sfx_i = SFX_COUNT - 1; sfx(sfx_i); break; case 6: vo_i = (u8)((vo_i + VO_COUNT + d) % VO_COUNT); voice(vo_i); break; }
                 if (c < 4) sfx(SFX_CLICK); opt_all(); }
        pad_down = 0; mouse_down = 0;
    }
    opts_save(); mus_fade(); page_close();
}
