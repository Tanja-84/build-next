/*
 * bn_save.h — сохранение и загрузка игры (M11.1, spec v2 §7 M11 «сохранения и загрузки с версиями»).
 *
 * Сохранение — всё состояние симуляции (инвариант 8): тик, ГПСЧ, свёртка ввода, настройки игрока,
 * игроки, игровой слой (bn_game: эффекты, актёры, оружие) и мир (секторы, стены, порталы, спрайты,
 * их списки и зоны досягаемости движущихся секторов). Загруженная игра продолжается бит в бит так
 * же, как продолжилась бы без сохранения. Хэш состояния (bn_sim_hash) записан в файл и сверяется
 * после загрузки.
 *
 * Файл .bnsave (little-endian, все поля по одному, как BNMAP — без памяти структур: выравнивание и
 * порядок байтов платформы на файл не влияют, native = wasm):
 *   "BNSAVE\0\0", u32 версия формата, u32 версия состояния, u64 хэш содержимого, u64 хэш состояния,
 *   u32 тик, u32 игроков, подпись (u32 длина ≤ 63 + байты);
 *   части: 4 байта имени + u32 длина + данные — "SIM " (тик, ГПСЧ, свёртка ввода, настройки игрока),
 *   "PLAY" (игроки), "WRLD" (мир), "GAME" (игровой слой); незнакомые части пропускаются;
 *   u64 FNV-1a всего, что до него (порча файла).
 *
 * **Версия состояния** BN_SAVE_SIM_VERSION. Добавили поле в состояние или изменили его смысл —
 * допишите поле в save.c и увеличьте версию. Старые сохранения тогда получат понятный отказ
 * (BN_SAVE_ERR_ENGINE), а не загрузятся криво. Проверки размеров структур в save.c не дадут
 * забыть про save.c (инвариант 8ab в HANDBOOK).
 *
 * Модуль чистый (sim_purity): файлы читает и пишет приложение, здесь — только память.
 */
#ifndef BN_SAVE_H
#define BN_SAVE_H

#include <stddef.h>
#include <stdint.h>
#include "bn_sim.h"
#include "core/bn_buf.h"

#define BN_SAVE_VERSION      1      /* версия формата файла (заголовок, части) */
#define BN_SAVE_SIM_VERSION  8      /* версия состояния симуляции: увеличивать при изменении его полей
                                       (2 — DEVLOG #050: вода, water_dz игрока, swim/swim_t;
                                        3 — DEVLOG #056: магазин, действия рук, пинок и толчок;
                                        4 — DEVLOG #058: 12 слотов оружия, заряжание по одному патрону;
                                        5 — DEVLOG #059: захват игрока, поля сценария timer3 и mode;
                                        6 — DEVLOG #060: прицеливание aim_t, рост для попадания врагов;
                                        7 — DEVLOG #061: холодное оружие — hold_t, combo, queued, gun;
                                        8 — DEVLOG #062: захват за ногу grab_leg) */
#define BN_SAVE_LABEL_MAX    63

enum {
    BN_SAVE_OK          =  0,
    BN_SAVE_ERR_FORMAT  = -1,       /* не сохранение Build-Next */
    BN_SAVE_ERR_VERSION = -2,       /* формат новее, чем умеет этот движок */
    BN_SAVE_ERR_ENGINE  = -3,       /* другая версия состояния симуляции (другая версия движка) */
    BN_SAVE_ERR_CONTENT = -4,       /* другая карта, сценарии или мод */
    BN_SAVE_ERR_CORRUPT = -5,       /* файл повреждён */
    BN_SAVE_ERR_STATE   = -6        /* загружено, но списки спрайтов или хэш состояния не те */
};

typedef struct {
    uint32_t version, sim_version;
    uint64_t content, sim_hash;
    uint32_t tick, nplayers;
    char     label[BN_SAVE_LABEL_MAX + 1];
} bn_save_info;

/* Сохранить s (с миром) в out. content — хэш содержимого (карта, сценарии, мод: решает приложение),
 * label — подпись для списка сохранений (карта, время игры). 0 — успех. */
int         bn_save_write(const bn_sim_state *s, uint64_t content, const char *label, bn_wbuf *out);
/* Только заголовок (список слотов); сумма файла проверяется. 0 — успех, иначе BN_SAVE_ERR_*. */
int         bn_save_peek(const void *data, size_t size, bn_save_info *info);
/* Загрузить в s и w (w создан bn_world_create). content — ожидаемый хэш содержимого (0 — не
 * проверять). Сценарии остаются те, что в s->scripts (NULL — bn_scripts_active()).
 * 0 — успех. Ошибки FORMAT…CORRUPT находятся до записи: s и w не меняются. BN_SAVE_ERR_STATE —
 * s и w уже переписаны, но не сошлись с сохранённым: игру надо начать заново. info можно NULL. */
int         bn_save_read(const void *data, size_t size, uint64_t content, bn_sim_state *s, bn_world *w, bn_save_info *info);
const char *bn_save_error(int code);

#endif /* BN_SAVE_H */
