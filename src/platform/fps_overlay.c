/*
 * fps_overlay.c — счётчик кадров поверх кадра (см. fps_overlay.h).
 */
#include "fps_overlay.h"
#include <stdio.h>
#include <string.h>
#include "render/sw8/sw8_pal.h"

#define NS_PER_SEC 1000000000ull

void bn_fps_meter_frame(bn_fps_meter *m, uint64_t now_ns)
{
    if (m->count > 0) {
        const uint64_t prev = m->t[(m->head + BN_FPS_TIMES - 1) % BN_FPS_TIMES];
        uint64_t d = (now_ns - prev) / 100000u;                 /* 0,1 мс */
        if (d > 99999u) d = 99999u;
        m->ms_x10[m->hhead] = (uint32_t)d;
        m->hhead = (m->hhead + 1) % BN_FPS_HIST;
        if (m->hcount < BN_FPS_HIST) m->hcount++;
    }
    m->t[m->head] = now_ns;
    m->head = (m->head + 1) % BN_FPS_TIMES;
    if (m->count < BN_FPS_TIMES) m->count++;
    if (now_ns < m->next_update_ns) return;
    m->next_update_ns = now_ns + NS_PER_SEC / 4;
    /* окно — кадры последней секунды: кадров в секунду, среднее и худшее время кадра */
    int32_t n = 0;
    uint64_t first = now_ns, worst = 0;
    for (int32_t i = 1; i < m->count; ++i) {
        const uint64_t ti = m->t[(m->head + BN_FPS_TIMES - 1 - i) % BN_FPS_TIMES];
        if (now_ns - ti > NS_PER_SEC) break;
        const uint64_t tn = m->t[(m->head + BN_FPS_TIMES - i) % BN_FPS_TIMES];
        if (tn - ti > worst) worst = tn - ti;
        first = ti;
        ++n;
    }
    if (n > 0 && now_ns > first) {
        m->fps_x10 = (int32_t)(((uint64_t)n * NS_PER_SEC * 10u + (now_ns - first) / 2) / (now_ns - first));
        m->avg_x10 = (int32_t)((now_ns - first) / (uint64_t)n / 100000u);
        m->max_x10 = (int32_t)(worst / 100000u);
    } else if (m->count > 1) {
        /* кадр дольше секунды: в окне нет ни одного промежутка — показать последний («0.4 FPS») */
        const uint64_t last = now_ns - m->t[(m->head + BN_FPS_TIMES - 2) % BN_FPS_TIMES];
        m->fps_x10 = last ? (int32_t)((NS_PER_SEC * 10u + last / 2) / last) : 0;
        m->avg_x10 = m->max_x10 = (int32_t)(last / 100000u > 99999u ? 99999u : last / 100000u);
    } else {
        m->fps_x10 = m->avg_x10 = m->max_x10 = 0;
    }
}

/* «16.7» из десятых долей; от 100 — целые («155»), чтобы строка не вылезала из панели */
static void fmt_x10(char *out, size_t cap, int32_t v)
{
    if (v > 99999) v = 99999;
    if (v >= 1000) snprintf(out, cap, "%d", (int)((v + 5) / 10));
    else snprintf(out, cap, "%d.%d", (int)(v / 10), (int)(v % 10));
}

static void text_shadow(bn_frame8 *f, int32_t x, int32_t y, int32_t s, uint8_t c, uint8_t sh, const char *str)
{
    bn_sw8_text(f, x + s, y + s, s, sh, str);
    bn_sw8_text(f, x, y, s, c, str);
}

