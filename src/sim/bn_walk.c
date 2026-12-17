/* bn_walk.c — бот-проходчик (см. bn_walk.h). Целочисленно, детерминированно. */
#include "bn_walk.h"
#include "game_internal.h"
#include "core/bn_fixed.h"
#include "core/bn_hash.h"
#include "world/bn_geom.h"
#include "world/bn_pics.h"
#include "world/bn_portal.h"
#include "world/bn_ray.h"
#include <string.h>

#define G_(x, y)   { BN_WALK_GOTO, x, y, 0 }
#define USE_(a)    { BN_WALK_USE, 0, 0, a }
#define WAIT_(t)   { BN_WALK_WAIT, 0, 0, t }
#define TP_(x, y)  { BN_WALK_GOTO_TP, x, y, 0 }

static const bn_walk_step k_slice[] = {
    { BN_WALK_CAREFUL, 0, 0, 1 },                       /* DEVLOG #066: осторожный бот */
    /* бункер: патроны, дверь на север */
    G_(600, 1000), G_(1024, 140), USE_(1536), WAIT_(60),
    /* коридор: пехотинец, аптечка, вторая дверь */
    G_(1024, -400), G_(1024, -1200), G_(1024, -2950), USE_(1536), WAIT_(60),
    /* хаб: патроны, обход колонны и бочки, на восток */
    G_(1024, -3600), G_(300, -3700), G_(900, -4500), G_(2400, -4500), G_(2900, -4864), G_(3700, -4864),
    /* нижний зал → платформа вверх → балкон: ракетница, патроны, рычаг */
    G_(4352, -5000), G_(4352, -5760), USE_(1536), WAIT_(70),
    G_(4352, -6300), G_(3800, -6600), G_(4000, -7000), G_(4900, -6600), G_(4288, -7000), USE_(1536), WAIT_(30),
    /* обратно на платформу и вниз */
    G_(4352, -6050), G_(4352, -5760), USE_(1536), WAIT_(70),
    G_(4352, -5300), G_(3700, -4864), G_(2900, -4864), G_(2400, -4500), G_(900, -4500), G_(300, -4992),
    /* ворота открыты рычагом → бассейн → нырнуть, тоннель, всплыть в хранилище */
    G_(-128, -4992), G_(-800, -4992), G_(-600, -5400), G_(-1792, -4608),
    { BN_WALK_DIVE, 0, 0, 0 }, G_(-7680, -5600), G_(-7680, -8192), { BN_WALK_SURFACE, 0, 0, 0 },
    /* хранилище: ключ, аптечка, телепорт в хаб */
    G_(-1536, -8960), G_(-3000, -8960), G_(-3000, -7400), G_(-2000, -7400), TP_(-1536, -7424),   /* DEVLOG #050: бассейн W7 — в обход */
    /* хаб: аптечка, красная дверь */
    G_(2600, -5200), G_(2800, -6000), G_(1536, -6250), USE_(1536), WAIT_(60),
    /* зал выхода: конвейер и выход */
    G_(1536, -6900), G_(1536, -7400), G_(1536, -9500),
    { BN_WALK_END, 0, 0, 0 },
};

const bn_walk_step *bn_walk_route_slice(int32_t *n)
{
    *n = (int32_t)(sizeof k_slice / sizeof k_slice[0]);
    return k_slice;
}

/* M8: экскурсия по карте порталов. Точки — в пространстве своего сектора: бот идёт к видимому
 * положению, поэтому «войти в будку» — это точка в тамбуре V далеко на западе. */
static const bn_walk_step k_portals[] = {
    /* будка: на север в южную грань — тамбур V и зал L (поворот 180°); обратно тем же путём */
    G_(-2560, 2400), G_(-14336, -1280), G_(-14336, -600), G_(-14336, 600), WAIT_(30),
    G_(-14336, -1280), G_(-2560, 2400),
    /* петля: J → A1 → CA → B1 → CB → C1 → южная стена C1 (портал, поворот 90°) → снова J */
    G_(-1800, 2000), G_(-1440, 600), G_(-1440, -416), G_(-1440, -1536), G_(-1440, -2976), G_(0, -2976),
    G_(1440, -2976), G_(1440, -1536), G_(-1440, -416), G_(-1440, 600),          /* DEVLOG #063: середины коридоров 832 */
    /* здание: D → этаж 1 → пандус R → этаж 2 → пандус N → этаж 3 → атриум: падение на этаж 1 */
    G_(-1024, 2560), G_(-256, 2560), G_(1024, 2560), G_(4608, 4864), G_(5504, 4864), G_(5504, 256),
    G_(4608, 256), G_(256, 256), G_(256, -384), G_(4864, -384), G_(4864, 512), G_(4864, 2560),
    G_(2560, 2560), WAIT_(120),
    G_(1024, 2560), G_(-256, 2560), G_(-1024, 2560),
    /* бассейн: по колено в воде, нырнуть, проплыть, всплыть, выйти */
    G_(-2560, 4600), G_(-2560, 5376), G_(-2560, 6144), WAIT_(30),
    { BN_WALK_DIVE, 0, 0, 0 }, G_(-2048, 6144), { BN_WALK_SURFACE, 0, 0, 0 },
    G_(-2560, 5376), G_(-2560, 4400),
    { BN_WALK_END, 0, 0, 0 },
};

const bn_walk_step *bn_walk_route_portals(int32_t *n)
{
    *n = (int32_t)(sizeof k_portals / sizeof k_portals[0]);
    return k_portals;
}

int bn_walker_route_done(const bn_walker *wk)
{
    return wk->cur >= wk->nsteps || wk->steps[wk->cur].op == BN_WALK_END;
}

/* M8: видимое положение точки (x, y) для игрока в секторе psec — обход в ширину от psec по
 * обычным стенам и порталам: первый сектор, содержащий точку (в своём пространстве), даёт
 * преобразование. 0 — найдено (*ax, *ay — в пространстве psec), −1 — точка вне досягаемости. */
static int apparent_point(const bn_world *w, int32_t psec, bn_coord x, bn_coord y, bn_coord *ax, bn_coord *ay)
{
    static uint8_t seen[(BN_MAXSECTORS + 7) / 8];
    static int32_t queue[BN_ACT_PORTAL_SEARCH];
    static bn_xform xf[BN_ACT_PORTAL_SEARCH];            /* psec → сектор очереди */
    if (psec < 0 || psec >= w->numsectors) return -1;
    memset(seen, 0, (size_t)((w->numsectors + 7) / 8));
    int32_t qh = 0, qt = 0;
    seen[psec >> 3] |= (uint8_t)(1u << (psec & 7));
    queue[qt] = psec;
    bn_xform_identity(&xf[qt]);
    qt++;
    while (qh < qt) {
        const int32_t s = queue[qh];
        const bn_xform cur = xf[qh];
        qh++;
        if (bn_inside(w, x, y, s)) {
            bn_xform inv;
            bn_xform_invert(&cur, &inv);
            bn_xform_xy(&inv, x, y, ax, ay);
            return 0;
        }
        const bn_sector *sec = &w->sectors[s];
        for (int32_t i = sec->wallptr; i < sec->wallptr + sec->wallnum + 2; ++i) {
            int32_t nb = -1;
            bn_xform t;
            bn_xform_identity(&t);
            const bn_portal *p = NULL;
            if (i < sec->wallptr + sec->wallnum) {
                nb = w->walls[i].nextsector;
                if (nb < 0) p = bn_wall_xportal(w, i);
            } else {
                p = bn_plane_xportal(w, s, i == sec->wallptr + sec->wallnum);
            }
            if (p) { nb = p->dst_sector; bn_xform_of_portal(p, &t); }
            if (nb < 0 || nb >= w->numsectors || (seen[nb >> 3] & (1u << (nb & 7))) || qt >= BN_ACT_PORTAL_SEARCH) continue;
            seen[nb >> 3] |= (uint8_t)(1u << (nb & 7));
            queue[qt] = nb;
            bn_xform_then(&cur, &t, &xf[qt]);
            qt++;
        }
    }
    return -1;
}

