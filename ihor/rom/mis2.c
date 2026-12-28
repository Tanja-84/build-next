/* mis2.c — «Трижды проданная», «Море не спрашивает», «Нейтралитет», «Счёт не сошёлся». */
#include "mission.h"
static void cage_out(u16 c) { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].type == BT_CAGE && dist_cells(CELL(blds[i].x, blds[i].y), c) < 5) bld_destroy((u8)i); fog_reveal(c, 3); }
static void dock_put(u8 sd, u16 c) { u16 q; for (q = 0; q < ring_cnt[10]; q++) { u16 p = (u16)(c + ((const s16 *)A16(RING_OFF))[q]), m; if (p >= MCELLS) continue; if (sd == SD_ME) for (m = 0; m < 9; m++) m_fog[(p + m % 3 + m / 3 * MW) & 4095] |= FOG_SEEN; if (bld_can(sd, BT_DOCK, CX(p), CY(p))) { put_b(BT_DOCK, sd, XY(p)); return; } } }

/* ================= 5. Трижды проданная ================= */
void m5_brief(void) {
    pic_show(SC_PIT, PF_FIRE); mus_play(MUS_LAMENT); say(NARR, "Рудники Рёбер. Цепь, кирка, вода по вторникам."); say(CH_ORC, "Имя?"); say(V, "Грош."); say(CH_ORC, "Цена?"); say(V, "Это имя."); say(CH_ORC, "А, шутница. Шутники у нас идут по две за одного.|Умеешь что?"); say(V, "Считать.|Вас тут девятеро. Нас — триста."); say(CH_ORC, "И что?"); say(V, "Ничего. Считаю.");
}
static void m5_setup(void) {
    Unit *u; hero_at(HR_VELENA, M5_START); hero_must = 1; u = hero_unit(0); if (u) u->hp = (s16)(u->maxhp >> 1); side[SD_ME].cap = 40; put(UG_HORDE_INF, SD_E1, XYD(M5_START, 4, -1));
    put_b(BT_CAGE, SD_NEUT, XY(M5_PIT1)); put_b(BT_CAGE, SD_NEUT, XYD(M5_PIT1, 2, 0)); squad(SD_E1, "II", XYD(M5_PIT1, 0, 2), 41); put_b(BT_CAGE, SD_NEUT, XY(M5_PIT2)); squad(SD_E1, "IIR", XYD(M5_PIT2, 2, 2), 42); put_b(BT_CAGE, SD_NEUT, XY(M5_PIT3)); put_b(BT_CAGE, SD_NEUT, XYD(M5_PIT3, -2, 1)); squad(SD_E1, "IIRR", XYD(M5_PIT3, 1, -2), 43); put_b(BT_CAGE, SD_NEUT, XY(M5_PIT4)); squad(SD_E1, "IRRM", XYD(M5_PIT4, 3, 1), 44);
    base_put(SD_E1, M5_HQ, "HBMRT", "IIRR"); side[SD_E1].ichor = 300; put(UG_HORDE_HVY, SD_E1, XYD(M5_HQ, 0, 4)); put(UG_HORDE_HVY, SD_E1, XYD(M5_HQ, -3, 3)); put_wall(SD_NEUT, XYD(M5_GATE, -3, 0), XYD(M5_GATE, 3, 0)); put_b(BT_GALLOWS, SD_NEUT, XYD(M5_MID, 3, -2)); put_b(BT_TOTEM, SD_NEUT, XYD(M5_MID, -3, 1)); squad(SD_E1, "RI", XYD(M5_MID, 2, 1), 45);
    item_put(M5_SPOON, IT_RELIC, RL_SPOON); herd(UG_N_SPIDER, XYD(M5_SPOON, 1, 0), 2); item_put(M5_PIT1 - 2, IT_HEAL, 0); item_put(M5_PIT3 + 2, IT_FOOD, 6); item_put(M5_PIT4 - 2, IT_HEAL, 0); item_put(M5_PIT2 - 2, IT_FOOD, 3); item_put(M5_MID - 3 * MW, IT_ICHOR, 50); herd(UG_N_CROW, XY(M5_MID), 2);
}
static u8 m5_cage(u8 bit, u16 c) { if ((ms_flag >> bit) & 1) return 0; if (mine_near(c, 4) && !foes_near(c, 5)) { ms_flag |= (u16)(1 << bit); cage_out(c); ms_var[1]++; goal_num(0, "Клетки", (u16)ms_var[1], 4); if (ms_var[1] == 4) goal_done(0); return 1; } return 0; }
static void m5_main(void) {
    BEGIN(0)
    letterbox(1); SLEEP(50); talk_more(); say(CH_ORC, "Подъём, мясо! Норма — три телеги. Вода — по вторникам."); talk_more(); say(V, "А сегодня какой день?"); talk_more(); say(CH_ORC, "Сегодня — норма."); talk_more(); say(V, "Цепь вы мне дали длинную."); talk_more(); say(CH_ORC, "И что?"); say(V, "Спасибо."); letterbox(0); goal_num(0, "Клетки", 0, 4); goal_set(1, "Взять контору");
    WAIT(count_near(SD_E1, XYD(M5_HQ, 0, 1), 11) == 0 && mine_near(M5_HQ, 9)); goal_done(1); SLEEP(30); convert_all(SD_E1, SD_ME); tech_mask = K2; side[SD_ME].ichor += 1100; side[SD_ME].cap = 34; gate_open(M5_GATE - 3, 7, 1); panel_refresh(); mus_fade();
    talk_more(); say(Z, "Контора наша. Котёл — на месте, котёл хороший. Только в нём варили сапоги."); talk_more(); say(S, "На холме всадники. Много. И кто-то на троне. Трон несут."); say(Z, "Это Урга. Каган. Прячьте всё, что можно продать. Прячьтесь."); letterbox(1); cam_pan(M5_GATE, 6);
    { Unit *u = put(UG_H_URGA, SD_E2, XYD(M5_GATE, 0, 4)); if (u) u->tag = 60; } squad(SD_E2, "MMII", XYD(M5_GATE, 0, 5), 61); side[SD_E2].foe = 0; side[SD_ME].foe &= (u8)~(1 << SD_E2); tag_go(60, O_MOVE, M5_GATE + MW); run_frames(130);
    talk_more(); say(U, "Кто тут торгуется?"); talk_more(); say(V, "Я."); talk_more(); say(U, "Чем?"); talk_more(); say(V, "Кулаком."); talk_more(); say(U, "Меня продавали трижды. Потом я купила продавцов. Вон они, у трона, на цепи. Левый — мой отец."); talk_more(); say(V, "Меня — один раз. Мне хватило.");
    talk_more(); say(U, "Докажи, что ты не товар. Продержись, пока песок не вытечет. Выстоишь — уйдёшь на моих лошадях. Нет — останешься. На видном месте."); say(V, "Жмых. Сколько у нас времени?"); 
    tag_rm(60); tag_rm(61); side[SD_E2].foe = 1 << SD_ME; side[SD_ME].foe |= 1 << SD_E2; cam_pan(M5_HQ, 8); letterbox(0); mus_play(MUS_WAR); goals_clear(); ms_var[2] = 240; goal_time(0, "Песок", 240); feast(M5_HQ); SLEEP(480);
    for (ms_var[3] = 0; ms_var[3] < 9; ms_var[3]++) { { static const char *const w[9] = {"III", "IIRR", "MM", "IIIRR", "IIRRC", "MMM", "HIIRR", "MMRRI", "HHIIRC"}; mission_wave(SD_E2, w[ms_var[3]], XYD((ms_var[3] & 1) ? M5_PIT4 : M5_GATE, 0, (ms_var[3] & 1) ? 0 : 3), XY(M5_HQ)); } SLEEP(1500 - 0); if (ms_var[2] <= 0) break; }
    WAIT(ms_var[2] <= 0); goal_done(0); { u16 i; for (i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && units[i].side == SD_E2) order(&units[i], O_HOLD, units[i].cell, 0); } side[SD_E2].foe = 0; side[SD_ME].foe &= (u8)~(1 << SD_E2); mus_fade(); letterbox(1);
    talk_more(); say(U, "Хватит! Песок кончился. А они — нет."); talk_more(); say(U, "Кто тебя продал?"); talk_more(); say(V, "Муж."); talk_more(); say(U, "За что?"); talk_more(); say(V, "Не знаю."); say(U, "Узнай. Я своего спросила. Он сказал — за мир. Я ему этот мир потом показала. Весь. С самого высокого места."); victory();
    END
}
static void m5_pits(void) {
    BEGIN(1)
    WAIT(m5_cage(1, M5_PIT1)); hero_min(HR_ZHMYH, 4); hero_at(HR_ZHMYH, M5_PIT1); puts_n(UG_N_PEASANT, SD_ME, XYD(M5_PIT1, 0, 1), 4); talk_more(); say(Z, "Тебя тоже за суп?"); talk_more(); say(V, "За доверие."); say(Z, "А, это дольше.|Ребята, капитан пришла! Кто может — встать. Кто не может — лежать в сторону врага.");
    WAIT(ms_var[1] >= 2); if (!b_result) { squad(SD_E1, "II", XYD(M5_HQ, 0, 4), 90); say(CH_ORC, "Бунт! Мясо разговаривает! Поднимай сторожей!"); squad_go(SD_E1, 90, O_AMOVE, XY(M5_PIT1), 0); }
    END
}
static void m5_pit2(void) { BEGIN(2) WAIT(m5_cage(2, M5_PIT2)); hero_min(HR_SELIE, 4); hero_at(HR_SELIE, M5_PIT2); puts_n(UG_DOGS_RNG, SD_ME, XYD(M5_PIT2, 1, 1), 2);
    say(S, "Нас тут кормили камнями. Я думала, это местная кухня, и вежливо хвалила."); END }
