/* reel.c — кинохроника «Вестника истины»: пока заставку никто не трогает, игра показывает себя сама.
 * Мир живёт обычными шагами, обе армии ведёт ИИ, камера ищет, где жарче, а панель отдана диктору: say() печатает и листает слова сам. */
#include "mission.h"
#define RING ((const s16 *)A16(RING_OFF))
void (*reel_tick)(void);                                      /* не NULL — идёт хроника: каждый кадр разговора проходит через неё */
u16 say_auto;                                                 /* слова листаются сами через столько кадров; 0 — ждут кнопку */

typedef struct { const char *text; u16 at[4]; const char *base, *army[4], *more[4]; u16 front[4]; u8 h1, h2, sea; u16 worm; u8 cue[4]; } Show;
enum { Q_NONE, Q_WORM, Q_SNAKE, Q_WALLS, Q_SALUTE };          /* что происходит под страницу реплики */
#define AT(x, y) CELL(x, y)
static const Show show[6] = {
    {"У брода прошла встреча соседей. Стороны обменялись мнениями.|Мнений хватило на всех, кто пришёл. И на тех, кто шёл мимо.|Наёмники участвуют в мире добровольно: за деньги.|Мост передан местным жителям. По частям.",
     {SK1_A, SK1_B}, "HMBRST", {"IIIIRRRRMMHSSCCF", "IIIIRRRRMMHHSSCF"}, {"IIRRMSF", "IIRRMHC"}, {AT(31, 14), AT(38, 11)}, HR_VELENA, HR_ZHMYH, 0, 0, {0}},
    {"Открыт купальный сезон. Отдыхающие прибывают организованно, с артиллерией.|Температура воды — восемнадцать градусов. Местами кипит.|Рыба довольна: в этом году кормят до отвала.|Спасательные круги выдают победителям.",
     {SK5_A, SK5_B}, "HMBRDT", {"BBBBBBBFFFF", "BBBBBBFFFF"}, {"BBFF", "BBFF"}, {AT(27, 49), AT(37, 50)}, 9, 9, 1, 0, {0, 0, Q_SNAKE, 0}},
    {"Каганат направил магам делегацию. Делегация верхом и очень воодушевлена.|Маги нейтральны. Поэтому молнии падают на всех одинаково.|Наука не стоит на месте: её выносят. Вместе со стенами.|Библиотека открыта для посетителей. С трёх сторон.",
     {SK3_A, SK3_B}, "HMBRSTT", {"IIIIIRRRMMMMHHSCF", "IIIIIRRRRMHHSSCCF"}, {"IIIMMHF", "IIRRHCS"}, {AT(27, 25), AT(35, 23)}, HR_URGA, 9, 0, 0, {0, 0, Q_WALLS, 0}},
    {"Эльфы и пришлые уточняют границу болота.|Спорят о трёх кочках. На первой уже ничего не растёт, на третьей — никого.|Стороны едины в одном: виновато болото.|Граница уточнена. Болото стало глубже.",
     {SK4_D, SK4_B}, "HMBRST", {"IIIIRRRRRMMMHHCCF", "IIIIIIRRRRMMMHHCF"}, {"IIRRMHF", "IIIRRMC"}, {AT(25, 26), AT(36, 34)}, HR_SELIE, 9, 0, 0, {0}},
    {"Степь голосует за мир. Явка — сто десять процентов.|Голоса считают тут же, по головам.|Опарыш воздержался. Потом передумал и проголосовал за всех.|Наблюдатели нарушений не нашли. Наблюдателей — тоже.",
     {SK2_A, SK2_B}, "HMBRST", {"IIIIIRRRRMMMHHSCF", "IIIIRRRRMMMHHSSCF"}, {"IIRRMMH", "IIRRMHF"}, {AT(23, 34), AT(34, 35)}, HR_URGA, 9, 0, AT(28, 30), {0, 0, Q_WORM, 0}},
    {"Златоглав празднует День единства. На площади — все.|Каждая из четырёх сторон выступает за единство. Своё.|Праздничный салют виден из-за стен. Стен уже не видно.|Единство достигнуто. С кем именно — уточняется.",
     {SK6_A, SK6_B, SK6_C, SK6_D}, "HMBRT", {"IIIRRRMHSCF", "IIIRRMHSC", "IIIIRMMHF", "IIIRRRMHF"}, {"IIRMF", "IIRM", "IIRH", "IIRM"}, {AT(19, 28), AT(29, 29), AT(29, 19), AT(19, 19)}, HR_VELENA, HR_OZRIK, 0, 0, {0, 0, Q_SALUTE, 0}}};
