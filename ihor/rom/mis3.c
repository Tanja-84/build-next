/* mis3.c — «Санкции», «Перевал», «Златоглав», «Лоренц», «Сердце» и список всего похода. */
#include "mission.h"
/* поставить непременно: если бойцов слишком много, уступит место зверь или прохожий */
static Unit *must(u8 type, u8 sd, u16 c) {
    Unit *u = unit_new(type, sd, c); u16 i; u8 k;
    for (k = 0; !u && k < 3; k++) { for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && !units[i].hero && !units[i].tag && units[i].side == (k == 0 ? SD_NEUT : k == 1 ? SD_WILD : SD_E1)) { unit_remove(&units[i]); break; } u = unit_new(type, sd, c); }
    return u;
}
static int has_hq(u8 sd) { return (side[sd].have & KB(BT_HQ)) != 0; }
static void hero_leave(u8 h) { Unit *u = hero_unit(h); if (u) { unit_remove(u); herob[h].unit = 0; } }
static void truce(u8 a, u8 b) { u16 i; side[a].foe &= (u8)~(1 << b); side[b].foe &= (u8)~(1 << a); for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && (units[i].side == a || units[i].side == b) && !(UTYPE(&units[i])->fl & UF_HARV)) { units[i].atgt = 0; order(&units[i], O_NONE, units[i].cell, 0); } }
static void enmity(u8 a, u8 b) { side[a].foe |= (u8)(1 << b); side[b].foe |= (u8)(1 << a); }

/* ================= 9. Санкции ================= */
void m9_brief(void) {
    pic_show(SC_OFFICE, 0); mus_play(MUS_BRIEF);
    say(CH_OFFICER, "Форма семь-бис. Ввоз хлеба запрещён. Ввоз гвоздей запрещён. Ввоз надежды — по пошлине."); say(V, "А вывоз?"); say(CH_OFFICER, "Вывоз свободный. Вывозить нечего.");
    say(O, "Жилы здесь сухие, капитан. Ни капли. Зато по большой дороге каждый час идут обозы с надписью «Помощь»."); say(Z, "И чем помогают?"); say(O, "По описи — одеяла."); say(V, "Тяжёлые одеяла. Колея по колено."); say(C, "Двадцать девять.");
    say(V, "Значит, так. Ихора нет — берём помощь. Пять обозов. Потом таможню.|И никаких грабежей: мы получатели."); 
}
static void m9_setup(void) {
    hero_at(HR_VELENA, M9_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M9_START + 4 + 2 * MW); hero_at(HR_SELIE, M9_START + 3 + 3 * MW); hero_at(HR_OZRIK, M9_START + 4 + 3 * MW); hero_at(HR_COUNT, M9_START + 5 + 2 * MW); hero_must = 1; base_put(SD_ME, M9_START, "HMBSTM", "IIIRRRMM");
    base_put(SD_E1, M9_HQ, "HBMTTSWMT", "IIIRRRMMH"); side[SD_E1].ichor = 800; ai_side(SD_E1, 260, 150, 4); put_wall(SD_E1, XYD(M9_HQ, -5, 6), XYD(M9_HQ, -2, 6)); put_wall(SD_E1, XYD(M9_HQ, 2, 6), XYD(M9_HQ, 6, 6)); squad(SD_E1, "RRI", XY(M9_R2), 40);
    put_b(BT_HOUSE, SD_NEUT, XYD(M9_INN, -1, -1)); put_b(BT_HUT, SD_NEUT, XYD(M9_INN, 2, 1)); { Unit *u = put(UG_N_PEASANT, SD_NEUT, XYD(M9_INN, 0, 2)); if (u) { u->tag = 70; u->order = O_HOLD; } } put_b(BT_GALLOWS, SD_NEUT, XYD(M9_R3, 2, -3)); put_b(BT_CARAVAN, SD_NEUT, XYD(M9_R2, 4, 2));
    herd(UG_N_SHEEP, XY(M9_SHEEP), 6); herd(UG_N_WOLF, XYD(M9_SHEEP, 3, 4), 4); herd(UG_N_CROW, XY(M9_R3), 4); herd(UG_N_BOAR, 20, 14, 3); item_put(CELL(16, 12), IT_FOOD, 6); item_put(CELL(56, 45), IT_FOOD, 5); item_put(CELL(33, 34), IT_HEAL, 0); item_put(CELL(9, 15), IT_ICHOR, 60); item_put(CELL(27, 45), IT_ICHOR, 40); item_put(M9_SHEEP - MW, IT_MEN, 3);
}
/* обозы: по бумагам — нейтральные; кто ближе, того и помощь */
static void m9_take(Unit *u) {
    static const char *const t[6] = {"ОДЕЯЛА 12-ГО КАЛИБРА", "САПОГИ. ВСЕ ЛЕВЫЕ", "СУХАРИ ЧУГУННЫЕ", "ПЕЧЕНЬЕ. СОРОК ЯЩИКОВ", "БРОШЮРЫ «КАК СДАТЬСЯ»", "ЕЩЁ ОДЕЯЛА"};
    u16 c = u->cell; u8 rich = u->tag == 61, k; unit_remove(u); fx_cell(UG_FX_DUST, c, 4); sfx(SFX_COIN); side[SD_ME].ichor += rich ? 1100 : 480; if (rich) { msg("ОБОЗ, КОТОРОГО НЕ БЫЛО"); return; }
    k = (u8)ms_var[1]++; msg(t[k < 5 ? k : 5]); if (k == 3 && ingr[11] < 9) ingr[11]++; goal_num(0, "Обозы", (u16)(ms_var[1] > 5 ? 5 : ms_var[1]), 5); if (ms_var[1] == 5) goal_done(0);
}
static void m9_tick(void) {
    u16 i; Unit *cart = NULL; if (b_frame & 15) return;
    for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (!ALIVE(u) || (u->tag != 60 && u->tag != 61)) continue;
        if (dist_cells(u->cell, M9_ROADW) <= 3) { unit_remove(u); side[SD_E1].ichor += 500; msg("ПОМОЩЬ ДОШЛА. НЕ ДО НАС"); continue; }
        if (u->order == O_NONE) order(u, O_MOVE, M9_ROADW, 0);
        if (mine_near(u->cell, 2) && !foes_near(u->cell, 4)) { m9_take(u); continue; } if (u->tag == 60) cart = u; }
    if (!(b_frame & 63)) for (i = 1; i <= unit_hi; i++) { Unit *u = &units[i]; if (ALIVE(u) && u->tag == 62 && !u->atgt) { if (cart) { if (dist_cells(u->cell, cart->cell) > 2) order(u, O_AMOVE, cart->cell, 0); } else u->tag = 90; } }
}
static void m9_carts(void) {
    static const char *const g_[8] = {"IIR", "IIRR", "IIRRM", "IIIRRM", "IIRRMM", "HIIRR", "HIIRRM", "HHIRRMM"};
    BEGIN(1)
    SLEEP(1500);
    for (;;) { { u8 k = (u8)(ms_var[2] < 7 ? ms_var[2] : 7), i; for (i = 0; i < (ms_var[2] > 3 ? 2 : 1); i++) { Unit *u = put(UG_EMP_HARV, SD_NEUT, XYD(M9_ROADE, -1 - i, 0)); if (u) { u->tag = 60; order(u, O_MOVE, M9_ROADW, 0); } } squad(SD_E1, g_[k], XYD(M9_ROADE, -2, 0), 62); } ms_var[2]++; msg_at("ОБОЗ НА ДОРОГЕ", M9_ROADE); sfx(SFX_ALARM); SLEEP(4300); if (!has_hq(SD_E1)) break; }
    END }
