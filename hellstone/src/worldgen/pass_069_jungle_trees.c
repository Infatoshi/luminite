#include "terraria/worldgen_pass_069_jungle_trees.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/tile_query.h"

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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static inline bool active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static inline bool is_root_ground(const tr_world_t *w, size_t id)
{
    uint32_t bits = w->state[id].bits;
    uint16_t t;

    if ((bits & TR_STATE_ACTIVE) == 0 || (bits & TR_STATE_ACTUATED) != 0)
        return false;
    if ((bits & TR_STATE_HALF_BLOCK) != 0 || (bits & TR_STATE_SLOPE_MASK) != 0)
        return false;
    t = w->tile_type[id];
    return t == 2 || t == 23 || t == 60 || t == 109 || t == 147;
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

/* WorldGen.cs 18990-19379 GrowUndergroundTree */
int tr_worldgen_grow_underground_tree(tr_worldgen_sim_t *sim, int32_t i, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t num = 1;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int ok;
    bool flag;
    bool flag2;
    bool flag3;
    bool flag4;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    if (i < 1 || i >= w->width - 1 || y < 1 || y >= w->height - 1)
        return TR_WG_OK;

    id = tr_tile_id(w, i, y);
    if (w->tile_type[id] != 60 || !active_at(w, id)
        || (w->state[id].bits & TR_STATE_ACTUATED) != 0
        || (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0
        || (w->state[id].bits & TR_STATE_SLOPE_MASK) != 0)
        return TR_WG_OK;

    {
        size_t lid = tr_tile_id(w, cs_sub(i, 1), y);
        size_t rid = tr_tile_id(w, cs_add(i, 1), y);
        bool left_valid = active_at(w, lid) && w->tile_type[lid] == 60;
        bool right_valid = active_at(w, rid) && w->tile_type[rid] == 60;
        if (!left_valid && !right_valid)
            return TR_WG_OK;
    }

    num2 = tr_rng_next_range(&sim->gen_rand, 5, 15, 0);
    num3 = cs_add(num2, 2);
    if (w->tile_type[id] == 60)
        num3 = cs_add(num3, 5);

    rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, num), cs_add(i, num),
                                      cs_sub(y, num3), cs_sub(y, 1), 20, &ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!ok)
        return TR_WG_OK;

    flag = false;
    flag2 = false;
    for (int32_t j = cs_sub(y, num2); j < y; j = cs_add(j, 1)) {
        size_t jid = tr_tile_id(w, i, j);
        set_frame_number(w, jid, tr_rng_next_max(&sim->gen_rand, 3, 0));
        w->state[jid].bits |= TR_STATE_ACTIVE;
        w->tile_type[jid] = 5;
        num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
        num5 = tr_rng_next_max(&sim->gen_rand, 10, 0);
        if (j == cs_sub(y, 1) || j == cs_sub(y, num2))
            num5 = 0;

        while (((num5 == 5 || num5 == 7) && flag)
               || ((num5 == 6 || num5 == 7) && flag2)) {
            num5 = tr_rng_next_max(&sim->gen_rand, 10, 0);
        }

        flag = false;
        flag2 = false;
        if (num5 == 5 || num5 == 7)
            flag = true;
        if (num5 == 6 || num5 == 7)
            flag2 = true;

        switch (num5) {
        case 1:
            if (num4 == 0) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 66;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 88;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 110;
            }
            break;
        case 2:
            if (num4 == 0) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 0;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 22;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 44;
            }
            break;
        case 3:
            if (num4 == 0) {
                w->state[jid].frame_x = 44;
                w->state[jid].frame_y = 66;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 44;
                w->state[jid].frame_y = 88;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 44;
                w->state[jid].frame_y = 110;
            }
            break;
        case 4:
            if (num4 == 0) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 66;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 88;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 22;
                w->state[jid].frame_y = 110;
            }
            break;
        case 5:
            if (num4 == 0) {
                w->state[jid].frame_x = 88;
                w->state[jid].frame_y = 0;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 88;
                w->state[jid].frame_y = 22;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 88;
                w->state[jid].frame_y = 44;
            }
            break;
        case 6:
            if (num4 == 0) {
                w->state[jid].frame_x = 66;
                w->state[jid].frame_y = 66;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 66;
                w->state[jid].frame_y = 88;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 66;
                w->state[jid].frame_y = 110;
            }
            break;
        case 7:
            if (num4 == 0) {
                w->state[jid].frame_x = 110;
                w->state[jid].frame_y = 66;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 110;
                w->state[jid].frame_y = 88;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 110;
                w->state[jid].frame_y = 110;
            }
            break;
        default:
            if (num4 == 0) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 0;
            } else if (num4 == 1) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 22;
            } else if (num4 == 2) {
                w->state[jid].frame_x = 0;
                w->state[jid].frame_y = 44;
            }
            break;
        }

        if (num5 == 5 || num5 == 7) {
            size_t lid = tr_tile_id(w, cs_sub(i, 1), j);
            w->state[lid].bits |= TR_STATE_ACTIVE;
            w->tile_type[lid] = 5;
            num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
            if (tr_rng_next_max(&sim->gen_rand, 3, 0) < 2) {
                if (num4 == 0) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 198;
                } else if (num4 == 1) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 220;
                } else if (num4 == 2) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 242;
                }
            } else {
                if (num4 == 0) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 0;
                } else if (num4 == 1) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 22;
                } else if (num4 == 2) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 44;
                }
            }
        }

        if (num5 == 6 || num5 == 7) {
            size_t rid = tr_tile_id(w, cs_add(i, 1), j);
            w->state[rid].bits |= TR_STATE_ACTIVE;
            w->tile_type[rid] = 5;
            num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
            if (tr_rng_next_max(&sim->gen_rand, 3, 0) < 2) {
                if (num4 == 0) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 198;
                } else if (num4 == 1) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 220;
                } else if (num4 == 2) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 242;
                }
            } else {
                if (num4 == 0) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 66;
                } else if (num4 == 1) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 88;
                } else if (num4 == 2) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 110;
                }
            }
        }
    }

    num6 = tr_rng_next_max(&sim->gen_rand, 3, 0);
    flag3 = is_root_ground(w, tr_tile_id(w, cs_sub(i, 1), y));
    flag4 = is_root_ground(w, tr_tile_id(w, cs_add(i, 1), y));

    if (!flag3) {
        if (num6 == 0)
            num6 = 2;
        if (num6 == 1)
            num6 = 3;
    }
    if (!flag4) {
        if (num6 == 0)
            num6 = 1;
        if (num6 == 2)
            num6 = 3;
    }
    if (flag3 && !flag4)
        num6 = 2;
    if (flag4 && !flag3)
        num6 = 1;

    if (num6 == 0 || num6 == 1) {
        size_t rid = tr_tile_id(w, cs_add(i, 1), cs_sub(y, 1));
        w->state[rid].bits |= TR_STATE_ACTIVE;
        w->tile_type[rid] = 5;
        num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
        if (num4 == 0) {
            w->state[rid].frame_x = 22;
            w->state[rid].frame_y = 132;
        } else if (num4 == 1) {
            w->state[rid].frame_x = 22;
            w->state[rid].frame_y = 154;
        } else if (num4 == 2) {
            w->state[rid].frame_x = 22;
            w->state[rid].frame_y = 176;
        }
    }

    if (num6 == 0 || num6 == 2) {
        size_t lid = tr_tile_id(w, cs_sub(i, 1), cs_sub(y, 1));
        w->state[lid].bits |= TR_STATE_ACTIVE;
        w->tile_type[lid] = 5;
        num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
        if (num4 == 0) {
            w->state[lid].frame_x = 44;
            w->state[lid].frame_y = 132;
        } else if (num4 == 1) {
            w->state[lid].frame_x = 44;
            w->state[lid].frame_y = 154;
        } else if (num4 == 2) {
            w->state[lid].frame_x = 44;
            w->state[lid].frame_y = 176;
        }
    }

    num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
    {
        size_t mid = tr_tile_id(w, i, cs_sub(y, 1));
        switch (num6) {
        case 0:
            if (num4 == 0) {
                w->state[mid].frame_x = 88;
                w->state[mid].frame_y = 132;
            } else if (num4 == 1) {
                w->state[mid].frame_x = 88;
                w->state[mid].frame_y = 154;
            } else if (num4 == 2) {
                w->state[mid].frame_x = 88;
                w->state[mid].frame_y = 176;
            }
            break;
        case 1:
            if (num4 == 0) {
                w->state[mid].frame_x = 0;
                w->state[mid].frame_y = 132;
            } else if (num4 == 1) {
                w->state[mid].frame_x = 0;
                w->state[mid].frame_y = 154;
            } else if (num4 == 2) {
                w->state[mid].frame_x = 0;
                w->state[mid].frame_y = 176;
            }
            break;
        case 2:
            if (num4 == 0) {
                w->state[mid].frame_x = 66;
                w->state[mid].frame_y = 132;
            } else if (num4 == 1) {
                w->state[mid].frame_x = 66;
                w->state[mid].frame_y = 154;
            } else if (num4 == 2) {
                w->state[mid].frame_x = 66;
                w->state[mid].frame_y = 176;
            }
            break;
        }
    }

    {
        size_t tid = tr_tile_id(w, i, cs_sub(y, num2));
        if (tr_rng_next_max(&sim->gen_rand, 8, 0) != 0) {
            num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
            if (num4 == 0) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 198;
            } else if (num4 == 1) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 220;
            } else if (num4 == 2) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 242;
            }
        } else {
            num4 = tr_rng_next_max(&sim->gen_rand, 3, 0);
            if (num4 == 0) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 198;
            } else if (num4 == 1) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 220;
            } else if (num4 == 2) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 242;
            }
        }
    }

    return tr_worldgen_range_frame(sim, cs_sub(i, 2),
                                   cs_sub(cs_sub(y, num2), 1),
                                   cs_add(i, 2), cs_add(y, 1));
}

/* WorldGen.cs 10851-10860 pass 69 "Jungle Trees" */
int tr_worldgen_pass_069_jungle_trees(tr_worldgen_sim_t *sim)
{
    int32_t max_x;
    int32_t max_y;
    int32_t y_lo;
    int32_t y_hi;
    int32_t num461;
    int32_t num462;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;

    rc = conv_i32(sim->main_world_surface, &y_lo);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 10855: (int)Main.worldSurface - 1 */
    y_lo = cs_sub(y_lo, 1);
    /* WorldGen.cs 10855: Main.maxTilesY - 350 */
    y_hi = cs_sub(max_y, 350);

    for (num461 = 0; num461 < max_x; num461 = cs_add(num461, 1)) {
        for (num462 = y_lo; num462 < y_hi; num462 = cs_add(num462, 1)) {
            /* WorldGen.cs 10856: Next(10)==0 || drunkWorldGen. Next(10) is
             * always drawn. */
            if (tr_rng_next_max(&sim->gen_rand, 10, 0) == 0
                || sim->identity.drunk) {
                rc = tr_worldgen_grow_underground_tree(sim, num461, num462);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    return TR_WG_OK;
}
