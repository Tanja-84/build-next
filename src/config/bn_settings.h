/*
 * bn_settings.h — настройки игрока (M11.2): текстовый файл settings.cfg.
 *
 *   # комментарий
 *   version = 4
 *   renderer = classic            # classic | truecolor | gpu (DEVLOG #053: программа с окном на компьютере —
 *                                 # truecolor и fullscreen = 1 по умолчанию; DEVLOG #068: и браузер — truecolor;
 *                                 # это решает приложение, здесь — classic, 0)
 *   fps_counter = 0               # 0 | 1 (on/off, yes/no, true/false)
 *   fullscreen = 0
 *   scanlines = 0
 *   fps_limit = 1                 # DEVLOG #051: не больше 60 кадров/с + вертикальная синхронизация
 *                                 # (старое имя vsync читается так же)
 *   fov = 90                      # угол обзора 60–120° (горизонтальный у кадра 4:3)
 *   subtitles = 0                 # подписи к звукам (с направлением)
 *   screen_flashes = 1            # вспышки экрана от урона и подбора
 *   screen_shake = 1              # тряска камеры от взрывов и землетрясений
 *   mouse_sensitivity = 100       # 10–400 %
 *   invert_mouse = 0              # мышь вверх — взгляд вниз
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

/* 1 — M11.2–M11.4 (строки M11.4 добавлены, старые файлы читаются с умолчаниями); 2 — DEVLOG #053: на компьютере
 * по умолчанию truecolor и во весь экран; файл версии 1 с прежними умолчаниями (classic, окно) приложение переводит;
 * 3 — DEVLOG #068: и в браузере по умолчанию truecolor (файл браузера версии 1–2 с classic приложение переводит);
 * 4 — DEVLOG #069: в браузере субтитры выключены (файл браузера версии 1–3 с subtitles = 1 приложение переводит) */
#define BN_SETTINGS_VERSION 4
#define BN_SETTINGS_EXTRA   2048
#define BN_SENS_MIN         10
#define BN_SENS_MAX         400

enum { BN_RENDER_CLASSIC = 0, BN_RENDER_GPU = 1, BN_RENDER_TRUECOLOR = 2 };   /* как use_gpu в приложении */

typedef struct {
    int32_t     version;        /* из файла (для предупреждения о новой версии) */
    int32_t     renderer;       /* BN_RENDER_*: 3D-вид при запуске (F4 меняет и запоминает) */
    int32_t     fps_counter;    /* счётчик кадров на экране (F8) */
    int32_t     fullscreen;     /* во весь экран (F11; в браузере не восстанавливается — нужен жест) */
    int32_t     scanlines;      /* F2 */
    /* M11.4 */
    int32_t     fps_limit;      /* DEVLOG #051: 1 — не больше 60 кадров/с (свой таймер) и вертикальная синхронизация;
                                * 0 — сколько успеет машина. В файле — fps_limit (старое имя vsync — то же) */
    int32_t     fov;            /* угол обзора, градусы (BN_FOV_MIN..BN_FOV_MAX в bn_camera.h, 90) */
    int32_t     subtitles;      /* подписи к звукам */
    int32_t     screen_flashes; /* вспышки экрана (урон, подбор) */
    int32_t     screen_shake;   /* тряска камеры */
    int32_t     mouse_sens;     /* чувствительность мыши, % (BN_SENS_MIN..BN_SENS_MAX) */
    int32_t     invert_mouse;   /* мышь по вертикали наоборот */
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
