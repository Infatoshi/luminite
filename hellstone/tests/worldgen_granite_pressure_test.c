#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_granite_pressure.h"

enum {
    CX = 100,
    CY = 100
};

static int g_fails;

static tr_granite_magma_t g_src_a[TR_GRANITE_MAGMA_MAP_CELLS];
static tr_granite_magma_t g_dst_a[TR_GRANITE_MAGMA_MAP_CELLS];
static tr_granite_magma_t g_src_b[TR_GRANITE_MAGMA_MAP_CELLS];
static tr_granite_magma_t g_dst_b[TR_GRANITE_MAGMA_MAP_CELLS];
static uint8_t g_mask[TR_GRANITE_MAGMA_MAP_CELLS];

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static void check_f64(double got, double want, const char *name)
{
    if (memcmp(&got, &want, sizeof(double)) != 0) {
        fprintf(stderr, "FAIL %s got=%a want=%a\n", name, got, want);
        g_fails++;
    }
}

static uint64_t f64_bits(double x)
{
    uint64_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static void check_f64_bits(double got, uint64_t want_bits, const char *name)
{
    uint64_t got_bits = f64_bits(got);

    if (got_bits != want_bits) {
        fprintf(stderr, "FAIL %s got_bits=0x%llx want_bits=0x%llx got=%a\n",
                name, (unsigned long long)got_bits,
                (unsigned long long)want_bits, got);
        g_fails++;
    }
}

static int cs_is_nan(double x)
{
    return x != x;
}

static int cs_is_negative(double x)
{
    uint64_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return (int)(bits >> 63);
}

static double cs_max_f64(double val1, double val2)
{
    if (val1 != val2) {
        if (cs_is_nan(val1))
            return val1;
        return val2 < val1 ? val1 : val2;
    }
    if (cs_is_negative(val2))
        return val1;
    return val2;
}

static const tr_granite_magma_t *cell_c(const tr_granite_magma_t *map,
                                        int32_t x, int32_t y)
{
    return tr_granite_magma_at_c(map, x, y);
}

static void check_magma(const tr_granite_magma_t *got, double pressure,
                        double resistance, int is_active, const char *name)
{
    if (memcmp(&got->pressure, &pressure, sizeof(double)) != 0
        || memcmp(&got->resistance, &resistance, sizeof(double)) != 0
        || got->is_active != is_active) {
        fprintf(stderr,
                "FAIL %s p=%a wantp=%a r=%a wantr=%a a=%d wanta=%d\n", name,
                got->pressure, pressure, got->resistance, resistance,
                got->is_active, is_active);
        g_fails++;
    }
}

static void bind(tr_granite_magma_maps_t *maps, tr_granite_magma_t *source,
                 tr_granite_magma_t *target)
{
    maps->source = source;
    maps->target = target;
}

static int always_empty(void *ctx, int32_t world_x, int32_t world_y)
{
    (void)ctx;
    (void)world_x;
    (void)world_y;
    return 0;
}

static int always_solid(void *ctx, int32_t world_x, int32_t world_y)
{
    (void)ctx;
    (void)world_x;
    (void)world_y;
    return 1;
}

struct origin_probe {
    int32_t origin_x;
    int32_t origin_y;
    int32_t last_x;
    int32_t last_y;
    int calls;
};

static int probe_solid(void *ctx, int32_t world_x, int32_t world_y)
{
    struct origin_probe *p = (struct origin_probe *)ctx;

    p->last_x = world_x;
    p->last_y = world_y;
    p->calls++;
    /* Solid only at map (5, 7) relative to origin. */
    return world_x == (int32_t)((uint32_t)p->origin_x + 5u)
           && world_y == (int32_t)((uint32_t)p->origin_y + 7u);
}

static void fill_mask(uint8_t value)
{
    memset(g_mask, value, sizeof(g_mask));
}

static int maps_equal(const tr_granite_magma_t *a, const tr_granite_magma_t *b)
{
    return memcmp(a, b, sizeof(tr_granite_magma_t) * TR_GRANITE_MAGMA_MAP_CELLS)
           == 0;
}

static void test_sizes(void)
{
    check_i32(TR_GRANITE_MAGMA_MAP_SIZE, 200, "map size 200");
    check_i32(TR_GRANITE_MAGMA_MAP_CELLS, 40000, "map cells");
    check_i32(TR_GRANITE_MAGMA_ITERATIONS, 300, "300 iterations");
    check_i32((int32_t)tr_granite_magma_index(3, 4), 3 * 200 + 4,
              "[x,y] index");
}

static void test_magma_factories(void)
{
    tr_granite_magma_t empty = tr_granite_magma_create_empty(4.0);
    tr_granite_magma_t flow = tr_granite_magma_create_flow(25.0, 0.0);
    tr_granite_magma_t to_flow;

    check_magma(&empty, 0.0, 4.0, 0, "CreateEmpty");
    check_magma(&flow, 25.0, 0.0, 1, "CreateFlow 25");
    empty.pressure = 1.5;
    to_flow = tr_granite_magma_to_flow(empty);
    check_magma(&to_flow, 1.5, 4.0, 1, "ToFlow keeps pressure/resistance");
}

static void test_normalised_diagonal_constants(void)
{
    tr_vec2d_t vecs[9];
    tr_vec2d_t one;
    double inv_sqrt2;
    double neg_inv;
    int rc;
    int i;
    static const int32_t k_dx[9] = {-1, -1, -1, 0, 0, 0, 1, 1, 1};
    static const int32_t k_dy[9] = {-1, 0, 1, -1, 0, 1, -1, 0, 1};

    rc = tr_worldgen_granite_normalised_vectors(vecs);
    check_i32(rc, TR_WG_OK, "normalised_vectors rc");
    check_i32(tr_worldgen_granite_normalised_vector(0, &one), TR_WG_OK,
              "vector 0 rc");
    check_f64(one.x, vecs[0].x, "vector 0 x alias");
    check_f64(one.y, vecs[0].y, "vector 0 y alias");

    inv_sqrt2 = 1.0 / sqrt(2.0);
    neg_inv = -1.0 * inv_sqrt2;
    check_f64(vecs[0].x, neg_inv, "diag NW x formula");
    check_f64(vecs[0].y, neg_inv, "diag NW y formula");
    check_f64(vecs[8].x, inv_sqrt2, "diag SE x formula");
    check_f64(vecs[8].y, inv_sqrt2, "diag SE y formula");
    /*
     * Vector2D.Normalize is 1.0/sqrt(x*x+y*y) then multiply, a two-rounding
     * path. That is 1 ulp below the correctly rounded 1/sqrt(2).
     */
    check_f64_bits(vecs[0].x, UINT64_C(0xbfe6a09e667f3bcc), "NW x bits");
    check_f64_bits(vecs[0].y, UINT64_C(0xbfe6a09e667f3bcc), "NW y bits");
    check_f64_bits(vecs[2].x, UINT64_C(0xbfe6a09e667f3bcc), "SW x bits");
    check_f64_bits(vecs[2].y, UINT64_C(0x3fe6a09e667f3bcc), "SW y bits");
    check_f64_bits(vecs[6].x, UINT64_C(0x3fe6a09e667f3bcc), "NE x bits");
    check_f64_bits(vecs[6].y, UINT64_C(0xbfe6a09e667f3bcc), "NE y bits");
    check_f64_bits(vecs[8].x, UINT64_C(0x3fe6a09e667f3bcc), "SE x bits");
    check_f64_bits(vecs[8].y, UINT64_C(0x3fe6a09e667f3bcc), "SE y bits");

    check_f64(vecs[1].x, -1.0, "W x");
    check_f64(vecs[1].y, 0.0, "W y");
    check_f64(vecs[3].x, 0.0, "N x");
    check_f64(vecs[3].y, -1.0, "N y");
    check_f64(vecs[4].x, 0.0, "(0,0) x");
    check_f64(vecs[4].y, 0.0, "(0,0) y");
    check_f64(vecs[5].x, 0.0, "S x");
    check_f64(vecs[5].y, 1.0, "S y");
    check_f64(vecs[7].x, 1.0, "E x");
    check_f64(vecs[7].y, 0.0, "E y");

    for (i = 0; i < 9; i++) {
        if (i == 4)
            continue;
        double num = 1.0
                     / sqrt((double)k_dx[i] * (double)k_dx[i]
                            + (double)k_dy[i] * (double)k_dy[i]);
        tr_vec2d_t want;

        want.x = (double)k_dx[i] * num;
        want.y = (double)k_dy[i] * num;
        check_f64(vecs[i].x, want.x, "table x vs Normalize");
        check_f64(vecs[i].y, want.y, "table y vs Normalize");
    }

    check_i32(tr_worldgen_granite_normalised_vector(-1, &one), TR_WG_ERR_RANGE,
              "vector index -1");
    check_i32(tr_worldgen_granite_normalised_vector(9, &one), TR_WG_ERR_RANGE,
              "vector index 9");
    check_i32(tr_worldgen_granite_normalised_vector(0, NULL), TR_WG_ERR_INVAL,
              "vector NULL out");
    check_i32(tr_worldgen_granite_normalised_vectors(NULL), TR_WG_ERR_INVAL,
              "vectors NULL");
}

static void test_build_empty_and_solid(void)
{
    tr_granite_magma_maps_t maps;
    tr_granite_magma_maps_t maps_mask;
    int32_t x;
    int32_t y;
    int rc;

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map(&maps, 0, 0, always_empty, NULL);
    check_i32(rc, TR_WG_OK, "build empty callback");
    check(maps_equal(g_src_a, g_dst_a), "empty source equals target");
    check_magma(cell_c(g_src_a, 0, 0), 0.0, 1.0, 0, "empty corner");
    check_magma(cell_c(g_src_a, CX, CY), 0.0, 1.0, 0, "empty center");
    check_magma(cell_c(g_src_a, 199, 199), 0.0, 1.0, 0, "empty far");

    fill_mask(0);
    bind(&maps_mask, g_src_b, g_dst_b);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps_mask, g_mask);
    check_i32(rc, TR_WG_OK, "build empty mask");
    check(maps_equal(g_src_a, g_src_b), "empty callback vs mask");

    rc = tr_worldgen_granite_build_magma_map(&maps, 12, 34, always_solid, NULL);
    check_i32(rc, TR_WG_OK, "build solid callback");
    check_magma(cell_c(g_src_a, CX, CY), 0.0, 4.0, 0, "solid center");
    check_magma(cell_c(g_src_a, 1, 2), 0.0, 4.0, 0, "solid off-center");
    check(maps_equal(g_src_a, g_dst_a), "solid source equals target");

    fill_mask(1);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps_mask, g_mask);
    check_i32(rc, TR_WG_OK, "build solid mask");
    check(maps_equal(g_src_a, g_src_b), "solid callback vs mask");

    for (x = 0; x < TR_GRANITE_MAGMA_MAP_SIZE; x++) {
        for (y = 0; y < TR_GRANITE_MAGMA_MAP_SIZE; y++) {
            if (cell_c(g_src_a, x, y)->is_active) {
                fprintf(stderr, "FAIL solid map active at %d,%d\n", (int)x,
                        (int)y);
                g_fails++;
                return;
            }
        }
    }
}

