/*
 * test_save.c — сохранения M11.1 (src/sim/save.c): загруженная игра продолжается бит в бит.
 *
 * Три карты с ботами: «срез» (бот-проходчик, бой, двери, вода, телепорт, выход), «зоопарк
 * эффектов» (2 игрока-бота: вращение, поезд, двери, свет) и порталы (экскурсия бота). Демо каждой
 * проигрывается заново; каждые EVERY тиков игра A сохраняется и загружается в игру B (другой мир,
 * другое состояние). Проверяется:
 *   - сразу после загрузки хэш тот же, и сохранение B побайтно равно сохранению A;
 *   - B идёт дальше тем же вводом SPAN тиков: хэш на каждом тике как у A, в конце сохранения
 *     снова побайтно равны;
 *   - одно сохранение из середины доигрывается до конца демо (на «срезе» — до выхода с уровня).
 * Отказы: не сохранение, новее формат, другая версия состояния, другое содержимое, порча,
 * неверные длины частей, незнакомая часть (пропускается), подменённый хэш состояния. При отказе до
 * записи игра и мир не меняются.
 * Свёртка хэшей всех сохранений — эталон BN_SAVE_FNV, одинаковый на native и wasm.
 */
#include "bn_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/bn_hash.h"
#include "sim/bn_save.h"
#include "sim/bn_walk.h"
#include "sim/bn_demo.h"
#include "world/bn_testmaps.h"

#define EVERY 300u
#define SPAN  240u
#define BN_SAVE_FNV UINT64_C(0x22f4a5fe4218c7fd)

static bn_sim_state g_a, g_b, g_c, g_t;
static uint64_t g_fold = BN_HASH_INIT;
static uint32_t g_saves, g_loads, g_ticks_checked;
static size_t g_max_size;

static void save(const bn_sim_state *s, bn_wbuf *b, const char *label)
{
    bn_wbuf_init(b);
    BN_CHECK_EQ_I64(bn_save_write(s, UINT64_C(0xC0FFEE), label, b), BN_SAVE_OK);
    if (b->size > g_max_size) g_max_size = b->size;
    g_saves++;
}

static int same_bytes(const bn_wbuf *x, const bn_wbuf *y)
{
    return x->size == y->size && memcmp(x->data, y->data, x->size) == 0;
}

static void inputs_at(const bn_demo *d, uint32_t t, bn_input in[BN_MAX_PLAYERS])
{
    memset(in, 0, sizeof(bn_input) * BN_MAX_PLAYERS);
    for (uint32_t p = 0; p < d->nplayers; ++p) in[p] = d->inputs[(size_t)t * d->nplayers + p];
}