static void m9_main(void) {
    BEGIN(0)
    SLEEP(70); goal_num(0, "Обозы", 0, 5); goal_set(1, "Взять таможню"); say(O, "Обозы входят с востока и ползут на запад. Перебейте охрану и подойдите вплотную: возницы не против, им не доплачивают."); say(V, "Что дойдёт — достанется им. Что не дойдёт — нам. Вот и вся экономика.");
    WAIT(ms_var[1] >= 1); SLEEP(30); say(S, "Это правда одеяла?"); say(Z, "Одеяло двенадцатого калибра. С мушкой и прикладом."); say(V, "Хорошее одеяло. Греет сразу и навсегда.");
    WAIT(ms_var[1] >= 2); SLEEP(30); say(Z, "Сапоги! Триста пар! ...Триста штук. Все левые."); say(O, "А правые?"); say(V, "Правые — у тех, с кем мы воюем. Это называется баланс.");
    WAIT(ms_var[1] >= 4); SLEEP(30); say(S, "Тут печенье. И записка: «Кушайте, деточки. А.»"); say(V, "Не трогай."); say(S, "...Поздно. Оно очень вкусное. Мне теперь стыдно?"); say(Z, "Дай сюда. Для дела.");
    WAIT(ms_var[1] >= 5 && !has_hq(SD_E1)); goal_done(1); SLEEP(80); say(CH_OFFICER, "Вы не имеете права! У вас не заполнена форма семь!"); say(V, "Заполни."); say(CH_OFFICER, "...Цель визита?"); say(V, "Помощь."); victory();
    END
}
static void m9_inn(void) {
    BEGIN(2)
    WAIT(come(0, M9_INN, 4)); say(CH_PIRATE, "Тсс. Есть обоз, которого нет. Идёт южной дорогой. Там никто не смотрит, потому что сторожит мой зять.");
    { u8 a = ask(V, "Контрабандист улыбается всеми тремя зубами.", "Сколько? — Двести", "Зятя зовут Грыжа?", "Не интересно"); if (a == 0 && side[SD_ME].ichor >= 200) { side[SD_ME].ichor -= 200; ms_var[3] = 1; say(CH_PIRATE, "Приятно иметь дело с честным человеком. Я уже забыл, как это."); } else if (a == 1) { ms_var[3] = 2; say(CH_PIRATE, "...Откуда вы знаете Грыжу?"); say(V, "Он служил у меня. Недолго. Он и там всё время смотрел не туда."); } else say(CH_PIRATE, "Все так говорят. Потом возвращаются, а обоз уже ушёл."); }
    if (!ms_var[3]) { ptp->at = 0xFFFF; return; }
    { Unit *u = put(UG_EMP_HARV, SD_NEUT, XYD(M9_SE, -1, 0)); if (u) { u->tag = 61; order(u, O_MOVE, M9_ROADW, 0); } } msg_at("ТАЙНЫЙ ОБОЗ", M9_SE);
    SLEEP(600); if (ms_var[3] == 1 && !relic_give(RL_COIN)) bag_add(RL_COIN);
    if (ms_var[3] == 1) { msg("В СДАЧЕ НАШЁЛСЯ ГРОШ"); sfx(SFX_PICK); }
    END
}
static void m9_sheep(void) { BEGIN(3) WAIT(come(1, M9_SHEEP, 5));
    say(CH_PEASANT, "Капитан, запретили экспорт овец. А они не знают и экспортируются сами. Каждую ночь. По одной, через забор."); 
    say(Z, "Я пробовал их считать. Проснулся через сутки."); END }
static void m9_script(void) { m9_tick(); m9_main(); if (!b_result) m9_carts(); if (!b_result) m9_inn(); if (!b_result) m9_sheep(); if (!(b_frame & 127) && b_time > 5 && !side[SD_ME].nbld) defeat("Помощь не дошла."); }
const Battle b_m9 = {NULL, MAP_M9_W, MAP_M9_H, MAP_M9_B, MUS_CALM2, M9_START, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_NEUT), FC_NEUT, FC_DOGS, FC_EMP, K4 & ~(KB(BT_REF) | KR(R_HARV)), 1500, m9_setup, m9_script, "САНКЦИИ", NULL, MAP_M9};
void m9_after(void) {
    g.flags |= GF_LETTER; pic_show(SC_OFFICE, PF_FIRE); mus_play(MUS_LAMENT); say(S, "Капитан. В подвале ящики. На каждом: «Вскрыто. Проверено. Не доставлено». Там тысячи писем."); say(S, "Это — вам. Я не читала. Только имя на конверте."); say(V, "...Почерк.");
    say(NARR, "«Вель. Они показали мне её через стекло. Она рисовала собаку. Ржавую, с твоими бровями. Я открыл ворота. Я открыл бы любые.|Не прощай меня: так будет честнее. Но если дойдёшь — она до сих пор не любит, когда гасят свет»."); say(V, "Закройте дверь."); say(Z, "Двери нет. Мы её сожгли."); say(V, "Тогда отвернитесь.");
}