static void test_build_origin_callback(void)
{
    tr_granite_magma_maps_t maps;
    struct origin_probe probe;
    int rc;

    probe.origin_x = 40;
    probe.origin_y = -3;
    probe.last_x = 0;
    probe.last_y = 0;
    probe.calls = 0;
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map(&maps, probe.origin_x,
                                             probe.origin_y, probe_solid,
                                             &probe);
    check_i32(rc, TR_WG_OK, "build origin");
    check_i32(probe.calls, TR_GRANITE_MAGMA_MAP_CELLS, "solid queries");
    check_i32(probe.last_x,
              (int32_t)((uint32_t)probe.origin_x + 199u),
              "last world x is origin+199");
    check_i32(probe.last_y,
              (int32_t)((uint32_t)probe.origin_y + 199u),
              "last world y is origin+199");
    check_magma(cell_c(g_src_a, 5, 7), 0.0, 4.0, 0, "origin solid cell");
    check_magma(cell_c(g_src_a, 5, 6), 0.0, 1.0, 0, "origin empty neighbor");
    check_magma(cell_c(g_src_a, CX, CY), 0.0, 1.0, 0, "origin empty center");
}

static void test_checked_api(void)
{
    tr_granite_magma_maps_t maps;
    tr_rect_i32_t rect;
    int rc;

    rc = tr_worldgen_granite_build_magma_map(NULL, 0, 0, always_empty, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "build NULL maps");
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map(&maps, 0, 0, NULL, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "build NULL callback");
    maps.source = NULL;
    rc = tr_worldgen_granite_build_magma_map(&maps, 0, 0, always_empty, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "build NULL source");
    bind(&maps, g_src_a, g_src_a);
    rc = tr_worldgen_granite_build_magma_map(&maps, 0, 0, always_empty, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "build aliased maps");
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_ERR_INVAL, "mask aliased maps");
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "NULL mask");

    rc = tr_worldgen_granite_simulate_pressure(NULL, &rect);
    check_i32(rc, TR_WG_ERR_INVAL, "sim NULL maps");
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_simulate_pressure(&maps, NULL);
    check_i32(rc, TR_WG_ERR_INVAL, "sim NULL rect");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, -1, &rect);
    check_i32(rc, TR_WG_ERR_RANGE, "sim n=-1");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 301, &rect);
    check_i32(rc, TR_WG_ERR_RANGE, "sim n=301");
}