/* Проиграть демо на A с сохранениями; B — короткие продолжения, C — одно до конца. */
static void check_demo(const char *name, const bn_world *map, const bn_demo *d, int expect_done)
{
    bn_world *wa = bn_world_create(), *wb = bn_world_create(), *wc = bn_world_create();
    BN_CHECK(wa && wb && wc);
    if (!wa || !wb || !wc) return;
    BN_CHECK(bn_world_copy(wa, map) == 0);
    bn_sim_init(&g_a, d->seed, d->nplayers);
    bn_sim_attach_world(&g_a, wa, NULL);
    /* B и C — «чужие» состояния: другая игра на другой карте, сохранение должно заменить всё */
    BN_CHECK(bn_testmap_build(wb, BN_TESTMAP_TESTBED, 0) == 0);
    bn_sim_init(&g_b, 99, 3);
    bn_sim_attach_world(&g_b, wb, NULL);
    g_c = g_b;
    g_c.world = wc;
    BN_CHECK(bn_world_copy(wc, wb) == 0);

    const uint32_t mid = d->ticks / 2 / EVERY * EVERY;
    uint32_t b_until = 0, c_on = 0, mism = 0, checks = 0;
    bn_input in[BN_MAX_PLAYERS];
    for (uint32_t t = 0; t <= d->ticks; ++t) {
        if (t % EVERY == 0 && t < d->ticks) {
            bn_wbuf sa, sb;
            char label[64];
            snprintf(label, sizeof label, "%s %u", name, t);
            save(&g_a, &sa, label);
            g_fold = bn_hash_u64(g_fold, bn_hash_bytes(BN_HASH_INIT, sa.data, sa.size));
            bn_save_info info;
            const int rc = bn_save_read(sa.data, sa.size, UINT64_C(0xC0FFEE), &g_b, wb, &info);
            BN_CHECK_EQ_I64(rc, BN_SAVE_OK);
            g_loads++;
            BN_CHECK_EQ_U64(bn_sim_hash(&g_b), bn_sim_hash(&g_a));
            BN_CHECK_EQ_I64(info.tick, t);
            BN_CHECK(strcmp(info.label, label) == 0);
            save(&g_b, &sb, label);
            BN_CHECK(same_bytes(&sa, &sb));
            b_until = t + SPAN;
            if (t == mid) {
                BN_CHECK_EQ_I64(bn_save_read(sa.data, sa.size, 0, &g_c, wc, NULL), BN_SAVE_OK);
                c_on = 1;
                g_loads++;
            }
            bn_wbuf_free(&sa);
            bn_wbuf_free(&sb);
        }
        if (t == b_until && t > 0) {
            bn_wbuf sa, sb;
            save(&g_a, &sa, "end");
            save(&g_b, &sb, "end");
            BN_CHECK(same_bytes(&sa, &sb));
            g_fold = bn_hash_u64(g_fold, bn_hash_bytes(BN_HASH_INIT, sb.data, sb.size));
            bn_wbuf_free(&sa);
            bn_wbuf_free(&sb);
            b_until = 0;
        }
        if (t == d->ticks) break;
        inputs_at(d, t, in);
        bn_sim_tick(&g_a, in);
        const uint64_t ha = bn_sim_hash(&g_a);
        if (b_until) {
            bn_sim_tick(&g_b, in);
            checks++;
            if (bn_sim_hash(&g_b) != ha && !mism) { mism = t + 1; printf("  %s: B differs after tick %u\n", name, t + 1); }
        }
        if (c_on) {
            bn_sim_tick(&g_c, in);
            checks++;
            if (bn_sim_hash(&g_c) != ha && !mism) { mism = t + 1; printf("  %s: C differs after tick %u\n", name, t + 1); }
        }
    }
    BN_CHECK_EQ_I64(mism, 0);
    BN_CHECK(c_on);
    BN_CHECK_EQ_U64(bn_sim_hash(&g_c), bn_sim_hash(&g_a));
    if (expect_done) {
        BN_CHECK(g_a.game.level_done != 0);
        BN_CHECK(g_c.game.level_done != 0);
    }
    g_ticks_checked += checks;
    g_fold = bn_hash_u64(g_fold, bn_sim_hash(&g_a));
    printf("%s: %u ticks, %u players, sprites hiwater %d, saved every %u, %u ticks continued after loads, level done %s\n",
           name, d->ticks, d->nplayers, (int)wa->sprite_hiwater, EVERY, checks, g_a.game.level_done ? "yes" : "no");
    bn_world_destroy(wa);
    bn_world_destroy(wb);
    bn_world_destroy(wc);
}

/* ---- отказы ---- */
static void fix_sum(uint8_t *data, size_t size)
{
    const uint64_t h = bn_hash_bytes(BN_HASH_INIT, data, size - 8);
    for (int i = 0; i < 8; ++i) data[size - 8 + (size_t)i] = (uint8_t)(h >> (8 * i));
}

static void put_u32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Смещение части id (её 4 байт имени) или 0. */
static size_t find_chunk(const uint8_t *d, size_t size, const char *id)
{
    size_t pos = 8 + 4 + 4 + 8 + 8 + 4 + 4;
    pos += 4 + get_u32(d + pos);
    while (pos + 8 <= size - 8) {
        if (!memcmp(d + pos, id, 4)) return pos;
        pos += 8 + get_u32(d + pos + 4);
    }
    return 0;
}