/* ================= 10. Перевал ================= */
void m10_brief(void) {
    pic_show(SC_PASS, PF_SNOW); mus_play(MUS_BRIEF); say(NARR, "Седьмой Позвонок. Две стены поперёк ущелья, третья — ветер. Империя держит перевал сорок лет и ни разу не проветривала."); say(C, "Четырнадцать."); say(V, "Нас слишком мало для двух стен."); say(NARR, "Полог шатра откидывают с двух сторон сразу. Неловкое молчание.");
    say(U, "Мне нужен Златоглав, капитан. Тебе — человек в нём. Нам по дороге."); say(CH_AELVIN, "Ей нужен трон. А нам нужно, чтобы внизу наконец стало тихо. Мы помним, как умирал бог. Мы подавали вино."); say(U, "Её лес растёт на наших костях."); say(CH_AELVIN, "Ваши кости растут в нашем лесу.");
    if (!ask(V, "Две протянутые руки. Кого ни возьми — вторая сожмётся в кулак.", "Урга. Она хотя бы торгуется", "Аэльвин. Она хотя бы помнит", NULL)) { g.flags |= GF_URGA; say(U, "Правильно. Дружба со мной дорого стоит. Дешевле только всё остальное."); say(CH_AELVIN, "Жаль. Вы напомнили мне одного бога. Он тоже выбирал поваров по запаху."); }
    else { g.flags &= (u16)~GF_URGA; say(CH_AELVIN, "Мудро. Мы переживём вас всех — и позаботимся, чтобы красиво."); say(U, "Запишу. Я всегда записываю."); say(S, "Матушка... вы вышли из леса?"); say(CH_AELVIN, "Ненадолго. Лет на сто."); }
}
static u16 m10_pal(void) { return F(GF_URGA) ? M10_ORC : M10_ELF; }
static u16 m10_foe(void) { return F(GF_URGA) ? M10_ELF : M10_ORC; }
static void m10_setup(void) {
    u8 fr = F(GF_URGA) ? FC_HORDE : FC_COURT, fo = F(GF_URGA) ? FC_COURT : FC_HORDE; side[SD_ALLY].fac = fr; side[SD_E2].fac = fo; team_colors(fr, FC_EMP);
    hero_at(HR_VELENA, M10_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M10_START + 4 + 2 * MW); hero_at(HR_SELIE, M10_START + 3 + 3 * MW); hero_at(HR_OZRIK, M10_START + 4 + 3 * MW); hero_at(HR_COUNT, M10_START + 5 + 2 * MW); if (F(GF_URGA)) { hero_min(HR_URGA, 7); hero_at(HR_URGA, M10_START + 5 + 3 * MW); } hero_must = 1; base_put(SD_ME, M10_START, "HRMBSM", "IIIRRRMM");
    base_put(SD_ALLY, m10_pal(), "HBMRT", "IIIRRM"); side[SD_ALLY].ichor = 700; ai_side(SD_ALLY, 330, 170, 5); ai_target(SD_ALLY, M10_G1 + MW); if (!F(GF_URGA)) { Unit *u = put(UG_H_AELVIN, SD_ALLY, XYD(m10_pal(), 2, 3)); if (u) { u->tag = 70; u->order = O_HOLD; } }
    base_put(SD_E2, m10_foe(), "HBMRTS", "IIIRRR"); side[SD_E2].ichor = 700; ai_side(SD_E2, 200, 140, 4); ai_target(SD_E2, M10_START + 2 * MW);
    base_put(SD_E1, M10_HQ, "HBMSTTWMTR", "IIIRRRMHH"); side[SD_E1].ichor = 1200; ai_side(SD_E1, 420, 170, 5); enmity(SD_E1, SD_E2);
    { u8 x; for (x = 0; x < 9; x++) { u16 a = CELL(24 + x, 43), b = CELL(24 + x, 25); if (m_pass[a] & PB_FOOT) {} else wall_put(SD_E1, a); if (m_pass[b] & PB_FOOT) {} else wall_put(SD_E1, b); } } put_b(BT_TOWER, SD_E1, 25, 39); put_b(BT_TOWER, SD_E1, 31, 39); put_b(BT_TOWER, SD_E1, 25, 21); put_b(BT_TOWER, SD_E1, 31, 21); squad(SD_E1, "RRRI", XYD(M10_G1, 0, -2), 40); squad(SD_E1, "RRRHSI", XYD(M10_G2, 0, -2), 41); squad(SD_E1, "IIRM", XY(M10_MID), 42);
    { Unit *u = put(UG_N_DRAGON, SD_NEUT, XY(M10_DRAG)); if (u) { u->tag = 50; u->order = O_HOLD; } } put_b(BT_OBELISK, SD_NEUT, XYD(M10_ICE, 1, -1)); item_put(M10_DRAG - 1, IT_ICHOR, 90); item_put(M10_DRAG + 1 - MW, IT_ICHOR, 90); item_put(M10_ICE + 2 * MW - 2, IT_FOOD, 9); item_put(CELL(45, 30), IT_HEAL, 0); item_put(CELL(13, 34), IT_FOOD, 4); item_put(CELL(18, 14), IT_FOOD, 0); herd(UG_N_BEAR, 14, 36, 2); herd(UG_N_WOLF, 42, 33, 4);
}
static void m10_main(void) {
    BEGIN(0)
    SLEEP(70); goal_set(0, "Прорвать первую"); goal_set(1, "Прорвать вторую"); goal_set(2, "Взять перевал"); goal_set(3, F(GF_URGA) ? "Унять эльфов" : "Унять орков"); if (F(GF_URGA)) { say(U, "Стены — это для тех, кто боится смотреть. Ломай осадными, капитан. Мои подержат фланг."); } else say(CH_AELVIN, "Стены... Мы помним, когда их построили. Во вторник.");
    WAIT(mine_near(M10_MID, 6)); goal_done(0); ai_target(SD_ALLY, M10_G2 + MW); if (tag_unit(70)) { tag_unit(70)->tag = 95; } SLEEP(40); say(O, "Капитан, взгляните на скалы. Они... правильные. Одинаковые. Через равные промежутки."); say(V, "Горы как горы."); say(O, "Семь одинаковых гор в ряд, капитан. У природы нет линейки."); 
    WAIT(mine_near(M10_G2 - 3 * MW, 6)); goal_done(1); ai_target(SD_ALLY, 0); 
    WAIT(!has_hq(SD_E1)); goal_done(2); SLEEP(70); say(CH_SOLDIER, "Перевал наш, капитан! Флаг ставить?"); say(V, "Ставь. И сними шапку: ветер."); say(CH_SOLDIER, "Это не ветер, капитан. Тут снизу дует. Тёплым."); victory();
    END
}
static void m10_dragon(void) {
    BEGIN(1)
    WAIT(tag_unit(50) && come(0, M10_DRAG, 4)); say(NARR, "Дракон лежит на горе золота и кашляет. Дым идёт колечками. Ему очень много лет, и последние двести — подряд."); say(O, "Последний. Ихор кончается — и драконы тоже.");
    { u8 a = ask(V, "Золотой глаз приоткрылся и ждёт.", "Накормить (400 ихора)", "Добить из жалости", "Не будить"); if (a == 0 && side[SD_ME].ichor >= 400) { side[SD_ME].ichor -= 400; say(Z, "Сорок порций, без соли. В его возрасте соль нельзя."); say(NARR, "Дракон ест. Потом смотрит на перевал. Потом на Жмыха. Встаёт — и гора золота осыпается, как песок."); { Unit *u = tag_unit(50); if (u) { unit_convert(u, SD_ALLY); u->tag = 51; u->hp = u->maxhp; order(u, O_AMOVE, F(GF_URGA) ? M10_G1 : M10_G1, 0); } } side[SD_ME].ichor += 500; sfx(SFX_COIN); msg("ДРАКОН СЫТ. ДРАКОН ЗА НАС"); ms_var[1] = 1; mus_play(MUS_BOSS); }
      else if (a == 1) { Unit *u = tag_unit(50); if (u) { unit_convert(u, SD_WILD); u->tag = 0; } say(V, "Прости, старик."); } else { say(V, "Пусть спит. Хоть кто-то."); ms_flag &= (u16)~1; ptp->at = 0; } }
    SLEEP(400); if (!b_result && !ms_var[1] && !count_type(SD_WILD, UG_N_DRAGON)) { side[SD_ME].ichor += 1200; ingr[0] = (u8)(ingr[0] < 8 ? ingr[0] + 2 : 9); }
    END
}
static void m10_fly(void) { if (ms_var[1] != 1 || (b_frame & 127)) return; { Unit *u = tag_unit(51); static const u16 to[4] = {M10_G1, M10_MID, M10_G2, M10_HQ}; if (u && !u->atgt && !u->target) { if (dist_cells(u->cell, to[ms_var[2] & 3]) < 4 && ms_var[2] < 3) ms_var[2]++; order(u, O_AMOVE, to[ms_var[2]], 0); } } }
static void m10_ice(void) { BEGIN(2) WAIT(come(1, M10_ICE, 5)); say(NARR, "Во льду — корабль. Похож на раковину. Внутри, рядами, спят Пришлые."); say(C, "Вторая лодка. Сто сорок четыре. Мы думали, они передумали лететь."); say(S, "Они живы?"); say(C, "Им снится, что долетели."); say(O, "Можно растопить. Я взял спички."); say(V, "Не надо. Пусть хоть кто-то долетел."); if (!relic_give(RL_CLOCK)) bag_add(RL_CLOCK); msg("ЧАСЫ СЧЕТОВОДА"); sfx(SFX_LEVEL); END }
static void m10_rival(void) { BEGIN(3) WAIT(b_time > 10 && !has_hq(SD_E2) && !side[SD_E2].nbld); goal_done(3); SLEEP(40); if (F(GF_URGA)) { say(CH_AELVIN, "Мы отступаем. Мы помним это место. Мы будем помнить его дольше, чем оно простоит."); } else say(U, "Хорошо дерёшься. Ухожу. Долг удвою: за моральный ущерб. Моральный — это когда больно, а продать нечего."); { u16 i, k = 2 << 8; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_E2) { units[i].tag = 99; order_slot(&units[i], O_MOVE, F(GF_URGA) ? CELL(53, 50) : CELL(3, 50), &k); } } SLEEP(900); { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_E2) unit_remove(&units[i]); } END }
static void m10_script(void) { m10_main(); if (!b_result) m10_dragon(); m10_fly(); if (!b_result) m10_ice(); if (!b_result) m10_rival(); if (!(b_frame & 127) && b_time > 5 && !side[SD_ME].nbld) defeat("Перевал неприступен."); }
const Battle b_m10 = {NULL, MAP_M10_W, MAP_M10_H, MAP_M10_B, MUS_WAR, M10_START, FACS(FC_DOGS, FC_EMP, FC_COURT, FC_NEUT, FC_HORDE), FC_HORDE, FC_DOGS, FC_EMP, K5, 1900, m10_setup, m10_script, "ПЕРЕВАЛ", NULL, MAP_M10};
void m10_after(void) { pic_show(SC_PASS, PF_SNOW); mus_play(MUS_LAMENT); say(S, "Отсюда видно весь Златоглав. Купола. Огни. Красиво. Похоже на..."); say(O, "Не говори."); say(S, "...на лицо."); say(V, "Это проспекты."); say(S, "Проспекты улыбаются?"); say(V, "Спите. Завтра рано вставать."); say(C, "Десять."); }

