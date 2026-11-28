/* sw8_render.c — бэкенд SW8: стены по колонкам, полы и потолки строками, небо. */
#include "sw8_internal.h"
#include <stdlib.h>
#include <string.h>

bn_sw8_renderer *bn_sw8_renderer_create(const bn_tileset *ts, const bn_paldata *pd)
{
    bn_sw8_renderer *r = (bn_sw8_renderer *)calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->ts = ts;
    r->pd = pd;
    return r;
}

void bn_sw8_renderer_destroy(bn_sw8_renderer *r)
{
    if (!r) return;
    bn_sw8_renderer_destroy(r->child);
    free(r->scratch);
    free(r);
}

/* ---- колонки ---- */

typedef struct {
    const bn_tile *tile;
    int32_t        u;            /* столбец тайла (уже по маске) */
    bn_coord       zalign;       /* высота, к которой привязана строка 0 тайла */
    int32_t        yrepeat;
    int64_t        vpan_q16;     /* сдвиг по V в текселях, Q16 */
    int32_t        yflip;
    const uint8_t *shade;
} wall_part;

static void draw_wall_column(bn_sw8_renderer *r, int32_t x, int32_t y0, int32_t y1,
                             const wall_part *p, int64_t zpr_q16)
{
    if (y0 > y1) return;
    const bn_tile *t = p->tile;
    const uint32_t vmask = (1u << t->hlog) - 1u;
    const uint8_t *col = t->data + ((size_t)p->u << t->hlog);
    /* Z центра строки y0 (Q16) → V (Q16 текселя): 1 тексель = 1024/yrepeat Z-единиц */
    int64_t zc = ((int64_t)r->cam->z << 16) +
                 ((2 * (int64_t)y0 + 1 - 2 * (int64_t)r->view.horizon) * zpr_q16) / 2;
    int64_t v = ((zc - ((int64_t)p->zalign << 16)) * p->yrepeat) / 1024 + p->vpan_q16;
    int64_t dv = (zpr_q16 * p->yrepeat) / 1024;
    if (p->yflip) { v = -v; dv = -dv; }
    const uint8_t *sh = p->shade;
    const int32_t pitch = r->f->pitch;
    uint8_t *dst = r->f->pixels + (size_t)y0 * (size_t)pitch + (size_t)x;
    for (int32_t y = y0; y <= y1; ++y) {
        *dst = sh[col[(uint32_t)(v >> 16) & vmask]];
        v += dv;
        dst += pitch;
    }
    r->stats.wall_columns++;
}

/* Небо (BN_PLANE_PARALLAX) — цилиндр: тайл неба повторяется 4 раза по кругу (u — угол
 * колонки, точный, через bn_atan2), v — строка относительно горизонта. Наклон взгляда
 * (Y-shearing) сдвигает небо без искажений, как в Build. Середина тайла по высоте —
 * горизонт; xpan плоскости поворачивает небо (8.8 → старшие биты угла). */
static void draw_sky_column(bn_sw8_renderer *r, int32_t x, int32_t y0, int32_t y1, const bn_plane *pl)
{
    if (y0 > y1) return;
    const bn_tile *t = bn_tileset_get(r->ts, pl->picnum);
    const int32_t th = 1 << t->hlog;
    const uint32_t a = r->cam->ang + r->col_ang[x] + ((uint32_t)pl->xpan << 16);
    const uint32_t u = (a >> (32 - (t->wlog + 2))) & ((1u << t->wlog) - 1u);
    const uint8_t *col = t->data + ((size_t)u << t->hlog);
    const uint8_t *tab = bn_pal_lookup(r->pd, pl->pal, pl->shade);
    /* по вертикали небо растянуто, как в Build: верхняя половина тайла (от горизонта до
     * зенита тайла) покрывает 1,2 радиана (≈69°) — текселей на строку (h/2) / (1,2·focal_y) */
    const int64_t dv = bn_muldiv64((int64_t)th << 15, (int64_t)655360, r->view.focal_y_q16 * 12);
    int64_t v = ((int64_t)th << 15) + ((2 * (int64_t)y0 + 1 - 2 * (int64_t)r->view.horizon) * dv) / 2;
    const int32_t pitch = r->f->pitch;
    uint8_t *dst = r->f->pixels + (size_t)y0 * (size_t)pitch + (size_t)x;
    for (int32_t y = y0; y <= y1; ++y) {
        int64_t tv = v >> 16;
        if (tv < 0) tv = 0;
        if (tv > th - 1) tv = th - 1;
        *dst = tab[col[tv]];
        v += dv;
        dst += pitch;
    }
}

