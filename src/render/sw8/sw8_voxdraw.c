/*
 * sw8_voxdraw.c — воксельный спрайт в SW8 (M9.6, ADR-0014): для каждого пикселя рамки модели
 * луч пикселя переводится в пространство модели и идёт по её сетке (Amanatides & Woo, «A Fast
 * Voxel Traversal Algorithm», 1987) до первой лицевой грани — перехода «пусто → полно». Всё в
 * целых: координаты модели — Q24 вокселя, параметр луча — глубина Q16 единиц. Так модель — точные
 * кубы (как сетка GPU), а кадр одинаков на native и wasm.
 *
 * Отсечение — как у спрайта-«лица»: окно колонок по силуэтам стен, перед которыми не стоит точка
 * спрайта; точка грани выше потолка или ниже пола своего сектора не рисуется — луч идёт дальше,
 * к следующей лицевой грани (у GPU — тот же отброс фрагмента при отсечённых задних гранях).
 * Тень: тень спрайта + глубина его центра (как у всех спрайтов) + тень грани + AO углов грани
 * (билинейно в точке попадания).
 */
#include "sw8_internal.h"

#define VQ 24      /* дробные биты координат модели */
#define TQ 16      /* дробные биты параметра луча (глубина, единицы) */

static inline int64_t max64(int64_t a, int64_t b) { return a > b ? a : b; }
static inline int64_t min64(int64_t a, int64_t b) { return a < b ? a : b; }

