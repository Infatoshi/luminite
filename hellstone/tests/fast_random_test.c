#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/fast_random.h"
#include "terraria/rng_stream.h"
#include "terraria/unified_random.h"

static int g_fails;

static void failf(const char *msg)
{
    fprintf(stderr, "FAIL %s\n", msg);
    g_fails++;
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=0x%llx want=0x%llx\n", name,
                (unsigned long long)got, (unsigned long long)want);
        g_fails++;
    }
}

static uint32_t f32_bits(float x)
{
    uint32_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static uint64_t f64_bits(double x)
{
    uint64_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static void check_f32_bits(float got, uint32_t want, const char *name)
{
    uint32_t bits;

    bits = f32_bits(got);
    if (bits != want) {
        fprintf(stderr, "FAIL %s got=0x%08x want=0x%08x\n", name, bits, want);
        g_fails++;
    }
}

static void check_f64_bits(double got, uint64_t want, const char *name)
{
    uint64_t bits;

    bits = f64_bits(got);
    if (bits != want) {
        fprintf(stderr, "FAIL %s got=0x%llx want=0x%llx\n", name,
                (unsigned long long)bits, (unsigned long long)want);
        g_fails++;
    }
}

static tr_fast_random_t worldfile_12345_57005(void)
{
    tr_fast_random_t rng;

    tr_fast_random_init_i32(&rng, 12345);
    return tr_fast_random_with_modifier_u64(&rng, UINT64_C(57005));
}

static void test_signed_init(void)
{
    tr_fast_random_t rng;

    tr_fast_random_init_i32(&rng, 12345);
    check_u64(rng.seed, UINT64_C(0x3039), "init_i32 12345");

    tr_fast_random_init_i32(&rng, 0);
    check_u64(rng.seed, UINT64_C(0), "init_i32 0");

    tr_fast_random_init_i32(&rng, 1);
    check_u64(rng.seed, UINT64_C(1), "init_i32 1");

    tr_fast_random_init_i32(&rng, -1);
    check_u64(rng.seed, UINT64_C(0xffffffffffffffff), "init_i32 -1 sign extend");

    tr_fast_random_init_i32(&rng, (-2147483647 - 1));
    check_u64(rng.seed, UINT64_C(0xffffffff80000000), "init_i32 INT32_MIN");

    tr_fast_random_init_i32(&rng, 2147483647);
    check_u64(rng.seed, UINT64_C(0x7fffffff), "init_i32 INT32_MAX");

    tr_fast_random_init_i32(&rng, -12345);
    check_u64(rng.seed, UINT64_C(0xffffffffffffcfc7), "init_i32 -12345");

    tr_fast_random_init_i32(&rng, 57005);
    check_u64(rng.seed, UINT64_C(0xdead), "init_i32 57005");

    tr_fast_random_init_u64(&rng, UINT64_C(0xffffffffffff));
    check_u64(rng.seed, UINT64_C(0xffffffffffff), "init_u64 48-bit ones");
}

static void test_worldfile_modifier(void)
{
    tr_fast_random_t parent;
    tr_fast_random_t derived;
    tr_fast_random_t again;
    static const int32_t k_next3[32] = {
        0, 1, 1, 2, 0, 1, 1, 0, 0, 1, 2, 0, 0, 1, 0, 0,
        1, 2, 1, 2, 0, 1, 2, 2, 1, 1, 1, 2, 2, 1, 2, 0
    };
    int i;

    tr_fast_random_init_i32(&parent, 12345);
    derived = tr_fast_random_with_modifier_u64(&parent, UINT64_C(57005));
    check_u64(parent.seed, UINT64_C(0x3039), "WithModifier parent unchanged");
    check_u64(derived.seed, UINT64_C(0x1b4915ea0d8d),
              "12345 WithModifier(57005) seed");

    again = worldfile_12345_57005();
    check_u64(again.seed, derived.seed, "init_i32 then modifier 57005");

    for (i = 0; i < 32; i++)
        check_i32(tr_fast_random_next(&again, 3), k_next3[i], "worldfile Next(3)");
    check_u64(again.seed, UINT64_C(0xb9446db9f72d), "after 32 Next(3)");
}

static void test_next_bits_and_next_seed(void)
{
    static const int32_t k_bits24[8] = {
        11998304, 8782318, 12646821, 10955426, 16395855, 3790233, 14897587,
        3123454
    };
    static const int32_t k_bits31[8] = {
        1535783016, 1124136778, 1618793173, 1402294601, 2098669536, 485149837,
        1906891255, 399802185
    };
    static const int32_t k_bits32[8] = {
        -1223401264, -2046693740, -1057380949, -1490378093, -97628224, 970299675,
        -481184786, 799604370
    };
    static const uint64_t k_nextseed[8] = {
        UINT64_C(0xb71460d07314), UINT64_C(0x8601ee94f78f),
        UINT64_C(0xc0f9a5abe1ee), UINT64_C(0xa72aa2930661),
        UINT64_C(0xfa2e4fc0dd58), UINT64_C(0x39d5991b4e83),
        UINT64_C(0xe351b3ee1fd2), UINT64_C(0x2fa8fe923875)
    };
    tr_fast_random_t rng;
    int i;

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_bits(&rng, 24), k_bits24[i], "NextBits(24)");
    check_u64(rng.seed, UINT64_C(0x2fa8fe923875), "after 8 NextBits(24)");

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_bits(&rng, 31), k_bits31[i], "NextBits(31)");

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_bits(&rng, 32), k_bits32[i], "NextBits(32)");

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++) {
        tr_fast_random_next_seed(&rng);
        check_u64(rng.seed, k_nextseed[i], "NextSeed()");
    }
}

