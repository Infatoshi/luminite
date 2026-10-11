/* WorldGen.UpdateWorld_OvergroundTile / UndergroundTile / GrassGrowth.
 * Census WorldGen.cs 53139-55280. Unknown tile-type bodies fail closed. */

#include "world_update_priv.h"
#include "terraria/world/game_mode.h"
#include "terraria/tile_query.h"

#include "terraria/collision_query.h"
#include "terraria/tick_worldgen.h"

#include "terraria/tick_profile.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return tr_tick_square_tile_frame(sim, i, j);
}

/* WorldGen.SolidTileAllowBottomSlope WorldGen.cs:51968. Platforms with
 * topSlope are not reached for sand seashells. OOB is false. */
static int wu_solid_allow_bottom(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t t;
    int s;
    if (!wu_in_array(w, x, y))
        return 0;
    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    if (!wu_solid(sim, t) && !wu_solid_top(sim, t))
        return 0;
    s = wu_slope(w, x, y);
    if (s == 1 || s == 2)
        return 0;
    if (wu_half(w, x, y) || wu_inactive(w, x, y))
        return 0;
    return 1;
}

/* WorldGen.RollRandomSeaShellStyle WorldGen.cs:30657. */
static int32_t roll_seashell_style(tr_tick_sim_t *sim)
{
    int32_t result = wu_gen(sim, 2, 30658u);
    if (wu_gen(sim, 10, 30660u) == 0)
        result = 2;
    if (wu_gen(sim, 10, 30663u) == 0)
        result = 3;
    if (wu_gen(sim, 50, 30666u) == 0)
        result = 4;
    return result;
}

/* WorldGen.PlayerLOS WorldGen.cs:51261. */
static int player_los(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int pl;
    int32_t tx = i * 16;
    int32_t ty = j * 16;

    for (pl = 0; pl < sim->player_count && pl < 255; pl++) {
        const tr_tick_player_t *p = &sim->players[pl];
        int32_t rx, ry, rw, rh;
        if (!p->active)
            continue;
        rx = tr_f64_to_i32((double)p->position.x + (double)p->width * 0.5
                           - (double)sim->world.npc_s_width * 0.6);
        ry = tr_f64_to_i32((double)p->position.y + (double)p->height * 0.5
                           - (double)sim->world.npc_s_height * 0.6);
        rw = tr_f64_to_i32((double)sim->world.npc_s_width * 1.2);
        rh = tr_f64_to_i32((double)sim->world.npc_s_height * 1.2);
        if (tx < rx + rw && rx < tx + 16 && ty < ry + rh && ry < ty + 16)
            return 1;
    }
    return 0;
}

int tr_world_player_los(const tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    return player_los(sim, i, j);
}

/* WorldGen.TryGrowingAbigailsFlower WorldGen.cs 53970-53989 with
 * HasValidGroundForAbigailsFlowerBelowSpot and NoNearbyAbigailsFlower. */
static int try_growing_abigails_flower(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t mx = sim->world.max_tiles_x;
    int32_t my = sim->world.max_tiles_y;
    int32_t num = sim->world.dont_starve_world ? 2 : 1;
    int32_t k;

    if (wu_main(sim, 30, 53972u) != 0)
        return TR_TICK_OK;
    for (k = 0; k < num; k++) {
        int32_t lo_x = i - 10 > 10 ? i - 10 : 10;
        int32_t hi_x = mx - 10 < i + 10 ? mx - 10 : i + 10;
        int32_t lo_y = j - 10 > 10 ? j - 10 : 10;
        int32_t hi_y = my - 10 < j + 10 ? my - 10 : j + 10;
        int32_t num2 = wu_gen_range(sim, lo_x, hi_x, 53980u);
        int32_t num3 = wu_gen_range(sim, lo_y, hi_y, 53981u);
        int ok = 0;
        if (tr_worldgen_in_world(num2, num3, 2, mx, my) && wu_active(w, num2, num3 + 1)) {
            uint16_t t = wu_type(w, num2, num3 + 1);
            if ((t == 70 || t == 633 || tr_tile_sets_conversion_grass((int32_t)t))
                && wu_solid_allow_bottom(sim, num2, num3 + 1))
                ok = 1;
        }
        if (ok) {
            /* NoNearbyAbigailsFlower: Utils.Clamp to [10, max - 11]. */
            int32_t x0 = num2 - 120, x1 = num2 + 120, y0 = num3 - 120, y1 = num3 + 120;
            int32_t a, b;
            if (x0 < 10) x0 = 10;
            if (x0 > mx - 11) x0 = mx - 11;
            if (x1 < 10) x1 = 10;
            if (x1 > mx - 11) x1 = mx - 11;
            if (y0 < 10) y0 = 10;
            if (y0 > my - 11) y0 = my - 11;
            if (y1 < 10) y1 = 10;
            if (y1 > my - 11) y1 = my - 11;
            for (a = x0; a <= x1 && ok; a++)
                for (b = y0; b <= y1; b++)
                    if (wu_active(w, a, b) && wu_type(w, a, b) == 624) {
                        ok = 0;
                        break;
                    }
        }
        if (ok) {
            int placed = 0;
            int rc = tr_tick_place_tile_result(sim, num2, num3, 624, 1, 0, -1, 0, &placed);
            if (rc != TR_TICK_OK)
                return rc;
            if (placed)
                return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

/* WorldGen.PlacePumpkin WorldGen.cs 37511-37555 (tile 254, 2x2). The cells
 * are overwritten without KillTile, as in C#. */
static int place_pumpkin(tr_tick_sim_t *sim, int32_t x, int32_t super_y)
{
    tr_world_t *w = wu_w(sim);
    int32_t num = wu_gen(sim, 6, 37514u) * 36;
    int32_t i, j;
    int flag = 1;

    if (x < 5 || x > sim->world.max_tiles_x - 5 || super_y < 5
        || super_y > sim->world.max_tiles_y - 5)
        return TR_TICK_OK;
    for (i = x - 1; i < x + 1; i++) {
        uint16_t bt;
        for (j = super_y - 1; j < super_y + 1; j++) {
            uint16_t t = wu_type(w, i, j);
            if (wu_active(w, i, j) && t != 3 && t != 73 && t != 113 && t != 110
                && (t != 185 || wu_frame_y(w, i, j) != 0))
                flag = 0;
            if (wu_liq(w, i, j) > 0)
                flag = 0;
        }
        bt = wu_type(w, i, super_y + 1);
        if (!wu_solid_tile(sim, i, super_y + 1)
            || !(bt == 2 || bt == 477 || bt == 109 || bt == 492)
            || tr_tile_sets_conversion_golf_grass((int32_t)bt))
            flag = 0;
    }
    if (!flag)
        return TR_TICK_OK;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 2; j++) {
            int32_t cx = x - 1 + i, cy = super_y - 1 + j;
            wu_set_active(w, cx, cy, 1);
            wu_set_type(w, cx, cy, 254);
            wu_set_frame_x(w, cx, cy, (int16_t)(18 * i));
            wu_set_frame_y(w, cx, cy, (int16_t)(num + 18 * j));
        }
    return TR_TICK_OK;
}

/* WorldGen.GrowPumpkin WorldGen.cs 37558-37603 (type 254): a whole 2x2 on
 * grass ages one stage (frameX += 36) up to stage 4. */
static int grow_pumpkin(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    int32_t num = j, num2, num3, num4 = 0, k, l;
    int flag = 0;

    if (sim->world.world_gen_destroy_object)
        return TR_TICK_OK;
    for (num2 = wu_frame_y(w, i, j) / 18; num2 > 1; num2 -= 2)
        ;
    num -= num2;
    num3 = wu_frame_x(w, i, j) / 18;
    while (num3 > 1) {
        num3 -= 2;
        num4++;
    }
    num3 = i - num3;
    if (num4 >= 4)
        return TR_TICK_OK;
    for (k = num3; k < num3 + 2; k++) {
        uint16_t bt;
        for (l = num; l < num + 2; l++)
            if (!wu_active(w, k, l) || wu_type(w, k, l) != 254
                || wu_frame_x(w, k, l) != (k - num3) * 18 + num4 * 36)
                flag = 1;
        bt = wu_type(w, k, num + 2);
        if (!wu_solid_tile(sim, k, num + 2) || !(bt == 2 || bt == 477 || bt == 109 || bt == 492))
            flag = 1;
    }
    if (flag)
        return TR_TICK_OK;
    for (k = num3; k < num3 + 2; k++)
        for (l = num; l < num + 2; l++)
            if (wu_type(w, k, l) == 254 && wu_active(w, k, l))
                wu_set_frame_x(w, k, l, (int16_t)(wu_frame_x(w, k, l) + 36));
    return TR_TICK_OK;
}

/* WorldGen.CountNearBlocksTypes WorldGen.cs:51405, one type, cap. */
static int count_near_type(const tr_tick_sim_t *sim, int32_t i, int32_t j,
                           int32_t radius, int cap, uint16_t tile_type)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t x0 = i - radius;
    int32_t x1 = i + radius;
    int32_t y0 = j - radius;
    int32_t y1 = j + radius;
    int n = 0;
    int32_t k, l;

    if (x0 < 0) x0 = 0;
    if (x1 > sim->world.max_tiles_x - 1)
        x1 = sim->world.max_tiles_x - 1;
    if (y0 < 0) y0 = 0;
    if (y1 > sim->world.max_tiles_y - 1)
        y1 = sim->world.max_tiles_y - 1;
    for (k = x0; k <= x1; k++) {
        for (l = y0; l <= y1; l++) {
            if (wu_active(w, k, l) && wu_type(w, k, l) == tile_type) {
                n++;
                if (cap > 0 && n >= cap)
                    return n;
            }
        }
    }
    return n;
}

/* WorldGen.GrowSpike WorldGen.cs:30889. */
static int spike_neighbor_count(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                                uint16_t spike)
{
    const tr_world_t *w = wu_wc(sim);
    int n = 0;
    if (wu_active(w, x + 1, y) && wu_type(w, x + 1, y) == spike)
        n++;
    if (wu_active(w, x - 1, y) && wu_type(w, x - 1, y) == spike)
        n++;
    if (wu_active(w, x, y + 1) && wu_type(w, x, y + 1) == spike)
        n++;
    if (wu_active(w, x, y - 1) && wu_type(w, x, y - 1) == spike)
        n++;
    return n;
}

/* WorldGen.GrowCactus WorldGen.cs:40785. */
static int cactus_sand(uint16_t t)
{
    return t == 53 || t == 112 || t == 116 || t == 234;
}

static int cactus_host(uint16_t t)
{
    return cactus_sand(t) || t == 80;
}

static int place_cactus_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    wu_set_active(wu_w(sim), x, y, 1);
    wu_set_type(wu_w(sim), x, y, 80);
    return square_tile_frame(sim, x, y);
}

