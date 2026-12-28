/* parade.c — финал: главная площадь, под марш проходят шесть армий, потом звери, потом на поклон выходят все, кого мы любили и нет.
 * Сцена та же, что в бою, но бойцы здесь — куклы: мир за них не думает, ноги им переставляет часовой механизм ниже.
 * Часы у парада — сам оркестр (mus_pos): страница диктора — ровно два такта, шаг — ровно восьмая. Нажали A — спешат все сразу: и строй, и трубы. START — домой. */
#include "mission.h"
#include "snd.h"
#include "ui.h"
u8 puppets, pup_t;
#define PAGE 256
#define LEAD 100                                              /* отряд выходит чуть раньше своих слов */
#define X0 104                                                /* левый край кадра на карте */
#define Y0 48
enum { SCENE_MARCH, SCENE_BOWS, SCENE_FEAST };
typedef struct { const char *text, *form; } Troop;
/* строй: столбцы от головы к хвосту; C лекарь, I пехота, R стрелки, M конница, H тяжёлые, S орудие, Q телега; летуны добавляются сами */
static const Troop troop[6] = {
    {"Первыми идут «Ржавые Псы». Наёмники. Сегодня — бесплатно, и это видно по лицам.|Знамя сшито из штанов прежнего знаменосца. Сам он идёт в середине строя. Так приличнее.", "C III III RRR MM HH S Q"},
    {"Миротворческий корпус Империи. Девятнадцать миротворческих операций сразу. Сегодня — двадцатая.|Равнение на трибуну! Список того, чего они не видели, едет следом, на отдельной телеге.", "C III III RRR MM HH S Q"},
    {"Каганат Рёбер. Перед парадом их покормили. Это было условие.|Под скрипку они плачут, поэтому оркестр сегодня духовой.", "C III III RR MM MM H S Q"},
    {"Двор Неувядающих. Средний возраст бойца — семьсот лет, стаж тот же.|Древень вышел из леса на парад ещё весной. Успел.", "C III RRR RRR MM MM S Q H"},
    {"Коллегиум магов. Гомункулы шагают в ногу. Нога у них общая: серийная.|Девиз Коллегиума — «Мы предупреждали». О катушке предупреждали тоже.", "CC III III RR MM HH S Q"},
    {"Пришлые. Упали шестьдесят лет назад, извинились и платят налоги.|Тарелка идёт низко: за высоту берут пошлину.", "C III III RRR MM HH S Q"}};
