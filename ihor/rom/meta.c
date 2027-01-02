/* meta.c — между боями: карта мира, газета, итоги, лагерь, отряд, рынок. */
#include "game.h"
#include "ui.h"
#define X(n) NEWS_##n,
static const u32 news_off[NW_COUNT] = {NEWS_LIST};
#undef X
static const s16 mpt[][2] = {MAP_PTS};
#define T_META 1440                                           /* за картиной: 48 тайлов флажков, кольцо, крест, точки */
/* ---------- карта мира ---------- */
/* чей флаг над местом после каждой пройденной миссии: D псы, E империя, H каганат, C двор, L маги, V пришлые, '.' ничей */
static const struct { u8 pt; const char *own; } flags[] = {
    {MPT_M1, ".EEEEEEEEEEEEE"}, {MPT_M2, "HHEEEEEEEEEEEE"}, {MPT_M4, "DDDDEEEEEEEEED"}, {MPT_M5, "HHHHHHHHHHHHHH"}, {MPT_M6, "......DDDDDDDD"}, {MPT_M9, "EEEEEEEEEDDDDD"}, {MPT_M10, "EEEEEEEEEEDDDD"}, {MPT_DOGS, "DDDDEEEEEEEEDD"},
    {MPT_EMP, "EEEEEEEEEEEEDD"}, {MPT_COURT, "CCCCCCCCEECCCC"}, {MPT_COLL, "LLLLLLLLLLLLLL"}, {MPT_HIVE, "VVVVVVVVVVVVVV"}, {MPT_C1, "EEEEEEEEEEEEDD"}, {MPT_C2, "HHHHHEEEEEEHHH"}, {MPT_C3, ".......EEEEEDD"}};
