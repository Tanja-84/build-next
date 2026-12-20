/*
 * test_audio.c — звук M5: банк синтезированных звуков, 3D-панорама и затухание, «за
 * стеной» (тише и глуше), под водой, вытеснение голосов; эталонные хэши банка и смешанного
 * фрагмента со звуками и музыкой — одинаковы на native и wasm.
 */
#include "bn_test.h"
#include <stdio.h>
#include <string.h>
#include "audio/bn_audio.h"
#include "core/bn_hash.h"
#include "core/bn_fixed.h"

/* Эталоны: при намеренном изменении звука — обновить отдельным коммитом с записью в DEVLOG. */
#define BN_SOUNDBANK_FNV UINT64_C(0x6aecc45b52a3cc1b)
#define BN_MIX_FNV       UINT64_C(0x7fd56c3b019aeacb)
/* ADR-0019: кодер IMA ADPCM на синтетическом свипе, музыка из пакета в микшере и смена дорожки (native = wasm) */
#define BN_ADPCM_FNV     UINT64_C(0x5db4caabd198c4d9)
#define BN_TRACK_MIX_FNV UINT64_C(0x2d01873d8cb00179)
#define BN_TRACK_SWITCH_FNV UINT64_C(0x88ae7f4b5b08ef31)

static bn_soundbank g_bank;
static bn_mixer g_mix;
static int16_t g_buf[2 * BN_AUDIO_RATE * 2];

static void test_bank(void)
{
    BN_CHECK(bn_soundbank_make(&g_bank) == 0);
    int silent = 0;
    for (int32_t k = 1; k < BN_SND_COUNT; ++k) {
        int32_t peak = 0;
        for (int32_t i = 0; i < g_bank.sfx[k].len; ++i) {
            const int32_t a = g_bank.sfx[k].data[i] < 0 ? -g_bank.sfx[k].data[i] : g_bank.sfx[k].data[i];
            if (a > peak) peak = a;
        }
        if (peak < 2000) { printf("sound %d is almost silent (peak %d)\n", (int)k, (int)peak); silent++; }
    }
    BN_CHECK_EQ_I64(silent, 0);
    const uint64_t h = bn_soundbank_hash(&g_bank);
    printf("soundbank: %d sounds, %d samples (%.1f s), FNV=0x%016llx\n", (int)BN_SND_COUNT, (int)g_bank.total,
           (double)g_bank.total / BN_SFX_RATE, (unsigned long long)h);
    BN_CHECK_EQ_U64(h, BN_SOUNDBANK_FNV);
}

static void test_spatial(void)
{
    bn_mixer_init(&g_mix, &g_bank);
    bn_mixer_listener(&g_mix, 0, 0, 0, 0, 0);                  /* смотрит на восток (+X) */
    const int32_t front = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 1000, 0, 0, -1, 0);
    const int32_t right = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 0, 1000, 0, -1, 0);    /* юг — справа */
    const int32_t left = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 0, -1000, 0, -1, 0);
    const int32_t back = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, -1000, 0, 0, -1, 0);
    const int32_t far = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 30000, 0, 0, -1, 0);
    const int32_t wall = bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 1000, 0, 0, -1, 1);
    const bn_voice *v = g_mix.v;
    printf("pan: front %d/%d right %d/%d left %d/%d back %d/%d far %d/%d occluded %d/%d lp %d\n",
           v[front].vol_l, v[front].vol_r, v[right].vol_l, v[right].vol_r, v[left].vol_l, v[left].vol_r,
           v[back].vol_l, v[back].vol_r, v[far].vol_l, v[far].vol_r, v[wall].vol_l, v[wall].vol_r, v[wall].lp_k);
    BN_CHECK_EQ_I64(v[front].vol_l, v[front].vol_r);
    BN_CHECK(v[right].vol_r > v[right].vol_l * 2);
    BN_CHECK(v[left].vol_l > v[left].vol_r * 2);
    BN_CHECK(v[back].vol_l < v[front].vol_l && v[back].vol_l == v[back].vol_r);
    BN_CHECK(v[far].vol_l == 0 && v[far].vol_r == 0);
    BN_CHECK(v[wall].vol_l < v[front].vol_l && v[wall].lp_k > 0);
    /* за спрайтом: подвинули — громкость пересчитана */
    bn_mixer_move(&g_mix, front, 8000, 0, 0, 0);
    BN_CHECK(g_mix.v[front].vol_l < v[back].vol_l);
    /* голосов не больше BN_AUDIO_VOICES: старые вытесняются */
    for (int i = 0; i < BN_AUDIO_VOICES + 8; ++i) bn_mixer_play3d(&g_mix, BN_SND_SWITCH, 100, 0, 0, -1, 0);
    int active = 0;
    for (int i = 0; i < BN_AUDIO_VOICES; ++i) active += g_mix.v[i].active;
    BN_CHECK_EQ_I64(active, BN_AUDIO_VOICES);
}

