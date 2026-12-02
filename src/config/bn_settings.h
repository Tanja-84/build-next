/*
 * bn_settings.h — настройки игрока (M11.2): текстовый файл settings.cfg.
 *
 *   # комментарий
 *   version = 1
 *   renderer = classic            # classic | truecolor | gpu
 *   fps_counter = 0               # 0 | 1 (on/off, yes/no, true/false)
 *   fullscreen = 0
 *   scanlines = 0
 *   bind forward = W, UP          # до 4 клавиш; none — ни одной
 *
 * Файл правится любым редактором. Игра переписывает его, когда игрок меняет что-то клавишами (F2, F4,
 * F8, F11). Порядок строк при записи постоянный. Строки, которые эта версия не понимает (файл от новой
 * версии), не теряются: при записи они идут в конец как были.
 *
 * Модуль без ОС: файл читает и пишет приложение (native — рядом с игрой, браузер — /save в IndexedDB).
 */
#ifndef BN_SETTINGS_H
#define BN_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include "bn_bind.h"
#include "core/bn_buf.h"

#define BN_SETTINGS_VERSION 1
#define BN_SETTINGS_EXTRA   2048

enum { BN_RENDER_CLASSIC = 0, BN_RENDER_GPU = 1, BN_RENDER_TRUECOLOR = 2 };   /* как use_gpu в приложении */

typedef struct {
    int32_t     version;        /* из файла (для предупреждения о новой версии) */
    int32_t     renderer;       /* BN_RENDER_*: 3D-вид при запуске (F4 меняет и запоминает) */
    int32_t     fps_counter;    /* счётчик кадров на экране (F8) */
    int32_t     fullscreen;     /* во весь экран (F11; в браузере не восстанавливается — нужен жест) */
    int32_t     scanlines;      /* F2 */
    bn_bindings bind;
    char        extra[BN_SETTINGS_EXTRA];   /* непонятые строки, через \n */
    uint32_t    extra_len;
} bn_settings;

void    bn_settings_default(bn_settings *s);
/* Разобрать текст поверх s (сначала bn_settings_default). Возвращает число предупреждений; их текст
 * («line 7: unknown key 'FOO' for fire») — в warn через \n, сколько влезет. */
int32_t bn_settings_parse(bn_settings *s, const char *text, size_t len, char *warn, size_t warncap);
/* Текст файла (crlf — переводы строк Windows: Блокнот Windows 7 не понимает одиночный \n). */
void    bn_settings_write(const bn_settings *s, bn_wbuf *out, int crlf);
const char *bn_settings_renderer_name(int32_t renderer);

#endif /* BN_SETTINGS_H */
