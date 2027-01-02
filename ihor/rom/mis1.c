/* mis1.c — «Миротворцы», «Кровь и опарыши», «Лес, который помнит», «Годовщина». */
#include "mission.h"

/* ================= 1. Миротворцы ================= */
void m1_brief(void) {
    pic_show(SC_HILL, PF_FLAME); mus_play(MUS_BRIEF);
    say(CH_OFFICER, "Капитан Грош? Лейтенант Пудинг, Миротворческий корпус. Деревня Мизинец захвачена бандитами. Ваша задача — мир. Любой ценой. Цена уже уплачена.");
    say(V, "Сколько бандитов?"); say(CH_OFFICER, "Сто сорок."); say(V, "А сколько в деревне жителей?"); say(CH_OFFICER, "...Сто сорок."); say(L, "Вель, я бы обратил внимание на арифметику."); say(V, "Я обратила внимание на аванс.");
    say(L, "Аванс в мелкой монете. Кто-то собирал его по карманам.|Чужим."); say(V, "Рота, подъём. Идём нести мир. Кто забыл мушкет — тот пацифист.");
}
static void m1_setup(void) {
    hero_at(HR_VELENA, M1_START + 3 + 2 * MW); hero_must = 1 << HR_VELENA; base_put(SD_ME, M1_START, "HR", "IIIRR");
    herd(UG_N_WOLF, XY(M1_SCOUT), 3); { Unit *u = put(UG_N_COW, SD_NEUT, XY(M1_COW)); if (u) u->tag = 60; } herd(UG_N_WOLF, XYD(M1_COW, 3, 2), 2);
    { u8 i; for (i = 0; i < 5; i++) { Unit *u = put(UG_N_PEASANT, SD_E2, XYD(M1_CROSS, i % 3, i / 3)); if (u) u->tag = 20; } for (i = 0; i < 9; i++) { Unit *u = put(UG_N_PEASANT, SD_E2, XYD(M1_VIL, (s8)(i % 5) - 2, 3 + i / 5)); if (u) u->tag = 21; } }
    put_b(BT_MILL, SD_NEUT, XYD(M1_MILL, 0, 1)); put_b(BT_HOUSE, SD_NEUT, XYD(M1_VIL, -4, -2)); put_b(BT_HOUSE, SD_NEUT, XYD(M1_VIL, 0, -4)); put_b(BT_HUT, SD_NEUT, XYD(M1_VIL, -1, 1)); put_b(BT_HUT, SD_NEUT, XYD(M1_VIL, 4, 2)); put_b(BT_CHURCH, SD_NEUT, XYD(M1_VIL, -3, -7)); put_b(BT_WELL, SD_NEUT, XYD(M1_VIL, 2, 0));
    puts_n(UG_N_WOMAN, SD_NEUT, XYD(M1_VIL, 1, -1), 7); herd(UG_N_CHICKEN, XYD(M1_VIL, 3, 1), 4); herd(UG_N_SHEEP, XYD(M1_VIL, 6, 5), 4); herd(UG_N_DEER, 12, 28, 3);
    side[SD_ALLY].foe = 1 << SD_E2 | 1 << SD_WILD; side[SD_E2].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_ALLY].share = 0;
    put_b(BT_TENT, SD_ALLY, XYD(M1_CAMP, 0, -3)); put_b(BT_TENT, SD_ALLY, XYD(M1_CAMP, 3, -2)); put_b(BT_TOWER, SD_ALLY, XYD(M1_CAMP, -3, 0)); squad(SD_ALLY, "IIIRRM", XY(M1_CAMP), 30); { u16 i; for (i = 1; i <= unit_hi; i++) if (units[i].tag == 30) { units[i].order = O_HOLD; } }
    item_put(CELL(7, 24), IT_ICHOR, 30); item_put(CELL(CX(M1_COW) - 2, CY(M1_COW) - 1), IT_FOOD, 3); item_put(CELL(33, 40), IT_FOOD, 1); item_put(CELL(51, 24), IT_HEAL, 0);
}
static void m1_main(void) {
    BEGIN(0)
    SLEEP(70);
    say(L, ptr_on ? "Казна тощая, мяса мало. Начнём с хозяйства: щёлкните по цитадели — внизу откроется стройка." : "Казна тощая, мяса мало. Начнём с хозяйства: нажмите ^C — откроется стройка в цитадели.");
    say(L, "Нужна бойня. Она поднимает лимит мяса.|Да, солдаты официально называются мясом. Нет, это придумал не я.");
    goal_set(0, "Построить бойню"); goal_set(1, "Построить казарму");
    WAIT(side[SD_ME].have & KB(BT_MEAT)); goal_done(0);
    WAIT(side[SD_ME].have & KB(BT_BARR)); goal_done(1); SLEEP(50);
    say(L, "Казарма. Там людям выдают оружие и отнимают иллюзии. Головорез дерётся, мушкетёр стреляет. Возьмите поровну.");
    say(V, "А если кончится ихор?"); say(L, "Сборщик сам ездит к жиле. Он единственный в роте, кто работает без уговоров."); goal_set(2, "Рота в 10 бойцов"); ms_var[2] = 1;
    WAIT(army_of(SD_ME) >= 10 || mine_near(M1_CROSS, 8)); goal_done(2); SLEEP(40);
    say(V, "Теперь это рота, а не компания друзей. На тот берег.");
    say(L, ptr_on ? "Обведите роту рамкой. Первый значок внизу — идти и бить всё, что попадётся. Кнопка для людей с твёрдыми убеждениями." : "^X — вся армия разом. ^Z — идти и бить всё, что попадётся. Кнопка для людей с твёрдыми убеждениями."); goals_clear(); goal_set(0, "Перейти реку"); ms_var[2] = 2;
    WAIT(mine_near(M1_FORD + 6, 5)); goal_done(0); goal_set(1, "Найти бандитов"); ms_var[2] = 3;
    WAIT(!count_tag(20)); SLEEP(60);
    say(CH_SOLDIER, "Капитан... У этого бандита в кармане яблоко. И свистулька."); say(L, "Вель?"); say(V, "Дальше.");
    WAIT(mine_near(M1_VIL, 9)); ms_var[0] = 1;
    letterbox(1); side[SD_E2].foe = 0; side[SD_ME].foe &= (u8)~(1 << SD_E2); side[SD_ALLY].foe = 1 << SD_WILD; { u16 i; for (i = 1; i <= unit_hi; i++) if (units[i].side == SD_ME || units[i].side == SD_E2 || units[i].side == SD_ALLY) { units[i].atgt = 0; if (ALIVE(&units[i]) && !(UTYPE(&units[i])->fl & UF_HARV)) order(&units[i], O_NONE, units[i].cell, 0); } }
    fog_reveal(M1_VIL, 9); cam_pan(M1_VIL, 6); run_frames(20);
    say(CH_OLDMAN, "Стой, капитан. Мы не бандиты. Бандиты грабят, а у нас брать нечего.|Кроме того, что под мельницей.");
    say(V, "Что под мельницей?"); say(CH_OLDMAN, "Жила. Дед копал колодец — а оно светится. С тех пор и молчим. Сорок лет молчали.");
    say(CH_OFFICER, "Капитан! Вот они! Зачищайте!"); say(CH_PEASANT, "У меня трое. Младший думает, что это цирк приехал.");
    if (ask(V, "Сто сорок человек смотрят на меня. Лейтенант тоже.", "Мы не трогаем деревню", "Контракт есть контракт", NULL)) { ms_var[1] = 2; g.flags &= (u16)~GF_VILLAGE; }
    else { ms_var[1] = 1; g.flags |= GF_VILLAGE; }
    letterbox(0); goals_clear();
    if (ms_var[1] == 1) {
        say(V, "Лейтенант. Я пересчитала. Бандитов тут шестеро. Все в вашей форме."); say(CH_OFFICER, "Это измена порядку! Корпус — к бою! Во имя мира — огонь!"); say(L, "...Двенадцать лет прошу тебя читать контракты."); say(V, "Прочту. Рота, держим мельницу: они придут сами. Лоренц, на тебе казарма — нанимай.");
        team_colors(FC_NEUT, FC_EMP); convert_all(SD_E2, SD_ALLY); tag_side(30, SD_E1); convert_all(SD_ALLY, SD_ALLY); { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].side == SD_ALLY) blds_moved = 1, blds[i].side = SD_E1; } side[SD_E1].nbld = side[SD_ALLY].nbld; side[SD_ALLY].nbld = 0;
        side[SD_ALLY].foe = 1 << SD_E1 | 1 << SD_WILD; side[SD_E1].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_ALLY].share = 1; tag_go(21, O_HOLD, M1_VIL); mus_play(MUS_WAR); goal_set(0, "Разбить корпус"); goal_set(1, "Сберечь деревню"); squad_go(SD_E1, 30, O_AMOVE, XY(M1_VIL), 0);
        SLEEP(900); mission_wave(SD_E1, "IIRR", XY(M1_CAMP), XY(M1_VIL)); SLEEP(1500); mission_wave(SD_E1, "IIIRRM", XY(M1_CAMP), XY(M1_VIL)); msg_at("ИДЁТ ПОДКРЕПЛЕНИЕ МИРА", M1_CAMP);
        WAIT(!side[SD_E1].nbld && army_of(SD_E1) == 0); goal_done(0); SLEEP(60); say(CH_OLDMAN, "Корпус кончился. А мы думали, это мы кончимся."); say(V, "Прячьте детей и выключайте мельницу. Они пришлют других."); victory();
    } else {
        say(V, "Рота. Работаем."); say(L, "...Вель."); say(V, "Я сказала — работаем."); side[SD_E2].foe = 1 << SD_ME | 1 << SD_ALLY; side[SD_ME].foe |= 1 << SD_E2; side[SD_ALLY].foe |= 1 << SD_E2; mus_play(MUS_LAMENT); goal_set(0, "Исполнить договор"); tag_go(30, O_AMOVE, M1_VIL);
        WAIT(army_of(SD_E2) == 0); goal_done(0); SLEEP(40); { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].type == BT_HOUSE || blds[i].type == BT_HUT) fx_cell(UG_FX_FIRE, CELL(blds[i].x, blds[i].y), 8); } SLEEP(60); { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].type == BT_HOUSE || blds[i].type == BT_HUT) bld_destroy((u8)i); } SLEEP(120);
        say(CH_OFFICER, "Превосходно! Здесь будет вышка."); say(V, "Здесь была деревня."); say(CH_OFFICER, "Где?"); g.gold += 200; victory();
    }
    END
}
static void m1_cow(void) {
    BEGIN(1)
    WAIT(come(0, M1_COW, 4)); say(V, "Корова. Одна. В лесу. С колокольчиком."); say(L, "Империя сказала бы — разведчик."); say(V, "Берём. Допросим за завтраком."); tag_side(60, SD_ME);
    WAIT(tag_near(60, M1_VIL, 7) && ms_var[1] != 2); say(CH_PEASANT, "Зорька! Живая! Капитан, возьмите. Это мужнины. Он из них один раз убежал, а второй — не успел."); if (!relic_give(RL_BOOTS)) bag_add(RL_BOOTS); sfx(SFX_LEVEL); msg("САПОГИ ДЕЗЕРТИРА"); tag_side(60, SD_NEUT);
    END
}
static void m1_vein(void) { BEGIN(2) WAIT(side[SD_ME].mined > 60);
    say(L, "Первый ихор. Не нюхай близко. От него хочется жить."); 
    WAIT(side[SD_ME].lost > 0); SLEEP(200);
    say(V, "Как его звали?"); END }
