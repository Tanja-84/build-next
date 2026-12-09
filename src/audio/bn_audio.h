/*
 * bn_audio.h — звук M5 (spec v2 §3.5 и §7 M5): свой целочисленный микшер, синтезированные
 * звуки и музыка. Устройство вывода — SDL3 (platform/plat_sdl.c), и в native, и в браузере
 * (Web Audio через SDL3); этот модуль только считает отсчёты, поэтому его выход одинаков на
 * native и wasm и проверяется эталонным хэшем (tests/unit/test_audio.c).
 *
 * Звуки — собственные ассеты (ADR-0001): синтезируются кодом при старте (bn_soundbank_make),
 * номера — sim/bn_sounds.h. Музыка — маленький трекер: 4 канала (бас, мелодия, арпеджио,
 * ударные), петля из 8 тактов, своя мелодия.
 *
 * 3D (как xyzsound в Duke3D, BUILD-REFERENCE §7.8, но своё): громкость падает с расстоянием
 * (Z делится на 16), панорама — по углу к источнику относительно взгляда, за спиной чуть
 * тише. Нет прямой видимости (cansee считает приложение) — тише и глуше (фильтр низких
 * частот, «мягче», чем в оригинале). Под водой — общий фильтр и тон ниже.
 *
 * Звуки и музыка из файлов (ADR-0019): пакет BNSOUNDS (docs/formats/BNSOUNDS.md, soundpack.c) —
 * заранее декодированные отсчёты (PCM или IMA ADPCM, 22050 Гц, моно) — загружается поверх
 * синтезированного банка: записи пакета заменяют звуки с теми же номерами, дорожка музыки
 * играет вместо синтезированной мелодии (по кругу). Без пакета всё как в M5.
 *
 * Всё целочисленно: синус — таблица ядра, шум — свой LCG. Модуль проверяется sim_purity.
 */
#ifndef BN_AUDIO_H
#define BN_AUDIO_H

#include <stdint.h>
#include <stddef.h>
#include "core/bn_angle.h"
#include "core/bn_buf.h"
#include "sim/bn_sounds.h"

#define BN_AUDIO_RATE     44100     /* выход: стерео int16 */
#define BN_SFX_RATE       22050     /* звуки в банке: моно int16 */
#define BN_AUDIO_VOICES   32

typedef struct {
    const int16_t *data;
    int32_t        len;              /* отсчётов */
    int32_t        volume;           /* 0..256: собственная громкость звука */
} bn_sample;

typedef struct {
    bn_sample sfx[BN_SND_COUNT];
    int16_t  *storage;
    int32_t   total;                 /* отсчётов во всём банке */
    /* ADR-0019: пакет BNSOUNDS поверх синтезированного банка */
    bn_sample music;                 /* дорожка музыки (22050 Гц, по кругу); len = 0 — синтезированная */
    int16_t  *pack_storage;          /* отсчёты пакета (звуки пакета и музыка указывают сюда) */
    int32_t   pack_sounds;           /* звуков заменено пакетом */
    int32_t   pack_samples;          /* отсчётов в пакете */
    bn_sample synth[BN_SND_COUNT];   /* звуки до первого пакета: следующий пакет ложится снова на них */
} bn_soundbank;

/* Синтезировать все звуки. 0 — успех. */
int      bn_soundbank_make(bn_soundbank *b);
void     bn_soundbank_free(bn_soundbank *b);
uint64_t bn_soundbank_hash(const bn_soundbank *b);

/* ---- пакет звуков BNSOUNDS (ADR-0019) ---- */
enum { BN_SND_KIND_SFX = 0, BN_SND_KIND_MUSIC = 1 };
enum { BN_SND_CODEC_PCM16 = 0, BN_SND_CODEC_ADPCM = 1 };

typedef struct {
    int32_t        kind;             /* BN_SND_KIND_* */
    int32_t        id;               /* номер звука (BN_SND_*) или дорожки музыки (0) */
    int32_t        codec;            /* BN_SND_CODEC_* */
    int32_t        volume;           /* 0..256 */
    const int16_t *pcm;              /* отсчёты, 22050 Гц, моно */
    int32_t        len;
} bn_soundpack_entry;

