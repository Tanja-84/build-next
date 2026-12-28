/* hero.c — герои игрока, находки на карте, Опарыш. */
#include "hero.h"
#include "script.h"

HeroSt heroes[NHERO]; HeroBt herob[NHERO]; u8 hero_must;
Item items[MAXITEM]; u8 item_story; u8 ingr[12];
static const u8 h_ug[NHERO] = {UG_H_VELENA, UG_H_ZHMYH, UG_H_SELIE, UG_H_OZRIK, UG_H_URGA, UG_H_COUNT};
#define RING ((const s16 *)A16(RING_OFF))

const Skill skills[NHERO][3] = {
    {{"ЗАЛП", "ВСЕМ ПО ПУЛЕ. НИКТО НЕ ОБДЕЛЁН", 35, IC_SK_VOLLEY, 360}, {"ЗА МНОЙ!", "СВОИ БЫСТРЕЕ И ЗЛЕЕ", 30, IC_SK_FOLLOW, 500}, {"ВТОРОЕ ДЫХАНИЕ", "ЛЕЧИТ СВОИХ РЯДОМ", 45, IC_SK_WIND, 700}},
    {{"ГОРЯЧЕЕ БЛЮДО", "КОРМИТ СВОИХ. ВРАГИ ПРИНЮХИВАЮТСЯ", 35, IC_SK_MEAL, 500}, {"ТЕСАК", "ОДИН УДАР. ОБЫЧНО ХВАТАЕТ", 25, IC_SK_CLEAVER, 240}, {"КИПЯТОК", "ОШПАРИТ ВСЕХ ВОКРУГ", 40, IC_SK_BOIL, 420}},
    {{"ДОЖДЬ СТРЕЛ", "ПОГОДА ПОРТИТСЯ У ВРАГА", 40, IC_SK_RAIN, 420}, {"НЕВИДИМОСТЬ", "ПЕРВЫЙ УДАР — ВДВОЕ", 30, IC_SK_HIDE, 600}, {"ПРИЗЫВ", "ЗВЕРИ ЛЕСА ПРИХОДЯТ НА МИНУТУ", 50, IC_SK_SUMMON, 900}},
    {{"МОЛНИЯ", "ЧЕСТНОЕ СЛОВО, МАГИЯ", 35, IC_SK_BOLT, 300}, {"ТУРЕЛЬ", "СОБРАНА ИЗ ТОГО, ЧТО БЫЛО", 45, IC_SK_TURRET, 700}, {"ЩИТ", "СВОИМ — ЧЕТВЕРТЬ УРОНА", 40, IC_SK_SHIELD, 700}},
    {{"БОЕВОЙ РЁВ", "СВОИ В ЯРОСТИ, ЧУЖИЕ В УЖАСЕ", 35, IC_SK_ROAR, 480}, {"ЦЕПИ", "ТЕПЕРЬ ТЫ СТОИШЬ СМИРНО", 30, IC_SK_CHAIN, 320}, {"КРОВАВАЯ ЖАТВА", "ВСЕМ ВОКРУГ. СЕБЕ — ЗДОРОВЬЕ", 45, IC_SK_REAP, 420}},
    {{"ВЫЧИТАНИЕ", "ОТНИМАЕТ ТРЕТЬ ЖИЗНИ", 30, IC_SK_MINUS, 260}, {"СУММА", "ПРИБАВИЛОСЬ ТРОЕ", 50, IC_SK_SUM, 900}, {"НОЛЬ", "ВСЁ ВОКРУГ ОСТАНОВИЛОСЬ", 45, IC_SK_ZERO, 700}}};