static void test_rejects(const bn_world *map)
{
    bn_world *wa = bn_world_create(), *wt = bn_world_create();
    BN_CHECK(wa && wt);
    if (!wa || !wt) return;
    BN_CHECK(bn_world_copy(wa, map) == 0);
    bn_sim_init(&g_a, 5, 2);
    bn_sim_attach_world(&g_a, wa, NULL);
    bn_bot bots[2];
    bn_bot_init(&bots[0], 11);
    bn_bot_init(&bots[1], 12);
    bn_input in[BN_MAX_PLAYERS];
    memset(in, 0, sizeof in);
    for (int t = 0; t < 600; ++t) {
        for (int p = 0; p < 2; ++p) bn_bot_input(&bots[p], wa, &g_a.players[p], &in[p]);
        bn_sim_tick(&g_a, in);
    }

    /* без мира — не сохраняется */
    bn_sim_init(&g_t, 1, 1);
    bn_wbuf e;
    bn_wbuf_init(&e);
    BN_CHECK(bn_save_write(&g_t, 0, NULL, &e) != BN_SAVE_OK);
    bn_wbuf_free(&e);

    /* цель: другая игра, она не должна меняться при отказах */
    BN_CHECK(bn_testmap_build(wt, BN_TESTMAP_TESTBED, 0) == 0);
    bn_sim_init(&g_t, 77, 1);
    bn_sim_attach_world(&g_t, wt, NULL);
    const uint64_t t_hash = bn_sim_hash(&g_t);

    bn_wbuf s;
    save(&g_a, &s, "a label that is longer than sixty-three characters, so it gets cut at 63");
    bn_save_info info;
    BN_CHECK_EQ_I64(bn_save_peek(s.data, s.size, &info), BN_SAVE_OK);
    BN_CHECK_EQ_I64(info.tick, 600);
    BN_CHECK_EQ_I64(info.nplayers, 2);
    BN_CHECK_EQ_I64((int64_t)strlen(info.label), BN_SAVE_LABEL_MAX);
    BN_CHECK_EQ_U64(info.sim_hash, bn_sim_hash(&g_a));
    BN_CHECK_EQ_I64(info.version, BN_SAVE_VERSION);
    BN_CHECK_EQ_I64(info.sim_version, BN_SAVE_SIM_VERSION);

    uint8_t *x = (uint8_t *)malloc(s.size + 64);
    BN_CHECK(x != NULL);
    if (!x) return;
    int rejects = 0;
#define EXPECT(sz, content, code) do { \
        BN_CHECK_EQ_I64(bn_save_read(x, (sz), (content), &g_t, wt, NULL), (code)); \
        BN_CHECK_EQ_U64(bn_sim_hash(&g_t), t_hash); rejects++; } while (0)

    memcpy(x, s.data, s.size);
    EXPECT(s.size, UINT64_C(0xBAD), BN_SAVE_ERR_CONTENT);               /* другая карта или мод */
    EXPECT(20, 0, BN_SAVE_ERR_FORMAT);                                     /* обрезан до заголовка */
    x[0] = 'X';
    EXPECT(s.size, 0, BN_SAVE_ERR_FORMAT);                                 /* не сохранение */
    memcpy(x, s.data, s.size);
    put_u32(x + 8, BN_SAVE_VERSION + 1);
    EXPECT(s.size, 0, BN_SAVE_ERR_VERSION);                                /* формат новее */
    memcpy(x, s.data, s.size);
    put_u32(x + 12, BN_SAVE_SIM_VERSION + 1);
    fix_sum(x, s.size);
    EXPECT(s.size, 0, BN_SAVE_ERR_ENGINE);                                 /* другая версия состояния */
    memcpy(x, s.data, s.size);
    x[s.size / 2] ^= 0x10;
    EXPECT(s.size, 0, BN_SAVE_ERR_CORRUPT);                                /* порча */
    memcpy(x, s.data, s.size);
    EXPECT(s.size - 100, 0, BN_SAVE_ERR_CORRUPT);                          /* обрезан */
    memcpy(x, s.data, s.size);
    const size_t gpos = find_chunk(x, s.size, "GAME");
    BN_CHECK(gpos > 0);
    put_u32(x + gpos + 8 + 12, get_u32(x + gpos + 8 + 12) + 1);           /* актёров на 1 больше, длина та же */
    fix_sum(x, s.size);
    EXPECT(s.size, 0, BN_SAVE_ERR_CORRUPT);
    memcpy(x, s.data, s.size);
    const size_t wpos = find_chunk(x, s.size, "WRLD");
    BN_CHECK(wpos > 0);
    memcpy(x + wpos, "PLAY", 4);                                          /* мира нет (два PLAY) */
    fix_sum(x, s.size);
    EXPECT(s.size, 0, BN_SAVE_ERR_CORRUPT);