static uint64_t mix_scene(int underwater, int32_t *peak)
{
    bn_mixer_init(&g_mix, &g_bank);
    bn_mixer_listener(&g_mix, 0, 0, 0, 0, underwater);
    uint64_t h = BN_HASH_INIT;
    *peak = 0;
    for (int32_t chunk = 0; chunk < 8; ++chunk) {          /* 8 × 0,25 с */
        if (chunk == 0) bn_mixer_play3d(&g_mix, BN_SND_PISTOL, 900, 300, 0, -1, 0);
        if (chunk == 1) bn_mixer_play3d(&g_mix, BN_SND_EXPLOSION, 3000, -2000, 0, -1, 1);
        if (chunk == 3) bn_mixer_play2d(&g_mix, BN_SND_PICKUP, 256);
        if (chunk == 5) bn_mixer_play3d(&g_mix, BN_SND_DOOR_MOVE, -600, 0, 0, -1, 0);
        const int32_t n = BN_AUDIO_RATE / 4;
        bn_mixer_mix(&g_mix, g_buf, n);
        for (int32_t i = 0; i < 2 * n; ++i) {
            h = bn_hash_u32(h, (uint32_t)(uint16_t)g_buf[i]);
            const int32_t a = g_buf[i] < 0 ? -g_buf[i] : g_buf[i];
            if (a > *peak) *peak = a;
        }
    }
    return h;
}

static void test_mix(void)
{
    int32_t peak = 0, peak_uw = 0;
    const uint64_t a = mix_scene(0, &peak), b = mix_scene(0, &peak), uw = mix_scene(1, &peak_uw);
    printf("mix: 2 s FNV=0x%016llx peak %d, underwater peak %d\n", (unsigned long long)a, (int)peak, (int)peak_uw);
    BN_CHECK_EQ_U64(a, b);
    BN_CHECK(uw != a);
    BN_CHECK(peak > 4000 && peak < 32767);
    BN_CHECK_EQ_U64(a, BN_MIX_FNV);
}

/* ---- ADR-0019: пакет BNSOUNDS, IMA ADPCM, музыка из пакета ---- */

/* Синтетический сигнал без float: свип синуса + огибающая (целочисленно, как у движка). */
static void make_signal(int16_t *x, int32_t n, uint32_t seed)
{
    uint32_t ph = 0, inc = 40000000u;
    for (int32_t i = 0; i < n; ++i) {
        ph += inc;
        inc += 3000u + seed;
        const int32_t env = i < n / 2 ? i * 2 * 256 / n : (n - i) * 2 * 256 / n;     /* 0..256 */
        x[i] = (int16_t)(((int64_t)(bn_sin(ph) >> 16) * env) >> 8);
    }
}

static int64_t sq(int64_t v) { return v * v; }