void bn_sw8i_draw_voxel(bn_sw8_renderer *r, const bn_sw8_vspr *vs, const bn_voxmodel *m)
{
    const bn_world *w = r->w;
    const bn_sprite *sp = &w->sprites[vs->sprite];
    const bn_view *vw = &r->view;
    const bn_camera *cam = r->cam;
    const int64_t ca = bn_cos_lerp(sp->ang), sa = bn_sin_lerp(sp->ang);    /* Q30 */
    const int64_t xr = sp->xrepeat;                                        /* воксель по XY — xrepeat/4 единиц */
    const int64_t vz = (int64_t)sp->yrepeat * 4;                           /* воксель по Z — Z-единиц */
    if (xr <= 0 || vz <= 0) return;
    int64_t zb = sp->z;                                                    /* низ модели */
    if (sp->cstat & BN_SPR_CENTER) zb += ((int64_t)m->sz * vz) / 2;
    const int64_t size[3] = { m->sx, m->sy, m->sz };

    /* ---- рамка: 8 углов модели на экране (угол за ближней плоскостью — весь экран) ---- */
    int64_t sxmin = INT64_MAX, sxmax = INT64_MIN, symin = INT64_MAX, symax = INT64_MIN;
    int behind = 0;
    for (int32_t k = 0; k < 8; ++k) {
        const int64_t mx = (k & 1) ? (int64_t)m->sx << 8 : 0, my = (k & 2) ? (int64_t)m->sy << 8 : 0;
        const int64_t dxw = ((mx - m->pivx_q8) * xr) / 4, dyw = ((my - m->pivy_q8) * xr) / 4;   /* Q8 единиц */
        const int64_t wx = bn_shl64(sp->x, 8) + ((dxw * ca - dyw * sa) >> 30);
        const int64_t wy = bn_shl64(sp->y, 8) + ((dxw * sa + dyw * ca) >> 30);
        const int64_t wz = zb - ((k & 4) ? (int64_t)m->sz * vz : 0);
        const int64_t ddx = wx - bn_shl64(cam->x, 8), ddy = wy - bn_shl64(cam->y, 8);
        const int64_t f = (ddx * vw->cos_q30 + ddy * vw->sin_q30) >> 30;
        const int64_t rr = (ddy * vw->cos_q30 - ddx * vw->sin_q30) >> 30;
        if (f < BN_VIS_NEAR) { behind = 1; continue; }
        const int64_t sx = ((int64_t)vw->cx << 16) + bn_muldiv64(rr, (int64_t)vw->focal << 16, f);
        const int64_t sy = bn_sw8i_y_of_z(r, (bn_coord)wz, f);
        if (sx < sxmin) sxmin = sx;
        if (sx > sxmax) sxmax = sx;
        if (sy < symin) symin = sy;
        if (sy > symax) symax = sy;
    }
    int32_t x1, x2, y1, y2;
    if (behind) { x1 = 0; x2 = vw->w - 1; y1 = 0; y2 = vw->h - 1; }
    else {
        if (sxmin == INT64_MAX) return;
        x1 = bn_max32((int32_t)max64((sxmin >> 16) - 1, -1), 0);
        x2 = bn_min32((int32_t)min64((sxmax >> 16) + 1, vw->w), vw->w - 1);
        y1 = bn_max32((int32_t)max64((symin >> 16) - 1, -1), 0);
        y2 = bn_min32((int32_t)min64((symax >> 16) + 1, vw->h), vw->h - 1);
    }
    if (x1 > x2 || y1 > y2) return;
    bn_sw8i_clip_point(r, x1, x2, y1, y2, sp->x, sp->y, vs->f);

    /* ---- камера в модели (Q24) ---- */
    int64_t m0[3];
    {
        const int64_t dx = (int64_t)cam->x - sp->x, dy = (int64_t)cam->y - sp->y;
        const int64_t fwd = dx * ca + dy * sa, side = dy * ca - dx * sa;               /* Q30 единиц */
        m0[0] = ((int64_t)m->pivx_q8 << 16) + (((fwd * 4) / xr) >> 6);
        m0[1] = ((int64_t)m->pivy_q8 << 16) + (((side * 4) / xr) >> 6);
        m0[2] = bn_shl64(zb - cam->z, VQ) / vz;
    }
    /* пол и потолок своего сектора в точке спрайта */
    const bn_sector *sec = &w->sectors[sp->sectnum];
    const int64_t ceilz = (sec->ceiling.stat & BN_PLANE_PARALLAX) ? INT64_MIN
                        : (int64_t)bn_plane_z_at(w, sp->sectnum, &sec->ceiling, sp->x, sp->y);
    const int64_t floorz = (sec->floor.stat & BN_PLANE_PARALLAX) ? INT64_MAX
                         : (int64_t)bn_plane_z_at(w, sp->sectnum, &sec->floor, sp->x, sp->y);
    const int32_t base = sp->shade + (int32_t)(((vs->f >> BN_VIS_Q) * bn_sw8i_vis_factor(sec->visibility)) >> 12);
    const int mode = !(sp->cstat & BN_SPR_TRANS) ? 0 : ((sp->cstat & BN_SPR_TRANS_REV) ? 2 : 1);
    const uint8_t (*tr)[256] = r->pd->transluc;
    const int32_t pitch = r->f->pitch;
    const int64_t tnear = (int64_t)BN_VIS_NEAR << (TQ - BN_VIS_Q);
    const int32_t maxsteps = m->sx + m->sy + m->sz + 4;

    for (int32_t x = x1; x <= x2; ++x) {
        const int32_t ya = bn_max32(r->clip_top[x], y1), yb = bn_min32(r->clip_bot[x], y2);
        if (ya > yb) continue;
        /* луч колонки на единицу глубины: мир (Q30) → модель (Q24 вокселя) */
        const int64_t rq = bn_shl64(2 * (int64_t)x + 1 - 2 * (int64_t)vw->cx, 30) / (2 * (int64_t)vw->focal);
        const int64_t dwx = vw->cos_q30 - ((rq * vw->sin_q30) >> 30), dwy = vw->sin_q30 + ((rq * vw->cos_q30) >> 30);
        int64_t d[3];
        d[0] = ((((dwx * ca + dwy * sa) >> 30) * 4) / xr) >> 6;
        d[1] = ((((dwy * ca - dwx * sa) >> 30) * 4) / xr) >> 6;
        for (int32_t y = ya; y <= yb; ++y) {
            /* Z на единицу глубины: (2y + 1 − 2·горизонт)·16 / (2·focal_y); модель — вверх */
            const int64_t dzq = bn_muldiv64((2 * (int64_t)y + 1 - 2 * (int64_t)vw->horizon) * 16, (int64_t)1 << 40,
                                            2 * vw->focal_y_q16);                                  /* Q24 Z-единиц */
            d[2] = -dzq / vz;
            /* вход в рамку модели */
            int64_t tin = INT64_MIN, tout = INT64_MAX;
            int32_t ein = -1, ok = 1;
            for (int32_t i = 0; i < 3 && ok; ++i) {
                if (d[i] == 0) {
                    if (m0[i] < 0 || m0[i] >= (size[i] << VQ)) ok = 0;
                    continue;
                }
                int64_t ta = bn_shl64(-m0[i], TQ) / d[i], tb = bn_shl64((size[i] << VQ) - m0[i], TQ) / d[i];
                if (ta > tb) { const int64_t t = ta; ta = tb; tb = t; }
                if (ta > tin) { tin = ta; ein = i; }
                if (tb < tout) tout = tb;
            }
            if (!ok || tout <= tin || tout <= tnear) continue;
            int64_t t = tin;
            int prev = 0;
            if (t < tnear) { t = tnear; ein = -1; prev = 1; }          /* камера в рамке: первая клетка — без грани входа */
            int32_t p[3], step[3];
            int64_t tmax[3], tdel[3];
            for (int32_t i = 0; i < 3; ++i) {
                int64_t c = (m0[i] + ((t * d[i]) >> TQ)) >> VQ;
                if (c < 0) c = 0;
                if (c > size[i] - 1) c = size[i] - 1;
                p[i] = (int32_t)c;
                step[i] = d[i] > 0 ? 1 : (d[i] < 0 ? -1 : 0);
                if (d[i] == 0) { tmax[i] = INT64_MAX; tdel[i] = INT64_MAX; continue; }
                const int64_t bnd = (int64_t)(d[i] > 0 ? p[i] + 1 : p[i]) << VQ;
                tmax[i] = bn_shl64(bnd - m0[i], TQ) / d[i];
                tdel[i] = ((int64_t)1 << (VQ + TQ)) / (d[i] > 0 ? d[i] : -d[i]);
            }
            for (int32_t n = 0; n < maxsteps; ++n) {
                const uint8_t c = bn_vox_get(m, p[0], p[1], p[2]);
                const int filled = c != BN_VOX_EMPTY;
                if (filled && !prev && ein >= 0) {
                    /* точка входа: грань по оси входа, лицом к камере */
                    int64_t mq[3];
                    for (int32_t i = 0; i < 3; ++i) mq[i] = m0[i] + ((t * d[i]) >> TQ);
                    const int64_t wz = zb - ((mq[2] * vz) >> VQ);
                    if (wz >= ceilz && wz < floorz) {
                        const int32_t face = 2 * ein + (step[ein] > 0 ? 1 : 0);
                        int32_t a, sg, u, v;
                        bn_vox_face_axes(face, &a, &sg, &u, &v);
                        const int64_t fu = (mq[u] - ((int64_t)p[u] << VQ)) >> (VQ - 16);
                        const int64_t fv = (mq[v] - ((int64_t)p[v] << VQ)) >> (VQ - 16);
                        uint8_t ao[4];
                        bn_vox_face_ao(m, p[0], p[1], p[2], face, ao);
                        const int32_t s = base + bn_vox_face_shade(face) +
                                          bn_vox_ao_shade(ao, (int32_t)max64(min64(fu, 65536), 0),
                                                          (int32_t)max64(min64(fv, 65536), 0));
                        const uint8_t col = bn_pal_lookup(r->pd, sp->pal, s)[c];
                        uint8_t *dst = r->f->pixels + (size_t)y * (size_t)pitch + (size_t)x;
                        if (mode == 0) *dst = col;
                        else if (mode == 1) *dst = tr[col][*dst];
                        else *dst = tr[*dst][col];
                        break;
                    }
                }
                prev = filled;
                /* следующая клетка: ось с ближайшей границей (ничья — X, затем Y, затем Z) */
                int32_t k = 0;
                if (tmax[1] < tmax[k]) k = 1;
                if (tmax[2] < tmax[k]) k = 2;
                if (tmax[k] == INT64_MAX || tmax[k] >= tout) break;
                t = tmax[k];
                p[k] += step[k];
                if (p[k] < 0 || p[k] >= size[k]) break;
                tmax[k] += tdel[k];
                ein = k;
            }
        }
    }
    r->stats.sprites++;
}