void bn_walker_init(bn_walker *wk, const bn_walk_step *steps, int32_t n)
{
    memset(wk, 0, sizeof *wk);
    wk->steps = steps;
    wk->nsteps = n;
    wk->item = -1;
    while (wk->cur < n && steps[wk->cur].op == BN_WALK_CAREFUL) wk->careful = steps[wk->cur++].arg;   /* DEVLOG #066 */
}

/* Ближайший видимый бодрствующий враг в 6000 единиц, −1 — нет. */
static int32_t visible_enemy(const bn_sim_state *s, int32_t p, bn_coord *aim_x, bn_coord *aim_y)
{
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl);
    int32_t best = -1;
    int64_t bd = (int64_t)6000 * 6000;
    for (int32_t j = w->head_stat[BN_STAT_ACTOR]; j >= 0; j = w->next_stat[j]) {
        const bn_sprite *sp = &w->sprites[j];
        if (!(sp->cstat & BN_SPR_HITSCAN)) continue;
        bn_coord sx = sp->x, sy = sp->y;
        int32_t sz = sp->z - (int32_t)sp->yrepeat * 128;
        if (w->numportals > 0) {                          /* M8: враг за порталом — по видимому положению */
            bn_xform t;
            if (bn_portal_path(w, sp->sectnum, pl->sector, BN_ACT_PORTAL_SEARCH, &t) != 0) continue;
            bn_xform_xy(&t, sp->x, sp->y, &sx, &sy);
            sz += t.dz;
        }
        const int64_t dx = sx - ex, dy = sy - ey, d2 = dx * dx + dy * dy;
        if (d2 >= bd) continue;
        if (!bn_cansee(w, ex, ey, ez, pl->sector, sx, sy, sz, sp->sectnum)) continue;
        best = j;
        bd = d2;
        if (aim_x) { *aim_x = sx; *aim_y = sy; }
    }
    return best;
}

/* ---- DEVLOG #066: осторожный бот ---- */

#define DEG(n)      ((int32_t)(n) * 11930465)            /* градусы → BAM */
#define DEG10(n)    ((int32_t)(n) * 1193046)             /* десятые доли градуса → BAM */
#define HORIZ_MAX   190                                  /* наклон взгляда бота, пикселей кадра 640×400 */
#define ENGAGE      4000                                 /* дальше — не стреляет, идёт осторожно */

/* Наклон взгляда, при котором выстрел из (ez) уходит в высоту tz на расстоянии d: наклон прицела — Z на 16384 единиц
 * пути = −horiz·16·16384/320 (weapons.c), то есть horiz = (ez − tz)·20/d. */
static int32_t horiz_for(int32_t ez, int32_t tz, int32_t d)
{
    if (d < 1) d = 1;
    const int64_t num = ((int64_t)ez - tz) * 20;
    const int64_t h = (num >= 0 ? num + d / 2 : num - d / 2) / d;
    return (int32_t)(h > 4 * HORIZ_MAX ? 4 * HORIZ_MAX : h < -4 * HORIZ_MAX ? -4 * HORIZ_MAX : h);   /* без ограничения взгляда */
}

static int32_t clamp_horiz(int32_t h) { return h > HORIZ_MAX ? HORIZ_MAX : h < -HORIZ_MAX ? -HORIZ_MAX : h; }

typedef struct {
    int32_t spr;              /* спрайт врага */
    int32_t x, y, z;          /* точка прицела (видимое положение) */
    int32_t d;                /* расстояние по XY */
    int32_t radius;           /* полуширина «щита» для пуль (ray.c) */
    int32_t n;                /* сколько врагов видно */
} foe_t;

/* Видимая часть тела врага j (его видимое положение sx, sy, сдвиг dz): голова, грудь, живот, ноги — первая, до
 * которой виден луч от глаз; −1 — не виден весь. Высота спрайта для пуль — yrepeat·256 (ray.c). */
static int visible_part(const bn_sim_state *s, int32_t j, int32_t sx, int32_t sy, int32_t dz, const bn_player *pl,
                        int32_t ex, int32_t ey, int32_t ez, int32_t *tz)
{
    const bn_world *w = s->world;
    const bn_sprite *sp = &w->sprites[j];
    const int32_t h = (int32_t)sp->yrepeat * 256;
    const int32_t zb = sp->z + ((sp->cstat & BN_SPR_CENTER) ? h / 2 : 0) + dz, zt = zb - h;
    const int32_t ai = s->game.actor_of[j];
    const bn_enemy_def *d = ai >= 0 ? bn_act_def(s, &s->game.actors[ai]) : NULL;
    const int32_t head = d && d->head > 0 && d->head < h ? d->head : h / 6;
    const int32_t part[4] = { zt + head / 2, zt + h * 3 / 10, zt + h / 2, zt + h * 4 / 5 };
    for (int k = 0; k < 4; ++k) {
        if (!bn_cansee(w, ex, ey, ez, pl->sector, sx, sy, part[k], sp->sectnum)) continue;
        *tz = part[k];
        return k;
    }
    return -1;
}

/* Ближайший видимый бодрствующий враг (по видимому положению за порталами) и сколько их видно; 0 — никого. */
static int find_foe(const bn_sim_state *s, int32_t p, foe_t *f)
{
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl);
    int64_t bd = (int64_t)6000 * 6000;
    f->spr = -1;
    f->n = 0;
    for (int32_t j = w->head_stat[BN_STAT_ACTOR]; j >= 0; j = w->next_stat[j]) {
        const bn_sprite *sp = &w->sprites[j];
        if (!(sp->cstat & BN_SPR_HITSCAN)) continue;
        bn_coord sx = sp->x, sy = sp->y;
        int32_t dz = 0;
        if (w->numportals > 0) {
            bn_xform t;
            if (bn_portal_path(w, sp->sectnum, pl->sector, BN_ACT_PORTAL_SEARCH, &t) != 0) continue;
            bn_xform_xy(&t, sp->x, sp->y, &sx, &sy);
            dz = t.dz;
        }
        const int64_t dx = sx - ex, dy = sy - ey, d2 = dx * dx + dy * dy;
        if (d2 >= (int64_t)6000 * 6000) continue;
        int32_t tz = 0;
        if (visible_part(s, j, sx, sy, dz, pl, ex, ey, ez, &tz) < 0) continue;
        f->n++;
        if (d2 >= bd) continue;
        bd = d2;
        f->spr = j;
        f->x = sx;
        f->y = sy;
        f->z = tz;
        f->d = (int32_t)bn_isqrt64((uint64_t)d2);
        f->radius = ((sp->cstat & BN_SPR_BLOCK) && sp->clipdist) ? (int32_t)sp->clipdist * 4 : (int32_t)sp->xrepeat * 8;
    }
    return f->spr >= 0;
}

