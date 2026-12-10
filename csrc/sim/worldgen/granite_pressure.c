#include "terraria/worldgen_granite_pressure.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#if defined(__FAST_MATH__)
#error "granite pressure needs IEEE-754 double; do not use fast math"
#endif

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

/* Utils.Clamp<T> for int: compare max first, then min. */
static int32_t cs_clamp_i32(int32_t value, int32_t min, int32_t max)
{
    if (value > max)
        return max;
    if (value < min)
        return min;
    return value;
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

/*
 * .NET 8 System.Math.Max(double, double) / IEEE 754:2019 maximum.
 * Either NaN is returned (val1 wins when val1 is NaN). +0.0 > -0.0.
 */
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

/* Vector2D.Normalize: num = 1 / sqrt(x*x + y*y); then x *= num, y *= num. */
static tr_vec2d_t vec_normalize(double x, double y)
{
    double num = 1.0 / sqrt(x * x + y * y);
    tr_vec2d_t v;

    v.x = x * num;
    v.y = y * num;
    return v;
}

/* Vector2D.Length: sqrt(x*x + y*y). */
static double vec_length(double x, double y)
{
    return sqrt(x * x + y * y);
}

/*
 * GraniteBiome._normalisedVectors static initializer. Index
 * (dx + 1) * 3 + (dy + 1) with dx, dy in [-1, 1].
 */
static void fill_normalised_vectors(tr_vec2d_t out[9])
{
    out[0] = vec_normalize(-1.0, -1.0);
    out[1] = vec_normalize(-1.0, 0.0);
    out[2] = vec_normalize(-1.0, 1.0);
    out[3] = vec_normalize(0.0, -1.0);
    out[4].x = 0.0;
    out[4].y = 0.0;
    out[5] = vec_normalize(0.0, 1.0);
    out[6] = vec_normalize(1.0, -1.0);
    out[7] = vec_normalize(1.0, 0.0);
    out[8] = vec_normalize(1.0, 1.0);
}

static int require_maps(const tr_granite_magma_maps_t *maps)
{
    if (maps == NULL || maps->source == NULL || maps->target == NULL)
        return TR_WG_ERR_INVAL;
    if (maps->source == maps->target)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int fill_maps(tr_granite_magma_maps_t *maps, int32_t origin_x,
                     int32_t origin_y, tr_granite_is_solid_fn is_solid,
                     void *is_solid_ctx, const uint8_t *solid_mask)
{
    int32_t i;
    int32_t j;
    int rc;

    rc = require_maps(maps);
    if (rc != TR_WG_OK)
        return rc;
    if (is_solid == NULL && solid_mask == NULL)
        return TR_WG_ERR_INVAL;

    for (i = 0; i < TR_GRANITE_MAGMA_MAP_SIZE; i++) {
        for (j = 0; j < TR_GRANITE_MAGMA_MAP_SIZE; j++) {
            int solid;
            tr_granite_magma_t cell;
            size_t idx;

            if (solid_mask != NULL) {
                solid = solid_mask[tr_granite_magma_index(i, j)] != 0;
            } else {
                int32_t world_x = cs_add(origin_x, i);
                int32_t world_y = cs_add(origin_y, j);

                solid = is_solid(is_solid_ctx, world_x, world_y) != 0;
            }
            /* CreateEmpty((!SolidTile) ? 1 : 4) */
            cell = tr_granite_magma_create_empty(solid ? 4.0 : 1.0);
            idx = tr_granite_magma_index(i, j);
            maps->source[idx] = cell;
            maps->target[idx] = cell;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_granite_build_magma_map(tr_granite_magma_maps_t *maps,
                                        int32_t origin_x, int32_t origin_y,
                                        tr_granite_is_solid_fn is_solid,
                                        void *is_solid_ctx)
{
    if (is_solid == NULL)
        return TR_WG_ERR_INVAL;
    return fill_maps(maps, origin_x, origin_y, is_solid, is_solid_ctx, NULL);
}

int tr_worldgen_granite_build_magma_map_from_mask(
    tr_granite_magma_maps_t *maps, const uint8_t *solid_mask)
{
    if (solid_mask == NULL)
        return TR_WG_ERR_INVAL;
    return fill_maps(maps, 0, 0, NULL, NULL, solid_mask);
}

int tr_worldgen_granite_normalised_vector(int32_t index, tr_vec2d_t *out)
{
    tr_vec2d_t vecs[9];

    if (out == NULL)
        return TR_WG_ERR_INVAL;
    if (index < 0 || index >= TR_GRANITE_MAGMA_VECTORS)
        return TR_WG_ERR_RANGE;
    fill_normalised_vectors(vecs);
    *out = vecs[index];
    return TR_WG_OK;
}

int tr_worldgen_granite_normalised_vectors(tr_vec2d_t out[9])
{
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    fill_normalised_vectors(out);
    return TR_WG_OK;
}

int tr_worldgen_granite_simulate_pressure_n(tr_granite_magma_maps_t *maps,
                                            int32_t iterations,
                                            tr_rect_i32_t *effected_map_area)
{
    tr_granite_magma_t *source;
    tr_granite_magma_t *target;
    tr_vec2d_t normals[9];
    int32_t length;
    int32_t length2;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int rc;

    rc = require_maps(maps);
    if (rc != TR_WG_OK)
        return rc;
    if (effected_map_area == NULL)
        return TR_WG_ERR_INVAL;
    if (iterations < 0 || iterations > TR_GRANITE_MAGMA_ITERATIONS)
        return TR_WG_ERR_RANGE;

    source = maps->source;
    target = maps->target;
    fill_normalised_vectors(normals);

    length = TR_GRANITE_MAGMA_MAP_SIZE;
    length2 = TR_GRANITE_MAGMA_MAP_SIZE;
    num = length / 2;
    num2 = length2 / 2;
    num3 = num;
    num4 = num3;
    num5 = num2;
    num6 = num5;

    for (i = 0; i < iterations; i++) {
        int32_t j;

        for (j = num3; j <= num4; j++) {
            int32_t k;

            for (k = num5; k <= num6; k++) {
                tr_granite_magma_t magma;
                double num7;
                double zero_x;
                double zero_y;
                int32_t l;

                magma = source[tr_granite_magma_index(j, k)];
                if (!magma.is_active)
                    continue;

                num7 = 0.0;
                zero_x = 0.0;
                zero_y = 0.0;
                for (l = -1; l <= 1; l++) {
                    int32_t m;

                    for (m = -1; m <= 1; m++) {
                        int32_t nj;
                        int32_t nk;
                        size_t nidx;
                        int32_t vec_i;
                        tr_granite_magma_t magma2;
                        double pressure;

                        if (l == 0 && m == 0)
                            continue;

                        nj = cs_add(j, l);
                        nk = cs_add(k, m);
                        if (nj < 0 || nk < 0 || nj >= length || nk >= length2)
                            return TR_WG_ERR_RANGE;

                        vec_i = (l + 1) * 3 + (m + 1);
                        nidx = tr_granite_magma_index(nj, nk);
                        magma2 = source[nidx];
                        if (magma.pressure > 0.01 && !magma2.is_active) {
                            if (l == -1)
                                num3 = cs_clamp_i32(nj, 1, num3);
                            else
                                num4 = cs_clamp_i32(nj, num4, length - 2);

                            if (m == -1)
                                num5 = cs_clamp_i32(nk, 1, num5);
                            else
                                num6 = cs_clamp_i32(nk, num6, length2 - 2);

                            target[nidx] = tr_granite_magma_to_flow(magma2);
                        }

                        pressure = magma2.pressure;
                        num7 += pressure;
                        zero_x += pressure * normals[vec_i].x;
                        zero_y += pressure * normals[vec_i].y;
                    }
                }

                num7 /= 8.0;
                if (num7 > magma.resistance) {
                    double num8 = vec_length(zero_x, zero_y) / 8.0;
                    double val = cs_max_f64(
                                     (num7 - num8) - magma.pressure, 0.0)
                                 + num8 + magma.pressure * 0.875
                                 - magma.resistance;

                    val = cs_max_f64(0.0, val);
                    target[tr_granite_magma_index(j, k)] =
                        tr_granite_magma_create_flow(
                            val, cs_max_f64(0.0, magma.resistance - val * 0.02));
                }
            }
        }

        if (i < 2)
            target[tr_granite_magma_index(num, num2)] =
                tr_granite_magma_create_flow(25.0, 0.0);

        {
            tr_granite_magma_t *tmp = source;

            source = target;
            target = tmp;
            maps->source = source;
            maps->target = target;
        }
    }

    effected_map_area->x = num3;
    effected_map_area->y = num5;
    effected_map_area->width = (int32_t)((uint32_t)num4 - (uint32_t)num3) + 1;
    effected_map_area->height = (int32_t)((uint32_t)num6 - (uint32_t)num5) + 1;
    return TR_WG_OK;
}

int tr_worldgen_granite_simulate_pressure(tr_granite_magma_maps_t *maps,
                                          tr_rect_i32_t *effected_map_area)
{
    return tr_worldgen_granite_simulate_pressure_n(
        maps, TR_GRANITE_MAGMA_ITERATIONS, effected_map_area);
}