static int grow_cactus(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = wu_w(sim);
    int32_t num = j;
    int32_t num2 = i;
    int32_t num3 = 0;
    int32_t k, l;

    if (!wu_nactive(w, i, j) || wu_half(w, i, j)
        || (!sim->world.world_gen_gen && wu_slope(w, i, j) != 0)
        || wu_liq(w, i, j - 1) > 0 || !cactus_host(wu_type(w, i, j)))
        return TR_TICK_OK;
    tprof_begin(TPROF_GROW_CACTUS);
    for (k = i - 50; k < i + 50; k++) {
        for (l = j - 25; l < j + 25; l++) {
            if (wu_in_array(w, k, l))
                num3 += (int32_t)wu_liq(w, k, l);
        }
    }
    tprof_end(TPROF_GROW_CACTUS);
    if ((!sim->world.remix_world || !((double)j > sim->world.world_surface))
        && num3 / 255 > 25)
        return TR_TICK_OK;
    if (cactus_sand(wu_type(w, i, j))) {
        int32_t num4 = 0;
        int32_t num5 = 0;
        int32_t m, n;
        if (wu_active(w, i, j - 1) || wu_active(w, i - 1, j - 1)
            || wu_active(w, i + 1, j - 1))
            return TR_TICK_OK;
        for (m = i - 6; m <= i + 6; m++) {
            for (n = j - 3; n <= j + 1; n++) {
                if (!wu_active(w, m, n))
                    continue;
                if (wu_type(w, m, n) == 80) {
                    num4++;
                    if (num4 >= 4)
                        return TR_TICK_OK;
                }
                if (cactus_sand(wu_type(w, m, n)))
                    num5++;
            }
        }
        if (num5 > 10) {
            if (sim->world.world_gen_gen && wu_gen(sim, 2, 40830u) == 0) {
                size_t id = wu_id(w, i, j);
                w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                tr_tick_dirty_xy(i, j);
            }
            return place_cactus_tile(sim, i, j - 1);
        }
        return TR_TICK_OK;
    }
    if (wu_type(w, i, j) != 80)
        return TR_TICK_OK;
    while (wu_active(w, num2, num) && wu_type(w, num2, num) == 80) {
        num++;
        if (!wu_active(w, num2, num) || wu_type(w, num2, num) != 80) {
            if (wu_active(w, num2 - 1, num) && wu_type(w, num2 - 1, num) == 80
                && wu_active(w, num2 - 1, num - 1)
                && wu_type(w, num2 - 1, num - 1) == 80 && num2 >= i)
                num2--;
            if (wu_active(w, num2 + 1, num) && wu_type(w, num2 + 1, num) == 80
                && wu_active(w, num2 + 1, num - 1)
                && wu_type(w, num2 + 1, num - 1) == 80 && num2 <= i)
                num2++;
        }
    }
    num--;
    {
        int32_t num6 = num - j;
        int32_t num7 = i - num2;
        int32_t num8 = 11 - num6;
        int32_t num9 = 0;
        int32_t num10, num11;
        num2 = i - num7;
        num = j;
        for (num10 = num2 - 2; num10 <= num2 + 2; num10++) {
            for (num11 = num - num8; num11 <= num + num6; num11++) {
                if (wu_active(w, num10, num11) && wu_type(w, num10, num11) == 80)
                    num9++;
            }
        }
        if (sim->world.drunk_world) {
            if (num9 >= wu_gen_range(sim, 11, 20, 40870u))
                return TR_TICK_OK;
        } else if (num9 >= wu_gen_range(sim, 11, 13, 40873u)) {
            return TR_TICK_OK;
        }
        num2 = i;
        num = j;
        if (num7 == 0) {
            if (num6 == 0) {
                if (!wu_active(w, num2, num - 1))
                    return place_cactus_tile(sim, num2, num - 1);
                return TR_TICK_OK;
            }
            {
                int flag = 0;
                int flag2 = 0;
                int32_t num12;
                if (wu_active(w, num2, num - 1)
                    && wu_type(w, num2, num - 1) == 80) {
                    if (!wu_active(w, num2 - 1, num)
                        && !wu_active(w, num2 - 2, num + 1)
                        && !wu_active(w, num2 - 1, num - 1)
                        && !wu_active(w, num2 - 1, num + 1)
                        && !wu_active(w, num2 - 2, num))
                        flag = 1;
                    if (!wu_active(w, num2 + 1, num)
                        && !wu_active(w, num2 + 2, num + 1)
                        && !wu_active(w, num2 + 1, num - 1)
                        && !wu_active(w, num2 + 1, num + 1)
                        && !wu_active(w, num2 + 2, num))
                        flag2 = 1;
                }
                num12 = wu_gen(sim, 3, 40902u);
                if (num12 == 0 && flag)
                    return place_cactus_tile(sim, num2 - 1, num);
                if (num12 == 1 && flag2)
                    return place_cactus_tile(sim, num2 + 1, num);
                if (num6 >= wu_gen_range(sim, 2, 8, 40918u))
                    return TR_TICK_OK;
                if (wu_active(w, num2 - 1, num - 1))
                    (void)wu_type(w, num2 - 1, num - 1);
                if ((!wu_active(w, num2 + 1, num - 1)
                     || wu_type(w, num2 + 1, num - 1) != 80)
                    && !wu_active(w, num2, num - 1))
                    return place_cactus_tile(sim, num2, num - 1);
            }
        } else if (!wu_active(w, num2, num - 1) && !wu_active(w, num2, num - 2)
                   && !wu_active(w, num2 + num7, num - 1)
                   && wu_active(w, num2 - num7, num - 1)
                   && wu_type(w, num2 - num7, num - 1) == 80) {
            return place_cactus_tile(sim, num2, num - 1);
        }
    }
    return TR_TICK_OK;
}