static void test_power_of_two_next(void)
{
    tr_fast_random_t rng;
    tr_fast_random_t pow2;
    int i;
    static const int32_t k_next8[8] = { 5, 4, 6, 5, 7, 1, 7, 1 };
    static const int32_t k_next16[8] = { 11, 8, 12, 10, 15, 3, 14, 2 };
    static const int32_t k_next1[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    static const int32_t k_min[4] = {
        -1181007872, -2105936406, -1411836455, -2128083426
    };

    rng = worldfile_12345_57005();
    pow2 = rng;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 1), k_next1[i], "Next(1) pow2");

    rng = pow2;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 8), k_next8[i], "Next(8) pow2");

    rng = pow2;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 16), k_next16[i], "Next(16) pow2");

    rng = pow2;
    check_i32(tr_fast_random_next(&rng, 0), 0, "Next(0) pow2 path");
    check_u64(rng.seed, UINT64_C(0xb71460d07314), "Next(0) consumed NextBits");

    tr_fast_random_init_i32(&rng, (-2147483647 - 1));
    for (i = 0; i < 4; i++)
        check_i32(tr_fast_random_next(&rng, (-2147483647 - 1)), k_min[i],
                  "Next(INT32_MIN) pow2");
    check_u64(rng.seed, UINT64_C(0xfdaff3c4cd04), "after Next(INT32_MIN)");
}

