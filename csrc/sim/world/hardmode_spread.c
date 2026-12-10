/* Exact port of WorldGen.hardUpdateWorld / SpreadInfectionToNearbyTile.
 * WorldGen.cs:51439-51786, WorldGen.TML.cs:91-124. */

#include "world_update_priv.h"

#include "terraria/tick_worldgen.h"

enum {
    TR_WU_CONV_CORRUPTION = 1,
    TR_WU_CONV_HALLOW = 2,
    TR_WU_CONV_CRIMSON = 4,
    TR_WU_TILE_SUNFLOWER = 27,
    TR_WU_TILE_CHLOROPHYTE = 211,
    TR_WU_TILE_CHLOROPHYTE_BRICK = 346
};

/* WorldGen.CountNearBlocksTypes WorldGen.cs:51405, one type. */
static int32_t count_near_blocks_type(const tr_tick_sim_t *sim, int32_t i,
                                      int32_t j, int32_t radius, int32_t cap,
                                      uint16_t tiletype)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x0 = i - radius;
    int32_t x1 = i + radius;
    int32_t y0 = j - radius;
    int32_t y1 = j + radius;
    int32_t k, l;
    int32_t n = 0;
    int32_t max_x = sim->world.max_tiles_x;
    int32_t max_y = sim->world.max_tiles_y;

    if (x0 < 0) x0 = 0;
    if (x0 > max_x - 1) x0 = max_x - 1;
    if (x1 < 0) x1 = 0;
    if (x1 > max_x - 1) x1 = max_x - 1;
    if (y0 < 0) y0 = 0;
    if (y0 > max_y - 1) y0 = max_y - 1;
    if (y1 < 0) y1 = 0;
    if (y1 > max_y - 1) y1 = max_y - 1;
    for (k = x0; k <= x1; k++) {
        for (l = y0; l <= y1; l++) {
            if (!wu_active(w, k, l))
                continue;
            if (wu_type(w, k, l) != tiletype)
                continue;
            n++;
            if (cap > 0 && n >= cap)
                return n;
        }
    }
    return n;
}

/* WorldGen.nearbyChlorophyte WorldGen.cs:51372. Returns 1/0. */
static int nearby_chlorophyte(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = wu_wc(sim);
    double num = 0.0;
    int32_t num2 = 5;
    int32_t k, l;

    if (i <= num2 + 5 || i >= sim->world.max_tiles_x - num2 - 5)
        return 0;
    if (j <= num2 + 5 || j >= sim->world.max_tiles_y - num2 - 5)
        return 0;
    for (k = i - num2; k <= i + num2; k++) {
        for (l = j - num2; l <= j + num2; l++) {
            if (!wu_active(w, k, l))
                continue;
            if (wu_type(w, k, l) == TR_WU_TILE_CHLOROPHYTE
                || wu_type(w, k, l) == TR_WU_TILE_CHLOROPHYTE_BRICK) {
                num += 1.0;
                if (num >= 3.0)
                    return 1;
            }
        }
    }
    if (num > 0.0) {
        if (sim->world.remix_world) {
            if ((double)wu_gen_range(sim, -1, 3, 51394u) < num)
                return 1;
        } else if ((double)wu_gen_range(sim, -1, 4, 51397u) < num) {
            return 1;
        }
    }
    return 0;
}

/* WorldGen.ChlorophyteDefense WorldGen.cs:51280. Non-remix is a no-op. */
static int chlorophyte_defense(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    if (!sim->world.remix_world)
        return TR_TICK_OK;
    return WU_UNIMP(sim, 51280, "ChlorophyteDefense remix at %d,%d", x, y);
}

/* WorldGen.Chlorophyte WorldGen.cs:51325. */
static int chlorophyte_ok(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num = 40;
    int32_t num2 = 130;
    int32_t num3 = 35;
    int32_t num4 = 85;
    int32_t num5;
    int32_t k, l;

    if (sim->world.remix_world) {
        num += 5;
        num2 *= 15;
        num3 -= 4;
        num4 -= 8;
    } else if ((double)j < sim->world.rock_layer) {
        num /= 2;
        num2 /= 2;
        num3 = (int32_t)((double)num3 * 1.5);
        num4 = (int32_t)((double)num4 * 1.5);
    }
    num5 = 0;
    for (k = i - num3; k < i + num3; k++) {
        for (l = j - num3; l < j + num3; l++) {
            if (wu_in_world(w, k, l, 0) && wu_active(w, k, l)
                && wu_type(w, k, l) == TR_WU_TILE_CHLOROPHYTE)
                num5++;
        }
    }
    if (num5 > num)
        return 0;
    num5 = 0;
    for (k = i - num4; k < i + num4; k++) {
        for (l = j - num4; l < j + num4; l++) {
            if (wu_in_world(w, k, l, 0) && wu_active(w, k, l)
                && wu_type(w, k, l) == TR_WU_TILE_CHLOROPHYTE)
                num5++;
        }
    }
    if (num5 > num2)
        return 0;
    return 1;
}