#undef EXPECT

    /* незнакомая часть пропускается */
    memcpy(x, s.data, s.size - 8);
    memcpy(x + s.size - 8, "XTRA", 4);
    put_u32(x + s.size - 4, 4);
    put_u32(x + s.size, 0xDEADBEEFu);
    fix_sum(x, s.size + 12);
    BN_CHECK_EQ_I64(bn_save_read(x, s.size + 12, UINT64_C(0xC0FFEE), &g_t, wt, NULL), BN_SAVE_OK);
    BN_CHECK_EQ_U64(bn_sim_hash(&g_t), bn_sim_hash(&g_a));

    /* подменённый хэш состояния: загружено, но не сошлось */
    memcpy(x, s.data, s.size);
    x[24] ^= 1;
    fix_sum(x, s.size);
    BN_CHECK_EQ_I64(bn_save_read(x, s.size, 0, &g_t, wt, NULL), BN_SAVE_ERR_STATE);
    printf("rejects: %d cases refused without touching the game; unknown part skipped; wrong state hash detected\n", rejects);
    for (int c = BN_SAVE_ERR_STATE; c <= BN_SAVE_OK; ++c) BN_CHECK(bn_save_error(c)[0] != 0);
    free(x);
    bn_wbuf_free(&s);
    bn_world_destroy(wa);
    bn_world_destroy(wt);
}

int main(void)
{
    bn_world *slice = bn_world_create(), *zoo = bn_world_create(), *portals = bn_world_create();
    BN_CHECK(slice && zoo && portals);
    if (!slice || !zoo || !portals) BN_TEST_MAIN_END();
    BN_CHECK(bn_testmap_build(slice, BN_TESTMAP_SLICE, 0) == 0);
    BN_CHECK(bn_testmap_build(zoo, BN_TESTMAP_ZOO, 0) == 0);
    BN_CHECK(bn_testmap_build(portals, BN_TESTMAP_PORTALS, 0) == 0);

    /* «срез»: бот-проходчик до выхода */
    bn_demo d;
    bn_demo_init(&d, 5, 1, 0);
    bn_walk_result res;
    bn_walkthrough_run(&g_a, slice, 5, 60u * 60u * 6u, &d, NULL, &res);
    BN_CHECK(res.level_done);
    check_demo("slice", slice, &d, 1);
    bn_demo_free(&d);

    /* «зоопарк»: 2 игрока-бота, эффекты идут сами */
    bn_demo_init(&d, 9, 2, 0);
    bn_replay_record_bots(&g_a, zoo, 9, 2, 60u * 60u, &d, NULL, NULL, NULL);
    check_demo("zoo", zoo, &d, 0);
    bn_demo_free(&d);

    /* порталы: экскурсия бота */
    int32_t n = 0;
    const bn_walk_step *route = bn_walk_route_portals(&n);
    bn_demo_init(&d, 3, 1, 0);
    bn_walkthrough_route(&g_a, portals, route, n, 3, 60u * 60u * 4u, &d, NULL, &res, NULL, NULL);
    BN_CHECK(res.route_done);
    check_demo("portals", portals, &d, 0);
    bn_demo_free(&d);

    test_rejects(slice);

    printf("saves: %u written, %u loaded, %u ticks compared after loads, largest %zu bytes; fold FNV=0x%016llx\n",
           g_saves, g_loads, g_ticks_checked, g_max_size, (unsigned long long)g_fold);
    BN_CHECK_EQ_U64(g_fold, BN_SAVE_FNV);
    bn_world_destroy(slice);
    bn_world_destroy(zoo);
    bn_world_destroy(portals);
    BN_TEST_MAIN_END();
}