static void test_rejection_and_non_pow2(void)
{
    tr_fast_random_t rng;
    tr_fast_random_t start;
    int i;
    static const int32_t k_next3[8] = { 0, 1, 1, 2, 0, 1, 1, 0 };
    static const int32_t k_next5[8] = { 1, 3, 3, 1, 1, 2, 0, 0 };
    static const int32_t k_next7[8] = { 5, 2, 4, 1, 5, 4, 3, 6 };
    static const int32_t k_next10[8] = { 6, 8, 3, 1, 6, 7, 5, 5 };
    static const int32_t k_int32max[8] = {
        1535783016, 1124136778, 1618793173, 1402294601, 2098669536, 485149837,
        1906891255, 399802185
    };
    static const int32_t k_neg3[8] = { 0, 0, 0, 0, 1, 1, 2, 1 };
    uint64_t before;
    int32_t first;
    int32_t second;

    rng = worldfile_12345_57005();
    start = rng;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 3), k_next3[i], "Next(3)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 5), k_next5[i], "Next(5)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 7), k_next7[i], "Next(7)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 10), k_next10[i], "Next(10)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, 2147483647), k_int32max[i],
                  "Next(INT32_MAX) no reject in first 8");
    check_u64(rng.seed, UINT64_C(0x2fa8fe923875), "Next(INT32_MAX) 8 draws");

    /* NextSeed(s) lands in [0xFFFFFFFE0000, 0xFFFFFFFFFFFF]: NextBits(31)
     * returns INT32_MAX, num-num2+(max-1) wraps negative, reject. */
    tr_fast_random_init_u64(&rng, UINT64_C(0xa9c5e77c2aa9));
    before = rng.seed;
    check_i32(tr_fast_random_next(&rng, 2147483647), 554899859,
              "Next(INT32_MAX) rejection result");
    check_u64(rng.seed, UINT64_C(0x42263326000b),
              "Next(INT32_MAX) rejection consumed two NextBits");

    tr_fast_random_init_u64(&rng, before);
    first = tr_fast_random_next_bits(&rng, 31);
    second = tr_fast_random_next_bits(&rng, 31);
    check_i32(first, 2147483647, "reject first NextBits(31) is INT32_MAX");
    check_i32(second, 554899859, "reject second NextBits(31)");

    tr_fast_random_init_i32(&rng, 12345);
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&rng, -3), k_neg3[i], "Next(-3)");
    check_u64(rng.seed, UINT64_C(0x37bcc1d184a1), "after Next(-3)");
}

static void test_next_range(void)
{
    tr_fast_random_t rng;
    tr_fast_random_t start;
    int i;
    static const int32_t k_m10_11[8] = { 2, 6, -6, -2, 2, -6, 0, -4 };
    static const int32_t k_m50_50[8] = { -34, 28, 23, -49, -14, -13, 5, 35 };
    static const int32_t k_pm100k[8] = {
        83016, 36778, 93173, -5399, -30464, 49837, -8745, -97815
    };

    rng = worldfile_12345_57005();
    start = rng;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_range(&rng, -10, 11), k_m10_11[i],
                  "Next(-10,11)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_range(&rng, -50, 50), k_m50_50[i],
                  "Next(-50,50)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_range(&rng, -100000, 100000), k_pm100k[i],
                  "Next(-100000,100000)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_range(&rng, 5, 5), 5, "Next(5,5) uses Next(0)");

    rng = start;
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next_range(&rng, 7, 8), 7, "Next(7,8)");

    rng = start;
    for (i = 0; i < 4; i++)
        check_i32(tr_fast_random_next_range(&rng, (-2147483647 - 1), 2147483647),
                  (-2147483647 - 1), "Next(INT32_MIN,INT32_MAX) wrap span -1");
    check_u64(rng.seed, UINT64_C(0xa72aa2930661),
              "wrap span consumed 4 NextBits");
}

