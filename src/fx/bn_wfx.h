/*
 * bn_wfx.h — оформление мира: следы попаданий и кровь (M15.4, DEVLOG #057; кадры — пак автора ROOFRUN, ADR-0023).
 *
 * Симуляция сообщает только факт (событие BN_EV_FX: пуля попала в материал, удар достал тело, враг погиб);
 * осколки, пыль, искры, брызги, капли, ошмётки, следы пуль и пятна крови живут здесь, вне симуляции: на сеть,
 * повторы, сохранения и хэши они не влияют, у каждого участника — свои. Рисует их рендер как спрайты-добавки
 * (bn_xsprites: SW8 и GPU). Код целочисленный, жребий — свой (без времени и rand()): кадр SW8 с оформлением
 * одинаков на native и в браузере.
 *
 * Без кадров пака (нет контента, --content none) — как до M15.4: на месте попадания — искры BN_PIC_PUFF.
 */
#ifndef BN_WFX_H
#define BN_WFX_H

#include <stdint.h>
#include "render/sw8/sw8_render.h"
#include "sim/bn_game.h"

struct bn_sim_state;

#define BN_WFX_PARTS   640            /* летящие частицы */
#define BN_WFX_HOLES   128            /* следы пуль (кольцо: новый вытесняет самый старый) */
#define BN_WFX_STAINS   96            /* пятна и лужи крови */

typedef struct {
    int32_t  x, y, z;                 /* x, y — Q4 единиц XY; z — Z-единицы */
    int32_t  vx, vy, vz;              /* за тик, в тех же единицах */
    int32_t  sect;
    int32_t  pic;                     /* первый кадр */
    int32_t  hh;                      /* полвысоты (Z): частица лежит на полу центром на столько выше */
    uint32_t ang;                     /* стена и пол — поворот; у направленных — куда летит */
    uint16_t age, life;               /* тики */
    uint16_t cstat;                   /* BN_SPR_TYPE_*, CENTER, TRANS, ONESIDED */
    uint8_t  frames, fticks;          /* кадров и тиков на кадр (1 кадр — без смены) */
    uint8_t  rep, rep_to;             /* размер (x/yrepeat); пятно растёт до rep_to (лужа) */
    uint8_t  flags;                   /* BN_WFX_F_* */
    int8_t   shade;
} bn_wfx_part;

typedef struct {
    const bn_tileset *ts;             /* набор тайлов (размеры кадров) */
    int32_t       art;                /* кадры оформления есть (BN_PIC_FX_*) */
    int32_t       blood;              /* показывать кровь (1 — да) */
    uint32_t      tick;               /* тик, события которого разобраны последними */
    const void   *world;              /* мир частиц: другой мир или скачок тиков — всё стирается */
    uint32_t      rng;
    int32_t       nparts;
    bn_wfx_part   parts[BN_WFX_PARTS];
    int32_t       nholes, hole_next;
    bn_wfx_part   holes[BN_WFX_HOLES];
    int32_t       nstains, stain_next;
    bn_wfx_part   stains[BN_WFX_STAINS];
    uint32_t      events, dropped;    /* статистика: разобрано событий, частиц не нашлось места */
} bn_wfx;

/* Начальное состояние; кадры — из набора тайлов (art — есть ли у набора кадры пака). */
void     bn_wfx_init(bn_wfx *fx, const bn_tileset *ts);
/* Стереть все частицы и следы (новый уровень, загрузка, перезапуск). */
void     bn_wfx_clear(bn_wfx *fx);
/* После тика симуляции: частицы — на тик вперёд, события BN_EV_FX этого тика — в частицы и следы.
 * self_sprite — тело своего игрока (попадания в него не рисуются: камера внутри), −1 — нет. */
void     bn_wfx_tick(bn_wfx *fx, const struct bn_sim_state *s, int32_t self_sprite);
/* Одно событие оформления (BN_EV_FX) — как из тика; стенд оформления (--fx-stand) и тесты. */
void     bn_wfx_event(bn_wfx *fx, const bn_world *w, const bn_event *e);
/* Спрайты-добавки кадра: положение частиц между тиками (alpha_q16 — доля тика), направленные кадры
 * (струи, брызги) — по камере. out->n и списки по секторам — заново. */
void     bn_wfx_build(const bn_wfx *fx, const bn_world *w, const bn_camera *cam, int32_t alpha_q16, bn_xsprites *out);
/* Хэш состояния (тесты: одинаковость на native и wasm). */
uint64_t bn_wfx_hash(const bn_wfx *fx);

#endif /* BN_WFX_H */
