/*
 * soundpack.c — пакет звуков BNSOUNDS и кодек IMA ADPCM (ADR-0019, docs/formats/BNSOUNDS.md).
 *
 * Звуки и музыка из файлов декодируются заранее, инструментом (tools/soundpack: WAV → пакет), в
 * целочисленные отсчёты; движок только распаковывает пакет при загрузке в тот же банк int16, что и
 * синтезированные звуки (bn_audio.h). Код целочисленный (проверяется sim_purity): одинаковый пакет —
 * одинаковые отсчёты на native и wasm.
 *
 * IMA ADPCM (общедоступный алгоритм IMA/DVI): 4 бита на отсчёт, шаг из таблицы 89 значений,
 * состояние кодера — предсказание и номер шага; поток непрерывный, начинается с (0, 0); младший
 * полубайт — первый отсчёт.
 */
#include "bn_audio.h"
#include "core/bn_hash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PACK_VERSION 2u                         /* 2: дорожки музыки 0..15; версия 1 (только дорожка 0) читается */
#define HEADER_BYTES 20u
#define ENTRY_BYTES  16u
#define MAX_ENTRIES  256u
#define MAX_SAMPLES  (BN_SFX_RATE * 600)       /* 10 минут на запись */

static const uint8_t k_magic[8] = { 'B', 'N', 'S', 'O', 'U', 'N', 'D', 'S' };

static const int16_t k_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767,
};
static const int8_t k_index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

typedef struct { int32_t pred, index; } adpcm_state;

static int16_t adpcm_step(adpcm_state *st, uint32_t n)
{
    const int32_t step = k_step[st->index];
    int32_t diff = step >> 3;
    if (n & 4u) diff += step;
    if (n & 2u) diff += step >> 1;
    if (n & 1u) diff += step >> 2;
    st->pred += (n & 8u) ? -diff : diff;
    if (st->pred > 32767) st->pred = 32767;
    if (st->pred < -32768) st->pred = -32768;
    st->index += k_index[n & 7u];
    if (st->index < 0) st->index = 0;
    if (st->index > 88) st->index = 88;
    return (int16_t)st->pred;
}

size_t bn_adpcm_bytes(int32_t samples)
{
    return (size_t)(samples + 1) / 2;
}

void bn_adpcm_encode(const int16_t *pcm, int32_t n, uint8_t *out)
{
    adpcm_state st = { 0, 0 };
    memset(out, 0, bn_adpcm_bytes(n));
    for (int32_t i = 0; i < n; ++i) {
        int32_t diff = (int32_t)pcm[i] - st.pred, step = k_step[st.index];
        uint32_t code = 0;
        if (diff < 0) { code = 8; diff = -diff; }
        if (diff >= step) { code |= 4; diff -= step; }
        step >>= 1;
        if (diff >= step) { code |= 2; diff -= step; }
        step >>= 1;
        if (diff >= step) code |= 1;
        adpcm_step(&st, code);                       /* то же состояние, что у декодера */
        out[i >> 1] |= (uint8_t)(code << ((i & 1) * 4));
    }
}

/* Отсчёты from … from + n − 1 потока (состояние st — после отсчёта from − 1): распаковка частями даёт те же отсчёты. */
static void adpcm_decode_part(adpcm_state *st, const uint8_t *in, uint32_t from, uint32_t n, int16_t *pcm)
{
    for (uint32_t i = from; i < from + n; ++i) pcm[i] = adpcm_step(st, (uint32_t)(in[i >> 1] >> ((i & 1) * 4)) & 15u);
}

void bn_adpcm_decode(const uint8_t *in, int32_t n, int16_t *pcm)
{
    adpcm_state st = { 0, 0 };
    if (n > 0) adpcm_decode_part(&st, in, 0, (uint32_t)n, pcm);
}

/* ---- запись пакета ---- */

