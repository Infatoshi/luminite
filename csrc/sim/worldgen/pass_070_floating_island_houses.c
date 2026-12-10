/* Registered pass 70: WorldGen "Floating Island Houses" lambda, WorldGen.cs 10862-10869.
 * Builds floating island houses via IslandHouse, WorldGen.cs 58608-58833.
 * Remix, drunk, and other secret seeds are unsupported. */

#include "terraria/worldgen_pass_070_floating_island_houses.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/tile_query.h"

enum {
    SITE_P70_DIR = 7000,
    SITE_P70_WIDTH = 7001,
    SITE_P70_HEIGHT = 7002,
    SITE_P70_CHEST_REROLL = 7003,
    SITE_P70_FOUNTAIN_X = 7004,
    SITE_P70_FOUNTAIN_Y = 7005,
    SITE_P70_BANNER1 = 7006,
    SITE_P70_BANNER2 = 7007,
    SITE_P70_BANNER3 = 7008,
    SITE_P70_PALM_COUNT = 7009,
    SITE_P70_PALM_X = 7010,
    SITE_P70_PALM_Y = 7011
};

enum {
    TR_TILE_SUNPLATE = 202,
    TR_WALL_DISC = 82,
    TR_WALL_GLASS = 21,
    TR_TILE_CLOSED_DOOR = 10,
    TR_TILE_TABLE = 14,
    TR_TILE_CHAIR = 15,
    TR_TILE_BANNER = 91,
    TR_TILE_WATER_FOUNTAIN = 207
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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL || sim->chests == NULL)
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
    /* WorldGen.cs 58610-58611 (drunkWorldGen), 58682-58688, 58760, 58782-58798,
     * 58804 (remixWorldGen), 58729 (getGoodWorldGen). Secret seeds fail closed. */
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/*
 * WorldGen.cs 58608-58833 IslandHouse(int i, int j, int islandStyle).
 * Builds one sky island house at center (i, j).
 */
