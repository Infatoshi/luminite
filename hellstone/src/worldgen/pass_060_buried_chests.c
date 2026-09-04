#include "terraria/worldgen_pass_060_buried_chests.h"

#include "terraria/cave_house.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_dunes.h"
#include "terraria/worldgen_passes.h"
#include "terraria/worldgen_queries.h"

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
    if (sim->tile_solid == NULL || sim->tile_solid_len <= 226)
        return TR_WG_ERR_INVAL;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 10238-10272 remix / starGame branches are not ported. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int32_t underworld_layer(const tr_worldgen_sim_t *sim)
{
    return (int32_t)((uint32_t)sim->identity.max_tiles_y - 200u);
}

int tr_worldgen_pass_060_buried_chests(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 10217-10302. */
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t random6;
    int32_t random7;
    int32_t num546;
    int32_t random8;
    int32_t num548;
    tr_cave_house_context_t ctx;
    tr_rect_i32_t desert_hive;
    int rc;
    int placed;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;

    sim->tile_solid[226] = 1;
    sim->tile_solid[162] = 1;
    sim->tile_solid[225] = 1;

    ctx.sharpener_count = 0;
    ctx.extractinator_count = 0;

    /* Configuration.json Buried Chests WorldGenRange.GetRandom. */
    random6 = tr_dunes_range_next(&sim->gen_rand, 35, 40, TR_WG_SCALE_WORLD_AREA,
                                  max_x, max_y, 0);
    random7 = tr_dunes_range_next(&sim->gen_rand, 10, 15, TR_WG_SCALE_WORLD_WIDTH,
                                  max_x, max_y, 0);
    num546 = tr_dunes_range_next(&sim->gen_rand, 35, 40, TR_WG_SCALE_WORLD_AREA,
                                 max_x, max_y, 0);
    random8 = tr_dunes_range_next(&sim->gen_rand, 2, 2, TR_WG_SCALE_WORLD_AREA,
                                  max_x, max_y, 0);

    num548 = 10000;
    {
        int32_t num549;

        for (num549 = 0; num549 < num546; num549++) {
            int32_t num550;
            int32_t y_min;
            int32_t num551;
            uint16_t wall = 0;

            if (num548 <= 0)
                break;
            num550 = tr_rng_next_range(&sim->gen_rand, 20, max_x - 20, 0);
            y_min = (int32_t)((sim->gen_world_surface_high + 20.0
                               + sim->main_rock_layer)
                              / 2.0);
            num551 = tr_rng_next_range(&sim->gen_rand, y_min, max_y - 230, 0);
            if (num550 >= 0 && num550 < w->width && num551 >= 0
                && num551 < w->height)
                wall = w->wall_type[tr_tile_id(w, num550, num551)];
            placed = 0;
            if (tr_wall_sets_main_wall_dungeon((int32_t)wall) || wall == 87
                || tr_worldgen_ocean_depths(sim, num550, num551)) {
                num548--;
                num549--;
                continue;
            }
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, num550, num551,
                                              0, 0, -1, 0, 0, &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (!placed) {
                num548--;
                num549--;
            }
        }
    }

    num548 = 10000;
    {
        int32_t num552;

        for (num552 = 0; num552 < random7; num552++) {
            int32_t num553;
            int32_t num554;
            uint16_t wall = 0;

            if (num548 <= 0)
                break;
            num553 = tr_rng_next_range(&sim->gen_rand, 20, max_x - 20, 0);
            num554 = tr_rng_next_range(&sim->gen_rand, underworld_layer(sim),
                                       max_y - 50, 0);
            if (num553 >= 0 && num553 < w->width && num554 >= 0
                && num554 < w->height)
                wall = w->wall_type[tr_tile_id(w, num553, num554)];
            placed = 0;
            if (tr_wall_sets_main_wall_dungeon((int32_t)wall)) {
                num548--;
                num552--;
                continue;
            }
            rc = tr_worldgen_add_buried_chest(sim, sim->chests, num553, num554,
                                              0, 0, -1, 0, 0, &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (!placed) {
                num548--;
                num552--;
            }
        }
    }

    num548 = 10000;
    {
        int32_t num555;

        for (num555 = 0; num555 < random6; num555++) {
            int32_t x11;
            int32_t y9;

            if (num548 <= 0)
                break;
            x11 = tr_rng_next_range(&sim->gen_rand, 80, max_x - 80, 0);
            y9 = tr_rng_next_range(
                &sim->gen_rand, (int32_t)(sim->gen_world_surface_high + 20.0),
                max_y - 230, 0);
            placed = 0;
            if (tr_worldgen_ocean_depths(sim, x11, y9)) {
                num548--;
                num555--;
                continue;
            }
            rc = tr_worldgen_cave_house_place(sim, &ctx,
                                              (tr_point_i32_t){ x11, y9 },
                                              &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (!placed) {
                num548--;
                num555--;
            }
        }
    }

    num548 = 10000;
    desert_hive = sim->underground_desert_hive_location;
    if ((double)desert_hive.y < sim->main_world_surface + 26.0) {
        int32_t num556 = (int32_t)sim->main_world_surface + 26 - desert_hive.y;

        desert_hive.y += num556;
        desert_hive.height -= num556;
    }
    {
        int32_t num557;

        for (num557 = 0; num557 < random8; num557++) {
            int32_t rx;
            int32_t ry;

            if (num548 <= 0)
                break;
            if (desert_hive.width <= 0 || desert_hive.height <= 0)
                return TR_WG_ERR_RANGE;
            rx = tr_rng_next_range(&sim->gen_rand, desert_hive.x,
                                   desert_hive.x + desert_hive.width, 0);
            ry = tr_rng_next_range(&sim->gen_rand, desert_hive.y,
                                   desert_hive.y + desert_hive.height, 0);
            placed = 0;
            rc = tr_worldgen_cave_house_place(sim, &ctx,
                                              (tr_point_i32_t){ rx, ry },
                                              &placed);
            if (rc != TR_WG_OK)
                return rc;
            if (!placed) {
                num548--;
                num557--;
            }
        }
    }

    sim->tile_solid[226] = 0;
    sim->tile_solid[162] = 0;
    sim->tile_solid[225] = 0;
    return TR_WG_OK;
}