int bn_soundpack_write(const bn_soundpack_entry *e, int32_t n, bn_wbuf *out)
{
    if (n <= 0 || n > (int32_t)MAX_ENTRIES) return -1;
    size_t bytes[MAX_ENTRIES];
    for (int32_t i = 0; i < n; ++i) {
        if (e[i].len <= 0 || e[i].len > MAX_SAMPLES || e[i].volume < 0 || e[i].volume > 256) return -1;
        if (e[i].codec != BN_SND_CODEC_PCM16 && e[i].codec != BN_SND_CODEC_ADPCM) return -1;
        bytes[i] = e[i].codec == BN_SND_CODEC_PCM16 ? (size_t)e[i].len * 2 : bn_adpcm_bytes(e[i].len);
    }
    bn_wbuf_bytes(out, k_magic, 8);
    bn_wbuf_u32(out, PACK_VERSION);
    bn_wbuf_u32(out, (uint32_t)n);
    bn_wbuf_u32(out, 0);
    for (int32_t i = 0; i < n; ++i) {
        bn_wbuf_u8(out, (uint8_t)e[i].kind);
        bn_wbuf_u8(out, (uint8_t)e[i].codec);
        bn_wbuf_u16(out, (uint16_t)e[i].id);
        bn_wbuf_u32(out, (uint32_t)e[i].len);
        bn_wbuf_u16(out, (uint16_t)e[i].volume);
        bn_wbuf_u16(out, 0);
        bn_wbuf_u32(out, (uint32_t)bytes[i]);
    }
    for (int32_t i = 0; i < n; ++i) {
        if (e[i].codec == BN_SND_CODEC_PCM16) {
            for (int32_t k = 0; k < e[i].len; ++k) bn_wbuf_i16(out, e[i].pcm[k]);
        } else {
            uint8_t *a = (uint8_t *)malloc(bytes[i]);
            if (!a) return -1;
            bn_adpcm_encode(e[i].pcm, e[i].len, a);
            bn_wbuf_bytes(out, a, bytes[i]);
            free(a);
        }
    }
    if (out->failed) return -1;
    const uint64_t h = bn_hash_bytes(BN_HASH_INIT, out->data, out->size);
    for (int i = 0; i < 8; ++i) bn_wbuf_u8(out, (uint8_t)(h >> (8 * i)));
    return out->failed ? -1 : 0;
}

/* ---- загрузка в банк ---- */

/* DEVLOG #070: пакет загружается по частям (bn_soundpack_loader) — сумма, заголовок, распаковка с бюджетом на шаг, затем
 * запись в банк разом. Браузер докачивает музыку посреди игры: целиком пакет распаковывался до 22 мс (wasm) — кадр
 * терялся; шагами по ~0,5–1 мс — нет. bn_soundbank_load_pack — тот же загрузчик без бюджета: результат и ошибки прежние. */
typedef struct { uint8_t kind, codec; uint16_t id, volume; uint32_t samples, bytes; } entry;

enum { LD_START = 0, LD_HASH, LD_HEADER, LD_DECODE, LD_COMMIT, LD_DONE, LD_FAILED = -1 };

#define FAIL(...) do { if (err && errlen) snprintf(err, errlen, __VA_ARGS__); bn_soundpack_loader_free(L); \
                       L->stage = LD_FAILED; return -1; } while (0)

void bn_soundpack_loader_init(bn_soundpack_loader *L, const void *data, size_t size)
{
    memset(L, 0, sizeof *L);
    L->p = (const uint8_t *)data;
    L->size = size;
    L->stage = LD_START;
}

void bn_soundpack_loader_free(bn_soundpack_loader *L)
{
    free(L->ent);
    free(L->store);
    L->ent = NULL;
    L->store = NULL;
}

