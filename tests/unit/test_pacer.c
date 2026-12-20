/*
 * test_pacer.c — темп кадров (bn_pacer, DEVLOG #070): время кадра на сетке периода экрана и ровное
 * ограничение кадров. Экран моделируется точно (обновления V_j = V_0 + j·P), метки кадров — V_j плюс
 * задержка (шум планировщика) и огрубление таймера браузера (Firefox — 1 мс, Chrome — 0,1 мс).
 * Мерило ровности — размах (максимум − минимум) отклонения времени кадра от момента обновления экрана:
 * постоянное отклонение — просто задержка, а его разброс и есть дрожание движения на экране.
 */
#include "bn_test.h"
#include "core/bn_pacer.h"
#include "core/bn_rng.h"

#define MS UINT64_C(1000000)

typedef struct {
    uint32_t mhz;          /* частота экрана, тысячные Гц */
    uint64_t jitter_ns;    /* задержка метки — равномерно 0..jitter */
    uint64_t coarse_ns;    /* огрубление метки (0 — нет) */
    uint64_t start_ns;
} display;

/* Момент j-го обновления экрана, нс (точно: 10^12·j / mHz). */
static uint64_t vblank(const display *d, uint64_t j)
{
    return d->start_ns + (j * UINT64_C(1000000000000)) / d->mhz;
}

static uint64_t isqrt_u64(uint64_t v)
{
    uint64_t r = 0, b = UINT64_C(1) << 62;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

static uint64_t stamp(const display *d, uint64_t j, bn_rng *r)
{
    uint64_t t = vblank(d, j) + (d->jitter_ns ? bn_rng_below(r, (uint32_t)d->jitter_ns) : 0);
    if (d->coarse_ns) t -= t % d->coarse_ns;
    return t;
}

typedef struct { int64_t raw_p2p, out_p2p; uint64_t raw_rms, out_rms; uint32_t on_grid_pct; uint32_t refresh_mhz; int64_t drift; } run_result;

/* frames кадров, каждый — на следующем обновлении экрана (skip_every: каждый N-й кадр пропускает одно). */
static run_result run(const display *d, uint64_t hint_q16, uint32_t frames, uint32_t skip_every)
{
    bn_pacer p;
    bn_pacer_init(&p, hint_q16);
    bn_rng r;
    bn_rng_seed(&r, 7, 3);
    int64_t rmin = INT64_MAX, rmax = INT64_MIN, omin = INT64_MAX, omax = INT64_MIN;
    uint64_t j = 0, raw = 0, out = 0;
    uint32_t grid0 = 0;
    const uint32_t warm = 300;
    /* СКО отклонения от среднего (постоянная задержка не в счёт): суммы в мкс, без float */
    int64_t rs = 0, os = 0, rs2 = 0, os2 = 0, cnt = 0;
    for (uint32_t f = 0; f < frames; ++f) {
        j += (skip_every && f % skip_every == skip_every - 1) ? 2 : 1;
        raw = stamp(d, j, &r);
        out = bn_pacer_frame(&p, raw);
        if (f == warm) grid0 = p.on_grid;
        if (f >= warm) {
            const int64_t v = (int64_t)vblank(d, j);
            const int64_t er = (int64_t)raw - v, eo = (int64_t)out - v;
            if (er < rmin) rmin = er;
            if (er > rmax) rmax = er;
            if (eo < omin) omin = eo;
            if (eo > omax) omax = eo;
            rs += er / 1000; rs2 += (er / 1000) * (er / 1000);
            os += eo / 1000; os2 += (eo / 1000) * (eo / 1000);
            cnt++;
        }
    }
    run_result res;
    res.raw_p2p = rmax - rmin;
    res.raw_rms = cnt ? isqrt_u64((uint64_t)((rs2 * cnt - rs * rs) / (cnt * cnt))) : 0;
    res.out_rms = cnt ? isqrt_u64((uint64_t)((os2 * cnt - os * os) / (cnt * cnt))) : 0;
    res.out_p2p = omax - omin;
    res.on_grid_pct = frames > warm ? (uint32_t)((uint64_t)(p.on_grid - grid0) * 100u / (frames - warm)) : 0;
    res.refresh_mhz = bn_pacer_refresh_mhz(&p);
    res.drift = (int64_t)out - (int64_t)raw;
    return res;
}

static uint32_t rel_err_ppm(uint32_t got, uint32_t want)
{
    const uint64_t d = got > want ? got - want : want - got;
    return (uint32_t)(d * 1000000u / want);
}

/* Браузеры и экраны: дрожание времени кадра — в разы меньше дрожания меток, период — точный. */
static void test_smoothing(void)
{
    static const uint32_t rates[] = { 59940, 60000, 60050, 75000, 120000, 144000, 165000, 240000 };
    static const struct { const char *name; uint64_t jitter, coarse; } env[] = {
        { "native", 300000, 0 }, { "chrome", 400000, 100000 }, { "firefox", 500000, 1000000 },
    };
    for (unsigned e = 0; e < sizeof env / sizeof env[0]; ++e)
        for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; ++i) {
            const display d = { rates[i], env[e].jitter, env[e].coarse, UINT64_C(5000000000) };
            const run_result r = run(&d, 0, 20 * rates[i] / 1000u, 0);
            printf("%-7s %3u.%03u Hz: jitter raw %4lld us (rms %3llu) -> %4lld us (rms %3llu), on grid %u%%, "
                   "refresh %u.%03u Hz (%u ppm)\n", env[e].name, rates[i] / 1000u, rates[i] % 1000u,
                   (long long)(r.raw_p2p / 1000), (unsigned long long)r.raw_rms, (long long)(r.out_p2p / 1000),
                   (unsigned long long)r.out_rms, r.on_grid_pct, r.refresh_mhz / 1000u, r.refresh_mhz % 1000u,
                   rel_err_ppm(r.refresh_mhz, rates[i]));
            BN_CHECK(r.on_grid_pct >= 99);
            BN_CHECK(rel_err_ppm(r.refresh_mhz, rates[i]) <= 500);          /* период точнее 0,05 % */
            BN_CHECK(r.out_rms * 4 <= r.raw_rms);                            /* СКО дрожания — вчетверо меньше и больше */
            BN_CHECK(r.out_p2p * 2 <= r.raw_p2p);                            /* размах — вдвое */
            BN_CHECK(r.out_p2p <= 500000);                                   /* и не больше 0,5 мс */
            BN_CHECK(r.drift <= 1600000 && r.drift >= -1600000);             /* от сырого времени не уходит */
        }
}