static void expected_first_flow(double neighbor_res, double *out_p,
                                double *out_r)
{
    double num7 = 25.0 / 8.0;
    double num8 = 25.0 / 8.0;
    double pressure = 0.0;
    double val = cs_max_f64((num7 - num8) - pressure, 0.0) + num8
                 + pressure * 0.875 - neighbor_res;

    val = cs_max_f64(0.0, val);
    *out_p = val;
    *out_r = cs_max_f64(0.0, neighbor_res - val * 0.02);
}

static void test_early_expansion(void)
{
    tr_granite_magma_maps_t maps;
    tr_rect_i32_t rect;
    int32_t dx;
    int32_t dy;
    int rc;
    double want_p;
    double want_r;
    tr_granite_magma_t *orig_src = g_src_a;
    tr_granite_magma_t *orig_dst = g_dst_a;

    fill_mask(0);
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "early build");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 0, &rect);
    check_i32(rc, TR_WG_OK, "n=0");
    check_i32(rect.x, CX, "n=0 x");
    check_i32(rect.y, CY, "n=0 y");
    check_i32(rect.width, 1, "n=0 w");
    check_i32(rect.height, 1, "n=0 h");
    check(maps.source == orig_src && maps.target == orig_dst,
          "n=0 no swap");
    check_magma(cell_c(maps.source, CX, CY), 0.0, 1.0, 0, "n=0 no seed");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "early rebuild 1");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 1, &rect);
    check_i32(rc, TR_WG_OK, "n=1");
    check(maps.source == orig_dst && maps.target == orig_src,
          "n=1 swapped");
    check_i32(rect.x, CX, "n=1 x still center");
    check_i32(rect.y, CY, "n=1 y still center");
    check_i32(rect.width, 1, "n=1 w");
    check_i32(rect.height, 1, "n=1 h");
    check_magma(cell_c(maps.source, CX, CY), 25.0, 0.0, 1, "n=1 seed");
    check_magma(cell_c(maps.source, CX - 1, CY), 0.0, 1.0, 0,
                "n=1 neighbor still empty");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "early rebuild 2");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 2, &rect);
    check_i32(rc, TR_WG_OK, "n=2");
    check(maps.source == orig_src && maps.target == orig_dst,
          "n=2 swap back");
    check_i32(rect.x, 99, "n=2 rect x");
    check_i32(rect.y, 99, "n=2 rect y");
    check_i32(rect.width, 3, "n=2 rect w");
    check_i32(rect.height, 3, "n=2 rect h");
    check_magma(cell_c(maps.source, CX, CY), 25.0, 0.0, 1, "n=2 center");
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            if (dx == 0 && dy == 0)
                continue;
            check_magma(cell_c(maps.source, CX + dx, CY + dy), 0.0, 1.0, 1,
                        "n=2 ToFlow neighbor");
        }
    }
    check_magma(cell_c(maps.source, CX - 2, CY), 0.0, 1.0, 0,
                "n=2 outside inactive");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "early rebuild 3");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 3, &rect);
    check_i32(rc, TR_WG_OK, "n=3");
    check(maps.source == orig_dst, "n=3 odd swap");
    check_i32(rect.x, 99, "n=3 rect x still 3x3");
    check_i32(rect.y, 99, "n=3 rect y");
    check_i32(rect.width, 3, "n=3 rect w");
    check_i32(rect.height, 3, "n=3 rect h");
    expected_first_flow(1.0, &want_p, &want_r);
    check_magma(cell_c(maps.source, CX, CY), 25.0, 0.0, 1,
                "n=3 center still seed");
    check_magma(cell_c(maps.source, CX - 1, CY), want_p, want_r, 1,
                "n=3 axis neighbor flow");
    check_magma(cell_c(maps.source, CX - 1, CY - 1), want_p, want_r, 1,
                "n=3 diag neighbor flow");
    check_f64(want_p, 2.125, "first flow pressure 2.125");
    check_f64_bits(want_p, UINT64_C(0x4001000000000000), "2.125 bits");
    check_f64_bits(want_r, UINT64_C(0x3feea3d70a3d70a4), "0.9575-ish bits");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "early rebuild 4");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 4, &rect);
    check_i32(rc, TR_WG_OK, "n=4");
    check_i32(rect.x, 98, "n=4 rect x");
    check_i32(rect.y, 98, "n=4 rect y");
    check_i32(rect.width, 5, "n=4 rect w");
    check_i32(rect.height, 5, "n=4 rect h");
    check(maps.source == orig_src, "n=4 even swap");
}