void bn_fps_overlay_draw(const bn_fps_meter *m, bn_frame8 *f, const bn_palette *pal, int32_t scale, const char *label)
{
    const int32_t s = scale < 1 ? 1 : scale;
    /* цвета — ближайшие в палитре кадра (у 3D-вида — базовая, у карты и редактора — своя) */
    const uint8_t bg = bn_pal_nearest(pal, 14, 16, 22, BN_PAL_TRANSPARENT);
    const uint8_t edge = bn_pal_nearest(pal, 72, 82, 98, BN_PAL_TRANSPARENT);
    const uint8_t white = bn_pal_nearest(pal, 236, 236, 236, BN_PAL_TRANSPARENT);
    const uint8_t dim = bn_pal_nearest(pal, 150, 160, 176, BN_PAL_TRANSPARENT);
    const uint8_t black = bn_pal_nearest(pal, 0, 0, 0, BN_PAL_TRANSPARENT);
    const uint8_t green = bn_pal_nearest(pal, 90, 230, 90, BN_PAL_TRANSPARENT);
    const uint8_t yellow = bn_pal_nearest(pal, 240, 200, 60, BN_PAL_TRANSPARENT);
    const uint8_t red = bn_pal_nearest(pal, 240, 70, 50, BN_PAL_TRANSPARENT);
    const uint8_t mark = bn_pal_nearest(pal, 96, 106, 122, BN_PAL_TRANSPARENT);

    /* под строкой HUD «KILLS … SECRETS» (она в правом верхнем углу на высоте 4) */
    const int32_t pw = 72 * s, ph = 54 * s, x0 = f->width - pw - 3 * s, y0 = 13 * s;
    if (x0 < 0 || y0 + ph > f->height) return;
    bn_sw8_fill_rect(f, x0, y0, pw, ph, edge);
    bn_sw8_fill_rect(f, x0 + s, y0 + s, pw - 2 * s, ph - 2 * s, bg);

    /* число кадров в секунду — крупно (знак 3×5, масштаб 3), подпись FPS — мелко */
    const int32_t fps = (m->fps_x10 + 5) / 10;
    const uint8_t fc = fps >= 55 ? green : (fps >= 30 ? yellow : red);
    char num[16], line[96], a[32], b[32];             /* с запасом: gcc -O3 проверяет обрезание строк */
    snprintf(num, sizeof num, "%d", fps > 999 ? 999 : fps);
    const int32_t big = 3 * s, nx = x0 + 4 * s, ny = y0 + 4 * s;
    text_shadow(f, nx, ny, big, fc, black, num);
    const int32_t after = nx + (int32_t)strlen(num) * 4 * big + 2 * s;
    text_shadow(f, after, ny + 10 * s, s, white, black, "FPS");
    /* кто рисует и в каком разрешении («SW8 426x240», «TC 1278x720») */
    if (label && *label) text_shadow(f, nx, y0 + 22 * s, s, white, black, label);
    /* среднее и худшее время кадра за последнюю секунду */
    fmt_x10(a, sizeof a, m->avg_x10);
    fmt_x10(b, sizeof b, m->max_x10);
    snprintf(line, sizeof line, "%sMS MAX %s", a, b);
    text_shadow(f, nx, y0 + 30 * s, s, dim, black, line);

    /* график: время последних кадров снизу вверх, 0…50 мс; отметки 16,7 мс (60) и 33,3 мс (30) */
    const int32_t gx = x0 + 4 * s, gy = y0 + 38 * s, gh = 12 * s, gw = pw - 8 * s;
    bn_sw8_fill_rect(f, gx, gy, gw, gh, black);
    const int32_t y60 = gy + gh - (167 * gh) / 500, y30 = gy + gh - (333 * gh) / 500;
    for (int32_t x = gx; x < gx + gw; x += 2 * s) {
        bn_sw8_fill_rect(f, x, y60, s, s, mark);
        bn_sw8_fill_rect(f, x, y30, s, s, mark);
    }
    const int32_t bars = gw / s < BN_FPS_HIST ? gw / s : BN_FPS_HIST;
    for (int32_t i = 0; i < bars && i < m->hcount; ++i) {
        const uint32_t v = m->ms_x10[(m->hhead + BN_FPS_HIST - 1 - i) % BN_FPS_HIST];   /* i = 0 — последний кадр */
        int32_t hgt = (int32_t)(((uint64_t)(v > 500 ? 500 : v) * (uint64_t)gh + 499) / 500);
        if (hgt < s) hgt = s;
        const uint8_t c = v <= 167 ? green : (v <= 334 ? yellow : red);
        bn_sw8_fill_rect(f, gx + gw - (i + 1) * s, gy + gh - hgt, s, hgt, c);
    }
}