/* Рота подсказывает, только если капитан стоит без дела: бывалый этих строк не увидит */
static u8 m1_need(void) {
    const Side *s = &side[SD_ME]; const Bld *b = &blds[1], *q = sel_bld && blds[sel_bld].side == SD_ME ? &blds[sel_bld] : NULL; const Unit *v = hero_unit(HR_VELENA); u16 i; u8 pad = (u8)(in_panel && !ptr_on);       /* крестовина сейчас ходит по значкам */
    if (herob[HR_VELENA].cd[0] | herob[HR_VELENA].cd[1] | herob[HR_VELENA].cd[2]) ms_var[3] = 1;                /* умения уже пробовали */
    if (v && !ms_var[3] && (v->atgt || v->target)) return icon_has(PA_SKILL) ? (pad ? 14 : 9) : 8;
    if (ms_var[2] == 0) {
        for (i = bld_hi; i; i--, b++) if (b->side == SD_ME && b->state == BS_BUILD) return 0;
        i = s->have & KB(BT_MEAT) ? BT_BARR : BT_MEAT;
        if (s->ichor < btype[i].cost) return 0;
        if (place_bt != 255) return 3;
        if (q && q->type == BT_HQ) return !ptr_on && !pad ? 1 : i == BT_BARR ? 10 : 2;
        return !ptr_on && (sel_n | sel_bld) ? 12 : 1;
    }
    if (ms_var[2] == 1) {
        for (i = bld_hi; i; i--, b++) if (b->side == SD_ME && b->type == BT_BARR && b->state != BS_FREE && b->qn) return 0;
        return s->ichor < 60 ? 0 : q && q->type == BT_BARR ? (pad ? 11 : 5) : pad ? (q ? 15 : 13) : ptr_on || sel_n ? 4 : 16;
    }
    if (ms_var[2] == 2) { const Unit *u = &units[1]; for (i = unit_hi; i; i--, u++) if (u->side == SD_ME && u->act == ACT_STEP && !(UTYPE(u)->fl & UF_HARV)) return 0; return sel_n ? 7 : 6; }
    return 0;
}
static void m1_hint(void) {
    static const char *const say_[17][2] = { {NULL, NULL},
        {"^C — СТРОЙКА В ЦИТАДЕЛИ", "ЩЁЛКНИТЕ ПО ЦИТАДЕЛИ"}, {"НАЙДИТЕ БОЙНЮ, ПОТОМ ^A", "ВНИЗУ ЗНАЧКИ ПОСТРОЕК: БОЙНЯ"}, {"УКАЖИТЕ МЕСТО НА ЗЕЛЁНОМ", "УКАЖИТЕ МЕСТО НА ЗЕЛЁНОМ"},
        {"КУРСОР НА КАЗАРМУ И ^A", "ЩЁЛКНИТЕ ПО КАЗАРМЕ: ТАМ НАЁМ"}, {"^C — ЗНАЧКИ НАЙМА", "ЗНАЧКИ ВНИЗУ: КОГО НАНЯТЬ"}, {"^X — ВСЯ РОТА РАЗОМ", "ОБВЕДИТЕ РОТУ РАМКОЙ"}, {"БРОД НА СЕВЕРО-ВОСТОКЕ, ВЕДИТЕ", "БРОД НА СЕВЕРО-ВОСТОКЕ, ВЕДИТЕ"},
        {"^Y: ВЕЛЕНА, ^C: УМЕНИЯ", "ВЫБЕРИТЕ ВЕЛЕНУ: ТРИ УМЕНИЯ"}, {"^C — ТРИ УМЕНИЯ ВЕЛЕНЫ", "ТРИ УМЕНИЯ ВЕЛЕНЫ — ВНИЗУ"}, {"НАЙДИТЕ КАЗАРМУ, ПОТОМ ^A", "ВНИЗУ ЗНАЧКИ ПОСТРОЕК: КАЗАРМА"},
        {"ВЫБЕРИТЕ БОЙЦА, ПОТОМ ^A", ""}, {"^B — ОТМЕНА, ^C — СТРОЙКА", ""}, {"^B — ОБРАТНО В ПОЛЕ", ""}, {"ВЫБЕРИТЕ УМЕНИЕ, ПОТОМ ^A", ""}, {"^Z — СЛЕДУЮЩИЙ ДОМ", ""}, {"^C, ПОТОМ ^Z — В КАЗАРМУ", ""} };     /* шесть последних — только для пада */
    u8 n;
    BEGIN(3)
    for (;;) {
        SLEEP(16); n = m1_need();
        if (n != ms_var[4]) { ms_var[4] = n; ms_var[5] = 0; ms_var[6] = 0; tip_off(); continue; }
        if (!n || ++ms_var[5] < (n == 8 || n == 9 || n == 14 ? 9 : ms_var[6] ? 75 : 35) || ms_var[6] > 3) continue;      /* 9 секунд покоя, потом раз в 20; в бою — через две */
        ms_var[5] = 0; ms_var[6]++;
        tip(say_[n][ptr_on != 0], n == 1 || n == 12 ? (u8)bld_near(M1_START, SD_ME, BT_HQ) : n == 4 || n == 13 || n > 14 ? (u8)bld_near(M1_START, SD_ME, BT_BARR) : 0, n == 2 || n == 10 ? PA_BUILD : n == 9 || n == 14 ? PA_SKILL : 0, n == 2 ? BT_MEAT : n == 10 ? BT_BARR : 0);
        if (n == 7) event_cell = M1_FORD;
    }
    END
}
static void m1_script(void) { m1_main(); if (!b_result) m1_cow(); if (!b_result) m1_vein(); if (!b_result) m1_hint(); if (ms_var[1] == 1 && !(b_frame & 63) && !b_result && !count_type(SD_NEUT, UG_N_WOMAN) && b_time > 5) defeat("Деревни больше нет."); }
const Battle b_m1 = {NULL, MAP_M1_W, MAP_M1_H, MAP_M1_B, MUS_CALM, M1_START, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_EMP), FC_EMP, FC_DOGS, FC_NEUT, K1, 900, m1_setup, m1_script, "МИРОТВОРЦЫ", NULL, MAP_M1};
void m1_after(void) {
    if (F(GF_VILLAGE)) { pic_show(SC_HILL, PF_FLAME); mus_play(MUS_CAMP); say(L, "Поздравляю. Мы только что объявили войну Империи."); say(V, "Нет. Мы отказались от аванса."); say(L, "Ты его вернула?"); say(V, "Нет."); say(L, "...Вот за это я на тебе и женился."); }
    else { pic_show(SC_WARS, PF_FIRE | PF_EMBER | PF_FLAME); mus_play(MUS_LAMENT); say(L, "Заплатили вдвое."); say(V, "Купи роте сапоги. Эти в чём-то."); say(L, "Это сажа."); say(V, "Я знаю, что это."); }
}