static const char ships_text[] = "Корабли просили передать привет: на площадь им не заплыть.";
static const char zoo_text[] = "Местные жители. Воевали за обе стороны, кормились с обеих. Впереди — овца. Не трогать: она помнит осаду.|Безмолвные идут молча. Курица ни в чём не участвует: она просто переходит дорогу.";
#define NZOO 11
static const u8 zoo[NZOO + 1] = {UG_N_SHEEP, UG_N_COW, UG_N_DEER, UG_N_BOAR, UG_N_BEAR, UG_N_WOLF, UG_N_CROW, UG_N_SPIDER, UG_N_ZOMBIE, UG_N_BLOAT, UG_N_DRAGON, UG_N_CHICKEN};
static const s16 zoo_dx[NZOO] = {0, 34, 72, 106, 140, 176, 150, 210, 240, 272, 250};
static const u8 zoo_y[NZOO] = {112, 96, 126, 98, 114, 128, 100, 112, 94, 124, 104};
static const u8 lane[3] = {94, 112, 130}, face_ord[8] = {6, 1, 2, 3, 4, 5, 0, 7};
/* кто выходит, чьей краской и на какое место (точки кадра); в середине — место капитана и дочери; vo — свой голос, 0 — молчит */
typedef struct { u8 ug, ch, sd, vo; s16 px; const char *text; } Bow;
static const Bow bow[12] = {
    {UG_H_AGATA, CH_AGATA, SD_ALLY, 0, 273, "Спасибо всем, кто пришёл. Списки у меня."},
    {UG_H_AELVIN, CH_AELVIN, SD_E1, 0, 225, "Вина не предлагаю. В прошлый раз вышло неловко."},
    {UG_H_GROB, CH_GROB, SD_ME, 0, 249, "Девять мужей — в первом ряду. Не вставайте, мальчики: вы в банках."},
    {UG_H_MUTE, CH_MUTE, SD_E1, 0, 24, "(Ладонь к груди. Ладонь к земле.)"},
    {UG_H_COUNT, CH_COUNT, SD_ME, 6 + HR_COUNT, 48, "Двенадцать. Это не удары. Это те, кто вышел на поклон."},
    {UG_H_URGA, CH_URGA, SD_ME, 6 + HR_URGA, 72, "Четвёртый раз не продамся. Но вы торгуйтесь: приятно."},
    {UG_H_OZRIK, CH_OZRIK, SD_ME, 6 + HR_OZRIK, 96, "Сорок лет спичек и зеркал. Лучший фокус — сейчас: все уйдут домой живыми."},
    {UG_H_SELIE, CH_SELIE, SD_ME, 6 + HR_SELIE, 201, "Триста лет меня стерегли. Похлопать догадались только вы."},
    {UG_H_ZHMYH, CH_ZHMYH, SD_ME, 6 + HR_ZHMYH, 120, "Кланяйтесь быстрее. Стынет."},
    {UG_H_LORENZ, CH_LORENZ, SD_ALLY, 0, 297, NULL},
    {UG_H_VELENA, CH_VELENA, SD_ME, 6 + HR_VELENA, 149, "Рота, вольно. Жизнь — грош. Ваши — дороже."},
    {UG_H_MIRA, CH_MIRA, SD_ME, 0, 172, "А можно ещё раз? Только чтобы сразу помирились."}};

#define NCROWD 22
#define ACT_A (NCROWD + 1)                                    /* куклы: публика, потом два места под отряды, чередой */
#define ACT_N 22
#define BOW_A (ACT_A + ACT_N)                                 /* на поклон выходят на второе место: на первом ещё идут звери */
#define MAGGOT (BOW_A + 12)
#define HEN (BOW_A + 13)
static u16 clk, due_at, act_t[2], show_t, hen_t; static u8 scene, pages, hot, act_n[2], act_on[2], shown, nbow, boom, halt, own_clk; static s8 hen_dir;
static u8 fw_t; static s16 fw_x, fw_y;                         /* салют */
static u8 roll_n, roll_fac; static const u8 *roll_list; static u16 roll_t, roll_len;      /* кого показывать на портрете */
static Fx *flag[2]; static u8 bearer[2];

static Unit *doll(u16 i, u8 type, u8 sd, s16 px, s16 py, u8 dir, u8 act) {
    Unit *u = &units[i]; memset(u, 0, sizeof *u); near_due = 0; u->type = type; u->side = sd; u->act = act; u->dir = dir; u->slot = 255; u->vis = 1; u->hp = u->maxhp = 1; u->tick = (u8)(i * 7);
    u->goal = (u16)px; u->home = (u16)py; u->x = (s16)((X0 + px) << 4); u->y = (s16)((Y0 + py) << 4); u->cell = u->next = CELL(X0 >> 4, (Y0 + py) >> 4); if (i > unit_hi) unit_hi = i; return u;
}
static void place(Unit *u, s16 px16, s16 py) { /* px16 — место в кадре, в шестнадцатых точки */
    s16 c; u->x = (s16)(X0 * 16 + px16); u->y = (s16)((Y0 + py) << 4); c = (s16)(u->x >> 8); u->cell = CELL(c < 0 ? 0 : c > 33 ? 33 : c, (Y0 + py) >> 4);
}
static void ramp(u16 line, u8 fac) { u16 i; for (i = 0; i < 3; i++) pal_dst[line * 16 + 11 + i] = pal_cur[line * 16 + 11 + i] = team_ramp[fac][i]; pal_dirty = 1; }
static s16 sx(const Unit *u) { return (s16)((u->x >> 4) - X0); }

