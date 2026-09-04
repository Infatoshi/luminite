/* Registered pass 91: WorldGen "Flowers" lambda, WorldGen.cs 12594-12701. */

#include "terraria/worldgen_pass_091_flowers.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_PLANTS = 3,
    TR_TILE_TALL_PLANTS = 73,
    TR_TILE_FALLEN_LOG = 488,
    TR_TILE_GRASS = 2,
    TR_TILE_STONE = 1,
    TR_TILE_CLAY = 40,
    TR_TILE_TREE = 5,
    TR_TILE_SMALL_PILE = 185,
    TR_TILE_LARGE_PILE = 186,
    TR_TILE_LARGE_PILE2 = 187,
    SITE_P91_X = 9100,
    SITE_P91_RAD_X = 9101,
    SITE_P91_RAD_Y = 9102,
    SITE_P91_RAD_X_REMIX = 9103,
    SITE_P91_RAD_Y_REMIX = 9104,
    SITE_P91_Y_REMIX = 9105,
    SITE_P91_STYLE = 9106,
    SITE_P91_FRAME = 9107,
    SITE_P91_TALL = 9108,
    SITE_P91_SLOPE = 9109
};

static const int32_t k_flower_styles[] = {
    21, 24, 27, 30, 33, 36, 39, 42
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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

static int32_t next_flower_style(tr_rng_stream_t *rng)
{
    int32_t idx;

    /* WorldGen.cs 12615 / 12660: NextFromList(21, 24, 27, 30, 33, 36, 39, 42). */
    idx = tr_rng_next_max(rng, 8, SITE_P91_STYLE);
    return k_flower_styles[idx];
}

static int is_stone_clay_or_ore(int32_t type)
{
    /* WorldGen.cs 12625 / 12670. */
    return type == TR_TILE_CLAY || type == TR_TILE_STONE
        || tr_tile_sets_ore(type);
}

static void clear_slope_half(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

/* WorldGen.cs 12616-12647 and 12661-12694: one style-centered flower patch. */
static int paint_flower_patch(tr_worldgen_sim_t *sim, int32_t cx, int32_t cy,
                              int32_t rad_x, int32_t rad_y, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t x;
    int32_t y;
    double left_cut = (double)max_x * 0.48;
    double right_cut = (double)max_x * 0.52;

    for (x = cs_sub(cx, rad_x); x < cs_add(cx, rad_x); x = cs_add(x, 1)) {
        for (y = cs_sub(cy, rad_y); y < cs_add(cy, rad_y); y = cs_add(y, 1)) {
            size_t id;
            int32_t type;
            int solid;
            int active;
            int rc;

            if (!tr_worldgen_tile_in_array(w, x, y))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, x, y);
            type = (int32_t)w->tile_type[id];
            if (type == TR_TILE_FALLEN_LOG)
                continue;
            solid = tr_worldgen_tile_solid(sim, type);
            if (solid < 0)
                return solid;
            if (solid)
                continue;

            active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
            if (type == TR_TILE_PLANTS) {
                /* WorldGen.cs 12619-12623 / 12664-12668. */
                w->state[id].frame_x = (int16_t)((style
                    + tr_rng_next_max(&sim->gen_rand, 3, SITE_P91_FRAME)) * 18);
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_P91_TALL) != 0)
                    w->tile_type[id] = (uint16_t)TR_TILE_TALL_PLANTS;
                continue;
            }

            /* WorldGen.cs 12624 / 12669. y+1 is read in the condition. */
            if (!tr_worldgen_tile_in_array(w, x, cs_add(y, 1)))
                return TR_WG_ERR_RANGE;
            {
                size_t id_dn = tr_tile_id(w, x, cs_add(y, 1));
                int32_t below_type = (int32_t)w->tile_type[id_dn];
                int below_ok;
                int occupant_ok;

                if (w->wall_type[id_dn] != 0)
                    continue;
                below_ok = (below_type == TR_TILE_GRASS)
                    || (is_stone_clay_or_ore(below_type) && !active);
                if (!below_ok)
                    continue;
                occupant_ok = !active
                    || type == TR_TILE_SMALL_PILE
                    || type == TR_TILE_LARGE_PILE
                    || type == TR_TILE_LARGE_PILE2
                    || (type == TR_TILE_TREE && (double)x < left_cut)
                    || (double)x > right_cut;
                if (!occupant_ok)
                    continue;

                /* WorldGen.cs 12625-12628 / 12670-12673. */
                if (is_stone_clay_or_ore(below_type)) {
                    w->tile_type[id_dn] = (uint16_t)TR_TILE_GRASS;
                    if (!tr_worldgen_tile_in_array(w, x, cs_add(y, 2)))
                        return TR_WG_ERR_RANGE;
                    {
                        size_t id_dn2 = tr_tile_id(w, x, cs_add(y, 2));
                        int32_t t2 = (int32_t)w->tile_type[id_dn2];

                        if (is_stone_clay_or_ore(t2))
                            w->tile_type[id_dn2] = (uint16_t)TR_TILE_GRASS;
                    }
                }

                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
                /* WorldGen.cs 12632-12635 / 12677-12680. */
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P91_SLOPE) == 0)
                    clear_slope_half(w, id_dn);

                rc = tr_worldgen_place_tile(sim, x, y, TR_TILE_PLANTS, false,
                                            false, -1, 0);
                if (rc < 0)
                    return rc;
                /* KillTile / PlaceTile may have moved the cell. */
                id = tr_tile_id(w, x, y);
                if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                    && w->tile_type[id] == (uint16_t)TR_TILE_PLANTS) {
                    w->state[id].frame_x = (int16_t)((style
                        + tr_rng_next_max(&sim->gen_rand, 3,
                                          SITE_P91_FRAME)) * 18);
                    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_P91_TALL) != 0)
                        w->tile_type[id] = (uint16_t)TR_TILE_TALL_PLANTS;
                }

                /* WorldGen.cs 12644-12645 / 12689-12690. */
                if (!tr_worldgen_tile_in_array(w, x, cs_add(y, 2)))
                    return TR_WG_ERR_RANGE;
                {
                    size_t id_dn2 = tr_tile_id(w, x, cs_add(y, 2));
                    int32_t t2 = (int32_t)w->tile_type[id_dn2];

                    if (is_stone_clay_or_ore(t2))
                        w->tile_type[id_dn2] = 0;
                }
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_091_flowers(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t x_lo;
    int32_t x_hi;
    int remix;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    x_lo = 100;
    x_hi = cs_sub(max_x, 100);
    if (x_lo >= x_hi)
        return TR_WG_ERR_INVAL;

    remix = sim->identity.remix ? 1 : 0;
    if (remix) {
        int32_t rock = tr_f64_to_i32(sim->main_rock_layer);
        int32_t y_hi;

        if (max_y < 350)
            return TR_WG_ERR_INVAL;
        y_hi = cs_sub(max_y, 350);
        if (rock == INT32_MIN || rock < 0 || rock > y_hi)
            return TR_WG_ERR_INVAL;
    } else {
        double y_lim = sim->main_world_surface - 1.0;

        if (!isfinite(y_lim) || y_lim > (double)max_y)
            return TR_WG_ERR_RANGE;
    }

    /* WorldGen.cs 12596: (int)((double)Main.maxTilesX * 0.004). */
    count = tr_f64_to_i32((double)max_x * 0.004);
    if (count < 0)
        return TR_WG_ERR_INVAL;
    if (remix) {
        if (count > (INT32_MAX / 6))
            return TR_WG_ERR_OVERFLOW;
        count *= 6;
    }

    rng = &sim->gen_rand;
    for (n = 0; n < count; n = cs_add(n, 1)) {
        int32_t num222;
        int32_t num223;
        int32_t num224;

        /* WorldGen.cs 12602-12604. */
        num222 = tr_rng_next_range(rng, x_lo, x_hi, SITE_P91_X);
        num223 = tr_rng_next_range(rng, 15, 30, SITE_P91_RAD_X);
        num224 = tr_rng_next_range(rng, 15, 30, SITE_P91_RAD_Y);

        if (remix) {
            int32_t num225;
            int32_t rock = tr_f64_to_i32(sim->main_rock_layer);
            int32_t style;

            num223 = tr_rng_next_range(rng, 15, 45, SITE_P91_RAD_X_REMIX);
            num224 = tr_rng_next_range(rng, 15, 45, SITE_P91_RAD_Y_REMIX);
            num225 = tr_rng_next_range(rng, rock, cs_sub(max_y, 350),
                                       SITE_P91_Y_REMIX);
            /* WorldGen.cs 12609-12613. */
            if (sim->log_x >= 0) {
                num222 = sim->log_x;
                num225 = sim->log_y;
                sim->log_x = -1;
            }
            if (num222 < 0 || num222 >= max_x || num225 < 0 || num225 >= max_y)
                return TR_WG_ERR_RANGE;
            style = next_flower_style(rng);
            rc = paint_flower_patch(sim, num222, num225, num223, num224, style);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            int32_t num229;
            double y_lim = sim->main_world_surface - (double)num224 - 1.0;

            if (!isfinite(y_lim))
                return TR_WG_ERR_RANGE;
            if (num222 < 0 || num222 >= max_x)
                return TR_WG_ERR_RANGE;
            /* WorldGen.cs 12652: for (num229 = num224; num229 < worldSurface - num224 - 1). */
            for (num229 = num224; (double)num229 < y_lim;
                 num229 = cs_add(num229, 1)) {
                size_t id;
                int32_t style;

                if (num229 < 0 || num229 >= max_y)
                    return TR_WG_ERR_RANGE;
                id = tr_tile_id(w, num222, num229);
                if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
                    continue;
                /* WorldGen.cs 12654-12658. */
                if (sim->log_x >= 0) {
                    num222 = sim->log_x;
                    num229 = sim->log_y;
                    sim->log_x = -1;
                    if (num222 < 0 || num222 >= max_x
                        || num229 < 0 || num229 >= max_y)
                        return TR_WG_ERR_RANGE;
                }
                style = next_flower_style(rng);
                rc = paint_flower_patch(sim, num222, num229, num223, num224,
                                        style);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
    }
    return TR_WG_OK;
}