const Relic relics[RL_COUNT] = {
    {"", "", 0, 0, 0, 0, 0, 0},
    {"Кольцо Лоренца", "Снято не с пальца. Урон +15%", 15, 0, 0, 0, 0, 0},
    {"Сапоги дезертира", "Проверены бегом. Скорость +25%", 0, 0, 25, 0, 0, 0},
    {"Сердце великана", "Бьётся от обиды. Жизнь +25%", 0, 25, 0, 0, 0, 0},
    {"Линза Озрика", "Видно, где подвох. Дальность +1, урон +5%", 5, 0, 0, 1, 0, 0},
    {"Фляга без дна", "Внутри суп. Мана вдвое быстрее", 0, 0, 0, 0, 1, 0},
    {"Корона мумии", "Пропажи не заметили. Урон и жизнь +10%", 10, 10, 0, 0, 0, 0},
    {"Зуб опарыша", "Размером с лопату. Урон +25%, бег -5%", 25, 0, -5, 0, 0, 0},
    {"Плащ из тени", "Просит не шуметь. Жизнь +8%, бег +12%", 0, 8, 12, 0, 0, 0},
    {"Счастливый грош", "Раны затягиваются сами. Недорого", 0, 0, 0, 0, 0, 1},
    {"Ложка Жмыха", "Убила троих. Урон и жизнь +8%, лечит", 8, 8, 0, 0, 0, 1},
    {"Часы счетовода", "Идут назад. Бег +10%, мана вдвое быстрее", 0, 0, 10, 0, 1, 0},
    {"Печать комиссии", "Скрепит что угодно. Урон +10%, дальность +1", 10, 0, 0, 1, 0, 0},
    {"Жёлудь судьи", "Голосует за вас. Жизнь +15%, лечит", 0, 15, 0, 0, 0, 1},
    {"Пуговица Яна", "Начищена до утра. Жизнь +12%, бег +8%", 0, 12, 8, 0, 0, 0},
    {"Ключ от дома", "Дома нет. Ключ есть. Быстрая мана, лечит", 0, 0, 0, 0, 1, 1}};

static s16 relic_sum(const HeroSt *h, u8 what) { s16 v = 0; u8 i; for (i = 0; i < 2; i++) { const Relic *r = &relics[h->relic[i]]; v += what == 0 ? r->dmg : what == 1 ? r->hp : what == 2 ? r->speed : what == 3 ? r->range : what == 4 ? r->mana : r->regen; } return v; }
s16 hero_maxhp(const Unit *u) { const HeroSt *h = &heroes[u->hero - 1]; s16 b = (s16)UTYPE(u)->hp; b += sdiv(b * (h->level - 1), 12); return (s16)(b + sdiv((b >> 2) * relic_sum(h, 1), 25)); }
u8 hero_dmg(const Unit *u) { const HeroSt *h = &heroes[u->hero - 1]; u16 d = UTYPE(u)->dmg; d += (u16)(d * (h->level - 1)) / 12; d += (u16)(d * (u16)relic_sum(h, 0)) / 100; return (u8)(d > 250 ? 250 : d); }
u16 hero_speed(const Unit *u) { u16 s = UTYPE(u)->speed; return (u16)(s + (s16)(s * relic_sum(&heroes[u->hero - 1], 2)) / 100); }
u8 hero_range(const Unit *u, u8 r) { return r > 1 ? (u8)(r + relic_sum(&heroes[u->hero - 1], 3)) : r; }
u16 hero_need(u8 l) { return (u16)(60 + l * 70); }