static void close_column(bn_sw8_renderer *r, int32_t x)
{
    r->umost[x] = 1;
    r->dmost[x] = 0;
    r->open--;
}


/* Силуэт стены: окно колонок [umost, dmost] после неё (закрытая колонка — пусто).
 * По силуэтам второй проход обрезает спрайты, а маскированная стена рисуется в своём проёме. */
static int32_t record_silhouette(bn_sw8_renderer *r, int32_t vwi)
{
    const bn_vis_wall *vw = &r->vis.walls[vwi];
    const int32_t n = vw->x2 - vw->x1 + 1;
    if (r->nsils >= BN_SW8_MAXSILS || r->sil_used + n > BN_SW8_SILPOOL) { r->stats.overflow = 1; return -1; }
    bn_sw8_sil *sl = &r->sils[r->nsils];
    sl->vwall = vwi;
    sl->x1 = vw->x1;
    sl->x2 = vw->x2;
    sl->off = r->sil_used;
    for (int32_t k = 0; k < n; ++k) {
        int32_t t = r->umost[vw->x1 + k], b = r->dmost[vw->x1 + k];
        if (t > b) { t = 1; b = 0; }
        r->sil_top[sl->off + k] = (int16_t)t;
        r->sil_bot[sl->off + k] = (int16_t)b;
    }
    r->sil_used += n;
    return r->nsils++;
}

