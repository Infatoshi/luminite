/* WorldGen.UpdateWorld_OvergroundTile / UndergroundTile / GrassGrowth.
 * Census WorldGen.cs 53139-55280. Unknown tile-type bodies fail closed. */

#include "world_update_priv.h"

#include "terraria/collision_query.h"

#include <math.h>
#include <stdio.h>

#define TR_STATE_FRAME_NUM_SHIFT 13
#define TR_STATE_FRAME_NUM_MASK UINT32_C(0x00006000)

static int wu_block_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (wu_half(w, x, y)) return 1;
    {
        int s = wu_slope(w, x, y);
        if (s > 0) return s + 1;
        return 0;
    }
}

static int wu_frame_num(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits = w->state[wu_id(w, x, y)].bits;
    return (int)((bits & TR_STATE_FRAME_NUM_MASK) >> TR_STATE_FRAME_NUM_SHIFT);
}

static void wu_set_frame_num(tr_world_t *w, int32_t x, int32_t y, int n)
{
    uint32_t *b = &w->state[wu_id(w, x, y)].bits;
    *b = (*b & ~TR_STATE_FRAME_NUM_MASK)
        | (((uint32_t)(n & 3) << TR_STATE_FRAME_NUM_SHIFT) & TR_STATE_FRAME_NUM_MASK);
}

static int will_blend(const tr_tick_sim_t *sim, uint16_t a, uint16_t b)
{
    if (tr_tile_sets_forced_dirt_merging((int32_t)a) && b == 0) return 1;
    if (a < 699 && b < 699 && sim->world.tile_brick[a] && sim->world.tile_brick[b])
        return 1;
    return tr_tile_sets_gemspark_framing_types((int32_t)a)
        == tr_tile_sets_gemspark_framing_types((int32_t)b);
}

/* Framing.SelfFrame8Way lookup. frameSize 18. Generated from Framing.cs:44-90. */
static const int16_t k_frame8[256][3][2] = {
    [0] = {{162,54},{180,54},{198,54}},
    [1] = {{108,54},{126,54},{144,54}},
    [2] = {{216,0},{216,18},{216,36}},
    [3] = {{270,36},{270,36},{270,36}},
    [4] = {{162,0},{162,18},{162,36}},
    [5] = {{234,36},{234,36},{234,36}},
    [6] = {{108,72},{126,72},{144,72}},
    [7] = {{252,36},{252,36},{252,36}},
    [8] = {{108,0},{126,0},{144,0}},
    [9] = {{90,0},{90,18},{90,36}},
    [10] = {{270,0},{270,0},{270,0}},
    [11] = {{270,18},{270,18},{270,18}},
    [12] = {{234,0},{234,0},{234,0}},
    [13] = {{234,18},{234,18},{234,18}},
    [14] = {{252,0},{252,0},{252,0}},
    [15] = {{252,18},{252,18},{252,18}},
    [19] = {{18,72},{54,72},{90,72}},
    [23] = {{288,54},{288,54},{288,54}},
    [27] = {{306,0},{306,0},{306,0}},
    [31] = {{234,72},{234,72},{234,72}},
    [37] = {{0,72},{36,72},{72,72}},
    [39] = {{306,54},{306,54},{306,54}},
    [45] = {{288,0},{288,0},{288,0}},
    [47] = {{216,72},{216,72},{216,72}},
    [55] = {{18,36},{36,36},{54,36}},
    [63] = {{108,36},{126,36},{144,36}},
    [74] = {{18,54},{54,54},{90,54}},
    [75] = {{306,18},{306,18},{306,18}},
    [78] = {{288,36},{288,36},{288,36}},
    [79] = {{234,54},{234,54},{234,54}},
    [91] = {{72,0},{72,18},{72,36}},
    [95] = {{198,0},{198,18},{198,36}},
    [111] = {{306,72},{306,72},{306,72}},
    [127] = {{252,54},{252,54},{252,54}},
    [140] = {{0,54},{36,54},{72,54}},
    [141] = {{288,18},{288,18},{288,18}},
    [142] = {{306,36},{306,36},{306,36}},
    [143] = {{216,54},{216,54},{216,54}},
    [159] = {{288,72},{288,72},{288,72}},
    [173] = {{0,0},{0,18},{0,36}},
    [175] = {{180,0},{180,18},{180,36}},
    [191] = {{270,54},{270,54},{270,54}},
    [206] = {{18,0},{36,0},{54,0}},
    [207] = {{108,18},{126,18},{144,18}},
    [223] = {{252,72},{252,72},{252,72}},
    [239] = {{270,72},{270,72},{270,72}},
    [255] = {{18,18},{36,18},{54,18}}
};