static void test_map_swap_parity(void)
{
    tr_granite_magma_maps_t maps;
    tr_granite_magma_maps_t again;
    tr_rect_i32_t rect;
    int rc;
    tr_granite_magma_t *orig_src = g_src_a;
    tr_granite_magma_t *orig_dst = g_dst_a;

    fill_mask(0);
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "swap build n=2");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 2, &rect);
    check_i32(rc, TR_WG_OK, "swap n=2");
    check(maps.source == orig_src && maps.target == orig_dst,
          "n=2 pointer identity");
    /* Iter 0 wrote only the seed into orig_dst. After the even swap that
     * buffer is target again and still holds that stale write. */
    check_magma(cell_c(orig_dst, CX, CY), 25.0, 0.0, 1,
                "stale target keeps iter-0 seed");
    check_magma(cell_c(orig_dst, CX - 1, CY), 0.0, 1.0, 0,
                "stale target neighbor not ToFlow on iter 0");
    check_magma(cell_c(orig_src, CX - 1, CY), 0.0, 1.0, 1,
                "source neighbor ToFlow on iter 1");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "swap build 300 a");
    rc = tr_worldgen_granite_simulate_pressure(&maps, &rect);
    check_i32(rc, TR_WG_OK, "swap 300 a");
    check(maps.source == orig_src && maps.target == orig_dst,
          "300 even swap identity");
    check(maps.source == g_src_a, "300 result lives in original source");

    bind(&again, g_src_b, g_dst_b);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&again, g_mask);
    check_i32(rc, TR_WG_OK, "swap build 300 b");
    rc = tr_worldgen_granite_simulate_pressure(&again, &rect);
    check_i32(rc, TR_WG_OK, "swap 300 b");
    check(again.source == g_src_b, "second 300 even identity");
    check(maps_equal(g_src_a, g_src_b), "two 300 runs source bits");
    check(maps_equal(g_dst_a, g_dst_b), "two 300 runs target bits");

    bind(&again, g_src_b, g_dst_b);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&again, g_mask);
    check_i32(rc, TR_WG_OK, "swap build odd");
    rc = tr_worldgen_granite_simulate_pressure_n(&again, 1, &rect);
    check_i32(rc, TR_WG_OK, "swap n=1");
    check(again.source == g_dst_b && again.target == g_src_b, "odd swap");
    check_magma(cell_c(g_dst_b, CX, CY), 25.0, 0.0, 1,
                "odd result lives in original target");
}