static void draw_wall(bn_sw8_renderer *r, int32_t vwi)
{
    const bn_vis_wall *vw = &r->vis.walls[vwi];
    const bn_world  *w = r->w;
    const bn_wall   *wl = &w->walls[vw->wall];
    const bn_sector *sec = &w->sectors[vw->sector];
    const int32_t    ns = wl->nextsector;
    const bn_sector *nsec = ns >= 0 ? &w->sectors[ns] : NULL;
    const int        solid = ns < 0 || (wl->cstat & BN_WALL_ONEWAY);
    const int        csky = (sec->ceiling.stat & BN_PLANE_PARALLAX) != 0;
    const int        fsky = (sec->floor.stat & BN_PLANE_PARALLAX) != 0;
    const int        both_csky = nsec && csky && (nsec->ceiling.stat & BN_PLANE_PARALLAX);
    const int        both_fsky = nsec && fsky && (nsec->floor.stat & BN_PLANE_PARALLAX);
    const int32_t    factor = bn_sw8i_vis_factor(sec->visibility);
    const int        align = (wl->cstat & BN_WALL_ALIGN_BOTTOM) != 0;

    /* верх (или вся глухая стена) */
    const bn_wall *up_src = wl;
    int32_t up_pic = (solid && ns >= 0) ? wl->overpicnum : wl->picnum;
    bn_coord up_align;
    if (ns < 0)      up_align = align ? sec->floor.z : sec->ceiling.z;
    else             up_align = align ? sec->ceiling.z : nsec->ceiling.z;
    /* низ портала: при BOTTOM_SWAP — текстура, сдвиги и флаги стены по ту сторону */
    const bn_wall *lo_src = wl;
    if (!solid && (wl->cstat & BN_WALL_BOTTOM_SWAP) && wl->nextwall >= 0) lo_src = &w->walls[wl->nextwall];
    const int lo_alignbit = (lo_src->cstat & BN_WALL_ALIGN_BOTTOM) != 0;
    bn_coord lo_align = nsec ? (lo_alignbit ? sec->ceiling.z : nsec->floor.z) : 0;

    wall_part up, lo;
    up.tile = bn_tileset_get(r->ts, up_pic);
    /* зеркало: глухая стена с тайлом BN_TILE_MIRROR, пока не исчерпана глубина рекурсии */
    bn_sw8_sil *mirror = NULL;
    if (ns < 0 && (up.tile->flags & BN_TILE_MIRROR) && r->depth < BN_SW8_MIRROR_DEPTH) {
        const int32_t n = vw->x2 - vw->x1 + 1;
        if (r->nmirrors < BN_SW8_MAXMIRRORS && r->sil_used + n <= BN_SW8_SILPOOL) {
            mirror = &r->mirrors[r->nmirrors++];
            mirror->vwall = vwi;
            mirror->x1 = vw->x1;
            mirror->x2 = vw->x2;
            mirror->off = r->sil_used;
            for (int32_t k = 0; k < n; ++k) { r->sil_top[mirror->off + k] = 1; r->sil_bot[mirror->off + k] = 0; }
            r->sil_used += n;
        } else {
            r->stats.overflow = 1;
        }
    }
    up.zalign = up_align;
    up.yrepeat = up_src->yrepeat;
    up.vpan_q16 = (int64_t)up_src->ypan << up.tile->hlog;      /* ypan/65536 высоты тайла */
    up.yflip = (up_src->cstat & BN_WALL_YFLIP) != 0;
    lo.tile = bn_tileset_get(r->ts, lo_src->picnum);
    lo.zalign = lo_align;
    lo.yrepeat = lo_src->yrepeat;
    lo.vpan_q16 = (int64_t)lo_src->ypan << lo.tile->hlog;
    lo.yflip = (lo_src->cstat & BN_WALL_YFLIP) != 0;

    int any_open = 0;
    for (int32_t x = vw->x1; x <= vw->x2; ++x) {
        const int32_t um = r->umost[x], dm = r->dmost[x];
        if (um > dm) continue;
        bn_vis_hit hit;
        bn_vis_column_hit(&r->vis, vw, x, &hit);
        const int64_t d = hit.depth_q8;
        const bn_coord cz = bn_plane_z_at(w, vw->sector, &sec->ceiling, hit.px, hit.py);
        const bn_coord fz = bn_plane_z_at(w, vw->sector, &sec->floor, hit.px, hit.py);
        const int32_t cy = bn_sw8i_row_of_z(r, cz, d), fy = bn_sw8i_row_of_z(r, fz, d);

        /* потолок [um, cb], пол [ft, dm], между ними — стена или окно портала [mt, mb] */
        const int32_t cb = bn_min32(cy - 1, dm);
        const int32_t ft = bn_max32(bn_max32(fy, um), cb + 1);
        if (cb >= um) {
            if (csky) draw_sky_column(r, x, um, cb, &sec->ceiling);
            else { r->ctop[x] = um; r->cbot[x] = cb; }
        }
        if (ft <= dm) {
            if (fsky) draw_sky_column(r, x, ft, dm, &sec->floor);
            else { r->ftop[x] = ft; r->fbot[x] = dm; }
        }
        const int32_t mt = bn_max32(um, cb + 1), mb = bn_min32(dm, ft - 1);
        const int64_t zpr = bn_muldiv64(d, (int64_t)1 << 28, r->view.focal_y_q16);

        if (solid) {
            if (mirror) {
                r->sil_top[mirror->off + x - vw->x1] = (int16_t)mt;
                r->sil_bot[mirror->off + x - vw->x1] = (int16_t)mb;
            } else if (mt <= mb) {
                up.u = bn_sw8i_wall_u(up.tile, hit.t_q16, wl->xrepeat, up_src->xpan, up_src->cstat);
                up.shade = bn_sw8i_shade(r, up_src->pal, up_src->shade, d, factor);
                draw_wall_column(r, x, mt, mb, &up, zpr);
            }
            close_column(r, x);
            continue;
        }

        const bn_coord ncz = bn_plane_z_at(w, ns, &nsec->ceiling, hit.px, hit.py);
        const bn_coord nfz = bn_plane_z_at(w, ns, &nsec->floor, hit.px, hit.py);
        const int32_t ncy = bn_sw8i_row_of_z(r, ncz, d), nfy = bn_sw8i_row_of_z(r, nfz, d);
        /* верхняя ступень [mt, ub] */
        const int32_t ub = bn_min32(ncy - 1, mb);
        if (ub >= mt) {
            if (both_csky) draw_sky_column(r, x, mt, ub, &sec->ceiling);
            else {
                up.u = bn_sw8i_wall_u(up.tile, hit.t_q16, wl->xrepeat, up_src->xpan, up_src->cstat);
                up.shade = bn_sw8i_shade(r, up_src->pal, up_src->shade, d, factor);
                draw_wall_column(r, x, mt, ub, &up, zpr);
            }
        }
        const int32_t nt = bn_max32(mt, ub + 1);
        /* нижняя ступень [lt, mb] */
        const int32_t lt = bn_max32(nfy, nt);
        if (lt <= mb) {
            if (both_fsky) draw_sky_column(r, x, lt, mb, &sec->floor);
            else {
                lo.u = bn_sw8i_wall_u(lo.tile, hit.t_q16, wl->xrepeat, lo_src->xpan, lo_src->cstat);
                lo.shade = bn_sw8i_shade(r, lo_src->pal, lo_src->shade, d, factor);
                draw_wall_column(r, x, lt, mb, &lo, zpr);
            }
        }
        const int32_t nb = bn_min32(mb, lt - 1);
        if (nt > nb) {
            close_column(r, x);
        } else {
            r->umost[x] = nt;
            r->dmost[x] = nb;
            any_open = 1;
        }
    }
    if (!solid && any_open) bn_vis_scan_sector(&r->vis, ns);
    int32_t sil = record_silhouette(r, vwi);
    if (sil >= 0 && !solid && (wl->cstat & BN_WALL_MASKED) && any_open) {
        if (r->nmasks < BN_SW8_MAXMASKS) r->masks[r->nmasks++] = sil;
        else r->stats.overflow = 1;
    }
}