Unit *hero_place(u8 h, u16 c) {
    Unit *u = unit_new(h_ug[h], SD_ME, c);
    if (!u) return NULL;
    if (!heroes[h].level) heroes[h].level = 1;
    heroes[h].on = 1; u->hero = (u8)(h + 1); unit_stats(u); u->hp = u->maxhp; u->load = 60; herob[h].unit = (u8)unit_id(u); herob[h].dead = 0; return u;
}
void hero_xp(Unit *u, u16 x) {
    HeroSt *h = &heroes[u->hero - 1];
    if (h->level >= 10) return;
    h->xp += side[SD_ME].b_fl & BFL_XP ? x * 2 : x;
    while (h->level < 10 && h->xp >= hero_need(h->level)) {
        h->xp -= hero_need(h->level); h->level++; unit_stats(u); u->hp = u->maxhp;
        fx_new(UG_FX_RING, u->x >> 4, u->y >> 4, 5, 2); sfx(SFX_LEVEL); msg_at("НОВЫЙ УРОВЕНЬ", u->cell); panel_refresh();
    }
}
/* Без кого нельзя, того не бросают: упавший герой лежит и ждёт своих. Успеют подойти — встанет. */
u8 hero_alone;
static const char *const lies[NHERO] = {"ВЕЛЕНА УПАЛА! ПОДНИМИТЕ ЕЁ!", "ЖМЫХ УПАЛ! ПОДНИМИТЕ ЕГО!", "СЭЛИЕ УПАЛА! ПОДНИМИТЕ ЕЁ!", "ОЗРИК УПАЛ! ПОДНИМИТЕ ЕГО!", "УРГА УПАЛА! ПОДНИМИТЕ ЕЁ!", "СЧЕТОВОД УПАЛ! ПОМОГИТЕ!"},
                         *const rose[NHERO] = {"ВЕЛЕНА ВСТАЛА", "ЖМЫХ ВСТАЛ", "СЭЛИЕ ВСТАЛА", "ОЗРИК ВСТАЛ", "УРГА ВСТАЛА", "СЧЕТОВОД ВСТАЛ"};
#define DOWN_T (30 * 60)
#define HELP_T 120
int hero_fall(Unit *u) {
    u8 h = (u8)(u->hero - 1); HeroBt *b = &herob[h];
    if (!(hero_must & (1 << h)) || hero_alone || b_result || b->falls >= 3 - difficulty) return 0;
    b->falls++; b->down = DOWN_T; b->help = 0; b->cry = 1; u->hp = 1; u->buff = BF_HIDE | BF_STUN; u->buft = 255; u->flash = 0; u->reload = 0;
    u->target = u->atgt = 0; u->order = O_NONE; u->pwait = 0; u->pn = u->pi = 0; if (u->act == ACT_SWING) { u->act = ACT_STAND; u->timer = 0; } u->frame = 0x40;
    target_clear((u8)unit_id(u)); msg_at(lies[h], u->cell); sfx(SFX_ALARM); shake = 8; panel_refresh(); return 1;
}
static void lie(HeroBt *b, Unit *u, u8 h) { /* раз в 8 кадров */
    u16 i, q; u8 near = 0; s16 full = (s16)(u->maxhp / 3);
    for (i = 1; i < ring_cnt[1]; i++) { q = (u16)(u->cell + RING[i]); if (q < MCELLS && m_unit[q]) { const Unit *v = &units[m_unit[q]]; if (v->side == SD_ME || v->side == SD_ALLY) near = 1; } }
    if (u->hp > 1 + (s16)(((s32)full * b->help) / HELP_T)) b->help = HELP_T;                      /* кто-то вылечил — встаёт сразу */
    if (near) { if (b->help < HELP_T) b->help += 8; } else if (b->help) b->help -= 4;
    if (b->help >= HELP_T) { b->down = 0; b->cry = 0; u->buff = 0; u->buft = 0; u->frame = 0; u->hp = full; fx_new(UG_FX_RING, u->x >> 4, u->y >> 4, 5, 2); sfx(SFX_LEVEL); msg_at(rose[h], u->cell); panel_refresh(); return; }
    b->down -= 8; u->buft = 255; u->frame = 0x40; u->hp = 1 + (s16)(((s32)full * b->help) / HELP_T);
    if (b->down <= 0) { b->down = 0; b->falls = 9; u->buff = 0; u->buft = 0; u->frame = 0; unit_kill(u, 0); return; }
    if (!(b->down & 63)) fx_new(UG_FX_RING, u->x >> 4, u->y >> 4, 5, 2);
    if (b->down % 480 == 0) { msg_at(lies[h], u->cell); sfx(SFX_ALARM); }
}
void hero_down(Unit *u) {
    u8 h = (u8)(u->hero - 1);
    herob[h].unit = 0; herob[h].dead = 1; herob[h].revive = 45 * 60;
    msg_at("ГЕРОЙ ПАЛ", u->cell); sfx(SFX_ALARM);
    if (hero_must & (1 << h)) {
        static const char *const fell[NHERO] = {"Велена не встала.", "Суп остался на огне.", "Лес забрал своё обратно.", "Озрик всё-таки не врал.", "Дороже её уже не продать.", "Счёт закрыт."}; defeat(fell[h]); }
}
void heroes_reset(void) { memset(herob, 0, sizeof herob); memset(items, 0, sizeof items); hero_must = 0; hero_alone = 0; item_story = 0; }
void heroes_tick(void) {
    u8 h = (u8)(b_frame & 7), k;
    if (h >= NHERO) return;
    { HeroBt *b = &herob[h];
      { u16 q = side[SD_ME].b_fl & BFL_COOL ? 14 : 8; for (k = 0; k < 3; k++) b->cd[k] = b->cd[k] > q ? b->cd[k] - q : 0; }
      if (b->unit) {
          Unit *u = &units[b->unit]; const HeroSt *s = &heroes[h]; s16 g = relic_sum(s, 5); if (b->down) { lie(b, u, h); return; }
          if (!(b_frame & 0x18) && u->load < 100) u->load += (u8)(1 + relic_sum(s, 4) + ((side[SD_ME].b_fl & BFL_MANA) != 0));
          if (u->load > 100) u->load = 100;
          if ((hero_must & (1 << h)) && u->hp < u->maxhp / 4) { if (!b->cry) { static const char *const hurt[NHERO] = {"ВЕЛЕНА ЕДВА СТОИТ!", "ЖМЫХА ДОБИВАЮТ!", "СЭЛИЕ РАНЕНА!", "ОЗРИК РАНЕН!", "УРГА РАНЕНА!", "СЧЕТОВОД ТРЕСНУЛ!"}; b->cry = 1; msg_at(hurt[h], u->cell); sfx(SFX_ALARM); } } else if (u->hp > u->maxhp / 2) b->cry = 0;
          if (!(b_frame & 0x38) && u->hp < u->maxhp) { u->hp += 1 + g * 2 + (u->atgt || u->target ? 0 : 3);     /* вне боя герой отдышится сам */ if (u->hp > u->maxhp) u->hp = u->maxhp; }
      } else if (b->dead) {
          b->revive = b->revive > 8 ? b->revive - 8 : 0;
          if (!b->revive) { u16 q = bld_near(0, SD_ME, BT_HQ); if (q) { u16 c = CELL(blds[q].x + 1, blds[q].y + blds[q].h); if (hero_place(h, c)) { fx_cell(UG_FX_RING, c, 5); sfx(SFX_READY); msg_at("ГЕРОЙ ВЕРНУЛСЯ", c); panel_refresh(); } } else b->revive = 60; }
      } }
}
int hero_think(Unit *u) { (void)u; return 0; }