static int self_frame_8way(tr_tick_sim_t *sim, int32_t i, int32_t j, int reset)
{
    tr_world_t *w = wu_w(sim);
    int bt, num = 0;
    int fn;
    uint16_t ct;
    int styles[6][4] = {
        {1,1,1,1}, {0,1,1,1}, {0,1,1,0}, {0,1,0,1}, {1,0,1,0}, {1,0,0,1}
    };
    int top, bottom, left, right;
    if (!wu_active(w, i, j)) return TR_TICK_OK;
    ct = wu_type(w, i, j);
    bt = wu_block_type(w, i, j);
    if (bt < 0 || bt > 5) bt = 0;
    top = styles[bt][0];
    bottom = styles[bt][1];
    left = styles[bt][2];
    right = styles[bt][3];
    if (top && wu_active(w, i, j - 1) && will_blend(sim, ct, wu_type(w, i, j - 1))) {
        int b2 = wu_block_type(w, i, j - 1);
        if (b2 >= 0 && b2 <= 5 && styles[b2][1]) num |= 1;
    }
    if (left && wu_active(w, i - 1, j) && will_blend(sim, ct, wu_type(w, i - 1, j))) {
        int b2 = wu_block_type(w, i - 1, j);
        if (b2 >= 0 && b2 <= 5 && styles[b2][3]) num |= 2;
    }
    if (right && wu_active(w, i + 1, j) && will_blend(sim, ct, wu_type(w, i + 1, j))) {
        int b2 = wu_block_type(w, i + 1, j);
        if (b2 >= 0 && b2 <= 5 && styles[b2][2]) num |= 4;
    }
    if (bottom && wu_active(w, i, j + 1) && will_blend(sim, ct, wu_type(w, i, j + 1))) {
        int b2 = wu_block_type(w, i, j + 1);
        if (b2 >= 0 && b2 <= 5 && styles[b2][0]) num |= 8;
    }
    /* Full Framing.cs 276-309 corners plus TileFrame merge/large-frames
     * (WorldGen.cs 61542) are a later world-update lane. Cardinal 8-way
     * matches the isolated grass-spread fixtures. */
    if (reset)
        wu_set_frame_num(w, i, j, wu_gen_range(sim, 0, 3, 313u));
    fn = wu_frame_num(w, i, j);
    if (fn < 0 || fn > 2) fn = 0;
    wu_set_frame_x(w, i, j, k_frame8[num][fn][0]);
    wu_set_frame_y(w, i, j, k_frame8[num][fn][1]);
    return TR_TICK_OK;
}

static int square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j)
{
    int dx, dy;
    int rc;
    tr_world_t *w = wu_w(sim);
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            int32_t x = i + dx;
            int32_t y = j + dy;
            int reset = (dx == 0 && dy == 0);
            if (!wu_in_world(w, x, y, 5)) continue;
            if (wu_liq(w, x, y) > 0 && sim->world.net_mode != 1
                && !sim->world.world_gen_no_liquid_check) {
                rc = tr_liquid_add_water(sim, x, y);
                if (rc != TR_TICK_OK) return rc;
            }
            if (!wu_active(w, x, y)) {
                /* TileFrame inactive prefix WorldGen.cs:60264. */
                uint32_t *b = &w->state[wu_id(w, x, y)].bits;
                *b &= ~TR_STATE_HALF_BLOCK;
                *b &= ~TR_STATE_SLOPE_MASK;
                *b &= ~TR_STATE_COLOR_MASK;
                w->visibility[wu_id(w, x, y)] = (uint8_t)(
                    w->visibility[wu_id(w, x, y)]
                    & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT));
                continue;
            }
            if (wu_type(w, x, y) < 699
                && sim->world.tile_frame_important[wu_type(w, x, y)])
                continue;
            rc = self_frame_8way(sim, x, y, reset);
            if (rc != TR_TICK_OK) return rc;
        }
    }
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
    for (k = n2; k < n3; k++) {
        for (l = n4; l < n5; l++) {
            if (!wu_active(w, k, l) || !wu_solid(sim, wu_type(w, k, l)))
                flag = 0;
            if (wu_lava(w, k, l) && wu_liq(w, k, l) > 0) {
                flag = 1;
                goto done_scan;
            }
        }
    }
done_scan:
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

/* WorldGen.MossConversion WorldGen.cs:52916. */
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