/* Заголовок и таблица записей (всё проверяется до распаковки), память под отсчёты. */
static int load_header(bn_soundpack_loader *L, const bn_soundbank *b, char *err, size_t errlen)
{
    const uint8_t *p = L->p;
    bn_rbuf r;
    bn_rbuf_init(&r, p, L->size - 8);
    bn_rbuf_skip(&r, 8);
    const uint32_t version = bn_rbuf_u32(&r), count = bn_rbuf_u32(&r), flags = bn_rbuf_u32(&r);
    if (version != 1u && version != PACK_VERSION) FAIL("unsupported BNSOUNDS version %ld", (long)version);
    if (b->npacks >= BN_SOUND_PACKS_MAX) FAIL("too many sound packs (max %d)", BN_SOUND_PACKS_MAX);
    if (flags != 0) FAIL("unknown pack flags 0x%lx", (long)flags);
    if (count == 0 || count > MAX_ENTRIES) FAIL("bad entry count %ld", (long)count);
    if (bn_rbuf_left(&r) < (size_t)count * ENTRY_BYTES) FAIL("truncated entry table");
    entry *ent = (entry *)calloc(count, sizeof *ent);
    L->ent = ent;
    if (!ent) FAIL("out of memory");
    size_t data_bytes = 0, samples = 0;
    for (uint32_t i = 0; i < count; ++i) {
        entry *e = &ent[i];
        e->kind = bn_rbuf_u8(&r);
        e->codec = bn_rbuf_u8(&r);
        e->id = bn_rbuf_u16(&r);
        e->samples = bn_rbuf_u32(&r);
        e->volume = bn_rbuf_u16(&r);
        const uint16_t reserved = bn_rbuf_u16(&r);
        e->bytes = bn_rbuf_u32(&r);
        if (reserved != 0) FAIL("entry %ld: bad reserved field", (long)i);
        if (e->kind == BN_SND_KIND_SFX) {
            if (e->id == 0 || e->id >= BN_SND_COUNT) FAIL("entry %ld: sound %ld is not 1..%d", (long)i, (long)e->id, BN_SND_COUNT - 1);
        } else if (e->kind == BN_SND_KIND_MUSIC) {
            if (version == 1u ? e->id != 0 : e->id >= BN_MUSIC_TRACKS)
                FAIL("entry %ld: music track %ld (version %ld: 0..%d)", (long)i, (long)e->id, (long)version,
                     version == 1u ? 0 : BN_MUSIC_TRACKS - 1);
        } else FAIL("entry %ld: unknown kind %ld", (long)i, (long)e->kind);
        if (e->samples < 2 || e->samples > MAX_SAMPLES) FAIL("entry %ld: %ld samples", (long)i, (long)e->samples);
        if (e->volume > 256) FAIL("entry %ld: volume %ld over 256", (long)i, (long)e->volume);
        const size_t need = e->codec == BN_SND_CODEC_PCM16 ? (size_t)e->samples * 2
                          : e->codec == BN_SND_CODEC_ADPCM ? bn_adpcm_bytes((int32_t)e->samples) : 0;
        if (!need) FAIL("entry %ld: unknown codec %ld", (long)i, (long)e->codec);
        if (e->bytes != need) FAIL("entry %ld: data size %ld, expected %ld", (long)i, (long)e->bytes, (long)need);
        for (uint32_t k = 0; k < i; ++k)
            if (ent[k].kind == e->kind && ent[k].id == e->id) FAIL("entry %ld: duplicate id %ld", (long)i, (long)e->id);
        data_bytes += need;
        samples += e->samples;
    }
    if (r.failed || bn_rbuf_left(&r) != data_bytes) FAIL("data size mismatch");
    L->store = (int16_t *)malloc(samples * sizeof(int16_t));
    if (!L->store) FAIL("out of memory");
    L->count = count;
    L->samples = samples;
    L->dpos = r.pos;
    L->at = 0;
    L->cur = L->done = 0;
    L->pred = L->index = 0;
    return 0;
}