/* DEVLOG #067: знает ли бот о враге — видит его (n_seen — видимых в пределах 6000), слышит проснувшегося (охотится,
 * стреляет — ближе 3000, за стеной тоже) или спящий совсем рядом (ближе 1200, за углом). Не знает — в округе чисто:
 * быстро, бегом, без осторожности (автор: «расстрелял в комнате всех… быстренько проходил и нажимал там рычаг… назад
 * возвращался быстренько… а потом уже опять осторожность включал, когда видит или знает, что там враг»). */
static int foe_known(const bn_sim_state *s, int32_t p, int32_t n_seen)
{
    if (n_seen > 0) return 1;
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8;
    for (int32_t j = w->head_stat[BN_STAT_ACTOR]; j >= 0; j = w->next_stat[j]) {
        const bn_sprite *sp = &w->sprites[j];
        if (!(sp->cstat & BN_SPR_HITSCAN)) continue;
        const int64_t dx = sp->x - px, dy = sp->y - py, d2 = dx * dx + dy * dy;
        const int32_t ai = s->game.actor_of[j];
        const int awake = ai >= 0 && s->game.actors[ai].state != BN_ES_SLEEP;
        if (d2 < (int64_t)1200 * 1200 || (awake && d2 < (int64_t)3000 * 3000)) return 1;
    }
    return 0;
}

/* Можно ли стрелять из оружия k на расстояние d: есть, с патронами, не холодное; ракетница — только издали (взрыв),
 * гранаты — на средней дистанции. */
static int usable(const bn_sim_state *s, const bn_pgame *pg, int32_t k, int32_t d)
{
    if (k < 0 || k > 8 || !(pg->weapons & (1u << k)) || pg->ammo[k] <= 0) return 0;
    const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, k);
    if (!wd || wd->melee) return 0;
    if (k == BN_WPN_LAUNCHER && d < 1600) return 0;
    if (k == BN_WPN_GRENADE && (d < 900 || d > 2400)) return 0;
    return 1;
}

/* Заряжено (или оружие без магазина) и подходит по дальности (дробовик — вблизи). */
static int ready(const bn_sim_state *s, const bn_pgame *pg, int32_t k, int32_t d)
{
    const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, k);
    return wd && (wd->mag <= 0 || pg->mag[k] > 0) && !(k == 3 && d > 1400);
}

/* Чем стрелять: новое оружие первым (подобрал — им и воюет), потом прежние по свежести, потом любое; сначала —
 * заряженное и подходящее по дальности (пустой магазин дробовика заряжается по патрону — под огнём не ждать). */
static int32_t choose_weapon(const bn_walker *wk, const bn_sim_state *s, const bn_pgame *pg, int32_t d, int calm)
{
    for (int pass = 0; pass < 2; ++pass) {
        for (int32_t i = 0; i < wk->nrecent; ++i) {
            const int32_t k = wk->recent[i];
            if (calm && (k == BN_WPN_LAUNCHER || k == BN_WPN_GRENADE)) continue;   /* в руках на ходу — ствол */
            if (usable(s, pg, k, d) && (pass || ready(s, pg, k, d))) return k;
        }
        for (int32_t k = 8; k >= 0; --k)
            if (!(calm && (k == BN_WPN_LAUNCHER || k == BN_WPN_GRENADE)) && usable(s, pg, k, d) && (pass || ready(s, pg, k, d)))
                return k;
    }
    return -1;
}

static void remember_weapon(bn_walker *wk, int32_t k)
{
    int32_t i = 0;
    while (i < wk->nrecent && wk->recent[i] != k) ++i;
    if (i == wk->nrecent && wk->nrecent < (int32_t)(sizeof wk->recent)) wk->nrecent++;
    if (i >= wk->nrecent) i = wk->nrecent - 1;
    for (; i > 0; --i) wk->recent[i] = wk->recent[i - 1];
    wk->recent[0] = (int8_t)k;
}

/* Что даёт предмет на карте: оружие слота (подобрать, если его нет), патроны к слоту (если оружие есть и запас не
 * полон), аптечка (ранен). Слоты — порядок bn.weapon в game/scripts/weapons.lua: пистолет 0, ракетница 1,
 * гранаты 2, стволы пака 3…8. */
static int item_wanted(const bn_sim_state *s, const bn_pgame *pg, int32_t pic)
{
    int32_t gun = -1, ammo = -1;
    if (pic >= BN_PIC_ITEM_SHOTGUN && pic <= BN_PIC_ITEM_P19) gun = 3 + pic - BN_PIC_ITEM_SHOTGUN;
    else if (pic == BN_PIC_WEAPON_LAUNCHER) gun = BN_WPN_LAUNCHER;
    else if (pic == BN_PIC_WEAPON_GRENADES) gun = BN_WPN_GRENADE;
    else if (pic >= BN_PIC_AMMO_SHELLS && pic <= BN_PIC_AMMO_P19) ammo = 3 + pic - BN_PIC_AMMO_SHELLS;
    else if (pic == BN_PIC_AMMO_PISTOL) ammo = BN_WPN_PISTOL;
    else if (pic == BN_PIC_AMMO_ROCKETS) ammo = BN_WPN_LAUNCHER;
    else if (pic == BN_PIC_AMMO_GRENADES) ammo = BN_WPN_GRENADE;
    else if (pic == BN_PIC_HEALTH || pic == BN_PIC_MEDKIT) return pg->health < 75;
    if (gun >= 0) return gun < BN_WPN_MAX && !(pg->weapons & (1u << gun));
    if (ammo >= 0 && ammo < BN_WPN_MAX && (pg->weapons & (1u << ammo))) {
        const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, ammo);
        return wd && pg->ammo[ammo] < wd->max_ammo;
    }
    return 0;
}

/* По прямой от (x0, y0) до (x1, y1) можно дойти ногами: через каждые 96 единиц — сектор есть, не вода, пол не скачет
 * больше чем на ступеньку (обрыв, бассейн, уступ); вода — и под ней, и поверхность (SE 7). */
static int walkable_line(const bn_world *w, int32_t sec, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    if (sec < 0) return 0;
    const int64_t dx = (int64_t)x1 - x0, dy = (int64_t)y1 - y0;
    const int32_t n = (int32_t)(bn_isqrt64((uint64_t)(dx * dx + dy * dy)) / 96) + 1;
    int32_t fz = w->sectors[sec].floor.z;
    for (int32_t k = 1; k <= n; ++k) {
        const int32_t x = (int32_t)(x0 + dx * k / n), y = (int32_t)(y0 + dy * k / n);
        sec = bn_updatesector(w, x, y, sec);
        if (sec < 0 || w->sectors[sec].lotag == BN_LOTAG_WATER || w->sectors[sec].lotag == BN_ST_WATER_SURFACE) return 0;
        const int32_t z = w->sectors[sec].floor.z;
        if (z - fz > 24 * 256 || fz - z > 24 * 256) return 0;
        fz = z;
    }
    return 1;
}

/* Свободный проход по прямой к (x1, y1): у колен нет стен — по оси и по краям тела (точки маршрута могут быть и в
 * воде, и за уступом: это маршрут так задуман; пол здесь не проверяется). */