static void test_float_and_double_narrowing(void)
{
    static const uint32_t k_float[8] = {
        0x3f371460u, 0x3f0601eeu, 0x3f40f9a5u, 0x3f272aa2u,
        0x3f7a2e4fu, 0x3e675664u, 0x3f6351b3u, 0x3e3ea3f8u
    };
    static const uint64_t k_double[8] = {
        UINT64_C(0xbfe23ae7c0000000), UINT64_C(0xbfee7f8460000000),
        UINT64_C(0xbfdf832d20000000), UINT64_C(0xbfe6355760000000),
        UINT64_C(0xbfa746c100000000), UINT64_C(0x3fdceacc80000000),
        UINT64_C(0xbfccae4c20000000), UINT64_C(0x3fd7d47f40000000)
    };
    tr_fast_random_t rng;
    tr_fast_random_t bits_rng;
    tr_fast_random_t dbl_rng;
    int i;
    int32_t nb;
    float narrow;
    double wide;
    double got;

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++)
        check_f32_bits(tr_fast_random_next_float(&rng), k_float[i], "NextFloat");
    check_u64(rng.seed, UINT64_C(0x2fa8fe923875), "after 8 NextFloat");

    rng = worldfile_12345_57005();
    for (i = 0; i < 8; i++)
        check_f64_bits(tr_fast_random_next_double(&rng), k_double[i],
                       "NextDouble float-narrowed");
    check_u64(rng.seed, UINT64_C(0x2fa8fe923875), "after 8 NextDouble");

    bits_rng = worldfile_12345_57005();
    dbl_rng = bits_rng;
    nb = tr_fast_random_next_bits(&bits_rng, 32);
    got = tr_fast_random_next_double(&dbl_rng);
    check_i32(nb, -1223401264, "first NextBits(32) for narrowing");
    narrow = (float)nb * 4.656613E-10f;
    wide = (double)nb * (double)4.656613E-10f;
    check_f64_bits(got, f64_bits((double)narrow), "NextDouble is float multiply");
    check_f64_bits(got, UINT64_C(0xbfe23ae7c0000000), "NextDouble first bits");
    if (f64_bits(wide) == f64_bits(got))
        failf("NextDouble wide double path must differ from float narrowing");
    check_u64(f64_bits(wide), UINT64_C(0xbfe23ae7cc000000),
              "wide double contrast");

    rng = worldfile_12345_57005();
    check_i32(tr_fast_random_next(&rng, 3), 0, "mixed Next(3)");
    check_f32_bits(tr_fast_random_next_float(&rng), 0x3f0601eeu, "mixed NextFloat");
    check_f64_bits(tr_fast_random_next_double(&rng), UINT64_C(0xbfdf832d20000000),
                   "mixed NextDouble");
    check_i32(tr_fast_random_next_range(&rng, -10, 11), -2, "mixed Next(-10,11)");
    check_u64(rng.seed, UINT64_C(0xa72aa2930661), "mixed four-call seed");
}