static void m5_pit3(void) { BEGIN(3) WAIT(m5_cage(3, M5_PIT3)); puts_n(UG_N_PEASANT, SD_ME, XYD(M5_PIT3, -1, 2), 3); puts_n(UG_DOGS_HVY, SD_ME, XYD(M5_PIT3, 1, 2), 2);
    say(CH_SOLDIER, "Капитан? Нас из форта привезли. Мы тогда глаза не опустили. Нам за это надбавку дали. Цепью."); END }
static void m5_pit4(void) { BEGIN(4) WAIT(m5_cage(4, M5_PIT4)); puts_n(UG_HORDE_INF, SD_ME, XYD(M5_PIT4, 0, 2), 3); puts_n(UG_HORDE_RNG, SD_ME, XYD(M5_PIT4, 1, 2), 2);
    say(CH_ORC, "Мы своих тоже продаём. Мы не расисты.|Дай топор. Покажу, где контора."); END }
static void m5_spoon(void) { BEGIN(5) WAIT(hero_near(HR_ZHMYH, XY(M5_SPOON), 5));
    say(Z, "Ложка! Моя ложка! Ею убили троих и накормили тысячу. Счёт пока в пользу супа."); END }
static void m5_clock(void) { if (ms_var[2] > 0 && !(b_frame % 60)) { ms_var[2]--; goal_time(0, "Песок", (u16)ms_var[2]); } }
static void m5_script(void) { m5_main(); m5_pits(); m5_pit2(); m5_pit3(); m5_pit4(); if (!b_result) m5_spoon(); m5_clock(); if (ms_var[2] > 0 && !side[SD_ME].nbld) defeat("ТОВАР ВЕРНУЛИ НА ПОЛКУ"); }
const Battle b_m5 = {NULL, MAP_M5_W, MAP_M5_H, MAP_M5_B, MUS_TRIBAL, M5_START, FACS(FC_DOGS, FC_HORDE, FC_HORDE, FC_NEUT, FC_NEUT), FC_NEUT, FC_DOGS, FC_HORDE, 0, 0, m5_setup, m5_script, "ТРИЖДЫ ПРОДАННАЯ", NULL, MAP_M5};
void m5_after(void) { pic_show(SC_CAMP, PF_FIRE | PF_EMBER); mus_play(MUS_CAMP); say(U, "Лошади твои. Долг запишу. Я всегда записываю."); say(V, "Чем отдавать?"); say(U, "Когда встретишь того, кто всех продаёт, — оставь мне кусок."); say(Z, "Как подавать?"); say(U, "...Кто этот орк? Он мне нравится. Сколько стоит?"); say(V, "Не продаётся."); say(U, "Вот. Теперь ты начинаешь понимать."); }

