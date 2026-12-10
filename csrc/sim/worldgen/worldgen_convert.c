/* WorldGen.Convert. WorldGen.cs 39908-40604.
 * TryKillingTreesAboveIfTheyWouldBecomeInvalid 39834-39873. */

#include "terraria/worldgen_convert.h"

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_CONVERT_PALM = 323,
    TR_CONVERT_MUSHROOM_STEM = 72,
    SITE_CONVERT_W10 = 40458u,
    SITE_CONVERT_W3 = 40507u,
    TR_BIOME_CONVERSION_COUNT = 10
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_or_throw(const tr_world_t *w, int32_t x, int32_t y,
                            size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int convert_kill_tile(tr_worldgen_sim_t *sim, int32_t k, int32_t l)
{
    int rc;

    /* Convert's KillTile(k, l) (WorldGen.cs 46207): full KillTile with drops
     * outside worldgen, the basic path while gen. */
    rc = tr_worldgen_kill_tile(sim, k, l);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int try_killing_trees_above(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                   int32_t new_floor)
{
    /* WorldGen.TryKillingTreesAboveIfTheyWouldBecomeInvalid WorldGen.cs 39842-39881. */
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int flag;
    int rc;

    if (new_floor < 0)
        return TR_WG_OK;
    if (!tr_worldgen_in_world_sim(sim, i, j, 2))
        return TR_WG_OK;
    rc = tile_id_or_throw(w, i, cs_sub(j, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    if (!tr_tile_sets_is_atree_trunk(type) && type != TR_CONVERT_PALM)
        return TR_WG_OK;
    flag = 1;
    switch (type) {
    case TR_CONVERT_MUSHROOM_STEM:
        flag = (new_floor == 70);
        break;
    case TR_CONVERT_PALM:
        flag = tr_tile_sets_conversion_sand(new_floor);
        break;
    default:
        flag = tr_tile_sets_conversion_grass(new_floor)
            || tr_tile_sets_conversion_jungle_grass(new_floor)
            || tr_tile_sets_conversion_snow(new_floor);
        break;
    }
    if (flag) {
        /* GrowTreeSettings.Profiles.TryGetFromTreeId WorldGen.cs 664-701, then
         * the profile's GroundTest. */
        switch (type) {
        case 583:
        case 584:
        case 585:
        case 586:
        case 587:
        case 588:
        case 589:
            flag = tr_worldgen_gem_tree_ground_test(new_floor);
            break;
        case 596:
        case 616:
            flag = tr_worldgen_vanity_tree_ground_test(new_floor);
            break;
        case 634:
            flag = tr_worldgen_ash_tree_ground_test(new_floor);
            break;
        default:
            break;
        }
    }
    if (!flag)
        return convert_kill_tile(sim, i, cs_sub(j, 1));
    return TR_WG_OK;
}

static int set_wall_and_frame(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                              size_t id, uint16_t wall)
{
    sim->world->wall_type[id] = wall;
    return tr_worldgen_square_wall_frame(sim, k, l, true);
}

static int set_type_and_frame(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                              size_t id, uint16_t type)
{
    sim->world->tile_type[id] = type;
    return tr_worldgen_square_tile_frame(sim, k, l, 1);
}

static int convert_type_and_frame(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                                  size_t id, int32_t new_type, int kill_trees)
{
    int rc;

    if (kill_trees) {
        rc = try_killing_trees_above(sim, k, l, new_type);
        if (rc != TR_WG_OK)
            return rc;
    }
    return set_type_and_frame(sim, k, l, id, (uint16_t)new_type);
}

static int convert_purity_cell(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                               size_t id, int32_t type, int32_t wall,
                               int convert_wall, int convert_tile)
{
    /* WorldGen.cs 40453-40589. */
    tr_world_t *w = sim->world;
    int rc;

    if (!convert_wall)
        goto skip_wall;
    if (w->wall_type[id] == 69 || w->wall_type[id] == 70
        || w->wall_type[id] == 81) {
        if ((double)l < sim->main_world_surface) {
            if (tr_rng_next_max(&sim->gen_rand, 10, SITE_CONVERT_W10) == 0)
                w->wall_type[id] = 65;
            else
                w->wall_type[id] = 63;
        } else {
            w->wall_type[id] = 64;
        }
        rc = tr_worldgen_square_wall_frame(sim, k, l, true);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall != 1 && wall != 262
               && wall != 274 && wall != 61 && wall != 185) {
        rc = set_wall_and_frame(sim, k, l, id, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall == 262) {
        rc = set_wall_and_frame(sim, k, l, id, 61);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall == 274) {
        rc = set_wall_and_frame(sim, k, l, id, 185);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (tr_wall_sets_conversion_new_wall1(wall) && wall != 212) {
        rc = set_wall_and_frame(sim, k, l, id, 212);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 213) {
        rc = set_wall_and_frame(sim, k, l, id, 213);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 214) {
        rc = set_wall_and_frame(sim, k, l, id, 214);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 215) {
        rc = set_wall_and_frame(sim, k, l, id, 215);
        if (rc != TR_WG_OK)
            return rc;
    } else if (w->wall_type[id] == 80) {
        int32_t roll_a;
        int first;

        roll_a = tr_rng_next_max(&sim->gen_rand, 3, SITE_CONVERT_W3);
        first = ((double)l < sim->main_world_surface + 4.0 + (double)roll_a);
        if (!first) {
            int32_t roll_b = tr_rng_next_max(&sim->gen_rand, 3, SITE_CONVERT_W3);
            first = ((double)l
                     > ((double)sim->identity.max_tiles_y
                        + sim->main_rock_layer)
                           / 2.0
                         - 3.0 + (double)roll_b);
        }
        if (first)
            w->wall_type[id] = 15;
        else
            w->wall_type[id] = 64;
        rc = tr_worldgen_square_wall_frame(sim, k, l, true);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_hardened_sand(wall) && wall != 216) {
        rc = set_wall_and_frame(sim, k, l, id, 216);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 187) {
        rc = set_wall_and_frame(sim, k, l, id, 187);
        if (rc != TR_WG_OK)
            return rc;
    }
skip_wall:
    if (!convert_tile)
        return TR_WG_OK;
    if (w->tile_type[id] == 492) {
        return convert_type_and_frame(sim, k, l, id, 477, 1);
    }
    if (tr_tile_sets_conversion_jungle_grass(type) && type != 60)
        return convert_type_and_frame(sim, k, l, id, 60, 1);
    if (tr_tile_sets_conversion_grass(type) && type != 2 && type != 477)
        return convert_type_and_frame(sim, k, l, id, 2, 1);
    if (tr_tile_sets_conversion_stone(type) && type != 1)
        return convert_type_and_frame(sim, k, l, id, 1, 1);
    if (tr_tile_sets_conversion_sand(type) && type != 53)
        return convert_type_and_frame(sim, k, l, id, 53, 1);
    if (tr_tile_sets_conversion_hardened_sand(type) && type != 397)
        return convert_type_and_frame(sim, k, l, id, 397, 0);
    if (tr_tile_sets_conversion_sandstone(type) && type != 396)
        return convert_type_and_frame(sim, k, l, id, 396, 0);
    if (tr_tile_sets_conversion_ice(type) && type != 161)
        return convert_type_and_frame(sim, k, l, id, 161, 1);
    if (tr_tile_sets_conversion_mushroom_grass(type))
        return convert_type_and_frame(sim, k, l, id, 60, 1);
    if (w->tile_type[id] == 32 || w->tile_type[id] == 352)
        return convert_kill_tile(sim, k, l);
    return TR_WG_OK;
}

static int convert_corruption_cell(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                                   size_t id, int32_t type, int32_t wall,
                                   int convert_wall, int convert_tile)
{
    /* WorldGen.cs 40135-40240. */
    int rc;

    if (!convert_wall)
        goto skip_wall;
    if (tr_wall_sets_conversion_grass(wall) && wall != 69) {
        rc = set_wall_and_frame(sim, k, l, id, 69);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall != 3) {
        rc = set_wall_and_frame(sim, k, l, id, 3);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_hardened_sand(wall) && wall != 217) {
        rc = set_wall_and_frame(sim, k, l, id, 217);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 220) {
        rc = set_wall_and_frame(sim, k, l, id, 220);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall1(wall) && wall != 188) {
        rc = set_wall_and_frame(sim, k, l, id, 188);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 189) {
        rc = set_wall_and_frame(sim, k, l, id, 189);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 190) {
        rc = set_wall_and_frame(sim, k, l, id, 190);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 191) {
        rc = set_wall_and_frame(sim, k, l, id, 191);
        if (rc != TR_WG_OK)
            return rc;
    }
skip_wall:
    if (!convert_tile)
        return TR_WG_OK;
    if ((tr_worldgen_tbl_moss(type) || tr_tile_sets_conversion_stone(type))
        && type != 25)
        return convert_type_and_frame(sim, k, l, id, 25, 1);
    if (tr_tile_sets_conversion_jungle_grass(type) && type != 661)
        return convert_type_and_frame(sim, k, l, id, 661, 1);
    if (tr_tile_sets_conversion_grass(type) && type != 23)
        return convert_type_and_frame(sim, k, l, id, 23, 1);
    if (tr_tile_sets_conversion_ice(type) && type != 163)
        return convert_type_and_frame(sim, k, l, id, 163, 1);
    if (tr_tile_sets_conversion_sand(type) && type != 112)
        return convert_type_and_frame(sim, k, l, id, 112, 1);
    if (tr_tile_sets_conversion_hardened_sand(type) && type != 398)
        return convert_type_and_frame(sim, k, l, id, 398, 0);
    if (tr_tile_sets_conversion_sandstone(type) && type != 400)
        return convert_type_and_frame(sim, k, l, id, 400, 0);
    if (tr_tile_sets_conversion_thorn(type) && type != 32)
        return convert_type_and_frame(sim, k, l, id, 32, 0);
    return TR_WG_OK;
}

static int convert_hallow_cell(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                               size_t id, int32_t type, int32_t wall,
                               int convert_wall, int convert_tile)
{
    /* WorldGen.cs 40027-40133. */
    tr_world_t *w = sim->world;
    int rc;

    if (!convert_wall)
        goto skip_wall;
    if (tr_wall_sets_conversion_grass(wall) && wall != 70) {
        rc = set_wall_and_frame(sim, k, l, id, 70);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall != 28) {
        rc = set_wall_and_frame(sim, k, l, id, 28);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_hardened_sand(wall) && wall != 219) {
        rc = set_wall_and_frame(sim, k, l, id, 219);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 222) {
        rc = set_wall_and_frame(sim, k, l, id, 222);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall1(wall) && wall != 200) {
        rc = set_wall_and_frame(sim, k, l, id, 200);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 201) {
        rc = set_wall_and_frame(sim, k, l, id, 201);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 202) {
        rc = set_wall_and_frame(sim, k, l, id, 202);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 203) {
        rc = set_wall_and_frame(sim, k, l, id, 203);
        if (rc != TR_WG_OK)
            return rc;
    }
skip_wall:
    if (!convert_tile)
        return TR_WG_OK;
    if ((tr_worldgen_tbl_moss(type) || tr_tile_sets_conversion_stone(type))
        && type != 117) {
        rc = convert_type_and_frame(sim, k, l, id, 117, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_golf_grass(type) && type != 492) {
        rc = convert_type_and_frame(sim, k, l, id, 492, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_grass(type) && type != 109
               && type != 492) {
        rc = convert_type_and_frame(sim, k, l, id, 109, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_ice(type) && type != 164) {
        rc = convert_type_and_frame(sim, k, l, id, 164, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_sand(type) && type != 116) {
        rc = convert_type_and_frame(sim, k, l, id, 116, 1);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_hardened_sand(type) && type != 402) {
        rc = convert_type_and_frame(sim, k, l, id, 402, 0);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_sandstone(type) && type != 403) {
        rc = convert_type_and_frame(sim, k, l, id, 403, 0);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_tile_sets_conversion_thorn(type)) {
        rc = convert_kill_tile(sim, k, l);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (type == 59) {
        size_t n0, n1, n2, n3;

        rc = tile_id_or_throw(w, cs_sub(k, 1), l, &n0);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_or_throw(w, cs_add(k, 1), l, &n1);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_or_throw(w, k, cs_sub(l, 1), &n2);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_or_throw(w, k, cs_add(l, 1), &n3);
        if (rc != TR_WG_OK)
            return rc;
        if (w->tile_type[n0] == 109 || w->tile_type[n1] == 109
            || w->tile_type[n2] == 109 || w->tile_type[n3] == 109)
            return convert_type_and_frame(sim, k, l, id, 0, 0);
    }
    return TR_WG_OK;
}

static int convert_mushroom_cell(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                                 size_t id, int32_t type, int32_t wall,
                                 int convert_wall, int convert_tile)
{
    /* WorldGen.cs 40242-40269. */
    int rc;

    (void)wall;
    if (!convert_wall)
        goto skip_wall;
    if (tr_wall_sets_can_be_converted_to_glowing_mushroom(wall)) {
        rc = set_wall_and_frame(sim, k, l, id, 80);
        if (rc != TR_WG_OK)
            return rc;
    }
skip_wall:
    if (!convert_tile)
        return TR_WG_OK;
    if (sim->world->tile_type[id] == 60)
        return convert_type_and_frame(sim, k, l, id, 70, 1);
    if (tr_tile_sets_conversion_thorn(type))
        return convert_kill_tile(sim, k, l);
    return TR_WG_OK;
}

/* WorldGen.BlockBelowMakesSandConvertIntoHardenedSand WorldGen.cs 64884-64899. */
static int block_below_hardens_sand(const tr_world_t *w, int32_t i, int32_t j, int32_t max_y)
{
    size_t id;
    uint32_t bits;
    if (j >= max_y - 1 || !in_array(w, i, j + 1))
        return 0;
    id = tr_tile_id(w, i, j + 1);
    bits = w->state[id].bits;
    if (!((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED)))
        return 1;
    return !tr_worldgen_tbl_solid((int32_t)w->tile_type[id]);
}

/* WorldGen.TileIsExposedToAir WorldGen.cs 39826-39840. */
static int tile_exposed_to_air(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t i, j;
    if (x < 2 || y < 2 || x >= w->width - 2 || y >= w->height - 2)
        return 0;
    for (i = x - 1; i <= x + 1; i++)
        for (j = y - 1; j <= y + 1; j++) {
            size_t id = tr_tile_id(w, i, j);
            int32_t t = (int32_t)w->tile_type[id];
            if (!active_at(w, id) || !tr_worldgen_tbl_solid(t) || tr_tile_sets_platforms(t))
                return 1;
        }
    return 0;
}

static int conv_stoneish_wall(int32_t wall)
{
    return tr_wall_sets_conversion_stone(wall) || tr_wall_sets_conversion_new_wall1(wall)
        || tr_wall_sets_conversion_new_wall2(wall) || tr_wall_sets_conversion_new_wall3(wall)
        || tr_wall_sets_conversion_new_wall4(wall) || tr_wall_sets_conversion_ice(wall)
        || tr_wall_sets_conversion_sandstone(wall);
}

static int conv_soilish_wall(int32_t wall)
{
    return tr_wall_sets_conversion_hardened_sand(wall) || tr_wall_sets_conversion_dirt(wall)
        || tr_wall_sets_conversion_snow(wall);
}

/* Convert type 5 (Sand) WorldGen.cs 40279-40331, 6 (Snow) 40333-40376 and
 * 7 (Dirt) 40378-40456. */
static int convert_sand_snow_dirt_cell(tr_worldgen_sim_t *sim, int32_t ct, int32_t k, int32_t l,
                                       size_t id, int32_t type, int32_t wall,
                                       int convert_wall, int convert_tile)
{
    tr_world_t *w = sim->world;
    int rc = TR_WG_OK;

    if (convert_wall) {
        if (ct == 5) {
            if (conv_stoneish_wall(wall) && wall != 187)
                rc = set_wall_and_frame(sim, k, l, id, 187);
            else if (conv_soilish_wall(wall) && wall != 216)
                rc = set_wall_and_frame(sim, k, l, id, 216);
        } else if (ct == 6) {
            if (conv_stoneish_wall(wall) && wall != 71)
                rc = set_wall_and_frame(sim, k, l, id, 71);
            else if (conv_soilish_wall(wall) && wall != 40)
                rc = set_wall_and_frame(sim, k, l, id, 40);
        } else {
            if ((tr_wall_sets_conversion_stone(wall) || tr_wall_sets_conversion_ice(wall)
                 || tr_wall_sets_conversion_sandstone(wall)) && wall != 1)
                rc = set_wall_and_frame(sim, k, l, id, 1);
            else if (conv_soilish_wall(wall) && wall != 2)
                rc = set_wall_and_frame(sim, k, l, id, 2);
            else if (tr_wall_sets_conversion_new_wall1(wall) && wall != 196)
                rc = set_wall_and_frame(sim, k, l, id, 196);
            else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 197)
                rc = set_wall_and_frame(sim, k, l, id, 197);
            else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 198)
                rc = set_wall_and_frame(sim, k, l, id, 198);
            else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 199)
                rc = set_wall_and_frame(sim, k, l, id, 199);
        }
        if (rc != TR_WG_OK)
            return rc;
    }
    if (!convert_tile)
        return TR_WG_OK;
    if (ct == 5) {
        if ((tr_tile_sets_conversion_grass(type) || tr_tile_sets_conversion_sand(type)
             || tr_tile_sets_conversion_snow(type) || tr_tile_sets_conversion_dirt(type))
            && type != 53)
            return convert_type_and_frame(sim, k, l, id,
                                          block_below_hardens_sand(w, k, l, sim->identity.max_tiles_y)
                                              ? 397 : 53, 1);
        if (tr_tile_sets_conversion_hardened_sand(type) && type != 397)
            return convert_type_and_frame(sim, k, l, id, 397, 0);
        if ((tr_tile_sets_main_tile_moss(type) || tr_tile_sets_conversion_stone(type)
             || tr_tile_sets_conversion_ice(type) || tr_tile_sets_conversion_sandstone(type))
            && type != 396)
            return convert_type_and_frame(sim, k, l, id, 396, 1);
    } else if (ct == 6) {
        if ((tr_tile_sets_conversion_grass(type) || tr_tile_sets_conversion_sand(type)
             || tr_tile_sets_conversion_hardened_sand(type) || tr_tile_sets_conversion_snow(type)
             || tr_tile_sets_conversion_dirt(type)) && type != 147)
            return convert_type_and_frame(sim, k, l, id, 147, 1);
        if ((tr_tile_sets_main_tile_moss(type) || tr_tile_sets_conversion_stone(type)
             || tr_tile_sets_conversion_ice(type) || tr_tile_sets_conversion_sandstone(type))
            && type != 161)
            return convert_type_and_frame(sim, k, l, id, 161, 1);
    } else {
        if ((tr_tile_sets_conversion_stone(type) || tr_tile_sets_conversion_ice(type)
             || tr_tile_sets_conversion_sandstone(type)) && type != 1)
            return convert_type_and_frame(sim, k, l, id, 1, 1);
        if (tr_tile_sets_conversion_golf_grass(type) && type != 477)
            return convert_type_and_frame(sim, k, l, id, 477, 1);
        if (tr_tile_sets_conversion_grass(type) && type != 2 && type != 477)
            return convert_type_and_frame(sim, k, l, id, 2, 1);
        if ((tr_tile_sets_conversion_sand(type) || tr_tile_sets_conversion_hardened_sand(type)
             || tr_tile_sets_conversion_snow(type) || tr_tile_sets_conversion_dirt(type))
            && type != 0)
            return convert_type_and_frame(sim, k, l, id, tile_exposed_to_air(w, k, l) ? 2 : 0, 1);
    }
    if (tr_tile_sets_conversion_thorn(type) && type != 69)
        return convert_kill_tile(sim, k, l);
    return TR_WG_OK;
}

static int convert_crimson_cell(tr_worldgen_sim_t *sim, int32_t k, int32_t l,
                                size_t id, int32_t type, int32_t wall,
                                int convert_wall, int convert_tile)
{
    /* WorldGen.cs 39926-40024. */
    int rc;

    if (!convert_wall)
        goto skip_wall;
    if (tr_wall_sets_conversion_grass(wall) && wall != 81) {
        rc = set_wall_and_frame(sim, k, l, id, 81);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_stone(wall) && wall != 83) {
        rc = set_wall_and_frame(sim, k, l, id, 83);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_hardened_sand(wall) && wall != 218) {
        rc = set_wall_and_frame(sim, k, l, id, 218);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_sandstone(wall) && wall != 221) {
        rc = set_wall_and_frame(sim, k, l, id, 221);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall1(wall) && wall != 192) {
        rc = set_wall_and_frame(sim, k, l, id, 192);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall2(wall) && wall != 193) {
        rc = set_wall_and_frame(sim, k, l, id, 193);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall3(wall) && wall != 194) {
        rc = set_wall_and_frame(sim, k, l, id, 194);
        if (rc != TR_WG_OK)
            return rc;
    } else if (tr_wall_sets_conversion_new_wall4(wall) && wall != 195) {
        rc = set_wall_and_frame(sim, k, l, id, 195);
        if (rc != TR_WG_OK)
            return rc;
    }
skip_wall:
    if (!convert_tile)
        return TR_WG_OK;
    if ((tr_worldgen_tbl_moss(type) || tr_tile_sets_conversion_stone(type))
        && type != 203)
        return convert_type_and_frame(sim, k, l, id, 203, 1);
    if (tr_tile_sets_conversion_jungle_grass(type) && type != 662)
        return convert_type_and_frame(sim, k, l, id, 662, 1);
    if (tr_tile_sets_conversion_grass(type) && type != 199)
        return convert_type_and_frame(sim, k, l, id, 199, 1);
    if (tr_tile_sets_conversion_ice(type) && type != 200)
        return convert_type_and_frame(sim, k, l, id, 200, 1);
    if (tr_tile_sets_conversion_sand(type) && type != 234)
        return convert_type_and_frame(sim, k, l, id, 234, 1);
    if (tr_tile_sets_conversion_hardened_sand(type) && type != 399)
        return convert_type_and_frame(sim, k, l, id, 399, 0);
    if (tr_tile_sets_conversion_sandstone(type) && type != 401)
        return convert_type_and_frame(sim, k, l, id, 401, 0);
    if (tr_tile_sets_conversion_thorn(type) && type != 352)
        return convert_type_and_frame(sim, k, l, id, 352, 0);
    return TR_WG_OK;
}

/* WallLoader.InitializeConversionFallbacks / TryGetConversionFallback.
 * WallLoader.cs 340-436, 474-478. */
static int32_t wall_conversion_fallback(int32_t wall_type, int32_t ct)
{
    if (ct < 0 || ct >= TR_BIOME_CONVERSION_COUNT)
        return -1;
    switch (wall_type) {
    /* GrassUnsafe (63) */
    case 64: case 65: case 66: case 67: case 68:
        return ct == 0 ? -1 : 63;
    case 69: case 264:
        return ct == 1 ? -1 : 63;
    case 70: case 265:
        return ct == 2 ? -1 : 63;
    case 81: case 268:
        return ct == 4 ? -1 : 63;
    /* Stone (1) */
    case 61: case 185: case 262: case 274:
        return ct == 0 ? -1 : 1;
    case 3: case 246:
        return ct == 1 ? -1 : 1;
    case 28: case 248:
        return ct == 2 ? -1 : 1;
    case 83: case 269:
        return ct == 4 ? -1 : 1;
    /* DirtUnsafe (2), SnowWallUnsafe (40), IceUnsafe (71) */
    case 16:
        return ct == 0 ? -1 : 2;
    case 249:
        return ct == 0 ? -1 : 40;
    case 266:
        return ct == 0 ? -1 : 71;
    /* Sandstone (187) */
    case 275:
        return ct == 0 ? -1 : 187;
    case 220: case 308:
        return ct == 1 ? -1 : 187;
    case 222: case 310:
        return ct == 2 ? -1 : 187;
    case 221: case 309:
        return ct == 4 ? -1 : 187;
    /* HardenedSand (216) */
    case 304:
        return ct == 0 ? -1 : 216;
    case 217: case 305:
        return ct == 1 ? -1 : 216;
    case 219: case 307:
        return ct == 2 ? -1 : 216;
    case 218: case 306:
        return ct == 4 ? -1 : 216;
    /* RocksUnsafe1 (212) */
    case 204: case 292: case 300:
        return ct == 0 ? -1 : 212;
    case 188: case 276:
        return ct == 1 ? -1 : 212;
    case 200: case 288:
        return ct == 2 ? -1 : 212;
    case 192: case 280:
        return ct == 4 ? -1 : 212;
    /* RocksUnsafe2 (213) */
    case 205: case 293: case 301:
        return ct == 0 ? -1 : 213;
    case 189: case 277:
        return ct == 1 ? -1 : 213;
    case 201: case 289:
        return ct == 2 ? -1 : 213;
    case 193: case 281:
        return ct == 4 ? -1 : 213;
    /* RocksUnsafe3 (214) */
    case 206: case 294: case 302:
        return ct == 0 ? -1 : 214;
    case 190: case 278:
        return ct == 1 ? -1 : 214;
    case 202: case 290:
        return ct == 2 ? -1 : 214;
    case 194: case 282:
        return ct == 4 ? -1 : 214;
    /* RocksUnsafe4 (215) */
    case 207: case 295: case 303:
        return ct == 0 ? -1 : 215;
    case 191: case 279:
        return ct == 1 ? -1 : 215;
    case 203: case 291:
        return ct == 2 ? -1 : 215;
    case 195: case 283:
        return ct == 4 ? -1 : 215;
    default:
        return -1;
    }
}

/* TileLoader.InitializeConversionFallbacks / TryGetConversionFallback.
 * TileLoader.cs 776-807, 852-859. */
static int32_t tile_conversion_fallback(int32_t tile_type, int32_t ct)
{
    if (ct < 0 || ct >= TR_BIOME_CONVERSION_COUNT)
        return -1;
    switch (tile_type) {
    /* Stone (1) */
    case 25:  return ct == 1 ? -1 : 1;
    case 203: return ct == 4 ? -1 : 1;
    case 117: return ct == 2 ? -1 : 1;
    /* Grass (2) */
    case 23:  return ct == 1 ? -1 : 2;
    case 199: return ct == 4 ? -1 : 2;
    case 109: return ct == 2 ? -1 : 2;
    /* GolfGrass (477) -> Grass (2) */
    case 492: return ct == 2 ? -1 : 477;
    case 477: return (ct == 0 || ct == 8 || ct == 7) ? -1 : 2;
    /* JungleGrass (60) */
    case 661: return (ct == 1 || ct == 3) ? -1 : 60;
    case 662: return (ct == 4 || ct == 3) ? -1 : 60;
    /* IceBlock (161) */
    case 163: return ct == 1 ? -1 : 161;
    case 200: return ct == 4 ? -1 : 161;
    case 164: return ct == 2 ? -1 : 161;
    /* Sand (53) */
    case 112: return ct == 1 ? -1 : 53;
    case 234: return ct == 4 ? -1 : 53;
    case 116: return ct == 2 ? -1 : 53;
    /* HardenedSand (397) */
    case 398: return ct == 1 ? -1 : 397;
    case 399: return ct == 4 ? -1 : 397;
    case 402: return ct == 2 ? -1 : 397;
    /* Sandstone (396) */
    case 400: return ct == 1 ? -1 : 396;
    case 401: return ct == 4 ? -1 : 396;
    case 403: return ct == 2 ? -1 : 396;
    default:
        return -1;
    }
}

int tr_worldgen_convert(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int32_t conversion_type, int32_t size, int tiles,
                        int walls)
{
    tr_world_t *w;
    int32_t k;
    int32_t l;
    int rc;

    if (!sim || !sim->world)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (!w->tile_type || !w->wall_type || !w->state)
        return TR_WG_ERR_INVAL;
    for (k = cs_sub(i, size); k <= cs_add(i, size); k = cs_add(k, 1)) {
        for (l = cs_sub(j, size); l <= cs_add(j, size); l = cs_add(l, 1)) {
            size_t id;
            int32_t type;
            int32_t wall;
            int convert_wall;
            int convert_tile;
            int32_t adx;
            int32_t ady;

            if (!tr_worldgen_in_world_sim(sim, k, l, 1))
                continue;
            adx = k >= i ? cs_sub(k, i) : cs_sub(i, k);
            ady = l >= j ? cs_sub(l, j) : cs_sub(j, l);
            if (cs_add(adx, ady) >= 6)
                continue;
            rc = tile_id_or_throw(w, k, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            type = (int32_t)w->tile_type[id];
            wall = (int32_t)w->wall_type[id];
            /* WorldGen.cs 39928-39929: WallLoader.Convert / TileLoader.Convert
             * run conversion fallbacks before the vanilla switch while local
             * type/wall remain the pre-fallback values. */
            convert_wall = (walls && wall > 0);
            if (convert_wall) {
                /* WallLoader.Convert WallLoader.cs 480-504. */
                int32_t cur_wall = (int32_t)w->wall_type[id];
                int32_t fb = wall_conversion_fallback(cur_wall, conversion_type);
                if (fb >= 0) {
                    w->wall_type[id] = (uint16_t)fb;
                    rc = tr_worldgen_convert(sim, k, l, conversion_type, 0, 0, 1);
                    if (rc != TR_WG_OK)
                        return rc;
                    if ((int32_t)w->wall_type[id] == fb)
                        w->wall_type[id] = (uint16_t)cur_wall;
                }
            }
            convert_tile = (tiles && active_at(w, id));
            if (convert_tile) {
                /* TileLoader.Convert TileLoader.cs 861-885. */
                int32_t cur_type = (int32_t)w->tile_type[id];
                int32_t fb = tile_conversion_fallback(cur_type, conversion_type);
                if (fb >= 0) {
                    w->tile_type[id] = (uint16_t)fb;
                    rc = tr_worldgen_convert(sim, k, l, conversion_type, 0, 1, 0);
                    if (rc != TR_WG_OK)
                        return rc;
                    if ((int32_t)w->tile_type[id] == fb)
                        w->tile_type[id] = (uint16_t)cur_type;
                }
            }
            if (conversion_type >= TR_BIOME_CONVERSION_COUNT)
                continue;
            switch (conversion_type) {
            case 4:
                rc = convert_crimson_cell(sim, k, l, id, type, wall,
                                          convert_wall, convert_tile);
                break;
            case 2:
                rc = convert_hallow_cell(sim, k, l, id, type, wall,
                                         convert_wall, convert_tile);
                break;
            case 1:
                rc = convert_corruption_cell(sim, k, l, id, type, wall,
                                             convert_wall, convert_tile);
                break;
            case 3:
                rc = convert_mushroom_cell(sim, k, l, id, type, wall,
                                           convert_wall, convert_tile);
                break;
            case 5:
            case 6:
            case 7:
                rc = convert_sand_snow_dirt_cell(sim, conversion_type, k, l, id, type, wall,
                                                 convert_wall, convert_tile);
                break;
            default:
                rc = convert_purity_cell(sim, k, l, id, type, wall,
                                         convert_wall, convert_tile);
                break;
            }
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
