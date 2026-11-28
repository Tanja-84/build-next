/* test_fixed.c — границы мира, округление, переполнения (ADR-0002). */
#include "bn_test.h"
#include "core/bn_fixed.h"

static void test_mulscale(void)
{
    BN_CHECK_EQ_I64(bn_mulscale(3 << 16, 5 << 16, 16), 15 << 16);
    BN_CHECK_EQ_I64(bn_mulscale(-131072, 3 << 16, 16), -393216);
    /* округление к −∞, как shrd в Build */
    BN_CHECK_EQ_I64(bn_mulscale(-1, 1, 1), -1);
    BN_CHECK_EQ_I64(bn_mulscale(1, 1, 1), 0);
    /* произведение не помещается в int32, но результат помещается */
    BN_CHECK_EQ_I64(bn_mulscale(BN_WORLD_EXTENT, BN_WORLD_EXTENT, 16), 262144);
    BN_CHECK_EQ_I64(bn_mulscale(-BN_WORLD_EXTENT * 16, BN_WORLD_EXTENT * 16, 24), -262144);
}

static void test_dmulscale(void)
{
    /* векторное произведение точек на краю мира */
    BN_CHECK_EQ_I64(bn_dmulscale(131072, 131072, -131072, 131072, 10), 0);
    BN_CHECK_EQ_I64(bn_dmulscale(131072, 131072, 131072, 131072, 18), 131072);
    BN_CHECK_EQ_I64(bn_dmulscale(-131072, 131072, -131072, 131072, 18), -131072);
}

static void test_divscale(void)
{
    BN_CHECK_EQ_I64(bn_divscale(1, 2, 16), 32768);
    BN_CHECK_EQ_I64(bn_divscale(-5, 2, 16), -163840);
    BN_CHECK_EQ_I64(bn_divscale(-1, 3, 0), 0);          /* к нулю, как idiv */
    BN_CHECK_EQ_I64(bn_divscale(131072, 3, 8), 11184810);
    BN_CHECK_EQ_I64(bn_scale(131072, 131072, 4096), 4194304);
    BN_CHECK_EQ_I64(bn_scale(-7, 3, 2), -10);
}

static void test_isqrt(void)
{
    BN_CHECK_EQ_I64(bn_isqrt64(0), 0);
    BN_CHECK_EQ_I64(bn_isqrt64(1), 1);
    BN_CHECK_EQ_I64(bn_isqrt64(15), 3);
    BN_CHECK_EQ_I64(bn_isqrt64(16), 4);
    BN_CHECK_EQ_I64(bn_isqrt64(UINT64_C(0xFFFFFFFFFFFFFFFF)), 4294967295u);
    /* диагональ мира: сумма квадратов ≈ 1.37e11, в int32 не влезает */
    BN_CHECK_EQ_I64(bn_length2d(262144, 262144), 370727);
    BN_CHECK_EQ_I64(bn_length2d(-3, 4), 5);
    for (uint64_t v = 0; v < 100000; v += 7) {
        uint64_t r = bn_isqrt64(v);
        BN_CHECK(r * r <= v && (r + 1) * (r + 1) > v);
    }
}

static void test_clamp(void)
{
    BN_CHECK_EQ_I64(bn_clamp32(-5, 0, 31), 0);
    BN_CHECK_EQ_I64(bn_clamp32(40, 0, 31), 31);
    BN_CHECK_EQ_I64(bn_clamp32(7, 0, 31), 7);
    BN_CHECK_EQ_I64(bn_abs32(-131072), 131072);
}

int main(void)
{
    BN_RUN(test_mulscale);
    BN_RUN(test_dmulscale);
    BN_RUN(test_divscale);
    BN_RUN(test_isqrt);
    BN_RUN(test_clamp);
    BN_TEST_MAIN_END();
}
