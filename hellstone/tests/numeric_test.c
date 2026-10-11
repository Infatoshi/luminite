#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "terraria/numeric.h"

static int g_fails;

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static float f32_bits(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

static double f64_bits(uint64_t bits)
{
    double d;
    memcpy(&d, &bits, sizeof(d));
    return d;
}

static void test_zeros(void)
{
    check_i32(tr_f32_to_i32(0.0f), 0, "f32 +0");
    check_i32(tr_f32_to_i32(-0.0f), 0, "f32 -0");
    check_i32(tr_f32_to_i32(copysignf(0.0f, -1.0f)), 0, "f32 copysign -0");
    check_i32(tr_f64_to_i32(0.0), 0, "f64 +0");
    check_i32(tr_f64_to_i32(-0.0), 0, "f64 -0");
    check_i32(tr_f64_to_i32(copysign(0.0, -1.0)), 0, "f64 copysign -0");
}

static void test_fractions_and_truncation(void)
{
    check_i32(tr_f32_to_i32(0.1f), 0, "f32 0.1");
    check_i32(tr_f32_to_i32(0.9f), 0, "f32 0.9");
    check_i32(tr_f32_to_i32(1.1f), 1, "f32 1.1");
    check_i32(tr_f32_to_i32(1.5f), 1, "f32 1.5 not banker");
    check_i32(tr_f32_to_i32(1.9f), 1, "f32 1.9");
    check_i32(tr_f32_to_i32(-0.1f), 0, "f32 -0.1");
    check_i32(tr_f32_to_i32(-0.9f), 0, "f32 -0.9");
    check_i32(tr_f32_to_i32(-1.1f), -1, "f32 -1.1");
    check_i32(tr_f32_to_i32(-1.5f), -1, "f32 -1.5 not banker");
    check_i32(tr_f32_to_i32(-1.9f), -1, "f32 -1.9");
    check_i32(tr_f32_to_i32(2.0f), 2, "f32 2");
    check_i32(tr_f32_to_i32(-2.0f), -2, "f32 -2");

    check_i32(tr_f64_to_i32(0.1), 0, "f64 0.1");
    check_i32(tr_f64_to_i32(0.9), 0, "f64 0.9");
    check_i32(tr_f64_to_i32(1.1), 1, "f64 1.1");
    check_i32(tr_f64_to_i32(1.5), 1, "f64 1.5 not banker");
    check_i32(tr_f64_to_i32(1.9), 1, "f64 1.9");
    check_i32(tr_f64_to_i32(-0.1), 0, "f64 -0.1");
    check_i32(tr_f64_to_i32(-0.9), 0, "f64 -0.9");
    check_i32(tr_f64_to_i32(-1.1), -1, "f64 -1.1");
    check_i32(tr_f64_to_i32(-1.5), -1, "f64 -1.5 not banker");
    check_i32(tr_f64_to_i32(-1.9), -1, "f64 -1.9");
    check_i32(tr_f64_to_i32(2.0), 2, "f64 2");
    check_i32(tr_f64_to_i32(-2.0), -2, "f64 -2");
}

static void test_int32_bounds(void)
{
    check_i32(tr_f64_to_i32(2147483647.0), INT32_MAX, "f64 INT32_MAX");
    check_i32(tr_f64_to_i32(2147483647.9), INT32_MAX, "f64 INT32_MAX.9");
    check_i32(tr_f64_to_i32(2147483648.0), INT32_MIN, "f64 2^31 invalid");
    check_i32(tr_f64_to_i32(-2147483648.0), INT32_MIN, "f64 -2^31 valid");
    check_i32(tr_f64_to_i32(-2147483647.0), -2147483647, "f64 INT32_MIN+1");
    check_i32(tr_f64_to_i32(-2147483649.0), INT32_MIN, "f64 -2^31-1 invalid");

    check_i32(tr_f32_to_i32(2147483648.0f), INT32_MIN, "f32 2^31 invalid");
    check_i32(tr_f32_to_i32(-2147483648.0f), INT32_MIN, "f32 -2^31 valid");
    check_i32(tr_f32_to_i32(2147483520.0f), 2147483520, "f32 last in-range positive");
    check_i32(tr_f32_to_i32(-2147483520.0f), -2147483520, "f32 last in-range toward zero");
}

static void test_nextafter_bounds(void)
{
    double hi = 2147483648.0;
    double lo = -2147483648.0;
    check_i32(tr_f64_to_i32(nextafter(hi, 0.0)), INT32_MAX, "f64 nextafter 2^31 toward 0");
    check_i32(tr_f64_to_i32(nextafter(hi, INFINITY)), INT32_MIN, "f64 nextafter 2^31 toward +inf");
    check_i32(tr_f64_to_i32(nextafter(lo, 0.0)), -2147483647, "f64 nextafter -2^31 toward 0");
    check_i32(tr_f64_to_i32(nextafter(lo, -INFINITY)), INT32_MIN, "f64 nextafter -2^31 toward -inf");

    float fhi = 2147483648.0f;
    float flo = -2147483648.0f;
    check_i32(tr_f32_to_i32(nextafterf(fhi, 0.0f)), 2147483520, "f32 nextafter 2^31 toward 0");
    check_i32(tr_f32_to_i32(nextafterf(fhi, INFINITY)), INT32_MIN, "f32 nextafter 2^31 toward +inf");
    check_i32(tr_f32_to_i32(nextafterf(flo, 0.0f)), -2147483520, "f32 nextafter -2^31 toward 0");
    check_i32(tr_f32_to_i32(nextafterf(flo, -INFINITY)), INT32_MIN, "f32 nextafter -2^31 toward -inf");
}

static void test_nan_payloads(void)
{
    check_i32(tr_f64_to_i32(f64_bits(0x7ff8000000000000ULL)), INT32_MIN, "f64 qNaN");
    check_i32(tr_f64_to_i32(f64_bits(0xfff8000000000000ULL)), INT32_MIN, "f64 -qNaN");
    check_i32(tr_f64_to_i32(f64_bits(0x7ff8000000000001ULL)), INT32_MIN, "f64 qNaN payload 1");
    check_i32(tr_f64_to_i32(f64_bits(0x7fffffffffffffffULL)), INT32_MIN, "f64 qNaN all mantissa");
    check_i32(tr_f64_to_i32(f64_bits(0x7ff0000000000001ULL)), INT32_MIN, "f64 sNaN payload 1");
    check_i32(tr_f64_to_i32(f64_bits(0xfff0000000000001ULL)), INT32_MIN, "f64 -sNaN payload 1");
    check_i32(tr_f64_to_i32(NAN), INT32_MIN, "f64 NAN");
    check_i32(tr_f64_to_i32(-NAN), INT32_MIN, "f64 -NAN");

    check_i32(tr_f32_to_i32(f32_bits(0x7fc00000u)), INT32_MIN, "f32 qNaN");
    check_i32(tr_f32_to_i32(f32_bits(0xffc00000u)), INT32_MIN, "f32 -qNaN");
    check_i32(tr_f32_to_i32(f32_bits(0x7fc00001u)), INT32_MIN, "f32 qNaN payload 1");
    check_i32(tr_f32_to_i32(f32_bits(0x7fffffffu)), INT32_MIN, "f32 qNaN all mantissa");
    check_i32(tr_f32_to_i32(f32_bits(0x7f800001u)), INT32_MIN, "f32 sNaN payload 1");
    check_i32(tr_f32_to_i32(f32_bits(0xff800001u)), INT32_MIN, "f32 -sNaN payload 1");
    check_i32(tr_f32_to_i32(NAN), INT32_MIN, "f32 NAN");
    check_i32(tr_f32_to_i32(-NAN), INT32_MIN, "f32 -NAN");
}

static void test_infinities_and_max(void)
{
    check_i32(tr_f64_to_i32(INFINITY), INT32_MIN, "f64 +inf");
    check_i32(tr_f64_to_i32(-INFINITY), INT32_MIN, "f64 -inf");
    check_i32(tr_f64_to_i32(DBL_MAX), INT32_MIN, "f64 DBL_MAX");
    check_i32(tr_f64_to_i32(-DBL_MAX), INT32_MIN, "f64 -DBL_MAX");
    check_i32(tr_f32_to_i32(INFINITY), INT32_MIN, "f32 +inf");
    check_i32(tr_f32_to_i32(-INFINITY), INT32_MIN, "f32 -inf");
    check_i32(tr_f32_to_i32(FLT_MAX), INT32_MIN, "f32 FLT_MAX");
    check_i32(tr_f32_to_i32(-FLT_MAX), INT32_MIN, "f32 -FLT_MAX");
}

static void test_terrain_formulas(void)
{
    int32_t width = 4200;
    check_i32(tr_f64_to_i32((double)width * 0.5 - (double)width * 0.25), 1050, "terrain treeX small lo");
    check_i32(tr_f64_to_i32((double)width * 0.5 + (double)width * 0.25), 3150, "terrain treeX small hi");
    check_i32(tr_f64_to_i32((double)width * 0.334 - (double)width * 0.2), 562, "terrain treeX 0.334 lo");
    check_i32(tr_f64_to_i32((double)width * 0.334 + (double)width * 0.2), 2242, "terrain treeX 0.334 hi");
    check_i32(tr_f64_to_i32((double)width * 0.667 - (double)width * 0.2), 1961, "terrain treeX 0.667 lo");
    check_i32(tr_f64_to_i32((double)width * 0.667 + (double)width * 0.2), 3641, "terrain treeX 0.667 hi");
    check_i32(tr_f64_to_i32((double)width * 0.2), 840, "terrain dungeon 0.2");
    check_i32(tr_f64_to_i32((double)width * 0.8), 3360, "terrain dungeon 0.8");
    check_i32(tr_f64_to_i32((double)width * 0.85), 3570, "terrain jungle pct");
    check_i32(tr_f64_to_i32((double)17 * 0.2), 3, "terrain plateau feature_time");
    check_i32(tr_f64_to_i32(312.7 + 25.0), 337, "terrain worldSurface");
    check_i32(tr_f64_to_i32((500.4 - 337.0) / 6.0), 27, "terrain rock quantize");
    check_i32(tr_f64_to_i32(337.0 + 162.0), 499, "terrain rockLayer");
    check_i32(tr_f64_to_i32(400.0 + (double)1200) / 2, 800, "terrain water_line sum then /2");
    check_i32(tr_f64_to_i32(((double)6400 / 4200.0) * (double)2), 3, "terrain scaled width 6400*2");

    width = 6400;
    check_i32(tr_f64_to_i32((double)width * 0.334 - (double)width * 0.2), 857, "terrain treeX med 0.334 lo");
    check_i32(tr_f64_to_i32((double)30 * ((double)6400 / 4200.0)), 45, "terrain snow scale");

    width = 8400;
    check_i32(tr_f64_to_i32((double)width * 0.25 - (double)width * 0.15), 840, "terrain treeX large 0.25 lo");
    check_i32(tr_f64_to_i32((double)width * 0.75 + (double)width * 0.15), 7560, "terrain treeX large 0.75 hi");
}

static void test_dunes_formulas(void)
{
    check_i32(tr_f64_to_i32(sqrt(50.0) * 3.0), 21, "dunes sqrt(distance)*3");
    check_i32(tr_f64_to_i32(35.0 * 0.5), 17, "dunes hill 35*scale");
    check_i32(tr_f64_to_i32(0.5 * 12.0), 6, "dunes scale*12");
    check_i32(tr_f64_to_i32(2.0 / (double)10 * (double)200), 40, "dunes hill_width");
    check_i32(tr_f64_to_i32((double)3 / (double)10 * (double)200 + (double)100), 160, "dunes hill center");
    check_i32(tr_f64_to_i32(600.0 * ((double)6400 / 4200.0)), 914, "dunes jungle exclusion");
    check_i32(tr_f64_to_i32(100.25 + 0.75), 101, "dunes lerp ax+delta");
}

static void test_i16_narrow_after_i32(void)
{
    /* C# (short)double is conv.i4 then conv.i2. Wrap, do not saturate. */
    check_i32(tr_i32_to_i16(-1), -1, "i16 wrap -1");
    check_i32(tr_i32_to_i16(32767), 32767, "i16 max");
    check_i32(tr_i32_to_i16(32768), -32768, "i16 max+1");
    check_i32(tr_i32_to_i16(65535), -1, "i16 low bits 65535");
    check_i32(tr_i32_to_i16(65536), 0, "i16 low bits 65536");
    check_i32(tr_i32_to_i16(INT32_MAX), -1, "i16 INT32_MAX");

    int32_t in_range = tr_f64_to_i32(400.0);
    check_i32(in_range, 400, "i16 path i32 400");
    if (tr_i32_to_i16(in_range) != 400) {
        fprintf(stderr, "FAIL i16 narrow 400\n");
        g_fails++;
    }

    int32_t overflow = tr_f64_to_i32(1.0e20);
    check_i32(overflow, INT32_MIN, "i16 path overflow i32");
    if (tr_i32_to_i16(overflow) != 0) {
        fprintf(stderr, "FAIL i16 wrap of INT32_MIN got=%d\n", (int)tr_i32_to_i16(overflow));
        g_fails++;
    }

    int32_t wrapped = tr_f64_to_i32(40000.0);
    check_i32(wrapped, 40000, "i16 path i32 40000");
    if (tr_i32_to_i16(wrapped) != -25536) {
        fprintf(stderr, "FAIL i16 wrap 40000 got=%d\n", (int)tr_i32_to_i16(wrapped));
        g_fails++;
    }
}

static void test_zero_minus_abs(void)
{
    /* C# `0f - Math.Abs(x)` keeps +0 for x = +-0; GCC folds the C form
     * `0.0f - fabsf(x)` to a sign-bit OR (-0). volatile defeats folding. */
    volatile float pz = 0.0f, nz = -0.0f, v = -2.5f, w = 2.5f;
    float r;
    uint32_t bits;

    r = tr_zero_minus_abs_f(pz);
    memcpy(&bits, &r, sizeof bits);
    if (bits != 0u)
        fprintf(stderr, "FAIL zero_minus_abs(+0) bits=0x%08x\n", (unsigned)bits), g_fails++;
    r = tr_zero_minus_abs_f(nz);
    memcpy(&bits, &r, sizeof bits);
    if (bits != 0u)
        fprintf(stderr, "FAIL zero_minus_abs(-0) bits=0x%08x\n", (unsigned)bits), g_fails++;
    if (tr_zero_minus_abs_f(v) != -2.5f || tr_zero_minus_abs_f(w) != -2.5f)
        fprintf(stderr, "FAIL zero_minus_abs(+-2.5)\n"), g_fails++;
}

int main(void)
{
    test_zero_minus_abs();
    test_zeros();
    test_fractions_and_truncation();
    test_int32_bounds();
    test_nextafter_bounds();
    test_nan_payloads();
    test_infinities_and_max();
    test_terrain_formulas();
    test_dunes_formulas();
    test_i16_narrow_after_i32();
    return g_fails ? 1 : 0;
}
