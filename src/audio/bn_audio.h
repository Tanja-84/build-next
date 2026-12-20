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
#define BN_AUDIO_VOICES   48        /* DEVLOG #050: было 32 — выстрел теперь из нескольких слоёв */
#define BN_MUSIC_TRACKS   16        /* ADR-0019, BNSOUNDS v2: дорожки музыки 0..15 */
#define BN_SOUND_PACKS_MAX 16       /* пакетов BNSOUNDS поверх банка одновременно */

typedef struct {
    const int16_t *data;
    int32_t        len;              /* отсчётов */
    int32_t        volume;           /* 0..256: собственная громкость звука */
} bn_sample;

typedef struct {
    bn_sample sfx[BN_SND_COUNT];
    int16_t  *storage;
    int32_t   total;                 /* отсчётов во всём банке */
    /* ADR-0019: пакеты BNSOUNDS поверх синтезированного банка (каждый следующий — поверх прежних) */
    bn_sample music[BN_MUSIC_TRACKS];  /* дорожки музыки (22050 Гц, по кругу); len = 0 — дорожки нет */
    int16_t  *pack_storage[BN_SOUND_PACKS_MAX];   /* отсчёты пакетов (звуки и музыка пакетов указывают сюда) */
    int32_t   npacks;
    int32_t   pack_sounds;           /* звуков заменено пакетами */
    int32_t   pack_samples;          /* отсчётов во всех пакетах */
    int32_t   music_tracks;          /* дорожек музыки из пакетов */
    bn_sample synth[BN_SND_COUNT];   /* звуки до первого пакета (bn_soundbank_clear_packs возвращает их) */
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
    int32_t        id;               /* номер звука (BN_SND_*) или дорожки музыки (0..BN_MUSIC_TRACKS − 1) */
    int32_t        codec;            /* BN_SND_CODEC_* */
    int32_t        volume;           /* 0..256 */
    const int16_t *pcm;              /* отсчёты, 22050 Гц, моно */
    int32_t        len;
} bn_soundpack_entry;

/* Пакет поверх банка (и поверх прежних пакетов: его записи заменяют те же звуки и дорожки): всё или
 * ничего (при ошибке банк не меняется, текст — в err). 0 — успех. */
int    bn_soundbank_load_pack(bn_soundbank *b, const void *data, size_t size, char *err, size_t errlen);
/* DEVLOG #070: тот же пакет — по частям, без рывка посреди игры (браузер докачивает музыку после запуска). init —
 * данные пакета (живут до конца загрузки); step — работа не больше чем на budget байт суммы или отсчётов распаковки:
 * 1 — ещё, 0 — готово (звуки и дорожки пакета в банке разом, как у bn_soundbank_load_pack), −1 — ошибка (err);
 * free — бросить загрузку (после 0 и −1 вызывать не обязательно). */
typedef struct {
    const uint8_t *p;
    size_t   size, pos;
    int32_t  stage;
    uint64_t hash;
    void    *ent;                    /* таблица записей (внутренняя) */
    uint32_t count, cur, done;       /* записей, текущая, распаковано её отсчётов */
    int32_t  pred, index;            /* состояние IMA ADPCM текущей записи */
    int16_t *store;
    size_t   at, dpos, samples;
} bn_soundpack_loader;
void   bn_soundpack_loader_init(bn_soundpack_loader *L, const void *data, size_t size);
int    bn_soundpack_loader_step(bn_soundpack_loader *L, bn_soundbank *b, uint32_t budget, char *err, size_t errlen);
void   bn_soundpack_loader_free(bn_soundpack_loader *L);
/* Убрать все пакеты: снова синтезированные звуки, музыки из файлов нет. Голоса микшера со звуками
 * пакетов перед этим надо остановить (bn_mixer_stop_all). */
void   bn_soundbank_clear_packs(bn_soundbank *b);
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
    uint32_t track_pos[BN_MUSIC_TRACKS];    /* ADR-0019: отсчёт каждой дорожки (22050 Гц): вернулись — играет дальше */
    uint32_t track_frac[BN_MUSIC_TRACKS];   /* доля отсчёта, Q16 */
    int32_t  track, track_next;      /* что играет и что заказано (bn_mixer_set_track) */
    int32_t  track_gain;             /* Q16: переход — затухание старой, нарастание новой */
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
    int32_t  gain;                   /* 0..256: громкость этого голоса (слой выстрела, свои шаги) */
    int32_t  delay;                  /* кадров вывода до начала звука (гильза падает позже выстрела) */
} bn_voice;