/* ---- полы и потолки ---- */

typedef struct {
    const bn_tile *tile;
    bn_coord       pz;          /* высота плоскости над (под) камерой */
    int32_t        shade, factor, pal;
    uint16_t       stat, xpan, ypan;
    /* наклон: dz по направлениям взгляда (вперёд, вправо), Z-единиц на единицу XY, Q16 */
    int32_t        sloped;
    int64_t        gf_q16, gr_q16;
    /* выравнивание по первой стене (BN_PLANE_ALIGN): начало, единичное направление (Q16),
     * растяжение вдоль наклона (Q16, 65536 — нет) */
    int32_t        align;
    int64_t        ox_q16, oy_q16, ax_q16, ay_q16, stretch_q16;
} plane_ctx;

/* Текстурные координаты (Q16 текселей) из мировой точки (Q16 единиц), без сдвига начала. */
static void plane_tex(const plane_ctx *pc, int64_t wx, int64_t wy, int64_t *tu, int64_t *tv)
{
    if (pc->align) {
        int64_t u = (wx * pc->ax_q16 + wy * pc->ay_q16) >> 16;
        int64_t v = (wy * pc->ax_q16 - wx * pc->ay_q16) >> 16;
        wx = u;
        wy = (v * pc->stretch_q16) >> 16;
    }
    /* тексель пола — 16 единиц мира (8 при DOUBLE) */
    const int sh = (pc->stat & BN_PLANE_DOUBLE) ? 3 : 4;
    *tu = wx >> sh;
    *tv = wy >> sh;
    if (pc->stat & BN_PLANE_SWAPXY) { int64_t t = *tu; *tu = *tv; *tv = t; }
    if (pc->stat & BN_PLANE_XFLIP) *tu = -*tu;
    if (pc->stat & BN_PLANE_YFLIP) *tv = -*tv;
}

static void draw_span_flat(bn_sw8_renderer *r, const plane_ctx *pc, int32_t y, int32_t xa, int32_t xb)
{
    const bn_view *vw = &r->view;
    const int64_t den = 2 * (int64_t)y + 1 - 2 * (int64_t)vw->horizon;     /* нечётно: не 0 */
    const int64_t dz = (int64_t)pc->pz - r->cam->z;
    /* глубина строки: dz/16 · focal_y / ((y + ½) − horizon), Q8 */
    int64_t d = bn_muldiv64(dz, vw->focal_y_q16, 2048 * den);
    if (d <= 0 || d > BN_SW8_FAR_Q8) d = BN_SW8_FAR_Q8;               /* луч не пересекает плоскость */
    if (d < BN_VIS_NEAR) d = BN_VIS_NEAR;

    /* мировая точка центра пикселя xa и шаг на пиксель (Q16 единиц мира) */
    const int64_t sx = 2 * (int64_t)xa + 1 - 2 * (int64_t)vw->cx;
    const int64_t rr = (d * sx) / (2 * (int64_t)vw->focal);
    int64_t wx = ((int64_t)r->cam->x << 16) + ((d * vw->cos_q16 - rr * vw->sin_q16) >> BN_VIS_Q) - pc->ox_q16;
    int64_t wy = ((int64_t)r->cam->y << 16) + ((d * vw->sin_q16 + rr * vw->cos_q16) >> BN_VIS_Q) - pc->oy_q16;
    int64_t dwx = -(d * vw->sin_q16) / ((int64_t)vw->focal << BN_VIS_Q);
    int64_t dwy = (d * vw->cos_q16) / ((int64_t)vw->focal << BN_VIS_Q);

    int64_t tu, tv, du, dv, t0u, t0v;
    plane_tex(pc, wx, wy, &tu, &tv);
    plane_tex(pc, 0, 0, &t0u, &t0v);
    plane_tex(pc, dwx, dwy, &du, &dv);
    du -= t0u; dv -= t0v;
    tu += (int64_t)pc->xpan << 8;
    tv += (int64_t)pc->ypan << 8;

    const bn_tile *t = pc->tile;
    const uint32_t umask = (1u << t->wlog) - 1u, vmask = (1u << t->hlog) - 1u;
    const int hl = t->hlog;
    const uint8_t *data = t->data;
    const uint8_t *tab = bn_sw8i_shade(r, pc->pal, pc->shade, d, pc->factor);
    uint8_t *dst = r->f->pixels + (size_t)y * (size_t)r->f->pitch + (size_t)xa;
    for (int32_t x = xa; x <= xb; ++x) {
        uint32_t u = (uint32_t)(tu >> 16) & umask, v = (uint32_t)(tv >> 16) & vmask;
        *dst++ = tab[data[(u << hl) | v]];
        tu += du;
        tv += dv;
    }
    r->stats.spans++;
}

