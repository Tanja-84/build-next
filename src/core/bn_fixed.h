/*
 * bn_fixed.h — детерминированная целочисленная арифметика Build-Next.
 *
 * ADR-0002: координаты — int32 в единицах Build (Z ×16), промежуточные
 * произведения — только int64. Здесь собраны аналоги семейства
 * mulscale/divscale/dmulscale из Build (написаны заново, не скопированы).
 *
 * Семантика округления (совпадает с Build):
 *   - сдвиг вправо int64 — арифметический, то есть округление к −∞;
 *   - деление `/` — к нулю (как x86 idiv).
 * Приведение int64 → int32 вне диапазона в C11 implementation-defined.
 * Поддерживаемые компиляторы (gcc, clang, emcc, MSVC) берут младшие 32 бита.
 * Вызывающий код обязан держать результат в диапазоне int32.
 */
#ifndef BN_FIXED_H
#define BN_FIXED_H

#include <stdint.h>

/* Арифметический сдвиг вправо отрицательных чисел в C11 — implementation-defined.
 * Требуем его явно: на неподходящем компиляторе сборка остановится. */
_Static_assert(((int32_t)-1 >> 1) == -1, "bn_fixed: arithmetic right shift (int32) required");
_Static_assert(((int64_t)-1 >> 1) == -1, "bn_fixed: arithmetic right shift (int64) required");
_Static_assert((-7 / 2) == -3, "bn_fixed: division must truncate toward zero");

/* Мир Build: ±131072 по X/Y (editorgridextent), Z в 16 раз точнее. */
#define BN_WORLD_EXTENT      131072
#define BN_Z_SHIFT           4          /* z = xy_units << 4 */

/* (a*b) >> s, s в [0..62] */
static inline int32_t bn_mulscale(int32_t a, int32_t b, int s)
{
    return (int32_t)(((int64_t)a * (int64_t)b) >> s);
}

/* (a*b + c*d) >> s — без промежуточного переполнения int32 */
static inline int32_t bn_dmulscale(int32_t a, int32_t b, int32_t c, int32_t d, int s)
{
    return (int32_t)(((int64_t)a * (int64_t)b + (int64_t)c * (int64_t)d) >> s);
}

/* (a << s) / b. Сдвиг влево отрицательного числа — UB, поэтому умножение. b != 0. */
static inline int32_t bn_divscale(int32_t a, int32_t b, int s)
{
    return (int32_t)(((int64_t)a * ((int64_t)1 << s)) / (int64_t)b);
}

/* a*b/c с промежуточным int64 (аналог scale() из Build). c != 0. */
static inline int32_t bn_scale(int32_t a, int32_t b, int32_t c)
{
    return (int32_t)(((int64_t)a * (int64_t)b) / (int64_t)c);
}

static inline int32_t bn_abs32(int32_t v)  { return v < 0 ? -v : v; }
static inline int64_t bn_abs64(int64_t v)  { return v < 0 ? -v : v; }
static inline int32_t bn_min32(int32_t a, int32_t b) { return a < b ? a : b; }
static inline int32_t bn_max32(int32_t a, int32_t b) { return a > b ? a : b; }
static inline int32_t bn_clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* floor(sqrt(v)) для v >= 0, побитовый метод: детерминирован и не требует FPU.
 * Нужен для длин в мире ±131072 (dx*dx+dy*dy до ~6.9e10 не влезает в int32). */
static inline uint32_t bn_isqrt64(uint64_t v)
{
    uint64_t res = 0;
    uint64_t bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit != 0) {
        if (v >= res + bit) {
            v  -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return (uint32_t)res;
}

/* Длина вектора (dx, dy) в единицах мира, округление вниз. */
static inline int32_t bn_length2d(int32_t dx, int32_t dy)
{
    uint64_t sq = (uint64_t)((int64_t)dx * dx) + (uint64_t)((int64_t)dy * dy);
    return (int32_t)bn_isqrt64(sq);
}

#endif /* BN_FIXED_H */
