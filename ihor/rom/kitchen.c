/* kitchen.c — котёл Жмыха: двенадцать ингредиентов, двадцать рецептов, остальные триста сорок четыре — на свой страх и риск. */
#include "game.h"
#include "ui.h"
const char *const ingr_name[12] = {"глаз тролля", "волчий клык", "сгусток ихора", "гриб-хохотун", "перо грифона", "соль моря", "железная стружка", "слеза эльфа", "опарышево сало", "звёздная пыль", "кость бога", "бабушкино печенье"};
const char *const ingr_hint[12] = {"СМОТРИТ. ДАЖЕ ВАРЁНЫЙ", "ДЛЯ ТЕХ, КТО КУСАЕТСЯ", "БОЖЕСТВЕННО. БУКВАЛЬНО", "СМЕШНО ДО СМЕРТИ. ИНОГДА — БЕЗ СМЕХА", "ЩЕКОЧЕТ ИЗНУТРИ", "БЕЗ НЕЁ ПРЕСНО ДАЖЕ В АДУ", "МНОГО ЖЕЛЕЗА. МНОГО ПОЛЬЗЫ", "СОБРАНА БЕРЕЖНО. С ДРАКОЙ", "ВСЁ СКОЛЬЗКОЕ КОГДА-ТО БЫЛО САЛОМ", "СО ВКУСОМ ДАЛЁКОГО", "НАВАР НА ТРИ ТЫСЯЧИ ЛЕТ", "С МЕЛКИМ ШРИФТОМ НА ОБОРОТЕ"};
#define EYE 0
#define FNG 1
#define ICH 2
#define SHR 3
#define FEA 4
#define SLT 5
#define IRN 6
#define TER 7
#define FAT 8
#define STR 9
#define BON 10
#define COO 11
const Dish dishes[] = {
    {"Похлёбка берсерка", "Урон +25%, жизнь -10%", FNG, SLT, FAT, -10, 25, 0, 0},
    {"Щи из топора", "Жизнь +20%", SLT, IRN, FAT, 20, 0, 0, 0},
    {"Уха «Последний рейс»", "Скорость +20%", FEA, SLT, TER, 0, 0, 20, 0},
    {"Компот бессмертия", "Все раны заживают сами", ICH, TER, STR, 0, 0, 0, DW_REGEN},
    {"Холодец «Сосед»", "Четверо Безмолвных придут на запах. За вас", TER, FAT, BON, 0, 0, 0, DW_DEAD},
    {"Суп просветления", "Видна вся карта. И немного — будущее", EYE, SHR, STR, 0, 0, 0, DW_EYE},
    {"Куриный дух", "Скорость +30%, жизнь -10%", FEA, FEA, SLT, -10, 0, 30, 0},
    {"Шашлык по-имперски", "Урон +15%, жизнь +10%", FNG, IRN, COO, 10, 15, 0, 0},
    {"Железная каша", "Жизнь +35%, скорость -10%", SHR, IRN, IRN, 35, 0, -10, 0},
    {"Чай с Агатой", "Враг опоздает на две минуты", TER, COO, COO, 0, 0, 0, DW_LATE},
    {"Звёздная окрошка", "Мана копится вдвое быстрее", ICH, SLT, STR, 0, 0, 0, DW_MANA},
    {"Жаркое из клыков", "Урон +35%, жизнь -20%", FNG, FNG, FNG, -20, 35, 0, 0},
    {"Вдовьи слёзы", "Герои учатся вдвое быстрее", TER, TER, TER, 0, 0, 0, DW_XP},
    {"Ихор на косточке", "В бой — с лишними 700 ихора", ICH, BON, COO, 0, 0, 0, DW_ICHOR},
    {"Завтрак палача", "Урон +20%", FNG, IRN, BON, 0, 20, 0, 0},
    {"Пернатый мусс", "Умения героев готовы быстрее", FEA, TER, STR, 0, 0, 0, DW_COOL},
    {"Суп дня", "Всего понемногу: +10%", SHR, SLT, FAT, 10, 10, 10, 0},
    {"Борщ, который смотрит", "Урон +10%, видна вся карта", EYE, EYE, FAT, 0, 10, 0, DW_EYE},
    {"Пельмени раздора", "Трое добровольцев на запах", SLT, FAT, FAT, 0, 0, 0, DW_MEN},
    {"Последний ужин", "Всё +15%. Помолитесь повару", EYE, ICH, BON, 15, 15, 15, 0}};