/* Час на 60 Гц с огрублением Firefox: ошибка не копится. */
static void test_no_drift_one_hour(void)
{
    const display d = { 60000, 500000, 1000000, UINT64_C(1000) };
    const run_result r = run(&d, 0, 60u * 3600u, 0);
    printf("one hour at 60 Hz (firefox): drift %lld us, jitter %lld us, on grid %u%%\n", (long long)(r.drift / 1000),
           (long long)(r.out_p2p / 1000), r.on_grid_pct);
    BN_CHECK(r.drift <= 1600000 && r.drift >= -1600000);
    BN_CHECK(r.on_grid_pct >= 99);
}

/* Пропущенные кадры (игра не успела к обновлению): кадр — через 2 периода, сетка держится. */
static void test_missed_frames(void)
{
    const display d = { 60000, 400000, 100000, 0 };
    const run_result r = run(&d, 0, 3000, 7);
    BN_CHECK(r.on_grid_pct >= 99);
    BN_CHECK(r.out_p2p <= 500000);
}

/* Подсказка платформы чуть неточна (60 вместо 59,94): период уточняется по меткам. */
static void test_fixed_hint_refined(void)
{
    const display d = { 59940, 300000, 0, UINT64_C(77) };
    const run_result r = run(&d, bn_pacer_period_from_rate(60, 1), 1200, 0);
    printf("hint 60 Hz, display 59.940 Hz: refresh %u.%03u Hz\n", r.refresh_mhz / 1000u, r.refresh_mhz % 1000u);
    BN_CHECK(rel_err_ppm(r.refresh_mhz, 59940) <= 100);
    BN_CHECK(r.on_grid_pct >= 99);
}

/* Ограничение кадров: целый делитель частоты экрана. */
static void test_divisor(void)
{
    static const struct { uint32_t num, den; int32_t n; } t[] = {
        { 60, 1, 1 }, { 60000, 1001, 1 }, { 50, 1, 1 }, { 75, 1, 1 }, { 90, 1, 1 }, { 100, 1, 1 },
        { 120, 1, 2 }, { 144, 1, 2 }, { 165, 1, 2 }, { 180, 1, 3 }, { 240, 1, 4 }, { 360, 1, 6 },
    };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; ++i) {
        bn_pacer p;
        bn_pacer_init(&p, bn_pacer_period_from_rate(t[i].num, t[i].den));
        BN_CHECK_EQ_I64(bn_pacer_divisor(&p, 60), t[i].n);
    }
    bn_pacer p;
    bn_pacer_init(&p, 0);
    BN_CHECK_EQ_I64(bn_pacer_divisor(&p, 60), 0);                         /* период неизвестен */
    BN_CHECK_EQ_I64(bn_pacer_period_from_rate(0, 1), 0);
    BN_CHECK_EQ_I64(bn_pacer_period_from_rate(1000, 1), 0);                /* 1000 Гц — вне диапазона */
    BN_CHECK_EQ_I64(bn_pacer_refresh_mhz(&p), 0);
}

