/* Registered pass 102: WorldGen "Micro Biomes", WorldGen.cs 13517-13718. */

#include "terraria/worldgen_pass_102_micro_biomes.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_dunes.h"
#include "terraria/worldgen_micro_biomes.h"
#include "terraria/worldgen_minecart.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)
#define TR_STATE_ACTUATOR UINT32_C(0x00000004)

enum { SITE_P102_SWORD_Y = 10280, SITE_P102_SWORD_SIDE = 10281, SITE_P102_SWORD_X = 10282, SITE_P102_LAVA = 10283 };

int tr_p102_place_lava_trap(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int *placed)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t i;
    int32_t j;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int32_t num9;
    int32_t num10;
    int32_t m;
    int placed_tile;

    *placed = 0;
    w = sim->world;
    num = 5;
    num2 = 50;
    num3 = 40;
    num4 = 20;
    num5 = 4;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE)
        || w->liquid[id].amount < 255
        || !tr_worldgen_tile_lava(w, id)) {
        return TR_WG_OK;
    }
    num6 = 0;
    for (i = x - num; i <= x + num; i++) {
        for (j = y - num; j <= y + num; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (tr_worldgen_tile_lava(w, id)
                && (w->state[id].bits & TR_STATE_ACTIVE) == 0
                && w->liquid[id].amount == 255)
                num6++;
        }
    }
    if (num6 < num2) {
        return TR_WG_OK;
    }
    num7 = y;
    while ((w->state[tr_tile_id(w, x, num7)].bits & TR_STATE_ACTIVE) == 0) {
        num7++;
        if (num7 > sim->identity.max_tiles_y - 200) {
            return TR_WG_OK;
        }
        if (!tr_worldgen_tile_in_array(w, x, num7))
            return TR_WG_ERR_RANGE;
    }
    id = tr_tile_id(w, x, num7);
    if (!sim->tile_solid[w->tile_type[id]]
        || sim->tile_solid_top[w->tile_type[id]]) {
        return TR_WG_OK;
    }
    num8 = num7;
    for (k = x - num4; k <= x + num4; k++) {
        for (l = num7 - num4; l <= num7 + num4; l++) {
            if (!tr_worldgen_tile_in_array(w, k, l))
                return TR_WG_ERR_RANGE;
            if (w->state[tr_tile_id(w, k, l)].bits & TR_STATE_WIRE_RED) {
                return TR_WG_OK;
            }
        }
    }
    while ((w->state[tr_tile_id(w, x, num7)].bits & TR_STATE_ACTIVE)
           && sim->tile_solid[w->tile_type[tr_tile_id(w, x, num7)]]
           && !sim->tile_solid_top[w->tile_type[tr_tile_id(w, x, num7)]]) {
        num7++;
        if (num7 > sim->identity.max_tiles_y - 200) {
            return TR_WG_OK;
        }
        if (!tr_worldgen_tile_in_array(w, x, num7))
            return TR_WG_ERR_RANGE;
    }
    id = tr_tile_id(w, x, num7 - 1);
    if (tr_tile_sets_main_tile_dungeon((int32_t)w->tile_type[id])
        || w->tile_type[id] == 225 || w->tile_type[id] == 226) {
        return TR_WG_OK;
    }
    num9 = num7;
    while ((w->state[tr_tile_id(w, x, num7)].bits & TR_STATE_ACTIVE) == 0) {
        num7++;
        if (num7 > sim->identity.max_tiles_y - 200
            || w->liquid[tr_tile_id(w, x, num7)].amount > 0) {
            return TR_WG_OK;
        }
        if (!tr_worldgen_tile_in_array(w, x, num7))
            return TR_WG_ERR_RANGE;
    }
    id = tr_tile_id(w, x, num7);
    if (!sim->tile_solid[w->tile_type[id]]
        || sim->tile_solid_top[w->tile_type[id]] || w->tile_type[id] == 162) {
        return TR_WG_OK;
    }
    num10 = num7 - 1;
    if (num10 - num8 > num3) {
        return TR_WG_OK;
    }
    if (num10 - num9 < num5) {
        return TR_WG_OK;
    }
    id = tr_tile_id(w, x, num7);
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    placed_tile = tr_worldgen_place_tile(sim, x, num10, 135, false, true, -1, 7);
    if (placed_tile < 0)
        return placed_tile;
    for (m = num8; m <= num10; m++) {
        id = tr_tile_id(w, x, m);
        w->state[id].bits |= TR_STATE_WIRE_RED;
        if (m < num9) {
            w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
            w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
            w->state[id].bits |= TR_STATE_ACTUATOR;
        }
    }
    *placed = 1;
    return TR_WG_OK;
}