/* ================= 6. Море не спрашивает ================= */
void m6_brief(void) {
    pic_show(SC_SEA, PF_SWAY); mus_play(MUS_BRIEF); say(NARR, "Устье. Скалы здесь белые и ровные, как зубы. Моряки не любят это сравнение и сплёвывают трижды."); say(CH_GROB, "У меня три беды, капитан: змей в проливе, Империя на рейде и вдовство. Вдовство меня устраивает."); say(V, "Мне нужны корабли."); say(CH_GROB, "А мне — мёртвый змей и тихое море. Мои мальчики за. Да, мальчики?"); say(NARR, "Девять голов в девяти банках кивают. Одна — против. Ей доливают рассола.");
    if (ask(V, "Мамаша Гроб протягивает руку. На руке девять колец.", "Пожать руку", "Забрать корабли силой", NULL)) { g.flags &= (u16)~GF_GROB; say(V, "Мне некогда дружить."); say(CH_GROB, "Жаль. У меня как раз пустая банка."); } else { g.flags |= GF_GROB; say(CH_GROB, "Крепкая рука. Мой пятый так жал. Недолго."); }
}
static u16 m6_isle(void) { return M6_GROB + 4 * MW; }
static void m6_setup(void) {
    dock_put(SD_ME, M6_DOCK); hero_at(HR_VELENA, M6_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M6_START + 4 + 2 * MW); hero_at(HR_SELIE, M6_START + 2 + 3 * MW); hero_must = 1; base_put(SD_ME, M6_START, "HRMBT", "IIRR"); squad(SD_ME, "BB", XYD(M6_DOCK, 5, 1), 0);
    dock_put(SD_E1, M6_PORT); base_put(SD_E1, M6_PORT + 6 + 2 * MW, "HTTBMR", "IIRRR"); side[SD_E1].ichor = 900; ai_side(SD_E1, 9999, 9999, 0); squad(SD_E1, "BB", XYD(M6_PORT, -6, -2), 30); squad(SD_E1, "B", 34, 45, 31); tag_go(30, O_PATROL, CELL(30, 40)); tag_go(31, O_PATROL, CELL(52, 34));
    { Unit *u = put(UG_N_SERPENT, SD_WILD, XY(M6_SNAKE)); if (u) { u->tag = 50; order(u, O_PATROL, CELL(25, 24), 0); } }
    { u8 sd = F(GF_GROB) ? SD_ALLY : SD_E2; Unit *u; dock_put(sd, m6_isle() + 3 * MW - 6); base_put(sd, m6_isle(), "HTBMT", "IIRR"); u = put(UG_H_GROB, sd, XYD(m6_isle(), 1, 3)); if (u) { u->tag = 51; u->order = O_HOLD; } squad(sd, "BB", XYD(m6_isle(), 0, 9), 52); }
    if (F(GF_GROB)) side[SD_ALLY].foe = 1 << SD_E1 | 1 << SD_WILD; else side[SD_E2].foe = 1 << SD_ME; side[SD_E1].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_WILD].foe |= 1 << SD_E1;
    put_b(BT_HUT, SD_NEUT, XY(M6_LONE)); puts_n(UG_N_PEASANT, SD_NEUT, XYD(M6_LONE, -1, 2), 1); item_put(CELL(6, 48), IT_FOOD, 5); item_put(CELL(5, 20), IT_FOOD, 4); item_put(CELL(12, 24), IT_ICHOR, 40); herd(UG_N_CROW, 14, 40, 4); herd(UG_N_SHEEP, 6, 27, 3);
}
static void m6_main(void) {
    BEGIN(0)
    SLEEP(80); goal_set(0, "Убить змея"); goal_set(1, "Сжечь порт врага"); if (!F(GF_GROB)) goal_set(2, "Взять остров Гроб");
    talk_more(); say(V, "Верфь стоит, шлюпы на воде. По морю ходят только корабли. По морю ходят только осторожные."); say(Z, "Меня тошнит. Это не страх. Страх у меня в желудке не помещается.");
    WAIT(!tag_unit(50)); goal_done(0); ingr[8] = (u8)(ingr[8] < 8 ? ingr[8] + 2 : 9); SLEEP(50); if (F(GF_GROB)) say(CH_GROB, "Плывёт кверху брюхом! Двенадцать лет он ел моих должников. Теперь придётся прощать долги. ...Нет, не придётся."); else say(Z, "Филе. Тонны филе. Капитан, это самый счастливый день в моей жизни.");
    WAIT(!side[SD_E1].nbld && (F(GF_GROB) || !side[SD_E2].nbld)); goal_done(1); SLEEP(80);
    if (F(GF_GROB)) { talk_more(); say(CH_GROB, "Горит адмиралтейство! Мальчики, смотрите! Поверните третьего, ему не видно!"); say(V, "Корабли мои?"); say(CH_GROB, "Наши, дочка. Слово вдовы — кремень."); } else { talk_more(); say(CH_GROB, "Утопила. Молодая, злая, красивая... Как я себя узнаю."); say(V, "Я не вы."); say(CH_GROB, "Все так говорят. На первом муже."); } victory();
    END
}
static void m6_fleet(void) { BEGIN(1) SLEEP(5400);
    for (;;) { mission_wave(SD_E1, ms_var[2] < 2 ? "B" : "BB", XYD(M6_PORT, -5, -2), XYD(M6_DOCK, 5, 0)); ms_var[2]++; SLEEP(4200); if (!side[SD_E1].nbld) break; if (ms_var[2] == 2) { mission_wave(SD_E1, "FF", 62, 40, XY(M6_START)); msg("ГРИФОНЫ!"); } if (F(GF_GROB) && side[SD_ALLY].nbld) { squad(SD_ALLY, "B", XYD(m6_isle(), 0, 9), 53); squad_go(SD_ALLY, 53, O_AMOVE, XYD(M6_PORT, -4, 0), 0); msg("ПИРАТЫ ВЫШЛИ В МОРЕ"); } SLEEP(3000); }
    END }