/* ---------- умения ---------- */
static u8 foe_near(const Unit *u, u8 r) { u8 t = u->target ? u->target : u->atgt; if (t && t < TB && target_cell(t, u->cell) != 0xFFFF && dist_cells(target_cell(t, u->cell), u->cell) <= r) return t; return scan_from(u->cell, u->side, r, 1); }
static u16 each(u16 c, u8 r, u16 i) { u16 q = (u16)(c + RING[i]); (void)r; return q < MCELLS ? q : 0; }
int hero_skill(Unit *u, u8 k) {
    u8 h = (u8)(u->hero - 1), lv, t, id = (u8)unit_id(u); const Skill *s; u16 i, n = 0, q; s16 px = u->x >> 4, py = u->y >> 4;
    if (!u->hero || !ALIVE(u) || u->act == ACT_SWING) return 0;
    if (u->buff & BF_STUN) { sfx(SFX_DENY); return 0; }
    s = &skills[h][k]; lv = heroes[h].level;
    if (herob[h].cd[k]) { msg("ЕЩЁ НЕ ГОТОВО"); sfx(SFX_DENY); return 0; }
    if (u->load < s->mana) { msg("НЕ ХВАТАЕТ МАНЫ"); sfx(SFX_DENY); return 0; }
    switch (h * 3 + k) {
    case 0: /* залп */
        for (i = 0; i < ring_cnt[6] && n < 6; i++) if ((q = each(u->cell, 6, i)) && m_unit[q] && FOES(u->side, units[m_unit[q]].side)) { shot_new(PJ_SHOT, px, (s16)(py - 6), m_unit[q], q, (s16)(16 + lv * 4), W_SHELL, u->side, id, 0); n++; }
        if (!n) goto none;
        break;
    case 1: case 12: /* за мной / боевой рёв */
        for (i = 0; i < ring_cnt[4]; i++) if ((q = each(u->cell, 4, i)) && m_unit[q]) { Unit *v = &units[m_unit[q]]; if (v->side == u->side || v->side == SD_ALLY) { v->buff |= BF_RAGE; v->buft = (u8)(180 + lv * 7); } else if (h == HR_URGA && FOES(u->side, v->side)) { v->buff |= BF_CURSE; v->buft = 150; if (v->vis) fx_new(UG_FX_CURSE, v->x >> 4, (s16)(v->y >> 4), 7, 2); } }
        sfx(h ? SFX_ROAR : SFX_HORN); break;
    case 2: case 3: /* второе дыхание / горячее блюдо */
        for (i = 0; i < ring_cnt[4]; i++) if ((q = each(u->cell, 4, i)) && m_unit[q]) { Unit *v = &units[m_unit[q]]; if (v->side == u->side || v->side == SD_ALLY) { v->hp += (s16)(35 + lv * 9); if (v->hp > v->maxhp) v->hp = v->maxhp; fx_new(UG_FX_HEAL, v->x >> 4, v->y >> 4, 6, 2); } else if (h && FOES(u->side, v->side) && !v->hero) { v->buff |= BF_STUN; v->buft = 60; } }
        sfx(SFX_HEAL); break;
    case 4: t = foe_near(u, 2); if (!t) goto none; hit_target(t, (s16)(70 + lv * 14), id); u->dir = dir_to((s16)CX(target_cell(t, u->cell)) - (s16)CX(u->cell), (s16)CY(target_cell(t, u->cell)) - (s16)CY(u->cell)); sfx(SFX_CLUB); shake = 6; break;
    case 5: splash(u->cell, 2, (s16)(28 + lv * 6), W_FIRE, u->side, id); for (i = 0; i < ring_cnt[2]; i++) if ((q = each(u->cell, 2, i)) && m_unit[q] && FOES(u->side, units[m_unit[q]].side)) { units[m_unit[q]].buff |= BF_BURN; units[m_unit[q]].buft = 120; } for (i = 0; i < 6; i++) fx_new(UG_FX_PUFF, (s16)(px + dir_x[i] * 20), (s16)(py + dir_y[i] * 16), 6, 1); sfx(SFX_FIRE); break;
    case 6: t = foe_near(u, 8); if (!t) goto none; q = target_cell(t, u->cell); for (i = 0; i < 9; i++) { u16 c = (u16)(q + RING[rnd_n(ring_cnt[2])]) & 4095; shot_new(PJ_ARROW, (s16)(CX(c) * 16 + 30), (s16)(CY(c) * 16 - 70 - i * 9), m_unit[c] && FOES(u->side, units[m_unit[c]].side) ? m_unit[c] : 0, c, (s16)(16 + lv * 4), W_ARROW, u->side, id, 0); } break;
    case 7: u->buff |= BF_HIDE; u->buft = 250; target_clear(id); fx_new(UG_FX_PUFF, px, py, 5, 1); sfx(SFX_MAGIC); break;
    case 8: for (i = 0; i < 2 + (lv > 4); i++) { Unit *v = unit_new((u8)(i == 2 ? UG_N_BEAR : UG_N_WOLF), u->side, free_near(u->cell, PB_FOOT, 4)); if (v) { v->buff = BF_TEMP; v->tag = 200; v->timer = 0; fx_new(UG_FX_SPORE, v->x >> 4, v->y >> 4, 5, 1); v->order = O_FOLLOW; v->target = id; v->order = O_NONE; v->home = v->cell; n++; } } if (!n) goto none; sfx(SFX_WOLF); break;
    case 9: /* цепная молния */
        t = foe_near(u, 7); if (!t) goto none; q = target_cell(t, u->cell); shot_new(PJ_ZAP, px, (s16)(py - 10), t, q, (s16)(34 + lv * 7), W_MAGIC, u->side, id, 0);
        for (i = 1; i < ring_cnt[3] && n < 3; i++) { u16 c = each(q, 3, i); if (c && m_unit[c] && m_unit[c] != t && FOES(u->side, units[m_unit[c]].side)) { shot_new(PJ_ZAP, (s16)(CX(q) * 16 + 8), (s16)(CY(q) * 16), m_unit[c], c, (s16)(22 + lv * 5), W_MAGIC, u->side, id, 0); n++; } }
        break;
    case 10: for (i = 1; i < ring_cnt[3]; i++) if ((q = each(u->cell, 3, i)) && bld_can(u->side, BT_TOWER, CX(q), CY(q))) { Bld *b = bld_new(BT_TOWER, u->side, CX(q), CY(q), 1); if (b) { b->tag = 77; fx_cell(UG_FX_PUFF, q, 5); n = 1; } break; } if (!n) goto none; sfx(SFX_PLACE); break;
    case 11: for (i = 0; i < ring_cnt[4]; i++) if ((q = each(u->cell, 4, i)) && m_unit[q]) { Unit *v = &units[m_unit[q]]; if (v->side == u->side) { v->buff |= BF_SHIELD; v->buft = (u8)(180 + lv * 7); } } sfx(SFX_MAGIC); break;
    case 13: t = foe_near(u, 6); if (!t || t >= TB) goto none; units[t].buff |= BF_ROOT | BF_CURSE; units[t].buft = 200; hit_target(t, (s16)(30 + lv * 6), id); if (ALIVE(&units[t])) fx_new(UG_FX_ROOTS, units[t].x >> 4, units[t].y >> 4, 14, 2); sfx(SFX_CLUB); break;
    case 14: { s16 got = 0; for (i = 1; i < ring_cnt[2]; i++) if ((q = each(u->cell, 2, i)) && m_unit[q] && FOES(u->side, units[m_unit[q]].side)) { s16 d = (s16)(30 + lv * 7); hit_target(m_unit[q], d, id); fx_cell(UG_FX_BLOOD, q, 4); got += d >> 1; } if (!got) goto none; u->hp += got; if (u->hp > u->maxhp) u->hp = u->maxhp; sfx(SFX_SWORD); break; }
    case 15: t = foe_near(u, 7); if (!t) goto none; if (t < TB) hit_target(t, (s16)(units[t].hp / 3 + 10 + lv * 3), id); else hit_target(t, (s16)(60 + lv * 10), id); q = target_cell(t, u->cell); if (q != 0xFFFF) fx_cell(UG_FX_CURSE, q, 6); sfx(SFX_MIND); break;
    case 16: for (i = 0; i < 3; i++) { Unit *v = unit_new(UG_HIVE_INF, u->side, free_near(u->cell, PB_FOOT, 4)); if (v) { v->buff = BF_TEMP; v->tag = 200; fx_new(UG_FX_SPARK, v->x >> 4, v->y >> 4, 5, 1); n++; } } if (!n) goto none; sfx(SFX_MIND); break;
    case 17: for (i = 1; i < ring_cnt[4]; i++) if ((q = each(u->cell, 4, i)) && m_unit[q] && FOES(u->side, units[m_unit[q]].side)) { units[m_unit[q]].buff |= BF_STUN; units[m_unit[q]].buft = (u8)(120 + lv * 10); } sfx(SFX_MIND); break;
    }
    if ((h * 3 + k) != 0 && (h * 3 + k) != 4) fx_new(UG_FX_RING, px, py, 4, 1);
    u->load -= s->mana; herob[h].cd[k] = s->cd; if (u->act == ACT_STAND) { u->act = ACT_SWING; u->timer = 7; } /* на ходу шаг не рвём: иначе в клетке останется призрак */ msg(s->name); return 1;
none:
    msg("НЕКОГО"); sfx(SFX_DENY); return 0;
}