static void test_solid_300(void)
{
    tr_granite_magma_maps_t maps;
    tr_rect_i32_t rect;
    int32_t dx;
    int32_t dy;
    int rc;

    fill_mask(1);
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "solid 300 build");
    rc = tr_worldgen_granite_simulate_pressure(&maps, &rect);
    check_i32(rc, TR_WG_OK, "solid 300");
    check_i32(rect.x, 99, "solid rect x");
    check_i32(rect.y, 99, "solid rect y");
    check_i32(rect.width, 3, "solid rect w");
    check_i32(rect.height, 3, "solid rect h");
    check_magma(cell_c(maps.source, CX, CY), 25.0, 0.0, 1, "solid center seed");
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            if (dx == 0 && dy == 0)
                continue;
            check_magma(cell_c(maps.source, CX + dx, CY + dy), 0.0, 4.0, 1,
                        "solid neighbor ToFlow only");
        }
    }
    check_magma(cell_c(maps.source, CX - 2, CY), 0.0, 4.0, 0,
                "solid outside");
    check_f64_bits(cell_c(maps.source, CX, CY)->pressure,
                   UINT64_C(0x4039000000000000), "solid center 25 bits");
}

static void test_empty_300_bounds_and_rect(void)
{
    tr_granite_magma_maps_t maps;
    tr_granite_magma_maps_t again;
    tr_rect_i32_t rect;
    tr_rect_i32_t early;
    int32_t x;
    int32_t y;
    int rc;
    int active_in_rect = 0;
    int active_outside_rect = 0;

    fill_mask(0);
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "empty 300 build");
    rc = tr_worldgen_granite_simulate_pressure_n(&maps, 2, &early);
    check_i32(rc, TR_WG_OK, "empty n=2 for compare");

    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "empty 300 rebuild");
    rc = tr_worldgen_granite_simulate_pressure(&maps, &rect);
    check_i32(rc, TR_WG_OK, "empty 300");
    check_i32(rect.x, 65, "empty 300 rect x");
    check_i32(rect.y, 65, "empty 300 rect y");
    check_i32(rect.width, 71, "empty 300 rect w");
    check_i32(rect.height, 71, "empty 300 rect h");
    check(rect.x >= 1 && rect.y >= 1, "rect min 1");
    check(rect.x + rect.width - 1 <= 198, "rect max x 198");
    check(rect.y + rect.height - 1 <= 198, "rect max y 198");
    check(rect.width >= early.width && rect.height >= early.height,
          "300 rect >= early 3x3");
    check(rect.width > 3 && rect.height > 3, "empty 300 expanded past 3x3");
    check_f64_bits(cell_c(maps.source, CX, CY)->pressure,
                   UINT64_C(0x3fa18c0351768589), "empty 300 center p bits");
    check_f64_bits(cell_c(maps.source, CX, CY)->resistance, UINT64_C(0),
                   "empty 300 center r bits");
    check_i32(cell_c(maps.source, CX, CY)->is_active, 1,
              "empty 300 center active");
    check_f64_bits(cell_c(maps.source, CX - 1, CY)->pressure,
                   UINT64_C(0x3fa3b1da1101443a), "empty 300 west p bits");
    check_magma(cell_c(maps.source, 65, 65), 0.0, 1.0, 0,
                "AABB corner need not be active");
    check_magma(cell_c(maps.source, 64, CY), 0.0, 1.0, 0,
                "outside AABB inactive");
    check_magma(cell_c(maps.source, 136, CY), 0.0, 1.0, 0,
                "outside AABB east inactive");

    for (x = 0; x < TR_GRANITE_MAGMA_MAP_SIZE; x++) {
        for (y = 0; y < TR_GRANITE_MAGMA_MAP_SIZE; y++) {
            int active = cell_c(maps.source, x, y)->is_active != 0;
            int in_rect = x >= rect.x && x < rect.x + rect.width && y >= rect.y
                          && y < rect.y + rect.height;

            if (active && in_rect)
                active_in_rect++;
            if (active && !in_rect)
                active_outside_rect++;
        }
    }
    check_i32(active_in_rect, 3801, "empty 300 active in AABB");
    check_i32(active_outside_rect, 0, "empty 300 no active outside AABB");

    bind(&again, g_src_b, g_dst_b);
    rc = tr_worldgen_granite_build_magma_map(&again, 0, 0, always_empty, NULL);
    check_i32(rc, TR_WG_OK, "empty 300 callback rebuild");
    rc = tr_worldgen_granite_simulate_pressure(&again, &early);
    check_i32(rc, TR_WG_OK, "empty 300 callback sim");
    check_i32(early.x, rect.x, "callback rect x");
    check_i32(early.y, rect.y, "callback rect y");
    check_i32(early.width, rect.width, "callback rect w");
    check_i32(early.height, rect.height, "callback rect h");
    check(maps_equal(maps.source, again.source),
          "empty 300 mask vs callback bits");

    /* Selected cell bit patterns: center and an axis neighbor, plus a
     * far-rect cell, compared across the two independent runs. */
    check_f64(cell_c(maps.source, CX, CY)->pressure,
              cell_c(again.source, CX, CY)->pressure, "center p bits");
    check_f64(cell_c(maps.source, CX, CY)->resistance,
              cell_c(again.source, CX, CY)->resistance, "center r bits");
    check_f64(cell_c(maps.source, CX - 1, CY)->pressure,
              cell_c(again.source, CX - 1, CY)->pressure, "west p bits");
    check_f64(cell_c(maps.source, rect.x, rect.y)->pressure,
              cell_c(again.source, rect.x, rect.y)->pressure,
              "rect origin p bits");
}