typedef struct {
    bn_voice            v[BN_AUDIO_VOICES];
    const bn_soundbank *bank;
    int32_t             lx, ly, lz;   /* слушатель */
    bn_angle            lang;
    int32_t             underwater;
    int32_t             sfx_vol, music_vol, master_vol;   /* 0..256 */
    int32_t             music_on;
    int32_t             music_files;  /* 1 — музыка только из пакетов: пока дорожки нет — тишина, а не синтезированная */
    bn_music            music;
    int32_t             uw_l, uw_r;   /* общий фильтр под водой */
    uint32_t            rng, clock;
} bn_mixer;

void    bn_mixer_init(bn_mixer *m, const bn_soundbank *bank);
/* ADR-0019: какую дорожку музыки играть (0..BN_MUSIC_TRACKS − 1). Смена — прежняя затухает, новая
 * нарастает (по 0,3 с); у каждой дорожки своё место — вернулись к ней, играет дальше. Музыка из пакетов
 * играет, если в банке есть хоть одна дорожка или music_files = 1; иначе — синтезированная. */
void    bn_mixer_set_track(bn_mixer *m, int32_t track);
void    bn_mixer_listener(bn_mixer *m, int32_t x, int32_t y, int32_t z, bn_angle ang, int32_t underwater);
/* Звук в точке мира (sprite ≥ 0 — следовать за спрайтом). Возвращает номер голоса или −1. */
int32_t bn_mixer_play3d(bn_mixer *m, int32_t snd, int32_t x, int32_t y, int32_t z, int32_t sprite, int32_t occluded);
/* То же со своей громкостью (0..256) и задержкой (мс): слои выстрела — «хвост», гильза (DEVLOG #050). */
int32_t bn_mixer_play3d_ex(bn_mixer *m, int32_t snd, int32_t x, int32_t y, int32_t z, int32_t sprite, int32_t occluded,
                           int32_t volume, int32_t delay_ms);
/* Звук «в голове» (интерфейс, свои шаги). */
int32_t bn_mixer_play2d(bn_mixer *m, int32_t snd, int32_t volume);
/* Сдвинуть источник (за спрайтом) и пересчитать громкость и панораму. */
void    bn_mixer_move(bn_mixer *m, int32_t voice, int32_t x, int32_t y, int32_t z, int32_t occluded);
void    bn_mixer_stop_all(bn_mixer *m);
/* Смешать frames кадров стерео (int16, чередование L, R). */
void    bn_mixer_mix(bn_mixer *m, int16_t *out, int32_t frames);

/* DEVLOG #071: цель очереди вывода — адаптивный буфер (как буфер выравнивания задержки в VoIP: Ramjee и др., 1994).
 * Очередь короткая — звук отстаёт от кадра меньше; длинная — переживает остановку главного потока дольше. Провал
 * вывода (выход играл тишину), пока цикл кадров работал, — цель +BN_AUDIO_Q_STEP, не больше base + BN_AUDIO_Q_EXTRA;
 * BN_AUDIO_Q_QUIET отсчётов без провалов — −BN_AUDIO_Q_STEP / 2, не ниже base. Провалы после паузы цикла длиннее
 * наибольшей очереди (вкладка скрыта, страница висела — запас её не покрыл бы) запас не растят: это решает платформа
 * (loop_ran). Целые числа, без часов: under и played — счётчики выхода. */
#define BN_AUDIO_Q_STEP   1024                  /* ≈ 23 мс при 44 100 Гц */
#define BN_AUDIO_Q_EXTRA  3072                  /* запас — не больше ≈ 70 мс сверх базы */
#define BN_AUDIO_Q_QUIET  (10 * BN_AUDIO_RATE)  /* 10 с без провалов — запас меньше */
typedef struct {
    int32_t  extra;        /* запас сверх базы, отсчёты */
    uint64_t under_seen;   /* счётчик провалов выхода — последнее учтённое значение */
    uint64_t quiet_from;   /* сыграно отсчётов на последнем изменении запаса или провале */
} bn_audio_qtarget;
/* under — отсчётов тишины на выходе всего, played — сыграно всего, loop_ran — цикл кадров с прошлого вызова работал
 * без долгих пауз. Возвращает цель очереди: base + запас. */
int32_t bn_audio_qtarget_update(bn_audio_qtarget *q, int32_t base, uint64_t under, uint64_t played, int loop_ran);

#endif /* BN_AUDIO_H */
