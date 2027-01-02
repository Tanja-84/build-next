/* kitchen.c — котёл Жмыха: двенадцать ингредиентов, двадцать рецептов, остальные триста сорок четыре — на свой страх и риск. */
#include "game.h"
#include "ui.h"
const char *const ingr_name[12] = {"глаз тролля", "волчий клык", "сгусток ихора", "гриб-хохотун", "перо грифона", "соль моря", "железная стружка", "слеза эльфа", "опарышево сало", "звёздная пыль", "кость бога", "бабушкино печенье"};
const char *const ingr_hint[12] = {"Смотрит. Даже варёный", "Для тех, кто кусается", "Божественно. Буквально", "Смешно до смерти. Иногда — без смеха", "Щекочет изнутри", "Без неё пресно даже в аду", "Много железа. Много пользы", "Собрана бережно. С дракой", "Всё скользкое когда-то было салом", "Со вкусом далёкого", "Навар на три тысячи лет", "С мелким шрифтом на обороте"};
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
    for (i = 0; i < 12; i++) { put_icon(i, (u16)(2 + i * 3), 20, ingr[i] ? 2 : 3); s[0] = (char)('0' + (ingr[i] > 9 ? 9 : ingr[i])); s[1] = 0; txt8n(VRAM_WINDOW, (u16)(2 + i * 3), 23, i == cur ? ">" : "", 3, 1); txt8n(VRAM_WINDOW, (u16)(3 + i * 3), 23, s, i == cur ? 3 : 0, 2); }
    { char t[64], *d = t; for (i = 0; i < np; i++) { if (i && pot[i] == pot[0]) { d = fmt_s(d, " — ДВАЖДЫ"); break; } if (i) d = fmt_s(d, " + "); d = fmt_s(d, ingr_caps[pot[i]]); } *d = 0; rail_top(0); rail_tag(0, 2, np > 2 ? "В ОГОНЬ!" : np ? t : "КОТЁЛ ЖМЫХА. ТРИ КУСКА — И В ОГОНЬ", np ? 0 : 3); }
    txt8n(VRAM_WINDOW, 2, 25, ingr[cur] ? ingr_caps[cur] : "ПУСТО", 3, 19); txt8n(VRAM_WINDOW, 2, 26, ingr[cur] ? ingr_hint[cur] : "", 0, 36);
    { char t[24]; u16 k; keyed(t, np ? "^B — ВЫНУТЬ" : "^B — УЙТИ", 18); k = slen(t); txt8n(VRAM_WINDOW, 21, 25, "", 0, (u16)(17 - k)); txt8n(VRAM_WINDOW, (u16)(38 - k), 25, t, 0, k); }      /* единственный экран без строки «Уйти» */
}
/* ---------- что творится в котле: куски летят дугой, варево булькает ---------- */
#define T_FLY 140                                             /* 9: кусок в полёте, в красках кухни */
#define T_BUB 149                                             /* 4: пузырь растёт и лопается */
#define POT_X 151
#define POT_Y 68                                              /* край котла: ниже него кусок уже внутри */
static const u16 uni[14] = {0x000, 0x002, 0x644, 0xA88, 0xCEE, 0x026, 0x24A, 0x6AE, 0x060, 0x4C6, 0x2CE, 0x028, 0x06C, 0x4AE};
static struct { s16 x, y; s8 vx, vy; u8 t; } bub[12]; static struct { s16 x; u16 pal; u8 on, back, t; } fly; static u8 boil; static u16 bub_at;
static void bub_new(s16 x, s16 y, s8 vx, s8 vy) { u16 i; for (i = 0; i < 12; i++) if (!bub[i].t) { bub[i].x = (s16)(x * 16); bub[i].y = (s16)(y * 16); bub[i].vx = vx; bub[i].vy = vy; bub[i].t = 1; return; } }
static void plop(void) { u16 i; fly.on = 0; if (fly.back) return; for (i = 0; i < 7; i++) bub_new((s16)(POT_X - 12 + rnd_n(20)), POT_Y - 8, (s8)(rnd_n(33) - 16), (s8)(-26 - rnd_n(26))); sfx(SFX_BUBBLE); boil = 40; }
static void fly_go(u8 i, u8 back) { if (fly.on) plop(); dma_push(A16(FLY_GFX + (u32)i * 288), T_FLY * 32, 144); fly.pal = ATTR(A16(FLY_LINE)[i], 0, T_FLY); fly.on = 1; fly.back = back; fly.t = 0; fly.x = (s16)(16 + i * 24); }
static void kit_idle(void) {
    u16 i;
    if (fly.on) { s16 t = (s16)(fly.back ? 32 - fly.t : fly.t), x = (s16)(fly.x + (s16)((s16)(POT_X - 12 - fly.x) * t >> 5)), y = (s16)(FIELD_H - 2 - ((s16)((FIELD_H - 68) * t) >> 5) - ((s16)(88 * t) * (s16)(32 - t) >> 8)), h = (s16)(t > 20 ? (POT_Y + 7 - y) >> 3 : 3); if (h > 3) h = 3;
        if (h > 0) for (i = 0; i < 3; i++) spr_put((s16)(x + i * 8), y, SPR_SIZE(1, h), (u16)(fly.pal + i * 3)); if (++fly.t > 32) plop(); }
    if (boil) boil--; if (!rnd_n(boil ? 3 : 14)) bub_new((s16)(108 + rnd_n(84)), (s16)(POT_Y - 9 + rnd_n(4)), 0, (s8)(-2 - rnd_n(4)));
    for (i = 0; i < 12; i++) if (bub[i].t) {
        u16 f; bub[i].t++; bub[i].x += bub[i].vx; bub[i].y += bub[i].vy; if (bub[i].vy < -9 || bub[i].vx) { bub[i].vy = (s8)(bub[i].vy + 2); f = 0; if (bub[i].vy > 0 && bub[i].y > (POT_Y - 4) * 16) { bub[i].t = 0; continue; } } else { f = bub[i].t >> 3; if (f > 3 || (f == 3 && bub[i].t > 29)) { bub[i].t = 0; continue; } }
        spr_put(bub[i].x >> 4, bub[i].y >> 4, SPR_SIZE(1, 1), (u16)(bub_at + f)); }
    pic_draw();
}
static void kit_load(void) {
    static const u8 body[4][8] = {{0, 0, 0, 0x18, 0x3C, 0x3C, 0x18, 0}, {0, 0x3C, 0x7E, 0x7E, 0x7E, 0x7E, 0x3C, 0}, {0x3C, 0x7E, 0xFF, 0xFF, 0xFF, 0xFF, 0x7E, 0x3C}, {0x42, 0x81, 0, 0, 0, 0, 0x81, 0x42}}, hi[4][8] = {{0, 0, 0, 0, 0x10, 0, 0, 0}, {0, 0, 0x30, 0x20, 0, 0, 0, 0}, {0, 0x30, 0x60, 0x40, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0}};
    u16 c = pic_near(4, 6, 1), w = 1, i, y, x, *b = dma_alloc(64), bd = 0; if (!b) return; for (i = 1; i < 16; i++) { u16 v = base_pal[(c & 48) + i], l = (u16)(((v >> 1) & 7) + ((v >> 5) & 7) * 2 + ((v >> 9) & 7)); if (l > bd) { bd = l; w = i; } }
    for (i = 0; i < 4; i++) for (y = 0; y < 8; y++) { u32 v = 0; for (x = 0; x < 8; x++) v = (v << 4) | (hi[i][y] & (0x80 >> x) ? w : body[i][y] & (0x80 >> x) ? (c & 15) : 0); b[i * 16 + y * 2] = (u16)(v >> 16); b[i * 16 + y * 2 + 1] = (u16)v; }
    dma_push(b, T_BUB * 32, 64); bub_at = ATTR(c >> 4, 0, T_BUB); memset(bub, 0, sizeof bub); fly.on = 0; boil = 0; idle_draw = kit_idle;
}
static const char *const zh[8] = {"Несъедобно. Съели.", "Три ложки — и ты уже скучаешь по дому. По чужому.", "Рецепт запишу. Чтобы больше никогда.", "Когда-то я сварил такое маршалу. Теперь маршал — я. Был. Неделю.", "Пахнет войной. Значит, готово.", "Мясо спросило, что с ним будет. Я не нашёл слов. Нашёл перец.", "Попробовал сам. Видел маму. Она просила добавки.", "Не еда, а биография."};
u8 cauldron(void) {
    u8 pot[3], n = 0, cur = 0, i, dr = 1; mus_play(MUS_CAMP);
    pic_show(SC_KITCHEN, PF_FIRE | PF_FLAME); kit_load();
    if (!g.brews) { say(CH_ZHMYH, "Правило одно: в котёл идут трое. Двое — это закуска, четверо — это политика."); say(CH_ZHMYH, "Мешай что хочешь. Рота съест. Рота уже ела прошлый суп."); }
again:
    talk_hush(); cine_skip = 0; rail_box(0); pal_panel[48 + 4] = 0x0CE;
    copy_words(&pal_panel[32], uni, 14);
    for (i = 0; i < 12; i++) { while (dma_room() < 144) { spr_begin(); idle_draw(); frame_end(); } dma_push(A16(ICONS + (u32)(IC_IN_EYE + i) * 288), (u16)(ic_tile(i) * 32), 144); } spr_begin(); idle_draw(); frame_end(); ptr_load(); n = 0; dr = 1; pad_down = 0; mouse_down = 0; pg_calm = HASTE;
    if (!ingr[cur]) { for (i = 0; i < 11 && !ingr[i]; i++) ; cur = i; }      /* рука ложится на то, что есть */
    for (;;) {
        if (dr) { kit_draw(cur, pot, n); dr = 0; }
        spr_begin(); ptr_draw(); idle_draw(); frame_end(); calm();
        if (pad_down & K_LEFT) { cur = (u8)((cur + 11) % 12); dr = 1; sfx(SFX_CLICK); } if (pad_down & K_RIGHT) { cur = (u8)((cur + 1) % 12); dr = 1; sfx(SFX_CLICK); }
        { int go = (pad_down & (K_A | K_C | K_START)) != 0; if (ptr_move() || mouse_down) { if (cur_y >= 160 && cur_y < 192 && cur_x >= 16 && cur_x < 304) { u8 q = (u8)((cur_x - 16) / 24); if (q != cur) { cur = q; dr = 1; } if (mouse_down & MB_L) go = 1; } }
          if (go) { if (!ingr[cur]) sfx(SFX_DENY); else { pot[n++] = cur; ingr[cur]--; sfx(SFX_PICK); fly_go(cur, 0); dr = 1; } } }
        if ((pad_down & K_B) || (mouse_down & MB_R)) { sfx(SFX_BACK); if (!n) { pad_down = 0; mouse_down = 0; idle_draw = pic_draw; break; } ingr[pot[--n]]++; fly_go(pot[n], 1); dr = 1; }
        pad_down = 0; mouse_down = 0;
        if (n == 3) {
            static char nm[48], ln[120]; char *d; s8 hp, dm, sp; s16 r; u16 t; kit_draw(cur, pot, n); while (fly.on) { spr_begin(); idle_draw(); frame_end(); } sfx(SFX_SLURP); for (t = 0; t < 84; t++) { if (!(t % 14)) sfx(SFX_BUBBLE); boil = 30; spr_begin(); idle_draw(); frame_end(); }
            sort3(pot); r = calc(pot, &hp, &dm, &sp); g.dish[0] = (u8)(pot[0] + 1); g.dish[1] = pot[1]; g.dish[2] = pot[2]; if (g.brews < 255) g.brews++; dish_name(g.dish, nm); port_forget(); panel_pal_reset();
            d = fmt_s(ln, r >= 0 ? "«" : ""); if (r >= 0 && nm[slen(nm) - 1] == (char)0xBB) d = ln; d = fmt_s(d, nm); if (d != ln && r >= 0 && ln[0] == (char)0xAB) *d++ = (char)0xBB; d = fmt_s(d, ". ");
            if (r >= 0) { d = fmt_s(d, dishes[r].eff); fmt_s(d, "."); if (!(g.recipes & (1ul << r))) { g.recipes |= 1ul << r; sfx(SFX_LEVEL); say(CH_ZHMYH, "Стой. Вот это — рецепт! Записываю."); } }
            else { d = pct(d, "Жизнь ", hp); d = pct(d, "Урон ", dm); d = pct(d, "Скорость ", sp); if (!hp && !dm && !sp) fmt_s(d, "Вкуса нет. Пользы тоже."); }
            say(CH_ZHMYH, ln); say(CH_ZHMYH, r >= 0 ? "Подействует в следующем бою. Кастрюлю лизать по очереди." : zh[rnd_n(8)]); goto again;
        }
    }
    return 1;
}