/* ================= 11. Златоглав ================= */
void m11_brief(void) {
    pic_show(SC_SIEGE, PF_FIRE | PF_EMBER | PF_FLAME); mus_play(MUS_BRIEF); say(NARR, "Златоглав. Сто тысяч жителей, восемь ворот, одна правда, и та в газете."); say(CH_AGATA, "Деточка, ну зачем же с пушками? Зашла бы по-человечески. Я пирог поставила."); say(V, "Где моя дочь?"); say(CH_AGATA, "Спит. Ей вредно волноваться.|Всем вредно, когда она волнуется."); say(V, "Я приду за ней."); say(CH_AGATA, "Приходи, милая. Только ноги вытри.");
    say(O, "Канал, три моста, стена, дворец. Гарнизон держит оба фланга. В юго-восточном квартале — типография «Вестника»."); say(V, "Типография — сила. Её или взять, или сжечь."); say(Z, "Восемь мисок накрыл. Как просили."); say(C, "Восемь — это не миски.");
}
static void m11_setup(void) {
    side[SD_ALLY].fac = F(GF_URGA) ? FC_HORDE : FC_COURT; team_colors(side[SD_ALLY].fac, FC_EMP); hero_at(HR_VELENA, M11_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M11_START + 4 + 2 * MW); hero_at(HR_SELIE, M11_START + 3 + 3 * MW); hero_at(HR_OZRIK, M11_START + 4 + 3 * MW); hero_at(HR_COUNT, M11_START + 5 + 2 * MW); if (F(GF_URGA)) hero_at(HR_URGA, M11_START + 5 + 3 * MW); hero_must = 1; base_put(SD_ME, M11_START, "HRMBSWMT", "IIIRRRMMH");
    base_put(SD_E1, M11_HQ, "HBMSWTTTMRA", "IIIRRRMMHHC"); side[SD_E1].ichor = 1600; ai_side(SD_E1, 300, 150, 6); { u8 x; for (x = 0; x < 12; x++) { u16 a = CELL(26 + x, 21); if (!(m_pass[a] & PB_FOOT)) wall_put(SD_E1, a); } } put_b(BT_TOWER, SD_E1, 28, 18); put_b(BT_TOWER, SD_E1, 35, 18); put_b(BT_CHURCH, SD_NEUT, XYD(M11_PAL, -1, -3)); put_b(BT_STATUE, SD_NEUT, XYD(M11_GATE, -3, 1)); put_b(BT_STATUE, SD_NEUT, XYD(M11_GATE, 3, 1));
    put_b(BT_TOWER, SD_E1, XYD(M11_W, 0, -1)); put_b(BT_BARR, SD_E1, XYD(M11_W, -4, -1)); squad(SD_E1, "IIRRM", XYD(M11_W, 0, 2), 41); put_b(BT_TOWER, SD_E1, XYD(M11_E, 0, -1)); put_b(BT_STAB, SD_E1, XYD(M11_E, 2, -1)); squad(SD_E1, "IIRRMM", XYD(M11_E, 0, 2), 42); squad(SD_E1, "IIRRH", XYD(M11_BR, 0, -3), 43); put_b(BT_TOWER, SD_E1, XYD(M11_BR, 3, -4)); squad(SD_E1, "IRR", 13, 37, 44); squad(SD_E1, "IRRI", 50, 38, 45);
    put_b(BT_HOUSE, SD_NEUT, XYD(M11_PRESS, 0, -1)); put_b(BT_CARAVAN, SD_NEUT, XYD(M11_PRESS, 3, 1)); squad(SD_E1, "IIRR", XYD(M11_PRESS, -1, 2), 46); puts_n(UG_N_WOMAN, SD_NEUT, 32, 48, 3); puts_n(UG_N_PEASANT, SD_NEUT, 24, 50, 2); herd(UG_N_CROW, 32, 32, 4); herd(UG_N_CHICKEN, 40, 50, 4);
    item_put(CELL(4, 46), IT_FOOD, 11); item_put(CELL(60, 55), IT_HEAL, 0); item_put(CELL(58, 18), IT_ICHOR, 80); item_put(CELL(5, 16), IT_ICHOR, 80); item_put(CELL(26, 36), IT_HEAL, 0); item_put(CELL(39, 33), IT_FOOD, 9); item_put(M11_PAL - 3 + MW, IT_RELIC, RL_CROWN);
}
static void m11_main(void) {
    BEGIN(0)
    SLEEP(70); goal_set(0, "Перейти канал"); goal_set(1, "Пробить стену"); goal_set(2, "Снести дворец"); goal_set(3, "Типография"); say(V, "Горожан не трогать. Они тут просто живут. Как и мы где-то жили.");
    WAIT(mine_near(M11_BR - 7 * MW, 6) || mine_near(CELL(12, 34), 5) || mine_near(CELL(50, 34), 5)); goal_done(0); 
    WAIT(mine_near(M11_HQ + 4 * MW, 4)); goal_done(1); SLEEP(30); say(CH_AGATA, "Уже в прихожей? Ноги, деточка. Я же просила.");
    WAIT(!has_hq(SD_E1)); goal_done(2); mus_play(MUS_BOSS); SLEEP(70); letterbox(1); cam_pan(M11_PAL + 2 * MW, 6); { Unit *u = must(UG_H_AGATA, SD_E1, M11_PAL + 2 * MW); if (u) { u->tag = 80; u->order = O_HOLD; u->hp = u->maxhp = (s16)(1500 + difficulty * 350); } } squad(SD_E1, "HHRR", XYD(M11_PAL, 0, 3), 81); truce(SD_ME, SD_E1); truce(SD_ALLY, SD_E1); run_frames(50);
    say(CH_AGATA, "Ох, лестница эта... Здравствуй, милая. Мы никого не завоёвываем. Мы наводим порядок. Хочешь печенья?"); say(V, "Где Мира?"); say(CH_AGATA, "Там, где она нужнее всего. Внизу.|Она ему поёт. Он от этого крепче спит."); say(V, "Кто — он?"); say(CH_AGATA, "Сорок лет я держу этот дом, деточка. Крыша течёт, стены ползут, внизу кто-то дышит. А вы всё — «свобода», «война»... Кто-то же должен был следить, чтобы не разбудили.");
    { u8 a = ask(V, "Корзинка пахнет корицей. На донышке — список. Длинный.", "Взять печенье", "Выбить корзинку", NULL); if (a == 0) { g.flags |= GF_COOKIE; if (ingr[11] < 9) ingr[11]++; say(V, "Вкусное."); say(CH_AGATA, "Все так говорят. Потом сердятся."); } else { say(CH_AGATA, "Ну вот. На пол. А кому-то убирать."); } }
    say(CH_AGATA, "Ну, что поделать. Мальчики, проводите гостью."); letterbox(0); enmity(SD_ME, SD_E1); enmity(SD_ALLY, SD_E1); if (tag_unit(80)) order(tag_unit(80), O_NONE, M11_PAL + 2 * MW, 0); squad_go(SD_E1, 81, O_AMOVE, XYD(M11_HQ, 0, 3), 0); goal_set(4, "Канцлер Агата");
    WAIT(!tag_unit(80)); goal_done(4); mus_fade(); SLEEP(100); { u16 i; truce(SD_ME, SD_E1); truce(SD_ALLY, SD_E1); for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_E1) order(&units[i], O_HOLD, units[i].cell, 0); } say(CH_SOLDIER, "Капитан, гарнизон сложил оружие. Спрашивают, кому теперь подчиняться."); say(V, "Никому."); say(CH_SOLDIER, "Они говорят, так не бывает."); say(V, "Пусть попробуют денёк."); victory();
    END
}
static void m11_press(void) {
    BEGIN(1)
    WAIT(!(b_frame & 15) && !foes_near(M11_PRESS, 6) && come(0, M11_PRESS, 5)); say(CH_NEWS, "Не стреляйте! Я редактор! Я сорок лет писал правду! ...Наоборот. Но грамотно!");
    { u8 a = ask(V, "Станки тёплые. Завтрашний номер уже набран: «ГРОШ РАЗБИТА».", "«Можно домой»", "«Враг во дворце!»", "Сжечь станки"); ms_var[1] = (s16)(a + 1);
      if (a == 0) { say(CH_NEWS, "Два слова? На первую полосу? Да у нас шрифта такого нет... честного."); { u16 i; u8 n = 0; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_E1 && units[i].type < UG_H_VELENA && (rnd_n(5) < 2)) { unit_convert(&units[i], SD_NEUT); units[i].tag = 0; n++; } } msg("ГАРНИЗОН УХОДИТ ДОМОЙ"); }
      else if (a == 1) { say(CH_NEWS, "Это же ложь! ...Прекрасная. Сейчас наберём."); squad_go(SD_E1, 41, O_MOVE, XY(M11_HQ), 0); squad_go(SD_E1, 42, O_MOVE, XY(M11_HQ), 0); squad_go(SD_E1, 44, O_MOVE, XY(M11_HQ), 0); squad_go(SD_E1, 45, O_MOVE, XY(M11_HQ), 0); msg("ФЛАНГИ БРОШЕНЫ"); }
      else { say(Z, "Жаль. На чём я теперь рыбу чистить буду?"); fx_cell(UG_FX_FIRE, M11_PRESS, 8); side[SD_ME].ichor += 500; msg("БУМАГА ГОРИТ ХОРОШО"); } } goal_done(3); sfx(SFX_STAMP);
    END
}
/* кого вы пощадили и с кем подружились — приходят сами */
static void m11_help(void) {
    BEGIN(2)
    SLEEP(2600); { u8 q = tale_of(TL_TRUCE), f = side[SD_ALLY].fac;             /* рота с перевала помнит ту ночь */
        if (q == 4) { side[SD_ALLY].fac = FC_EMP; mission_wave(SD_ALLY, "IIRRRRIH", 4, 48, XY(M11_BR)); side[SD_ALLY].fac = f; msg("РОТА С ПЕРЕВАЛА С НАМИ"); say(CH_OFFICER, "Капитан! Мы те, с перевала. Лейтенант Ян... просто Ян. Песню помните? Тогда мы с вами. Припев всё равно никто не знает."); }
        else if (q == 2) { side[SD_ALLY].fac = FC_EMP; mission_wave(SD_ALLY, "IRRI", 4, 48, XY(M11_BR)); side[SD_ALLY].fac = f; msg("РОТА С ПЕРЕВАЛА С НАМИ"); say(CH_SOLDIER, "Мы с перевала. Те, кто в небо. Остальные теперь стесняются. Лейтенанта нет, так что мы — за него."); }
        else if (q == 3) { mission_wave(SD_E1, "IIRRRH", 4, 48, XY(M11_START)); msg("РОТА С ПЕРЕВАЛА ПРОТИВ НАС"); say(CH_SOLDIER, "Капитан, с запада рота. Ведёт мальчишка, застёгнут на все пуговицы. Рука у него... в вашей рукавице."); say(V, "Знаю."); } }
    SLEEP(2800); mission_wave(SD_ALLY, F(GF_URGA) ? "IIIIRRMM" : "RRRRRIIC", 4, 47, XY(M11_W)); msg_at(F(GF_URGA) ? "ОРДА ПРИШЛА" : "ДВОР ПРИШЁЛ", CELL(4, 47)); if (F(GF_URGA)) say(U, "Мои у западных ворот. Говорят, город красивый. Я сказала — не облизывать."); else say(CH_AELVIN, "Мы пришли. Не благодарите. Мы запомним сами.");
    SLEEP(4200); if (F(GF_VILLAGE)) { mission_wave(SD_ALLY, "PPPPPPP", 4, 48, XY(M11_BR)); say(CH_OLDMAN, "Мы из Мизинца. Подумали: сидим, ждём, пока опять придут. А давайте сами придём. Вилы взяли. И корову."); { Unit *u = put(UG_N_COW, SD_ALLY, 4, 49); if (u) order(u, O_MOVE, M11_START + 5, 0); } }
    SLEEP(4200); if (F(GF_GROB)) { mission_wave(SD_ALLY, "FFF", 2, 42, XY(M11_E)); say(CH_GROB, "Дочка! Мы без моря, зато по воздуху! Мальчики в первый раз летят. Третьего тошнит, а нечем!"); }
    SLEEP(4200); if (!F(GF_LIBRARY)) { squad(SD_ME, "CCRR", 6, 52, 0); say(CH_MAGE, "Дядя архимаг! Мы выучили огонь! Сами! По памяти! ...Почти."); say(O, "Я вас просил выучить уроки, а не...|Ладно. Встаньте за мной. Дальше. Ещё дальше."); } else { side[SD_ME].up_atk++; say(O, "Я нашёл в книгах чертёж их стен. Автор просил никому не показывать. Триста лет просил."); msg("УРОН ПО СТЕНАМ ВЫРОС"); }
    for (;;) { SLEEP(8000); mission_wave(SD_ALLY, F(GF_URGA) ? "IIIRRMH" : "RRRRIIM", 4, 47, XY(M11_GATE)); }
    END
}
static void m11_script(void) { m11_main(); if (!b_result) m11_press(); if (!b_result) m11_help(); if (!(b_frame & 127) && b_time > 5 && !side[SD_ME].nbld) defeat("Порядок наведён."); }
const Battle b_m11 = {NULL, MAP_M11_W, MAP_M11_H, MAP_M11_B, MUS_WAR, M11_START, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_HORDE), FC_HORDE, FC_DOGS, FC_EMP, K5, 2600, m11_setup, m11_script, "ЗЛАТОГЛАВ", NULL, MAP_M11};
void m11_after(void) {
    pic_show(SC_CITY, 0); mus_play(MUS_LAMENT); say(NARR, "Когда оглянулись, на ступенях стояла пустая корзинка. Канцлера Агату больше никто не видел. Говорят, в одной деревне завелась новая бабушка. Очень порядочная."); say(Z, "Ваше величество? Мы тут... войну выиграли. ...Он не отвечает."); say(O, "И не дышит. Лет сорок."); say(S, "И никто не заметил?"); say(V, "Никто не спросил.");
    say(CH_SOLDIER, "Капитан! Вейль увёл девочку на рассвете. Вниз, под дворец. Там лестница. Там... тепло."); say(V, "Сколько ступеней?"); say(C, "Пять."); 
}