int bn_soundpack_loader_step(bn_soundpack_loader *L, bn_soundbank *b, uint32_t budget, char *err, size_t errlen)
{
    if (err && errlen && L->stage == LD_START) err[0] = '\0';
    if (L->stage == LD_DONE) return 0;
    if (L->stage == LD_FAILED) return -1;
    if (L->stage == LD_START) {
        if (L->size < HEADER_BYTES + 8 || memcmp(L->p, k_magic, 8) != 0) FAIL("not a BNSOUNDS pack");
        L->hash = BN_HASH_INIT;
        L->pos = 0;
        L->stage = LD_HASH;
    }
    if (L->stage == LD_HASH) {                                   /* сумма FNV-1a — частями (поток) */
        const size_t left = L->size - 8 - L->pos, n = left < budget ? left : budget;
        L->hash = bn_hash_bytes(L->hash, L->p + L->pos, n);
        L->pos += n;
        budget -= (uint32_t)n;
        if (L->pos < L->size - 8) return 1;
        uint64_t want = 0;
        for (int i = 7; i >= 0; --i) want = (want << 8) | L->p[L->size - 8 + (size_t)i];
        if (L->hash != want) FAIL("checksum mismatch: the pack is damaged");
        L->stage = LD_HEADER;
    }
    if (L->stage == LD_HEADER) {
        if (load_header(L, b, err, errlen)) return -1;
        L->stage = LD_DECODE;
    }
    if (L->stage == LD_DECODE) {                                 /* распаковка: не больше budget отсчётов за шаг */
        const entry *ent = (const entry *)L->ent;
        while (L->cur < L->count) {
            const entry *e = &ent[L->cur];
            if (budget == 0) return 1;
            const uint32_t left = e->samples - L->done, n = left < budget ? left : budget;
            const uint8_t *d = L->p + L->dpos;
            int16_t *out = L->store + L->at;
            if (e->codec == BN_SND_CODEC_PCM16) {
                for (uint32_t k = L->done; k < L->done + n; ++k) out[k] = (int16_t)(uint16_t)(d[2 * k] | (d[2 * k + 1] << 8));
            } else {
                adpcm_state st = { L->pred, L->index };
                adpcm_decode_part(&st, d, L->done, n, out);
                L->pred = st.pred;
                L->index = st.index;
            }
            L->done += n;
            budget -= n;
            if (L->done == e->samples) {                         /* запись готова — следующая с начала потока */
                L->at += e->samples;
                L->dpos += e->bytes;
                L->cur++;
                L->done = 0;
                L->pred = L->index = 0;
            }
        }
        L->stage = LD_COMMIT;
    }
    /* применить: всё проверено и распаковано — заменить звуки и дорожки банка (поверх прежних) разом */
    if (b->npacks >= BN_SOUND_PACKS_MAX) FAIL("too many sound packs (max %d)", BN_SOUND_PACKS_MAX);
    if (b->npacks == 0) memcpy(b->synth, b->sfx, sizeof b->synth);
    const entry *ent = (const entry *)L->ent;
    size_t at = 0;
    for (uint32_t i = 0; i < L->count; ++i) {
        const entry *e = &ent[i];
        bn_sample *s = e->kind == BN_SND_KIND_SFX ? &b->sfx[e->id] : &b->music[e->id];
        s->data = L->store + at;
        s->len = (int32_t)e->samples;
        s->volume = e->volume;
        at += e->samples;
    }
    b->pack_storage[b->npacks++] = L->store;
    L->store = NULL;                                             /* теперь — у банка */
    b->pack_sounds = b->music_tracks = 0;
    for (int32_t k = 1; k < BN_SND_COUNT; ++k) b->pack_sounds += b->sfx[k].data != b->synth[k].data;
    for (int32_t k = 0; k < BN_MUSIC_TRACKS; ++k) b->music_tracks += b->music[k].len > 0;
    b->pack_samples += (int32_t)L->samples;
    bn_soundpack_loader_free(L);
    L->stage = LD_DONE;
    return 0;
}

int bn_soundbank_load_pack(bn_soundbank *b, const void *data, size_t size, char *err, size_t errlen)
{
    bn_soundpack_loader L;
    bn_soundpack_loader_init(&L, data, size);
    int rc;
    while ((rc = bn_soundpack_loader_step(&L, b, UINT32_MAX, err, errlen)) == 1) {}
    bn_soundpack_loader_free(&L);
    return rc;
}

void bn_soundbank_clear_packs(bn_soundbank *b)
{
    if (b->npacks == 0) return;
    memcpy(b->sfx, b->synth, sizeof b->sfx);
    memset(b->music, 0, sizeof b->music);
    for (int32_t i = 0; i < b->npacks; ++i) { free(b->pack_storage[i]); b->pack_storage[i] = NULL; }
    b->npacks = b->pack_sounds = b->pack_samples = b->music_tracks = 0;
}