static void m6_side(void) {
    BEGIN(2)
    WAIT(mine_near(M6_LONE, 9)); talk_more(); say(CH_OLDMAN, "Стойте! Не стреляйте! Я картограф. Последний, который вернулся."); talk_more(); say(V, "Откуда?"); talk_more(); say(CH_OLDMAN, "Я обошёл Твердь кругом. Дважды. Она... лежит."); talk_more(); say(V, "Кто лежит?"); talk_more(); say(CH_OLDMAN, "Земля. На боку. Рисую берег — а рука не поднимается. То есть поднимается. В том и дело, что рука."); say(V, "Старик на солнце перегрелся."); g.codex[0] |= 1; g.gold += 60; msg("+60 ГРОШЕЙ ЗА КАРТУ");
    END
}
static void m6_bottle(void) { BEGIN(3) WAIT(mine_near(M6_BOTTLE, 7));
    say(NARR, "Бутылка с запиской: «Если вы это читаете, я ошибся берегом. Сокровище под камнем. Камень большой. Извините»."); side[SD_ME].ichor += 600; sfx(SFX_COIN); msg("КЛАД: 600 ИХОРА"); END }
static void m6_script(void) { m6_main(); if (!b_result) m6_fleet(); if (!b_result) m6_side(); if (!b_result) m6_bottle(); if (!(b_frame & 127) && b_time > 10 && !side[SD_ME].nbld) defeat("БЕРЕГ ОПУСТЕЛ"); }
const Battle b_m6 = {NULL, MAP_M6_W, MAP_M6_H, MAP_M6_B, MUS_CALM, M6_START, FACS(FC_DOGS, FC_EMP, FC_DOGS, FC_NEUT, FC_DOGS), FC_NEUT, FC_DOGS, FC_EMP, K3 | KSEA, 2200, m6_setup, m6_script, "МОРЕ НЕ СПРАШИВАЕТ", NULL, MAP_M6};
void m6_after(void) { pic_show(SC_SEA, PF_SWAY); mus_play(MUS_CAMP); say(S, "Я первый раз вижу столько воды, которая никуда не торопится."); say(V, "Она торопится. Просто не к нам."); say(S, "А что там, за морем?"); say(V, "Никто не возвращался."); say(S, "Может, там хорошо?"); }

