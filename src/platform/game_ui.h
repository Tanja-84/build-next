/*
 * game_ui.h — игровой интерфейс приложения (M5): звук по событиям симуляции, HUD (оружие в
 * руках, здоровье, броня, патроны, ключи, счётчики, сообщения, экраны смерти и конца уровня),
 * вспышки палитры (урон, подбор, вода).
 *
 * Это слой приложения, не симуляции: читает bn_sim_state, ничего в нём не меняет, поэтому
 * на хэш и повтор не влияет.
 */
#ifndef BN_GAME_UI_H
#define BN_GAME_UI_H

#include "ui/bn_captions.h"
#include <stddef.h>
#include <stdint.h>
#include "audio/bn_audio.h"
#include "render/palette.h"
#include "render/sw8/sw8.h"
#include "render/sw8/sw8_pal.h"
#include "render/sw8/sw8_tiles.h"
#include "render/vis/bn_camera.h"
#include "sim/bn_sim.h"

typedef struct {
    bn_soundbank bank;
    bn_mixer     mixer;
    int32_t      audio_ok;            /* устройство открыто */
    int32_t      bank_ok;
    char         msg[48];
    int32_t      msg_ticks;
    bn_palette   flash;               /* палитра с вспышкой этого кадра */
    int32_t      flash_on;
    int32_t      flash_rgbk[4];       /* та же вспышка цветом и долей (из 256) — для кадра true color (M9.5) */
    /* M11.4: доступность (ставит приложение из настроек) */
    int32_t      subtitles;           /* подписи к звукам */
    int32_t      flashes;             /* вспышки урона и подбора (0 — нет; тёмный экран смерти и вода — остаются) */
    bn_captions  caps;
    /* шаги (DEVLOG #045): звук по пройденному пути — его считает приложение, симуляция не меняется */
    int32_t      step_dist, step_foot, step_ground, step_air_vz;   /* свой игрок */
    int32_t      astep_sprite[BN_GAME_MAX_ACTORS];                 /* враги: чей слот (−1 — нет), путь, нога */
    int32_t      astep_x[BN_GAME_MAX_ACTORS], astep_y[BN_GAME_MAX_ACTORS], astep_dist[BN_GAME_MAX_ACTORS];
    int32_t      steps_own, steps_world, landings;                 /* сколько сыграно (проверка без звука) */
    /* оружие (DEVLOG #050, как в Saltline): вариант звука без повтора подряд, «хвост» эха, гильза с задержкой */
    uint32_t     rng;                                              /* свой ГПСЧ слоя звука (не симуляции) */
    uint8_t      last_variant[BN_SND_COUNT];
    int32_t      shots, tails, shells, impacts, whizzes;          /* сколько сыграно (проверка без звука) */
} bn_ui;

/* Создать банк звуков и микшер; audio — открыть устройство вывода. 0 — успех. */
int  bn_ui_init(bn_ui *ui, int audio);
/* ADR-0019: пакет звуков BNSOUNDS (звуки и музыка из файлов) поверх синтезированного банка.
 * 0 — загружен, −1 — ошибка (текст — в err; банк не меняется). */
int  bn_ui_load_sounds(bn_ui *ui, const void *data, size_t size, char *err, size_t errlen);
void bn_ui_shutdown(bn_ui *ui);
/* Перезапуск уровня: тишина, без сообщений. */
void bn_ui_reset(bn_ui *ui);

/* После каждого тика: события симуляции → звук (с прямой видимостью от слушателя) и
 * сообщения для игрока me. Выстрел (PISTOL, TROOPER_SHOT) — слоями, как в Saltline (DEVLOG #050): случайный
 * вариант, «хвост» эха (в помещении или под открытым небом) и гильза через 0,35–0,55 с (о металл — звонче,
 * в воде — нет); попадания, рикошеты и свист пули — случайный вариант, не тот же, что в прошлый раз. */
void bn_ui_tick_events(bn_ui *ui, const bn_sim_state *s, int32_t me, const bn_camera *listener);
/* Шаги после тика (DEVLOG #045): свой игрок — «в голове», враги на земле и другие игроки — в мире;
 * покрытие — по тайлу пола (металл, дерево, вода, остальное — камень); приземление после прыжка. */
void bn_ui_tick_steps(bn_ui *ui, const bn_sim_state *s, int32_t me, const bn_camera *listener);
/* Раз в кадр: слушатель, звуки за спрайтами, подкачка в устройство. */
void bn_ui_audio_frame(bn_ui *ui, const bn_sim_state *s, const bn_camera *listener, int32_t underwater);
/* HUD поверх 3D-кадра; t_q16 — время (тик и доля) для покачивания оружия. */
void bn_ui_draw_hud(bn_ui *ui, bn_frame8 *f, const bn_tileset *ts, const bn_paldata *pd,
                    const bn_sim_state *s, int32_t me, int64_t t_q16);
/* Палитра кадра: базовая или со вспышкой. Возвращает &ui->flash или base. */
const bn_palette *bn_ui_palette(bn_ui *ui, const bn_sim_state *s, int32_t me, int32_t underwater, const bn_palette *base);

#endif /* BN_GAME_UI_H */