static int clear_path(const bn_world *w, const bn_player *pl, int32_t x1, int32_t y1)
{
    const int32_t px = (int32_t)(pl->x_q8 >> 8), py = (int32_t)(pl->y_q8 >> 8), knee = (int32_t)(pl->z_q8 >> 8) - 20 * 256;
    const int64_t dx = (int64_t)x1 - px, dy = (int64_t)y1 - py, d = (int64_t)bn_isqrt64((uint64_t)(dx * dx + dy * dy)) + 1;
    const int32_t ox = (int32_t)(-dy * 56 / d), oy = (int32_t)(dx * 56 / d);       /* полширины тела, поперёк пути */
    const int32_t sx = bn_updatesector(w, x1, y1, pl->sector);
    if (sx < 0) return 0;
    for (int k = -1; k <= 1; ++k) {
        const int32_t ax = px + k * ox, ay = py + k * oy;
        const int32_t as = k ? bn_updatesector(w, ax, ay, pl->sector) : pl->sector;
        if (as < 0 || !bn_cansee(w, ax, ay, knee, as, x1 + k * ox, y1 + k * oy, knee, sx)) return 0;
    }
    return 1;
}

/* DEVLOG #067: точка перед проёмом (двусторонней стеной своего сектора), через который идёт прямая к цели — упёрся бегом
 * в угол двери: отойти на 160 от середины проёма внутрь своего сектора, оттуда — прямо через середину. 0 — прямая не
 * выходит через проём. */
static int opening_toward(const bn_world *w, int32_t sec, int32_t px, int32_t py, int32_t tx, int32_t ty, int32_t *mx, int32_t *my)
{
    if (sec < 0 || sec >= w->numsectors) return 0;
    const bn_sector *sc = &w->sectors[sec];
    const int64_t rx = (int64_t)tx - px, ry = (int64_t)ty - py;
    for (int32_t i = sc->wallptr; i < sc->wallptr + sc->wallnum; ++i) {
        const bn_wall *a = &w->walls[i], *b = &w->walls[a->point2];
        if (a->nextsector < 0) continue;
        const int64_t sx = (int64_t)b->x - a->x, sy = (int64_t)b->y - a->y;
        const int64_t den = rx * sy - ry * sx;
        if (den == 0) continue;
        const int64_t qx = (int64_t)a->x - px, qy = (int64_t)a->y - py;
        const int64_t t = qx * sy - qy * sx, u = qx * ry - qy * rx;     /* точка: p + r·t/den = a + s·u/den */
        if (den > 0 ? (t < 0 || t > den || u < 0 || u > den) : (t > 0 || t < den || u > 0 || u < den)) continue;
        const int32_t cx = (a->x + b->x) / 2, cy = (a->y + b->y) / 2;
        const int64_t len = (int64_t)bn_isqrt64((uint64_t)(sx * sx + sy * sy)) + 1;
        int64_t nx = -sy * 160 / len, ny = sx * 160 / len;                  /* поперёк стены, внутрь сектора — к игроку */
        if (nx * ((int64_t)px - cx) + ny * ((int64_t)py - cy) < 0) { nx = -nx; ny = -ny; }
        *mx = cx + (int32_t)nx;
        *my = cy + (int32_t)ny;
        if (!bn_inside(w, *mx, *my, sec)) { *mx = cx; *my = cy; }
        return 1;
    }
    return 0;
}

/* Шаг назад (от взгляда ang) на 192 единицы — по твёрдому полу? */
static int can_back_off(const bn_world *w, const bn_player *pl)
{
    const int32_t px = (int32_t)(pl->x_q8 >> 8), py = (int32_t)(pl->y_q8 >> 8);
    const int32_t bx = px - (int32_t)(((int64_t)bn_cos_lerp(pl->ang) * 192) >> 30);
    const int32_t by = py - (int32_t)(((int64_t)bn_sin_lerp(pl->ang) * 192) >> 30);
    return walkable_line(w, pl->sector, px, py, bx, by) &&
           bn_cansee(w, px, py, bn_player_eye_z(pl), pl->sector, bx, by, bn_player_eye_z(pl), pl->sector) ;
}

/* Чужой снаряд (сгусток дрона, ракета шагохода) летит в игрока: ближе 1400, сближается и пройдёт ближе 160 — куда
 * шагнуть вбок (знак svel: +1 — вправо), чтобы уйти с его линии; 0 — не нужно или некуда (сбоку нет твёрдого пола). */
static int32_t dodge_side(const bn_sim_state *s, int32_t p)
{
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8;
    const int64_t rcs = bn_cos_lerp(pl->ang) >> 14, rsn = bn_sin_lerp(pl->ang) >> 14;      /* Q16; вправо — (−sin, cos) */
    for (int32_t j = w->head_stat[BN_STAT_PROJ]; j >= 0; j = w->next_stat[j]) {
        const int32_t ai = s->game.actor_of[j];
        if (ai < 0) continue;
        const bn_actor *a = &s->game.actors[ai];
        if (a->owner == pl->body) continue;
        const int64_t rx = px - (a->x_q8 >> 8), ry = py - (a->y_q8 >> 8), vx = a->vx_q8, vy = a->vy_q8;
        if (rx * vx + ry * vy <= 0 || rx * rx + ry * ry > (int64_t)1400 * 1400) continue;
        const int64_t cross = rx * vy - ry * vx;                                    /* r × v (единицы · Q8) */
        const int64_t v2 = vx * vx + vy * vy;
        if (v2 == 0 || (cross / 256) * (cross / 256) >= (int64_t)160 * 160 * (v2 / 65536 + 1)) continue;
        /* от линии полёта: нормаль n = (−vy, vx), игрок с той стороны, где r·n = −cross */
        const int64_t nx = cross <= 0 ? -vy : vy, ny = cross <= 0 ? vx : -vx;
        const int32_t side = (nx * -rsn + ny * rcs) >= 0 ? 1 : -1;
        const int32_t sx = (int32_t)(px + side * ((-rsn * 192) >> 16)), sy = (int32_t)(py + side * ((rcs * 192) >> 16));
        if (walkable_line(w, pl->sector, (int32_t)px, (int32_t)py, sx, sy)) return side;
        return 0;
    }
    return 0;
}

/* Ближайший нужный предмет, до которого видно и дойти по прямой (тот же пол, не вода, не дальше 1100), −1 — нет. */
static int32_t find_item(const bn_walker *wk, const bn_sim_state *s, int32_t p)
{
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const bn_pgame *pg = &s->game.pl[p];
    const int32_t px = (int32_t)(pl->x_q8 >> 8), py = (int32_t)(pl->y_q8 >> 8), feet = (int32_t)(pl->z_q8 >> 8);
    int32_t best = -1;
    int64_t bd = (int64_t)1100 * 1100;
    for (int32_t j = w->head_stat[BN_STAT_ITEM]; j >= 0; j = w->next_stat[j]) {
        const bn_sprite *sp = &w->sprites[j];
        const int64_t dx = sp->x - px, dy = sp->y - py, d2 = dx * dx + dy * dy;
        if (d2 >= bd || sp->z < feet - 8 * 256 || sp->z > feet + 8 * 256) continue;
        if (sp->sectnum < 0 || w->sectors[sp->sectnum].lotag == BN_LOTAG_WATER || w->sectors[sp->sectnum].lotag == BN_ST_WATER_SURFACE) continue;
        int skip = 0;
        for (int32_t i = 0; i < wk->nskip; ++i) skip |= wk->skip[i] == j;
        if (skip || !item_wanted(s, pg, sp->picnum)) continue;
        /* по прямой: у колен и у глаз — без стен и ступеней выше колена */
        if (!bn_cansee(w, px, py, feet - 20 * 256, pl->sector, sp->x, sp->y, sp->z - 20 * 256, sp->sectnum)) continue;
        if (!bn_cansee(w, px, py, bn_player_eye_z(pl), pl->sector, sp->x, sp->y, sp->z - 8 * 256, sp->sectnum)) continue;
        if (!walkable_line(w, pl->sector, px, py, sp->x, sp->y)) continue;
        bd = d2;
        best = j;
    }
    return best;
}