/* Пакет поверх банка: всё или ничего (при ошибке банк не меняется, текст — в err). 0 — успех.
 * Повторная загрузка заменяет прежний пакет (звуки, которых в новом нет, — снова синтезированные);
 * голоса микшера со звуками прежнего пакета перед этим надо остановить (bn_mixer_stop_all). */
int    bn_soundbank_load_pack(bn_soundbank *b, const void *data, size_t size, char *err, size_t errlen);
/* Записать пакет (инструмент soundpack, тесты). 0 — успех. */
int    bn_soundpack_write(const bn_soundpack_entry *e, int32_t n, bn_wbuf *out);
/* IMA ADPCM: 4 бита на отсчёт, поток с состояния (0, 0), младший полубайт — первый. */
size_t bn_adpcm_bytes(int32_t samples);
void   bn_adpcm_encode(const int16_t *pcm, int32_t n, uint8_t *out);
void   bn_adpcm_decode(const uint8_t *in, int32_t n, int16_t *pcm);

/* ---- музыка ---- */
typedef struct {
    uint32_t pos;                    /* отсчёт внутри шага */
    int32_t  step;                   /* шаг 0..127 (16-е ноты, 8 тактов) */
    uint32_t phase[4];               /* фазы каналов */
    int32_t  env[4];                 /* огибающие, Q15 */
    int32_t  note[4];                /* текущие ноты (MIDI), −1 */
    uint32_t noise;
    int32_t  drum;                   /* 0 — нет, 1 бочка, 2 малый, 3 хэт */
    int32_t  lp;                     /* фильтр баса */
    uint32_t inc[128];               /* шаг фазы ноты (MIDI) при BN_AUDIO_RATE */
    uint32_t track_pos;              /* ADR-0019: отсчёт дорожки пакета (22050 Гц) */
    uint32_t track_frac;             /* доля отсчёта, Q16 */
} bn_music;

/* ---- микшер ---- */
typedef struct {
    int32_t  active;
    int32_t  snd;
    uint32_t pos_q16, step_q16;
    int32_t  vol_l, vol_r;           /* 0..256 */
    int32_t  lp, lp_k;               /* фильтр низких частот (k Q15, 0 — выкл.) */
    int32_t  x, y, z;
    int32_t  sprite;                 /* за кем «следует» (обновляет приложение), −1 */
    int32_t  positional;
    int32_t  occluded;
    uint32_t age;
} bn_voice;

typedef struct {
    bn_voice            v[BN_AUDIO_VOICES];
    const bn_soundbank *bank;
    int32_t             lx, ly, lz;   /* слушатель */
    bn_angle            lang;
    int32_t             underwater;
    int32_t             sfx_vol, music_vol, master_vol;   /* 0..256 */
    int32_t             music_on;
    bn_music            music;
    int32_t             uw_l, uw_r;   /* общий фильтр под водой */
    uint32_t            rng, clock;
} bn_mixer;

void    bn_mixer_init(bn_mixer *m, const bn_soundbank *bank);
void    bn_mixer_listener(bn_mixer *m, int32_t x, int32_t y, int32_t z, bn_angle ang, int32_t underwater);
/* Звук в точке мира (sprite ≥ 0 — следовать за спрайтом). Возвращает номер голоса или −1. */
int32_t bn_mixer_play3d(bn_mixer *m, int32_t snd, int32_t x, int32_t y, int32_t z, int32_t sprite, int32_t occluded);
/* Звук «в голове» (интерфейс, свои шаги). */
int32_t bn_mixer_play2d(bn_mixer *m, int32_t snd, int32_t volume);
/* Сдвинуть источник (за спрайтом) и пересчитать громкость и панораму. */
void    bn_mixer_move(bn_mixer *m, int32_t voice, int32_t x, int32_t y, int32_t z, int32_t occluded);
void    bn_mixer_stop_all(bn_mixer *m);
/* Смешать frames кадров стерео (int16, чередование L, R). */
void    bn_mixer_mix(bn_mixer *m, int16_t *out, int32_t frames);

#endif /* BN_AUDIO_H */