/* ================= 2. Кровь и опарыши ================= */
void m2_brief(void) {
    pic_show(SC_PUMPS, PF_FIRE | PF_FLAME); mus_play(MUS_BRIEF);
    if (F(GF_VILLAGE)) { say(L, "После Мизинца нас не нанимает никто, кроме тех, кто не читает газет."); say(V, "И кто это?"); say(L, "Аптекарь. Он читает только рецепты."); } else say(L, "Новый контракт. Аптекарь. Говорит, ихор нужен для больных. Больных пока нет — будут.");
    say(L, "Урочище Локоть. Жила посреди поля, поле рыхлое. Сборщики гудят, и что-то внизу это слышит."); say(V, "Насколько большое «что-то»?"); say(L, "Прошлая артель успела написать в отчёте одно слово. «Мама»."); say(V, "Орки?"); say(L, "Стоят на северо-востоке. Держат в клетке повара. Говорят — опасный."); say(V, "Повар?"); say(L, "Поэтому и любопытно.");
}
static void m2_setup(void) {
    hero_at(HR_VELENA, M2_START + 4 + MW); hero_must = 1 << HR_VELENA; base_put(SD_ME, M2_START, "HRMB", "IIRRM");
    base_put(SD_E1, M2_ORC, difficulty > 1 ? "HMBRT" : "HMBR", difficulty > 1 ? "IIIRRR" : "IIIRR"); side[SD_E1].ichor = 600; ai_side(SD_E1, 260, 130, 4); ai_cap(SD_E1, 12);      /* башня прямо над клеткой вторую главу превращала в одиннадцатую: её ставят только под «Мясо» */ put_b(BT_CAGE, SD_NEUT, XY(M2_CAGE)); put_wall(SD_E1, XYD(M2_CAGE, -2, -2), XYD(M2_CAGE, 2, -2)); squad(SD_E1, "IIR", XYD(M2_CAGE, 0, 3), 40); put_b(BT_TOTEM, SD_NEUT, XYD(M2_CAGE, -2, 1));
    maggot_put(M2_FIELD); put_b(BT_WELL, SD_NEUT, XY(M2_WELL)); put_b(BT_HUT, SD_NEUT, XYD(M2_WELL, 2, -1)); put_b(BT_CARAVAN, SD_NEUT, XY(M2_RUIN)); herd(UG_N_SPIDER, XYD(M2_RUIN, 1, 2), 4); item_put(M2_RUIN + 2 * MW + 1, IT_RELIC, RL_TOOTH); item_put(M2_RUIN - 2, IT_FOOD, 6);
    herd(UG_N_BOAR, 22, 20, 3); herd(UG_N_CROW, 30, 44, 3); item_put(CELL(25, 12), IT_HEAL, 0); item_put(CELL(6, 30), IT_FOOD, 8); item_put(CELL(50, 30), IT_ICHOR, 40);
}
static void m2_main(void) {
    BEGIN(0)
    SLEEP(80); goal_num(0, "Ихор", 0, 2500); goal_set(1, "Вскрыть клетку");
    say(L, "Поле рыхлое — значит, живое. Местные зовут его Опарыш. Без страха зовут, с уважением. Страх у них закончился.");
    for (;;) {
        SLEEP(64); if (side[SD_ME].mined != (u16)ms_var[2] && !ms_var[3]) { ms_var[2] = (s16)side[SD_ME].mined; if (side[SD_ME].mined >= 2500) { ms_var[3] = 1; goal_num(0, "Ихор", 2500, 2500); goal_done(0); } else goal_num(0, "Ихор", side[SD_ME].mined, 2500); }
        if (ms_var[3] && ms_var[4]) break;
    }
    SLEEP(90); say(L, "Контракт закрыт. Уходим, пока оно переваривает."); say(Z, "А посуду помыть?"); victory();
    END
}
static void m2_worm(void) {
    BEGIN(1)
    WAIT(maggot_on && ({ u16 i, q = 0; for (i = 1; i <= unit_hi; i++) if (units[i].type == UG_N_MAGGOT && ALIVE(&units[i]) && units[i].order == 1 && units[i].vis) q = 1; q; }));
    SLEEP(50); say(CH_SOLDIER, "КАПИТАН! ЗЕМЛЯ ЖУЁТ!"); say(L, "Он идёт на шум. Уведи всех на твёрдое — заскучает и нырнёт. И не держи двух сборщиков рядом: для него это уже обед, а не закуска.");
    END
}
static void m2_cage(void) {
    BEGIN(2)
    WAIT(come(0, M2_CAGE, 4) && !b_result); 
    say(Z, "Эй. Начальница. Дверь открой. Замок снаружи, совесть внутри."); say(V, "Ты кто?"); say(Z, "Повар."); say(V, "За что сидишь?");
    say(Z, "За обед.|Накормил армию. Армия подобрела. Войну отменили. Дали пожизненно."); say(V, "Драться умеешь?"); say(Z, "Мясо рубить умею. Остальное — вопрос терминологии."); say(V, "Отойди от двери.");
    { u16 i; for (i = 1; i <= bld_hi; i++) if (blds[i].state != BS_FREE && blds[i].type == BT_CAGE) bld_destroy((u8)i); } hero_at(HR_ZHMYH, M2_CAGE + MW); hero_min(HR_ZHMYH, 2); hero_must |= 1 << HR_ZHMYH; if (hero_unit(HR_ZHMYH)) { unit_stats(hero_unit(HR_ZHMYH)); hero_unit(HR_ZHMYH)->hp = hero_unit(HR_ZHMYH)->maxhp; } feast(M2_CAGE); goal_done(1); ms_var[4] = 1;
    SLEEP(100); say(Z, "Это моя свинья. Её зовут Отбивная. Это не имя. Это план."); say(V, "Она смотрит на тебя."); 
    WAIT(gone(SD_E1)); say(Z, "Всё. Стойбище кончилось. Жалко, котёл у них был хороший. ...Берём котёл.");
    END
}
static void m2_side(void) {
    BEGIN(3)
    WAIT(come(1, M2_WELL, 4)); say(CH_OLDMAN, "Три тысячи лет ищут воду — находят кровь. Я один ищу воду. Докопался до белого камня. Приложи ухо."); sfx(SFX_BEAT); run_frames(44); sfx(SFX_BEAT); run_frames(44); say(V, "...Насос?"); say(CH_OLDMAN, "Геологи тоже так сказали. А потом попросили их больше не приглашать."); ingr[10]++; msg("КОСТЬ БОГА");
    WAIT(come(2, M2_RUIN, 5)); say(V, "Обоз прошлой артели. Колёса целы. Люди — отдельно.");
    END
}
static void m2_script(void) { m2_main(); if (!b_result) m2_worm(); if (!b_result) m2_cage(); if (!b_result) m2_side(); }
const Battle b_m2 = {NULL, MAP_M2_W, MAP_M2_H, MAP_M2_B, MUS_TRIBAL, M2_START, FACS(FC_DOGS, FC_HORDE, FC_NEUT, FC_NEUT, FC_NEUT), FC_NEUT, FC_DOGS, FC_HORDE, K2, 1100, m2_setup, m2_script, "КРОВЬ И ОПАРЫШИ", NULL, MAP_M2};
void m2_after(void) {
    heroes[HR_ZHMYH].on = 1; pic_show(SC_KITCHEN, PF_FIRE | PF_FLAME); mus_play(MUS_CAMP); say(Z, "Значит, так. Котёл — мой. Нож — мой. Кто скажет «опять суп» — тоже мой."); say(V, "Чем платить тебе, повар?"); say(Z, "Вопросом. Хочу, чтобы кто-нибудь хоть раз спросил: «Жмых, а ты сам-то ел?»"); say(V, "...Жмых. А ты сам-то ел?"); say(Z, "Нет.|Но теперь поем.");
}

