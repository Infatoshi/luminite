#include "terraria/worldgen_desert.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert_work.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

enum {
    SITE_SM_JITTER_A = 2012,
    SITE_SM_JITTER_B = 2013
};

#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)
#endif

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width < 2 || w->height < 2)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t i32_min(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t i32_max(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

static int32_t clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static double clamp_f64(double value, double min_v, double max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static double unclamped_smooth_step(double min_v, double max_v, double x)
{
    return (x - min_v) / (max_v - min_v);
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static int place_sand_column(tr_worldgen_sim_t *sim, int32_t start_x,
                             int32_t start_y, int32_t height)
{
    tr_world_t *w = sim->world;
    int32_t num;

    for (num = cs_sub(cs_add(start_y, height), 1); num >= start_y; num--) {
        int32_t num2 = num;
        size_t id;
        int rc;

        if (!in_world(w, start_x, num2))
            return TR_WG_ERR_RANGE;
        /* Dummy Main.tile reads; C# throws if either coordinate is OOB. */
        if (!in_world(w, start_x, cs_add(num2, 1))
            || !in_world(w, start_x, cs_add(num2, 2)))
            return TR_WG_ERR_RANGE;
        (void)w->tile_type[tr_tile_id(w, start_x, cs_add(num2, 1))];
        (void)w->tile_type[tr_tile_id(w, start_x, cs_add(num2, 2))];

        id = tr_tile_id(w, start_x, num2);
        if (!sim->identity.remix)
            w->liquid[id].amount = 0;
        w->tile_type[id] = (uint16_t)TR_DESERT_TILE_SAND;
        set_slope(w, id, 0);
        set_half(w, id, 0);
        w->state[id].bits |= TR_STATE_ACTIVE;
        if (num < start_y)
            w->state[id].bits &= ~TR_STATE_ACTIVE;
        rc = tr_worldgen_square_wall_frame(sim, start_x, num2, true);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_desert_sand_mound_place(tr_worldgen_sim_t *sim,
                                        const tr_desert_description_t *description)
{
    tr_world_t *w;
    tr_rect_i32_t desert;
    tr_rect_i32_t desert2;
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t i_end;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (description == NULL || !description->is_valid)
        return TR_WG_ERR_INVAL;
    if (sim->desert_surface_len != description->surface.width
        || sim->desert_surface_x != description->surface.x)
        return TR_WG_ERR_INVAL;

    w = sim->world;
    desert = description->desert;
    desert.height = i32_min(description->desert.height,
                            description->hive.height / 2);
    desert2 = description->desert;
    desert2.y = cs_add(desert.y, desert.height);
    desert2.height = i32_max(0, cs_sub(cs_add(description->desert.y,
                                              description->desert.height),
                                       desert2.y));

    num = 0;
    num2 = 0;
    i_end = cs_add(desert.width, 5);
    for (i = -5; i < i_end; i++) {
        int32_t denom = cs_add(desert.width, 10);
        double value;
        double num3;
        int32_t num4;
        int32_t col_x;
        int32_t desert_bottom;

        value = fabs((double)cs_add(i, 5) / (double)denom) * 2.0 - 1.0;
        value = clamp_f64(value, -1.0, 1.0);
        if (i % 3 == 0) {
            num = cs_add(num, tr_rng_next_range(&sim->gen_rand, -1, 2,
                                                SITE_SM_JITTER_A));
            num = clamp_i32(num, -10, 10);
        }
        num2 = cs_add(num2, tr_rng_next_range(&sim->gen_rand, -1, 2,
                                             SITE_SM_JITTER_B));
        num2 = clamp_i32(num2, -10, 10);
        num3 = sqrt(1.0 - value * value * value * value);
        desert_bottom = cs_add(desert.y, desert.height);
        num4 = cs_add(cs_sub(desert_bottom,
                             tr_f64_to_i32(num3 * (double)desert.height)),
                      num);
        col_x = cs_add(i, desert.x);
        if (fabs(value) < 1.0) {
            double num5;
            int32_t val;
            int16_t surface_y;
            int32_t j;

            num5 = unclamped_smooth_step(0.5, 0.8, fabs(value));
            num5 = num5 * num5 * num5;
            val = cs_add(cs_add(10, tr_f64_to_i32((double)desert.y
                                                  - num5 * 20.0)),
                         num2);
            val = i32_min(val, num4);
            rc = tr_worldgen_desert_surface_at(sim, col_x, &surface_y);
            if (rc != TR_WG_OK)
                return rc;
            for (j = (int32_t)surface_y - 1; j < val; j++) {
                size_t id;

                if (!in_world(w, col_x, j))
                    return TR_WG_ERR_RANGE;
                id = tr_tile_id(w, col_x, j);
                w->state[id].bits &= ~TR_STATE_ACTIVE;
                w->wall_type[id] = 0;
            }
        }
        rc = place_sand_column(sim, col_x, num4,
                               cs_sub(cs_add(desert2.y, desert2.height), num4));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