/* Строка наклонной плоскости. Пересечение луча пикселя с плоскостью:
 *   f · (k_y − g_f − g_r·X/F) = z_плоскости(камера) − z_камеры,
 * где X = 2x+1−2cx, F = 2·focal, k_y = 16·(y+½−horizon)/focal_y. Знаменатель линеен по X,
 * поэтому по строке он меняется на постоянный шаг, а глубина — одно деление на пиксель
 * (точная перспектива, как у slopevlin в Build, но без приближённого обратного). Тень —
 * по глубине каждого пикселя. */
static void draw_span_slope(bn_sw8_renderer *r, const plane_ctx *pc, int32_t y, int32_t xa, int32_t xb)
{
    const bn_view *vw = &r->view;
    const int64_t F = 2 * (int64_t)vw->focal;
    const int64_t Y = 2 * (int64_t)y + 1 - 2 * (int64_t)vw->horizon;
    const int64_t ky_q16 = bn_muldiv64(Y, (int64_t)1 << 35, vw->focal_y_q16);   /* 16·Y/(2·fy), Q16 */
    const int64_t dz0 = (int64_t)pc->pz - r->cam->z;
    int64_t X = 2 * (int64_t)xa + 1 - 2 * (int64_t)vw->cx;
    int64_t den = (ky_q16 - pc->gf_q16) * F - pc->gr_q16 * X;
    const int64_t dden = -2 * pc->gr_q16;
    const bn_tile *t = pc->tile;
    const uint32_t umask = (1u << t->wlog) - 1u, vmask = (1u << t->hlog) - 1u;
    const int hl = t->hlog;
    const uint8_t *data = t->data;
    const int64_t camx = ((int64_t)r->cam->x << 16) - pc->ox_q16, camy = ((int64_t)r->cam->y << 16) - pc->oy_q16;
    const int64_t pu = (int64_t)pc->xpan << 8, pv = (int64_t)pc->ypan << 8;
    uint8_t *dst = r->f->pixels + (size_t)y * (size_t)r->f->pitch + (size_t)xa;
    for (int32_t x = xa; x <= xb; ++x) {
        int64_t d = den != 0 ? bn_muldiv64(dz0, F << 24, den) : BN_SW8_FAR_Q8;
        if (d <= 0 || d > BN_SW8_FAR_Q8) d = BN_SW8_FAR_Q8;
        if (d < BN_VIS_NEAR) d = BN_VIS_NEAR;
        const int64_t rr = (d * X) / F;
        int64_t tu, tv;
        plane_tex(pc, camx + ((d * vw->cos_q16 - rr * vw->sin_q16) >> BN_VIS_Q),
                  camy + ((d * vw->sin_q16 + rr * vw->cos_q16) >> BN_VIS_Q), &tu, &tv);
        tu += pu;
        tv += pv;
        const uint8_t *tab = bn_sw8i_shade(r, pc->pal, pc->shade, d, pc->factor);
        *dst++ = tab[data[(((uint32_t)(tu >> 16) & umask) << hl) | ((uint32_t)(tv >> 16) & vmask)]];
        X += 2;
        den += dden;
    }
    r->stats.spans++;
}

static void draw_span(bn_sw8_renderer *r, const plane_ctx *pc, int32_t y, int32_t xa, int32_t xb)
{
    if (pc->sloped) draw_span_slope(r, pc, y, xa, xb);
    else draw_span_flat(r, pc, y, xa, xb);
}

/* Перевод вертикальных диапазонов [top[x], bot[x]] (x1..x2) в горизонтальные строки:
 * идём по колонкам и сравниваем диапазоны соседних колонок; строки, которые ушли из
 * диапазона, закрываются, новые — открываются (span начинается в текущей колонке). */