/* ================= 3. Лес, который помнит ================= */
static const u16 way3[9] = {M3_START, M3_W1, M3_W2, M3_W3, M3_W4, M3_W5, M3_W6, M3_W8, M3_EXIT};
void m3_brief(void) {
    pic_show(SC_FOREST, 0); mus_play(MUS_BRIEF); say(L, "Обоз лесорубов. Три телеги, пройти Чернокудрье насквозь. Лесорубы наотрез отказались идти сами."); say(V, "Почему?"); say(L, "Говорят, прошлый раз лес спилил их первым."); say(Z, "Бабка моя сюда за грибами ходила."); say(V, "И как грибы?"); say(Z, "Довольны.");
    say(L, "Дорога одна. Телеги едут, только если рядом Велена или Жмых: возницам так спокойнее. Мне бы — нет."); 
}
static void m3_setup(void) {
    hero_at(HR_VELENA, M3_START + 2); hero_at(HR_ZHMYH, M3_START + 2 + MW); hero_must = 3; squad(SD_ME, "IIIRRRM", XYD(M3_START, 2, -1), 0); side[SD_ME].cap = 40; { u8 i; for (i = 0; i < 3; i++) { Unit *u = put(UG_EMP_HARV, SD_ALLY, XYD(M3_START, -1, i)); if (u) { u->tag = 50; u->hp = u->maxhp = 420; u->order = O_HOLD; } } } squad(SD_ALLY, "RR", XYD(M3_START, 0, 1), 51); side[SD_ALLY].foe = 1 << SD_E1 | 1 << SD_WILD;
    herd(UG_N_WOLF, XYD(M3_W2, 1, 1), 5); squad(SD_E1, "RRI", XYD(M3_W3, 2, -2), 40); squad(SD_E1, "IRR", XYD(M3_W4, 3, 3), 41); herd(UG_N_SPIDER, XY(M3_NEST), 4); { Unit *u = put(UG_H_SELIE, SD_NEUT, XYD(M3_NEST, 0, 1)); if (u) { u->tag = 52; u->hp = 90; } }
    squad(SD_E1, "RRRI", XYD(M3_W5, 3, 0), 42); herd(UG_N_BEAR, XYD(M3_W5, -2, 1), 2); squad(SD_E1, "IIRRRC", XYD(M3_W7, 1, 1), 43); squad(SD_E1, "HRRM", XYD(M3_W8, 4, -5), 44); put_b(BT_CRYPT, SD_NEUT, XYD(M3_GRAVE, 0, -1)); squad(SD_X, "ZZZ", XYD(M3_GRAVE, -1, 1), 0);
    item_put(M3_W1 + 2, IT_FOOD, 1); item_put(M3_NEST - 1, IT_FOOD, 7); item_put(M3_W5 + MW, IT_HEAL, 0); item_put(M3_W2 - 1, IT_MEN, 3); item_put(M3_GRAVE + 1 + 2 * MW, IT_ICHOR, 50); item_put(M3_GRAVE + 2 * MW - 1, IT_FOOD, 10); item_put(M3_W6 + 1, IT_HEAL, 0); item_put(M3_W4 - MW, IT_MEN, 2); herd(UG_N_DEER, XYD(M3_W3, 0, 2), 3); herd(UG_N_CROW, XY(M3_OAK), 3);
}
static void m3_carts(void) { /* обоз едет, пока хоть у одной телеги Велена или Жмых и врагов не видно */
    u16 i, h, n = 0, near = 99, far = 0; const Unit *lead = NULL; int esc = 0; if (b_frame & 31) return;
    for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; if (ALIVE(u) && u->tag == 50) {
        u16 d = dist_cells(u->cell, way3[ms_var[0]]); n++; if (d < near) { near = d; lead = u; } if (d > far) far = d;
        for (h = 0; h < 2; h++) if (hero_unit(h) && dist_cells(hero_unit(h)->cell, u->cell) < 11) esc = 1; } }
    if (n != (u16)ms_var[5]) { ms_var[5] = (s16)n; goal_num(0, "Телеги", n, 3); } if (!n) { defeat("Обоз остался в лесу."); return; }
    if (near <= 3 && far <= 8 && ms_var[0] < 8) { if (ms_var[0] == 4 && !ms_var[2]) return; if (ms_var[0] == 6 && !ms_var[3]) return; ms_var[0]++; }      /* хвост подтянулся — дальше */
    { int safe = !foes_near(lead->cell, 7), ok = safe && esc; if (!ok && ms_var[4]) msg_at(safe ? "ТЕЛЕГИ ЖДУТ ОХРАНУ" : "ТЕЛЕГИ ВСТАЛИ: ВРАГ", lead->cell); if (ok != ms_var[4] || (ok && !(b_frame & 255))) { ms_var[4] = (s16)ok; for (h = 1 << 8, i = 1; i <= unit_hi; i++) if (ALIVE(&units[i]) && (units[i].tag == 50 || units[i].tag == 51)) order_slot(&units[i], ok ? O_MOVE : O_HOLD, ok ? way3[ms_var[0]] : units[i].cell, &h); } }
}
static void m3_main(void) {
    BEGIN(0)
    SLEEP(60); ms_var[5] = 9; ms_var[0] = 1; goal_num(0, "Телеги", 3, 3); goal_set(1, "Выйти из леса");
    say(CH_PEASANT, "Мы за вами, капитан. Мы так за вами, что ближе некуда.");
    WAIT(come(0, M3_W3, 7)); say(CH_ELF, "Уходите. Лес считает до трёх. Он считает медленно. Зато верно."); say(V, "Мы только проедем."); 
    WAIT(come(1, M3_W4, 6)); say(S, "Помогите! Нет, не помогайте! Я сама!|...Ладно. Помогите."); say(Z, "Слева орут."); say(V, "Телегам стоять. Посмотрим, кто там сам."); goal_set(2, "Помочь крикунье"); ms_var[6] = 1;
    WAIT(come(2, M3_NEST, 4) || (ms_var[6] && !foes_near(M3_NEST, 5) && mine_near(M3_NEST, 5))); WAIT(!foes_near(M3_NEST, 5));
    say(S, "Я Сэлие. Мне триста лет, и меня ещё никогда не кусали. Это было... познавательно."); say(V, "Дома не хватятся?"); say(S, "Дома меня пересчитывают каждое утро. Как ложки.|Я последняя, кто у них родился. Они меня очень берегут. Под стеклом."); say(Z, "Худая. Возьмём?"); say(V, "Сама решит."); 
    { Unit *u = tag_unit(52); u16 c = u ? u->cell : M3_NEST; if (u) unit_remove(u); hero_min(HR_SELIE, 3); hero_at(HR_SELIE, c); hero_must |= 1 << HR_SELIE; } goal_done(2); ms_var[2] = 1; SLEEP(60); say(S, "А что едят?"); 
    WAIT(come(3, M3_W7, 8) && !b_result); ms_var[3] = 1;
    say(CH_ELF, "Отдайте дитя Двора — и лес забудет ваши имена."); 
    if (ask(V, "Сэлие прячется за Жмыха. За Жмыха можно спрятать сарай.", "Она сама решит", "А сколько дадите?", NULL)) { say(CH_ELF, "Мы дадим вам умереть быстро."); say(V, "Не пойдёт. У нас обед."); } else { say(S, "Я решила. Передайте матушке, что ложек теперь на одну меньше."); say(CH_ELF, "Тогда лес досчитал."); }
    mus_play(MUS_WAR); squad_go(SD_E1, 43, O_AMOVE, XY(M3_W7), 0); squad_go(SD_E1, 44, O_AMOVE, XY(M3_W8), 0);
    WAIT(tag_near(50, M3_EXIT, 4)); goal_done(1); SLEEP(40); say(CH_PEASANT, "Свет! Капитан, свет! И никого не спилило!"); say(S, "А что в телегах?"); say(CH_PEASANT, "Так пилы, барышня. Двести штук. Новые."); victory();
    END
}
static void m3_side(void) {
    BEGIN(1)
    WAIT(come(4, M3_OAK, 4)); say(CH_GOD, "ЧТО ВЫ БЕРЁТЕ НЕ СПРОСИВ, ОТДАЁТЕ НЕ СРАЗУ И НАЗЫВАЕТЕ СВОИМ?"); say(Z, "Дуб разговаривает. Я трезвый. Мне страшно.");
    { u8 a = ask(V, "Дуб ждёт. Он умеет.", "Жизнь", "Ихор", "Дрова"); if (a == 0) { say(CH_GOD, "ДА.|ВОЗЬМИТЕ. НОЧЬЮ ХОЛОДНО."); if (!relic_give(RL_CLOAK)) bag_add(RL_CLOAK); msg("ПЛАЩ ИЗ ТЕНИ"); sfx(SFX_LEVEL); } else if (a == 1) say(CH_GOD, "ПОЧТИ. ОДНО ДЕРЖИТ ДРУГОЕ."); else { say(CH_GOD, "...ГРУБО."); mission_wave(SD_E1, "RRI", XYD(M3_OAK, -4, 1), XY(M3_OAK)); } }
    END
}
static void m3_grave(void) { BEGIN(2) WAIT(come(5, M3_GRAVE, 5));
    say(V, "«Король Готфрид Бессмертный. 1204–1260»."); WAIT(!foes_near(M3_GRAVE, 6)); SLEEP(20);
    say(Z, "Не соврал ведь. Ходил же."); END }