/* ---------- отряды ---------- */
static void troop_in(u8 k) { /* отряд k занимает своё место за кадром; краска линии 2 или 3 — его */
    static const char role[] = "QIRMHSCF"; static const u8 step[8] = {44, 20, 20, 32, 32, 38, 26, 0}; const char *s = troop[k].form; u8 a = k & 1, n = 0, r, w = 0, col; s16 dx = 0; u16 i, id = (u16)(ACT_A + a * ACT_N);
    for (i = 0; i < ACT_N; i++) units[id + i].act = ACT_FREE;
    ramp(a ? 3 : 2, k); bearer[a] = 0;
    while (*s) {
        const char *e = s; col = 0; while (*e && *e != ' ') { e++; col++; }
        for (r = 0; role[r] != *s; r++) {}
        dx += (s16)((w + step[r]) >> 1); w = step[r]; if (col == 3 && !bearer[a]) bearer[a] = (u8)(id + n);      /* знамя — у крайнего к трибуне: над головами его видно всей площади */
        for (i = 0; i < col; i++) doll((u16)(id + n++), (u8)(k * 9 + r), a ? SD_E1 : SD_ME, dx, col == 3 ? lane[i] : col == 2 ? (i ? 124 : 100) : 112, 2, ACT_STEP);
        s = *e ? e + 1 : e;
    }
    for (i = 0; i < 2; i++) doll((u16)(id + n++), (u8)(k * 9 + 7), a ? SD_E1 : SD_ME, (s16)(70 + i * 90), i ? 84 : 122, 2, ACT_STEP);
    act_n[a] = n; act_t[a] = clk; act_on[a] = 1; if (flag[a]) flag[a]->loops = 0;
    flag[a] = fx_new(UG_FX_FLAG, 0, 0, 5, 255); flag[a]->pal = a ? 3 : 2; bark_of(k, k == FC_DOGS ? 0 : 2);
}
static void zoo_in(void) {
    u8 i; for (i = 0; i < ACT_N; i++) units[ACT_A + i].act = ACT_FREE;
    for (i = 0; i < NZOO; i++) doll((u16)(ACT_A + i), zoo[i], SD_NEUT, zoo_dx[i], zoo_y[i], 2, ACT_STEP);
    act_n[0] = NZOO; act_t[0] = clk; act_on[0] = 1; bearer[0] = 0; sfx(SFX_SHEEP);
}
static void hen_go(s16 px, s8 d) { doll(HEN, UG_N_CHICKEN, SD_NEUT, px, d > 0 ? 72 : 150, d > 0 ? 4 : 0, ACT_STEP); hen_dir = d; hen_t = 0; }
static void hen_tick(void) { /* полдороги, остановка, взгляд налево, взгляд направо, ещё полдороги */
    Unit *u = &units[HEN]; s16 y; if (!hen_dir || u->act == ACT_FREE) return;
    y = (s16)((u->y >> 4) - Y0); hen_t++;
    if (hen_t >= 76 && hen_t < 140) { u->act = ACT_STAND; u->dir = hen_t < 96 ? 6 : hen_t < 120 ? 2 : hen_dir > 0 ? 4 : 0; if (hen_t == 100) sfx(SFX_CHICKEN); return; }
    u->act = ACT_STEP; u->dir = hen_dir > 0 ? 4 : 0; if (hen_t & 1) y += hen_dir; place(u, (s16)(u->goal << 4), y); if (y < 70 || y > 152) { u->act = ACT_FREE; hen_dir = 0; }
}
static void troops_tick(void) { /* место каждого — от часов: голова выходит из-за левого края и идёт по 11/16 точки в кадр */
    u8 a, i;
    for (a = 0; a < 2; a++) if (act_on[a]) {
        s16 head = (s16)((clk - act_t[a]) * 11 - 30 * 16); u8 left = 0; Unit *u = &units[ACT_A + a * ACT_N];
        for (i = 0; i < act_n[a]; i++, u++) if (u->act != ACT_FREE) { s16 x = (s16)(head - (s16)(u->goal << 4)); place(u, x, (s16)u->home); if (x > 360 * 16) u->act = ACT_FREE; else left = 1; }
        if (bearer[a]) { u = &units[bearer[a]]; if (u->act == ACT_FREE) { flag[a]->loops = 0; flag[a] = NULL; bearer[a] = 0; } else { flag[a]->x = (s16)((u->x >> 4) + 5); flag[a]->y = (s16)((u->y >> 4) - 12 + ((pup_t >> 3) & 1)); } }
        if (!left) act_on[a] = 0;
    }
}
static void troop_face(u8 a, u8 dir, u8 act) { u8 i; Unit *u = &units[ACT_A + a * ACT_N]; for (i = 0; i < act_n[a]; i++, u++) if (u->act != ACT_FREE) { u->dir = dir; u->act = act; } }