/* ================= 7. Нейтралитет ================= */
void m7_brief(void) {
    pic_show(SC_COUNCIL, PF_FIRE); mus_play(MUS_BRIEF); say(CH_MAGE, "Коллегиум хранит строгий нейтралитет. Мы никого не поддерживаем и никого не осуждаем."); sfx(SFX_BIGBOOM); say(NARR, "Скалу встряхивает. С потолка падает люстра и два тома морали."); say(CH_MAGE, "...Коллегиум хранит нейтралитет частично."); say(O, "Капитан Грош? Озрик Нуль. Архимаг. Не подходите близко: магия... непредсказуема."); say(V, "Почему Империя бомбит вас?"); say(O, "Мы сосчитали, на сколько хватит ихора. Они просили округлить."); say(V, "А вы?"); say(O, "Округлили. В меньшую сторону.");
}
static void m7_setup(void) {
    hero_at(HR_VELENA, M7_START); hero_min(HR_OZRIK, 5); hero_at(HR_OZRIK, M7_START + 1); hero_at(HR_ZHMYH, M7_START - 1); hero_at(HR_SELIE, M7_START - 2); hero_must = 1 | 1 << HR_OZRIK;
    put_b(BT_ALTAR, SD_ALLY, XY(M7_LIB)); put_b(BT_ALTAR, SD_ALLY, XY(M7_SCH)); put_b(BT_OBELISK, SD_NEUT, XY(M7_TOP)); put_b(BT_STATUE, SD_NEUT, XYD(M7_TOP, -3, 1)); put_b(BT_STATUE, SD_NEUT, XYD(M7_TOP, 3, 1)); put_b(BT_TOWER, SD_ALLY, XYD(M7_LIB, -3, 2)); put_b(BT_TOWER, SD_ALLY, XYD(M7_SCH, 4, 2)); { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].type == BT_ALTAR) { blds[i].tag = blds[i].x < 28 ? 1 : 2; blds[i].maxhp = blds[i].hp = 1400; } } squad(SD_ALLY, "RRC", XYD(M7_TOP, 0, 3), 30); side[SD_ALLY].foe = 1 << SD_E1; side[SD_E1].foe = 1 << SD_ME | 1 << SD_ALLY;
    base_put(SD_ME, M7_BASE + MW, "HRMBSTT", "IIRRRM"); item_put(CELL(12, 24), IT_FOOD, 2); item_put(CELL(44, 30), IT_FOOD, 9); item_put(CELL(20, 10), IT_ICHOR, 50); item_put(CELL(33, 9), IT_HEAL, 0); herd(UG_N_SHEEP, 24, 36, 3);
}
static Bld *m7_house(u8 t) { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].tag == t && blds[i].type == BT_ALTAR) return &blds[i]; return NULL; }
static void m7_main(void) {
    BEGIN(0)
    SLEEP(70); ms_var[2] = 600; goal_time(0, "Выстоять", 600); goal_set(1, "Библиотека"); goal_set(2, "Школа"); talk_more(); say(O, "Лестниц три: юг, запад и восток. Лестницы — единственное, что мы строили без магии. И единственное, что ни разу не падало."); say(V, "Башни к лестницам. Стрелков к башням. Архимага — подальше от огня."); 
    WAIT(ms_var[2] <= 330); mus_play(MUS_BOSS); { Bld *a = m7_house(1), *b = m7_house(2); u8 k; for (k = 0; k < 5; k++) { if (a) fx_cell(UG_FX_FIRE, CELL(a->x + (k & 1), a->y + (k >> 1)), 9); if (b) fx_cell(UG_FX_FIRE, CELL(b->x + (k & 1), b->y + (k >> 1)), 9); } } shake = 40; sfx(SFX_BIGBOOM); SLEEP(40); sfx(SFX_BIGBOOM); shake = 40; SLEEP(40);
    if (m7_house(1) && m7_house(2)) {
        talk_more(); say(CH_MAGE, "Горят библиотека и школа! В школе сорок два ученика! В библиотеке — три тысячи лет!"); talk_more(); say(O, "Людей хватит на одно.");
        if (ask(V, "Воды — на одно здание. Времени — на полвздоха.", "Спасать учеников", "Спасать книги", NULL)) { g.flags |= GF_LIBRARY; { Bld *b = m7_house(2); if (b) bld_destroy((u8)(b - blds)); } goal_fail(2); side[SD_ME].up_atk++; side[SD_ME].up_arm++; talk_more(); say(O, "...Я помню их всех по фамилиям."); say(CH_MAGE, "Книги целы. В них написано, как жить с этим. Глава двенадцатая. Она пустая."); msg("УСИЛЕНИЕ: УРОН И БРОНЯ"); }
        else { g.flags &= (u16)~GF_LIBRARY; { Bld *b = m7_house(1); u16 c = CELL(M7_SCH & 63, (M7_SCH >> 6) + 3); if (b) bld_destroy((u8)(b - blds)); puts_n(UG_COLL_RNG, SD_ME, XY(c), 4); puts_n(UG_COLL_CAST, SD_ME, XY(c), 1); } goal_fail(1); talk_more(); say(O, "Три тысячи лет наблюдений.|Ничего. Начнём сначала. Первое наблюдение: дети целы."); say(CH_MAGE, "Старшие просятся в строй. Я сказал им про нейтралитет. Они сказали мне такое, чего мы не преподаём."); }
    }
    WAIT(ms_var[2] <= 120); { Unit *u; u = put(UG_COLL_FLY, SD_E1, 28, 1); if (u) { u->tag = 70; u->rank = 3; unit_stats(u); u->hp = u->maxhp = 620; order(u, O_AMOVE, M7_BASE, 0); } u = put(UG_COLL_FLY, SD_E1, 34, 1); if (u) { u->tag = 70; u->rank = 2; unit_stats(u); u->hp = u->maxhp = 480; order(u, O_AMOVE, M7_TOP, 0); } } mission_wave(SD_E1, "FFF", 30, 1, XY(M7_BASE)); talk_more(); say(CH_OFFICER, "Говорит флагман «Гуманизм»! Сдавайтесь, пока мы вас не спасли!"); say(S, "Их можно сбить стрелой. Они большие и очень горды собой."); goal_set(3, "Сбить «Гуманизм»");
    WAIT(ms_var[2] <= 0 && !tag_unit(70)); goal_done(0); goal_done(3); SLEEP(60); talk_more(); say(O, "Они уходят. Мы победили?"); talk_more(); say(V, "Мы остались."); say(O, "Это считается?"); victory();
    END
}
static void m7_waves(void) {
    static const char *const w[14] = {"III", "IIRR", "MM", "IIIRR", "FF", "IIRRM", "SIIR", "MMM", "FFF", "HIIRR", "SRRII", "HMMR", "IIIRRRC", "HHIIS"}; static const u8 from[14] = {0, 1, 2, 0, 3, 2, 0, 1, 3, 0, 2, 1, 0, 2};
    BEGIN(1)
    SLEEP(1500);
    for (ms_var[3] = 0; ms_var[3] < 28; ms_var[3]++) { { u8 k = (u8)(ms_var[3] % 14), f = from[k]; u16 c = f == 0 ? M7_S : f == 1 ? M7_W : f == 2 ? M7_E : CELL(28, 1); mission_wave(SD_E1, w[k], XY(c), XY(M7_BASE)); if (f != 3) msg_at("ВРАГ НА ЛЕСТНИЦЕ", c); else msg("ВОЗДУХ!"); } SLEEP(2300); if (ms_var[2] <= 0) break; }
    END }