/* ================= 12. Лоренц ================= */
void m12_brief(void) { pic_show(SC_DUEL, PF_FIRE | PF_EMBER); mus_play(MUS_BRIEF); say(NARR, "Двести ступеней вниз. Потом ступени кончились, а низ — нет."); say(S, "Стены мокрые. И тёплые. И... ровно дышат."); say(O, "Это не порода. Капитан, я сорок лет вру, что разбираюсь в породах, но это — точно не порода."); say(V, "Потом, Озрик."); say(Z, "Капитан. Если там он — ты сама или помочь?"); say(V, "Сама."); }
static void m12_setup(void) {
    hero_min(HR_VELENA, 7); hero_at(HR_VELENA, M12_START); hero_at(HR_ZHMYH, M12_START + 1); hero_at(HR_SELIE, M12_START - 1); hero_at(HR_OZRIK, M12_START + MW); hero_at(HR_COUNT, M12_START + MW + 1); if (F(GF_URGA)) hero_at(HR_URGA, M12_START + MW - 1); hero_must = 1; side[SD_ME].cap = 40; squad(SD_ME, "IIRR", XYD(M12_START, 0, 2), 0);
    squad(SD_X, "DDD", 13, 52, 40); squad(SD_X, "DDDD", XY(M12_P1), 41); squad(SD_E1, "IIRRM", XY(M12_P2), 42); squad(SD_X, "DDDX", 39, 31, 43); squad(SD_E1, "IIIRRRH", XYD(M12_P3, 0, 1), 44); { u16 i; for (i = 0; i < 6; i++) { Unit *u = put(UG_N_ZOMBIE, SD_NEUT, (u16)(i & 1 ? 15 : 12), (u16)(15 + i)); if (u) { u->tag = 50; u->order = O_HOLD; } } }      /* стоят на коленях вдоль стен, посередине — дорога */ { Unit *u = put(UG_H_MUTE, SD_NEUT, 15, 14); if (u) { u->tag = 51; u->order = O_HOLD; } } side[SD_X].foe = 1 << SD_ME | 1 << SD_E1; side[SD_E1].foe = 1 << SD_ME | 1 << SD_X;
    { Unit *u = put(UG_H_LORENZ, SD_NEUT, XY(M12_TOP)); if (u) { u->tag = 80; u->order = O_HOLD; } } item_put(M12_P1 - MW, IT_HEAL, 0); item_put(M12_P2 + 2, IT_MEN, 3); item_put(M12_P3 - 2, IT_HEAL, 0); item_put(M12_SIDE, IT_RELIC, RL_HEART); item_put(M12_SIDE + 1, IT_FOOD, 10); item_put(CELL(38, 33), IT_FOOD, 2); item_put(CELL(14, 22), IT_HEAL, 0); item_put(CELL(23, 37), IT_MEN, 2);
}
static void m12_guard(const char *s) { mission_wave(SD_E1, s, XYD(M12_TOP, 0, 1), XY(M12_DUEL)); }
static void m12_main(void) {
    BEGIN(0)
    SLEEP(60); goal_set(0, "Вниз"); say(O, "Пауки. Белые. Бросаются только на нас. Капитан... по-моему, они нас лечат. То есть лечат — от нас.");
    WAIT(come(0, M12_P2, 5)); say(CH_SOLDIER, "Стойте, капитан! Приказ Вейля: не пускать. Он сказал — вы поймёте."); say(V, "Не понимаю."); say(CH_SOLDIER, "Он сказал — вы и это скажете."); squad_go(SD_E1, 42, O_AMOVE, XY(M12_P2), 0);
    WAIT(come(1, CELL(14, 18), 5)); say(S, "Молчуны. Стоят на коленях. Не нападают."); say(CH_MUTE, "(Он прикладывает ладонь к стене. Стена вздрагивает. Он улыбается глазами.)"); say(Z, "Идём тихо. Тут как в спальне у больного.");
    WAIT(hero_near(HR_VELENA, XY(M12_DUEL), 5)); mus_fade(); letterbox(1); { u8 h; for (h = 1; h < NHERO; h++) hero_leave(h); hero_alone = 1; } { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_ME && !units[i].hero) { unit_convert(&units[i], SD_NEUT); units[i].order = O_HOLD; } else if (ALIVE(&units[i]) && (units[i].side == SD_E1 || units[i].side == SD_X)) unit_remove(&units[i]); } { Unit *u = hero_unit(HR_VELENA); if (u) { u->hp = u->maxhp; u->load = 100; } } cam_pan(M12_DUEL, 5); run_frames(40);
    say(V, "Дальше я одна. Кто пойдёт следом — уволен."); say(L, "Ты пришла на восемь минут раньше, чем я рассчитал."); say(V, "Торопилась."); say(L, "Двенадцать лет придумывал, что скажу, если всё сломаю. Получилось «здравствуй»."); say(V, "Где она?"); say(L, "Внизу. Поёт. Она здорова, Вель. Она рисует собак."); say(V, "Рябой. Марта. Близнецы. Сорок человек, Лоренц."); say(L, "Сорок один. Я знаю всех. Каждую ночь, по списку.");
    say(V, "Отойди."); say(L, "Нет. Послушай. Я просчитал все варианты. В каждом, где ты спускаешься, — ты не возвращаешься."); say(V, "А где не спускаюсь?"); say(L, "Живёшь. Ненавидишь меня. Хороший вариант."); say(V, "Ты всегда паршиво играл в шахматы."); say(L, "Я поддавался."); say(V, "Я знаю.");
    { Unit *u = tag_unit(80); if (u) unit_remove(u); u = must(UG_H_LORENZ, SD_E1, M12_TOP + MW); if (u) { u->tag = 81; u->maxhp = u->hp = (s16)(520 + heroes[HR_VELENA].level * 45 + difficulty * 160); order(u, O_AMOVE, M12_DUEL, 0); } side[SD_E1].handicap = (u8)(3 + difficulty * 2); }   /* он бьёт вполсилы — и ни разу слева */ letterbox(0); mus_play(MUS_BOSS); goals_clear(); goal_set(0, "Лоренц");
    WAIT(!tag_unit(81) || tag_unit(81)->hp < tag_unit(81)->maxhp * 2l / 3); { Unit *u = tag_unit(81); if (u) { fx_cell(UG_FX_DUST, u->cell, 4); say(L, "Рокировка."); m12_guard(difficulty > 1 ? "HH" : difficulty ? "II" : "I"); item_put(M12_DUEL - 5 + 2 * MW, IT_HEAL, 0); sfx(SFX_ALARM); say(Z, "Капитан! Я не иду следом! Я просто котелок на ступеньке уронил. Аккуратно. Он полный!"); msg_at("КОТЕЛОК НА СТУПЕНЬКЕ", M12_DUEL - 5 + 2 * MW); } }
    WAIT(!tag_unit(81) || tag_unit(81)->hp < tag_unit(81)->maxhp / 3); if (tag_unit(81)) { say(L, "Гардэ, Вель. Это значит — береги себя."); m12_guard(difficulty > 1 ? "MM" : difficulty ? "MR" : "R"); item_put(M12_DUEL + 5 + 2 * MW, IT_HEAL, 0); sfx(SFX_ALARM); say(Z, "Ой. И второй уронил. Вот ведь руки-крюки!"); msg_at("ЕЩЁ КОТЕЛОК", M12_DUEL + 5 + 2 * MW); }
    WAIT(!tag_unit(81) || tag_unit(81)->hp < 130); mus_play(MUS_LAMENT); letterbox(1); tag_rm(91); tag_rm(90); { Unit *u = tag_unit(81); u16 c = u ? u->cell : M12_TOP; if (u) unit_remove(u); u = must(UG_H_LORENZ, SD_NEUT, c); if (u) { u->tag = 82; u->order = O_HOLD; } cam_pan(c, 5); } run_frames(40);
    say(L, "Мат. Нет, погоди. Дай посмотреть на доску.|...Красиво."); say(V, "Ты ни разу не ударил слева. У меня там плечо не поднимается."); say(L, "Я помню.");
    if (ask(V, "Сабля у его горла. Рука не дрожит. Жаль.", "Убить", "Не прощать. Но не убить", NULL)) { g.flags |= GF_LORENZ; say(V, "Вставай."); say(L, "Я не прошу прощения."); say(V, "А я и не прощаю. Я тебя нанимаю. На кухню."); say(Z, "Картошку чистить умеешь?"); say(L, "...Научусь."); }
    else { g.flags &= (u16)~GF_LORENZ; say(L, "Спасибо."); say(V, "За что?"); say(L, "Так честнее."); sfx(SFX_SWORD); { Unit *u = tag_unit(82); if (u) unit_kill(u, 0); } run_frames(110); say(S, "Он упал лицом к спуску. Наверное, случайно."); say(V, "Он ничего не делал случайно. Идём."); }
    if (!relic_give(RL_RING)) bag_add(RL_RING); victory();
    END
}
static void m12_script(void) { m12_main(); }
const Battle b_m12 = {NULL, MAP_M12_W, MAP_M12_H, MAP_M12_B, MUS_ALIEN, M12_START, FACS(FC_DOGS, FC_DOGS, FC_NEUT, FC_NEUT, FC_NEUT), FC_NEUT, FC_DOGS, FC_EMP, 0, 0, m12_setup, m12_script, "ЛОРЕНЦ", NULL, MAP_M12};
void m12_after(void) { pic_show(SC_DUEL, PF_EMBER); mus_play(MUS_LAMENT); if (F(GF_LORENZ)) { say(L, "Она поёт ту песню. Твою. Про корову."); say(V, "Я пела её один раз."); say(L, "Ей хватило."); } else { say(NARR, "В кармане у него нашли двенадцать писем. Все начинались одинаково: «Вель, ты будешь смеяться...»"); say(V, "Не буду."); } }