static u8 rn, eye, turn, hold, pg; static u16 rt, pt, best, best_c; static s16 gx, gy;

/* ---------- камера ---------- */
static void look_at(u16 c) { s16 x = cam_x, y = cam_y; cam_center(c); gx = cam_x; gy = cam_y; cam_x = x; cam_y = y; }
static void seek(void) { /* по одному бойцу за кадр: у кого вокруг больше всех дерутся, туда и смотрим */
    const Unit *u, *v, *e = &units[unit_hi]; u16 n = 0;
    if (++eye > unit_hi) { eye = 1; if (best > 2 && !hold) look_at(best_c); best = 0; }
    u = &units[eye]; if (!ALIVE(u) || !(u->atgt | u->target)) return;
    for (v = &units[1]; v <= e; v++) { s16 d; if (!ALIVE(v) || !(v->atgt | v->target)) continue; d = (s16)((v->cell & 63) - (u->cell & 63)); if (d > 8 || d < -8) continue; d = (s16)((v->cell >> 6) - (u->cell >> 6)); if (d > 4 || d < -4) continue; n += v->side == u->side ? 1 : 2; }
    if (n > best) { best = n; best_c = u->cell; }
}
static void glide(void) { s16 dx = (s16)(gx - cam_x), dy = (s16)(gy - cam_y), sx = (s16)(dx >> 5), sy = (s16)(dy >> 5); if (sx > 2) sx = 2; if (sx < -2) sx = -2; if (sy > 2) sy = 2; if (sy < -2) sy = -2; if (dx > 3 && !sx) sx = 1; if (dy > 3 && !sy) sy = 1; if (dx > -4 && dx < 0) sx = 0; if (dy > -4 && dy < 0) sy = 0; cam_x += sx; cam_y += sy; cam_clamp(); }

/* ---------- на словах диктора ---------- */
static u16 crowd(u8 bit, u8 want) { /* самое тесное место свалки на такой почве */
    u16 i, k, c, top = 0, at = 0;
    for (i = 1; i <= unit_hi; i++) { const Unit *u = &units[i]; u16 n = 0; if (!ALIVE(u) || (m_pass[u->cell] & bit) != want || (UTYPE(u)->fl & UF_FLY)) continue; for (k = 0; k < ring_cnt[2]; k++) { c = (u16)(u->cell + RING[k]) & 4095; if (m_unit[c]) n++; } if (n > top) { top = n; at = u->cell; } }
    return at;
}
static u8 near_bld(void) { /* чужое здание, ближайшее к середине кадра */
    u16 i, bd = 999; u8 r = 0; s16 x = (s16)((cam_x + 160) >> 4), y = (s16)((cam_y + FIELD_H / 2) >> 4);
    for (i = 1; i <= bld_hi; i++) { const Bld *b = &blds[i]; u16 d; if (b->state == BS_FREE || b->side == SD_ME || b->side == SD_NEUT) continue; d = (u16)(ABS((s16)b->x + (b->w >> 1) - x) + ABS((s16)b->y + (b->h >> 1) - y)); if (d < bd) { bd = d; r = (u8)i; } }
    return bd < 24 ? r : 0;
}
static void cue(u8 q) { /* pt — сколько кадров страница уже на экране */
    u16 c; u8 b;
    switch (q) {
    case Q_WORM: if (pt == 40 && (c = crowd(PB_SOFT, PB_SOFT)) != 0) { look_at(c); hold = 200; } if (pt == 90) maggot_rise(crowd(PB_SOFT, PB_SOFT)); return;
    case Q_SNAKE: if (pt == 24 && (c = crowd(PB_SHIP, 0)) != 0) { Unit *u; c = (u16)(CX(c) > 32 ? c - 3 : c + 3); u = unit_new(UG_N_SERPENT, SD_WILD, c); look_at(c); hold = 200; if (u) { u->tag = 0; fx_new(UG_FX_SPLASH, u->x >> 4, u->y >> 4, 4, 1); sfx_at(SFX_SPLASH, u->x >> 4, u->y >> 4); shake = 10; } } return;
    case Q_WALLS: if ((pt == 6 || pt == 120) && (b = near_bld()) != 0) { look_at(CELL(blds[b].x + 1, blds[b].y + 1)); hold = 100; } if ((pt == 90 || pt == 190) && (b = near_bld()) != 0) bld_hurt(b, 30000, 0); return;
    case Q_SALUTE: if (pt % 11 == 5) { s16 x = (s16)(cam_x + 24 + rnd_n(272)), y = (s16)(cam_y + 20 + rnd_n(120)); fx_new(UG_FX_BOOM, x, y, 4, 1); if (pt % 22 == 5) sfx_at(SFX_BOOM, x, y); } if (pt % 80 == 60 && (b = near_bld()) != 0) bld_hurt(b, 30000, 0); return;
    default: return;
    }
}