static void m7_script(void) { m7_main(); if (!b_result) m7_waves(); if (ms_var[2] > 0 && !(b_frame % 60)) { ms_var[2]--; goal_time(0, "Выстоять", (u16)ms_var[2]); } if (!(b_frame & 63) && b_time > 5) { if (!side[SD_ME].nbld) defeat("НЕЙТРАЛИТЕТ СОБЛЮДЁН"); else if (ms_var[2] > 330 && !m7_house(1) && !m7_house(2)) defeat("СПАСАТЬ УЖЕ НЕЧЕГО"); } }
const Battle b_m7 = {NULL, MAP_M7_W, MAP_M7_H, MAP_M7_B, MUS_WAR, M7_START, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_COLL), FC_COLL, FC_DOGS, FC_EMP, K4, 1500, m7_setup, m7_script, "НЕЙТРАЛИТЕТ", NULL, MAP_M7};
void m7_after(void) { heroes[HR_OZRIK].on = 1; pic_show(SC_EXAM, PF_FIRE); mus_play(MUS_LAMENT); if (F(GF_LIBRARY)) { say(O, "Сорок две фамилии. Я прочёл их вслух в пустом зале. Книги слушали очень внимательно."); say(V, "Я решила. Не вы."); say(O, "Нет, капитан. Решила война. Мы только подписали."); } else { say(O, "Знаете, что сказал мне Тимофей, первый курс? «Дядя архимаг, я всё помню. Я вам расскажу»."); say(V, "И что он помнит?"); say(O, "Что земля круглая. Что дважды два — четыре. И что я в прошлый вторник подарил ему спички.|Начнём с этого."); } say(O, "Я еду с вами. Надо кое-что проверить. В топях, говорят, ихор возвращается. Ихор не должен возвращаться."); }