static void test_adpcm(void)
{
    enum { N = 22050 };
    static int16_t x[N], y[N];
    static uint8_t a[N / 2 + 1];
    make_signal(x, N, 0);
    BN_CHECK_EQ_I64((int64_t)bn_adpcm_bytes(N), N / 2);
    BN_CHECK_EQ_I64((int64_t)bn_adpcm_bytes(5), 3);
    bn_adpcm_encode(x, N, a);
    bn_adpcm_decode(a, N, y);
    int64_t sig = 0, err = 0;
    for (int32_t i = 0; i < N; ++i) { sig += sq(x[i]); err += sq((int64_t)x[i] - y[i]); }
    printf("adpcm: signal %lld, error %lld (%lld:1), FNV=0x%016llx\n", (long long)sig, (long long)err,
           (long long)(err ? sig / err : 0), (unsigned long long)bn_hash_bytes(BN_HASH_INIT, a, sizeof a));
    BN_CHECK(err * 300 < sig);                       /* лучше 25 дБ на тоне */
    BN_CHECK_EQ_U64(bn_hash_bytes(BN_HASH_INIT, a, sizeof a), BN_ADPCM_FNV);
}

static void test_pack(void)
{
    enum { NS = 3000, NM = 22050 };
    static int16_t s1[NS], s2[NS], mu[NM];
    make_signal(s1, NS, 1);
    make_signal(s2, NS, 7);
    make_signal(mu, NM, 3);
    const bn_soundpack_entry e[3] = {
        { BN_SND_KIND_SFX, BN_SND_PISTOL, BN_SND_CODEC_PCM16, 230, s1, NS },
        { BN_SND_KIND_SFX, BN_SND_GLASS, BN_SND_CODEC_ADPCM, 180, s2, NS },
        { BN_SND_KIND_MUSIC, 0, BN_SND_CODEC_ADPCM, 160, mu, NM },
    };
    bn_wbuf w;
    bn_wbuf_init(&w);
    BN_CHECK(bn_soundpack_write(e, 3, &w) == 0);
    BN_CHECK_EQ_I64((int64_t)w.size, 20 + 3 * 16 + NS * 2 + NS / 2 + NM / 2 + 8);
    bn_soundbank b;
    BN_CHECK(bn_soundbank_make(&b) == 0);
    const bn_sample synth_pistol = b.sfx[BN_SND_PISTOL], synth_glass = b.sfx[BN_SND_GLASS];
    char err[256];
    /* испорченный пакет: банк не меняется */
    w.data[40] ^= 1;
    BN_CHECK(bn_soundbank_load_pack(&b, w.data, w.size, err, sizeof err) != 0);
    printf("damaged pack: %s\n", err);
    BN_CHECK(b.sfx[BN_SND_PISTOL].data == synth_pistol.data && b.music[0].len == 0 && b.npacks == 0);
    w.data[40] ^= 1;
    BN_CHECK(bn_soundbank_load_pack(&b, w.data, w.size, err, sizeof err) == 0);
    BN_CHECK_EQ_I64(b.pack_sounds, 2);
    BN_CHECK_EQ_I64(b.sfx[BN_SND_PISTOL].len, NS);
    BN_CHECK_EQ_I64(b.sfx[BN_SND_PISTOL].volume, 230);
    BN_CHECK(memcmp(b.sfx[BN_SND_PISTOL].data, s1, sizeof s1) == 0);           /* PCM — без потерь */
    BN_CHECK_EQ_I64(b.sfx[BN_SND_GLASS].len, NS);
    BN_CHECK_EQ_I64(b.music[0].len, NM);
    BN_CHECK_EQ_I64(b.music[0].volume, 160);
    BN_CHECK_EQ_I64(b.music_tracks, 1);
    BN_CHECK(b.sfx[BN_SND_EXPLOSION].len > 0 && b.sfx[BN_SND_EXPLOSION].data != NULL);   /* прочие — синтезированные */
    /* второй пакет (только звук стекла) — поверх первого: пистолет и музыка остаются из первого */
    bn_wbuf w2;
    bn_wbuf_init(&w2);
    BN_CHECK(bn_soundpack_write(&e[1], 1, &w2) == 0);
    const int16_t *glass1 = b.sfx[BN_SND_GLASS].data;
    BN_CHECK(bn_soundbank_load_pack(&b, w2.data, w2.size, err, sizeof err) == 0);
    BN_CHECK_EQ_I64(b.npacks, 2);
    BN_CHECK_EQ_I64(b.sfx[BN_SND_PISTOL].len, NS);
    BN_CHECK(b.sfx[BN_SND_GLASS].data != glass1 && b.sfx[BN_SND_GLASS].data != synth_glass.data);
    BN_CHECK_EQ_I64(b.music[0].len, NM);
    /* убрать пакеты: снова синтезированные, музыки нет */
    bn_soundbank_clear_packs(&b);
    BN_CHECK(b.sfx[BN_SND_PISTOL].data == synth_pistol.data && b.sfx[BN_SND_PISTOL].len == synth_pistol.len);
    BN_CHECK(b.sfx[BN_SND_GLASS].data == synth_glass.data);
    BN_CHECK(b.music[0].len == 0 && b.music_tracks == 0 && b.npacks == 0);
    /* версия 1 (только дорожка 0) читается; дорожка 3 в версии 1 — ошибка */
    {
        bn_wbuf v;
        bn_wbuf_init(&v);
        const bn_soundpack_entry m3 = { BN_SND_KIND_MUSIC, 3, BN_SND_CODEC_ADPCM, 100, mu, NM };
        for (int pass = 0; pass < 2; ++pass) {
            v.size = 0;
            BN_CHECK(bn_soundpack_write(pass ? &m3 : &e[2], 1, &v) == 0);
            v.data[8] = 1;                                           /* version = 1, сумма — заново */
            v.size -= 8;
            const uint64_t hh = bn_hash_bytes(BN_HASH_INIT, v.data, v.size);
            for (int i = 0; i < 8; ++i) bn_wbuf_u8(&v, (uint8_t)(hh >> (8 * i)));
            const int rc = bn_soundbank_load_pack(&b, v.data, v.size, err, sizeof err);
            if (pass) printf("version 1, track 3: %s\n", err);
            BN_CHECK(pass ? rc != 0 : rc == 0);
        }
        BN_CHECK_EQ_I64(b.music[0].len, NM);
        bn_soundbank_clear_packs(&b);
        bn_wbuf_free(&v);
    }
    /* неверные записи */
    const bn_soundpack_entry bad = { BN_SND_KIND_SFX, BN_SND_PISTOL, BN_SND_CODEC_PCM16, 300, s1, NS };
    bn_wbuf w3;
    bn_wbuf_init(&w3);
    BN_CHECK(bn_soundpack_write(&bad, 1, &w3) != 0);
    /* музыка из пакета в микшере: детерминированно, по кругу, звучит */
    BN_CHECK(bn_soundbank_load_pack(&b, w.data, w.size, err, sizeof err) == 0);
    static bn_mixer m;
    bn_mixer_init(&m, &b);
    static int16_t out[2 * BN_AUDIO_RATE];
    uint64_t h = BN_HASH_INIT;
    int32_t peak = 0;
    for (int32_t k = 0; k < 3; ++k) {                /* 3 с: дорожка 1 с прошла по кругу трижды */
        bn_mixer_mix(&m, out, BN_AUDIO_RATE);
        for (int32_t i = 0; i < 2 * BN_AUDIO_RATE; ++i) {
            h = bn_hash_u32(h, (uint32_t)(uint16_t)out[i]);
            if (out[i] > peak) peak = out[i];
        }
    }
    printf("track mix: 3 s FNV=0x%016llx peak %d, position %u\n", (unsigned long long)h, (int)peak, (unsigned)m.music.track_pos[0]);
    BN_CHECK(peak > 1000);
    BN_CHECK(m.music.track_pos[0] < (uint32_t)NM);
    BN_CHECK_EQ_U64(h, BN_TRACK_MIX_FNV);
    /* смена дорожки: вторая дорожка (3) — в другом пакете; прежняя затухает, новая нарастает, место
     * дорожки 0 сохраняется; заказанной дорожки нет — тишина (без синтезированной), пока она не придёт */
    static int16_t m3pcm[NM / 2];
    make_signal(m3pcm, NM / 2, 11);
    const bn_soundpack_entry m3 = { BN_SND_KIND_MUSIC, 3, BN_SND_CODEC_ADPCM, 200, m3pcm, NM / 2 };
    bn_wbuf w4;
    bn_wbuf_init(&w4);
    BN_CHECK(bn_soundpack_write(&m3, 1, &w4) == 0);
    BN_CHECK(bn_soundbank_load_pack(&b, w4.data, w4.size, err, sizeof err) == 0);
    BN_CHECK_EQ_I64(b.music_tracks, 2);
    bn_mixer_set_track(&m, 3);
    const uint32_t pos0 = m.music.track_pos[0];
    h = BN_HASH_INIT;
    bn_mixer_mix(&m, out, BN_AUDIO_RATE);
    for (int32_t i = 0; i < 2 * BN_AUDIO_RATE; ++i) h = bn_hash_u32(h, (uint32_t)(uint16_t)out[i]);
    printf("track switch 0 -> 3: FNV=0x%016llx, now %d gain %d, track 0 kept at %u (was %u)\n", (unsigned long long)h,
           (int)m.music.track, (int)m.music.track_gain, (unsigned)m.music.track_pos[0], (unsigned)pos0);
    BN_CHECK_EQ_I64(m.music.track, 3);
    BN_CHECK_EQ_I64(m.music.track_gain, 65536);
    BN_CHECK(m.music.track_pos[0] > pos0 && m.music.track_pos[0] < pos0 + BN_SFX_RATE / 2);   /* ≈0,3 с затухания */
    BN_CHECK_EQ_U64(h, BN_TRACK_SWITCH_FNV);
    bn_mixer_set_track(&m, 5);                       /* дорожки 5 нет: тишина */
    bn_mixer_mix(&m, out, BN_AUDIO_RATE);
    int32_t loud = 0;
    for (int32_t i = BN_AUDIO_RATE; i < 2 * BN_AUDIO_RATE; ++i) loud |= out[i] != 0;
    BN_CHECK_EQ_I64(loud, 0);
    bn_wbuf_free(&w4);
    bn_wbuf_free(&w);
    bn_wbuf_free(&w2);
    bn_wbuf_free(&w3);
    bn_soundbank_free(&b);
}