/* ---------- публика ---------- */
static void crowd_in(void) { u8 i; for (i = 0; i < NCROWD; i++) { u8 far = i < 11; s16 k = far ? i : i - 11; doll((u16)(i + 1), (i * 5 + 2) % 3 ? UG_N_WOMAN : UG_N_PEASANT, SD_NEUT, (s16)(14 + k * 29 + (s16)rnd_n(9) - 4), far ? 68 : 152, far ? 4 : 0, ACT_STAND); } }
static void hop(Unit *u) { if (!u->pn) { u->pn = 16; u->frame = rnd() & 1 ? 0x80 : 0; } }
static void crowd_tick(void) { /* кто-нибудь подпрыгнет, кто-нибудь помашет; от овцы шарахаются все */
    static const u8 up[8] = {0, 2, 4, 5, 5, 4, 2, 0}; u8 i; Unit *u = &units[1]; s16 sheep = act_on[0] && units[ACT_A].type == UG_N_SHEEP && units[ACT_A].act != ACT_FREE ? sx(&units[ACT_A]) : -99;
    if (scene == SCENE_FEAST) return;
    if (!(clk & (hot ? 3 : 15))) hop(&units[1 + rnd_n(NCROWD)]);
    for (i = 0; i < NCROWD; i++, u++) { if (sheep > -20 && (u16)(sheep - (s16)u->goal + 9) < 4) hop(u); if (u->pn) { u->pn--; place(u, (s16)(u->goal << 4), (s16)(u->home - up[u->pn >> 1])); if (!u->pn) u->frame = 0; } }
}