static u16 map_t; static u8 map_stage, map_from, map_to; static u16 trail;
static s16 lerp(s16 a, s16 b, u16 k) { return (s16)(a + (s16)(((s32)(b - a) * (s16)k) >> 6)); }
static void way(u16 k, s16 *x, s16 *y) { /* дуга между местами: 0..64 */ s16 h = (s16)((k * (64 - k)) >> 6); *x = lerp(mpt[map_from][0], mpt[map_to][0], k); *y = (s16)(lerp(mpt[map_from][1], mpt[map_to][1], k) - h); }
static void map_draw(void) {
    u16 i; s16 x, y; map_t++;
    if (map_to != map_from) { u16 n = trail >> 2; if (trail < 64) { way(trail, &x, &y); spr_put(x - 2, y - 14, SPR_SIZE(2, 2), ATTR(3, 1, T_META + ((map_t >> 3) & 1) * 4)); }
        for (i = 1; i < n && i < 16; i++) { way(i * 4, &x, &y); spr_put(x - 4, y - 4, SPR_SIZE(1, 1), ATTR(3, 1, T_META + 56 + ((map_t >> 2) % 16 == i))); } }
    if (trail >= 64 || map_to == map_from) { x = mpt[map_to][0]; y = mpt[map_to][1]; spr_put(x - 7, y - 7, SPR_SIZE(2, 2), ATTR(3, 1, T_META + 52)); if (map_t & 16) spr_put(x - 8, y - 8, SPR_SIZE(2, 2), ATTR(3, 1, T_META + 48)); }
    for (i = 0; i < sizeof flags / sizeof *flags; i++) { char c = flags[i].own[map_stage]; u8 f = c == 'D' ? 0 : c == 'E' ? 1 : c == 'H' ? 2 : c == 'C' ? 3 : c == 'L' ? 4 : c == 'V' ? 5 : 9; if (f < 9) spr_put((s16)(mpt[flags[i].pt][0] - 1), (s16)(mpt[flags[i].pt][1] - 15), SPR_SIZE(2, 2), ATTR(3, 1, T_META + f * 8 + (((map_t + i * 5) >> 4) & 1) * 4)); }
}
static void map_load_pic(u8 stage) { cine_open(); talk_hush(); pic_out(); pic_top = 160; pic_load(SC_MAP, 0, 20, VRAM_PLANE_B, 0, 0, T_PIC, 0); pal_set(3, A16(META_PAL)); map_stage = stage; }
static void meta_tiles(void) {
    u16 v = T_META * 32; while (dma_room() < 1000) { spr_begin(); frame_end(); } dma_push(A16(META_FLAG), v, 768); dma_push(A16(META_RING), (u16)(v + 48 * 32), 64); dma_push(A16(META_CROSS), (u16)(v + 52 * 32), 64); dma_push(A16(META_DOT), (u16)(v + 56 * 32), 32); spr_begin(); frame_end();
}
void map_screen(u8 m) {
    const Mission *q = &missions[m]; char t[48], *d; u16 k;
    mus_play(MUS_WORLD); map_load_pic(m); meta_tiles(); map_from = m ? missions[m - 1].pt : missions[0].pt; map_to = q->pt; trail = 0; map_t = 0;
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FLAT)); pal_panel[48 + 4] = 0x0CE; pic_fx(0); idle_draw = map_draw; pal_fade(20); while (pal_busy()) { spr_begin(); map_draw(); frame_end(); }
    d = fmt_s(t, "МИССИЯ "); d = fmt_u(d, (u32)m + 1); d = fmt_s(d, ". "); fmt_s(d, q->title); txt8n(VRAM_WINDOW, 5, 21, t, 3, 34); txt8n(VRAM_WINDOW, 5, 23, q->place, 0, 34);
    for (k = 0; k < 130 && trail < 64; k++) { spr_begin(); map_draw(); frame_end(); if (k & 1) trail++; if (!(k & 15)) sfx(SFX_CLICK); if (hit()) trail = 64; } trail = 64; sfx(SFX_STAMP);
    talk_cap = t; say(NARR, q->line); talk_cap = NULL; talk_hush(); idle_draw = pic_draw; cine_skip = 0;
}
/* ---------- газета ---------- */
static void news_head(const char *t, u8 row, u8 pal) { vwf_tall = 1; page_mid((u16)(row * 8), t, 0); vwf_tall = 0; page_pal(row, 2, pal); }
void news_screen(u8 m) { /* разворот: на первой полосе — главное, на второй — то, что дочитывают до конца */
    const News *n = news_of(m); char t[60], *d; u16 y, x, i; static u16 cell[14];
    mus_play(MUS_BRIEF); page_open(NOPIC, 0, 0, 0, NULL);
    page_mid(1, "ВЕСТНИК ИСТИНЫ", 1); page_pal(0, 2, PP_INK); d = fmt_s(t, "№ "); d = fmt_u(d, 1140 + m * 7u); fmt_s(d, " · выходит, когда разрешат"); vwf_pitch = 11; page_mid(22, t, 0); page_pal(2, 2, PP_DIM); page_rule(4);
    { const char *s = n->head; if (vwf_len(s) * 2 <= 304) { page_mid(42, s, 1); y = 7; } else { char a[40]; u16 k, cut = 0, best = 9999, all = vwf_len(s), run = 0; for (k = 0; s[k]; k++) { if (s[k] == ' ' && k < 39) { u16 q = run > all - run ? run : (u16)(all - run); if (k && (s[k - 1] == '.' || s[k - 1] == '!') && q < 150) q = (u16)(q > 40 ? q - 40 : 0); if (q < best) { best = q; cut = k; } } run += vwf_w((u8)s[k]); } for (k = 0; k < cut; k++) a[k] = s[k]; a[cut] = 0; page_mid(41, a, 1); page_mid(60, s + cut + 1, 1); y = 9; } page_pal(5, (u8)(y - 4), PP_RED); }
    /* фото 112x80 слева, текст справа и под ним: холст один, поэтому переносим сами */
    y++; lz_unpack(A16(news_off[n->photo]), (u16 *)(void *)(big_buf + 8704)); dma_now(big_buf + 8704, (u16)(1300 * 32), 140 * 16);
    for (x = 0; x < 10; x++) { for (i = 0; i < 14; i++) cell[i] = ATTR(0, 1, 1300 + x * 14 + i); while (dma_room() < 20) { spr_begin(); frame_end(); } { u16 *b = dma_alloc(14); if (b) { copy_words(b, cell, 14); dma_push(b, (u16)(VRAM_PLANE_B + (1 + y + x) * 128 + 4), 14); } } }
    { const char *s = n->lead; u16 yy = (u16)(y * 8), cx = 128; while (*s) { if (*s == ' ') { cx += vwf_w(' '); s++; continue; } { const char *e = s; u16 w = 0; while (*e && *e != ' ') w += vwf_w((u8)*e++); if (cx + vwf_word(s) > 300) { yy += 11; cx = yy < (y + 10) * 8 ? 128 : 6; } vwf_xy(cx, yy); while (s < e) vwf_put((u8)*s++); cx += w; } } }
    page_show(); sfx(SFX_PAGE); page_wait(); page_turn(); vwf_pitch = 11;
    /* вторая полоса */
    news_head("ВЕСТНИК ИСТИНЫ · СТРАНИЦА ВТОРАЯ", 0, PP_DIM); page_rule(2); news_head(n->side_h, 3, PP_RED); page_para(6, 40, n->side, 4); page_rule(11); news_head("КУРС ДНЯ", 12, PP_RED);
    { static const char *const nm[4] = {"Ихор, глоток", "Мясо, голова", "Хлеб, если найдёте", NULL}; u8 up; for (i = 0; i < 4; i++) { const Rate *r = &rate_of[m < 12 ? m : 11]; page_str(40, (u16)(112 + i * 11), i < 3 ? nm[i] : r->what); if (i < 3) { fmt_u(t, i == 0 ? r->ichor : i == 1 ? r->meat : r->bread); page_right(264, (u16)(112 + i * 11), t); (void)up; } else page_right(264, (u16)(112 + i * 11), r->price); } }
    page_rule(20); news_head("ОБЪЯВЛЕНИЯ", 21, PP_RED); page_mid(185, n->ad ? n->ad : ads[(m * 2 + 1) % 24], 0); { const char *q = tale_news(); page_mid(196, q ? q : ads[m * 2 % 24], 0); } page_ready(); page_wait(); page_close();
}
/* ---------- итоги ---------- */
static void stat(u16 y, const char *a, u32 v, const char *u) { char t[24], *d = fmt_u(t, v); fmt_s(d, u); page_str(24, y, a); page_right(280, y, t); }
static const char *const rank_name[6] = {"Свидетель", "Мародёр", "Наёмник", "Живодёр", "Победитель", "Легенда. Посмертно"};
void result_screen(u8 m) {
    char t[64], *d; u16 pay, sc; u8 r, i, a, b; static const u8 pic[NMIS] = {SC_HILL, SC_PUMPS, SC_FOREST, SC_WARS, SC_PIT, SC_SEA, SC_COUNCIL, SC_SWAMP, SC_PUMPS, SC_PASS, SC_SIEGE, SC_DUEL, SC_HEART};
    pay = (u16)(100 + m * 25 + bstat.kills * 4 + bstat.razed * 15); if (bstat.time < 900) pay += (u16)((900 - bstat.time) >> 3); sc = (u16)(bstat.kills * 2 + bstat.razed * 6); sc = sc > bstat.lost * 3 ? (u16)(sc - bstat.lost * 3) : 0; r = sc < 6 ? 0 : sc < 20 ? 1 : sc < 45 ? 2 : sc < 80 ? 3 : bstat.lost < 6 ? 5 : 4;
    a = (u8)rnd_n(11); b = (u8)rnd_n(11); g.gold += pay; if (ingr[a] < 9) ingr[a]++; if (ingr[b] < 9) ingr[b]++; g.kills += bstat.kills; g.lost += bstat.lost; g.time += bstat.time;
    { int ok = contract_ok(m); u8 had = g.contracts == m + 1; if (ok) g.gold += contracts[m].pay;
    page_open(pic[m], 5, 8, PF_FIRE, "ИТОГ"); vwf_pitch = 11; if (had) { d = fmt_s(t, "Контракт «"); d = fmt_s(d, contracts[m].name); d = fmt_s(d, ok ? "» выполнен: +" : "» сорван"); if (ok) fmt_u(d, contracts[m].pay); page_str(24, 130, t); page_pal(16, 2, ok ? PP_INK : PP_DIM); } }
    stat(20, "Врагов стало меньше на", bstat.kills, ""); stat(32, "Мяса израсходовано", bstat.lost, ""); stat(44, "Зданий освобождено от стен", bstat.razed, ""); stat(56, "Ихора выкачано", bstat.mined, ""); stat(68, "Время работы, минут", bstat.time / 60, "");
    page_rule(10); stat(90, "Уплачено", pay, " грошей"); d = fmt_s(t, "Найдено на поле: "); d = fmt_s(d, ingr_name[a]); d = fmt_s(d, ", "); fmt_s(d, ingr_name[b]); page_str(24, 101, t); d = fmt_s(t, "Рота говорит о вас: «"); d = fmt_s(d, rank_name[r]); fmt_s(d, "»"); page_str(24, 114, t); page_pal(14, 2, PP_RED);
    (void)i; page_show(); for (i = 0; i < 3; i++) { sfx(SFX_COIN); { u8 k; for (k = 0; k < 7; k++) page_idle(); } } page_wait(); page_close();
}
int defeat_screen(void) { /* 0 — ещё раз, 1 — в лагерь, 2 — в титул */
    static const char *const q[8] = {"Рота умеет проигрывать. Рота всё умеет.", "Мёртвые не жалуются. Живые — без остановки.", "План был хороший. Жалко, его прочитал враг.", "Историю пишут победители. Вас там нет.", "Жмых сварил поминальный суп. Хватило на всех. Всех стало меньше.", "Есть и хорошая новость: платить теперь почти некому.", "Повторение — мать учения. А отец — тот, кто нас бил.", "Если долго смотреть в бездну, она пришлёт счёт."};
    MenuIt it[3] = {{"ЕЩЁ РАЗ", "ТЕ ЖЕ ЛЮДИ. НУ, ПОЧТИ", 0}, {"В ЛАГЕРЬ", "ПОДУМАТЬ. ПОЕСТЬ. ВЕРНУТЬСЯ", 0}, {"СДАТЬСЯ", "В ТИТУЛЬНЫЙ ЭКРАН", 0}}; u8 r;
    if (!has_camp(g.mission)) { it[1].off = 1; it[1].hint = "ЛАГЕРЯ ЗДЕСЬ НЕТ. ЕСТЬ ПОЛЕ"; }
    mus_play(MUS_LAMENT); pic_show(SC_LOSE, PF_EMBER); cine_skip = 0; say(NARR, q[rnd_n(8)]); r = cine_menu("ВСЁ ПЛОХО", it, 3, 0); mus_fade(); cine_close(); return r == 255 ? 1 : r;
}
/* лагерь идёт вместе с ротой: место — по главе, люди у огня — по сюжету */
u8 camp_pic(void) {
    int u = (g.flags & GF_URGA) != 0;
    switch (g.mission) { case 0: case 1: return SC_CAMP; case 2: return SC_CAMPS; case 3: return SC_CAMP2; case 5: return SC_CAMPW; case 6: return SC_CAMPW2; case 7: return SC_CAMPB; case 8: return SC_CAMPS3; case 9: return SC_CAMPN; case 10: return u ? SC_CAMPN2 : SC_CAMPN3; default: return u ? SC_CAMPR2 : SC_CAMPR; }
}
u16 camp_fx(void) { return g.mission == 9 || g.mission == 10 ? PF_FLAME | PF_SNOW : PF_FLAME; }
/* ---------- отряд ---------- */
static const u8 h_face[NHERO] = {CH_VELENA, CH_ZHMYH, CH_SELIE, CH_OZRIK, CH_URGA, CH_COUNT};
static const char *const h_bio[NHERO] = {"Капитан. Стреляет, командует, не прощает.", "Повар. Лечит, рубит, путает эти занятия.", "Лучница. Триста лет, а всё ещё подросток.", "Архимаг. Магии не знает. Это тайна.", "Каган. Кулаки, цепи и право первого удара.", "Пришлый. Считает. Иногда — вслух."};
static void team_line(u8 row, u8 h, u8 cur) { char t[40], *d; (void)cur; page_str(10, (u16)(row * 8 + 4), chars[h_face[h]].name); d = fmt_s(t, "уровень "); d = fmt_u(d, heroes[h].level); page_str(120, (u16)(row * 8 + 4), t); d = fmt_s(t, heroes[h].relic[0] ? relics[heroes[h].relic[0]].name : "—"); page_right(296, (u16)(row * 8 + 4), t); }
u8 bag_n(u8 r) { return r < RL_BAG ? g.bag[r] : (u8)(g.rare >> (r - RL_BAG) & 1); }
void bag_add(u8 r) { if (r >= RL_BAG) g.rare |= (u8)(1 << (r - RL_BAG)); else if (g.bag[r] < 9) g.bag[r]++; }
void bag_del(u8 r) { if (r >= RL_BAG) g.rare &= (u8)~(1 << (r - RL_BAG)); else if (g.bag[r]) g.bag[r]--; }
static void team_screen(void) {
    u8 on[NHERO], n = 0, i, c = 0;
    for (i = 0; i < NHERO; i++) if (heroes[i].on) on[n++] = i;
    for (;;) {
        page_open(camp_pic(), 9, 8, camp_fx(), "ОТРЯД"); for (i = 0; i < n; i++) team_line((u8)(2 + i * 2), on[i], 0); { char t[80]; page_str(10, 118, keyed(t, "Кому сменить реликвии? ^B — назад.", sizeof t)); } page_pal(14, 2, PP_DIM); page_rect(0, (u8)(2 + c * 2), 38, 2, PP_SEL); page_show(); c = page_menu(n, 2, c, 2); page_close(); if (c == 255) return;
        { u8 h = on[c], s = 0, first = 1, from = 1; for (;;) { const char *it[14]; u8 id[14], k = 0, r, all = 0, end; char t[48], *d; static char nm[12][28]; const char *ht[14];
            if (first) page_open(NOPIC, 0, 0, 0, NULL); else page_turn(); page_head(chars[h_face[h]].name, h_bio[h]); d = fmt_s(t, "Уровень "); d = fmt_u(d, heroes[h].level); if (heroes[h].level < 10) { d = fmt_s(d, ", до следующего "); d = fmt_u(d, (u32)(hero_need(heroes[h].level) - heroes[h].xp)); } page_mid(28, t, 0); page_rule(5);
            for (i = 0; i < 2; i++) { d = fmt_s(t, i ? "Вторая: " : "Первая: "); fmt_s(d, heroes[h].relic[i] ? relics[heroes[h].relic[i]].name : "пусто"); page_str(10, (u16)(50 + i * 12), t); if (heroes[h].relic[i]) page_str(20, (u16)(50 + i * 12), ""); }
            page_rule(9); for (i = 1; i < RL_COUNT; i++) all += bag_n(i) != 0; if (all <= 12) from = 1; end = all > 12 ? 11 : 12;        /* больше дюжины — мешок листается */
            for (i = from; i < RL_COUNT && k < end; i++) if (bag_n(i)) { it[k] = relics[i].name; if (bag_n(i) > 1) { d = fmt_s(nm[k], relics[i].name); d = fmt_s(d, " ("); d = fmt_u(d, bag_n(i)); fmt_s(d, ")"); it[k] = nm[k]; } ht[k] = relics[i].hint; id[k++] = i; } end = i;
            if (all > 12) { it[k] = "Копнуть глубже"; ht[k] = "Мешок у роты бездонный. Проверено"; id[k++] = 254; } it[k] = "Снять всё"; ht[k] = "Всё в мешок. Герой останется честным"; id[k++] = 0; it[k] = "Назад"; ht[k] = k > 1 ? "К остальным" : "Мешок пуст. Загляните на рынок"; id[k++] = 255; if (s >= k) s = 0;
            pg_cols = 2; pg_hint = ht; pg_hint_y = 196; page_pal(24, 2, PP_DIM);                /* до 14 пунктов в две колонки, внизу — слово о выбранном */
            page_list(it, k, 10, s, 2); if (first) page_show(); else page_ready(); first = 0; r = page_menu(k, 10, s, 2); if (r == 255 || id[r] == 255) { page_close(); break; } s = r;
            if (id[r] == 254) { from = from > 1 ? 1 : end; s = 0; sfx(SFX_PAGE); }
            else if (!id[r]) { for (i = 0; i < 2; i++) if (heroes[h].relic[i]) { bag_add(heroes[h].relic[i]); heroes[h].relic[i] = 0; } }
            else { u8 slot = heroes[h].relic[0] ? heroes[h].relic[1] ? 0 : 1 : 0; if (heroes[h].relic[slot]) bag_add(heroes[h].relic[slot]); heroes[h].relic[slot] = id[r]; bag_del(id[r]); sfx(SFX_PICK); } } }
    }
}
/* ---------- рынок ---------- */
static const u16 rl_cost[RL_BAG] = {0, 0, 220, 320, 260, 240, 300, 340, 280, 260, 380, 420};
static void restock(void) { u8 i, j; for (i = 0; i < 3; i++) do { g.stock[i] = (u8)rnd_n(11); for (j = 0; j < i && g.stock[j] != g.stock[i]; j++) {} } while (j < i); if (!rnd_n(4)) g.stock[2] = 11;      /* бабушкино печенье завозят редко */
    for (i = 4; i < 6; i++) g.stock[i] = (u8)(2 + rnd_n(RL_BAG - 2)); if (g.stock[4] == g.stock[5]) g.stock[5] = (u8)(g.stock[5] == RL_BAG - 1 ? 2 : g.stock[5] + 1); }