/* DEVLOG #070: пакет по частям (браузер докачивает музыку посреди игры) — при любом бюджете шага банк тот же, что при
 * загрузке целиком, до последнего шага банк не меняется, ошибки — те же. */
/* DEVLOG #071: адаптивная цель очереди вывода (браузер): провал при работавшем цикле — +шаг до потолка; провал при
 * стоявшем цикле — запас прежний; 10 с без провалов — −полшага, не ниже базы; провалы без роста счётчика не считаются. */
static void test_qtarget(void)
{
    bn_audio_qtarget q;
    memset(&q, 0, sizeof q);
    const int32_t B = 3072;
    uint64_t played = 0, under = 0;
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B);            /* без провалов — база */
    under += 300; played += 1000;
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B + BN_AUDIO_Q_STEP);
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B + BN_AUDIO_Q_STEP);   /* тот же счётчик */
    under += 128;
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 0), B + BN_AUDIO_Q_STEP);   /* цикл стоял */
    for (int i = 0; i < 10; ++i) { under += 1; (void)bn_audio_qtarget_update(&q, B, under, played, 1); }
    BN_CHECK_EQ_I64(q.extra, BN_AUDIO_Q_EXTRA);                                     /* потолок */
    played += BN_AUDIO_Q_QUIET - 1;
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B + BN_AUDIO_Q_EXTRA);  /* ещё не 10 с */
    played += 1;
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B + BN_AUDIO_Q_EXTRA - BN_AUDIO_Q_STEP / 2);
    for (int i = 0; i < 20; ++i) { played += BN_AUDIO_Q_QUIET; (void)bn_audio_qtarget_update(&q, B, under, played, 1); }
    BN_CHECK_EQ_I64(q.extra, 0);                                                    /* назад к базе, не ниже */
    BN_CHECK_EQ_I64(bn_audio_qtarget_update(&q, B, under, played, 1), B);
}