/* WorldGen.SpreadInfectionToNearbyTile WorldGen.TML.cs:91. range default 3. */
static int spread_infection_to_nearby_tile(tr_tick_sim_t *sim, int32_t x,
                                           int32_t y, int32_t conversion_type)
{
    const tr_world_t *w = wu_wc(sim);
    int keep;
    int rc;
    int32_t range = 3;

    if (!sim->world.world_gen_allowed_to_spread_infections)
        return TR_TICK_OK;
    if (!sim->world.hard_mode)
        return TR_TICK_OK;
    /* NextBool(2) is Next(2)==0. WorldGen.TML.cs:96. */
    if (sim->world.npc_downed_plant_boss && wu_gen(sim, 2, 96u) == 0)
        return TR_TICK_OK;

    keep = 1;
    while (keep) {
        int32_t test_x;
        int32_t test_y;
        uint16_t pre;

        keep = 0;
        test_x = x + wu_gen_range(sim, -range, range + 1, 103u);
        test_y = y + wu_gen_range(sim, -range, range + 1, 104u);
        if (!wu_in_world(w, test_x, test_y, 10))
            return TR_TICK_OK;
        pre = wu_type(w, test_x, test_y);
        if (!tr_tile_sets_infectable((int32_t)pre))
            return TR_TICK_OK;
        if (nearby_chlorophyte(sim, test_x, test_y)
            && conversion_type != TR_WU_CONV_HALLOW) {
            rc = chlorophyte_defense(sim, test_x, test_y);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
        if (count_near_blocks_type(sim, test_x, test_y, 2, 1,
                                   (uint16_t)TR_WU_TILE_SUNFLOWER) > 0)
            return TR_TICK_OK;
        rc = tr_tick_worldgen_convert_flags(sim, test_x, test_y,
                                            conversion_type, 0, 1, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (pre != wu_type(wu_wc(sim), test_x, test_y))
            keep = (wu_gen(sim, 2, 122u) == 0);
    }
    return TR_TICK_OK;
}

static int hard_crystal_shards(tr_tick_sim_t *sim, int32_t i, int32_t j,
                               uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t num, num2, num3, num4, num5, k, l, style;
    int rc;

    if (!(type > 0 && tr_tile_sets_can_grow_crystal_shards((int32_t)type)
          && ((double)j > sim->world.rock_layer || sim->world.remix_world)
          && wu_gen(sim, 5, 51445u) == 0))
        return TR_TICK_OK;
    num = wu_gen(sim, 4, 51446u);
    num2 = 0;
    num3 = 0;
    switch (num) {
    case 0:
        num2 = -1;
        break;
    case 1:
        num2 = 1;
        break;
    default:
        num3 = (num != 0) ? 1 : -1;
        break;
    }
    if (wu_active(w, i + num2, j + num3))
        return TR_TICK_OK;
    num4 = 0;
    num5 = 6;
    for (k = i - num5; k <= i + num5; k++) {
        for (l = j - num5; l <= j + num5; l++) {
            if (wu_active(w, k, l) && wu_type(w, k, l) == 129)
                num4++;
        }
    }
    if (num4 >= 2)
        return TR_TICK_OK;
    style = wu_gen(sim, 18, 51472u);
    if (wu_gen(sim, 50, 51473u) == 0)
        style = 18 + wu_gen(sim, 6, 51474u);
    rc = tr_tick_place_tile(sim, i + num2, j + num3, 129, 1, 0, -1, style);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int hard_chlorophyte_jungle(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    int32_t num6, num7;
    uint16_t above;
    int rc;

    num6 = i + wu_gen_range(sim, -10, 11, 51484u);
    num7 = j + wu_gen_range(sim, -10, 11, 51485u);
    if (!wu_in_world(w, num6, num7, 2))
        return TR_TICK_OK;
    if (!wu_active(w, num6, num7) || wu_type(w, num6, num7) != 59)
        return TR_TICK_OK;
    if (wu_active(w, num6, num7 - 1)) {
        above = wu_type(w, num6, num7 - 1);
        if (above == 5 || above == 236 || above == 238)
            return TR_TICK_OK;
    }
    if (!chlorophyte_ok(sim, num6, num7))
        return TR_TICK_OK;
    wu_set_type(w, num6, num7, TR_WU_TILE_CHLOROPHYTE);
    rc = tr_tick_square_tile_frame(sim, num6, num7);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int hard_chlorophyte_ore(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    /* Chlorophyte ore / brick growth and purification. WorldGen.cs:51494-51592.
     * TileLoader.Convert / OnTileConverted are vanilla no-ops (no mods). */
    tr_world_t *w = wu_w(sim);
    int32_t num8 = i;
    int32_t num9 = j;
    int flag;
    int rc;

    if (wu_gen(sim, 3, 51497u) != 0) {
        int32_t num10 = wu_gen(sim, 4, 51498u);
        if (num10 == 0)
            num8++;
        if (num10 == 1)
            num8--;
        if (num10 == 2)
            num9++;
        if (num10 == 3)
            num9--;
        if (wu_in_world(w, num8, num9, 2) && wu_active(w, num8, num9)
            && (wu_type(w, num8, num9) == 59 || wu_type(w, num8, num9) == 60)
            && chlorophyte_ok(sim, num8, num9)) {
            wu_set_type(w, num8, num9, TR_WU_TILE_CHLOROPHYTE);
            rc = tr_tick_square_tile_frame(sim, num8, num9);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    flag = 1;
    while (flag) {
        uint16_t t;
        uint16_t to = 0;

        flag = 0;
        num8 = i + wu_main_range(sim, -6, 7, 51522u);
        num9 = j + wu_main_range(sim, -6, 7, 51523u);
        w = wu_w(sim);
        if (!wu_in_world(w, num8, num9, 2) || !wu_active(w, num8, num9))
            continue;
        t = wu_type(w, num8, num9);
        if (t == 661 || t == 662 || t == 23 || t == 199 || t == 2 || t == 477
            || t == 492 || t == 109)
            to = 60;
        else if (t == 0)
            to = 59;
        else if (t == 25 || t == 203)
            to = 1;
        else if (t == 112 || t == 234)
            to = 53;
        else if (t == 398 || t == 399)
            to = 397;
        else if (t == 400 || t == 401)
            to = 396;
        if (to != 0) {
            wu_set_type(w, num8, num9, to);
            rc = tr_tick_square_tile_frame(sim, num8, num9);
            if (rc != TR_TICK_OK)
                return rc;
            flag = 1;
        } else if (t == 24 || t == 201 || t == 32 || t == 352 || t == 636
                   || t == 205) {
            rc = tr_tick_kill_tile(sim, num8, num9);
            if (rc != TR_TICK_OK)
                return rc;
            flag = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_world_hard_update_world(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w;
    uint16_t type;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    w = wu_wc(sim);
    if (!wu_in_array(w, i, j))
        return TR_TICK_OK;
    /* WorldGen.cs:51441. */
    if (!sim->world.hard_mode || wu_inactive(w, i, j))
        return TR_TICK_OK;

    type = wu_type(w, i, j);
    rc = hard_crystal_shards(sim, i, j, type);
    if (rc != TR_TICK_OK)
        return rc;

    if ((double)j > (sim->world.world_surface + sim->world.rock_layer) / 2.0
        || sim->world.remix_world) {
        if (type == 60 && wu_gen(sim, 300, 51483u) == 0) {
            rc = hard_chlorophyte_jungle(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (type == TR_WU_TILE_CHLOROPHYTE || type == TR_WU_TILE_CHLOROPHYTE_BRICK) {
            rc = hard_chlorophyte_ore(sim, i, j);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* WorldGen.cs:51609. TileID.CorruptPlants is 24. */
    if (type == 23 || type == 25 || type == 32 || type == 112 || type == 163
        || type == 400 || type == 398 || type == 636 || type == 661
        || type == 24) {
        rc = spread_infection_to_nearby_tile(sim, i, j, TR_WU_CONV_CORRUPTION);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 199 || type == 200 || type == 201 || type == 203 || type == 205
        || type == 234 || type == 352 || type == 401 || type == 399
        || type == 662) {
        rc = spread_infection_to_nearby_tile(sim, i, j, TR_WU_CONV_CRIMSON);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type != 109 && type != 110 && type != 113 && type != 115 && type != 116
        && type != 117 && type != 164 && type != 402 && type != 403
        && type != 492)
        return TR_TICK_OK;
    return spread_infection_to_nearby_tile(sim, i, j, TR_WU_CONV_HALLOW);
}
