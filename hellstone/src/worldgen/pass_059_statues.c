/* WorldGen.cs "Statues" pass. PlaceTile calls Place2xX for types 105/349. */
#include "terraria/worldgen_pass_059_statues.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_statues_helpers.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_P59_X = 59000,
    SITE_P59_Y = 59001,
    SITE_P59_OCEAN_X = 59002,
    SITE_P59_OCEAN_Y = 59003,
    TR_P59_TRAP_A = 4,
    TR_P59_TRAP_B = 7,
    TR_P59_TRAP_C = 10,
    TR_P59_TRAP_D = 18,
    TR_P59_RETRY_LIM = 10000
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0) || !isfinite(x))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_shimmer_at(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(w, x, y);

    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK)
        == (uint8_t)TR_LIQUID_SHIMMER;
}

static int statues_with_traps(int32_t idx)
{
    return idx == TR_P59_TRAP_A || idx == TR_P59_TRAP_B || idx == TR_P59_TRAP_C
        || idx == TR_P59_TRAP_D;
}

int tr_worldgen_pass_059_statues(tr_worldgen_sim_t *sim)
{
        const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num558;
    int32_t num560;
    int32_t num561;
    int32_t y_lo;
    int32_t y_hi;
    int32_t scaled;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (sim->statue_count < 0 || sim->statue_count > TR_WG_STATUE_LIST_MAX)
        return TR_WG_ERR_RANGE;
    rc = conv_i32((double)cs_mul(sim->statue_count, 2) * ((double)max_x / 4200.0),
                  &num560);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->main_world_surface * 2.0 + sim->main_rock_layer, &scaled);
    if (rc != TR_WG_OK)
        return rc;
    y_lo = scaled / 3;
    y_hi = cs_sub(max_y, 300);
    num558 = 0;
    for (num561 = 0; num561 < num560; num561 = cs_add(num561, 1)) {
        int32_t x12;
        int32_t y10;
        int flag32;
        int32_t num562;

        if (num558 >= sim->statue_count)
            num558 = 0;
        x12 = (int32_t)sim->statue_list[num558].x;
        y10 = (int32_t)sim->statue_list[num558].y;
        flag32 = 0;
        num562 = 0;
        while (!flag32) {
            int32_t num563;
            int32_t num564;

            rc = next_range_or_throw(&sim->gen_rand, 20, cs_sub(max_x, 20),
                                     SITE_P59_X, &num563);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P59_Y,
                                     &num564);
            if (rc != TR_WG_OK)
                return rc;
            while (tr_worldgen_ocean_depths(sim, num563, num564)) {
                rc = next_range_or_throw(&sim->gen_rand, 20, cs_sub(max_x, 20),
                                         SITE_P59_OCEAN_X, &num563);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi,
                                         SITE_P59_OCEAN_Y, &num564);
                if (rc != TR_WG_OK)
                    return rc;
            }
            while (!tile_active(w, num563, num564)) {
                num564 = cs_add(num564, 1);
                if (num564 >= max_y)
                    break;
            }
            if (num564 < max_y) {
                num564 = cs_sub(num564, 1);
                if (num564 < 0)
                    return TR_WG_ERR_RANGE;
                if (!tile_shimmer_at(w, num563, num564)) {
                    rc = tr_worldgen_place_tile(sim, num563, num564,
                                                x12, true, true, -1, y10);
                    if (rc < 0)
                        return rc;
                }
                if (tile_active(w, num563, num564)
                    && (int32_t)w->tile_type[tr_tile_id(w, num563, num564)]
                           == x12) {
                    flag32 = 1;
                    if (statues_with_traps(num558)) {
                        rc = tr_worldgen_statues_place_statue_trap(sim, num563,
                                                                   num564);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    num558 = cs_add(num558, 1);
                } else {
                    num562 = cs_add(num562, 1);
                    if (num562 >= TR_P59_RETRY_LIM)
                        flag32 = 1;
                }
            }
        }
    }
    return TR_WG_OK;
}