static void test_pack_steps(void)
{
    enum { NS = 3001, NM = 22051 };
    static int16_t s1[NS], s2[NS], mu[NM];
    make_signal(s1, NS, 2);
    make_signal(s2, NS, 5);
    make_signal(mu, NM, 9);
    const bn_soundpack_entry e[3] = {
        { BN_SND_KIND_SFX, BN_SND_PISTOL, BN_SND_CODEC_PCM16, 200, s1, NS },
        { BN_SND_KIND_MUSIC, 2, BN_SND_CODEC_ADPCM, 150, mu, NM },
        { BN_SND_KIND_SFX, BN_SND_GLASS, BN_SND_CODEC_ADPCM, 180, s2, NS },
    };
    bn_wbuf w;
    bn_wbuf_init(&w);
    BN_CHECK(bn_soundpack_write(e, 3, &w) == 0);
    char err[256];
    bn_soundbank ref;
    BN_CHECK(bn_soundbank_make(&ref) == 0);
    BN_CHECK(bn_soundbank_load_pack(&ref, w.data, w.size, err, sizeof err) == 0);
    const uint64_t want = bn_soundbank_hash(&ref);
    static const uint32_t budgets[] = { 1, 7, 4096, 100000 };
    for (unsigned i = 0; i < sizeof budgets / sizeof budgets[0]; ++i) {
        bn_soundbank b;
        BN_CHECK(bn_soundbank_make(&b) == 0);
        const uint64_t before = bn_soundbank_hash(&b);
        bn_soundpack_loader L;
        bn_soundpack_loader_init(&L, w.data, w.size);
        int rc, steps = 0, unchanged = 1;
        while ((rc = bn_soundpack_loader_step(&L, &b, budgets[i], err, sizeof err)) == 1) {
            steps++;
            if (b.npacks != 0) unchanged = 0;
        }
        unchanged &= before != 0;
        BN_CHECK_EQ_I64(rc, 0);
        BN_CHECK(unchanged);
        BN_CHECK_EQ_U64(bn_soundbank_hash(&b), want);
        BN_CHECK_EQ_I64(b.music[2].len, NM);
        BN_CHECK(memcmp(b.music[2].data, ref.music[2].data, NM * sizeof(int16_t)) == 0);
        printf("pack in steps of %u: %d steps, bank as loaded at once\n", (unsigned)budgets[i], steps + 1);
        bn_soundpack_loader_free(&L);
        bn_soundbank_free(&b);
    }
    /* испорченный пакет по частям: ошибка та же, банк не меняется; брошенная загрузка — без утечек (ASan) */
    w.data[50] ^= 1;
    bn_soundbank b;
    BN_CHECK(bn_soundbank_make(&b) == 0);
    bn_soundpack_loader L;
    bn_soundpack_loader_init(&L, w.data, w.size);
    int rc;
    while ((rc = bn_soundpack_loader_step(&L, &b, 333, err, sizeof err)) == 1) {}
    BN_CHECK_EQ_I64(rc, -1);
    BN_CHECK(strstr(err, "checksum mismatch") != NULL);
    BN_CHECK_EQ_I64(b.npacks, 0);
    w.data[50] ^= 1;
    bn_soundpack_loader_init(&L, w.data, w.size);
    for (int k = 0; k < 5; ++k) BN_CHECK_EQ_I64(bn_soundpack_loader_step(&L, &b, 2000, err, sizeof err), 1);   /* не до конца */
    bn_soundpack_loader_free(&L);
    BN_CHECK_EQ_I64(b.npacks, 0);
    bn_soundbank_free(&b);
    bn_soundbank_free(&ref);
    bn_wbuf_free(&w);
}

int main(void)
{
    BN_RUN(test_bank);
    BN_RUN(test_spatial);
    BN_RUN(test_mix);
    BN_RUN(test_adpcm);
    BN_RUN(test_pack);
    BN_RUN(test_pack_steps);
    BN_RUN(test_qtarget);
    bn_soundbank_free(&g_bank);
    BN_TEST_MAIN_END();
}