/* Плавный поворот: за тик часть оставшегося угла (div), не больше max и не меньше min (ближе min — сразу). */
static bn_angle turn_toward(bn_angle cur, bn_angle want, int32_t div, int32_t max, int32_t min)
{
    const int32_t d = bn_angle_diff(want, cur);
    const int32_t ad = d < 0 ? -d : d;
    if (ad <= min) return want;
    int32_t step = d / div;
    if (step > max) step = max;
    if (step < -max) step = -max;
    if (step > 0 && step < min) step = min;
    if (step < 0 && step > -min) step = -min;
    return cur + (bn_angle)step;
}

static int32_t ease_horiz(int32_t cur, int32_t want)
{
    const int32_t d = want - cur;
    if (d <= 2 && d >= -2) return want;
    int32_t step = d / 3;
    if (step > 7) step = 7;
    if (step < -7) step = -7;
    if (step == 0) step = d > 0 ? 1 : -1;
    return cur + step;
}

static const uint32_t k_slot_btn[9] = { BN_BTN_WEAPON1, BN_BTN_WEAPON2, BN_BTN_WEAPON3, BN_BTN_WEAPON4, BN_BTN_WEAPON5,
                                        BN_BTN_WEAPON6, BN_BTN_WEAPON7, BN_BTN_WEAPON8, BN_BTN_WEAPON9 };

/* Взять оружие k в руки (кнопка слота — через тик, чтобы нажатие было новым). */
static uint32_t select_btn(const bn_sim_state *s, const bn_pgame *pg, int32_t k)
{
    if (k < 0 || k > 8 || k == pg->weapon || (s->tick & 1)) return 0;
    return k_slot_btn[k];
}