/* ================= 13. Сердце ================= */
static void beat(u16 n) { sfx(SFX_BEAT); pic_frames(n); }
void m13_brief(void) {
    pic_show(camp_pic(), camp_fx()); mus_fade(); say(O, "Капитан. Я сложил карты. Картографа из Устья, имперскую, эльфийскую... Не надо было складывать."); say(Z, "Пять мысов."); say(S, "Пятипалье. Мизинец. Безымянный."); say(Z, "Локоть. Плечо."); say(O, "Рёбра. Хребет. Седьмой Позвонок. Топи Чрева. Устье с белыми скалами, ровными, как..."); say(S, "...как зубы."); say(V, "И Чернокудрье растёт в одну сторону. От головы."); say(NARR, "Никто не говорит этого слова. Оно само садится к костру и греет руки.");
    talk_hush(); cine_close(); full_show(SC_BODY, PF_BEAT, 700); cine_skip = 0; pic_show(SC_HEART, PF_BEAT | PF_FIRE); beat(50);
    say(C, "Сто двенадцать. Сорок. Тридцать один. Девять.|Я считал удары."); beat(50); say(V, "Он жив."); say(C, "Он спит. Когда кровь кончается, бог просыпается от жажды. Наш — проснулся. Он встал, и нас не стало."); say(O, "Значит, каждая вышка, каждый кубок, каждый дирижабль..."); say(Z, "Я этим людей кормил."); beat(40);
    say(V, "Сколько осталось?"); say(C, "Три удара. Он бьётся редко. От страха — чаще."); say(V, "А потом?"); say(C, "Откроет глаза. И захочет пить."); say(S, "А кто поёт?"); say(NARR, "Все замолкают. Снизу, из-под земли, из-под сердца, — тонкий голос. Песенка про корову."); say(V, "...|Собирайте всех. Там сейчас будут все.");
}
static u8 m13_n2(void) { return F(GF_URGA) ? FC_COURT : FC_HORDE; }
static void m13_setup(void) {
    side[SD_E2].fac = m13_n2(); side[SD_ALLY].fac = F(GF_URGA) ? FC_HORDE : FC_COURT; team_colors(side[SD_ALLY].fac, FC_EMP); hero_at(HR_VELENA, M13_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M13_START + 4 + 2 * MW); hero_at(HR_SELIE, M13_START + 3 + 3 * MW); hero_at(HR_OZRIK, M13_START + 4 + 3 * MW); hero_at(HR_COUNT, M13_START + 5 + 2 * MW); if (F(GF_URGA)) hero_at(HR_URGA, M13_START + 5 + 3 * MW); hero_must = 1; base_put(SD_ME, M13_START, "HRMBSWMT", "IIIRRRMMHC");
    base_put(SD_E1, M13_N1, "HBMSTTR", "IIIRRRMH"); side[SD_E1].ichor = 900; ai_side(SD_E1, 190, 130, 5); base_put(SD_E2, M13_N2, "HBMSTTR", "IIIRRRM"); side[SD_E2].ichor = 900; ai_side(SD_E2, 230, 140, 5); base_put(SD_ALLY, M13_CELL, "HBMT", "IIRRM"); side[SD_ALLY].ichor = 700; ai_side(SD_ALLY, 260, 170, 5);
    put_b(BT_CRYPT, SD_E3, XY(M13_N3)); put_b(BT_CRYPT, SD_E3, XYD(M13_N3, 3, 2)); squad(SD_E3, "ZZZZXX", XYD(M13_N3, -1, 3), 40); enmity(SD_E1, SD_E2); enmity(SD_E1, SD_E3); enmity(SD_E2, SD_E3); enmity(SD_E3, SD_ALLY);
    { u16 i; put_b(BT_HEART, SD_NEUT, XY(M13_HEART)); for (i = 1; i <= bld_hi; i++) if (blds[i].type == BT_HEART) { blds[i].maxhp = blds[i].hp = 30000; } } { Unit *u = put(UG_H_MIRA, SD_NEUT, XYD(M13_HEART, 2, 4)); if (u) { u->tag = 80; u->order = O_HOLD; u->maxhp = u->hp = 30000; } } squad(SD_X, "DDD", XY(M13_P1), 41); squad(SD_X, "DDD", XY(M13_P2), 42); squad(SD_X, "DDX", XY(M13_P3), 43);
    item_put(CELL(32, 44), IT_HEAL, 0); item_put(CELL(18, 32), IT_FOOD, 10); item_put(CELL(46, 30), IT_FOOD, 10); item_put(CELL(32, 18), IT_ICHOR, 100); item_put(CELL(25, 46), IT_MEN, 3); item_put(CELL(41, 48), IT_MEN, 3); ms_var[0] = 3; ms_var[1] = 240;
}
static void m13_beat(void) { /* удар сердца: земля вздрагивает, жилы наливаются, у всех на миг темнеет в глазах */
    u16 i; shake = 40; sfx(SFX_BEAT); sfx(SFX_BIGBOOM); for (i = 0; i < MCELLS; i++) if (m_pass[i] & PB_ICHOR) if (!(rnd() & 3)) { u16 k = (u16)(i + 1); if (k < MCELLS && (m_pass[k] & PB_SOFT) && !(m_pass[k] & (PB_ICHOR | PB_BLD))) { } }
    for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].tag != 80 && !units[i].hero) { units[i].buff |= BF_STUN; units[i].buft = 40; } fog_reveal(M13_HEART + 2 * MW, 9);
}
static void m13_main(void) {
    BEGIN(0)
    SLEEP(60); goal_num(0, "Ударов", 3, 3); goal_set(1, "Дойти до Сердца"); say(CH_SOLDIER, "Капитан, тут все! Империя, " "молчуны... и каждый с ведром!"); say(V, "Последняя жила на свете. Конечно, они тут.|К Сердцу. Пока считают — мы живы.");
    for (;;) { SLEEP(60); if (ms_var[3]) break; if (hero_near(HR_VELENA, XYD(M13_HEART, 2, 3), 8)) { ms_var[3] = 1; break; } if (!(ms_var[1] % 20) && mine_near(M13_HEART + 2 + 3 * MW, 8)) msg("ПУСТЬ ПОДОЙДЁТ ВЕЛЕНА"); if (--ms_var[1] <= 0) { ms_var[1] = 240; ms_var[0]--; m13_beat(); goal_num(0, "Ударов", (u16)ms_var[0], 3); if (ms_var[0] <= 0) { defeat("Он открыл глаза."); return; } if (ms_var[0] == 2) say(C, "Два."); else say(C, "Один.|Капитан. Я больше не хочу считать."); } else if (ms_var[1] == 60) msg("СЕРДЦЕ ЗАМИРАЕТ"); }
    goal_done(1); mus_fade(); letterbox(1); truce(SD_ME, SD_X); cam_pan(M13_HEART + 2 + 4 * MW, 6); run_frames(40);
    say(CH_MIRA, "Мама?|...Ты постарела."); say(V, "Немного."); say(CH_MIRA, "Не подходи близко. Я пою. Когда я замолкаю, он ворочается."); say(V, "Сколько ты уже поёшь?"); say(CH_MIRA, "Всё время. Ему страшно, мам. Он думает, что его никто не любит, а только пьют."); say(V, "..."); say(CH_MIRA, "Осталось допеть. Там ещё три куплета. Но все так шумят..."); say(V, "Пой, милая. Мы сделаем тихо.");
    letterbox(0); enmity(SD_ME, SD_X); mus_play(MUS_END); ms_var[2] = 210; goals_clear(); goal_time(0, "Допеть", 210); goal_set(1, "Беречь Миру"); ai_target(SD_E1, M13_HEART + 5 * MW); ai_target(SD_E2, M13_HEART + 5 * MW); ai_target(SD_ALLY, M13_HEART + 5 * MW); { Unit *u = tag_unit(80); if (u) { u16 c = u->cell; unit_remove(u); u = must(UG_H_MIRA, SD_ALLY, c); if (u) { u->tag = 81; u->order = O_HOLD; u->maxhp = u->hp = 700; } } }
    for (ms_var[4] = 0; ms_var[4] < 7; ms_var[4]++) { { static const char *const w[7] = {"IIRR", "IIRRM", "IIIRRM", "MMMRR", "HIIRRR", "HHRRMM", "HHIIRRMM"}; u8 k = (u8)ms_var[4]; mission_wave(SD_E1, w[k], XY(M13_P1), XYD(M13_HEART, 2, 5)); mission_wave(SD_E2, w[k > 0 ? k - 1 : 0], XY(M13_P2), XYD(M13_HEART, 2, 5)); squad(SD_E3, k > 3 ? "ZZZZXX" : "ZZZX", XY(M13_P3), 91); squad_go(SD_E3, 91, O_AMOVE, XYD(M13_HEART, 2, 5), 0); } SLEEP(1700); if (ms_var[2] <= 0) break; }
    WAIT(ms_var[2] <= 0); goal_done(0); { u16 i; truce(SD_ME, SD_E1); truce(SD_ME, SD_E2); truce(SD_ME, SD_E3); for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i])) { units[i].atgt = 0; units[i].buff |= BF_STUN; units[i].buft = 250; order(&units[i], O_HOLD, units[i].cell, 0); } } mus_fade(); m13_beat(); letterbox(1); cam_pan(M13_HEART + 2 + 4 * MW, 5); run_frames(60);
    say(NARR, "Стало тихо. Солдаты шести армий стоят с вёдрами и не помнят зачем."); say(CH_MIRA, "Я допела. Теперь он слушает. Он спрашивает — что дальше?"); say(C, "Один удар. Он ваш, капитан."); if (F(GF_LORENZ)) { say(L, "Вот поэтому я и просил тебя не спускаться. ...Возьмите моё. Сердце."); say(V, "Твоё считает. Ему нужно такое, которое не считает."); }
    { u8 a = ask(V, "Сердце размером с храм ждёт. Ему, кажется, очень страшно.", "Пусть уснёт. Навсегда", "Отдать ему своё", "Поделить, что осталось"); g.end = (u8)(a + 1);
      if (a == 0) { say(V, "Спи. Никто больше не придёт с ведром.|Я прослежу."); } else if (a == 1) { say(CH_MIRA, "Мам?"); say(V, "Когда темно — положи ладонь на землю. Я отвечу."); say(V, "Жизнь — грош. Моя — два.|Сдачи не надо."); } else { say(V, "Хватит на сорок лет. Если по норме. Если в очередь. Если порядок."); say(Z, "Капитан... ты сейчас её голосом сказала."); say(V, "Работаем."); } } run_frames(30); victory();
    END
}
static void m13_mira(void) { if (ms_var[2] > 0) { if (!(b_frame % 60)) { ms_var[2]--; goal_time(0, "Допеть", (u16)ms_var[2]); if (!(ms_var[2] % 20)) { sfx(SFX_BEAT); shake = 8; } } if (!tag_unit(81)) defeat("Песня оборвалась."); } }
static void m13_script(void) { m13_main(); if (!b_result) m13_mira(); if (!(b_frame & 127) && b_time > 5 && !side[SD_ME].nbld && !ms_var[3]) defeat("Некому слушать."); }
const Battle b_m13 = {NULL, MAP_M13_W, MAP_M13_H, MAP_M13_B, MUS_WAR, M13_START, FACS(FC_DOGS, FC_EMP, FC_HORDE, FC_NEUT, FC_COURT), FC_COURT, FC_DOGS, FC_EMP, K5, 2800, m13_setup, m13_script, "СЕРДЦЕ", NULL, MAP_M13};
void m13_after(void) { }