/* ---------- поклоны ---------- */
static void bow_in(u8 k) { /* злодеи и рота — с боков по авансцене, капитан с дочерью — из ворот */
    const Bow *b = &bow[k]; Unit *u = doll((u16)(BOW_A + k), b->ug, b->sd, b->px, 106, 4, ACT_STEP);
    if (k >= 10) { u->vx = 0; place(u, (s16)((k == 10 ? 160 : 166) << 4), 60); } else { u->vx = b->px < 160 ? 1 : -1; place(u, (s16)(b->px < 160 ? -20 * 16 : 340 * 16), 124); }
}
static void bows_tick(void) {
    static const u8 up[8] = {0, 3, 5, 7, 7, 5, 3, 0}; u8 k;
    for (k = 0; k < nbow; k++) {
        Unit *u = &units[BOW_A + k]; s16 x = (s16)(u->x - X0 * 16), y = (s16)((u->y >> 4) - Y0), tx = (s16)(u->goal << 4), ty = (s16)u->home, d = (s16)(tx - x), v = u->vx ? 20 : 12;
        if (u->act != ACT_STEP) { if (u->pn) { u->pn--; place(u, tx, (s16)(ty - up[u->pn >> 1])); } continue; }
        if (d > v) d = v; if (d < -v) d = (s16)-v;
        if (u->vx ? d == 0 : y < ty) { if (y == ty) { u->act = ACT_STAND; u->dir = 4; } else { if (clk & 1) y += y < ty ? 1 : -1; u->dir = y < ty ? 4 : 0; } }
        else if (d) { x += d; u->dir = d > 0 ? 2 : 6; } else { u->act = ACT_STAND; u->dir = 4; }
        place(u, x, y);
    }
}
static void feast_tick(void) { /* Опарыш садится за стол; гости расходятся быстрее, чем собирались. Курица просто идёт обратно */
    u8 i; Unit *u; u16 t = show_t++;
    if (t == 0) {
        u = doll(MAGGOT, UG_N_MAGGOT, SD_WILD, 160, 118, 4, ACT_STAND); u->tag = 1; shake = 30; sfx(SFX_MAGGOT);
        for (i = 1; i < MAGGOT; i++) { u = &units[i]; if (u->act == ACT_FREE) continue; u->act = ACT_STEP; u->pn = 0; u->frame = 0; u->dir = sx(u) < 160 ? 6 : 2; }
    }
    if (t == 150) hen_go(112, -1);
    u = &units[MAGGOT]; u->frame = (u8)(t < 32 ? 1 + (t >> 3) : hen_dir && hen_t > 76 ? 4 : 5 + ((t >> 3) & 1)); if (t > 40 && t < 140 && !(t & 31)) sfx(SFX_BITE);
    for (i = 1; i < MAGGOT; i++) { u = &units[i]; if (u->act != ACT_STEP) continue; { s16 x = (s16)(u->x - X0 * 16 + (u->dir == 6 ? -30 - (i & 7) * 2 : 30 + (i & 7) * 2)); if (x < -40 * 16 || x > 360 * 16) u->act = ACT_FREE; else place(u, x, (s16)((u->y >> 4) - Y0)); } }
}

static void salute(void) { /* салют распускается в три шага: искра, четыре, восемь */
    static const s8 ex[8] = {0, 9, 13, 9, 0, -9, -13, -9}; u8 k;
    if (!fw_t) { fw_x = (s16)(cam_x + 30 + rnd_n(260)); fw_y = (s16)(cam_y + 16 + rnd_n(28)); fx_new(UG_FX_SPARK, fw_x, fw_y, 6, 1); sfx_at(SFX_BOOM, (s16)(cam_x - 70), fw_y); }
    if (fw_t == 7) for (k = 0; k < 8; k += 2) fx_new(UG_FX_SPARK, (s16)(fw_x + ex[k]), (s16)(fw_y + ex[(k + 6) & 7]), 5, 1);
    if (fw_t == 14) for (k = 0; k < 8; k++) fx_new(UG_FX_SPARK, (s16)(fw_x + ex[k] * 2), (s16)(fw_y + ex[(k + 6) & 7] * 2), 6, 1);
    if (++fw_t == 26) fw_t = 0;
}