static void careful_input(bn_walker *wk, const bn_sim_state *s, int32_t p, bn_input *out)
{
    const bn_player *pl = &s->players[p];
    const bn_pgame *pg = &s->game.pl[p];
    const bn_world *w = s->world;
    const bn_walk_step *st = &wk->steps[wk->cur];
    const int in_water = pl->sector >= 0 && w->sectors[pl->sector].lotag == BN_LOTAG_WATER;
    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8;
    const int32_t ez = bn_player_eye_z(pl) + 8 * 16;     /* выстрел — из глаз на 8 ниже (weapons.c, fire) */

    if (!wk->inited) {
        wk->inited = 1;
        wk->weapons = pg->weapons;
        wk->quiet = 1000;
        wk->item = -1;
        if (pg->weapon >= 0) remember_weapon(wk, pg->weapon);
    }
    /* подобрал оружие — оно первое (игра сама дала его в руки, если оно новое) */
    const uint32_t gained = pg->weapons & ~wk->weapons;
    for (int32_t k = 0; k < BN_WPN_MAX && gained; ++k)
        if ((gained & (1u << k)) && k != pg->weapon) remember_weapon(wk, k);
    if (gained && pg->weapon >= 0 && (gained & (1u << pg->weapon))) remember_weapon(wk, pg->weapon);
    wk->weapons = pg->weapons;

    bn_angle want_a = pl->ang;
    int32_t want_h = 0, fvel = 0, fast = 0, fight = 0, steep = 0;
    uint32_t btn = 0;
    foe_t f;
    memset(&f, 0, sizeof f);          /* GCC -O3 и MSVC (C4701): «может быть не задан» — при seen задан всегда */
    const int special = st->op == BN_WALK_DIVE || st->op == BN_WALK_SURFACE || in_water;
    /* видит врага, а стрелять есть из чего (без патронов — дальше по маршруту, не стоять перед ним) */
    const int seen = !special && find_foe(s, p, &f) && f.d <= ENGAGE && choose_weapon(wk, s, pg, f.d, 0) >= 0;
    if (wk->door_t > 0) wk->door_t--;
    /* DEVLOG #067: не знает о враге — в округе чисто, бегом; только что открыл дверь — за ней неизвестное, осторожно */
    const int known = seen || pg->grab_by || wk->door_t > 0 || foe_known(s, p, f.n);

    if (pg->grab_by && !pg->grab_leg) {                  /* DEVLOG #059: схватил зомби — отталкивать (E через тик) */
        if (s->tick & 1) btn |= BN_BTN_USE;
        if (seen) { want_a = bn_atan2((int64_t)f.y - py, (int64_t)f.x - px); want_h = clamp_horiz(horiz_for(ez, f.z, f.d)); fast = 1; }
    } else if (seen) {
        /* бой: стоять, повернуться и наклонить взгляд на видимую часть тела, стрелять, когда прицел на ней */
        fight = 1;
        fast = 1;
        wk->quiet = 0;
        wk->look_x = f.x;
        wk->look_y = f.y;
        wk->item = -1;
        want_a = bn_atan2((int64_t)f.y - py, (int64_t)f.x - px);
        steep = horiz_for(ez, f.z, f.d);
        want_h = clamp_horiz(steep);
        steep = steep != want_h;                         /* круче, чем можно наклонить взгляд */
        const int32_t k = choose_weapon(wk, s, pg, f.d, 0);
        btn |= select_btn(s, pg, k);
        const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, pg->weapon);
        if (k == pg->weapon && wd && wd->aim_time > 0 && !wd->melee && f.d > 900) btn |= BN_BTN_AIM;
        if (k == pg->weapon && wd && wd->mag > 0 && pg->mag[k] == 0 && (s->tick % 20) == 0) btn |= BN_BTN_RELOAD;
        if (pg->grab_leg && (s->tick % 30) == 0) btn |= BN_BTN_KICK;                  /* ползун держит ногу */
        /* враг у самых ног (круче взгляда): вплотную — пинок, иначе — шаг назад, если сзади твёрдый пол */
        if (steep && f.d < 220 && (s->tick % 30) == 0) btn |= BN_BTN_KICK;
        else if (steep && can_back_off(w, pl)) fvel = -BN_INPUT_MAX / 3;
        /* ранен — пятиться под огнём (по твёрдому полу), а не стоять */
        if (pg->health < 45 && !steep && can_back_off(w, pl)) fvel = -BN_INPUT_MAX / 3;
    } else {
        if (wk->quiet < 100000) wk->quiet++;
        if (pg->grab_leg && (s->tick % 30) == 0) btn |= BN_BTN_KICK;
    }

    if (!fight && !(pg->grab_by && !pg->grab_leg)) {
        const int32_t mag = pg->weapon >= 0 && pg->weapon < BN_WPN_MAX ? pg->mag[pg->weapon] : 0;
        const bn_weapon_def *wd = bn_scripts_weapon(s->scripts, pg->weapon);
        /* только что был бой: постоять, осмотреться туда, где был враг; ранен, а рядом кто-то не спит — ждать дольше,
         * пусть выйдет сам (не выглядывать снова и снова под огонь) */
        const int32_t hold = 45;
        if (wk->quiet < hold && known && (st->op == BN_WALK_GOTO || st->op == BN_WALK_GOTO_TP)) {
            want_a = bn_atan2((int64_t)wk->look_y - py, (int64_t)wk->look_x - px);
        } else {
            /* затишье: в руках — новое оружие; магазин наполовину пуст — перезарядить */
            if (wk->quiet > 30) btn |= select_btn(s, pg, choose_weapon(wk, s, pg, 1000, 1));
            if (wk->quiet > 30 && wd && wd->mag > 0 && mag * 2 < wd->mag && pg->ammo[pg->weapon] > mag && (s->tick % 20) == 0)
                btn |= BN_BTN_RELOAD;
            const int walking = st->op == BN_WALK_GOTO || st->op == BN_WALK_GOTO_TP;
            /* видит нужный предмет рядом — сходить за ним */
            if (wk->item >= 0) {
                const bn_sprite *it = &w->sprites[wk->item];
                if (it->statnum != BN_STAT_ITEM || it->picnum != wk->item_pic || !item_wanted(s, pg, it->picnum)) wk->item = -1;
                else if (++wk->item_t > 300) {                       /* не дойти: больше не пытаться */
                    if (wk->nskip < (int32_t)(sizeof wk->skip / sizeof wk->skip[0])) wk->skip[wk->nskip++] = wk->item;
                    wk->item = -1;
                }
            }
            if (wk->ret && wk->item < 0) {                            /* взял — назад на маршрут тем же путём */
                const int64_t rx = wk->ret_x - px, ry = wk->ret_y - py;
                if (rx * rx + ry * ry < 48 * 48 || in_water) wk->ret = 0;
                else if ((st->op == BN_WALK_GOTO || st->op == BN_WALK_GOTO_TP) &&
                         walkable_line(w, pl->sector, (int32_t)px, (int32_t)py, st->x, st->y)) wk->ret = 0;  /* или прямо к точке */
            }
            if (wk->item < 0 && !wk->ret && walking && !in_water && wk->quiet > 60 && --wk->scan <= 0) {
                wk->scan = 8;
                wk->item = find_item(wk, s, p);
                if (wk->item >= 0) {
                    wk->item_pic = w->sprites[wk->item].picnum;
                    wk->item_t = 0;
                    wk->ret = 1;
                    wk->ret_x = (int32_t)px;
                    wk->ret_y = (int32_t)py;
                }
            }
            /* знает о враге — тихо, вполшага; в округе чисто — бегом (DEVLOG #067) */
            const int32_t cruise = known ? BN_INPUT_MAX / 2 : BN_INPUT_MAX;
            if (!known && !in_water) btn |= BN_BTN_RUN;
            if (wk->item >= 0) {
                const bn_sprite *it = &w->sprites[wk->item];
                want_a = bn_atan2(bn_shl64(it->y, 8) - pl->y_q8, bn_shl64(it->x, 8) - pl->x_q8);
                fvel = cruise;
            } else if (wk->ret) {
                want_a = bn_atan2(bn_shl64(wk->ret_y, 8) - pl->y_q8, bn_shl64(wk->ret_x, 8) - pl->x_q8);
                const int64_t rx = wk->ret_x - px, ry = wk->ret_y - py;
                fvel = rx * rx + ry * ry < 160 * 160 ? BN_INPUT_MAX / 3 : cruise;
            } else {
                switch (st->op) {
                case BN_WALK_GOTO:
                case BN_WALK_GOTO_TP: {
                    if (st->op == BN_WALK_GOTO_TP && wk->timer == 0) wk->tp0 = pl->teleports;
                    if (st->op == BN_WALK_GOTO_TP && pl->teleports != wk->tp0) { wk->cur++; wk->timer = 0; break; }
                    const int64_t dx = st->x - px, dy = st->y - py, d2 = dx * dx + dy * dy;
                    if (st->op == BN_WALK_GOTO && d2 < 48 * 48) { wk->cur++; wk->timer = 0; wk->stuck_ticks = 0; break; }
                    if (in_water && wk->cur + 1 < wk->nsteps && wk->steps[wk->cur + 1].op == BN_WALK_DIVE) { wk->cur += 2; wk->timer = 0; break; }
                    /* давно не может дойти, а уже проскочил точку (конвейер сносит) — за ней по пути к следующей и туда прямая
                     * дорога: дальше. Только так: обычные точки (ключ, предметы на пути) проходятся точно */
                    if (st->op == BN_WALK_GOTO && wk->timer > 300 && d2 < 400 * 400 && wk->cur + 1 < wk->nsteps &&
                        wk->steps[wk->cur + 1].op == BN_WALK_GOTO) {
                        const bn_walk_step *nx = &wk->steps[wk->cur + 1];
                        if ((int64_t)(nx->x - st->x) * -dx + (int64_t)(nx->y - st->y) * -dy > 0 &&
                            walkable_line(w, pl->sector, (int32_t)px, (int32_t)py, nx->x, nx->y)) { wk->cur++; wk->timer = 0; break; }
                    }
                    /* увело в сторону (бой, уклонение) и к точке не пройти — сначала на прежнюю точку маршрута */
                    if (!wk->back && (s->tick & 15) == 0 && !clear_path(w, pl, st->x, st->y)) {
                        for (int32_t i = wk->cur - 1; i >= 0; --i) {
                            const bn_walk_step *pv = &wk->steps[i];
                            if (pv->op != BN_WALK_GOTO && pv->op != BN_WALK_GOTO_TP) continue;
                            if (clear_path(w, pl, pv->x, pv->y)) { wk->back = 1; wk->back_x = pv->x; wk->back_y = pv->y; wk->back_t = 0; }
                            break;
                        }
                    }
                    if (wk->back) {
                        const int64_t bx = wk->back_x - px, by = wk->back_y - py;
                        if (bx * bx + by * by < 64 * 64 || ++wk->back_t > 180 || (wk->back == 1 && clear_path(w, pl, st->x, st->y)))
                            wk->back = 0;
                    }
                    const int32_t gx = wk->back ? wk->back_x : st->x, gy = wk->back ? wk->back_y : st->y;
                    want_a = bn_atan2(bn_shl64(gy, 8) - pl->y_q8, bn_shl64(gx, 8) - pl->x_q8);
                    fvel = d2 < 160 * 160 ? BN_INPUT_MAX / 3 : cruise;
                    if (wk->timer > 600) fvel = BN_INPUT_MAX;                  /* шаг затянулся (конвейер, течение) — в полный шаг */
                    if (++wk->timer > 60 * 90) wk->failed = 1;
                    break;
                }
                case BN_WALK_USE: {
                    /* повернуться к двери плавно; нажать, когда смотрит на неё */
                    want_a = bn_angle_from_build(st->arg);
                    const int32_t e = bn_angle_diff(want_a, pl->ang);
                    if (wk->timer < 100 && ((e < DEG(2) && e > -DEG(2)) || wk->timer > 60)) {
                        if (bn_fx_use_opens_door(s, p)) wk->door_t = 240;
                        if (!bn_fx_use_closes(s, p)) btn |= BN_BTN_USE;   /* открыто игроком — не закрывать */
                        wk->timer = 100;
                    }
                    else if (++wk->timer > 102) { wk->cur++; wk->timer = 0; }
                    break;
                }
                case BN_WALK_WAIT:
                    if (++wk->timer >= st->arg) { wk->cur++; wk->timer = 0; }
                    break;
                case BN_WALK_DIVE:
                    btn |= BN_BTN_CROUCH;
                    if (in_water) { wk->cur++; wk->timer = 0; }
                    else if (++wk->timer > 180) wk->failed = 1;
                    break;
                case BN_WALK_SURFACE:
                    btn |= BN_BTN_JUMP;
                    if (!in_water) { wk->cur++; wk->timer = 0; }
                    else if (++wk->timer > 60 * 20) wk->failed = 1;
                    break;
                default:
                    break;
                }
            }
            /* разворот на месте, на ходу — мягко */
            const int32_t e = bn_angle_diff(want_a, pl->ang), ae = e < 0 ? -e : e;
            if (ae > DEG(20)) fvel = 0;                                   /* сначала повернуться, потом идти: без дуг */
            else if (ae > DEG(8) && fvel > BN_INPUT_MAX / 4) fvel = BN_INPUT_MAX / 4;
            if (fvel <= 0) btn &= ~BN_BTN_RUN;
            /* застрял: полсекунды почти на месте при ходьбе — шаг в сторону; за предметом — бросить его */
            if (fvel > BN_INPUT_MAX / 4 && wk->speed > BN_INPUT_MAX / 4) {
                if ((s->tick & 31) == 0) {
                    const int64_t mx = px - wk->last_x, my = py - wk->last_y;
                    wk->stuck_ticks = (mx * mx + my * my < 16 * 16 && !in_water) ? wk->stuck_ticks + 32 : 0;
                    wk->last_x = px;
                    wk->last_y = py;
                    if (wk->stuck_ticks >= 64) {
                        wk->strafe = 24;
                        if (!bn_fx_use_closes(s, p)) btn |= BN_BTN_USE;   /* как игрок: упёрся — E (дверь закрылась сама) */
                        int32_t ox, oy;                                    /* DEVLOG #067: в угол проёма — через середину */
                        if (wk->item < 0 && !wk->ret && (st->op == BN_WALK_GOTO || st->op == BN_WALK_GOTO_TP) &&
                            opening_toward(w, pl->sector, (int32_t)px, (int32_t)py, st->x, st->y, &ox, &oy)) {
                            wk->back = 2;
                            wk->back_x = ox;
                            wk->back_y = oy;
                            wk->back_t = 0;
                            wk->strafe = 0;
                        }
                        if (wk->item >= 0 && wk->nskip < (int32_t)(sizeof wk->skip / sizeof wk->skip[0])) {
                            wk->skip[wk->nskip++] = wk->item;
                            wk->item = -1;
                        } else if (wk->item < 0) {
                            wk->ret = 0;
                        }
                    }
                }
            } else {
                wk->stuck_ticks = 0;
                wk->last_x = px;
                wk->last_y = py;
            }
            if (wk->strafe > 0) { wk->strafe--; out->svel = ((s->tick / 64) & 1) ? BN_INPUT_MAX : -BN_INPUT_MAX; }
        }
    }

    /* летит снаряд — шаг вбок с его линии (и в бою, и на ходу) */
    if (!special && !(pg->grab_by && !pg->grab_leg)) {
        const int32_t side = dodge_side(s, p);
        if (side) out->svel = (int16_t)(side * BN_INPUT_MAX);
    }
    /* плавно: поворот (в бою — быстрее), наклон, разгон и торможение */
    /* в округе чисто — поворот и разгон живее (DEVLOG #067) */
    const bn_angle a = fast ? turn_toward(pl->ang, want_a, 4, DEG(6), DEG10(3))
                     : !known ? turn_toward(pl->ang, want_a, 4, DEG(8), DEG10(3)) : turn_toward(pl->ang, want_a, 6, DEG(4), DEG10(2));
    const int32_t h = ease_horiz(pl->horiz, want_h);
    if (fight) {
        /* огонь — только когда прицел лёг на цель: в сторону — не дальше половины её ширины, по высоте — ±2 */
        const int32_t e = bn_angle_diff(want_a, a);
        const int64_t sn = bn_sin_lerp((bn_angle)(e < 0 ? -e : e));
        const int64_t lat = ((int64_t)f.d * (sn < 0 ? -sn : sn)) >> 30;
        const bn_weapon_def *cw = bn_scripts_weapon(s->scripts, pg->weapon);
        const int empty = cw && cw->mag > 0 && pg->mag[pg->weapon] == 0;   /* пустой — заряжается, не жать огонь */
        if (lat <= f.radius / 2 + 8 && h - want_h <= 2 && want_h - h <= 2 && !empty && !steep && choose_weapon(wk, s, pg, f.d, 0) == pg->weapon)
            btn |= BN_BTN_FIRE;
        else if (pg->grab_leg && lat <= f.radius && h == want_h)        /* ползун у ног: наклон упёрся — всё равно огонь */
            btn |= BN_BTN_FIRE;
    }
    const int32_t dv = fvel - wk->speed, up = known ? 10 : 20;
    wk->speed += dv > up ? up : dv < -16 ? -16 : dv;
    out->ang = (uint16_t)(a >> 16);
    out->horiz = (int16_t)h;
    out->fvel = (int16_t)wk->speed;
    out->buttons = btn;
    wk->prev_buttons = btn;
}

