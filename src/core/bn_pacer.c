/* bn_pacer.c — время кадра по сетке периода экрана и ровное ограничение кадров (описание — bn_pacer.h). */
#include "bn_pacer.h"
#include <string.h>

#define NS_PER_SEC    UINT64_C(1000000000)
#define MIN_PERIOD_NS UINT64_C(2500000)     /* 400 Гц */
#define MAX_PERIOD_NS UINT64_C(50000000)    /* 20 Гц */
#define MIN_TOL_NS    UINT64_C(1500000)     /* огрубление меток Firefox — до 1–2 мс */
#define MAX_DELTA_NS  (UINT64_C(1) << 40)   /* ≈ 18 мин: дольше — пересинхронизация (и Δ·2^16 без переполнения) */

/* Допуск «на сетке»: P/8, но не меньше 1,5 мс и не больше 3P/8 (соседний период — дальше P/2). */
static uint64_t tolerance_ns(uint64_t period_q16)
{
    const uint64_t P = period_q16 >> 16;
    uint64_t t = P / 8;
    if (t < MIN_TOL_NS) t = MIN_TOL_NS;
    if (t > 3 * P / 8) t = 3 * P / 8;
    return t;
}

/* Сдвиг петли b = 2^-s (фаза) и c = 2^-(2s+1) (период): ζ = b/(2√c) = √2/2 при любом s. «Передачи»:
 * сразу после оценки периода петля быстрая (захват), потом всё медленнее (меньше шума в выходе). */
static int32_t loop_shift(uint32_t locked_frames)
{
    return locked_frames < 32 ? 2 : (locked_frames < 128 ? 3 : (locked_frames < 512 ? 4 : 5));
}

/* (ns, frac) += dq: время в нс с дробью Q16, dq — нс·2^16 со знаком. */
static void add_q16(uint64_t *ns, uint32_t *frac, int64_t dq)
{
    const int64_t t = (int64_t)*frac + dq;
    const int64_t whole = t >= 0 ? t / 65536 : -((-t + 65535) / 65536);
    *ns = (uint64_t)((int64_t)*ns + whole);
    *frac = (uint32_t)(t - whole * 65536);
}

void bn_pacer_init(bn_pacer *p, uint64_t period_hint_q16)
{
    memset(p, 0, sizeof *p);
    if (period_hint_q16 >= (MIN_PERIOD_NS << 16) && period_hint_q16 <= (MAX_PERIOD_NS << 16)) {
        p->period_q16 = p->period_ref_q16 = period_hint_q16;
        p->fixed = 1;
    }
}

/* Сетка — от метки raw (фаза заново, период и «передача» прежние). */
static void resync(bn_pacer *p, uint64_t raw)
{
    p->base = raw;
    p->base_frac = 0;
    p->locked = 0;
}

/* Первая оценка периода по BN_PACER_INIT_FRAMES промежуткам: медиана m; каждый промежуток — k = round(d/m)
 * периодов (пропущенный кадр — 2); годные (|d − k·m| ≤ m/4) дают P = Σd / Σk — огрубление меток усредняется
 * по всей длине, а не по одному промежутку. */
static void estimate(bn_pacer *p)
{
    uint32_t s[BN_PACER_INIT_FRAMES];
    memcpy(s, p->init_d, sizeof s);
    for (int32_t i = 1; i < BN_PACER_INIT_FRAMES; ++i)            /* вставками: 16 чисел */
        for (int32_t j = i; j > 0 && s[j - 1] > s[j]; --j) { const uint32_t q = s[j]; s[j] = s[j - 1]; s[j - 1] = q; }
    const uint64_t m = ((uint64_t)s[BN_PACER_INIT_FRAMES / 2 - 1] + s[BN_PACER_INIT_FRAMES / 2]) / 2;
    uint64_t sum = 0, ks = 0;
    for (int32_t i = 0; i < BN_PACER_INIT_FRAMES; ++i) {
        const uint64_t d = p->init_d[i], k = (d + m / 2) / m;
        if (k == 0 || k > 4) continue;
        const uint64_t dev = d > k * m ? d - k * m : k * m - d;
        if (dev * 4 <= m) { sum += d; ks += k; }
    }
    p->init_n = 0;
    if (ks < (uint64_t)(BN_PACER_INIT_FRAMES / 2)) return;          /* слишком неровно — собрать ещё */
    p->period_q16 = p->period_ref_q16 = (sum << 16) / ks;
    p->gear = 0;
}