static void m3_script(void) { m3_carts(); if (!b_result) m3_main(); if (!b_result) m3_side(); if (!b_result) m3_grave(); }
const Battle b_m3 = {NULL, MAP_M3_W, MAP_M3_H, MAP_M3_B, MUS_CALM2, M3_START, FACS(FC_DOGS, FC_COURT, FC_NEUT, FC_NEUT, FC_EMP), FC_EMP, FC_DOGS, FC_COURT, 0, 0, m3_setup, m3_script, "ЛЕС, КОТОРЫЙ ПОМНИТ", NULL, MAP_M3};
void m3_after(void) { heroes[HR_SELIE].on = 1; pic_show(SC_FOREST, PF_FIRE | PF_EMBER | PF_DRIFT); mus_play(MUS_LAMENT); say(S, "Мы защищали пилы?"); say(V, "Мы защищали контракт."); say(S, "А лес?"); say(V, "..."); say(S, "Дома говорили, что люди жестокие. Они ошиблись. Вы просто не смотрите."); say(V, "Смотрим. Потом."); say(S, "Потом — это когда?"); }

/* ================= 4. Годовщина ================= */
void m4_brief(void) {
    pic_show(SC_CITY, PF_FIRE); mus_play(MUS_CAMP); say(NARR, "Форт Плечо. Три этажа, два погреба и балкон, с которого видно море, если верить Лоренцу."); say(NARR, "Двенадцать лет назад здесь женились капитан без роты и стратег без войны. Священник был пьян. Дождь был тёплый.");
    say(L, "Потанцуем?"); say(V, "Музыки нет."); say(L, "Её двенадцать лет нет. Ни разу не помешало."); say(NARR, "Они танцуют. Жмых отвернулся и сделал вид, что режет лук."); say(L, "Вель. Что бы ни случилось — я помню всё. Каждый день."); say(V, "Ты говоришь так, будто прощаешься."); say(L, "Я говорю так каждый год."); say(V, "Каждый год ты при этом улыбался.");
}
#define M4_POT CELL(39, 37)
static void m4_wall(void) { put_wall(SD_ME, 23, 10, 27, 10); put_wall(SD_ME, 6, 30, 6, 33); }
static void m4_setup(void) {
    hero_at(HR_VELENA, M4_SQ - 1); hero_at(HR_ZHMYH, M4_SQ + 2); hero_at(HR_SELIE, M4_SQ + 1 + MW); hero_must = 7; put_b(BT_HQ, SD_ME, XYD(M4_HQ, 0, 0)); put_b(BT_BARR, SD_ME, XY(M4_BARR)); put_b(BT_MEAT, SD_ME, XYD(M4_BARR, 0, 6)); put_b(BT_MEAT, SD_ME, XYD(M4_STAB, 0, 5)); put_b(BT_STAB, SD_ME, XY(M4_STAB)); put_b(BT_TOWER, SD_ME, XYD(M4_GATE, -4, 3)); put_b(BT_TOWER, SD_ME, XYD(M4_GATE, 4, 3)); m4_wall();
    squad(SD_ME, "IIIRRRMH", XYD(M4_SQ, 0, 3), 0); squad(SD_ALLY, "IIIRRMH", XYD(M4_GATE, 0, 4), 40); { Unit *u = put(UG_H_LORENZ, SD_ALLY, XYD(M4_GATE, 0, 3)); if (u) { u->tag = 41; u->order = O_HOLD; } } side[SD_ALLY].foe = 0; { Unit *u = put(UG_DOGS_INF, SD_ME, XYD(M4_DOOR, 3, 0)); if (u) { u->tag = 42; u->rank = 3; unit_stats(u); u->hp = u->maxhp; } }
    herd(UG_N_CHICKEN, XYD(M4_SQ, -4, 2), 4); puts_n(UG_N_WOMAN, SD_NEUT, XYD(M4_SQ, 4, 0), 4); put_b(BT_STATUE, SD_NEUT, XYD(M4_SQ, -4, -2)); item_put(CELL(33, 38), IT_FOOD, 5); item_put(M4_POT, IT_STORY, 1); { u16 i; puts_n(UG_DOGS_INF, SD_NEUT, XYD(M4_DOOR, 3, -2), 2); puts_n(UG_DOGS_RNG, SD_NEUT, XYD(M4_DOOR, 4, -1), 1); for (i = 1; i <= unit_hi; i++) if (units[i].side == SD_NEUT && units[i].type < 9) { units[i].tag = 44; units[i].order = O_HOLD; } } item_put(CELL(9, 38), IT_HEAL, 0); item_put(CELL(39, 13), IT_ICHOR, 40); item_put(CELL(20, 43), IT_FOOD, 4);
}
static void m4_main(void) {
    BEGIN(0)
    letterbox(1); SLEEP(60); say(Z, "Торт! Форт из теста! Стены — бисквит, ворота — вафля, гарнизон — изюм!"); say(S, "А почему ворота открыты?"); say(Z, "Где?"); say(S, "Не на торте.");
    mus_fade(); cam_pan(M4_GATE + 2 * MW, 5); run_frames(30); gate_open(M4_GATE - 2, 6, 1); run_frames(70);
    puts_n(UG_EMP_INF, SD_E1, XYD(M4_OUT, 0, 1), 6); puts_n(UG_EMP_MNT, SD_E1, XYD(M4_OUT, 3, 1), 2); puts_n(UG_EMP_RNG, SD_E1, XYD(M4_OUT, -3, 1), 4); side[SD_E1].foe = 0; side[SD_ME].foe &= (u8)~(1 << SD_E1); { u16 i; for (i = 1; i <= unit_hi; i++) if (units[i].side == SD_E1) { units[i].tag = 30; order(&units[i], O_MOVE, (u16)(M4_GATE + (i % 5) - 2 + MW), 0); } } mus_play(MUS_LAMENT); run_frames(170);
    say(V, "Лоренц. Закрой ворота. Скажи, что это шутка. У тебя никогда не получались шутки."); say(L, "Прости.|Нет. Не прощай. Так будет честнее."); say(CH_AGATA, "Не сердись на него, деточка. Он хороший мальчик. И складывай ружья: у меня пирог в печи."); say(NARR, "Половина роты опустила глаза. И подняла мушкеты.");
    team_colors(FC_NEUT, FC_EMP); convert_all(SD_ALLY, SD_E1); side[SD_E1].foe = 1 << SD_ME; side[SD_ME].foe |= 1 << SD_E1; { Unit *u = tag_unit(41); if (u) { u->order = O_HOLD; } } side[SD_ME].ichor = 900; mus_play(MUS_BOSS); letterbox(0); cam_pan(M4_SQ, 8);
    squad_go(SD_E1, 30, O_AMOVE, XY(M4_HQ), 0); squad_go(SD_E1, 40, O_AMOVE, XYD(M4_HQ, 0, 4), 0); goal_set(0, "Котёл с кухни"); goal_set(1, "Сберечь троих");
    say(Z, "В западной стене есть сток! Я туда помои лил. Узкий, но мы сегодня все похудели!"); say(V, "К стоку. Бегом."); say(Z, "Стой! А котёл? Кухня в юго-восточном углу, это же рядом!"); say(V, "Жмых."); say(Z, "Капитан. Форт у нас третий. Рота — вторая. Котёл — один."); say(V, "...Бегом.");
    WAIT(item_story == 1); goal_done(0); sfx(SFX_CLUB); feast(M4_POT); say(Z, "Не остыл! Налетай, кто живой, — на дорожку!"); say(S, "Он надел его на голову."); say(Z, "Лужёный. Пулю держит. Ложку — нет."); { Unit *u = hero_unit(HR_ZHMYH); if (u) { u->maxhp += 160; u->hp = u->maxhp; } } goals_clear(); goal_set(0, "К стоку на западе"); goal_set(1, "Сберечь троих");
    WAIT(come(1, M4_DOOR, 5)); say(CH_SOLDIER, "Стой, кто...|Капитан. Нам приказано стоять здесь. На случай, если вы пойдёте."); say(V, "Я иду."); say(CH_SOLDIER, "Вижу.|Ребята, кто-нибудь что-нибудь видел?"); tag_go(44, O_MOVE, M4_DOOR + 3 - 4 * MW); say(NARR, "Трое отвернулись к стене. В уставе такого поворота нет."); say(CH_SOLDIER, "Только там заперто, капитан. Снаружи."); say(V, "Кто запирает сток снаружи?"); say(S, "Тот, кто всё продумал."); say(Z, "Всё. Кроме тесака."); goal_set(2, "Жмых у двери");
    WAIT(hero_near(HR_ZHMYH, XY(M4_DOOR), 5)); sfx(SFX_CLUB); shake = 14; gate_open(M4_DOOR - 1 - MW, 1, 4); goal_done(2); SLEEP(40);
    if (tag_unit(42)) { say(CH_SOLDIER, "Идите. Я прикрою. Всё равно колено."); say(V, "Рябой. Это приказ: за мной."); say(CH_SOLDIER, "Я двенадцать лет выполнял приказы. Один раз можно и нет."); { Unit *u = tag_unit(42); if (u) { unit_convert(u, SD_ALLY); u->tag = 43; side[SD_ALLY].foe = 1 << SD_E1; u->maxhp = u->hp = 700; order(u, O_AMOVE, M4_DOOR + 3, 0); } } }
    goals_clear(); goal_set(0, "Уйти за реку"); goal_set(1, "Сберечь троих");
    WAIT(hero_near(0, XY(M4_EXIT), 6) && hero_near(1, XY(M4_EXIT), 9) && hero_near(2, XY(M4_EXIT), 9));      /* толпа у стока не должна мешать уходить */ goal_done(0); letterbox(1);
    say(S, "Он целился в тебя. Со стены. Долго. И не выстрелил."); say(V, "Он всегда плохо стрелял."); say(S, "Неправда."); say(V, "Неправда."); victory();
    END
}
static void m4_waves(void) { static const char *const w[8] = {"IIR", "IIRR", "MM", "IIIRR", "IRRM", "HIIR", "SRRI", "HHMM"}; BEGIN(1)
    WAIT(side[SD_E1].foe != 0 && !cine_skip); SLEEP(1100);
    for (ms_var[1] = 0; ms_var[1] < 24; ms_var[1]++) { mission_wave(SD_E1, w[ms_var[1] < 8 ? ms_var[1] : 4 + (ms_var[1] & 3)], XYD(M4_OUT, 0, 1), XY(M4_SQ)); { Unit *h = hero_unit(0); u16 c = h ? h->cell : M4_SQ; squad_go(SD_E1, 90, O_AMOVE, XY(c), 0); }
        SLEEP(1300); }
    END }
static void m4_script(void) { m4_main(); if (!b_result) m4_waves(); }
const Battle b_m4 = {NULL, MAP_M4_W, MAP_M4_H, MAP_M4_B, MUS_CAMP, M4_SQ, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_DOGS), FC_DOGS, FC_DOGS, FC_EMP, K2 | KR(R_HVY), 0, m4_setup, m4_script, "ГОДОВЩИНА", NULL, MAP_M4};
void m4_after(void) {
    pic_show(SC_BETRAY, PF_RAIN | PF_FIRE); mus_play(MUS_LAMENT); say(NARR, "Их взяли на рассвете, в камышах, без единого выстрела: порох отсырел, люди тоже."); say(CH_AGATA, "Двенадцать лет, деточка. Это много. Я со своим прожила сорок — и ничего, не жалуется."); say(V, "Где он?"); say(CH_AGATA, "В тепле. Он честно заработал своё тепло.|А хорошие руки пропадать не должны. Отвезите их в рудники. И дайте в дорогу печенья.");
    say(Z, "Торт жалко."); say(V, "...|Да. Торт жалко.");
}