static void test_mixed_mask_rect(void)
{
    tr_granite_magma_maps_t maps;
    tr_rect_i32_t rect;
    int rc;
    int32_t x;

    fill_mask(0);
    /* Vertical solid wall. Resistance is 4 after Build; SimulatePressure
     * may lower it if the cell flows. */
    for (x = 0; x < TR_GRANITE_MAGMA_MAP_SIZE; x++)
        g_mask[tr_granite_magma_index(90, x)] = 1;
    bind(&maps, g_src_a, g_dst_a);
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps, g_mask);
    check_i32(rc, TR_WG_OK, "mixed build");
    check_magma(cell_c(g_src_a, 90, CY), 0.0, 4.0, 0, "wall resistance 4");
    check_magma(cell_c(g_src_a, 91, CY), 0.0, 1.0, 0, "air east of wall");
    rc = tr_worldgen_granite_simulate_pressure(&maps, &rect);
    check_i32(rc, TR_WG_OK, "mixed 300");
    check(rect.x >= 1 && rect.x + rect.width - 1 <= 198, "mixed x bounds");
    check(rect.y >= 1 && rect.y + rect.height - 1 <= 198, "mixed y bounds");
    check(g_mask[tr_granite_magma_index(90, CY)] == 1
              && g_mask[tr_granite_magma_index(91, CY)] == 0,
          "solid mask stays immutable");
}

int main(void)
{
    test_sizes();
    test_magma_factories();
    test_normalised_diagonal_constants();
    test_checked_api();
    test_build_empty_and_solid();
    test_build_origin_callback();
    test_early_expansion();
    test_map_swap_parity();
    test_solid_300();
    test_empty_300_bounds_and_rect();
    test_mixed_mask_rect();
    if (g_fails != 0) {
        fprintf(stderr, "%d FAIL\n", g_fails);
        return 1;
    }
    printf("PASS granite pressure\n");
    return 0;
}