uint64_t bn_pacer_frame(bn_pacer *p, uint64_t raw)
{
    uint64_t out = raw;
    if (p->frames++ == 0) {
        p->raw_prev = raw;
        resync(p, raw);
        p->t = raw;
        return raw;
    }
    if (raw < p->raw_prev) raw = p->raw_prev;                       /* часы не идут назад */
    const uint64_t d = raw - p->raw_prev;
    p->raw_prev = raw;

    if (p->period_q16 == 0) {                                        /* период ещё не известен: метка как есть */
        if (d >= MIN_PERIOD_NS && d <= MAX_PERIOD_NS) {
            p->init_d[p->init_n++] = (uint32_t)d;
            if (p->init_n == BN_PACER_INIT_FRAMES) estimate(p);
        }
        resync(p, raw);
    } else {
        const uint64_t P = p->period_q16;
        const uint64_t since = raw > p->base ? raw - p->base : 0;    /* от прошлого времени на сетке */
        const uint64_t k = since > MAX_DELTA_NS ? 0 : ((since << 16) + P / 2) / P;
        int on = 0;
        if (k > 0) {
            /* предсказание: прошлое время на сетке + k периодов (DLL: t1 = t0 + период) */
            uint64_t pred = p->base;
            uint32_t pred_frac = p->base_frac;
            add_q16(&pred, &pred_frac, (int64_t)(k * P));
            const int64_t err = raw >= pred ? (int64_t)(raw - pred) : -(int64_t)(pred - raw);
            const uint64_t aerr = err < 0 ? (uint64_t)(-err) : (uint64_t)err;
            if (aerr <= tolerance_ns(P)) {
                /* DLL 2-го порядка (F. Adriaensen, «Using a DLL to filter time», 2005): выход — предсказание;
                 * ошибка поправляет следующую фазу (b·e) и период (c·e на период) */
                const int32_t s = loop_shift(p->gear);
                on = 1;
                out = pred;
                p->base = pred;
                p->base_frac = pred_frac;
                add_q16(&p->base, &p->base_frac, (err * 65536) / ((int64_t)1 << s));
                int64_t np = (int64_t)P + (err * 65536) / ((int64_t)k << (2 * s + 1));
                const int64_t lo = (int64_t)(p->period_ref_q16 / 16 * 15), hi = (int64_t)(p->period_ref_q16 / 16 * 17);
                p->period_q16 = (uint64_t)(np < lo ? lo : (np > hi ? hi : np));
            }
        }
        if (on) {
            p->locked = 1;
            p->miss_run = 0;
            p->on_grid++;
            if (p->gear < UINT32_MAX) p->gear++;
        } else {
            p->resyncs++;
            p->miss_run++;
            resync(p, raw);
            if (!p->fixed && p->miss_run >= BN_PACER_MISS_RESET) {   /* экран сменился или VSync нет */
                p->period_q16 = 0;
                p->init_n = 0;
                p->miss_run = 0;
                p->reestimates++;
            }
        }
    }
    if (out < p->t) out = p->t;                                      /* время кадра не убывает */
    p->t = out;
    return out;
}

int32_t bn_pacer_divisor(const bn_pacer *p, uint32_t cap_hz)
{
    if (p->period_q16 == 0 || cap_hz == 0) return 0;
    /* N = ⌊(1 с / (0,95·cap)) / P⌋ = ⌊20·10^9·2^16 / (19·cap·P_q16)⌋ */
    const uint64_t num = UINT64_C(20) * NS_PER_SEC * 65536u;
    const uint64_t den = UINT64_C(19) * cap_hz * p->period_q16;
    const uint64_t N = den ? num / den : 1;
    return N < 1 ? 1 : (N > 16 ? 16 : (int32_t)N);
}

int bn_pacer_due(bn_pacer *p, int32_t divisor)
{
    if (divisor > 1 && p->have_shown && p->period_q16) {
        const uint64_t need = ((uint64_t)divisor * p->period_q16 - p->period_q16 / 2) >> 16;
        if (p->t - p->shown < need) { p->skipped++; return 0; }
    }
    p->shown = p->t;
    p->have_shown = 1;
    return 1;
}

uint64_t bn_pacer_wake_at(const bn_pacer *p, int32_t divisor)
{
    if (divisor <= 1 || !p->have_shown || !p->period_q16) return 0;
    return p->shown + (((uint64_t)divisor * p->period_q16 - p->period_q16 / 2) >> 16);
}

uint32_t bn_pacer_refresh_mhz(const bn_pacer *p)
{
    return p->period_q16 ? (uint32_t)((UINT64_C(1000) * NS_PER_SEC * 65536u + p->period_q16 / 2) / p->period_q16) : 0;
}

uint64_t bn_pacer_period_from_rate(uint32_t num, uint32_t den)
{
    if (num == 0 || den == 0) return 0;
    /* (10^9·2^16·den)/num без переполнения: частное и остаток отдельно */
    const uint64_t q = NS_PER_SEC * 65536u;
    const uint64_t hi = q / num, lo = q % num;
    if (hi != 0 && den > UINT64_MAX / hi) return 0;
    const uint64_t P = hi * den + (lo * den) / num;
    return (P >= (MIN_PERIOD_NS << 16) && P <= (MAX_PERIOD_NS << 16)) ? P : 0;
}