/* ---------- находки ---------- */
int relic_give(u8 r) { u8 h, k; for (k = 0; k < 2; k++) for (h = 0; h < NHERO; h++) if (heroes[h].on && !heroes[h].relic[k]) { heroes[h].relic[k] = r; if (herob[h].unit) unit_stats(&units[herob[h].unit]); return 1; } return 0; }
void item_put(u16 c, u8 kind, u8 arg) { u16 i; for (i = 0; i < MAXITEM; i++) if (!items[i].kind) { items[i].cell = c; items[i].kind = kind; items[i].arg = arg; return; } }
const char *const ingr_caps[12] = {"ГЛАЗ ТРОЛЛЯ", "ВОЛЧИЙ КЛЫК", "СГУСТОК ИХОРА", "ГРИБ-ХОХОТУН", "ПЕРО ГРИФОНА", "СОЛЬ МОРЯ", "ЖЕЛЕЗНАЯ СТРУЖКА", "СЛЕЗА ЭЛЬФА", "ОПАРЫШЕВО САЛО", "ЗВЁЗДНАЯ ПЫЛЬ", "КОСТЬ БОГА", "БАБУШКИНО ПЕЧЕНЬЕ"};
void pickup(Unit *u) {
    u16 i;
    for (i = 0; i < MAXITEM; i++) if (items[i].kind && items[i].cell == u->cell) {
        Item *t = &items[i]; u8 k = t->kind;
        if (u->side != SD_ME) return;                            /* поднимает любой свой: солдат, вставший на находку, не должен её запирать */
        t->kind = IT_NONE; sfx(SFX_PICK); fx_new(UG_FX_SPARK, u->x >> 4, u->y >> 4, 5, 1);
        switch (k) {
        case IT_ICHOR: side[SD_ME].ichor += t->arg * 10; msg("НАЙДЕН ИХОР"); break;
        case IT_HEAL: { u16 q; for (q = 0; q < ring_cnt[4]; q++) { u16 c = (u16)(u->cell + RING[q]); if (c < MCELLS && m_unit[c] && units[m_unit[c]].side == SD_ME) { units[m_unit[c]].hp = units[m_unit[c]].maxhp; fx_cell(UG_FX_HEAL, c, 6); } } msg("ПОХЛЁБКА! ВСЕ СЫТЫ"); break; }
        case IT_RELIC: if (relic_give(t->arg)) msg(relics[t->arg].name); else { side[SD_ME].ichor += 300; msg("ПРОДАНО ЗА 300"); } break;
        case IT_MAP: { u16 c; for (c = 0; c < MCELLS; c++) m_fog[c] |= FOG_SEEN; map_redraw(); msg("КАРТА МЕСТНОСТИ"); break; }
        case IT_FOOD: if (ingr[t->arg] < 9) ingr[t->arg]++; msg(ingr_caps[t->arg]); break;
        case IT_MEN: { u8 n; for (n = 0; n < t->arg; n++) unit_new((u8)(side[SD_ME].fac * 9 + (n % 3 == 2 ? R_RNG : R_INF)), SD_ME, u->cell); msg("К ВАМ ПРИСОЕДИНИЛИСЬ"); break; }
        case IT_STORY: item_story = t->arg; break;
        }
        return;
    }
}

