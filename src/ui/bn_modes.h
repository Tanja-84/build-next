/*
 * bn_modes.h — режимы игры для главного меню (DEVLOG #052): что раньше запускали .bat-ярлыки (native) и кнопки
 * страницы демо (браузер), теперь выбирается в меню Games самого движка.
 *
 * У режима — номер страницы (id, как MODES в index.html демо), название и пояснение для меню, аргументы
 * программы на компьютере и в браузере. В аргументах native «@/путь» — путь от каталога программы
 * (bn_plat_base_dir): ярлыки раньше делали cd в него, а двойной щелчок по .exe его не обещает.
 * Браузер: режим запускает страница (Module.onStartMode — у неё свои файлы: мод, журнал, IndexedDB); web —
 * аргументы по умолчанию (для страницы без своего описания режима и для проверки).
 */
#ifndef BN_MODES_H
#define BN_MODES_H

#include <stdint.h>

typedef struct {
    const char *id;           /* «slice», «tutor», …; «title» — главное меню */
    const char *title;        /* пункт меню Games */
    const char *desc;         /* строка внизу меню, когда пункт выбран */
    const char *native;       /* аргументы на компьютере через пробел; NULL — только в браузере */
    const char *web;          /* аргументы в браузере; NULL — только на компьютере */
    int         pulse;        /* DEVLOG #066: название в Games пульсирует (bn_menu_colors.pulse) */
} bn_game_mode;

#define BN_MODE_TITLE_ARGS "--title --testmap voxels --cam 2048,2350,-7000,1536,-30 --orbit"

int32_t             bn_modes_count(void);
const bn_game_mode *bn_modes_get(int32_t i);
int32_t             bn_modes_find(const char *id);      /* −1 — нет */
/* Есть ли режим на этой платформе (web — браузер). */
int                 bn_modes_available(const bn_game_mode *m, int32_t web);

#endif /* BN_MODES_H */