/* WorldGen.GrowSpike WorldGen.cs 30897-30984 (30889 is the signature). */
static int grow_spike(tr_tick_sim_t *sim, int32_t i, int32_t j,
                      uint16_t spike_type, uint16_t land_type)
{
    tr_world_t *w = wu_w(sim);
    int32_t num = -1;
    int32_t num2 = i;
    int32_t num3 = j;
    int num4;
    int32_t num5;
    int32_t num6, num7, num8, num9;
    int32_t k, l;
    int flag = 0;
    int rc;
    int32_t dir;

    if (land_type == 23)
        num = 661;
    else if (land_type == 199)
        num = 662;
    num4 = spike_neighbor_count(sim, num2, num3, spike_type);
    if (num4 >= 3 && wu_type(w, i, j) != land_type
        && (int32_t)wu_type(w, i, j) != num)
        return TR_TICK_OK;
    dir = wu_gen(sim, 4, 30919u);
    if (dir == 0)
        num3--;
    else if (dir == 1)
        num3++;
    else if (dir == 2)
        num2--;
    else
        num2++;
    if (!wu_in_array(w, num2, num3) || wu_active(w, num2, num3))
        return TR_TICK_OK;
    num4 = spike_neighbor_count(sim, num2, num3, spike_type);
    if (num4 >= 2)
        return TR_TICK_OK;
    num5 = 7;
    num6 = num2 - num5;
    num7 = num2 + num5;
    num8 = num3 - num5;
    num9 = num3 + num5;
    for (k = num6; k < num7 && !flag; k++) {
        for (l = num8; l < num9; l++) {
            int32_t t;
            int32_t adx;
            int32_t ady;
            if (!wu_in_array(w, k, l) || !wu_in_array(w, k, l - 1))
                continue;
            adx = k - num2;
            if (adx < 0)
                adx = -adx;
            ady = l - num3;
            if (ady < 0)
                ady = -ady;
            if (adx * 2 + ady >= 9)
                continue;
            if (!wu_active(w, k, l))
                continue;
            t = (int32_t)wu_type(w, k, l);
            if (t != (int32_t)land_type && t != num)
                continue;
            if (wu_active(w, k, l - 1) && wu_type(w, k, l - 1) == spike_type
                && wu_liq(w, k, l - 1) == 0) {
                flag = 1;
                break;
            }
        }
    }
    if (!flag)
        return TR_TICK_OK;
    wu_set_type(w, num2, num3, spike_type);
    wu_set_active(w, num2, num3, 1);
    wu_copy_paint(w, num2, num3, i, j);
    rc = square_tile_frame(sim, num2, num3);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int spread_grass(tr_tick_sim_t *sim, int32_t i, int32_t j, int dirt, int grass,
                        int32_t src_x, int32_t src_y)
{
    tr_world_t *w = wu_w(sim);
    int32_t n2, n3, n4, n5;
    int32_t k, l;
    int flag = 1;
    if (!wu_in_world(w, i, j, 10) || !wu_active(w, i, j) || wu_type(w, i, j) != (uint16_t)dirt)
        return 0;
    if (!sim->world.world_gen_gen
        && grass != 199 && grass != 23 && grass != 661 && grass != 662
        && (wu_type(w, i, j) != (uint16_t)dirt || !wu_active(w, i, j)
            || ((double)j >= sim->world.world_surface && dirt == 0))
        && !sim->world.world_gen_grow_grass_underground)
        return 0;
    n2 = i - 1;
    n3 = i + 2;
    n4 = j - 1;
    n5 = j + 2;
    if (n2 < 0) n2 = 0;
    if (n3 > sim->world.max_tiles_x) n3 = sim->world.max_tiles_x;
    if (n4 < 0) n4 = 0;
    if (n5 > sim->world.max_tiles_y) n5 = sim->world.max_tiles_y;
    /* WorldGen.cs 55485-55495. lava() break is the inner y loop only; a
     * later non-solid neighbor can clear flag again. */
    for (k = n2; k < n3; k++) {
        for (l = n4; l < n5; l++) {
            if (!wu_active(w, k, l) || !wu_solid(sim, wu_type(w, k, l)))
                flag = 0;
            if (wu_lava(w, k, l) && wu_liq(w, k, l) > 0) {
                flag = 1;
                break;
            }
        }
    }
    if (flag) return 0;
    if (!tr_tile_sets_can_be_cleared_during_generation((int32_t)wu_type(w, i, j)))
        return 0;
    if ((grass == 23 || grass == 661) && wu_type(w, i, j - 1) == 27) return 0;
    if ((grass == 199 || grass == 662) && wu_type(w, i, j - 1) == 27) return 0;
    if (grass == 109 && wu_type(w, i, j - 1) == 27) return 0;
    wu_set_type(w, i, j, (uint16_t)grass);
    wu_copy_paint(w, i, j, src_x, src_y);
    return 1;
}

/* WorldGen.MossConversion WorldGen.cs:52924-52980. */
static int moss_conversion(const tr_tick_sim_t *sim, int this_type, int other_type)
{
    if (tr_tile_sets_tile_moss_brick(this_type) && other_type == 38)
        return this_type;
    if (wu_moss(sim, (uint16_t)this_type) && other_type == 1)
        return this_type;
    switch (this_type) {
    case 182: return 515;
    case 515: return 182;
    case 180: return 513;
    case 513: return 180;
    case 179: return 512;
    case 512: return 179;
    case 381: return 517;
    case 517: return 381;
    case 534: return 535;
    case 535: return 534;
    case 536: return 537;
    case 537: return 536;
    case 539: return 540;
    case 540: return 539;
    case 625: return 626;
    case 626: return 625;
    case 627: return 628;
    case 628: return 627;
    case 183: return 516;
    case 516: return 183;
    case 181: return 514;
    case 514: return 181;
    default:
        break;
    }
    return 0;
}

/* WorldGen.cs:54426 / 53369. Spread onto stone/brick, then maybe PlaceTile 184. */
static int moss_tick(tr_tick_sim_t *sim, int32_t i, int32_t j,
                     int32_t num, int32_t num2, int32_t num3, int32_t num4)
{
    tr_world_t *w = wu_w(sim);
    int type2 = (int)wu_type(w, i, j);
    int32_t a, b;
    int rc;
    int32_t dest_x, dest_y;
    int dir;
    for (a = num; a < num2; a++) {
        for (b = num3; b < num4; b++) {
            uint16_t t3;
            int num30;
            if ((i == a && j == b) || !wu_active(w, a, b))
                continue;
            t3 = wu_type(w, a, b);
            if (t3 != 1 && t3 != 38)
                continue;
            num30 = moss_conversion(sim, type2, (int)t3);
            if (spread_grass(sim, a, b, (int)t3, num30, i, j)) {
                rc = square_tile_frame(sim, a, b);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }
    if (wu_gen(sim, 6, 54447u) != 0)
        return TR_TICK_OK;
    dest_x = i;
    dest_y = j;
    dir = wu_gen(sim, 4, 54450u);
    if (dir == 0) dest_x--;
    else if (dir == 1) dest_x++;
    else if (dir == 2) dest_y--;
    else dest_y++;
    if (wu_active(w, dest_x, dest_y))
        return TR_TICK_OK;
    rc = tr_tick_place_tile(sim, dest_x, dest_y, 184, 1, 0, -1, 0);
    if (rc != TR_TICK_OK) return rc;
    if (wu_active(wu_w(sim), dest_x, dest_y))
        wu_copy_paint(wu_w(sim), dest_x, dest_y, i, j);
    return TR_TICK_OK;
}

static int place_jungle_plant(tr_tick_sim_t *sim, int32_t x2, int32_t y2,
                              uint16_t type, int style_x, int style_y)
{
    return tr_tick_place_jungle_plant(sim, x2, y2, type, style_x, style_y);
}


/* Main.expertMode (world/game_mode.c). */
static int main_expert_mode(const tr_tick_sim_t *sim)
{
    return tr_main_expert_mode(sim);
}

/* WorldGen.cs 54957-54964 / 54983-54990: no active `type` on the even
 * grid within r of (i, j). The C# break leaves only the inner loop. */
static int no_plant_near(const tr_tick_sim_t *sim, int32_t i, int32_t j,
                         int32_t r, uint16_t type)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t m, n;
    for (m = i - r; m < i + r; m += 2)
        for (n = j - r; n < j + r; n += 2)
            if (m > 1 && m < sim->world.max_tiles_x - 2 && n > 1
                && n < sim->world.max_tiles_y - 2 && wu_active(w, m, n)
                && wu_type(w, m, n) == type)
                return 0;
    return 1;
}

/* WorldGen.GrowMoreVines WorldGen.cs 30990-31017 */
static int grow_more_vines(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num = 4, num2 = 6, num3 = 10, num4 = 60, num5 = 0;
    int32_t i, j;
    tr_collision_query_t cq;
    tprof_begin(TPROF_GROW_VINES);
    if (!wu_in_world(w, x, y, 30)) {
        tprof_end(TPROF_GROW_VINES);
        return 0;
    }
    if (wu_type(w, x, y) == 528) num4 /= 5;
    tr_collision_query_init(&cq, w);
    for (i = x - num; i <= x + num; i++) {
        for (j = y - num2; j <= y + num3; j++) {
            if (!wu_in_array(w, i, j)) continue;
            if (!wu_in_array(w, i, j)) continue;
            if (!tr_tile_sets_is_vine((int32_t)wu_type(w, i, j))) continue;
            num5++;
            if (j > y) {
                int hit = tr_collision_can_hit_line(&cq,
                    (float)(x * 16), (float)(y * 16), 1, 1,
                    (float)(i * 16), (float)(j * 16), 1, 1);
                if (hit) {
                    if (wu_type(w, i, j) != 528)
                        num5 += (j - y) * 2;
                    else
                        num5 += (j - y) * 20;
                }
            }
            if (num5 > num4) {
                tprof_end(TPROF_GROW_VINES);
                return 0;
            }
        }
    }
    tprof_end(TPROF_GROW_VINES);
    return 1;
}

static int grow_alch_set_83(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    /* WorldGen.cs 31095 / 31103. netMode 2 SendTileSquare skipped. */
    wu_set_type(w, x, y, 83);
    return tr_tick_square_tile_frame(sim, x, y);
}

static int grow_alch(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    int rc;
    if (!wu_active(w, x, y)) return TR_TICK_OK;
    if (wu_liq(w, x, y) > 0) {
        int num = wu_frame_x(w, x, y) / 18;
        if ((!wu_lava(w, x, y) || num != 5)
            && (wu_liq_type(w, x, y) != 0 || (num != 1 && num != 4))) {
            rc = tr_tick_kill_tile(sim, x, y);
            if (rc != TR_TICK_OK) return rc;
            return tr_tick_square_tile_frame(sim, x, y);
        }
    }
    if (wu_type(w, x, y) == 82) {
        if (wu_gen(sim, 50, 31084u) == 0) {
            int flag = 0;
            if (wu_frame_x(w, x, y) == 108) {
                if (wu_gen(sim, 2, 31087u) == 0) flag = 1;
            } else {
                flag = 1;
            }
            if (flag)
                return grow_alch_set_83(sim, x, y);
        } else if (sim->world.day_time && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 0 && wu_gen(sim, 50, 31102u) == 0) {
            return grow_alch_set_83(sim, x, y);
        } else if (!sim->world.day_time && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 18 && wu_gen(sim, 50, 31109u) == 0) {
            return grow_alch_set_83(sim, x, y);
        } else if (sim->world.raining && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 72 && wu_gen(sim, 50, 31116u) == 0) {
            return grow_alch_set_83(sim, x, y);
        } else if ((double)y > sim->world.world_surface && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 36 && wu_gen(sim, 50, 31123u) == 0) {
            return grow_alch_set_83(sim, x, y);
        } else if (y > sim->world.max_tiles_y - 200 && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 90 && wu_gen(sim, 50, 31130u) == 0) {
            return grow_alch_set_83(sim, x, y);
        }
    } else if (wu_frame_x(w, x, y) == 36 && wu_gen(sim, 3, 31138u) != 0) {
        /* WorldGen.cs 31138-31150. netMode 2 SendTileSquare skipped. */
        if (wu_type(w, x, y) == 83) {
            if (wu_gen(sim, 2, 31140u) == 0)
                wu_set_type(w, x, y, 84);
        } else if (wu_type(w, x, y) == 84 || wu_gen(sim, 5, 31146u) == 0) {
            wu_set_type(w, x, y, 83);
        }
    } else if (wu_frame_x(w, x, y) == 108 && wu_type(w, x, y) == 83
               && wu_gen(sim, 30, 31152u) == 0) {
        wu_set_type(w, x, y, 84);
        return tr_tick_square_tile_frame(sim, x, y);
    }
    return TR_TICK_OK;
}

static int plant_dye(tr_tick_sim_t *sim, int32_t i, int32_t j, int exotic)
{
    return tr_tick_plant_dye(sim, i, j, exotic);
}

/* WorldGen.TrySpawningTownNPC WorldGen.cs:55294. Body in town_npc.c. */
static int try_spawning_town_npc(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_world_try_spawning_town_npc(sim, x, y);
}

static int infection_wall(tr_tick_sim_t *sim, int32_t i, int32_t j, int wall_dist)
{
    tr_world_t *w = wu_w(sim);
    uint16_t wall = wu_wall(w, i, j);
    uint16_t type = wu_type(w, i, j);
    int active = wu_active(w, i, j);
    if (!sim->world.world_gen_allowed_to_spread_infections) {
        /* SpreadDesertWalls still runs only inside AllowedToSpreadInfections. */
        return TR_TICK_OK;
    }
    if (wall == 81 || wall == 83 || (type == 199 && active)) {
        int32_t n22 = i + wu_gen_range(sim, -2, 3, 53454u);
        int32_t n23 = j + wu_gen_range(sim, -2, 3, 53455u);
        if (wu_in_world(w, n22, n23, 10) && wu_wall(w, n22, n23) >= 63
            && wu_wall(w, n22, n23) <= 68) {
            int flag2 = 0;
            int32_t a, b;
            for (a = i - wall_dist; a < i + wall_dist; a++) {
                for (b = j - wall_dist; b < j + wall_dist; b++) {
                    if (wu_active(w, a, b)) {
                        uint16_t t = wu_type(w, a, b);
                        if (t == 199 || t == 200 || t == 201 || t == 203 || t == 205
                            || t == 234 || t == 352 || t == 662) {
                            flag2 = 1;
                            break;
                        }
                    }
                }
                if (flag2) break;
            }
            if (flag2)
                wu_set_wall(w, n22, n23, 81);
        }
    } else if (wall == 69 || wall == 3 || (type == 23 && active)) {
        int32_t n26 = i + wu_gen_range(sim, -2, 3, 53478u);
        int32_t n27 = j + wu_gen_range(sim, -2, 3, 53479u);
        if (wu_in_world(w, n26, n27, 10) && wu_wall(w, n26, n27) >= 63
            && wu_wall(w, n26, n27) <= 68) {
            int flag3 = 0;
            int32_t a, b;
            for (a = i - wall_dist; a < i + wall_dist; a++) {
                for (b = j - wall_dist; b < j + wall_dist; b++) {
                    if (wu_active(w, a, b)) {
                        uint16_t t = wu_type(w, a, b);
                        if (t == 22 || t == 23 || t == 24 || t == 25 || t == 32
                            || t == 112 || t == 163 || t == 636 || t == 661) {
                            flag3 = 1;
                            break;
                        }
                    }
                }
                if (flag3) break;
            }
            if (flag3)
                wu_set_wall(w, n26, n27, 69);
        }
    } else if (wall == 70 || (type == 109 && active)) {
        int32_t n30 = i + wu_gen_range(sim, -2, 3, 53502u);
        int32_t n31 = j + wu_gen_range(sim, -2, 3, 53503u);
        if ((wu_in_world(w, n30, n31, 10) && wu_wall(w, n30, n31) == 63)
            || wu_wall(w, n30, n31) == 65 || wu_wall(w, n30, n31) == 66
            || wu_wall(w, n30, n31) == 68) {
            int flag4 = 0;
            int32_t a, b;
            for (a = i - wall_dist; a < i + wall_dist; a++) {
                for (b = j - wall_dist; b < j + wall_dist; b++) {
                    if (wu_active(w, a, b)) {
                        uint16_t t = wu_type(w, a, b);
                        if (t == 109 || t == 110 || t == 113 || t == 115 || t == 116
                            || t == 117 || t == 164) {
                            flag4 = 1;
                            break;
                        }
                    }
                }
                if (flag4) break;
            }
            if (flag4)
                wu_set_wall(w, n30, n31, 70);
        }
    }
    if (wu_in_world(w, i, j, 10)
        && (tr_wall_sets_conversion_sandstone((int32_t)wu_wall(w, i, j))
            || (wu_active(w, i, j) && tr_tile_sets_conversion_sandstone((int32_t)wu_type(w, i, j)))
            || tr_wall_sets_conversion_hardened_sand((int32_t)wu_wall(w, i, j)))) {
        int n = 0;
        uint16_t dw = wu_wall(w, i, j);
        uint16_t dt = wu_type(w, i, j);
        if (tr_wall_sets_corrupt((int32_t)dw) || tr_tile_sets_corrupt((int32_t)dt)) n = 1;
        if (tr_wall_sets_hallow((int32_t)dw) || tr_tile_sets_hallow((int32_t)dt)) n = 2;
        if (tr_wall_sets_crimson((int32_t)dw) || tr_tile_sets_crimson((int32_t)dt)) n = 3;
        if (n != 0) {
            /* SpreadDesertWalls WorldGen.cs 55331-55433 (critters lane, WoF
             * hardmode conversion). */
            int32_t n2 = i + wu_gen_range(sim, -2, 3, 55331u);
            int32_t n3 = j + wu_gen_range(sim, -2, 3, 55332u);
            int found = 0;
            if (tr_wall_sets_conversion_pure_sand((int32_t)wu_wall(w, n2, n3))) {
                int32_t a, b;
                for (a = i - wall_dist; a < i + wall_dist && !found; a++) {
                    for (b = j - wall_dist; b < j + wall_dist; b++) {
                        uint16_t t;
                        if (!wu_active(w, a, b))
                            continue;
                        t = wu_type(w, a, b);
                        if ((n == 3 && tr_tile_sets_crimson((int32_t)t))
                            || (n == 2 && tr_tile_sets_hallow((int32_t)t))
                            || (n == 1 && tr_tile_sets_corrupt((int32_t)t))) {
                            found = 1;
                            break;
                        }
                    }
                }
            }
            if (found) {
                int32_t nw = -1;
                uint16_t cur = wu_wall(w, n2, n3);
                if (tr_wall_sets_conversion_sandstone((int32_t)cur))
                    nw = n == 3 ? 221 : n == 2 ? 222 : 220;
                if (tr_wall_sets_conversion_hardened_sand((int32_t)cur))
                    nw = n == 3 ? 218 : n == 2 ? 219 : 217;
                if (nw >= 0 && cur != (uint16_t)nw)
                    wu_set_wall(w, n2, n3, (uint16_t)nw);
            }
        }
    }
    return TR_TICK_OK;
}

static int vine_from_grass(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type)
{
    tr_world_t *w = wu_w(sim);
    int32_t num34 = 1;
    int flag5;
    uint16_t type7;
    int32_t num35;
    int32_t num36;
    int rc;
    uint16_t wall;
    uint16_t wall1;

    /* WorldGen.cs 53529-53573. num34 is forced to 1 after the type-52/382
     * 20/60 assignment. */
    if (!(wu_gen(sim, num34, 53536u) == 0 && grow_more_vines(sim, i, j)
          && !wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)))
        return TR_TICK_OK;

    flag5 = 0;
    type7 = 52;
    if (type == 382)
        type7 = 382;
    else if (type != 52) {
        wall = wu_wall(w, i, j);
        wall1 = wu_wall(w, i, j + 1);
        if (wall == 68 || wall == 65 || wall == 66 || wall == 63)
            type7 = 382;
        else if (wall1 == 68 || wall1 == 65 || wall1 == 66 || wall1 == 63)
            type7 = 382;
        if (sim->world.remix_world && wu_gen(sim, 5, 53548u) == 0)
            type7 = 382;
    }

    for (num35 = j; num35 > j - 10; num35--) {
        if (!wu_in_array(w, i, num35))
            break;
        if (wu_bottom_slope(w, i, num35)) {
            flag5 = 0;
            break;
        }
        if (wu_active(w, i, num35) && wu_type(w, i, num35) == 2
            && !wu_bottom_slope(w, i, num35)) {
            flag5 = 1;
            break;
        }
    }

    if (flag5) {
        num36 = j + 1;
        wu_set_type(w, i, num36, type7);
        wu_set_active(w, i, num36, 1);
        wu_copy_paint(w, i, num36, i, j);
        rc = square_tile_frame(sim, i, num36);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* WorldGen.AttemptToGrowTreeFromSapling WorldGen.cs:53770.
 * The TreeGrowFXCheck after a grow is in the wrapper below. */
static int attempt_grow_tree_from_sapling_inner(tr_tick_sim_t *sim, int32_t x,
                                          int32_t y, int underground)
{
    tr_world_t *w = wu_w(sim);
    uint16_t type;
    int32_t frame_style;
    int32_t tree_type;

    if (!wu_in_world(w, x, y, 2))
        return TR_TICK_OK;
    if (!wu_active(w, x, y))
        return TR_TICK_OK;
    type = wu_type(w, x, y);
    switch (type) {
    case 20:
        frame_style = wu_frame_x(w, x, y) / 54;
        if (frame_style == 10)
            return tr_tick_try_growing_tree_by_type(sim, 634, x, y);
        if (frame_style >= 6 && frame_style <= 9) {
            if (underground)
                return TR_TICK_OK;
            return tr_tick_grow_palm_tree(sim, x, y);
        }
        if (underground)
            return TR_TICK_OK;
        return tr_tick_grow_tree(sim, x, y);
    case 595:
        return tr_tick_try_growing_tree_by_type(sim, 596, x, y);
    case 615:
        return tr_tick_try_growing_tree_by_type(sim, 616, x, y);
    case 590:
        if (!underground)
            return TR_TICK_OK;
        frame_style = wu_frame_x(w, x, y) / 54;
        tree_type = 587;
        switch (frame_style) {
        case 0:
            tree_type = 583;
            break;
        case 1:
            tree_type = 584;
            break;
        case 2:
            tree_type = 585;
            break;
        case 3:
            tree_type = 586;
            break;
        case 4:
            tree_type = 587;
            break;
        case 5:
            tree_type = 588;
            break;
        case 6:
            tree_type = 589;
            break;
        default:
            break;
        }
        return tr_tick_try_growing_tree_by_type(sim, tree_type, x, y);
    default:
        return TR_TICK_OK;
    }
}

/* AttemptToGrowTreeFromSapling's "if (flag && PlayerLOS(x, y))
 * TreeGrowFXCheck(x, y)" on every grow arm. WorldGen.cs 53801-53846. */
static int attempt_grow_tree_from_sapling(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                          int underground)
{
    int rc;
    sim->tree_grown = 0;
    rc = attempt_grow_tree_from_sapling_inner(sim, x, y, underground);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->tree_grown && tr_world_player_los(sim, x, y))
        return tr_tick_tree_grow_fx_check(sim, x, y);
    return TR_TICK_OK;
}

/* Exported for Fertilizer 1019 (Projectile.cs 18011-18021). */
int tr_tick_attempt_grow_tree_from_sapling(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                           int underground)
{
    return attempt_grow_tree_from_sapling(sim, x, y, underground);
}

/* Hang a vine one tile below (i,j) if an origin tile sits within 10 up.
 * WorldGen.cs 53584 / 54142 / 54587. origin_b may equal origin_a. */
static int hang_vine(tr_tick_sim_t *sim, int32_t i, int32_t j,
                     uint16_t origin_a, uint16_t origin_b, uint16_t vine)
{
    tr_world_t *w = wu_w(sim);
    int flag = 0;
    int32_t y;
    int rc;

    for (y = j; y > j - 10; y--) {
        uint16_t t;
        if (!wu_in_array(w, i, y))
            break;
        if (wu_bottom_slope(w, i, y)) {
            flag = 0;
            break;
        }
        t = wu_type(w, i, y);
        if (wu_active(w, i, y) && (t == origin_a || t == origin_b)
            && !wu_bottom_slope(w, i, y)) {
            flag = 1;
            break;
        }
    }
    if (!flag)
        return TR_TICK_OK;
    wu_set_type(w, i, j + 1, vine);
    wu_set_active(w, i, j + 1, 1);
    wu_copy_paint(w, i, j + 1, i, j);
    rc = square_tile_frame(sim, i, j + 1);
    return rc;
}

int tr_world_update_grass_growth(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                 int32_t min_i, int32_t max_i, int32_t min_j,
                                 int32_t max_j, int underground)
{
    const tr_world_t *w = wu_wc(sim);
    uint16_t type;
    (void)min_i;
    (void)max_i;
    (void)max_j;
    if (!wu_in_world(w, i, j, 10)) return TR_TICK_OK;
    type = wu_type(w, i, j);
    if (underground) {
        int max_value = 1;
        int32_t num3 = -1;
        switch (type) {
        case 23:
        case 199:
        case 661:
        case 662:
            if (!sim->world.world_gen_allowed_to_spread_infections)
                return TR_TICK_OK;
            max_value = 2;
            num3 = (type == 23 || type == 661) ? 24 : 201;
            break;
        case 60:
            num3 = 61;
            max_value = 10;
            break;
        case 70:
            num3 = 71;
            max_value = 10;
            break;
        case 633:
            num3 = 637;
            max_value = 2;
            break;
        default:
            break;
        }
        {
            int flag = 0;
            int32_t num = -1;
            int32_t num2 = -1;
            int32_t num5 = -1;
            if (type == 23) { num = 0; num2 = 59; num5 = 661; }
            else if (type == 199) { num = 0; num2 = 59; num5 = 662; }
            else if (type == 661) { num = 59; num2 = 0; num5 = 23; }
            else if (type == 662) { num = 59; num2 = 0; num5 = 199; }
            else if (type == 60) { num = 59; }
            else if (type == 70) { num = 59; }
            else if (type == 633) { num = 57; }
            if (num3 != -1 && !wu_active(w, i, min_j) && wu_gen(sim, max_value, 54912u) == 0) {
                int rc_pt;
                flag = 1;
                rc_pt = tr_tick_place_tile(sim, i, min_j, num3, 1, 0, -1, 0);
                if (rc_pt != TR_TICK_OK)
                    return rc_pt;
                if (wu_active(wu_w(sim), i, min_j))
                    wu_copy_paint(wu_w(sim), i, min_j, i, j);
            }
            if (num != -1) {
                int32_t a, b;
                for (a = min_i; a < max_i; a++) {
                    for (b = min_j; b < max_j; b++) {
                        uint16_t t2;
                        if (!wu_in_world(w, a, b, 10) || (i == a && j == b)
                            || !wu_active(w, a, b))
                            continue;
                        t2 = wu_type(w, a, b);
                        if (t2 == (uint16_t)num) {
                            if (spread_grass(sim, a, b, num, (int)type, i, j)) {
                                int rc = square_tile_frame(sim, a, b);
                                if (rc != TR_TICK_OK) return rc;
                            }
                        } else if (num2 > -1 && num5 > -1 && t2 == (uint16_t)num2) {
                            if (spread_grass(sim, a, b, num2, num5, i, j)) {
                                int rc = square_tile_frame(sim, a, b);
                                if (rc != TR_TICK_OK) return rc;
                            }
                        }
                    }
                }
            }
            if (type == 60) {
                int rcj;
                int32_t style;
                if (flag || wu_gen(sim, 25, 54952u) != 0 || wu_liq(w, i, min_j) != 0)
                    return TR_TICK_OK;
                if (sim->world.hard_mode && sim->world.npc_downed_mech_boss1
                    && sim->world.npc_downed_mech_boss2
                    && sim->world.npc_downed_mech_boss3
                    && wu_gen(sim, 60, 54955u) == 0) {
                    /* Plantera's Bulb. WorldGen.cs 54955-54974. */
                    if (no_plant_near(sim, i, j, 150, 238)) {
                        rcj = place_jungle_plant(sim, i, min_j, 238, 0, 0);
                        if (rcj == TR_TICK_OK)
                            rcj = tr_tick_square_tile_frame(sim, i, min_j);
                        if (rcj == TR_TICK_OK)
                            rcj = tr_tick_square_tile_frame(sim, i + 2, min_j);
                        if (rcj == TR_TICK_OK)
                            rcj = tr_tick_square_tile_frame(sim, i - 1, min_j);
                        if (rcj != TR_TICK_OK)
                            return rcj;
                    }
                }
                {
                    /* Life Fruit. WorldGen.cs 54977-55001. Main.expertMode. */
                    int expert = main_expert_mode(sim);
                    int32_t max_value2 = expert ? 30 : 40;
                    if (sim->world.hard_mode && sim->world.npc_downed_mech_boss_any
                        && wu_gen(sim, max_value2, 54978u) == 0) {
                        if (no_plant_near(sim, i, j, expert ? 50 : 60, 236)) {
                            style = wu_gen(sim, 3, 54994u);
                            rcj = place_jungle_plant(sim, i, min_j, 236, style, 0);
                            if (rcj == TR_TICK_OK)
                                rcj = tr_tick_square_tile_frame(sim, i, min_j);
                            if (rcj == TR_TICK_OK)
                                rcj = tr_tick_square_tile_frame(sim, i + 1, min_j + 1);
                            if (rcj != TR_TICK_OK)
                                return rcj;
                        }
                        return TR_TICK_OK;
                    }
                }
                style = wu_gen(sim, 8, 55004u);
                rcj = place_jungle_plant(sim, i, min_j, 233, style, 0);
                if (rcj != TR_TICK_OK)
                    return rcj;
                if (wu_type(w, i, min_j) != 233)
                    return TR_TICK_OK;
                style = wu_gen(sim, 12, 55013u);
                return place_jungle_plant(sim, i, min_j, 233, style, 1);
            }
            if (type == 70) {
                if (wu_liq(w, i, j - 1) > 0) {
                    int rc_ct = tr_tick_place_cat_tail(sim, i, j - 1);
                    if (rc_ct != TR_TICK_OK) return rc_ct;
                }
                if (wu_gen(sim, 250, 55022u) == 0) {
                    int rc_gt = tr_tick_grow_tree(sim, i, j);
                    if (rc_gt != TR_TICK_OK) return rc_gt;
                }
            }
            return TR_TICK_OK;
        }
    }
    switch (type) {
    case 2:
    case 23:
    case 32:
    case 109:
    case 199:
    case 352:
    case 477:
    case 492:
    case 661:
    case 662:
        if (sim->world.halloween && wu_gen(sim, 75, 55042u) == 0
            && (type == 2 || type == 109)) {
            /* WorldGen.cs 55042-55057: fewer than 6 pumpkins nearby. */
            int32_t a, b, n14 = 0;
            for (a = i - 100; a < i + 100; a += 2)
                for (b = j - 100; b < j + 100; b += 2)
                    if (a > 1 && a < sim->world.max_tiles_x - 2 && b > 1
                        && b < sim->world.max_tiles_y - 2 && wu_active(w, a, b)
                        && wu_type(w, a, b) == 254)
                        n14++;
            if (n14 < 6) {
                int rcp = place_pumpkin(sim, i, min_j);
                if (rcp != TR_TICK_OK)
                    return rcp;
            }
        }
        if (!wu_active(w, i, min_j) && wu_liq(w, i, min_j) == 0) {
            int32_t n17 = -1;
            if (type == 2 && wu_gen(sim, 12, 55061u) == 0) n17 = 3;
            else if (type == 23 && wu_gen(sim, 10, 55063u) == 0) n17 = 24;
            else if (type == 199 && wu_gen(sim, 10, 55065u) == 0) n17 = 201;
            else if (type == 661 && wu_gen(sim, 10, 55067u) == 0) n17 = 24;
            else if (type == 662 && wu_gen(sim, 10, 55069u) == 0) n17 = 201;
            else if (type == 109 && wu_gen(sim, 10, 55071u) == 0) n17 = 110;
            else if (type == 633 && wu_gen(sim, 10, 55073u) == 0) n17 = 637;
            if (n17 != -1) {
                int rc_pt = tr_tick_place_tile(sim, i, min_j, n17, 1, 0, -1, 0);
                if (rc_pt != TR_TICK_OK)
                    return rc_pt;
                if (wu_active(wu_w(sim), i, min_j))
                    wu_copy_paint(wu_w(sim), i, min_j, i, j);
            }
        }
        {
            int32_t a, b;
            int32_t num10 = (int)type;
            int grass;
            int num18 = -1;
            int flag7;
            int allowed = sim->world.world_gen_allowed_to_spread_infections;
            /* WorldGen.cs 55083-55113. Remap before num18 / SquareTileFrame. */
            if (num10 == 32) {
                num10 = 23;
                if (!allowed)
                    return TR_TICK_OK;
            } else if (num10 == 352) {
                num10 = 199;
                if (!allowed)
                    return TR_TICK_OK;
            } else if (num10 == 477) {
                num10 = 2;
            } else if (num10 == 492) {
                num10 = 109;
            }
            grass = num10;
            if (num10 == 23 || num10 == 661) {
                grass = 23;
                num18 = 661;
            }
            if (num10 == 199 || num10 == 662) {
                grass = 199;
                num18 = 662;
            }
            flag7 = allowed && (num10 == 23 || num10 == 199 || num10 == 109
                                || num10 == 492 || num10 == 661 || num10 == 662)
                    && wu_in_world(w, i, j, 10);
            for (a = min_i; a < max_i; a++) {
                for (b = min_j; b < max_j; b++) {
                    uint16_t t2;
                    if (!wu_in_world(w, a, b, 10) || (i == a && j == b)
                        || !wu_active(w, a, b))
                        continue;
                    t2 = wu_type(w, a, b);
                    if (!flag7 && t2 != 0 && (num18 == -1 || t2 != 59))
                        continue;
                    if (t2 == 0 || (num18 > -1 && t2 == 59)
                        || ((num10 == 23 || num10 == 661 || num10 == 199 || num10 == 662)
                            && (t2 == 2 || t2 == 109 || t2 == 477 || t2 == 492))) {
                        spread_grass(sim, a, b, 0, grass, i, j);
                        if (num18 > -1)
                            spread_grass(sim, a, b, 59, num18, i, j);
                        if (allowed && (num10 == 23 || num10 == 199
                                        || num10 == 661 || num10 == 662)) {
                            spread_grass(sim, a, b, 2, grass, i, j);
                            spread_grass(sim, a, b, 109, grass, i, j);
                            spread_grass(sim, a, b, 477, grass, i, j);
                            spread_grass(sim, a, b, 492, grass, i, j);
                            if (num18 > -1)
                                spread_grass(sim, a, b, 60, num18, i, j);
                        }
                        if (wu_type(w, a, b) == (uint16_t)num10
                            || (num18 > -1 && wu_type(w, a, b) == (uint16_t)num18)) {
                            int rc2 = square_tile_frame(sim, a, b);
                            if (rc2 != TR_TICK_OK) return rc2;
                        }
                    }
                    if (t2 == 0 || ((num10 == 109 || num10 == 492)
                                    && (t2 == 2 || t2 == 477 || t2 == 23 || t2 == 199))) {
                        /* WorldGen.cs 55146-55168. */
                        spread_grass(sim, a, b, 0, grass, i, j);
                        if (num10 == 109)
                            spread_grass(sim, a, b, 2, grass, i, j);
                        if (num10 == 492)
                            spread_grass(sim, a, b, 477, grass, i, j);
                        else if (num10 == 109)
                            spread_grass(sim, a, b, 477, 492, i, j);
                        if ((num10 == 492 || num10 == 109) && allowed)
                            spread_grass(sim, a, b, 23, 109, i, j);
                        if ((num10 == 492 || num10 == 109) && allowed)
                            spread_grass(sim, a, b, 199, 109, i, j);
                        if (wu_type(w, a, b) == (uint16_t)num10) {
                            int rc2 = square_tile_frame(sim, a, b);
                            if (rc2 != TR_TICK_OK) return rc2;
                        }
                    }
                }
            }
        }
        return TR_TICK_OK;
    case 70: {
        int32_t a, b;
        if (!wu_inactive(w, i, j)) {
            if (!wu_active(w, i, min_j) && wu_gen(sim, 10, 55181u) == 0) {
                int rc_pt = tr_tick_place_tile(sim, i, min_j, 71, 1, 0, -1, 0);
                if (rc_pt != TR_TICK_OK)
                    return rc_pt;
                if (wu_active(wu_w(sim), i, min_j))
                    wu_copy_paint(wu_w(sim), i, min_j, i, j);
            }
            if (wu_gen(sim, 300, 55190u) == 0) {
                int rc_gt = tr_tick_grow_tree(sim, i, j);
                if (rc_gt != TR_TICK_OK) return rc_gt;
            }
        }
        for (a = min_i; a < max_i; a++) {
            for (b = min_j; b < max_j; b++) {
                if ((i == a && j == b) || !wu_active(w, a, b)
                    || wu_type(w, a, b) != 59)
                    continue;
                if (spread_grass(sim, a, b, 59, 70, i, j)) {
                    int rc2 = square_tile_frame(sim, a, b);
                    if (rc2 != TR_TICK_OK) return rc2;
                }
            }
        }
        return TR_TICK_OK;
    }
    case 60: {
        if (!wu_active(w, i, min_j) && wu_gen(sim, 7, 55217u) == 0) {
            int rc_pt = tr_tick_place_tile(sim, i, min_j, 61, 1, 0, -1, 0);
            if (rc_pt != TR_TICK_OK)
                return rc_pt;
            if (wu_active(wu_w(sim), i, min_j))
                wu_copy_paint(wu_w(sim), i, min_j, i, j);
        } else if (wu_gen(sim, 500, 55225u) == 0
                   && (!wu_active(w, i, min_j) || wu_type(w, i, min_j) == 61
                       || wu_type(w, i, min_j) == 74 || wu_type(w, i, min_j) == 69)) {
            int rc_gt = tr_tick_grow_tree(sim, i, j);
            if (rc_gt != TR_TICK_OK) return rc_gt;
        } else if (wu_gen(sim, 25, 55229u) == 0 && wu_liq(w, i, min_j) == 0) {
            int32_t style = wu_gen(sim, 8, 55230u);
            int rcj = place_jungle_plant(sim, i, min_j, 233, style, 0);
            if (rcj != TR_TICK_OK)
                return rcj;
            if (wu_type(w, i, min_j) == 233) {
                style = wu_gen(sim, 12, 55236u);
                rcj = place_jungle_plant(sim, i, min_j, 233, style, 1);
                if (rcj != TR_TICK_OK)
                    return rcj;
            }
        }
        {
            int32_t a, b;
            for (a = min_i; a < max_i; a++) {
                for (b = min_j; b < max_j; b++) {
                    if ((i == a && j == b) || !wu_active(w, a, b)
                        || wu_type(w, a, b) != 59)
                        continue;
                    if (spread_grass(sim, a, b, 59, 60, i, j)) {
                        int rc2 = square_tile_frame(sim, a, b);
                        if (rc2 != TR_TICK_OK) return rc2;
                    }
                }
            }
        }
        return TR_TICK_OK;
    }
    case 633: {
        int32_t a, b;
        if (!wu_active(w, i, min_j) && wu_gen(sim, 10, 55263u) == 0) {
            int rc_pt = tr_tick_place_tile(sim, i, min_j, 637, 1, 0, -1, 0);
            if (rc_pt != TR_TICK_OK)
                return rc_pt;
            if (wu_active(wu_w(sim), i, min_j))
                wu_copy_paint(wu_w(sim), i, min_j, i, j);
        }
        for (a = min_i; a < max_i; a++) {
            for (b = min_j; b < max_j; b++) {
                if ((i == a && j == b) || !wu_active(w, a, b)
                    || wu_type(w, a, b) != 57)
                    continue;
                if (spread_grass(sim, a, b, 57, 633, i, j)) {
                    int rc2 = square_tile_frame(sim, a, b);
                    if (rc2 != TR_TICK_OK) return rc2;
                }
            }
        }
        return TR_TICK_OK;
    }
    default:
        /* WorldGen.cs 55031-55291: the overground switch has no default;
         * other types do nothing. */
        return TR_TICK_OK;
    }
}

/* WorldGen.OasisPlantWaterCheck(x, y, boost: true). WorldGen.cs 32856-32880. */
static int oasis_plant_water_check_boost(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num = 45 + 4;
    int32_t num2 = 20 + 3;
    int32_t num4 = 0;
    int32_t i, j;
    for (i = x - num; i <= x + num; i++) {
        if (x <= TR_WU_BEACH_DISTANCE || x >= sim->world.max_tiles_x - TR_WU_BEACH_DISTANCE)
            continue;
        for (j = y - num2; j <= y + num2; j++) {
            if (wu_in_world(w, i, j, 0) && !wu_solid_tile(sim, i, j))
                num4 += wu_liq(w, i, j);
        }
    }
    return num4 / 255 >= 20;
}

int tr_world_update_overground_tile(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int check_npc_spawns, int wall_dist)
{
    tr_world_t *w;
    int32_t num, num2, num3, num4;
    uint16_t type;
    int rc;
    if (!sim) return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, i, j)) return TR_TICK_OK;
    num = i - 1;
    num2 = i + 2;
    num3 = j - 1;
    num4 = j + 2;
    if (num < 10) num = 10;
    if (num2 > sim->world.max_tiles_x - 10) num2 = sim->world.max_tiles_x - 10;
    if (num3 < 10) num3 = 10;
    if (num4 > sim->world.max_tiles_y - 10) num4 = sim->world.max_tiles_y - 10;
    type = wu_type(w, i, j);
    if (type == 655) {
        int n, found = 0;
        for (n = 0; n < sim->npc_count && n < TR_TICK_SIM_NPC_CAP; n++) {
            if (sim->npcs[n].active && sim->npcs[n].type == 262) found = 1;
        }
        if (!found) {
            /* WorldGen.cs 53163: Plantera's thorns (655) die once no NPC 262 is
             * alive; KillTile, then the rest reads the new type. */
            rc = tr_tick_kill_tile(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
        }
    }
    if (type == 85) {
        rc = try_growing_abigails_flower(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
    } else if (wu_alch(sim, type)) {
        rc = grow_alch(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
    } else if ((double)j < sim->world.world_surface + 10.0
               && (i < TR_WU_BEACH_DISTANCE || i > sim->world.max_tiles_x - TR_WU_BEACH_DISTANCE)
               && !wu_active(w, i, j)) {
        int32_t num5 = 3000;
        num5 -= (int32_t)(fabsf(sim->world.wind_speed_current) * 1250.f);
        if (sim->world.raining)
            num5 -= (int32_t)(1250.f * sim->world.max_raining);
        if (num5 < 300) num5 = 300;
        if (wu_gen(sim, num5, 53184u) == 0) {
            int32_t k;
            int32_t num6, num7, num8;
            int32_t l, m;
            /* WorldGen.cs:53184 beach seashell / coral. */
            for (k = j; (double)k < sim->world.world_surface + 10.0
                 && !wu_active(w, i, k) && k - j < 15; k++)
                ;
            if (wu_active(w, i, k) && wu_type(w, i, k) == 53
                && wu_solid_allow_bottom(sim, i, k)) {
                k--;
                num6 = wu_gen_range(sim, 2, 5, 53191u);
                num7 = wu_gen_range(sim, 8, 11, 53192u);
                num8 = 0;
                for (l = i - num7; l <= i + num7; l++) {
                    for (m = k - num7; m <= k + num7; m++) {
                        if (wu_active(w, l, m)
                            && (wu_type(w, l, m) == 324
                                || wu_type(w, l, m) == 81))
                            num8++;
                    }
                }
                if (num8 < num6) {
                    if (wu_gen(sim, 2, 53202u) == 0
                        && wu_liq(w, i, k) >= 230) {
                        rc = tr_tick_place_tile(sim, i, k, 81, 1, 0, -1, 0);
                        if (rc != TR_TICK_OK) return rc;
                    } else {
                        rc = tr_tick_place_tile(sim, i, k, 324, 1, 0, -1,
                                                roll_seashell_style(sim));
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        }
    }
    if ((type == 596 || type == 616 || type == 595 || type == 615)
        && (wu_type(w, i, j + 1) == 199 || wu_type(w, i, j + 1) == 23)) {
        /* WorldGen.cs 53217-53221: sakura and willow trees die on evil
         * grass; the rest reads the new type. */
        rc = tr_tick_kill_tile(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
        type = wu_type(w, i, j);
    }
    if ((type == 571 || (type == 60 && wu_liq(w, i, j - 1) > 0))
        && wu_gen(sim, 5, 53223u) == 0
        && (!wu_active(w, i, j - 1)
            || wu_type(w, i, j - 1) == 61
            || wu_type(w, i, j - 1) == 74
            || wu_type(w, i, j - 1) == 518)
        && (type != 60 || wu_gen(sim, 30, 53223u) == 0)) {
        rc = tr_tick_place_bamboo(sim, i, j - 1);
        if (rc != TR_TICK_OK) return rc;
        /* PlaceBamboo bool is ignored for SendTileSquare under netMode 0. */
    }
    if (type == 518) {
        if (wu_liq(w, i, j) == 0
            || ((int)wu_liq(w, i, j) / 16 >= 9 && wu_solid_tile(sim, i, j - 1))
            || (wu_liq(w, i, j - 1) > 0 && wu_active(w, i, j - 1)))
        {
            /* WorldGen.cs 53228: KillTile; netMode 0 sends nothing. */
            rc = tr_tick_kill_tile(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
        } else {
            rc = tr_tick_check_lily_pad(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
        }
    } else if (type == 519) {
        rc = tr_tick_check_cat_tail(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
        if (wu_active(w, i, j) && wu_gen(sim, 8, 53238u) == 0) {
            rc = tr_tick_grow_cat_tail(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
            rc = tr_tick_check_cat_tail(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
        }
    } else if (wu_liq(w, i, j) > 32) {
        if (wu_active(w, i, j)) {
            if (tr_tile_sets_slowly_dies_in_water((int32_t)type)) {
                /* KillTile(i, j). WorldGen.cs 53246; netMode 0 sends
                 * nothing (critters lane, liq-pool-2000). */
                rc = tr_tick_kill_tile(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            } else if (type == 60) {
                tprof_begin(TPROF_GRASS_GROWTH);
                rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 0);
                tprof_end(TPROF_GRASS_GROWTH);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (wu_gen(sim, 600, 53254u) == 0) {
            rc = tr_tick_place_tile(sim, i, j, 518, 1, 0, -1, 0);
            if (rc != TR_TICK_OK) return rc;
        } else if (wu_gen(sim, 600, 53259u) == 0) {
            rc = tr_tick_place_tile(sim, i, j, 519, 1, 0, -1, 0);
            if (rc != TR_TICK_OK) return rc;
        }
    } else if (wu_nactive(w, i, j)) {
        rc = tr_world_hard_update_world(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
        if (wu_main(sim, 3000, 53267u) == 0) {
            rc = plant_dye(sim, i, j, 0);
            if (rc != TR_TICK_OK) return rc;
        } else if (sim->world.hard_mode
                   && ((double)i < (double)sim->world.max_tiles_x * 0.4
                       || (double)i > (double)sim->world.max_tiles_x * 0.6)
                   && wu_main(sim, 15000, 53269u) == 0) {
            rc = plant_dye(sim, i, j, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        type = wu_type(w, i, j);
        if (type == 80) {
            if (wu_gen(sim, 15, 53273u) == 0) {
                rc = grow_cactus(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 529) {
            int oat_ok = 0;
            rc = tr_tick_check_sea_oat(sim, i, j, &oat_ok);
            if (rc != TR_TICK_OK) return rc;
            if (oat_ok && wu_gen(sim, 20, 53277u) == 0) {
                rc = tr_tick_grow_sea_oat(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (tr_tile_sets_conversion_sand((int32_t)type)) {
            if (!wu_active(w, i, num3)) {
                int planted = 0;
                if (wu_gen(sim, 25, 53282u) == 0) {
                    rc = tr_tick_place_oasis_plant(sim, i, num3);
                    if (rc != TR_TICK_OK) return rc;
                }
                if (wu_gen(sim, 20, 53288u) == 0) {
                    rc = tr_tick_plant_sea_oat(sim, i, num3, &planted);
                    if (rc != TR_TICK_OK) return rc;
                }
                if (!planted) {
                    if (i < TR_WU_OCEAN_DISTANCE
                        || i > sim->world.max_tiles_x - TR_WU_OCEAN_DISTANCE) {
                        /* WorldGen.cs:53290 PlaceTile 81 coral. */
                        if (wu_gen(sim, 500, 53290u) == 0) {
                            int32_t num9 = 7;
                            int32_t num10 = 6;
                            int32_t num11 = 0;
                            int32_t n, num12;
                            for (n = i - num9; n <= i + num9; n++) {
                                for (num12 = num3 - num9; num12 <= num3 + num9;
                                     num12++) {
                                    if (wu_active(w, n, num12)
                                        && wu_type(w, n, num12) == 81)
                                        num11++;
                                }
                            }
                            if (num11 < num10
                                && wu_liq(w, i, num3) == 255
                                && wu_liq(w, i, num3 - 1) == 255
                                && wu_liq(w, i, num3 - 2) == 255
                                && wu_liq(w, i, num3 - 3) == 255
                                && wu_liq(w, i, num3 - 4) == 255) {
                                rc = tr_tick_place_tile(sim, i, num3, 81, 1, 0,
                                                        -1, 0);
                                if (rc != TR_TICK_OK)
                                    return rc;
                            }
                        }
                    } else if (i > TR_WU_BEACH_DISTANCE + 20
                               && i < sim->world.max_tiles_x - TR_WU_BEACH_DISTANCE - 20
                               && wu_gen(sim, 300, 53308u) == 0) {
                        rc = grow_cactus(sim, i, j);
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        } else if (type == 530) {
            /* WorldGen.cs 53313-53318: an oasis plant dies without water
             * (OasisPlantWaterCheck(boost: true), WorldGen.cs 32856-32880). */
            if (!oasis_plant_water_check_boost(sim, i, j)) {
                rc = tr_tick_kill_tile(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 147 || type == 161 || type == 163 || type == 164 || type == 200) {
            if (wu_main(sim, 10, 53322u) == 0 && !wu_active(w, i, j + 1)
                && !wu_active(w, i, j + 2)) {
                int32_t num13 = i - 3;
                int32_t num14 = i + 4;
                int32_t num15 = 0;
                int32_t num16;
                for (num16 = num13; num16 < num14; num16++) {
                    if (wu_type(w, num16, j) == 165 && wu_active(w, num16, j))
                        num15++;
                    if (wu_type(w, num16, j + 1) == 165 && wu_active(w, num16, j + 1))
                        num15++;
                    if (wu_type(w, num16, j + 2) == 165 && wu_active(w, num16, j + 2))
                        num15++;
                    if (wu_type(w, num16, j + 3) == 165 && wu_active(w, num16, j + 3))
                        num15++;
                }
                if (num15 < 2) {
                    rc = tr_tick_place_tight(sim, i, j + 1);
                    if (rc != TR_TICK_OK) return rc;
                    rc = square_tile_frame(sim, i, j + 1);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        } else if (type == 254) {
            if (wu_main(sim, (wu_frame_x(w, i, j) + 10) / 10, 53349u) == 0) {
                rc = grow_pumpkin(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 78 || type == 380 || type == 579) {
            /* Planters grow grass plants. WorldGen.cs 53353-53357. */
            if (!wu_active(w, i, num3) && wu_gen(sim, 2, 53353u) == 0) {
                rc = tr_tick_place_tile(sim, i, num3, 3, 1, 0, -1, 0);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (tr_tile_sets_spread_overground((int32_t)type)) {
            tprof_begin(TPROF_GRASS_GROWTH);
            rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 0);
            tprof_end(TPROF_GRASS_GROWTH);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
            if ((type == 32 || type == 352) && wu_gen(sim, 3, 53362u) == 0) {
                rc = grow_spike(sim, i, j, (uint16_t)type,
                                (uint16_t)(type == 32 ? 23 : 199));
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (wu_moss(sim, type) || tr_tile_sets_tile_moss_brick((int32_t)type)) {
            if (wu_gen_double(sim, 53370u) < 0.5) {
                rc = moss_tick(sim, i, j, num, num2, num3, num4);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 20) {
            if (wu_gen(sim, 20, 53420u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 595) {
            if (wu_gen(sim, 5, 53424u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 615) {
            if (wu_gen(sim, 5, 53428u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 3 && wu_gen(sim, 20, 53431u) == 0) {
            if (wu_frame_x(w, i, j) != 144) {
                wu_set_type(w, i, j, 73);
            }
        } else if (type == 110 && wu_gen(sim, 20, 53438u) == 0
                   && wu_frame_x(w, i, j) < 144) {
            wu_set_type(w, i, j, 113);
        }
    } else {
        if (wu_wall(w, i, j) == 62 && wu_liq(w, i, j) == 0) {
            if (wu_gen(sim, 10, 54687u) == 0) {
                int32_t span = wu_gen_range(sim, 2, 4, 54690u);
                int32_t k, l, flag = 0;
                for (k = i - span; k <= i + span && !flag; k++) {
                    for (l = j - span; l <= j + span; l++) {
                        if (wu_solid_tile(sim, k, l)) {
                            flag = 1;
                            break;
                        }
                    }
                }
                if (flag && !wu_active(w, i, j)) {
                    rc = tr_tick_place_tile(sim, i, j, 51, 1, 0, -1, 0);
                    if (rc != TR_TICK_OK) return rc;
                    rc = tr_tick_tile_frame(sim, i, j);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        }
        if (check_npc_spawns) {
            int rc_npc = try_spawning_town_npc(sim, i, j);
            if (rc_npc != TR_TICK_OK) return rc_npc;
        }
    }
    tprof_begin(TPROF_INFECTION);
    rc = infection_wall(sim, i, j, wall_dist);
    tprof_end(TPROF_INFECTION);
    if (rc != TR_TICK_OK) return rc;
    if (wu_nactive(w, i, j)) {
        type = wu_type(w, i, j);
        if (type == 2 || type == 52 || type == 382
            || (type == 192 && wu_gen(sim, 10, 53530u) == 0)) {
            rc = vine_from_grass(sim, i, j, type);
            if (rc != TR_TICK_OK) return rc;
        } else if (type == 61 && wu_gen(sim, 3, 53575u) == 0
                   && wu_frame_x(w, i, j) < 144) {
            if (wu_main(sim, 4, 53576u) == 0)
                wu_set_frame_x(w, i, j, (int16_t)(162 + wu_gen(sim, 8, 53577u) * 18));
            wu_set_type(w, i, j, 74);
        }
        type = wu_type(w, i, j);
        if ((type == 60 || type == 62) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 62) ? 10 : 30;
            if (wu_gen(sim, mv, 53589u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 60, 60, 62);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 528) ? 7 : 70;
            if (wu_gen(sim, mv, 53619u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 70, 70, 528);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 109 || type == 115) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 115) ? 20 : 60;
            if (wu_gen(sim, mv, 53649u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 109, 109, 115);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 23 || type == 661 || type == 636) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 636) ? 20 : 60;
            if (wu_gen(sim, mv, 53679u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 23, 661, 636);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 199 || type == 662 || type == 205) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 205) ? 20 : 60;
            if (wu_gen(sim, mv, 53709u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 199, 662, 205);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 638) ? 7 : 70;
            if (wu_gen(sim, mv, 53739u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 633, 633, 638);
                if (rc != TR_TICK_OK) return rc;
            }
        }
    }
    if (!sim->world.remix_world && sim->world.dont_starve_world
        && (float)wu_main(sim, 200, 53766u) < 100.f * sim->world.max_raining
        && sim->world.max_raining >= 0.2f)
        return WU_UNIMP(sim, 53767, "DontStarveTryWateringTile");
    return TR_TICK_OK;
}

int tr_world_update_underground_tile(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                     int check_npc_spawns, int wall_dist)
{
    tr_world_t *w;
    int32_t num, num2, num3, num4;
    uint16_t type;
    int rc;
    if (!sim) return TR_TICK_ERR_ARG;
    w = wu_w(sim);
    if (!wu_in_array(w, i, j)) return TR_TICK_OK;
    num = i - 1;
    num2 = i + 2;
    num3 = j - 1;
    num4 = j + 2;
    if (num < 10) num = 10;
    if (num2 > sim->world.max_tiles_x - 10) num2 = sim->world.max_tiles_x - 10;
    if (num3 < 10) num3 = 10;
    if (num4 > sim->world.max_tiles_y - 10) num4 = sim->world.max_tiles_y - 10;
    type = wu_type(w, i, j);
    if (type == 655) {
        int n, found = 0;
        for (n = 0; n < sim->npc_count && n < TR_TICK_SIM_NPC_CAP; n++) {
            if (sim->npcs[n].active && sim->npcs[n].type == 262) found = 1;
        }
        if (!found) {
            /* WorldGen.cs 54092: Plantera's thorns (655) die once no NPC 262 is
             * alive; KillTile, then the rest reads the new type. */
            rc = tr_tick_kill_tile(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
        }
    }
    if (wu_alch(sim, type)) {
        rc = grow_alch(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
    } else if (wu_nactive(w, i, j)) {
        rc = tr_world_hard_update_world(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
        if (wu_main(sim, 2500, 54103u) == 0) {
            rc = plant_dye(sim, i, j, 0);
            if (rc != TR_TICK_OK) return rc;
        } else if (sim->world.hard_mode && wu_main(sim, 10000, 54105u) == 0) {
            rc = plant_dye(sim, i, j, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        type = wu_type(w, i, j);
        if (type == 519) {
            rc = tr_tick_check_cat_tail(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
            if (wu_active(w, i, j) && wu_gen(sim, 2, 54110u) == 0) {
                rc = tr_tick_grow_cat_tail(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
                rc = tr_tick_check_cat_tail(sim, i, j);
                if (rc != TR_TICK_OK) return rc;
            }
        }
        if (type == 549) {
            rc = tr_tick_grow_check_seaweed(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
        } else if (type == 53 && !wu_top_slope(w, i, j) && !wu_half(w, i, j)
                   && !wu_active(w, i, j - 1) && wu_gen(sim, 20, 54119u) == 0) {
            rc = tr_tick_grow_check_seaweed(sim, i, j);
            if (rc != TR_TICK_OK) return rc;
        } else if (tr_tile_sets_spread_underground((int32_t)type)) {
            tprof_begin(TPROF_GRASS_GROWTH);
            rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 1);
            tprof_end(TPROF_GRASS_GROWTH);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
            if ((type == 32 || type == 352) && wu_gen(sim, 3, 54125u) == 0) {
                rc = grow_spike(sim, i, j, (uint16_t)type,
                                (uint16_t)(type == 32 ? 23 : 199));
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 61 && wu_gen(sim, 3, 54132u) == 0) {
            if (wu_frame_x(w, i, j) < 144) {
                if (wu_main(sim, 4, 54134u) == 0)
                    wu_set_frame_x(w, i, j, (int16_t)(162 + wu_gen(sim, 8, 54135u) * 18));
                wu_set_type(w, i, j, 74);
            }
        } else if ((type == 60 || type == 62) && wu_gen(sim, 5, 54142u) == 0
                   && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                rc = hang_vine(sim, i, j, 60, 60, 62);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 638) ? 7 : 70;
                if (wu_gen(sim, mv, 54174u) == 0) {
                    rc = hang_vine(sim, i, j, 633, 633, 638);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        } else if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 528) ? 7 : 70;
                if (wu_gen(sim, mv, 54206u) == 0) {
                    rc = hang_vine(sim, i, j, 70, 70, 528);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        } else if ((type == 661 || type == 636) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 636) ? 7 : 70;
                if (wu_gen(sim, mv, 54238u) == 0) {
                    rc = hang_vine(sim, i, j, 23, 661, 636);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        } else if ((type == 662 || type == 205) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 205) ? 7 : 70;
                if (wu_gen(sim, mv, 54270u) == 0) {
                    rc = hang_vine(sim, i, j, 199, 662, 205);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        } else if ((type == 60 || type == 62) && wu_gen(sim, 80, 54296u) == 0
                   && !player_los(sim, i, j)) {
            int flag6 = 1;
            int32_t num15 = j;
            int32_t k;
            if (type == 60)
                num15++;
            for (k = i; k < i + 2; k++) {
                int32_t num16 = num15 - 1;
                int32_t l;
                if (!wu_solid_tile(sim, k, num16) || wu_bottom_slope(w, k, num16))
                    flag6 = 0;
                if (wu_liq(w, k, num16) > 0
                    || tr_wall_sets_main_wall_house((int32_t)wu_wall(w, k, num16)))
                    flag6 = 0;
                if (!flag6)
                    break;
                for (l = num15; l < num15 + 2; l++) {
                    if ((wu_active(w, k, l)
                         && (!wu_cut(sim, wu_type(w, k, l))
                             || wu_type(w, k, l) == 444))
                        || wu_lava(w, k, l))
                        flag6 = 0;
                    if (!flag6)
                        break;
                }
                if (!flag6)
                    break;
            }
            if (flag6 && count_near_type(sim, i, j, 20, 1, 444) > 0)
                flag6 = 0;
            if (flag6) {
                int32_t m, n;
                int32_t num17, num18;
                for (m = i; m < i + 2; m++) {
                    size_t id;
                    if (!wu_in_array(w, m, num15 - 1))
                        continue;
                    id = wu_id(wu_w(sim), m, num15 - 1);
                    wu_w(sim)->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                    wu_w(sim)->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                    tr_tick_dirty_xy(m, num15 - 1);
                    for (n = num15; n < num15 + 2; n++) {
                        if (wu_active(w, m, n)) {
                            rc = tr_tick_kill_tile(sim, m, n); /* WorldGen.cs 54333 */
                            if (rc != TR_TICK_OK) return rc;
                        }
                    }
                }
                for (num17 = i; num17 < i + 2; num17++) {
                    for (num18 = num15; num18 < num15 + 2; num18++) {
                        wu_set_active(wu_w(sim), num17, num18, 1);
                        wu_set_type(wu_w(sim), num17, num18, 444);
                        wu_set_frame_x(wu_w(sim), num17, num18,
                                       (int16_t)((num17 - i) * 18));
                        wu_set_frame_y(wu_w(sim), num17, num18,
                                       (int16_t)((num18 - num15) * 18));
                    }
                }
            }
        } else if (type == 396 && wu_gen(sim, 80, 54351u) == 0) {
            int flag7 = 1;
            int32_t num19 = j - 1;
            int32_t num20;
            if (!player_los(sim, i, j)) {
                for (num20 = i; num20 < i + 2; num20++) {
                    int32_t num21 = num19 + 1;
                    int32_t num22;
                    if (!wu_solid_tile(sim, num20, num21)
                        || wu_top_slope(w, num20, num21))
                        flag7 = 0;
                    if (wu_liq(w, num20, num21) > 0
                        || tr_wall_sets_main_wall_house((int32_t)wu_wall(w, num20, num21)))
                        flag7 = 0;
                    if (!flag7)
                        break;
                    for (num22 = num19 - 2; num22 < num19; num22++) {
                        if ((wu_active(w, num20, num22)
                             && (!wu_cut(sim, wu_type(w, num20, num22))
                                 || wu_type(w, num20, num22) == 485))
                            || wu_lava(w, num20, num22))
                            flag7 = 0;
                        if (!flag7)
                            break;
                    }
                    if (!flag7)
                        break;
                }
                if (flag7) {
                    int32_t k, l;
                    int32_t x0 = i - 20;
                    int32_t x1 = i + 20;
                    int32_t y0 = j - 20;
                    int32_t y1 = j + 20;
                    int n2 = 0;
                    if (x0 < 0) x0 = 0;
                    if (x1 > sim->world.max_tiles_x - 1)
                        x1 = sim->world.max_tiles_x - 1;
                    if (y0 < 0) y0 = 0;
                    if (y1 > sim->world.max_tiles_y - 1)
                        y1 = sim->world.max_tiles_y - 1;
                    for (k = x0; k <= x1; k++) {
                        for (l = y0; l <= y1; l++) {
                            if (wu_active(w, k, l) && wu_type(w, k, l) == 485) {
                                n2++;
                                if (n2 >= 1) {
                                    flag7 = 0;
                                    k = x1 + 1;
                                    break;
                                }
                            }
                        }
                    }
                }
                if (flag7) {
                    int flag8 = 1;
                    int32_t n23;
                    for (n23 = -1; n23 >= -3; n23--) {
                        if (wu_active(w, i, j + n23)) {
                            flag8 = 0;
                            break;
                        }
                    }
                    if (flag8) {
                        /* WorldGen.cs 54390: antlion larva, style genRand.Next(4). */
                        int32_t style485 = wu_gen(sim, 4, 54390u);
                        rc = tr_tick_place_tile(sim, i, j - 1, 485, 1, 0, -1, style485);
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        } else if (type == 69) {
            rc = grow_spike(sim, i, j, 69, 60);
            if (rc != TR_TICK_OK) return rc;
        } else if (type == 147 || type == 161 || type == 163 || type == 164 || type == 200) {
            if (wu_main(sim, 10, 54400u) == 0 && !wu_active(w, i, j + 1)
                && !wu_active(w, i, j + 2)) {
                int32_t num24 = i - 3;
                int32_t num25 = i + 4;
                int32_t num26 = 0;
                int32_t num27;
                /* WorldGen.cs:54400 icicle PlaceTight. */
                for (num27 = num24; num27 < num25; num27++) {
                    if (wu_type(w, num27, j) == 165 && wu_active(w, num27, j))
                        num26++;
                    if (wu_type(w, num27, j + 1) == 165 && wu_active(w, num27, j + 1))
                        num26++;
                    if (wu_type(w, num27, j + 2) == 165 && wu_active(w, num27, j + 2))
                        num26++;
                    if (wu_type(w, num27, j + 3) == 165 && wu_active(w, num27, j + 3))
                        num26++;
                }
                if (num26 < 2) {
                    rc = tr_tick_place_tight(sim, i, j + 1);
                    if (rc != TR_TICK_OK) return rc;
                    /* WorldGen.cs:54420 SquareTileFrame after PlaceTight. */
                    rc = square_tile_frame(sim, i, j + 1);
                    if (rc != TR_TICK_OK) return rc;
                    /* netMode == 2 SendTileSquare skipped. */
                }
            }
        } else if (wu_moss(sim, type) || tr_tile_sets_tile_moss_brick((int32_t)type)) {
            rc = moss_tick(sim, i, j, num, num2, num3, num4);
            if (rc != TR_TICK_OK) return rc;
        } else if (type == 20) {
            if (wu_gen(sim, 5, 54475u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 590) {
            if (wu_gen(sim, 5, 54479u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 595) {
            if (wu_gen(sim, 5, 54483u) == 0) {
                rc = attempt_grow_tree_from_sapling(sim, i, j, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else if (type == 615 && wu_gen(sim, 5, 54486u) == 0) {
            rc = attempt_grow_tree_from_sapling(sim, i, j, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (wu_wall(w, i, j) == 62 && wu_liq(w, i, j) == 0) {
            if (wu_gen(sim, 10, 54687u) == 0) {
                int32_t span = wu_gen_range(sim, 2, 4, 54690u);
                int32_t k, l, flag = 0;
                for (k = i - span; k <= i + span && !flag; k++) {
                    for (l = j - span; l <= j + span; l++) {
                        if (wu_solid_tile(sim, k, l)) {
                            flag = 1;
                            break;
                        }
                    }
                }
                if (flag && !wu_active(w, i, j)) {
                    rc = tr_tick_place_tile(sim, i, j, 51, 1, 0, -1, 0);
                    if (rc != TR_TICK_OK) return rc;
                    rc = tr_tick_tile_frame(sim, i, j);
                    if (rc != TR_TICK_OK) return rc;
                }
            }
        }
        if (check_npc_spawns) {
            int rc_npc = try_spawning_town_npc(sim, i, j);
            if (rc_npc != TR_TICK_OK) return rc_npc;
        }
    }
    tprof_begin(TPROF_INFECTION);
    rc = infection_wall(sim, i, j, wall_dist);
    tprof_end(TPROF_INFECTION);
    if (rc != TR_TICK_OK) return rc;
    if (!wu_nactive(w, i, j))
        return TR_TICK_OK;
    type = wu_type(w, i, j);
    if (type == 61 && wu_gen(sim, 3, 54578u) == 0 && wu_frame_x(w, i, j) < 144) {
        if (wu_main(sim, 4, 54579u) == 0)
            wu_set_frame_x(w, i, j, (int16_t)(162 + wu_gen(sim, 8, 54580u) * 18));
        wu_set_type(w, i, j, 74);
    }
    type = wu_type(w, i, j);
    if ((type == 60 || type == 62) && grow_more_vines(sim, i, j)) {
        int32_t mv = (type == 62) ? 10 : 30;
        if (wu_gen(sim, mv, 54592u) != 0 || wu_active(w, i, j + 1) || wu_lava(w, i, j + 1))
            return TR_TICK_OK;
        return hang_vine(sim, i, j, 60, 60, 62);
    }
    if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
        int32_t mv = (type == 638) ? 7 : 70;
        if (wu_gen(sim, mv, 54623u) != 0 || wu_active(w, i, j + 1) || wu_lava(w, i, j + 1))
            return TR_TICK_OK;
        return hang_vine(sim, i, j, 633, 633, 638);
    }
    if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
        int32_t mv = (type == 528) ? 7 : 70;
        if (wu_gen(sim, mv, 54655u) != 0 || wu_active(w, i, j + 1) || wu_lava(w, i, j + 1))
            return TR_TICK_OK;
        return hang_vine(sim, i, j, 70, 70, 528);
    }
    (void)check_npc_spawns;
    return TR_TICK_OK;
}