/* DEVLOG #066: бот подхватывает игру с места игрока — шаг маршрута: из видимых точек «дойти» самая близкая, а из почти
 * так же близких (не дальше на 600) — самая ранняя (лишний круг безопасен: открытое он не закрывает); не видно ни
 * одной — ближайшая. */
void bn_walker_resume(bn_walker *wk, const bn_sim_state *s, int32_t p)
{
    const bn_world *w = s->world;
    const bn_player *pl = &s->players[p];
    const int32_t ex = (int32_t)(pl->x_q8 >> 8), ey = (int32_t)(pl->y_q8 >> 8), ez = bn_player_eye_z(pl);
    const int32_t eye_h = (int32_t)(pl->z_q8 >> 8) - ez;
    int32_t first = wk->cur, near = -1, vis = -1;
    int64_t dn = INT64_MAX, dv = INT64_MAX;
    static int64_t dist[256];
    static uint8_t seen[256];
    for (int32_t i = first; i < wk->nsteps && i < 256; ++i) {
        const bn_walk_step *st = &wk->steps[i];
        seen[i] = 0;
        dist[i] = INT64_MAX;
        if (st->op != BN_WALK_GOTO && st->op != BN_WALK_GOTO_TP) continue;
        const int64_t dx = st->x - ex, dy = st->y - ey;
        dist[i] = dx * dx + dy * dy;
        if (dist[i] < dn) { dn = dist[i]; near = i; }
        const int32_t sec = bn_updatesector(w, st->x, st->y, pl->sector);
        if (sec < 0 || !bn_cansee(w, ex, ey, ez, pl->sector, st->x, st->y, w->sectors[sec].floor.z - eye_h, sec)) continue;
        seen[i] = 1;
        if (dist[i] < dv) { dv = dist[i]; vis = i; }
    }
    int32_t pick = near;
    if (vis >= 0) {
        const int64_t lim = (int64_t)bn_isqrt64((uint64_t)dv) + 600;
        for (int32_t i = first; i < wk->nsteps && i < 256; ++i)
            if (seen[i] && dist[i] <= lim * lim) { pick = i; break; }
    }
    if (pick >= 0) wk->cur = pick;
    wk->timer = 0;
}