int tr_worldgen_pass_102_micro_biomes(tr_worldgen_sim_t *sim,
                                      tr_worldgen_pass_102_workspace_t *ws)
{
    int rc;
    int32_t max_x;
    int32_t max_y;
    int32_t random_n;
    int32_t num37;
    int32_t num38;
    int32_t pick;
    int32_t chest_i;
    int32_t ox;
    int32_t oy;
    int placed;
    int32_t world_surface;
    int32_t rock_layer;
    int32_t i;
    int32_t num43;
    double num44;
    int32_t num45;
    int32_t num46;
    int32_t num47;
    int32_t num48;
    int32_t num49;
    int32_t num50;
    int32_t num51;
    int32_t random5;
    int32_t track_min;
    int32_t track_max;
    int32_t num52;
    int32_t num53;
    int32_t num54;
    double num55;
    int32_t num56;
    int32_t num57;
    int32_t x2;
    int32_t y2;

    rc = tr_p102_require(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_p102_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_p102_require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    tr_worldgen_minecart_init();
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    world_surface = tr_f64_to_i32(sim->main_world_surface);
    rock_layer = tr_f64_to_i32(sim->gen_rock_layer);

    /* WorldGen.cs 13526-13540 Dead Man's Chests. */
    rc = tr_p102_dead_mans_possible(sim, ws);
    if (rc != TR_WG_OK)
        return rc;
    random_n = tr_dunes_range_next(&sim->gen_rand, 10, 20, TR_WG_SCALE_WORLD_WIDTH,
                                   max_x, max_y, 0);
    num37 = 0;
    num38 = 3000;
    while (num37 < random_n && ws->trap_chest_n > 0) {
        num38--;
        if (num38 <= 0)
            break;
        pick = tr_rng_next_max(&sim->gen_rand, ws->trap_chest_n, 0);
        chest_i = ws->trap_chests[pick];
        ox = sim->chests->chests[chest_i].x;
        oy = sim->chests->chests[chest_i].y;
        rc = tr_p102_dead_mans_place(sim, ws, ox, oy, &placed);
        if (rc != TR_WG_OK) {
            return rc;
        }
        num37++;
        for (i = pick; i < ws->trap_chest_n - 1; i++)
            ws->trap_chests[i] = ws->trap_chests[i + 1];
        ws->trap_chest_n--;
    }

    /* WorldGen.cs 13544-13563 Thin Ice. */
    random_n = tr_dunes_range_next(&sim->gen_rand, 3, 5, TR_WG_SCALE_WORLD_WIDTH,
                                   max_x, max_y, 0);
    {
        int32_t num40 = 0;
        int32_t num41 = 1000;
        int32_t num42 = 0;

        while (num42 < random_n) {
            rc = tr_p102_random_world_point(sim, world_surface + 20, 50, 200, 50,
                                            &ox, &oy);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_p102_thin_ice_place(sim, ox, oy, &placed);
            if (rc != TR_WG_OK) {
                return rc;
            }
            if (placed) {
                num42++;
                num40 = 0;
            } else {
                num40++;
                if (num40 > num41) {
                    num42++;
                    num40 = 0;
                }
            }
        }
    }

    /* WorldGen.cs 13568-13591 Sword Shrines. */
    num43 = tr_dunes_range_next(&sim->gen_rand, 1, 2, TR_WG_SCALE_WORLD_WIDTH,
                                max_x, max_y, 0);
    num44 = 0.5;
    /* WorldGen.cs 13571-13578. */
    if (sim->identity.tenth_anniversary) {
        num43 *= 2;
        num44 /= 2.0;
    }
    for (num45 = 0; num45 < num43; num45++) {
        if (!(num45 == 0 && sim->identity.tenth_anniversary)
            && tr_rng_next_double(&sim->gen_rand, SITE_P102_SWORD_Y) > num44)
            continue;
        num46 = 0;
        while (num46++ <= max_x) {
            oy = tr_f64_to_i32(sim->gen_world_surface)
                + tr_rng_next_range(&sim->gen_rand, 50, 100, SITE_P102_SWORD_Y);
            if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P102_SWORD_SIDE) == 0)
                ox = tr_rng_next_range(&sim->gen_rand, 50,
                                       tr_f64_to_i32((double)max_x * 0.3),
                                       SITE_P102_SWORD_X);
            else
                ox = tr_rng_next_range(&sim->gen_rand,
                                       tr_f64_to_i32((double)max_x * 0.7),
                                       max_x - 50, SITE_P102_SWORD_X);
            rc = tr_p102_enchanted_sword_place(sim, ox, oy, 0.3333333, 1.0,
                                               &placed);
            if (rc != TR_WG_OK) {
                return rc;
            }
            if (placed)
                break;
        }
    }

    /* WorldGen.cs 13596-13609 Campsites. */
    random_n = tr_dunes_range_next(&sim->gen_rand, 6, 11, TR_WG_SCALE_WORLD_AREA,
                                   max_x, max_y, 0);
    num38 = 1000;
    num47 = 0;
    while (num47 < random_n) {
        num38--;
        if (num38 <= 0)
            break;
        rc = tr_p102_random_world_point(sim, world_surface,
                                        TR_WORLDGEN_BEACH_DISTANCE, 200,
                                        TR_WORLDGEN_BEACH_DISTANCE, &ox, &oy);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_p102_campsite_place(sim, ox, oy, &placed);
        if (rc != TR_WG_OK) {
            return rc;
        }
        if (placed)
            num47++;
    }

    /* WorldGen.cs 13614-13635 Explosive Traps. */
    num48 = tr_dunes_range_next(&sim->gen_rand, 14, 29, TR_WG_SCALE_WORLD_AREA,
                                max_x, max_y, 0);
    /* WorldGen.cs 13617-13618: getGoodWorldGen || noTrapsWorldGen scales 1.5x. */
    if (sim->identity.for_the_worthy || sim->identity.no_traps)
        num48 = (int32_t)((double)num48 * 1.5);
    num38 = 3000;
    num49 = 0;
    while (num49 < num48) {
        num38--;
        if (num38 <= 0)
            break;
        rc = tr_p102_random_world_point(sim, rock_layer, TR_WORLDGEN_BEACH_DISTANCE,
                                        200, TR_WORLDGEN_BEACH_DISTANCE, &ox,
                                        &oy);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_p102_mining_explosives_place(sim, ox, oy, &placed);
        if (rc != TR_WG_OK) {
            return rc;
        }
        if (placed)
            num49++;
    }

    /* WorldGen.cs 13640-13649 Living Trees. */
    random_n = tr_dunes_range_next(&sim->gen_rand, 6, 11, TR_WG_SCALE_WORLD_WIDTH,
                                   max_x, max_y, 0);
    num50 = 0;
    num51 = 0;
    while (num50 < random_n && num51 < 20000) {
        rc = tr_p102_random_world_point(sim, world_surface + 50, 50, 500, 50,
                                        &ox, &oy);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_p102_mahogany_place(sim, ws, ox, oy, &placed);
        if (rc != TR_WG_OK)
            return rc;
        if (placed)
            num50++;
        num51++;
    }

    /* WorldGen.cs 13656-13674 Long Minecart Tracks.
     * TrackGenerator.cs 100: playerHeight = 6 at construction. The same
     * TrackGenerator instance is reused for standard tracks below. */
    ws->player_height = 6;
    random5 = tr_dunes_range_next(&sim->gen_rand, 1, 2, TR_WG_SCALE_WORLD_WIDTH,
                                  max_x, max_y, 0);
    track_min = tr_dunes_scale_value(400, TR_WG_SCALE_WORLD_WIDTH, max_x, max_y);
    track_max = tr_dunes_scale_value(1000, TR_WG_SCALE_WORLD_WIDTH, max_x,
                                     max_y);
    num52 = 0;
    num53 = 0;
    while (num53 < random5) {
        rc = tr_p102_random_world_point(sim, world_surface, 10, 200, 10, &ox,
                                        &oy);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_p102_track_place(sim, ws, ox, oy, track_min, track_max, &placed);
        if (rc != TR_WG_OK) {
            return rc;
        }
        if (placed) {
            num53++;
            num52 = 0;
        } else {
            num52++;
            if (num52 > max_x) {
                num53++;
                num52 = 0;
            }
        }
    }

    /* WorldGen.cs 13678-13694 Standard Minecart Tracks. */
    random5 = tr_dunes_range_next(&sim->gen_rand, 4, 7, TR_WG_SCALE_WORLD_AREA,
                                  max_x, max_y, 0);
    track_min = tr_dunes_scale_value(150, TR_WG_SCALE_WORLD_WIDTH, max_x, max_y);
    track_max = tr_dunes_scale_value(300, TR_WG_SCALE_WORLD_WIDTH, max_x, max_y);
    num52 = 0;
    num54 = 0;
    while (num54 < random5) {
        rc = tr_p102_random_world_point(sim, world_surface, 10, 200, 10, &ox,
                                        &oy);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_p102_track_place(sim, ws, ox, oy, track_min, track_max, &placed);
        if (rc != TR_WG_OK) {
            return rc;
        }
        if (placed) {
            num54++;
            num52 = 0;
        } else {
            num52++;
            if (num52 > max_x) {
                num54++;
                num52 = 0;
            }
        }
    }

    /* WorldGen.cs 13698-13714 Lava Traps. */
    num55 = (double)max_x * 0.02;
    for (num56 = 0; (double)num56 < num55; num56++) {
        for (num57 = 0; num57 < 10150; num57++) {
            x2 = tr_rng_next_range(&sim->gen_rand, 200, max_x - 200,
                                   SITE_P102_LAVA);
            y2 = tr_rng_next_range(&sim->gen_rand, sim->lava_line - 100,
                                   max_y - 210, SITE_P102_LAVA);
            rc = tr_p102_place_lava_trap(sim, x2, y2, &placed);
            if (rc != TR_WG_OK) {
                return rc;
            }
            if (placed)
                break;
        }
    }
    return TR_WG_OK;
}