static void make_spans(bn_sw8_renderer *r, int32_t x1, int32_t x2,
                       const int32_t *top, const int32_t *bot, const plane_ctx *pc)
{
    int32_t pt = 1, pb = 0;                      /* предыдущий диапазон: пустой */
    int32_t *start = r->spanstart;
    for (int32_t x = x1; x <= x2 + 1; ++x) {
        int32_t ct = 1, cb = 0;
        if (x <= x2) { ct = top[x]; cb = bot[x]; }
        const int pe = pt > pb, ce = ct > cb;
        if (!pe) {
            if (ce) {
                for (int32_t y = pt; y <= pb; ++y) draw_span(r, pc, y, start[y], x - 1);
            } else {
                for (int32_t y = pt; y <= pb && y < ct; ++y) draw_span(r, pc, y, start[y], x - 1);
                for (int32_t y = bn_max32(pt, cb + 1); y <= pb; ++y) draw_span(r, pc, y, start[y], x - 1);
            }
        }
        if (!ce) {
            if (pe) {
                for (int32_t y = ct; y <= cb; ++y) start[y] = x;
            } else {
                for (int32_t y = ct; y <= cb && y < pt; ++y) start[y] = x;
                for (int32_t y = bn_max32(ct, pb + 1); y <= cb; ++y) start[y] = x;
            }
        }
        pt = ct;
        pb = cb;
    }
}

static void plane_setup(const bn_sw8_renderer *r, int32_t s, const bn_plane *pl, plane_ctx *pc)
{
    const bn_world *w = r->w;
    const bn_sector *sec = &w->sectors[s];
    memset(pc, 0, sizeof *pc);
    pc->tile = bn_tileset_get(r->ts, pl->picnum);
    pc->pz = bn_plane_z_at(w, s, pl, r->cam->x, r->cam->y);
    pc->shade = pl->shade;
    pc->pal = pl->pal;
    pc->factor = bn_sw8i_vis_factor(sec->visibility);
    pc->stat = pl->stat;
    pc->xpan = pl->xpan;
    pc->ypan = pl->ypan;
    pc->stretch_q16 = 65536;

    const bn_wall *w0 = &w->walls[sec->wallptr], *w1 = &w->walls[w0->point2];
    const int64_t ex = (int64_t)w1->x - w0->x, ey = (int64_t)w1->y - w0->y;
    const int64_t len = (int64_t)bn_isqrt64((uint64_t)(ex * ex + ey * ey));
    if (len == 0) return;
    if ((pl->stat & BN_PLANE_SLOPED) && pl->heinum != 0) {
        /* z = z0 + heinum·((w1−w0) × (p−w0)) / (len·256): градиент по X и Y, Q16 */
        const int64_t ga = -((int64_t)pl->heinum * ey * 256) / len;
        const int64_t gb = ((int64_t)pl->heinum * ex * 256) / len;
        pc->gf_q16 = (ga * r->view.cos_q16 + gb * r->view.sin_q16) >> 16;
        pc->gr_q16 = (gb * r->view.cos_q16 - ga * r->view.sin_q16) >> 16;
        pc->sloped = 1;
    }
    if (pl->stat & BN_PLANE_ALIGN) {
        /* ось U — вдоль первой стены, начало — её первая точка (как «relative» в Build);
         * на наклоне V растягивается на √(1 + (heinum/4096)²) — тексели по поверхности */
        pc->align = 1;
        pc->ox_q16 = (int64_t)w0->x << 16;
        pc->oy_q16 = (int64_t)w0->y << 16;
        pc->ax_q16 = (ex << 16) / len;
        pc->ay_q16 = (ey << 16) / len;
        if (pc->sloped) {
            const int64_t hn = pl->heinum;
            pc->stretch_q16 = ((int64_t)bn_isqrt64((uint64_t)(4096 * 4096 + hn * hn)) << 16) / 4096;
        }
    }
}

static void draw_bunch(bn_sw8_renderer *r, int32_t bi)
{
    bn_vis *v = &r->vis;
    const int32_t x1 = v->bunches[bi].x1, x2 = v->bunches[bi].x2;
    const int32_t first = v->bunches[bi].first;
    const int32_t s = v->walls[first].sector;
    for (int32_t x = x1; x <= x2; ++x) {
        r->ctop[x] = 1; r->cbot[x] = 0;
        r->ftop[x] = 1; r->fbot[x] = 0;
    }
    for (int32_t i = first; i >= 0; i = v->walls[i].next) draw_wall(r, i);

    const bn_sector *sec = &r->w->sectors[s];
    plane_ctx pc;
    if (!(sec->ceiling.stat & BN_PLANE_PARALLAX)) {
        plane_setup(r, s, &sec->ceiling, &pc);
        make_spans(r, x1, x2, r->ctop, r->cbot, &pc);
    }
    if (!(sec->floor.stat & BN_PLANE_PARALLAX)) {
        plane_setup(r, s, &sec->floor, &pc);
        make_spans(r, x1, x2, r->ftop, r->fbot, &pc);
    }
    r->stats.bunches++;
}