/* ================= весь поход ================= */
#define MIS(n, p, t, l) {p, t, l, MPT_M##n, &b_m##n, m##n##_brief, m##n##_after}
const Mission missions[NMIS] = {
    MIS(1, "ПЯТИПАЛЬЕ, ДЕРЕВНЯ МИЗИНЕЦ", "МИРОТВОРЦЫ", "Контракт: очистить деревню от бандитов. Оплата вперёд. Это должно было насторожить."),
    MIS(2, "УРОЧИЩЕ ЛОКОТЬ", "КРОВЬ И ОПАРЫШИ", "Новая жила, новые вышки. Местные против. Те, что под землёй, — особенно."),
    MIS(3, "ЧЕРНОКУДРЬЕ", "ЛЕС, КОТОРЫЙ ПОМНИТ", "Провести обоз сквозь лес, который не любит, когда его пилят."),
    MIS(4, "ФОРТ ПЛЕЧО", "ГОДОВЩИНА", "Двенадцать лет вместе. Торт, танцы, все свои. Война может подождать одну ночь."),
    MIS(5, "РУДНИКИ РЁБЕР", "ТРИЖДЫ ПРОДАННАЯ", "У Велены Грош отняли всё. Теперь ей нечего терять — и это ошибка отнимавших."),
    MIS(6, "УСТЬЕ", "МОРЕ НЕ СПРАШИВАЕТ", "Девять мужей, один змей и вся имперская эскадра. Кто-то здесь лишний."),
    MIS(7, "КОЛЛЕГИУМ", "НЕЙТРАЛИТЕТ", "Маги никого не поддерживают. Поэтому бомбят их первыми."),
    MIS(8, "ТОПИ ЧРЕВА", "СЧЁТ НЕ СОШЁЛСЯ", "Мёртвые вежливо идут сквозь деревню. Деревня вежливо просит помощи."),
    MIS(9, "ТАМОЖНЯ «БЕДРО»", "САНКЦИИ", "Хлеб под запретом, гвозди под запретом. Разрешена помощь. Она стреляет."),
    MIS(10, "СЕДЬМОЙ ПОЗВОНОК", "ПЕРЕВАЛ", "Две протянутые руки и две стены. Одну руку придётся не пожать."),
    MIS(11, "ЗЛАТОГЛАВ", "ЗЛАТОГЛАВ", "Столица мира. Бабушка поставила чайник и ждёт гостей."),
    MIS(12, "ЯМА ПОД РЁБРАМИ", "ЛОРЕНЦ", "Ступени кончились. Дальше — только он."),
    MIS(13, "СЕРДЦЕВИНА", "СЕРДЦЕ", "Последняя капля на свете. За ней пришли все.")};