/* ---------- часы парада: один кадр разговора ---------- */
static void event(void) { /* что случается на этом кадре. Страницы: 0–1 вступление, 2–13 армии по две, 14 корабли, 15–16 звери */
    u8 p = (u8)((u16)(clk + LEAD) >> 8), at = (u8)(clk + LEAD); Unit *u;
    if (!at) { if (p >= 2 && p < 14 && !(p & 1)) troop_in((u8)((p - 2) >> 1)); if (p == 15) zoo_in(); }
    p = (u8)(clk >> 8); at = (u8)clk;
    switch (p) {
    case 5: if (at == 20) troop_face(1, 1, ACT_STEP); if (at == 148) troop_face(1, 2, ACT_STEP); break;                    /* «Равнение на трибуну!» */
    case 7: if (at == 128) { halt = 1; troop_face(0, 4, ACT_STAND); } if (at == 192) { halt = 0; troop_face(0, 2, ACT_STEP); }      /* полтакта скрипки: каганат стоит и плачет */
            if (halt && !(at & 7)) { u = &units[ACT_A + rnd_n(14)]; if (u->act != ACT_FREE) fx_new(UG_FX_SPLASH, (s16)(u->x >> 4), (s16)(u->y >> 4), 4, 1); } break;
    case 11: if (at == 176) { for (u = &units[ACT_A]; u < &units[ACT_A + ACT_N]; u++) if (u->act != ACT_FREE && u->type == UG_COLL_SIEGE) { fx_new(UG_FX_BOOM, (s16)(u->x >> 4), (s16)((u->y >> 4) - 6), 4, 1); fx_new(UG_FX_DUST, (s16)((u->x >> 4) - 14), (s16)(u->y >> 4), 7, 2); sfx(SFX_BOOM); shake = 10; for (at = 1; at <= NCROWD; at++) hop(&units[at]); break; } } break;
    case 14: if (at == 40 || at == 88) sfx(SFX_HORN); break;
    case 15: if (at == 60) sfx(SFX_COW); if (at == 170) sfx(SFX_WOLF); break;
    case 16: if (at == 150) hen_go(60, 1); break;
    }
    if (halt) act_t[0]++;
    if (clk == (u16)(due_at + PAGE)) say_turn = 1;
}
static void faces(void) { /* портрет и имя: каждому виду — своя доля времени */
    u16 q; u8 t; if (!roll_n) return;
    q = (s16)(clk - roll_t) < 0 ? 0 : (u16)(clk - roll_t) / roll_len; if (q >= roll_n) q = (u16)(roll_n - 1);
    t = roll_list ? roll_list[q] : (u8)(roll_fac * 9 + face_ord[q]); if (t != shown && port_load(t, (u8)(t < 54 ? t / 9 : FC_NEUT))) { shown = t; txt8n(VRAM_WINDOW, 10, 20, utype[t].name, 3, 29); }
}
static void still(void) { spr_begin(); scene_draw(); frame_end(); }
static void tick(void) {
    u16 n; s16 behind = (s16)(due_at - clk);
    if ((pad_down & (K_START | K_B)) || (mouse_down & MB_R)) b_result = BR_QUIT; else if ((pad_down & (K_A | K_C)) || (mouse_down & MB_L)) say_tap = 1;
    pad_down = pad_up = 0; mouse_down = 0; if (b_result) { mus_rush = 1; still(); return; }
    mus_rush = behind <= 0 || scene != SCENE_MARCH ? 1 : behind > PAGE ? 8 : 4;      /* страницу перелистнули раньше срока — догоняем вместе с оркестром */
    n = own_clk ? 1 : (u16)(mus_pos - clk); if (n > 24) n = 24;
    pup_t = (u8)(mus_rush > 1 ? pup_t + 2 : clk + 8);
    while (n--) { clk++; if (scene == SCENE_MARCH) event(); }
    troops_tick(); hen_tick(); if (scene == SCENE_BOWS) bows_tick(); if (scene == SCENE_FEAST) feast_tick(); crowd_tick();
    if (boom) salute();
    faces(); run_frames(1);
}
static void on_page(void) { due_at = (u16)(pages * PAGE); pages++; }      /* новая страница: вот её законное время */