const u8 ndish = sizeof dishes / sizeof *dishes;
static const char *const adj[12] = {"Глазастая", "Клыкастая", "Светящаяся", "Хохочущая", "Пернатая", "Солёная", "Железная", "Плакучая", "Жирная", "Звёздная", "Костлявая", "Казённая"};
static const char *const noun[12] = {"тюря", "поджарка", "размазня", "запеканка", "болтушка", "солянка", "баланда", "бурда", "каша", "окрошка", "похлёбка", "ватрушка"};
static const s8 p_hp[12] = {0, -5, 5, 0, -5, 0, 10, 0, 5, 0, 5, 5}, p_dm[12] = {0, 10, 5, 5, 0, 0, 5, -5, 0, 5, 0, -5}, p_sp[12] = {5, 0, 0, -5, 10, 5, -10, 0, -5, 5, 0, 0};
static void sort3(u8 *k) { u8 t; if (k[0] > k[1]) { t = k[0]; k[0] = k[1]; k[1] = t; } if (k[1] > k[2]) { t = k[1]; k[1] = k[2]; k[2] = t; } if (k[0] > k[1]) { t = k[0]; k[0] = k[1]; k[1] = t; } }
static s16 dish_of(const u8 *k) { u8 i; for (i = 0; i < ndish; i++) if (dishes[i].a == k[0] && dishes[i].b == k[1] && dishes[i].c == k[2]) return i; return -1; }
static char *pct(char *d, const char *n, s8 v) { if (!v) return d; d = fmt_s(d, n); *d++ = v < 0 ? '-' : '+'; d = fmt_u(d, (u32)(v < 0 ? -v : v)); return fmt_s(d, "% "); }
static s16 calc(const u8 *k, s8 *hp, s8 *dm, s8 *sp) { s16 i = dish_of(k); if (i >= 0) { *hp = dishes[i].hp; *dm = dishes[i].dmg; *sp = dishes[i].spd; } else { *hp = (s8)(p_hp[k[0]] + p_hp[k[1]] + p_hp[k[2]]); *dm = (s8)(p_dm[k[0]] + p_dm[k[1]] + p_dm[k[2]]); *sp = (s8)(p_sp[k[0]] + p_sp[k[1]] + p_sp[k[2]]); } return i; }
void dish_name(const u8 *kk, char *d) { u8 k[3]; s16 i; k[0] = (u8)(kk[0] - 1); k[1] = kk[1]; k[2] = kk[2]; i = dish_of(k); if (i >= 0) fmt_s(d, dishes[i].name); else { d = fmt_s(d, adj[k[0]]); *d++ = ' '; fmt_s(d, noun[k[2]]); } }
/* ---------- в бою ---------- */
u8 fed; static u8 what_now;
void dish_pre(void) { u8 k[3]; s16 i; Side *s = &side[SD_ME]; what_now = 0; if (!fed || !g.dish[0]) return; k[0] = (u8)(g.dish[0] - 1); k[1] = g.dish[1]; k[2] = g.dish[2]; i = calc(k, &s->b_hp, &s->b_dmg, &s->b_spd); if (i < 0) return; what_now = dishes[i].what; s->b_fl = what_now == DW_REGEN ? BFL_REGEN : what_now == DW_MANA ? BFL_MANA : what_now == DW_XP ? BFL_XP : what_now == DW_COOL ? BFL_COOL : 0; }
void ai_delay(u16 sec);
void dish_apply(void) {
    u8 h; u16 c; if (!fed) return; c = cur_battle->start; for (h = 0; h < NHERO; h++) if (herob[h].unit) { c = units[herob[h].unit].cell; break; }
    if (what_now == DW_ICHOR) side[SD_ME].ichor += 700;
    if (what_now == DW_EYE) { u16 q; for (q = 0; q < MCELLS; q++) m_fog[q] |= FOG_SEEN; }
    if (what_now == DW_DEAD) puts_n(UG_N_ZOMBIE, SD_ME, (u8)CX(c), (u8)CY(c), 4);
    if (what_now == DW_MEN) { puts_n(UG_DOGS_INF, SD_ME, (u8)CX(c), (u8)CY(c), 2); puts_n(UG_DOGS_RNG, SD_ME, (u8)CX(c), (u8)CY(c), 1); }
    if (what_now == DW_LATE) ai_delay(120);
    if (g.bonus & BN_ICHOR) side[SD_ME].ichor += 400;
    if (g.bonus & BN_LATE) ai_delay(90);
    if (g.bonus & BN_MEN) { u8 i; for (i = 0; i < 3; i++) { Unit *u = unit_new(i ? UG_DOGS_INF : UG_DOGS_HVY, SD_ME, c); if (u) { u->rank = 2; unit_stats(u); u->hp = u->maxhp; } } }
}
/* ---------- у котла ---------- */
static u16 ic_tile(u8 i) { return i < 8 ? (u16)(T_ICON + i * 9) : (u16)(T_MINI + (i - 8) * 9); }
static void put_icon(u8 slot, u16 x, u16 y, u8 pal) { u16 k; for (k = 0; k < 9; k++) plane_put(VRAM_WINDOW, (u16)(x + k % 3), (u16)(y + k / 3), ATTR(pal, 1, ic_tile(slot) + k)); }
static void kit_draw(u8 cur, const u8 *pot, u8 np) {
    u8 i; char s[4];
    for (i = 0; i < 12; i++) { put_icon(i, (u16)(2 + i * 3), 21, ingr[i] ? 2 : 3); s[0] = (char)('0' + (ingr[i] > 9 ? 9 : ingr[i])); s[1] = 0; txt8n(VRAM_WINDOW, (u16)(2 + i * 3), 24, i == cur ? ">" : "", 3, 1); txt8n(VRAM_WINDOW, (u16)(3 + i * 3), 24, s, i == cur ? 3 : 0, 2); }
    txt8n(VRAM_WINDOW, 2, 20, "КОТЁЛ ЖМЫХА. ТРИ КУСКА — И В ОГОНЬ", 3, 37);
    { char t[64], *d = t; for (i = 0; i < np; i++) { if (i) d = fmt_s(d, " + "); d = fmt_s(d, ingr_caps[pot[i]]); } *d = 0; txt8n(VRAM_WINDOW, 2, 25, np > 2 ? "В ОГОНЬ!" : np ? t : ingr[cur] ? ingr_hint[cur] : "", 0, 37); }
    txt8n(VRAM_WINDOW, 2, 27, ingr[cur] ? ingr_caps[cur] : "ПУСТО", 3, 37);
}
static const char *const zh[8] = {"Несъедобно. Съели.", "Три ложки — и ты уже скучаешь по дому. По чужому.", "Рецепт запишу. Чтобы больше никогда.", "Когда-то я сварил такое маршалу. Теперь маршал — я. Был. Неделю.", "Пахнет войной. Значит, готово.", "Мясо спросило, что с ним будет. Я не нашёл слов. Нашёл перец.", "Попробовал сам. Видел маму. Она просила добавки.", "Не еда, а биография."};
u8 cauldron(void) {
    u8 pot[3], n = 0, cur = 0, i, dr = 1; mus_play(MUS_CAMP);
    pic_show(SC_KITCHEN, PF_FIRE | PF_EMBER);
    if (!g.brews) { say(CH_ZHMYH, "Правило одно: в котёл идут трое. Двое — это закуска, четверо — это политика."); say(CH_ZHMYH, "Мешай что хочешь. Рота съест. Рота уже ела прошлый суп."); }
again:
    talk_hush(); cine_skip = 0; plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FLAT)); pal_panel[48 + 4] = 0x0CE;
    { static const u16 uni[14] = {0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0x028, 0x06C, 0x4AE}; copy_words(&pal_panel[32], uni, 14); }
    for (i = 0; i < 12; i++) { while (dma_room() < 144) { spr_begin(); idle_draw(); frame_end(); } dma_push(A16(ICONS + (u32)(IC_IN_EYE + i) * 288), (u16)(ic_tile(i) * 32), 144); } ptr_load(); n = 0; dr = 1;
    for (;;) {
        if (dr) { kit_draw(cur, pot, n); dr = 0; }
        spr_begin(); ptr_draw(); idle_draw(); frame_end();
        if (pad_down & K_LEFT) { cur = (u8)((cur + 11) % 12); dr = 1; sfx(SFX_CLICK); } if (pad_down & K_RIGHT) { cur = (u8)((cur + 1) % 12); dr = 1; sfx(SFX_CLICK); }
        { int go = (pad_down & (K_A | K_C | K_START)) != 0; if (ptr_move() || mouse_down) { if (cur_y >= 168 && cur_y < 200 && cur_x >= 16 && cur_x < 304) { u8 q = (u8)((cur_x - 16) / 24); if (q != cur) { cur = q; dr = 1; } if (mouse_down & MB_L) go = 1; } }
          if (go) { if (!ingr[cur]) sfx(SFX_DENY); else { pot[n++] = cur; ingr[cur]--; sfx(SFX_BUBBLE); dr = 1; } } }
        if ((pad_down & K_B) || (mouse_down & MB_R)) { sfx(SFX_BACK); if (!n) { pad_down = 0; mouse_down = 0; break; } ingr[pot[--n]]++; dr = 1; }
        pad_down = 0; mouse_down = 0;
        if (n == 3) {
            static char nm[48], ln[120]; char *d; s8 hp, dm, sp; s16 r; kit_draw(cur, pot, n); sfx(SFX_SLURP); { u16 t; for (t = 0; t < 70; t++) { if (!(t % 14)) sfx(SFX_BUBBLE); spr_begin(); pic_draw(); frame_end(); } }
            sort3(pot); r = calc(pot, &hp, &dm, &sp); g.dish[0] = (u8)(pot[0] + 1); g.dish[1] = pot[1]; g.dish[2] = pot[2]; if (g.brews < 255) g.brews++; dish_name(g.dish, nm); port_forget(); panel_pal_reset();
            d = fmt_s(ln, r >= 0 ? "«" : ""); if (r >= 0 && nm[slen(nm) - 1] == (char)0xBB) d = ln; d = fmt_s(d, nm); if (d != ln && r >= 0 && ln[0] == (char)0xAB) *d++ = (char)0xBB; d = fmt_s(d, ". ");
            if (r >= 0) { d = fmt_s(d, dishes[r].eff); fmt_s(d, "."); if (!(g.recipes & (1ul << r))) { g.recipes |= 1ul << r; sfx(SFX_LEVEL); say(CH_ZHMYH, "Стой. Вот это — рецепт! Записываю."); } }
            else { d = pct(d, "Жизнь ", hp); d = pct(d, "Урон ", dm); d = pct(d, "Скорость ", sp); if (!hp && !dm && !sp) fmt_s(d, "Вкуса нет. Пользы тоже."); }
            say(CH_ZHMYH, ln); say(CH_ZHMYH, r >= 0 ? "Подействует в следующем бою. Кастрюлю лизать по очереди." : zh[rnd_n(8)]); goto again;
        }
    }
    return 1;
}