static void test_with_modifier_xy(void)
{
    tr_fast_random_t parent;
    tr_fast_random_t child;
    tr_fast_random_t unused;
    static const uint64_t k_parent = UINT64_C(0x1b4915ea0d8d);

    parent = worldfile_12345_57005();

    child = tr_fast_random_with_modifier_xy(&parent, 0, 0);
    check_u64(parent.seed, k_parent, "xy(0,0) parent");
    check_u64(child.seed, UINT64_C(0xfef1cc6d045d), "xy(0,0) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0xbfd0a42c00000000),
                   "xy(0,0) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 1, "xy(0,0) Next(3)");
    check_u64(child.seed, UINT64_C(0xcdfcb5f052df), "xy(0,0) after");
    check_u64(parent.seed, k_parent, "xy(0,0) parent after child draws");

    child = tr_fast_random_with_modifier_xy(&parent, 1, 1);
    check_u64(child.seed, UINT64_C(0xfc7f664786f0), "xy(1,1) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0xbfc438ab00000000),
                   "xy(1,1) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 2, "xy(1,1) Next(3)");

    child = tr_fast_random_with_modifier_xy(&parent, -1, -1);
    check_u64(child.seed, UINT64_C(0xff7c7599ac3b), "xy(-1,-1) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0xbfe70b3b20000000),
                   "xy(-1,-1) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 2, "xy(-1,-1) Next(3)");

    child = tr_fast_random_with_modifier_xy(&parent, 10, 20);
    check_u64(child.seed, UINT64_C(0x18229c02a6be), "xy(10,20) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0xbfe0162d80000000),
                   "xy(10,20) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 1, "xy(10,20) Next(3)");

    child = tr_fast_random_with_modifier_xy(&parent, (-2147483647 - 1), 2147483647);
    check_u64(child.seed, UINT64_C(0xc03b4a8a85ae), "xy(INT32_MIN,INT32_MAX) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0xbfeb70aba0000000),
                   "xy(INT32_MIN,INT32_MAX) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 1, "xy(INT32_MIN,INT32_MAX) Next(3)");

    child = tr_fast_random_with_modifier_xy(&parent, -100, 50);
    check_u64(child.seed, UINT64_C(0x365fdcb22b55), "xy(-100,50) seed");
    check_f64_bits(tr_fast_random_next_double(&child), UINT64_C(0x3fc595b320000000),
                   "xy(-100,50) NextDouble");
    check_i32(tr_fast_random_next(&child, 3), 1, "xy(-100,50) Next(3)");
    check_u64(child.seed, UINT64_C(0x971912d2fe97), "xy(-100,50) after");
    check_u64(parent.seed, k_parent, "xy parent still unmodified");

    unused = tr_fast_random_with_modifier_u64(&parent, UINT64_C(1));
    if (unused.seed == parent.seed)
        failf("WithModifier(1) must change seed");
}

static void test_signed_seed_modifier(void)
{
    tr_fast_random_t rng;
    tr_fast_random_t derived;
    static const int32_t k_next3[8] = { 0, 2, 2, 1, 1, 2, 1, 0 };
    int i;

    tr_fast_random_init_i32(&rng, -1);
    derived = tr_fast_random_with_modifier_u64(&rng, UINT64_C(57005));
    check_u64(rng.seed, UINT64_C(0xffffffffffffffff), "-1 parent");
    check_u64(derived.seed, UINT64_C(0xffffe4b6ea15c24b), "-1 WithModifier(57005)");
    for (i = 0; i < 8; i++)
        check_i32(tr_fast_random_next(&derived, 3), k_next3[i], "-1 Next(3)");
    check_u64(derived.seed, UINT64_C(0xd89b9eec86f3), "-1 after Next(3)");
}

static int next3_same(tr_fast_random_t *a, tr_fast_random_t *b, int n)
{
    int i;
    int same;

    same = 1;
    for (i = 0; i < n; i++) {
        if (tr_fast_random_next(a, 3) != tr_fast_random_next(b, 3))
            same = 0;
    }
    return same;
}

static void test_mutation_contrasts(void)
{
    tr_fast_random_t a;
    tr_fast_random_t b;
    int32_t bare[8];
    int i;

    a = worldfile_12345_57005();
    tr_fast_random_init_i32(&b, 12345);
    for (i = 0; i < 8; i++)
        bare[i] = tr_fast_random_next(&b, 3);
    check_i32(tr_fast_random_next(&a, 3), 0, "mod 57005 Next(3)[0]");
    check_i32(bare[0], 0, "bare 12345 Next(3)[0]");
    check_i32(bare[4], 1, "bare 12345 Next(3)[4]");
    if (bare[1] == 1 && bare[2] == 1 && bare[3] == 2)
        failf("bare 12345 Next(3) matched 57005 tail");

    a = worldfile_12345_57005();
    tr_fast_random_init_i32(&b, 12346);
    b = tr_fast_random_with_modifier_u64(&b, UINT64_C(57005));
    check_i32(tr_fast_random_next(&b, 3), 2, "seed 12346+57005 Next(3)[0]");
    if (next3_same(&a, &b, 7))
        failf("worldfile seed 12346 must not match 12345");

    a = worldfile_12345_57005();
    tr_fast_random_init_i32(&b, 12345);
    b = tr_fast_random_with_modifier_u64(&b, UINT64_C(57006));
    check_i32(tr_fast_random_next(&b, 3), 1, "modifier 57006 Next(3)[0]");
    if (next3_same(&a, &b, 7))
        failf("modifier 57006 must not match 57005");
}

static void test_independent_of_unified(void)
{
    tr_rng_stream_t gen;
    tr_rng_stream_t main_stream;
    tr_unified_random_t gen_saved;
    tr_unified_random_t main_saved;
    tr_fast_random_t fr;
    tr_rng_call_t gen_calls[8];
    tr_rng_call_t main_calls[8];
    uint64_t gen_digest;
    uint64_t main_digest;
    uint64_t gen_calls_n;
    uint64_t main_calls_n;
    uint64_t gen_draws;
    uint64_t main_draws;
    int i;

    tr_rng_stream_init(&gen, TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&main_stream, TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&gen, 12345);
    tr_rng_stream_seed(&main_stream, 12345);
    if (tr_rng_stream_set_verify(&gen, gen_calls, 8) != 0)
        failf("gen verify");
    if (tr_rng_stream_set_verify(&main_stream, main_calls, 8) != 0)
        failf("main verify");

    gen_saved = gen.u;
    main_saved = main_stream.u;
    gen_digest = gen.digest;
    main_digest = main_stream.digest;
    gen_calls_n = gen.call_count;
    main_calls_n = main_stream.call_count;
    gen_draws = gen.draw_count;
    main_draws = main_stream.draw_count;

    fr = worldfile_12345_57005();
    for (i = 0; i < 256; i++) {
        (void)tr_fast_random_next(&fr, 3);
        (void)tr_fast_random_next_float(&fr);
        (void)tr_fast_random_next_double(&fr);
        (void)tr_fast_random_next_range(&fr, -10, 11);
        fr = tr_fast_random_with_modifier_xy(&fr, i, i + 1);
    }

    check_u64(gen.call_count, gen_calls_n, "gen call_count unchanged");
    check_u64(main_stream.call_count, main_calls_n, "main call_count unchanged");
    check_u64(gen.draw_count, gen_draws, "gen draw_count unchanged");
    check_u64(main_stream.draw_count, main_draws, "main draw_count unchanged");
    check_u64(gen.digest, gen_digest, "gen digest unchanged");
    check_u64(main_stream.digest, main_digest, "main digest unchanged");
    if (memcmp(&gen.u, &gen_saved, sizeof(gen_saved)) != 0)
        failf("gen UnifiedRandom state mutated by FastRandom");
    if (memcmp(&main_stream.u, &main_saved, sizeof(main_saved)) != 0)
        failf("main UnifiedRandom state mutated by FastRandom");
    if (gen.overflow || main_stream.overflow)
        failf("sidecar overflow from FastRandom");
}

static void test_stack_only(void)
{
    tr_fast_random_t rng;
    int i;
    int32_t acc;

    rng = worldfile_12345_57005();
    acc = 0;
    for (i = 0; i < 4096; i++) {
        acc ^= tr_fast_random_next(&rng, 3);
        acc ^= tr_fast_random_next_range(&rng, -10, 11);
        (void)tr_fast_random_next_float(&rng);
        (void)tr_fast_random_next_double(&rng);
        rng = tr_fast_random_with_modifier_xy(&rng, i, 57005);
    }
    if (acc == 0)
        failf("stack-only stream collapsed to zero xor");
}

int main(void)
{
    test_signed_init();
    test_worldfile_modifier();
    test_next_bits_and_next_seed();
    test_power_of_two_next();
    test_rejection_and_non_pow2();
    test_next_range();
    test_float_and_double_narrowing();
    test_with_modifier_xy();
    test_signed_seed_modifier();
    test_mutation_contrasts();
    test_independent_of_unified();
    test_stack_only();
    if (g_fails != 0) {
        fprintf(stderr, "%d failed checks\n", g_fails);
        return 1;
    }
    printf("PASS fast_random\n");
    return 0;
}