/* ================= 8. Счёт не сошёлся ================= */
void m8_brief(void) {
    pic_show(SC_SWAMP, PF_DRIFT); mus_play(MUS_ALIEN); say(CH_ALIEN, "Простите за беспокойство. Нас едят."); say(V, "Кто?"); say(CH_ALIEN, "Ваши. Бывшие. Они очень тихие. Мы сперва решили, что это воспитание."); say(O, "Безмолвные. Те, кто пил ихор и не остановился. Они не болеют, не стареют, не говорят."); say(Z, "Идеальные гости."); say(O, "И все идут в одну сторону. Стоят. Слушают. Потом идут дальше."); say(CH_ALIEN, "У нас есть один... Он считает. Он просил передать вам число.|«Сорок»."); say(V, "Чего — сорок?"); say(CH_ALIEN, "Мы не спрашиваем. На нашей родине тоже был такой. Он досчитал.");
}
static const u16 m8_c[3] = {M8_C1, M8_C2, M8_C3};
static void m8_setup(void) {
    hero_at(HR_VELENA, M8_START + 3 + 2 * MW); hero_at(HR_ZHMYH, M8_START + 4 + 2 * MW); hero_at(HR_SELIE, M8_START + 3 + 3 * MW); hero_at(HR_OZRIK, M8_START + 4 + 3 * MW); hero_must = 1; base_put(SD_ME, M8_START, "HRMBST", "IIRRRM");
    base_put(SD_ALLY, M8_VIL, "MBTTM", "IIRR"); put_b(BT_WELL, SD_NEUT, XYD(M8_VIL, 0, 0)); side[SD_ALLY].foe = 1 << SD_E1 | 1 << SD_WILD; side[SD_E1].foe = 1 << SD_ME | 1 << SD_ALLY;
    { u8 i; for (i = 0; i < 3; i++) { put_b(BT_CRYPT, SD_E1, XY(m8_c[i])); squad(SD_E1, "ZZZX", XYD(m8_c[i], 0, 3), 40); put_b(BT_OBELISK, SD_NEUT, XYD(m8_c[i], 3, 0)); } } { Unit *u = put(UG_H_MUTE, SD_NEUT, XY(M8_MUTE)); if (u) { u->tag = 60; u->order = O_HOLD; } } { Unit *u = put(UG_H_COUNT, SD_ALLY, XYD(M8_VIL, 0, 2)); if (u) { u->tag = 61; u->order = O_HOLD; } }
    herd(UG_N_SPIDER, 22, 22, 3); herd(UG_N_SPIDER, 44, 40, 3); herd(UG_N_CROW, 30, 14, 4); item_put(CELL(32, 48), IT_FOOD, 9); item_put(CELL(9, 28), IT_FOOD, 0); item_put(CELL(47, 24), IT_ICHOR, 60); item_put(CELL(20, 10), IT_HEAL, 0); item_put(CELL(56, 40), IT_FOOD, 10);
}
static void m8_main(void) {
    BEGIN(0)
    SLEEP(80); goal_num(0, "Склепы", 0, 3); goal_set(1, "Сберечь посёлок"); goal_set(2, "Найти Счетовода"); say(O, "Мертвецы идут из склепов. Пока склеп стоит — они не кончатся. Как бюрократия.");
    WAIT(come(0, M8_VIL, 5)); talk_more(); say(C, "Сорок."); talk_more(); say(V, "Велена."); talk_more(); say(C, "Я знаю. Я считаю не вас."); talk_more(); say(V, "А что?"); say(C, "То, что останется.|Я пойду с вами. Одному считать... тише."); { Unit *u = tag_unit(61); u16 c = u ? u->cell : M8_VIL; if (u) unit_remove(u); hero_min(HR_COUNT, 6); hero_at(HR_COUNT, c); } goal_done(2);
    WAIT(side[SD_E1].nbld <= 2); goal_num(0, "Склепы", 1, 3); SLEEP(40); say(Z, "Заколотили. Знаешь, что страшно? Они спасибо сказали. Ртом. Без звука.");
    WAIT(side[SD_E1].nbld <= 1); goal_num(0, "Склепы", 2, 3); SLEEP(40); say(C, "Тридцать девять."); 
    WAIT(side[SD_E1].nbld == 0); goal_num(0, "Склепы", 3, 3); goal_done(0); SLEEP(90); goal_done(1); talk_more(); say(CH_ALIEN, "Спасибо. Мы остались в количестве, достаточном для благодарности."); say(O, "Они все шли к середине Тверди. Все до одного. Капитан, что там, в середине?"); say(C, "Тридцать восемь."); victory();
    END
}
static void m8_crypts(void) { /* склепы рожают молчунов: по очереди на посёлок и на базу */
    static const char *const w[8] = {"ZZ", "ZZZ", "ZZX", "ZZZX", "ZZZZ", "ZZZXX", "ZZZZX", "ZZZZXX"};
    BEGIN(1)
    SLEEP(1800);
    for (;;) { { u16 i; u8 k = 0, n = (u8)(ms_var[1] / 2); if (n > 7) n = 7; for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].type == BT_CRYPT) { if (((ms_var[1] + k) & 1) == 0) { u16 t = (k + ms_var[1]) & 2 ? M8_START : M8_VIL; mission_wave(SD_E1, w[n], (u8)(blds[i].x), (u8)(blds[i].y + 2), XY(t)); } k++; } } ms_var[1]++; sfx(SFX_TOLL); SLEEP(1700); if (!side[SD_E1].nbld) break; }
    END }
