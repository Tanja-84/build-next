/*
 * sw8_water.c — вода в движении (DEVLOG #054, sw8_water.h).
 *
 * Кадр волны: тексель (u, v) берётся из исходника в точке
 *   (u + A·sin(φ + 2·2π·v/H) + B·sin(ψ),  v + A·sin(2·2π·u/W − φ) + B/2·cos(ψ)),
 * то есть строки и столбцы колышутся (по два периода на сторону тайла — повтор без шва), а вся
 * картинка медленно ходит туда-сюда. φ — период 2,5 с, ψ — 4 с; A — 1/32 стороны, B — 1/16.
 * Сдвиги — целые тексели (как у пиксель-арта), повтор — маской (стороны — степени двойки).
 */
#include "sw8_water.h"
#include <stdlib.h>
#include "core/bn_angle.h"

#define WAVE_PERIOD   150          /* тиков на период колыхания (60 тиков = 1 с) */
#define SWAY_PERIOD   240          /* тиков на период «туда-сюда» */

static bn_angle phase(int64_t t_q16, uint32_t period)
{
    return (bn_angle)(((uint64_t)t_q16 * (UINT64_C(0x100000000) / period)) >> 16);
}

/* round(a·sin(x)) в текселях; a — целое */
static int32_t wave(bn_angle x, int32_t a)
{
    const int64_t q = (int64_t)bn_sin_lerp(x) * a;              /* Q30 */
    return (int32_t)((q + (q >= 0 ? (1 << 29) : -(1 << 29))) >> 30);
}

int bn_sw8_water_animate(bn_sw8_water *w, bn_tileset *ts, int32_t pic, int64_t t_q16)
{
    if (!w || !ts || pic < 0 || pic >= ts->count) return 0;
    bn_tile *t = &ts->tiles[pic];
    if (!t->data) return 0;
    const uint32_t size = (uint32_t)1 << (t->wlog + t->hlog);
    if (t->data != w->buf || w->pic != pic) {
        /* первый раз или набор перезагрузили: исходник — то, что сейчас в тайле */
        if (w->buf && w->pic != pic && w->pic >= 0 && w->pic < ts->count && ts->tiles[w->pic].data == w->buf)
            ts->tiles[w->pic].data = (uint8_t *)w->orig;
        w->orig = t->data;
        w->pic = pic;
        w->last_t = INT64_MIN;
    }
    if (w->size < size) {
        uint8_t *nb = (uint8_t *)realloc(w->buf, size);
        if (!nb) { if (t->data == w->buf) t->data = (uint8_t *)w->orig; return -1; }
        if (t->data == w->buf) t->data = nb;
        w->buf = nb;
        w->size = size;
    }
    if (t_q16 == w->last_t && t->data == w->buf) return 0;
    w->last_t = t_q16;

    const int32_t W = 1 << t->wlog, H = 1 << t->hlog, hl = t->hlog;
    const int32_t A = W / 32 > 1 ? W / 32 : 1, B = W / 16 > 1 ? W / 16 : 1;
    const bn_angle ph = phase(t_q16, WAVE_PERIOD), ps = phase(t_q16, SWAY_PERIOD);
    const int32_t du0 = wave(ps, B), dv0 = wave(ps + BN_ANG_90, B / 2 > 0 ? B / 2 : 1);
    int16_t rowoff[1 << BN_TILE_LOG_MAX], coloff[1 << BN_TILE_LOG_MAX];
    const uint32_t kv = (uint32_t)(UINT64_C(0x200000000) >> t->hlog), ku = (uint32_t)(UINT64_C(0x200000000) >> t->wlog);
    for (int32_t v = 0; v < H; ++v) rowoff[v] = (int16_t)(wave(ph + (bn_angle)((uint32_t)v * kv), A) + du0);
    for (int32_t u = 0; u < W; ++u) coloff[u] = (int16_t)(wave((bn_angle)((uint32_t)u * ku) - ph, A) + dv0);
    const uint8_t *src = w->orig;
    uint8_t *dst = w->buf;
    for (int32_t u = 0; u < W; ++u) {
        const int32_t cv = coloff[u];
        for (int32_t v = 0; v < H; ++v) {
            const int32_t su = (u + rowoff[v]) & (W - 1), sv = (v + cv) & (H - 1);
            dst[(u << hl) | v] = src[(su << hl) | sv];
        }
    }
    t->data = w->buf;
    return 1;
}

void bn_sw8_water_free(bn_sw8_water *w, bn_tileset *ts)
{
    if (!w) return;
    if (ts && w->buf && w->pic >= 0 && w->pic < ts->count && ts->tiles[w->pic].data == w->buf)
        ts->tiles[w->pic].data = (uint8_t *)w->orig;
    free(w->buf);
    w->buf = NULL;
    w->orig = NULL;
    w->size = 0;
    w->last_t = INT64_MIN;
}