static void cast_roll(const u8 *list, u8 fac, u8 n, u16 len) { roll_list = list; roll_fac = fac; roll_n = n; roll_t = (u16)(pages * PAGE); roll_len = (u16)(len / n); shown = 255; }
static void setup(void) {
    u16 i; for (i = 0; i < MCELLS; i++) m_fog[i] = FOG_SEEN + 1; for (i = 0; i < NSIDE; i++) side[i].share = 1;
    put_b(BT_HQ, SD_ALLY, 15, 4); put_b(BT_CHURCH, SD_NEUT, 11, 4); put_b(BT_HOUSE, SD_NEUT, 8, 4); put_b(BT_STATUE, SD_NEUT, 13, 6); put_b(BT_STATUE, SD_NEUT, 19, 6); put_b(BT_MILL, SD_NEUT, 21, 4); put_b(BT_HOUSE, SD_NEUT, 24, 4);
    cam_x = X0; cam_y = Y0; clk = due_at = show_t = 0; pages = hot = boom = fw_t = nbow = halt = own_clk = roll_n = 0; act_on[0] = act_on[1] = bearer[0] = bearer[1] = 0; flag[0] = flag[1] = NULL; hen_dir = 0; scene = SCENE_MARCH; shown = 255; crowd_in();
    plane_rect(VRAM_WINDOW, 0, 20, 40, 8, ATTR(0, 1, T_UI + UIT_FILL));
}
static void wait(u16 n) { while (n-- && !b_result) tick(); }
static void script(void) {
    static const u8 ships[6] = {UG_DOGS_SHIP, UG_EMP_SHIP, UG_HORDE_SHIP, UG_COURT_SHIP, UG_COLL_SHIP, UG_HIVE_SHIP}; u8 k, i;
    mus_restart(MUS_PARADE); still(); still(); clk = mus_pos;
    say_page_cb = on_page; say_turn = say_tap = 0;
    say(CH_NEWS, "Главная площадь Златоглава. Прямая трансляция парада участников.|Погибшие любезно согласились пройти ещё раз.");
    for (k = 0; k < 6 && !b_result; k++) { cast_roll(NULL, k, 8, PAGE * 2); say(CH_CAST, troop[k].text); }
    if (!b_result) { cast_roll(ships, 0, 6, PAGE); say(CH_CAST, ships_text); } if (!b_result) { cast_roll(zoo, 0, 12, PAGE * 2); say(CH_CAST, zoo_text); }
    say_page_cb = NULL; due_at = (u16)(pages * PAGE); while (!b_result && (s16)(clk - due_at) < 0) tick(); say_turn = 0;
    if (b_result) return;
    scene = SCENE_BOWS; roll_n = 0; ramp(2, FC_DOGS); ramp(3, FC_COURT); say_auto = 100;
    for (k = 0; k < 12 && !b_result; k++) {
        const Bow *b = &bow[k]; bow_in(k); nbow = (u8)(k + 1); if (b->vo) bark_of(b->vo, 0);
        say(b->ch, b->text ? b->text : F(GF_LORENZ) ? "Сегодня вторник. Можно, я постою с краю?" : "Меня здесь нет. Я только посмотреть.");
    }
    hot = boom = 1; for (k = 0; k < 2 && !b_result; k++) { for (i = 0; i < 12; i++) units[BOW_A + i].pn = 16; wait(32); }
    if (!b_result) say(CH_NEWS, "Парад окончен. Все свободны.");
    if (!b_result) { boom = hot = 0; own_clk = 1; mus_stop(); scene = SCENE_FEAST; say_auto = 200; say(CH_NEWS, "Опарыш просит не расходиться: он только сел за стол."); }
    say_auto = 0; if (!b_result) b_result = BR_QUIT;
}
static const Battle pb = {NULL, MAP_PAR_W, MAP_PAR_H, MAP_PAR_B, MUS_NONE, PAR_START, FACS(FC_DOGS, FC_EMP, FC_NEUT, FC_NEUT, FC_EMP), FC_EMP, FC_DOGS, FC_EMP, 0, 0, setup, script, "ПАРАД", NULL, MAP_PAR};
void parade(void) { u8 fin; fed = 0; reel_tick = tick; puppets = 1; battle_run(&pb); fin = scene == SCENE_FEAST; puppets = 0; reel_tick = NULL; mus_rush = 1; talk_drop(); if (fin) { sfx(SFX_CHICKEN); } }