/* ---------- Опарыш ---------- */
u8 maggot_on; static u16 mg_noise, mg_cell; static u8 mg_unit;
void maggot_put(u16 c) { Unit *u = unit_new(UG_N_MAGGOT, SD_WILD, c); maggot_on = u != NULL; if (u) { u->frame = 0; u->sight = 0; mg_unit = (u8)unit_id(u); } mg_noise = 0; }
static void rise(Unit *u, u16 c) { near_due = 0; u->order = 1; u->timer = 0; u->cell = u->next = c; u->x = (s16)(CX(c) * 256 + 128); u->y = (s16)(CY(c) * 256 + 128); sfx_at(SFX_MAGGOT, u->x >> 4, u->y >> 4); if (VISIBLE(c)) shake = 20; }
void maggot_rise(u16 c) { if (maggot_on && c && !units[mg_unit].order) { units[mg_unit].vis = 1; rise(&units[mg_unit], c); } }      /* вылезти здесь и сейчас: по знаку диктора */
void maggot_noise(u16 c) { if (maggot_on) { mg_noise += 6; if (mg_noise > 1200) mg_noise = 1200; if (!(rnd() & 3)) mg_cell = c; } }
void maggot_tick(Unit *u) {
    /* order: 0 рыщет, 1 всплывает, 2 жуёт, 3 уходит */
    s16 tx, ty, dx, dy; u16 c;
    if (u->order == 0) {
        u->frame = 0;
        if (mg_noise) mg_noise--;
        if (mg_noise < 60) { if (!(u->tick & 127)) { c = (u16)(u->cell + dir_off[rnd() & 7] * 3) & 4095; if (m_pass[c] & PB_SOFT) u->goal = c; } }
        else if (mg_cell && (m_pass[mg_cell] & PB_SOFT)) u->goal = mg_cell;
        tx = (s16)(CX(u->goal) * 256 + 128); ty = (s16)(CY(u->goal) * 256 + 128); dx = tx - u->x; dy = ty - u->y;
        if (ABS(dx) + ABS(dy) > 40) {
            u8 d = dir_to(dx, dy); s16 sp = mg_noise > 200 ? 15 : 9; u16 n;
            u->x += (s16)(dir_x[d] * sp); u->y += (s16)(dir_y[d] * sp); n = CELL((u->x >> 8) & 63, (u->y >> 8) & 63);
            if (!(m_pass[n] & PB_SOFT)) { u->x -= (s16)(dir_x[d] * sp); u->y -= (s16)(dir_y[d] * sp); u->goal = u->cell; mg_noise >>= 1; } else u->cell = u->next = n;
            u->vis = VISIBLE(u->cell) != 0;
            if (!(u->tick & 15) && VISIBLE(u->cell)) { fx_new(UG_FX_MOUND, u->x >> 4, u->y >> 4, 10, 2); if (!(u->tick & 63)) sfx_at(SFX_MAGGOT, u->x >> 4, u->y >> 4); }
        }
        if (!(u->tick & 7) && mg_noise > 60) { /* добыча рядом? */
            u16 i; for (i = 0; i < ring_cnt[1]; i++) { c = (u16)(u->cell + RING[i]) & 4095; if (m_unit[c] && (m_pass[c] & PB_SOFT) && units[m_unit[c]].act != ACT_INSIDE) { rise(u, c); if (VISIBLE(c)) msg_at("ОПАРЫШ!", c); break; } }
        }
    } else if (u->order == 1) { u->timer++; u->frame = (u8)(1 + (u->timer >> 3)); if (u->timer >= 31) { u->order = 2; u->timer = 0; } }
    else if (u->order == 2) {
        u->frame = (u8)(5 + ((u->timer >> 3) & 1)); u->timer++;
        if (u->timer == 8 || u->timer == 24) { u16 i; for (i = 0; i < ring_cnt[1]; i++) { c = (u16)(u->cell + RING[i]) & 4095; if (m_unit[c]) { Unit *v = &units[m_unit[c]]; if (i == 0 || !(rnd() & 1)) { if (v->hero) unit_hurt(v, 90, 0); else unit_hurt(v, 400, 0); } } } sfx_at(SFX_BITE, u->x >> 4, u->y >> 4); }
        if (u->timer >= 44) { u->order = 3; u->timer = 0; }
    } else { u->timer++; u->frame = (u8)(4 - (u->timer >> 3)); if (u->timer >= 31) { u->order = 0; u->frame = 0; u->timer = 0; mg_noise = 0; u->goal = u->cell; } }
}