static void m8_mute(void) {
    BEGIN(2)
    WAIT(come(1, M8_MUTE, 3)); talk_more(); say(CH_MUTE, "(Ладонь к груди. Ладонь к земле. И снова: к груди — к земле.)"); talk_more(); say(V, "Чего он хочет?"); talk_more(); say(O, "Осторожно, это их пророк. Он сам зашил себе рот."); if (hero_unit(HR_COUNT)) { talk_more(); say(C, "Он просит послушать."); } mus_fade(); sfx(SFX_BEAT); run_frames(50); sfx(SFX_BEAT); run_frames(50); sfx(SFX_BEAT); run_frames(60); talk_more(); say(V, "Это моё сердце?"); talk_more(); say(CH_MUTE, "(Он качает головой. Он плачет. У Безмолвных не бывает слёз — но вот они.)"); say(Z, "Дайте ему супа, что ли."); ingr[7] = (u8)(ingr[7] < 9 ? ingr[7] + 1 : 9); g.flags |= GF_COUNT; mus_play(MUS_ALIEN);
    END
}
static void m8_lamp(void) { BEGIN(3) WAIT(come(2, M8_LANT, 4)); talk_more(); say(CH_PRIEST, "Стой! Живые? Докажи. Скажи что-нибудь глупое."); talk_more(); say(Z, "Война скоро кончится."); say(CH_PRIEST, "Живые. Держи фляжку, повар. Она без дна. Как и всё тут."); if (!relic_give(RL_FLASK)) g.bag[RL_FLASK]++; msg("ФЛЯГА БЕЗ ДНА"); sfx(SFX_PICK); END }
static void m8_script(void) { m8_main(); if (!b_result) m8_crypts(); if (!b_result) m8_mute(); if (!b_result) m8_lamp(); if (!(b_frame & 63) && b_time > 5) { if (!side[SD_ALLY].nbld) defeat("ПОСЁЛОК ЗАМОЛЧАЛ"); else if (!side[SD_ME].nbld) defeat("ТЕПЕРЬ ТИХО И ЗДЕСЬ"); } }
const Battle b_m8 = {NULL, MAP_M8_W, MAP_M8_H, MAP_M8_B, MUS_ALIEN, M8_START, FACS(FC_DOGS, FC_NEUT, FC_NEUT, FC_NEUT, FC_HIVE), FC_HIVE, FC_DOGS, FC_NEUT, K4, 1700, m8_setup, m8_script, "СЧЁТ НЕ СОШЁЛСЯ", NULL, MAP_M8};
void m8_after(void) { heroes[HR_COUNT].on = 1; pic_show(SC_SWAMP, PF_DRIFT); mus_play(MUS_ALIEN); say(CH_ALIEN, "Вы спрашивали, почему мы прилетели. Наш мир тоже был чей-то."); say(V, "Чей?"); say(CH_ALIEN, "Мы не знали, что чей-то. Мы думали — просто мир. Тёплый, вкусный. Мы строили вышки. У нас были газеты.|А потом стало тихо."); say(V, "И что было в тишине?"); say(CH_ALIEN, "Он открыл глаза.|Простите. Мне надо покормить детей."); }