static void render_into(bn_sw8_renderer *r, bn_frame8 *f, const bn_world *w, const bn_camera *cam,
                        const bn_sw8_opts *opts, const int16_t *win_top, const int16_t *win_bot);

/* Вид в зеркале (как preparemirror / completemirror в Build, реализация своя): камера
 * отражается относительно прямой стены (позиция и угол), вид рисуется дочерним
 * рендерером в окно, отражённое по горизонтали, начиная с сектора зеркала (сама стена
 * для отражённой камеры — задняя грань), и копируется обратно с отражением по X. */
static void draw_mirror(bn_sw8_renderer *r, const bn_sw8_sil *m)
{
    const bn_world *w = r->w;
    const int32_t W = r->view.w, H = r->view.h;
    if (!r->child) {
        r->child = bn_sw8_renderer_create(r->ts, r->pd);
        if (!r->child) { r->stats.overflow = 1; return; }
    }
    const size_t need = (size_t)W * (size_t)H;
    if (r->scratch_size < need) {
        free(r->scratch);
        r->scratch = (uint8_t *)malloc(need);
        r->scratch_size = r->scratch ? need : 0;
        if (!r->scratch) { r->stats.overflow = 1; return; }
    }
    const bn_vis_wall *vw = &r->vis.walls[m->vwall];
    const bn_wall *a = &w->walls[vw->wall], *b = &w->walls[a->point2];
    const int64_t dx = (int64_t)b->x - a->x, dy = (int64_t)b->y - a->y, len2 = dx * dx + dy * dy;
    if (len2 == 0) return;
    const int64_t dot = ((int64_t)r->cam->x - a->x) * dx + ((int64_t)r->cam->y - a->y) * dy;
    bn_camera rc = *r->cam;
    rc.x = (bn_coord)(2 * (int64_t)a->x + 2 * bn_muldiv64(dx, dot, len2) - r->cam->x);
    rc.y = (bn_coord)(2 * (int64_t)a->y + 2 * bn_muldiv64(dy, dot, len2) - r->cam->y);
    rc.ang = 2 * bn_atan2(dy, dx) - r->cam->ang;
    rc.sector = vw->sector;

    /* окно: колонки зеркала, отражённые по X; остальное закрыто */
    /* окно кладётся в пул силуэтов ребёнка: render_into копирует его в umost/dmost раньше,
     * чем начнёт записывать туда свои силуэты */
    int16_t *wt = r->child->sil_top, *wb = r->child->sil_bot;
    for (int32_t x = 0; x < W; ++x) { wt[x] = 1; wb[x] = 0; }
    for (int32_t x = m->x1; x <= m->x2; ++x) {
        wt[W - 1 - x] = r->sil_top[m->off + x - m->x1];
        wb[W - 1 - x] = r->sil_bot[m->off + x - m->x1];
    }
    bn_frame8 sf = { r->scratch, W, H, W };
    bn_sw8_opts o;
    o.no_clear = 1;
    o.clear_color = 0;
    r->child->depth = r->depth + 1;
    r->child->square_pixels = r->square_pixels;
    render_into(r->child, &sf, w, &rc, &o, wt, wb);
    r->stats.mirrors += 1 + r->child->stats.mirrors;
    r->stats.mirror_depth = bn_max32(r->stats.mirror_depth, bn_max32(r->depth + 1, r->child->stats.mirror_depth));
    r->stats.sprites += r->child->stats.sprites;

    /* обратно с отражением по X, только строки зеркала */
    for (int32_t x = m->x1; x <= m->x2; ++x) {
        const int32_t y0 = r->sil_top[m->off + x - m->x1], y1 = r->sil_bot[m->off + x - m->x1];
        const uint8_t *src = r->scratch + (W - 1 - x);
        uint8_t *dst = r->f->pixels + x;
        for (int32_t y = y0; y <= y1; ++y) dst[(size_t)y * (size_t)r->f->pitch] = src[(size_t)y * (size_t)W];
    }
}