static void coins(char *t) { char *d = fmt_s(t, "РЫНОК. В кошеле "); d = fmt_u(d, g.gold); fmt_s(d, " грошей"); }
void market(void) { /* вторая строка — голос торговца: о том, на что смотрит курсор */
    static const char *const jokes[6] = {"«Всё честное. Кроме цены.»", "«Возврата нет. Покупатели тоже не вернулись.»", "«Берите два — вдруг первый вас переживёт.»", "«Это не краденое. Это освобождённое.»", "«Торговаться можно. Помогает ли? Нет.»", "«Война войной, а обед — пять грошей.»"};
    static const char *const deal[3] = {"«Бочка полная. Нюхать не советую.»", "«Все трое целые. Я пересчитал дважды.»", "«Враг честный. Просто сонный.»"}, *const dn[3] = {"Бочка ихора: 400 на старте боя", "Трое ветеранов на один бой", "Взятка: враг проспит полторы минуты"}; static const u16 dc[3] = {80, 150, 100}; static const u8 db[3] = {BN_ICHOR, BN_MEN, BN_LATE};
    u8 cur = 0, first = 1; mus_play(MUS_CAMP);
    for (;;) {
        static char nm[3][24]; const char *it[10], *ht[10]; u16 cost[10]; u8 i, k = 0, act[10], c; char t[48];
        coins(t); if (first) page_open(SC_TAVERN, 7, 5, PF_FIRE | PF_FLAME, NULL); else page_turn(); page_head(t, NULL);
        for (i = 0; i < 3; i++) if (g.stock[i] < 12) { fmt_s(nm[i], ingr_name[g.stock[i]]); if ((u8)nm[i][0] >= 0xE0) nm[i][0] = (char)(nm[i][0] - 0x20); it[k] = nm[i]; ht[k] = ingr_hint[g.stock[i]]; cost[k] = (u16)(g.stock[i] == 11 ? 70 : g.stock[i] == 2 || g.stock[i] == 9 || g.stock[i] == 10 ? 55 : 30); act[k++] = i; }
        for (i = 4; i < 6; i++) if (g.stock[i] && g.stock[i] < RL_BAG) { it[k] = relics[g.stock[i]].name; ht[k] = relics[g.stock[i]].hint; cost[k] = rl_cost[g.stock[i]]; act[k++] = i; }
        for (i = 0; i < 3; i++) if (!(g.bonus & db[i])) { it[k] = dn[i]; ht[k] = deal[i]; cost[k] = dc[i]; act[k++] = (u8)(10 + i); }
        it[k] = "Уйти"; ht[k] = jokes[rnd_n(6)]; cost[k] = 0; act[k++] = 99;
        for (i = 0; i < k; i++) if (cost[i]) { fmt_u(t, cost[i]); page_right(294, (u16)((3 + i * 2) * 8 + 4), t); }
        if (cur >= k) cur = 0; pg_hint = ht; pg_hint_y = 13; page_list(it, k, 3, cur, 2); if (first) page_show(); else page_ready(); first = 0;
        for (;;) { c = page_menu(k, 3, cur, 2); if (c == 255 || act[c] == 99) { page_close(); return; } cur = c; if (g.gold >= cost[c]) break; sfx(SFX_DENY); }
        g.gold -= cost[c]; sfx(SFX_COIN); i = act[c]; if (i < 4) { if (ingr[g.stock[i]] < 9) ingr[g.stock[i]]++; g.stock[i] = 99; } else if (i < 6) { bag_add(g.stock[i]); g.stock[i] = 99; } else g.bonus |= db[i - 10];
    }
}
/* ---------- лагерь ---------- */
void camp(void) {
    static const char *const nm[8] = {"В ПОХОД", "СОВЕТ", "ОТРЯД", "КОТЁЛ", "ТАВЕРНА", "РЫНОК", "КОДЕКС", "СОХРАНИТЬ"}; u8 cur = 0, i;
    if (g.met != g.mission + 1) { g.met = (u8)(g.mission + 1); restock(); g.heard = 0; }
    for (;;) {
        MenuIt it[8]; static char hint[48]; char *d;
        for (i = 0; i < 8; i++) { it[i].name = nm[i]; it[i].off = 0; } it[0].hint = "МИР НЕ ЖДЁТ. МИР ЕСТ"; it[1].hint = g.talk > g.mission ? "ВСЁ СКАЗАНО" : "У КОСТРА МОЛЧАТ О ВАЖНОМ"; it[2].hint = "КТО ЖИВ, ВО ЧТО ОДЕТ"; it[4].hint = "СЛУХИ, РАБОТА, НЕПРИЯТНОСТИ"; it[6].hint = "ЧТО МЫ ЗНАЕМ. И ЧТО НАМ СОВРАЛИ";
        if (g.dish[0]) { static char nn[40]; dish_name(g.dish, nn); d = fmt_s(hint, "СЪЕДЕНО: "); for (i = 0; nn[i] && i < 28; i++) { u8 c = (u8)nn[i]; *d++ = (char)(c >= 0xE0 ? c - 0x20 : c == 0xB8 ? 0xA8 : c); } *d = 0; it[3].hint = hint; } else it[3].hint = "ТРИ КУСКА ЧЕГО УГОДНО"; if (!heroes[HR_ZHMYH].on) { it[3].off = 1; it[3].hint = "КОТЛА НЕТ. ПОВАРА ТОЖЕ. ПОКА"; }
        { static char gh[40]; d = fmt_s(gh, "В КОШЕЛЕ ГРОШЕЙ: "); fmt_u(d, g.gold); it[5].hint = gh; } it[7].hint = "НА СЛУЧАЙ, ЕСЛИ ВСЁ КАК ОБЫЧНО";
        mus_play(MUS_CAMP); pic_show(camp_pic(), camp_fx()); cine_skip = 0; cur = cine_menu("ЛАГЕРЬ «РЖАВЫХ ПСОВ»", it, 8, cur);
        switch (cur) {
        case 0: talk_hush(); return; case 1: council(); g.talk = (u8)(g.mission + 1); break; case 2: cine_close(); team_screen(); break; case 3: cauldron(); break; case 4: tavern(); break; case 5: cine_close(); market(); break; case 6: cine_close(); codex_screen(); break;
        case 7: save_put(g_slot); sfx(SFX_STAMP); if (heroes[HR_ZHMYH].on) say(CH_ZHMYH, "Записал. Если помрём — начнём с этого места. Удобно, да?"); else say(CH_SOLDIER, "Записал. Если помрём — начнём отсюда. Место приметное: вон бочка.|Просто бочка."); break;
        default: { static const MenuIt q[2] = {{"ОСТАТЬСЯ", "ТУТ ТЕПЛО", 0}, {"В ТИТУЛ", "НЕСОХРАНЁННОЕ ЗАБУДЕТСЯ", 0}}; if (cine_menu("УЙТИ?", q, 2, 0) == 1) { go_title = 1; cine_close(); return; } cur = 0; } }
    }
}