void bn_walker_input(bn_walker *wk, const bn_sim_state *s, int32_t p, bn_input *out)
{
    const bn_player *pl = &s->players[p];
    const bn_pgame *pg = &s->game.pl[p];
    const bn_world *w = s->world;
    memset(out, 0, sizeof *out);
    out->ang = (uint16_t)(pl->ang >> 16);
    if (wk->cur >= wk->nsteps || pg->dead) return;
    if (wk->careful) { careful_input(wk, s, p, out); return; }      /* DEVLOG #066 */
    const bn_walk_step *st = &wk->steps[wk->cur];
    const int in_water = pl->sector >= 0 && w->sectors[pl->sector].lotag == BN_LOTAG_WATER;

    /* DEVLOG #059: схватил зомби — отбиваться (E через тик: каждое нажатие — толчок) */
    if (pg->grab_by) {
        if (s->tick & 1) out->buttons = BN_BTN_USE;
        wk->prev_buttons = out->buttons;
        return;
    }
    /* бой: пистолет, лицом к врагу */
    bn_coord fx = 0, fy = 0;
    const int32_t foe = (st->op == BN_WALK_DIVE || st->op == BN_WALK_SURFACE || in_water) ? -1 : visible_enemy(s, p, &fx, &fy);
    if (foe >= 0) {
        out->ang = (uint16_t)(bn_atan2((int64_t)fy - (pl->y_q8 >> 8), (int64_t)fx - (pl->x_q8 >> 8)) >> 16);
        if (pg->weapon != BN_WPN_PISTOL) out->buttons |= BN_BTN_WEAPON1;
        else out->buttons |= BN_BTN_FIRE;
        wk->prev_buttons = out->buttons;
        return;
    }

    const int64_t px = pl->x_q8 >> 8, py = pl->y_q8 >> 8;
    switch (st->op) {
    case BN_WALK_GOTO:
    case BN_WALK_GOTO_TP: {
        if (st->op == BN_WALK_GOTO_TP && wk->timer == 0) wk->tp0 = pl->teleports;
        if (st->op == BN_WALK_GOTO_TP && pl->teleports != wk->tp0) { wk->cur++; wk->timer = 0; break; }
        bn_coord tx = st->x, ty = st->y;
        if (w->numportals > 0) apparent_point(w, pl->sector, st->x, st->y, &tx, &ty);   /* M8 */
        const int64_t dx = tx - px, dy = ty - py, d2 = dx * dx + dy * dy;
        if (st->op == BN_WALK_GOTO && d2 < 48 * 48) { wk->cur++; wk->timer = 0; wk->stuck_ticks = 0; break; }
        /* DEVLOG #050: шёл к месту нырка, а провалился в глубокую воду раньше — нырок сделан */
        if (in_water && wk->cur + 1 < wk->nsteps && wk->steps[wk->cur + 1].op == BN_WALK_DIVE) { wk->cur += 2; wk->timer = 0; break; }
        /* DEVLOG #063: курс — по точному положению (Q8): целые координаты округляются вниз, и после стены-портала с
         * поворотом курс «щёлкал» на долю градуса — кадр на шве прыгал */
        out->ang = (uint16_t)(bn_atan2(bn_shl64(ty, 8) - pl->y_q8, bn_shl64(tx, 8) - pl->x_q8) >> 16);
        out->fvel = d2 < 160 * 160 ? BN_INPUT_MAX / 3 : BN_INPUT_MAX;
        /* застрял: полсекунды почти на месте — шаг в сторону */
        if ((wk->timer & 31) == 0) {
            const int64_t mx = px - wk->last_x, my = py - wk->last_y;
            wk->stuck_ticks = (mx * mx + my * my < 16 * 16 && !in_water) ? wk->stuck_ticks + 32 : 0;
            wk->last_x = px;
            wk->last_y = py;
            if (wk->stuck_ticks >= 64) wk->strafe = 24;
        }
        if (wk->strafe > 0) { wk->strafe--; out->svel = ((wk->timer / 64) & 1) ? BN_INPUT_MAX : -BN_INPUT_MAX; }
        if (++wk->timer > 60 * 60) wk->failed = 1;
        break;
    }
    case BN_WALK_USE:
        out->ang = (uint16_t)(bn_angle_from_build(st->arg) >> 16);
        if (wk->timer++ == 1) out->buttons |= BN_BTN_USE;
        if (wk->timer > 2) { wk->cur++; wk->timer = 0; }
        break;
    case BN_WALK_WAIT:
        if (++wk->timer >= st->arg) { wk->cur++; wk->timer = 0; }
        break;
    case BN_WALK_DIVE:
        out->buttons |= BN_BTN_CROUCH;
        if (in_water) { wk->cur++; wk->timer = 0; }
        else if (++wk->timer > 180) wk->failed = 1;
        break;
    case BN_WALK_SURFACE:
        out->buttons |= BN_BTN_JUMP;
        if (!in_water) { wk->cur++; wk->timer = 0; }       /* над водой (M8: и через пол-портал WATER) */
        else if (++wk->timer > 60 * 20) wk->failed = 1;
        break;
    default:
        break;
    }
    wk->prev_buttons = out->buttons;
}

uint64_t bn_walkthrough_route(bn_sim_state *s, const bn_world *map, const bn_walk_step *route, int32_t n, uint64_t seed,
                              uint32_t max_ticks, bn_demo *rec, uint64_t *per_tick, bn_walk_result *res,
                              bn_replay_check_fn check, void *ctx)
{
    static bn_walker wk;
    bn_input in[BN_MAX_PLAYERS];
    memset(res, 0, sizeof *res);
    bn_world *w = bn_demo_work_world(map);
    if (!w) return 0;
    bn_sim_init(s, seed, 1);
    bn_sim_attach_world(s, w, NULL);
    bn_walker_init(&wk, route, n);
    uint64_t fold = BN_HASH_INIT;
    uint32_t t = 0;
    for (; t < max_ticks; ++t) {
        memset(in, 0, sizeof in);
        bn_walker_input(&wk, s, 0, &in[0]);
        if (rec) bn_demo_append(rec, in);
        bn_sim_tick(s, in);
        const uint64_t h = bn_sim_hash(s);
        if (per_tick) per_tick[t] = h;
        fold = bn_hash_u64(fold, h);
        if (check) check(ctx, s, t);
        if (s->game.level_done || s->game.pl[0].dead || wk.failed || bn_walker_route_done(&wk)) { ++t; break; }
    }
    res->ticks = t;
    res->level_done = s->game.level_done != 0;
    res->dead = s->game.pl[0].dead != 0;
    res->step = wk.cur;
    res->failed = wk.failed;
    res->route_done = bn_walker_route_done(&wk);
    res->kills = s->game.pl[0].kills;
    res->kills_total = s->game.kills_total;
    res->health = s->game.pl[0].health;
    res->secrets = s->game.pl[0].secrets;
    return fold;
}

uint64_t bn_walkthrough_run(bn_sim_state *s, const bn_world *map, uint64_t seed, uint32_t max_ticks,
                            bn_demo *rec, uint64_t *per_tick, bn_walk_result *res)
{
    int32_t n = 0;
    const bn_walk_step *route = bn_walk_route_slice(&n);
    return bn_walkthrough_route(s, map, route, n, seed, max_ticks, rec, per_tick, res, NULL, NULL);
}