static u16 backstage(u16 a, u16 b) { /* по дороге от фронта к базе — первая клетка за кадром: подмога приходит, а не возникает */
    s16 x = (s16)CX(a), y = (s16)CY(a), tx = (s16)CX(b), ty = (s16)CY(b);
    while (x != tx || y != ty) { s16 px = (s16)(x * 16 - cam_x), py = (s16)(y * 16 - cam_y); if (px < -40 || px > 352 || py < -40 || py > 200) break; x += (s16)(x < tx ? 1 : x > tx ? -1 : 0); y += (s16)(y < ty ? 1 : y > ty ? -1 : 0); }
    return CELL(x, y);
}

/* ---------- показательный бой ---------- */
static u16 grey(u16 c) { return (u16)(((((c >> 1) & 7) * 2 + ((c >> 5) & 7) * 4 + ((c >> 9) & 7)) / 7) * 0x222); }      /* старая плёнка: от краски остаётся яркость */
static void lead(u8 h) { /* герой дерётся умениями по очереди */
    Unit *u = h < NHERO ? hero_unit(h) : NULL; static const u8 far[NHERO][3] = {{6, 4, 4}, {4, 2, 2}, {8, 0, 6}, {7, 0, 4}, {4, 6, 2}, {7, 5, 4}}; u8 k = (u8)(turn++ % 3);
    if (!u || !ALIVE(u) || !far[h][k] || herob[h].cd[k] || u->load < skills[h][k].mana || !scan_from(u->cell, u->side, far[h][k], 0)) return; hero_skill(u, k);
}
static void roll(void) { /* один кадр хроники */
    const Show *s = &show[rn]; u8 i;
    if ((pad_down & (K_A | K_B | K_C | K_START)) || (mouse_down & (MB_L | MB_R | MB_S))) b_result = BR_QUIT;
    if (b_result) { spr_begin(); scene_draw(); frame_end(); return; }
    if (!(rt & 31)) { char b[24]; rail_top(0); rail_tag(0, 5, talk_cap, 3); if ((rt & 32) && !tv_off) { keyed(b, "НАЖМИТЕ ^S", sizeof b); rail_tag(0, (u16)(36 - slen(b)), b, 3); } }
    if (rt == 250) { copy_words(pal_dst, base_pal, 64); pal_fade(60); }                  /* плёнка кончилась: дальше в красках */
    if (rt % 50 == 49) { lead(s->h1); lead(s->h2); }
    if (rt % 160 == 159) for (i = 0; i < 4; i++) { u8 sd = (u8)(i ? SD_E1 + i - 1 : SD_ME); if (s->more[i] && army_of(sd) < 12) { u16 c = backstage(s->front[i], s->at[i]); squad(sd, s->more[i], XY(c), 91); } }
    if (say_page != pg) { pg = say_page; pt = 0; } else pt++;
    if (hold) hold--; if (rt > 40) cue(s->cue[pg & 3]); rt++; seek(); glide(); run_frames(1);
}
static void reel_setup(void) {
    const Show *s = &show[rn]; u16 i; u8 k;
    for (i = 0; i < MCELLS; i++) m_fog[i] = FOG_SEEN + 1;                                  /* оператор видит всё */
    for (k = 0; k < NSIDE; k++) side[k].share = 1;
    for (k = 0; k < 4; k++) if (s->army[k]) {
        u8 sd = (u8)(k ? SD_E1 + k - 1 : SD_ME), q; side[sd].cap = 60; side[sd].ichor = 900; base_put(sd, s->at[k], s->base, NULL); squad(sd, s->army[k], XY(s->front[k]), 91); ai_side(sd, 20, 25, 4); ai_free(sd, s->sea);
        for (q = 0; q < 4; q++) if (q != k && s->army[q]) side[sd].foe |= (u8)(1 << (q ? SD_E1 + q - 1 : SD_ME));
    }
    for (k = 0; k < 2; k++) { u8 h = k ? s->h2 : s->h1; Unit *u; if (h >= NHERO) continue; heroes[h].on = 1; heroes[h].level = 6; u = hero_place(h, s->front[0]); if (u) u->tag = 91; }
    side[SD_WILD].foe = 0x1E; if (s->worm) maggot_put(s->worm); if (rn == 0) { herd(UG_N_SHEEP, 30, 22, 3); herd(UG_N_PEASANT, 37, 21, 3); }
    copy_words(base_pal, pal_dst, 64); for (i = 0; i < 64; i++) if (i != 14) pal_dst[i] = grey(pal_dst[i]);      /* краска 14 — ихор, её ведёт pulse_tick: золотым на плёнке светит он один */
    rt = pt = 0; pg = hold = eye = 0; best = 0; gx = cam_x; gy = cam_y; rail_box(0);
}
static void reel_script(void) { talk_cap = "КИНОХРОНИКА"; say_auto = 330; say(NARR, show[rn].text); say_auto = 0; talk_cap = NULL; if (!b_result) b_result = BR_QUIT; }
#define RB(k, mus, c, e1, e2, e3, p3) {NULL, MAP_##k##_W, MAP_##k##_H, MAP_##k##_B, mus, c, FACS(FC_RL, e1, e2, e3, FC_NEUT), FC_NEUT, FC_RL, p3, 0xFFFFFFFF, 900, reel_setup, reel_script, "КИНОХРОНИКА", NULL, MAP_##k}
static const Battle rb[6] = {
#define FC_RL FC_DOGS
    RB(SK1, MUS_WAR, AT(34, 19), FC_EMP, FC_NEUT, FC_NEUT, FC_EMP), RB(SK5, MUS_BOSS, AT(32, 49), FC_EMP, FC_NEUT, FC_NEUT, FC_EMP),
#undef FC_RL
#define FC_RL FC_HORDE
    RB(SK3, MUS_TRIBAL, AT(31, 24), FC_COLL, FC_NEUT, FC_NEUT, FC_COLL),
#undef FC_RL
#define FC_RL FC_COURT
    RB(SK4, MUS_ALIEN, AT(30, 30), FC_HIVE, FC_NEUT, FC_NEUT, FC_HIVE),
#undef FC_RL
#define FC_RL FC_HORDE
    RB(SK2, MUS_WAR, AT(28, 33), FC_EMP, FC_NEUT, FC_NEUT, FC_EMP),
#undef FC_RL
#define FC_RL FC_DOGS
    RB(SK6, MUS_BOSS, AT(24, 24), FC_EMP, FC_HORDE, FC_COURT, FC_EMP)};
void reel_show(u8 n) { /* шесть боёв по очереди; поход и герои остаются, какими были */
    static const u8 order[6] = {4, 1, 2, 3, 0, 5}; HeroSt keep[NHERO]; rn = order[n % 6]; memcpy(keep, heroes, sizeof keep); memset(heroes, 0, sizeof heroes); fed = 0;
    reel_tick = roll; battle_run(&rb[rn]); reel_tick = NULL; talk_drop(); memcpy(heroes, keep, sizeof keep);
}