static int island_house(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int32_t island_style)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t scan_x;
    int32_t vy;
    int32_t num4, num5, num6, num7;
    int32_t num9, num10;
    int32_t num13;
    int32_t contain;
    int32_t num17, num18, num19, num20;
    int32_t num25;
    int32_t i2, j2;
    int32_t style;
    int32_t l, m, n, num8, num11, num12, num21, num22, num23, num24;
    int placed = 0;
    int rc;

    /* WorldGen.cs 58613: byte type = 202; byte wall = 82; */
    uint16_t type = TR_TILE_SUNPLATE;
    uint8_t wall = TR_WALL_DISC;

    /* WorldGen.cs 58615-58620:
     * Vector2D vector2D = new Vector2D(i, j);
     * int num = 1;
     * if (genRand.Next(2) == 0)
     *     num = -1;
     * int num2 = genRand.Next(7, 12);
     * int num3 = genRand.Next(5, 7); */
    if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P70_DIR) == 0)
        num = -1;
    else
        num = 1;

    num2 = tr_rng_next_range(&sim->gen_rand, 7, 12, SITE_P70_WIDTH);
    num3 = tr_rng_next_range(&sim->gen_rand, 5, 7, SITE_P70_HEIGHT);

    /* WorldGen.cs 58621-58628:
     * vector2D.X = i + (num2 + 2) * num;
     * for (int k = j - 15; k < j + 30; k++) {
     *     if (Main.tile[(int)vector2D.X, k].active()) {
     *         vector2D.Y = k - 1;
     *         break;
     *     }
     * } */
    scan_x = cs_add(i, cs_mul(cs_add(num2, 2), num));
    vy = j;
    for (int32_t k = cs_sub(j, 15); k < cs_add(j, 30); k = cs_add(k, 1)) {
        if (in_array(w, scan_x, k)) {
            size_t id_k = tr_tile_id(w, scan_x, k);
            if (active_at(w, id_k)) {
                vy = cs_sub(k, 1);
                break;
            }
        }
    }

    /* WorldGen.cs 58629-58641:
     * vector2D.X = i;
     * int num4 = (int)(vector2D.X - (double)num2 - 1.0);
     * int num5 = (int)(vector2D.X + (double)num2 + 1.0);
     * int num6 = (int)(vector2D.Y - (double)num3 - 1.0);
     * int num7 = (int)(vector2D.Y + 2.0);
     * if (num4 < 0) num4 = 0;
     * if (num5 > Main.maxTilesX) num5 = Main.maxTilesX;
     * if (num6 < 0) num6 = 0;
     * if (num7 > Main.maxTilesY) num7 = Main.maxTilesY; */
    num4 = cs_sub(cs_sub(i, num2), 1);
    num5 = cs_add(cs_add(i, num2), 1);
    num6 = cs_sub(cs_sub(vy, num3), 1);
    num7 = cs_add(vy, 2);
    if (num4 < 0)
        num4 = 0;
    if (num5 > max_x)
        num5 = max_x;
    if (num6 < 0)
        num6 = 0;
    if (num7 > max_y)
        num7 = max_y;

    /* WorldGen.cs 58642-58651:
     * for (int l = num4; l <= num5; l++) {
     *     for (int m = num6 - 1; m < num7 + 1; m++) {
     *         if (m != num6 - 1 || (l != num4 && l != num5)) {
     *             Main.tile[l, m].active(active: true);
     *             Main.tile[l, m].liquid = 0;
     *             Main.tile[l, m].type = type;
     *             Main.tile[l, m].wall = 0;
     *             Main.tile[l, m].halfBrick(halfBrick: false);
     *             Main.tile[l, m].slope(0);
     *         }
     *     }
     * } */
    for (l = num4; l <= num5; l = cs_add(l, 1)) {
        for (m = cs_sub(num6, 1); m < cs_add(num7, 1); m = cs_add(m, 1)) {
            if (m != cs_sub(num6, 1) || (l != num4 && l != num5)) {
                if (in_array(w, l, m)) {
                    size_t id_lm = tr_tile_id(w, l, m);
                    w->state[id_lm].bits |= TR_STATE_ACTIVE;
                    w->liquid[id_lm].amount = 0;
                    w->liquid[id_lm].flags = 0;
                    w->tile_type[id_lm] = type;
                    w->wall_type[id_lm] = 0;
                    set_half(w, id_lm, 0);
                    set_slope(w, id_lm, 0);
                }
            }
        }
    }

    /* WorldGen.cs 58652-58669:
     * num4 = (int)(vector2D.X - (double)num2);
     * num5 = (int)(vector2D.X + (double)num2);
     * num6 = (int)(vector2D.Y - (double)num3);
     * num7 = (int)(vector2D.Y + 1.0);
     * if (num4 < 0) num4 = 0;
     * if (num5 > Main.maxTilesX) num5 = Main.maxTilesX;
     * if (num6 < 0) num6 = 0;
     * if (num7 > Main.maxTilesY) num7 = Main.maxTilesY; */
    num4 = cs_sub(i, num2);
    num5 = cs_add(i, num2);
    num6 = cs_sub(vy, num3);
    num7 = cs_add(vy, 1);
    if (num4 < 0)
        num4 = 0;
    if (num5 > max_x)
        num5 = max_x;
    if (num6 < 0)
        num6 = 0;
    if (num7 > max_y)
        num7 = max_y;

    /* for (int n = num4; n <= num5; n++) {
     *     for (int num8 = num6; num8 < num7; num8++) {
     *         if ((num8 != num6 || (n != num4 && n != num5)) && Main.tile[n, num8].wall == 0) {
     *             Main.tile[n, num8].active(active: false);
     *             Main.tile[n, num8].wall = wall;
     *         }
     *     }
     * } */
    for (n = num4; n <= num5; n = cs_add(n, 1)) {
        for (num8 = num6; num8 < num7; num8 = cs_add(num8, 1)) {
            if (num8 != num6 || (n != num4 && n != num5)) {
                if (in_array(w, n, num8)) {
                    size_t id_n = tr_tile_id(w, n, num8);
                    if (w->wall_type[id_n] == 0) {
                        w->state[id_n].bits &= ~TR_STATE_ACTIVE;
                        w->wall_type[id_n] = wall;
                    }
                }
            }
        }
    }

    /* WorldGen.cs 58670-58679:
     * int num9 = i + (num2 + 1) * num;
     * int num10 = (int)vector2D.Y;
     * for (int num11 = num9 - 2; num11 <= num9 + 2; num11++) {
     *     Main.tile[num11, num10].active(active: false);
     *     Main.tile[num11, num10 - 1].active(active: false);
     *     Main.tile[num11, num10 - 2].active(active: false);
     * } */
    num9 = cs_add(i, cs_mul(cs_add(num2, 1), num));
    num10 = vy;
    for (num11 = cs_sub(num9, 2); num11 <= cs_add(num9, 2); num11 = cs_add(num11, 1)) {
        if (in_array(w, num11, num10))
            w->state[tr_tile_id(w, num11, num10)].bits &= ~TR_STATE_ACTIVE;
        if (in_array(w, num11, cs_sub(num10, 1)))
            w->state[tr_tile_id(w, num11, cs_sub(num10, 1))].bits &= ~TR_STATE_ACTIVE;
        if (in_array(w, num11, cs_sub(num10, 2)))
            w->state[tr_tile_id(w, num11, cs_sub(num10, 2))].bits &= ~TR_STATE_ACTIVE;
    }

    /* WorldGen.cs 58689: PlaceTile(num9, num10, 10, mute: true, forced: false, -1, 9); */
    rc = tr_worldgen_place_tile(sim, num9, num10, TR_TILE_CLOSED_DOOR, true, false, -1, 9);
    if (rc < 0)
        return rc;

    /* WorldGen.cs 58694-58703:
     * num9 = i + (num2 + 1) * -num - num;
     * for (int num12 = num6; num12 <= num7 + 1; num12++) {
     *     Main.tile[num9, num12].active(active: true);
     *     Main.tile[num9, num12].liquid = 0;
     *     Main.tile[num9, num12].type = type;
     *     Main.tile[num9, num12].wall = 0;
     *     Main.tile[num9, num12].halfBrick(halfBrick: false);
     *     Main.tile[num9, num12].slope(0);
     * } */
    num9 = cs_sub(cs_add(i, cs_mul(cs_add(num2, 1), -num)), num);
    for (num12 = num6; num12 <= cs_add(num7, 1); num12 = cs_add(num12, 1)) {
        if (in_array(w, num9, num12)) {
            size_t id_12 = tr_tile_id(w, num9, num12);
            w->state[id_12].bits |= TR_STATE_ACTIVE;
            w->liquid[id_12].amount = 0;
            w->liquid[id_12].flags = 0;
            w->tile_type[id_12] = type;
            w->wall_type[id_12] = 0;
            set_half(w, id_12, 0);
            set_slope(w, id_12, 0);
        }
    }

    /* WorldGen.cs 58705-58728:
     * int contain = 0;
     * int num13 = GenVars.skyIslandHouseCount;
     * if (num13 > 3)
     *     num13 = genRand.Next(4);
     * switch (num13) { ... } */
    contain = 0;
    num13 = sim->sky_island_house_count;
    if (num13 > 3)
        num13 = tr_rng_next_max(&sim->gen_rand, 4, SITE_P70_CHEST_REROLL);
    switch (num13) {
    case 0:
        contain = 159;
        break;
    case 1:
        contain = 65;
        break;
    case 2:
        contain = 158;
        break;
    case 3:
        contain = 2219;
        break;
    default:
        break;
    }

    /* WorldGen.cs 58734-58737: getGoodWorldGen uses style 2, else 13. */
    rc = tr_worldgen_add_buried_chest(sim, sim->chests, i, cs_sub(num10, 3),
                                      contain, 0,
                                      sim->identity.for_the_worthy ? 2 : 13,
                                      0, 0, &placed);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 58735-58749:
     * if (islandStyle > 0) { ... } */
    if (island_style > 0) {
        int32_t num14;
        for (num14 = 0; num14 < 100000; num14 = cs_add(num14, 1)) {
            int32_t rx = tr_rng_next_range(&sim->gen_rand, -50, 51, SITE_P70_FOUNTAIN_X);
            int32_t ry = tr_rng_next_max(&sim->gen_rand, 21, SITE_P70_FOUNTAIN_Y);
            int32_t num15 = cs_add(i, rx);
            int32_t num16 = cs_add(num10, ry);
            if (!in_array(w, num15, num16))
                continue;
            size_t id_15 = tr_tile_id(w, num15, num16);
            if ((num14 >= 50000 || w->tile_type[id_15] != TR_TILE_SUNPLATE)
                && !active_at(w, id_15)) {
                rc = tr_worldgen_place_2x_x(sim, num15, num16, TR_TILE_WATER_FOUNTAIN, island_style);
                if (rc < 0)
                    return rc;
                if (active_at(w, id_15)) {
                    rc = tr_worldgen_switch_fountain(sim, num15, num16);
                    if (rc < 0)
                        return rc;
                    break;
                }
            }
        }
    }

    /* WorldGen.cs 58752: GenVars.skyIslandHouseCount++; */
    sim->sky_island_house_count = cs_add(sim->sky_island_house_count, 1);

    /* WorldGen.cs 58753-58778:
     * if (!remixWorldGen) {
     *     int num17 = i - num2 / 2 + 1;
     *     int num18 = i + num2 / 2 - 1;
     *     int num19 = 1;
     *     if (num2 > 10) num19 = 2;
     *     int num20 = (num6 + num7) / 2 - 1;
     *     ... */
    num17 = cs_add(cs_sub(i, num2 / 2), 1);
    num18 = cs_sub(cs_add(i, num2 / 2), 1);
    num19 = 1;
    if (num2 > 10)
        num19 = 2;
    num20 = cs_sub((num6 + num7) / 2, 1);

    for (num21 = cs_sub(num17, num19); num21 <= cs_add(num17, num19); num21 = cs_add(num21, 1)) {
        for (num22 = cs_sub(num20, 1); num22 <= cs_add(num20, 1); num22 = cs_add(num22, 1)) {
            if (in_array(w, num21, num22))
                w->wall_type[tr_tile_id(w, num21, num22)] = TR_WALL_GLASS;
        }
    }

    for (num23 = cs_sub(num18, num19); num23 <= cs_add(num18, num19); num23 = cs_add(num23, 1)) {
        for (num24 = cs_sub(num20, 1); num24 <= cs_add(num20, 1); num24 = cs_add(num24, 1)) {
            if (in_array(w, num23, num24))
                w->wall_type[tr_tile_id(w, num23, num24)] = TR_WALL_GLASS;
        }
    }

    /* WorldGen.cs 58780: int num25 = i + (num2 / 2 + 1) * -num; */
    num25 = cs_add(i, cs_mul(cs_add(num2 / 2, 1), -num));

    /* WorldGen.cs 58794-58797:
     * PlaceTile(num25, num7 - 1, 14, mute: true, forced: false, -1, 7);
     * PlaceTile(num25 - 2, num7 - 1, 15, mute: true, forced: false, 0, 10);
     * PlaceTile(num25 + 2, num7 - 1, 15, mute: true, forced: false, 0, 10); */
    rc = tr_worldgen_place_tile(sim, num25, cs_sub(num7, 1), TR_TILE_TABLE, true, false, -1, 7);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_place_tile(sim, cs_sub(num25, 2), cs_sub(num7, 1), TR_TILE_CHAIR, true, false, 0, 10);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_place_tile(sim, cs_add(num25, 2), cs_sub(num7, 1), TR_TILE_CHAIR, true, false, 0, 10);
    if (rc < 0)
        return rc;

    /* WorldGen.cs 58799-58800:
     * Main.tile[num25 - 2, num7 - 1].frameX += 18;
     * Main.tile[num25 - 2, num7 - 2].frameX += 18; */
    {
        int32_t cx = cs_sub(num25, 2);
        int32_t cy1 = cs_sub(num7, 1);
        int32_t cy0 = cs_sub(num7, 2);
        if (in_array(w, cx, cy1)) {
            size_t cid = tr_tile_id(w, cx, cy1);
            w->state[cid].frame_x = (int16_t)(w->state[cid].frame_x + 18);
        }
        if (in_array(w, cx, cy0)) {
            size_t cid = tr_tile_id(w, cx, cy0);
            w->state[cid].frame_x = (int16_t)(w->state[cid].frame_x + 18);
        }
    }

    /* WorldGen.cs 58803-58816:
     * if (!remixWorldGen) {
     *     int i2 = num4 + 1;
     *     int j2 = num6;
     *     PlaceTile(i2, j2, 91, mute: true, forced: false, -1, genRand.Next(7, 10));
     *     i2 = num5 - 1;
     *     j2 = num6;
     *     PlaceTile(i2, j2, 91, mute: true, forced: false, -1, genRand.Next(7, 10));
     *     if (num > 0) {
     *         i2 = num4;
     *         j2 = num6 + 1;
     *     }
     *     else {
     *         i2 = num5;
     *         j2 = num6 + 1;
     *     }
     *     PlaceTile(i2, j2, 91, mute: true, forced: false, -1, genRand.Next(7, 10));
     * } */
    i2 = cs_add(num4, 1);
    j2 = num6;
    style = tr_rng_next_range(&sim->gen_rand, 7, 10, SITE_P70_BANNER1);
    rc = tr_worldgen_place_tile(sim, i2, j2, TR_TILE_BANNER, true, false, -1, style);
    if (rc < 0)
        return rc;

    i2 = cs_sub(num5, 1);
    j2 = num6;
    style = tr_rng_next_range(&sim->gen_rand, 7, 10, SITE_P70_BANNER2);
    rc = tr_worldgen_place_tile(sim, i2, j2, TR_TILE_BANNER, true, false, -1, style);
    if (rc < 0)
        return rc;

    if (num > 0) {
        i2 = num4;
        j2 = cs_add(num6, 1);
    } else {
        i2 = num5;
        j2 = cs_add(num6, 1);
    }
    style = tr_rng_next_range(&sim->gen_rand, 7, 10, SITE_P70_BANNER3);
    rc = tr_worldgen_place_tile(sim, i2, j2, TR_TILE_BANNER, true, false, -1, style);
    if (rc < 0)
        return rc;

    /* WorldGen.cs 58815-58830. */
    if (island_style != 1)
        return TR_WG_OK;
    {
        int32_t num26;
        int32_t num27;
        int grown;

        num26 = tr_rng_next_range(&sim->gen_rand, 3, 6, SITE_P70_PALM_COUNT);
        for (num27 = 0; num27 < 100000; num27 = cs_add(num27, 1)) {
            int32_t num28;
            int32_t num29;
            size_t id;

            num28 = cs_add(i, tr_rng_next_range(&sim->gen_rand, -50, 51,
                                                SITE_P70_PALM_X));
            num29 = cs_add(num10, tr_rng_next_range(&sim->gen_rand, -10, 21,
                                                    SITE_P70_PALM_Y));
            if (!in_array(w, num28, num29))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, num28, num29);
            if (!active_at(w, id)) {
                rc = tr_worldgen_grow_palm_tree(sim, num28, cs_add(num29, 1),
                                                &grown);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, id))
                    num26 = cs_sub(num26, 1);
            }
            if (num26 <= 0)
                break;
        }
    }
    return TR_WG_OK;
}

/*
 * Registered pass 70 entry point.
 * WorldGen.cs 10862-10869 AddGenerationPass(Floating Island Houses, ...).
 */
int tr_worldgen_pass_070_floating_island_houses(tr_worldgen_sim_t *sim)
{
    int32_t num460;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    if (sim->num_island_houses < 0 || sim->num_island_houses > 30)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10864-10868:
     * for (int num460 = 0; num460 < GenVars.numIslandHouses; num460++) {
     *     if (!GenVars.skyLake[num460])
     *         IslandHouse(GenVars.floatingIslandHouseX[num460],
     *                     GenVars.floatingIslandHouseY[num460],
     *                     GenVars.floatingIslandStyle[num460]);
     * } */
    for (num460 = 0; num460 < sim->num_island_houses; num460 = cs_add(num460, 1)) {
        if (!sim->sky_lake[num460]) {
            rc = island_house(sim, sim->floating_island_house_x[num460],
                              sim->floating_island_house_y[num460],
                              sim->floating_island_style[num460]);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    return TR_WG_OK;
}