/* 144 Гц, кадр раз в 2 периода: ровно 72 кадра в секунду, между показанными — ровно 2 обновления. */
static void test_due_even_cadence(void)
{
    const display d = { 144000, 400000, 100000, UINT64_C(123456) };
    bn_pacer p;
    bn_pacer_init(&p, 0);
    bn_rng r;
    bn_rng_seed(&r, 1, 1);
    uint32_t shown = 0, bad = 0;
    uint64_t last_j = 0;
    for (uint64_t j = 1; j <= 144u * 12u; ++j) {
        bn_pacer_frame(&p, stamp(&d, j, &r));
        const int32_t n = bn_pacer_divisor(&p, 60);
        if (bn_pacer_due(&p, n) && j > 144) {                              /* после первой секунды */
            if (shown && j - last_j != 2) bad++;
            shown++;
            last_j = j;
        }
    }
    printf("144 Hz, limit 60: %u frames in 11 s, uneven intervals %u\n", shown, bad);
    BN_CHECK(shown >= 72u * 11u - 1 && shown <= 72u * 11u + 1);
    BN_CHECK_EQ_I64(bad, 0);
    BN_CHECK(bn_pacer_wake_at(&p, 2) > p.shown);
    BN_CHECK_EQ_I64(bn_pacer_wake_at(&p, 1), 0);
}

/* Без VSync (кадры каждую миллисекунду): время кадра = метка, ограничитель по сетке выключается. */
static void test_no_vsync_passthrough(void)
{
    bn_pacer p;
    bn_pacer_init(&p, 0);
    uint64_t t = UINT64_C(1000000000);
    int ok = 1;
    for (int32_t i = 0; i < 2000; ++i) {
        t += MS + (uint64_t)(i % 3) * 100000u;
        if (bn_pacer_frame(&p, t) != t) ok = 0;
    }
    BN_CHECK(ok);
    BN_CHECK(p.on_grid < 100);
}

/* Экран сменился (60 → 144 Гц, окно перенесли): период оценивается заново. */
static void test_display_change(void)
{
    bn_pacer p;
    bn_pacer_init(&p, 0);
    const display a = { 60000, 300000, 100000, UINT64_C(1000000) };
    uint64_t j;
    for (j = 1; j <= 600; ++j) bn_pacer_frame(&p, vblank(&a, j));
    BN_CHECK(rel_err_ppm(bn_pacer_refresh_mhz(&p), 60000) <= 500);
    const display b = { 144000, 300000, 100000, vblank(&a, j) };
    for (uint64_t i = 1; i <= 1000; ++i) bn_pacer_frame(&p, vblank(&b, i));
    printf("display change 60 -> 144 Hz: refresh %u.%03u Hz, re-estimates %u\n", bn_pacer_refresh_mhz(&p) / 1000u,
           bn_pacer_refresh_mhz(&p) % 1000u, (unsigned)p.reestimates);
    BN_CHECK(rel_err_ppm(bn_pacer_refresh_mhz(&p), 144000) <= 500);
    BN_CHECK(p.reestimates >= 1);
}

/* Пауза (вкладка в фоне), время назад и большие метки: время кадра не убывает, переполнений нет. */
static void test_pause_and_large_times(void)
{
    bn_pacer p;
    bn_pacer_init(&p, 0);
    const display d = { 60000, 200000, 0, UINT64_C(1) << 52 };     /* ≈ 52 суток от начала отсчёта */
    uint64_t prev = 0, j;
    int mono = 1;
    for (j = 1; j <= 400; ++j) { const uint64_t o = bn_pacer_frame(&p, vblank(&d, j)); mono &= o >= prev; prev = o; }
    j += 300;                                                        /* 5 с без кадров */
    for (uint64_t i = 0; i < 400; ++i, ++j) { const uint64_t o = bn_pacer_frame(&p, vblank(&d, j)); mono &= o >= prev; prev = o; }
    const uint64_t o = bn_pacer_frame(&p, vblank(&d, j - 10));      /* метка из прошлого */
    mono &= o >= prev;
    BN_CHECK(mono);
    BN_CHECK(p.locked || p.on_grid > 700);
    BN_CHECK(rel_err_ppm(bn_pacer_refresh_mhz(&p), 60000) <= 500);
    j += UINT64_C(60) * 60 * 60 * 24;                                /* сутки без кадров */
    bn_pacer_frame(&p, vblank(&d, j));
    BN_CHECK(p.t >= vblank(&d, j) - 2 * MS);
}

int main(void)
{
    BN_RUN(test_smoothing);
    BN_RUN(test_no_drift_one_hour);
    BN_RUN(test_missed_frames);
    BN_RUN(test_fixed_hint_refined);
    BN_RUN(test_divisor);
    BN_RUN(test_due_even_cadence);
    BN_RUN(test_no_vsync_passthrough);
    BN_RUN(test_display_change);
    BN_RUN(test_pause_and_large_times);
    BN_TEST_MAIN_END();
}