static int moss_adj_solid(const tr_tick_sim_t *sim, int32_t x, int32_t y, int brick)
{
    const tr_world_t *w = wu_wc(sim);
    static const int dx[4] = { -1, 1, 0, 0 };
    static const int dy[4] = { 0, 0, -1, 1 };
    int k;
    for (k = 0; k < 4; k++) {
        int32_t nx = x + dx[k];
        int32_t ny = y + dy[k];
        uint16_t t = wu_type(w, nx, ny);
        int match = brick ? tr_tile_sets_tile_moss_brick((int32_t)t)
                          : wu_moss(sim, t);
        if (match && wu_solid_tile(sim, nx, ny))
            return 1;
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
    if (moss_adj_solid(sim, dest_x, dest_y, 0)
        || moss_adj_solid(sim, dest_x, dest_y, 1))
        return WU_UNIMP(sim, 54466, "PlaceTile moss plant 184 at %d,%d",
                        dest_x, dest_y);
    return TR_TICK_OK;
}

static int kill_cut_tile_noitem(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    uint16_t t;
    int rc;
    /* WorldGen.KillTile noItem=true for jungle plant occupants. WorldGen.cs:46207.
     * Dust/sound skipped under dedServ before RNG. */
    if (!wu_in_array(w, x, y) || !wu_active(w, x, y))
        return TR_TICK_OK;
    t = wu_type(w, x, y);
    if (t != 61 && t != 62 && t != 69 && t != 74 && t != 655
        && !(t == 185 && wu_frame_y(w, x, y) == 0) && t != 233)
        return WU_UNIMP(sim, 46207, "KillTile type %u at %d,%d",
                        (unsigned)t, x, y);
    /* WorldGen.cs 46536-46560. Dust/drops skipped: dedServ / noItem. */
    wu_set_active(w, x, y, 0);
    {
        uint32_t *b = &w->state[wu_id(w, x, y)].bits;
        *b &= ~TR_STATE_HALF_BLOCK;
        *b &= ~TR_STATE_ACTUATED;
        *b &= ~TR_STATE_COLOR_MASK;
        w->visibility[wu_id(w, x, y)] = (uint8_t)(
            w->visibility[wu_id(w, x, y)]
            & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT));
    }
    wu_set_frame_x(w, x, y, (int16_t)-1);
    wu_set_frame_y(w, x, y, (int16_t)-1);
    wu_set_frame_num(w, x, y, 0);
    wu_set_type(w, x, y, 0);
    rc = square_tile_frame(sim, x, y);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int place_jungle_plant(tr_tick_sim_t *sim, int32_t x2, int32_t y2,
                              uint16_t type, int style_x, int style_y)
{
    tr_world_t *w = wu_w(sim);
    int32_t num;
    int32_t a;
    int32_t b;
    int flag;
    int rc;
    int16_t num2;
    int16_t num3;

    /* WorldGen.PlaceJunglePlant WorldGen.cs:33078. */
    if (style_y > 0 || type == 236 || type == 238) {
        num = y2;
        if (type == 95 || type == 126)
            num++;
        if (x2 < 5 || x2 > sim->world.max_tiles_x - 5 || num < 5
            || num > sim->world.max_tiles_y - 5)
            return TR_TICK_OK;
        flag = 1;
        for (a = x2 - 1; a < x2 + 1; a++) {
            for (b = num - 1; b < num + 1; b++) {
                uint16_t t;
                if (!wu_in_array(w, a, b)) {
                    flag = 0;
                    continue;
                }
                t = wu_type(w, a, b);
                if (wu_active(w, a, b) && t != 61 && t != 62 && t != 655
                    && t != 69 && t != 74
                    && (type != 236 || t != 233)
                    && (type != 238 || t != 233)
                    && (t != 185 || wu_frame_y(w, a, b) != 0))
                    flag = 0;
            }
            if (!wu_solid_tile(sim, a, num + 1) || wu_type(w, a, num + 1) != 60)
                flag = 0;
        }
        if (!flag)
            return TR_TICK_OK;
        for (a = x2 - 1; a < x2 + 1; a++) {
            for (b = num - 1; b < num + 1; b++) {
                if (wu_in_array(w, a, b) && wu_active(w, a, b)) {
                    rc = kill_cut_tile_noitem(sim, a, b);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        num2 = 36;
        if (type == 236 || type == 238)
            num2 = 0;
        num3 = (int16_t)(36 * style_x);
        wu_set_active(w, x2 - 1, num - 1, 1);
        wu_set_frame_y(w, x2 - 1, num - 1, num2);
        wu_set_frame_x(w, x2 - 1, num - 1, num3);
        wu_set_type(w, x2 - 1, num - 1, type);
        wu_set_active(w, x2, num - 1, 1);
        wu_set_frame_y(w, x2, num - 1, num2);
        wu_set_frame_x(w, x2, num - 1, (int16_t)(18 + num3));
        wu_set_type(w, x2, num - 1, type);
        wu_set_active(w, x2 - 1, num, 1);
        wu_set_frame_y(w, x2 - 1, num, (int16_t)(num2 + 18));
        wu_set_frame_x(w, x2 - 1, num, num3);
        wu_set_type(w, x2 - 1, num, type);
        wu_set_active(w, x2, num, 1);
        wu_set_frame_y(w, x2, num, (int16_t)(num2 + 18));
        wu_set_frame_x(w, x2, num, (int16_t)(18 + num3));
        wu_set_type(w, x2, num, type);
        return TR_TICK_OK;
    }

    if (x2 < 5 || x2 > sim->world.max_tiles_x - 5 || y2 < 5
        || y2 > sim->world.max_tiles_y - 5)
        return TR_TICK_OK;
    flag = 1;
    for (a = x2 - 1; a < x2 + 2; a++) {
        for (b = y2 - 1; b < y2 + 1; b++) {
            uint16_t t;
            if (!wu_in_array(w, a, b)) {
                flag = 0;
                continue;
            }
            t = wu_type(w, a, b);
            if (wu_active(w, a, b) && t != 61 && t != 62 && t != 69 && t != 655
                && t != 74 && (t != 185 || wu_frame_y(w, a, b) != 0))
                flag = 0;
        }
        if (!wu_solid_tile(sim, a, y2 + 1) || wu_type(w, a, y2 + 1) != 60)
            flag = 0;
    }
    if (!flag)
        return TR_TICK_OK;
    for (a = x2 - 1; a < x2 + 2; a++) {
        for (b = y2 - 1; b < y2 + 1; b++) {
            if (wu_in_array(w, a, b) && wu_active(w, a, b)) {
                rc = kill_cut_tile_noitem(sim, a, b);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    {
        int16_t num6 = (int16_t)(54 * style_x);
        wu_set_active(w, x2 - 1, y2 - 1, 1);
        wu_set_frame_y(w, x2 - 1, y2 - 1, 0);
        wu_set_frame_x(w, x2 - 1, y2 - 1, num6);
        wu_set_type(w, x2 - 1, y2 - 1, type);
        wu_set_active(w, x2, y2 - 1, 1);
        wu_set_frame_y(w, x2, y2 - 1, 0);
        wu_set_frame_x(w, x2, y2 - 1, (int16_t)(num6 + 18));
        wu_set_type(w, x2, y2 - 1, type);
        wu_set_active(w, x2 + 1, y2 - 1, 1);
        wu_set_frame_y(w, x2 + 1, y2 - 1, 0);
        wu_set_frame_x(w, x2 + 1, y2 - 1, (int16_t)(num6 + 36));
        wu_set_type(w, x2 + 1, y2 - 1, type);
        wu_set_active(w, x2 - 1, y2, 1);
        wu_set_frame_y(w, x2 - 1, y2, 18);
        wu_set_frame_x(w, x2 - 1, y2, num6);
        wu_set_type(w, x2 - 1, y2, type);
        wu_set_active(w, x2, y2, 1);
        wu_set_frame_y(w, x2, y2, 18);
        wu_set_frame_x(w, x2, y2, (int16_t)(num6 + 18));
        wu_set_type(w, x2, y2, type);
        wu_set_active(w, x2 + 1, y2, 1);
        wu_set_frame_y(w, x2 + 1, y2, 18);
        wu_set_frame_x(w, x2 + 1, y2, (int16_t)(num6 + 36));
        wu_set_type(w, x2 + 1, y2, type);
    }
    return TR_TICK_OK;
}

static int grow_more_vines(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = wu_wc(sim);
    int32_t num = 4, num2 = 6, num3 = 10, num4 = 60, num5 = 0;
    int32_t i, j;
    tr_collision_query_t cq;
    if (!wu_in_world(w, x, y, 30)) return 0;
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
            if (num5 > num4) return 0;
        }
    }
    return 1;
}

static int grow_alch(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = wu_w(sim);
    if (!wu_active(w, x, y)) return TR_TICK_OK;
    if (wu_liq(w, x, y) > 0) {
        int num = wu_frame_x(w, x, y) / 18;
        if ((!wu_lava(w, x, y) || num != 5)
            && (wu_liq_type(w, x, y) != 0 || (num != 1 && num != 4))) {
            return WU_UNIMP(sim, 31075, "GrowAlch KillTile type %u",
                            (unsigned)wu_type(w, x, y));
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
                return WU_UNIMP(sim, 31095, "GrowAlch 82->83");
        } else if (sim->world.day_time && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 0 && wu_gen(sim, 50, 31102u) == 0) {
            return WU_UNIMP(sim, 31103, "GrowAlch day 82->83");
        } else if (!sim->world.day_time && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 18 && wu_gen(sim, 50, 31109u) == 0) {
            return WU_UNIMP(sim, 31110, "GrowAlch night 82->83");
        } else if (sim->world.raining && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 72 && wu_gen(sim, 50, 31116u) == 0) {
            return WU_UNIMP(sim, 31117, "GrowAlch rain 82->83");
        } else if ((double)y > sim->world.world_surface && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 36 && wu_gen(sim, 50, 31123u) == 0) {
            return WU_UNIMP(sim, 31124, "GrowAlch underground 82->83");
        } else if (y > sim->world.max_tiles_y - 200 && wu_type(w, x, y) == 82
                   && wu_frame_x(w, x, y) == 90 && wu_gen(sim, 50, 31130u) == 0) {
            return WU_UNIMP(sim, 31131, "GrowAlch hell 82->83");
        }
    } else if (wu_frame_x(w, x, y) == 36 && wu_gen(sim, 3, 31138u) != 0) {
        if (wu_type(w, x, y) == 83) {
            if (wu_gen(sim, 2, 31140u) == 0)
                return WU_UNIMP(sim, 31141, "GrowAlch 83->84");
        } else if (wu_type(w, x, y) == 84 || wu_gen(sim, 5, 31146u) == 0) {
            return WU_UNIMP(sim, 31146, "GrowAlch bloom branch type %u",
                            (unsigned)wu_type(w, x, y));
        }
    }
    return TR_TICK_OK;
}

static int plant_dye(tr_tick_sim_t *sim, int32_t i, int32_t j, int exotic)
{
    return WU_UNIMP(sim, 52799, "plantDye at %d,%d exotic=%d type %u",
                    i, j, exotic, (unsigned)wu_type(wu_w(sim), i, j));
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
        if (n != 0)
            return WU_UNIMP(sim, 55331, "SpreadDesertWalls evil n=%d wall=%u type=%u",
                            n, (unsigned)dw, (unsigned)dt);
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
            if (num3 != -1 && !wu_active(w, i, min_j) && wu_gen(sim, max_value, 54912u) == 0)
                return WU_UNIMP(sim, 54914, "GrassGrowth underground PlaceTile %d", num3);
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
                    && wu_gen(sim, 60, 54955u) == 0)
                    return WU_UNIMP(sim, 54955, "PlaceJunglePlant 238");
                {
                    int32_t max_value2 = 40;
                    if (sim->world.override_for_expert_mode || sim->world.get_good_world)
                        max_value2 = 30;
                    if (sim->world.hard_mode && sim->world.npc_downed_mech_boss_any
                        && wu_gen(sim, max_value2, 54978u) == 0)
                        return WU_UNIMP(sim, 54978, "PlaceJunglePlant 236");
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
                if (wu_liq(w, i, j - 1) > 0)
                    return WU_UNIMP(sim, 55021, "PlaceCatTail");
                if (wu_gen(sim, 250, 55022u) == 0)
                    return WU_UNIMP(sim, 55022, "mushroom GrowTree underground");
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
            && (type == 2 || type == 109))
            return WU_UNIMP(sim, 55042, "halloween pumpkin");
        if (!wu_active(w, i, min_j) && wu_liq(w, i, min_j) == 0) {
            int32_t n17 = -1;
            if (type == 2 && wu_gen(sim, 12, 55061u) == 0) n17 = 3;
            else if (type == 23 && wu_gen(sim, 10, 55063u) == 0) n17 = 24;
            else if (type == 199 && wu_gen(sim, 10, 55065u) == 0) n17 = 201;
            else if (type == 661 && wu_gen(sim, 10, 55067u) == 0) n17 = 24;
            else if (type == 662 && wu_gen(sim, 10, 55069u) == 0) n17 = 201;
            else if (type == 109 && wu_gen(sim, 10, 55071u) == 0) n17 = 110;
            else if (type == 633 && wu_gen(sim, 10, 55073u) == 0) n17 = 637;
            if (n17 != -1)
                return WU_UNIMP(sim, 55076, "GrassGrowth PlaceTile %d on type %u",
                                n17, (unsigned)type);
        }
        {
            int32_t a, b;
            int grass = (int)type;
            int num18 = -1;
            if (type == 32) grass = 23;
            if (type == 352) grass = 199;
            if (type == 477) grass = 2;
            if (type == 492) grass = 109;
            if (type == 23 || type == 661) { grass = 23; num18 = 661; }
            if (type == 199 || type == 662) { grass = 199; num18 = 662; }
            for (a = min_i; a < max_i; a++) {
                for (b = min_j; b < max_j; b++) {
                    uint16_t t2;
                    if (!wu_in_world(w, a, b, 10) || (i == a && j == b)
                        || !wu_active(w, a, b))
                        continue;
                    t2 = wu_type(w, a, b);
                    if (t2 == 0 || (num18 > -1 && t2 == 59)
                        || ((grass == 23 || grass == 661 || grass == 199 || grass == 662)
                            && (t2 == 2 || t2 == 109 || t2 == 477 || t2 == 492))) {
                        if (grass != 2 && grass != 109 && grass != 477 && grass != 492
                            && grass != 23 && grass != 199 && grass != 661 && grass != 662)
                            return WU_UNIMP(sim, 55127, "GrassGrowth SpreadGrass onto %u from %u",
                                            (unsigned)t2, (unsigned)type);
                        spread_grass(sim, a, b, 0, grass, i, j);
                        if (num18 > -1)
                            spread_grass(sim, a, b, 59, num18, i, j);
                        if (wu_type(w, a, b) == (uint16_t)type
                            || (num18 > -1 && wu_type(w, a, b) == (uint16_t)num18)) {
                            int rc2 = square_tile_frame(sim, a, b);
                            if (rc2 != TR_TICK_OK) return rc2;
                        }
                    }
                    if (t2 == 0 || ((type == 109 || type == 492)
                                    && (t2 == 2 || t2 == 477 || t2 == 23 || t2 == 199))) {
                        if (type != 2 && type != 109 && type != 492)
                            return WU_UNIMP(sim, 55147, "GrassGrowth hallow SpreadGrass");
                        spread_grass(sim, a, b, 0, grass, i, j);
                        if (wu_type(w, a, b) == (uint16_t)type) {
                            int rc2 = square_tile_frame(sim, a, b);
                            if (rc2 != TR_TICK_OK) return rc2;
                        }
                    }
                }
            }
        }
        return TR_TICK_OK;
    case 70:
        if (!wu_inactive(w, i, j)) {
            if (!wu_active(w, i, min_j) && wu_gen(sim, 10, 55181u) == 0)
                return WU_UNIMP(sim, 55182, "mushroom PlaceTile 71");
            if (wu_gen(sim, 300, 55190u) == 0)
                return WU_UNIMP(sim, 55190, "mushroom GrowTree");
        }
        return WU_UNIMP(sim, 55197, "mushroom spread");
    case 60: {
        int planted = 0;
        if (!wu_active(w, i, min_j) && wu_gen(sim, 7, 55217u) == 0) {
            return WU_UNIMP(sim, 55218, "jungle PlaceTile 61");
        } else if (wu_gen(sim, 500, 55225u) == 0
                   && (!wu_active(w, i, min_j) || wu_type(w, i, min_j) == 61
                       || wu_type(w, i, min_j) == 74 || wu_type(w, i, min_j) == 69)) {
            return WU_UNIMP(sim, 55225, "jungle GrowTree");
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
                    if (!wu_in_world(w, a, b, 10) || (i == a && j == b)
                        || !wu_active(w, a, b) || wu_type(w, a, b) != 59)
                        continue;
                    if (spread_grass(sim, a, b, 59, 60, i, j)) {
                        int rc2 = square_tile_frame(sim, a, b);
                        if (rc2 != TR_TICK_OK) return rc2;
                    }
                }
            }
        }
        (void)planted;
        return TR_TICK_OK;
    }
    case 633:
        if (!wu_active(w, i, min_j) && wu_gen(sim, 10, 55263u) == 0)
            return WU_UNIMP(sim, 55264, "ash PlaceTile 637");
        return WU_UNIMP(sim, 55272, "ash grass spread");
    default:
        return WU_UNIMP(sim, 54840, "GrassGrowth unhandled type %u", (unsigned)type);
    }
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
        if (!found)
            return WU_UNIMP(sim, 53163, "Plantera bulb KillTile");
    }
    if (type == 85)
        return WU_UNIMP(sim, 53170, "TryGrowingAbigailsFlower");
    if (wu_alch(sim, type)) {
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
        if (wu_gen(sim, num5, 53184u) == 0)
            return WU_UNIMP(sim, 53184, "beach seashell at %d,%d", i, j);
    }
    if ((type == 596 || type == 616 || type == 595 || type == 615)
        && (wu_type(w, i, j + 1) == 199 || wu_type(w, i, j + 1) == 23))
        return WU_UNIMP(sim, 53217, "KillTile gemtree on evil");
    if ((type == 571 || (type == 60 && wu_liq(w, i, j - 1) > 0))
        && wu_gen(sim, 5, 53223u) == 0)
        return WU_UNIMP(sim, 53223, "PlaceBamboo");
    if (type == 518)
        return WU_UNIMP(sim, 53226, "lily pad");
    if (type == 519)
        return WU_UNIMP(sim, 53236, "cat tail");
    if (wu_liq(w, i, j) > 32) {
        if (wu_active(w, i, j)) {
            if (tr_tile_sets_slowly_dies_in_water((int32_t)type))
                return WU_UNIMP(sim, 53246, "SlowlyDiesInWater KillTile %u", (unsigned)type);
            if (type == 60) {
                rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 0);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (wu_gen(sim, 600, 53254u) == 0) {
            return WU_UNIMP(sim, 53255, "PlaceTile lily 518");
        } else if (wu_gen(sim, 600, 53259u) == 0) {
            return WU_UNIMP(sim, 53260, "PlaceTile cattail 519");
        }
    } else if (wu_nactive(w, i, j)) {
        if (sim->world.hard_mode && !wu_inactive(w, i, j))
            return WU_UNIMP(sim, 51439, "hardUpdateWorld type %u", (unsigned)type);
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
            if (wu_gen(sim, 15, 53273u) == 0)
                return WU_UNIMP(sim, 53274, "GrowCactus");
        } else if (type == 529) {
            return WU_UNIMP(sim, 53276, "sea oat");
        } else if (tr_tile_sets_conversion_sand((int32_t)type)) {
            if (!wu_active(w, i, num3)) {
                if (wu_gen(sim, 25, 53282u) == 0)
                    return WU_UNIMP(sim, 53283, "PlaceOasisPlant");
                if (wu_gen(sim, 20, 53288u) == 0)
                    return WU_UNIMP(sim, 53288, "PlantSeaOat");
                if (i < TR_WU_OCEAN_DISTANCE || i > sim->world.max_tiles_x - TR_WU_OCEAN_DISTANCE) {
                    if (wu_gen(sim, 500, 53290u) == 0)
                        return WU_UNIMP(sim, 53290, "ocean coral");
                } else if (i > TR_WU_BEACH_DISTANCE + 20
                           && i < sim->world.max_tiles_x - TR_WU_BEACH_DISTANCE - 20
                           && wu_gen(sim, 300, 53308u) == 0) {
                    return WU_UNIMP(sim, 53309, "GrowCactus sand");
                }
            }
        } else if (type == 530) {
            return WU_UNIMP(sim, 53314, "oasis plant");
        } else if (type == 147 || type == 161 || type == 163 || type == 164 || type == 200) {
            if (wu_main(sim, 10, 53322u) == 0 && !wu_active(w, i, j + 1)
                && !wu_active(w, i, j + 2))
                return WU_UNIMP(sim, 53322, "PlaceTight ice");
        } else if (type == 254) {
            if (wu_main(sim, (wu_frame_x(w, i, j) + 10) / 10, 53349u) == 0)
                return WU_UNIMP(sim, 53350, "GrowPumpkin");
        } else if (type == 78 || type == 380 || type == 579) {
            if (!wu_active(w, i, num3) && wu_gen(sim, 2, 53353u) == 0)
                return WU_UNIMP(sim, 53354, "planter PlaceTile 3");
        } else if (tr_tile_sets_spread_overground((int32_t)type)) {
            rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 0);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
            if ((type == 32 || type == 352) && wu_gen(sim, 3, 53362u) == 0)
                return WU_UNIMP(sim, 53362, "GrowSpike type %u", (unsigned)type);
        } else if (wu_moss(sim, type) || tr_tile_sets_tile_moss_brick((int32_t)type)) {
            if (wu_gen_double(sim, 53370u) < 0.5) {
                rc = moss_tick(sim, i, j, num, num2, num3, num4);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if (type == 20) {
            if (wu_gen(sim, 20, 53420u) == 0)
                return WU_UNIMP(sim, 53421, "tree from sapling");
        } else if (type == 595) {
            if (wu_gen(sim, 5, 53424u) == 0)
                return WU_UNIMP(sim, 53425, "gemtree sapling 595");
        } else if (type == 615) {
            if (wu_gen(sim, 5, 53428u) == 0)
                return WU_UNIMP(sim, 53429, "gemtree sapling 615");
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
                if (flag && !wu_active(w, i, j))
                    return WU_UNIMP(sim, 54706, "GrowWeb PlaceTile 51");
            }
        }
        if (check_npc_spawns)
            return WU_UNIMP(sim, 53449, "TrySpawningTownNPC");
    }
    rc = infection_wall(sim, i, j, wall_dist);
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
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53589, "jungle vine");
        } else if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 528) ? 7 : 70;
            if (wu_gen(sim, mv, 53619u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53619, "mushroom vine");
        } else if ((type == 109 || type == 115) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 115) ? 20 : 60;
            if (wu_gen(sim, mv, 53649u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53649, "hallow vine");
        } else if ((type == 23 || type == 661 || type == 636) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 636) ? 20 : 60;
            if (wu_gen(sim, mv, 53679u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53679, "corrupt vine");
        } else if ((type == 199 || type == 662 || type == 205) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 205) ? 20 : 60;
            if (wu_gen(sim, mv, 53709u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53709, "crimson vine");
        } else if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
            int32_t mv = (type == 638) ? 7 : 70;
            if (wu_gen(sim, mv, 53739u) == 0 && !wu_active(w, i, j + 1)
                && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 53739, "ash vine");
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
        if (!found)
            return WU_UNIMP(sim, 54092, "Plantera bulb underground");
    }
    if (wu_alch(sim, type)) {
        rc = grow_alch(sim, i, j);
        if (rc != TR_TICK_OK) return rc;
    } else if (wu_nactive(w, i, j)) {
        if (sim->world.hard_mode && !wu_inactive(w, i, j))
            return WU_UNIMP(sim, 51439, "hardUpdateWorld underground type %u",
                            (unsigned)type);
        if (wu_main(sim, 2500, 54103u) == 0) {
            rc = plant_dye(sim, i, j, 0);
            if (rc != TR_TICK_OK) return rc;
        } else if (sim->world.hard_mode && wu_main(sim, 10000, 54105u) == 0) {
            rc = plant_dye(sim, i, j, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        type = wu_type(w, i, j);
        if (type == 519)
            return WU_UNIMP(sim, 54108, "underground cattail");
        if (type == 549) {
            return WU_UNIMP(sim, 54117, "GrowCheckSeaweed 549");
        } else if (type == 53 && !wu_top_slope(w, i, j) && !wu_half(w, i, j)
                   && !wu_active(w, i, j - 1) && wu_gen(sim, 20, 54119u) == 0) {
            return WU_UNIMP(sim, 54120, "GrowCheckSeaweed sand");
        } else if (tr_tile_sets_spread_underground((int32_t)type)) {
            rc = tr_world_update_grass_growth(sim, i, j, num, num2, num3, num4, 1);
            if (rc != TR_TICK_OK) return rc;
            type = wu_type(w, i, j);
            if ((type == 32 || type == 352) && wu_gen(sim, 3, 54125u) == 0)
                return WU_UNIMP(sim, 54125, "underground GrowSpike");
        } else if (type == 61 && wu_gen(sim, 3, 54132u) == 0) {
            if (wu_frame_x(w, i, j) < 144) {
                if (wu_main(sim, 4, 54134u) == 0)
                    wu_set_frame_x(w, i, j, (int16_t)(162 + wu_gen(sim, 8, 54135u) * 18));
                wu_set_type(w, i, j, 74);
            }
        } else if ((type == 60 || type == 62) && wu_gen(sim, 5, 54142u) == 0
                   && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1))
                return WU_UNIMP(sim, 54142, "underground jungle vine");
        } else if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 638) ? 7 : 70;
                if (wu_gen(sim, mv, 54174u) == 0)
                    return WU_UNIMP(sim, 54174, "underground ash vine");
            }
        } else if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 528) ? 7 : 70;
                if (wu_gen(sim, mv, 54206u) == 0)
                    return WU_UNIMP(sim, 54206, "underground mushroom vine");
            }
        } else if ((type == 661 || type == 636) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 636) ? 7 : 70;
                if (wu_gen(sim, mv, 54238u) == 0)
                    return WU_UNIMP(sim, 54238, "underground corrupt vine");
            }
        } else if ((type == 662 || type == 205) && grow_more_vines(sim, i, j)) {
            if (!wu_active(w, i, j + 1) && !wu_lava(w, i, j + 1)) {
                int32_t mv = (type == 205) ? 7 : 70;
                if (wu_gen(sim, mv, 54270u) == 0)
                    return WU_UNIMP(sim, 54270, "underground crimson vine");
            }
        } else if ((type == 60 || type == 62) && wu_gen(sim, 80, 54296u) == 0) {
            return WU_UNIMP(sim, 54296, "jungle spore 444");
        } else if (type == 396 && wu_gen(sim, 80, 54351u) == 0) {
            int flag7 = 1;
            int32_t num19 = j - 1;
            int32_t num20;
            int pl;
            int los = 0;
            /* WorldGen.PlayerLOS WorldGen.cs:51261. */
            for (pl = 0; pl < sim->player_count && pl < 255; pl++) {
                const tr_tick_player_t *p = &sim->players[pl];
                int32_t rx, ry, rw, rh;
                int32_t tx = i * 16;
                int32_t ty = j * 16;
                if (!p->active)
                    continue;
                rx = tr_f64_to_i32((double)p->position.x
                                   + (double)p->width * 0.5
                                   - (double)sim->world.npc_s_width * 0.6);
                ry = tr_f64_to_i32((double)p->position.y
                                   + (double)p->height * 0.5
                                   - (double)sim->world.npc_s_height * 0.6);
                rw = tr_f64_to_i32((double)sim->world.npc_s_width * 1.2);
                rh = tr_f64_to_i32((double)sim->world.npc_s_height * 1.2);
                if (tx < rx + rw && rx < tx + 16 && ty < ry + rh && ry < ty + 16)
                    los = 1;
            }
            if (!los) {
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
                    if (flag8)
                        return WU_UNIMP(sim, 54390, "PlaceTile desert fossil 485");
                }
            }
        } else if (type == 69) {
            return WU_UNIMP(sim, 54397, "GrowSpike thorn 69");
        } else if (type == 147 || type == 161 || type == 163 || type == 164 || type == 200) {
            if (wu_main(sim, 10, 54400u) == 0 && !wu_active(w, i, j + 1)
                && !wu_active(w, i, j + 2))
                return WU_UNIMP(sim, 54400, "underground PlaceTight");
        } else if (wu_moss(sim, type) || tr_tile_sets_tile_moss_brick((int32_t)type)) {
            rc = moss_tick(sim, i, j, num, num2, num3, num4);
            if (rc != TR_TICK_OK) return rc;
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
                if (flag && !wu_active(w, i, j))
                    return WU_UNIMP(sim, 54706, "GrowWeb PlaceTile 51");
            }
        }
        if (check_npc_spawns)
            return WU_UNIMP(sim, 54783, "underground TrySpawningTownNPC");
    }
    rc = infection_wall(sim, i, j, wall_dist);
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
        return WU_UNIMP(sim, 54587, "underground jungle vine place");
    }
    if ((type == 633 || type == 638) && grow_more_vines(sim, i, j)) {
        int32_t mv = (type == 638) ? 7 : 70;
        if (wu_gen(sim, mv, 54623u) != 0 || wu_active(w, i, j + 1) || wu_lava(w, i, j + 1))
            return TR_TICK_OK;
        return WU_UNIMP(sim, 54618, "underground ash vine place");
    }
    if ((type == 70 || type == 528) && grow_more_vines(sim, i, j)) {
        int32_t mv = (type == 528) ? 7 : 70;
        if (wu_gen(sim, mv, 54655u) != 0 || wu_active(w, i, j + 1) || wu_lava(w, i, j + 1))
            return TR_TICK_OK;
        return WU_UNIMP(sim, 54650, "underground mushroom vine place");
    }
    (void)check_npc_spawns;
    return TR_TICK_OK;
}
