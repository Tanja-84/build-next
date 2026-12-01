/*
 * fps_overlay.h — счётчик кадров поверх кадра (приложение, не симуляция).
 *
 * Панель в правом верхнем углу кадра: число кадров в секунду крупно (цвет — зелёный от 55,
 * жёлтый от 30, красный ниже), кто рисует и в каком разрешении (SW8, GPU, TC — true color),
 * среднее и наибольшее время кадра за последнюю секунду и график времени последних 64 кадров с отметками 60 и 30 кадров/с.
 * Рисуется в кадр приложения (как HUD), поэтому виден в любом режиме, в том числе полноэкранном
 * и поверх кадра GPU. Включение — F8, `--fps`, `?fps=1`; при входе в полноэкранный режим — само.
 */
#ifndef BN_FPS_OVERLAY_H
#define BN_FPS_OVERLAY_H

#include <stdint.h>
#include "render/palette.h"
#include "render/sw8/sw8.h"

#define BN_FPS_HIST  64            /* кадров на графике */
#define BN_FPS_TIMES 256           /* меток времени кадров (окно — последняя секунда, до 255 кадров/с) */

typedef struct {
    uint64_t t[BN_FPS_TIMES];       /* метки времени кадров, нс (кольцо) */
    int32_t  head, count;
    uint32_t ms_x10[BN_FPS_HIST];   /* время кадра, 0,1 мс (кольцо, для графика) */
    int32_t  hhead, hcount;
    uint64_t next_update_ns;        /* числа на панели обновляются 4 раза в секунду */
    int32_t  fps_x10, avg_x10, max_x10;
} bn_fps_meter;

/* Кадр показан в момент now_ns (вызывать один раз на кадр). */
void bn_fps_meter_frame(bn_fps_meter *m, uint64_t now_ns);
/* Панель в кадр f: pal — палитра, в которой кадр выводится (цвета — ближайшие в ней), scale —
 * масштаб интерфейса (1 у кадра 426×240, 2 у 640×400), label — кто рисует и разрешение
 * («SW8 426x240», «TC 1278x720»). */
void bn_fps_overlay_draw(const bn_fps_meter *m, bn_frame8 *f, const bn_palette *pal, int32_t scale, const char *label);

#endif /* BN_FPS_OVERLAY_H */