/* Нарисовать вид. win_top/win_bot — начальное окно колонок (NULL — весь экран). */
static void render_into(bn_sw8_renderer *r, bn_frame8 *f, const bn_world *w, const bn_camera *cam,
                        const bn_sw8_opts *opts, const int16_t *win_top, const int16_t *win_bot)
{
    const int32_t W = bn_min32(f->width, BN_SW8_MAXW), H = bn_min32(f->height, BN_SW8_MAXH);
    memset(&r->stats, 0, sizeof(r->stats));
    if (!opts || !opts->no_clear) {
        uint8_t c = opts ? opts->clear_color : 0;
        for (int32_t y = 0; y < f->height; ++y) memset(f->pixels + (size_t)y * (size_t)f->pitch, c, (size_t)f->width);
    }
    r->w = w;
    r->cam = cam;
    r->f = f;
    bn_view_setup(&r->view, cam, W, H);
    if (r->square_pixels) r->view.focal_y_q16 = (int64_t)r->view.focal << 16;
    r->fy16 = r->view.focal_y_q16 * 16;
    r->open = 0;
    for (int32_t x = 0; x < W; ++x) {
        r->umost[x] = win_top ? win_top[x] : 0;
        r->dmost[x] = win_bot ? win_bot[x] : H - 1;
        if (r->umost[x] <= r->dmost[x]) r->open++;
        r->col_ang[x] = bn_atan2(2 * (int64_t)x + 1 - 2 * (int64_t)r->view.cx, 2 * (int64_t)r->view.focal);
    }
    r->nsils = r->sil_used = r->nmasks = r->nvspr = r->nmirrors = 0;

    if (cam->sector >= 0 && cam->sector < w->numsectors && W > 0 && H > 0) {
        bn_vis_begin(&r->vis, w, cam, &r->view);
        bn_vis_scan_sector(&r->vis, cam->sector);
        while (r->open > 0) {
            int32_t b = bn_vis_pick_closest(&r->vis);
            if (b < 0) break;
            draw_bunch(r, b);
            bn_vis_kill(&r->vis, b);
        }
        for (int32_t i = 0; i < r->nmirrors; ++i) draw_mirror(r, &r->mirrors[i]);
        bn_sw8i_draw_masks(r);
        r->stats.sectors = r->vis.sectors_scanned;
        r->stats.walls = r->vis.nwalls;
        if (r->vis.overflow) r->stats.overflow = 1;
    }
    r->stats.open_columns = r->open;
}

void bn_sw8_render_view(bn_sw8_renderer *r, bn_frame8 *f, const bn_world *w,
                        const bn_camera *cam, const bn_sw8_opts *opts, bn_sw8_stats *stats)
{
    r->depth = 0;
    r->square_pixels = 0;
    render_into(r, f, w, cam, opts, NULL, NULL);
    if (stats) *stats = r->stats;
}

int bn_sw8_render_to_tile(bn_sw8_renderer *r, bn_tile *t, const bn_world *w, const bn_camera *cam)
{
    const int32_t tw = 1 << t->wlog, th = 1 << t->hlog;
    if (tw > BN_SW8_MAXW || th > BN_SW8_MAXH) return -1;
    uint8_t *buf = (uint8_t *)malloc((size_t)tw * (size_t)th);
    if (!buf) return -1;
    bn_frame8 f = { buf, tw, th, tw };
    r->depth = 0;
    r->square_pixels = 1;
    render_into(r, &f, w, cam, NULL, NULL, NULL);
    r->square_pixels = 0;
    for (int32_t u = 0; u < tw; ++u)
        for (int32_t v = 0; v < th; ++v) t->data[((size_t)u << t->hlog) | (size_t)v] = buf[(size_t)v * (size_t)tw + (size_t)u];
    free(buf);
    return 0;
}

int32_t bn_sw8_update_viewscreens(bn_sw8_renderer *r, bn_tileset *ts, const bn_world *w)
{
    int32_t n = 0;
    for (int32_t i = 0; i < w->sprite_hiwater; ++i) {
        const bn_sprite *sp = &w->sprites[i];
        if (!bn_sprite_is_used(w, i) || sp->lotag != BN_LOTAG_VIEWCAM) continue;
        if (sp->hitag < 0 || sp->hitag >= ts->count) continue;
        bn_camera c;
        c.x = sp->x; c.y = sp->y; c.z = sp->z;
        c.ang = sp->ang;
        c.horiz = 0;
        c.sector = sp->sectnum;
        if (bn_sw8_render_to_tile(r, &ts->tiles[sp->hitag], w, &c) == 0) ++n;
    }
    return n;
}
