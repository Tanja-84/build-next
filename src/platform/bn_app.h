/* bn_app.h — диагностика приложения: тики, TPS, FPS (для тестов и web-оболочки). */
#ifndef BN_APP_H
#define BN_APP_H

#include <stdint.h>

typedef struct {
    uint32_t tick;        /* выполнено шагов симуляции */
    uint32_t tps;         /* шагов за последнюю секунду (округлено) */
    uint32_t fps;         /* кадров за последнюю секунду (округлено) */
    uint32_t frames;      /* всего кадров */
    uint32_t dropped;     /* шагов, отброшенных защитой от «спирали смерти» */
    uint64_t sim_hash;    /* хэш состояния симуляции */
    int64_t  sim_q16;     /* время симуляции последнего кадра: (tick << 16) + alpha */
    uint64_t clock_ns;    /* время часов того же кадра (монотонное) */
} bn_app_stats;

void bn_app_get_stats(bn_app_stats *out);

#endif /* BN_APP_H */
