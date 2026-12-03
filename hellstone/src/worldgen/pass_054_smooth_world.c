#include "terraria/worldgen_pass_054_smooth_world.h"

/*
 * Oracle: WorldGen.cs 9887-10010 Smooth World lambda.
 * WorldGen.PlaceTile 42857, Tile.SmoothSlope 669, Tile.slope 595,
 * Tile.halfBrick 575, TileID.cs 329 / 23.
 */

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_P54_EDGE = 20,
    TR_P54_TILE_SPIKE = 48,
    TR_P54_TILE_DART_TRAP = 137,
    TR_P54_TILE_SWITCH = 136,
    TR_P54_TILE_SANDSTONE_BRICK = 151,
    TR_P54_TILE_WOODEN_SPIKE = 232,
    TR_P54_TILE_LIVING_WOOD = 191,
    TR_P54_TILE_MARBLE_BRICK = 274,
    TR_P54_TILE_OBSIDIAN_BRICK = 75,
    TR_P54_TILE_HELLSTONE_BRICK = 76,
    TR_P54_TILE_CLOUD = 190,
    TR_P54_TILE_LEAF_BLOCK = 192,
    TR_P54_TILE_SHELL_PILE = 495,
    TR_P54_TILE_CRACKED_DUNGEON_BRICK = 481,
    TR_P54_TILE_CRACKED_DUNGEON_BRICK2 = 482,
    TR_P54_TILE_CRACKED_DUNGEON_BRICK3 = 483,
    SITE_P54_SLOPE_OR_POUND = 5400,
    SITE_P54_KILL_OR = 5401,
    SITE_P54_UNDER_SLOPE = 5402,
    SITE_P54_LOOP2 = 5403
};

static int log_unimp(int rc, const char *what, int32_t x, int32_t y,
                     int32_t type);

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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    int32_t need;

    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    need = TR_P54_TILE_LEAF_BLOCK;
    if ((int32_t)sim->cracked_type > need)
        need = (int32_t)sim->cracked_type;
    if (sim->tile_solid_len <= need || sim->tile_solid_top_len <= need)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}



static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint8_t tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits = w->state[tr_tile_id(w, x, y)].bits;

    return (uint8_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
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

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return (int32_t)tile_slope(w, x, y);
}

static int neighbor_type(const tr_world_t *w, int32_t x, int32_t y,
                         int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0) {
        *out = -1;
        return TR_WG_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = 1;
    *out = type;
    return TR_WG_OK;
}

static void var3(int32_t n, int32_t *rx, int32_t *ry, int32_t x0, int32_t y0,
                 int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    if (n == 0) {
        *rx = x0;
        *ry = y0;
    } else if (n == 1) {
        *rx = x1;
        *ry = y1;
    } else {
        *rx = x2;
        *ry = y2;
    }
}

static void generic_frames_p54(int32_t num, int32_t n, int32_t up, int32_t down,
                               int32_t left, int32_t right, int32_t up_left,
                               int32_t up_right, int32_t down_left,
                               int32_t down_right, int32_t *rx, int32_t *ry)
{
    if (up == num && down == num && left == num && right == num) {
        if (up_left != num && up_right != num)
            var3(n, rx, ry, 108, 18, 126, 18, 144, 18);
        else if (down_left != num && down_right != num)
            var3(n, rx, ry, 108, 36, 126, 36, 144, 36);
        else if (up_left != num && down_left != num)
            var3(n, rx, ry, 180, 0, 180, 18, 180, 36);
        else if (up_right != num && down_right != num)
            var3(n, rx, ry, 198, 0, 198, 18, 198, 36);
        else
            var3(n, rx, ry, 18, 18, 36, 18, 54, 18);
    } else if (up != num && down == num && left == num && right == num)
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    else if (up == num && down != num && left == num && right == num)
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    else if (up == num && down == num && left != num && right == num)
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    else if (up == num && down == num && left == num && right != num)
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    else if (up != num && down == num && left != num && right == num)
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    else if (up != num && down == num && left == num && right != num)
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    else if (up == num && down != num && left != num && right == num)
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    else if (up == num && down != num && left == num && right != num)
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    else if (up == num && down == num && left != num && right != num)
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    else if (up != num && down != num && left == num && right == num)
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    else if (up != num && down == num && left != num && right != num)
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    else if (up == num && down != num && left != num && right != num)
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    else if (up != num && down != num && left != num && right == num)
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    else if (up != num && down != num && left == num && right != num)
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    else if (up != num && down != num && left != num && right != num)
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
}

static void merge_brick_slot(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_worldgen_tbl_brick(*v))
        *v = my_type;
}

static void merge_eight_brick_p54(int32_t my_type, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    merge_brick_slot(my_type, up);
    merge_brick_slot(my_type, down);
    merge_brick_slot(my_type, left);
    merge_brick_slot(my_type, right);
    merge_brick_slot(my_type, up_left);
    merge_brick_slot(my_type, up_right);
    merge_brick_slot(my_type, down_left);
    merge_brick_slot(my_type, down_right);
}

static void merge_weird_slot(const tr_worldgen_sim_t *sim, int32_t my_type,
                             int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tr_worldgen_tile_solid(sim, *v);
    if (solid < 0)
        solid = tr_worldgen_tbl_solid(*v);
    if (!solid)
        *v = -1;
}

static int tile_frame_p54(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int reset_frame, int32_t *reframe_count);

/*
 * INTEGRATE: replace with tr_worldgen_tile_frame once is_supported_frame_center
 * in worldgen_tile_core.c includes these extra merge types: 123 silt, 224
 * slush, 25 ebonstone, 203 crimstone, 117 pearlstone, 57 ash, 58 hellstone,
 * 112/116/234 sands, 75/76 bricks, and other brick/merge solids the pass
 * SquareTileFrame visits. Mirrors WorldGen.TileFrame 60252 generic merge
 * (WorldGen.cs 64406 fallback plus brick TileMergeAttempt).
 */
static int tile_frame_extra(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int reset_frame, int32_t *reframe_count)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t n;
    int32_t up = -1, down = -1, left = -1, right = -1;
    int32_t up_left = -1, up_right = -1, down_left = -1, down_right = -1;
    int32_t rx = -1, ry = -1;
    int32_t sl;
    int16_t old_x;
    int16_t old_y;
    int rc;
    int32_t mx;
    int32_t my;

    mx = sim->identity.max_tiles_x;
    my = sim->identity.max_tiles_y;
    if (!(i > 5 && j > 5 && i < mx - 5 && j < my - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0) {
        set_half(w, id, 0);
        w->state[id].bits &= ~TR_STATE_TILE_COLOR_MASK;
        w->visibility[id] = (uint8_t)(w->visibility[id]
            & (uint8_t)~(TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE));
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    /*
     * INTEGRATE: TileFrame Check* for frame-important neighbors (19
     * platforms, plants, torches). Neighbor SquareTileFrame from KillTile /
     * PlaceTile uses resetFrame false. Leave frames until tile_core owns
     * those Check branches.
     */
    if (tr_worldgen_tbl_frame_important(num))
        return TR_WG_OK;
    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;
    rc = neighbor_type(w, i, j - 1, &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i, j + 1, &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i - 1, j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i + 1, j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i - 1, j - 1, &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i + 1, j - 1, &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i - 1, j + 1, &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i + 1, j + 1, &down_right);
    if (rc != TR_WG_OK)
        return rc;
    sl = slope_xy(w, i - 1, j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, i + 1, j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, j - 1);
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, j + 1);
    if (sl == 1 || sl == 2)
        down = -1;
    sl = (int32_t)tile_slope(w, i, j);
    if (sl == 2) {
        up = -1;
        left = -1;
    }
    if (sl == 1) {
        up = -1;
        right = -1;
    }
    if (sl == 4) {
        down = -1;
        left = -1;
    }
    if (sl == 3) {
        down = -1;
        right = -1;
    }
    if (tile_half(w, i, j - 1) && up > -1)
        up = num;
    if (tile_half(w, i - 1, j) && left > -1) {
        if (tile_half(w, i, j))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i - 1, j)] != num)
            left = -1;
    }
    if (tile_half(w, i + 1, j) && right > -1) {
        if (tile_half(w, i, j))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i + 1, j)] != num)
            right = -1;
    }
    if (tile_half(w, i, j)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (tile_half(w, i, j + 1))
        down = -1;
    if (tr_worldgen_tbl_brick(num))
        merge_eight_brick_p54(num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
    merge_weird_slot(sim, num, &up);
    merge_weird_slot(sim, num, &down);
    merge_weird_slot(sim, num, &left);
    merge_weird_slot(sim, num, &right);
    merge_weird_slot(sim, num, &up_left);
    merge_weird_slot(sim, num, &up_right);
    merge_weird_slot(sim, num, &down_left);
    merge_weird_slot(sim, num, &down_right);
    if (reset_frame)
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, 5720);
    else
        n = frame_number_at(w, id);
    if (reset_frame)
        set_frame_number(w, id, n);
    generic_frames_p54(num, n, up, down, left, right, up_left, up_right,
                       down_left, down_right, &rx, &ry);
    if (rx <= -1 || ry <= -1) {
        if (n <= 0) {
            rx = 18;
            ry = 18;
        } else if (n == 1) {
            rx = 36;
            ry = 18;
        }
        if (n >= 2) {
            rx = 54;
            ry = 18;
        }
    }
    w->state[id].frame_x = (int16_t)rx;
    w->state[id].frame_y = (int16_t)ry;
    if (rx != old_x && ry != old_y && old_x >= 0 && old_y >= 0) {
        *reframe_count += 1;
        if (*reframe_count < 25) {
            rc = tile_frame_p54(sim, i - 1, j, 0, reframe_count);
            if (rc < 0)
                return rc;
            rc = tile_frame_p54(sim, i + 1, j, 0, reframe_count);
            if (rc < 0)
                return rc;
            rc = tile_frame_p54(sim, i, j - 1, 0, reframe_count);
            if (rc < 0)
                return rc;
            rc = tile_frame_p54(sim, i, j + 1, 0, reframe_count);
            if (rc < 0)
                return rc;
        }
        *reframe_count -= 1;
    }
    return TR_WG_OK;
}

static int tile_frame_p54(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int reset_frame, int32_t *reframe_count)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc != TR_WG_ERR_UNIMPLEMENTED)
        return rc;
    return tile_frame_extra(sim, i, j, reset_frame, reframe_count);
}

static int square_tile_frame_p54(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int reset_frame)
{
    int32_t reframe = 0;
    int rc;

    /*
     * WorldGen.cs 59379-59390 visits all 9 cells. Do not call the batched
     * tr_worldgen_square_tile_frame first: it fail-closes after the center
     * already spent resetFrame Next(0, 3) (WorldGen.cs 61534) when a later
     * neighbor is unimplemented, and retrying the 3x3 double-draws.
     */
    rc = tile_frame_p54(sim, i - 1, j - 1, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i - 1, j, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i - 1, j + 1, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i, j - 1, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i, j, reset_frame, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i, j + 1, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i + 1, j - 1, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i + 1, j, 0, &reframe);
    if (rc < 0)
        return rc;
    rc = tile_frame_p54(sim, i + 1, j + 1, 0, &reframe);
    return log_unimp(rc, "square_last", i, j, 0);
}

static int skip_first_loop_type(uint16_t type)
{
    return type == (uint16_t)TR_P54_TILE_SPIKE
        || type == (uint16_t)TR_P54_TILE_DART_TRAP
        || type == (uint16_t)TR_P54_TILE_WOODEN_SPIKE
        || type == (uint16_t)TR_P54_TILE_LIVING_WOOD
        || type == (uint16_t)TR_P54_TILE_SANDSTONE_BRICK
        || type == (uint16_t)TR_P54_TILE_MARBLE_BRICK;
}

static int skip_second_loop_type(uint16_t type)
{
    return skip_first_loop_type(type)
        || type == (uint16_t)TR_P54_TILE_OBSIDIAN_BRICK
        || type == (uint16_t)TR_P54_TILE_HELLSTONE_BRICK;
}

static int solid_at(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int *out)
{
    int v;

    v = tr_worldgen_solid_tile(sim, x, y, 0);
    if (v < 0)
        return v;
    *out = v;
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_worldgen_pound_tile (worldgen_tile_core.c).
 * WorldGen.PoundTile, WorldGen.cs 59835-59861.
 * WorldGen.CanPoundTile, WorldGen.cs 59749-59806, is already
 * tr_worldgen_can_pound_tile in worldgen_tile_core.h.
 * WorldGen.gen is true during worldgen, so KillTile / SoundEngine /
 * SquareTileFrame are skipped.
 */
static int pound_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int can;

    can = tr_worldgen_can_pound_tile(sim, i, j);
    if (can < 0)
        return can;
    if (!can)
        return 0;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    /* Tile.halfBrick setter, Tile.cs 577-583. Only the half bit. */
    if (!tile_half(w, i, j))
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    return 1;
}

/*
 * INTEGRATE: replace with tr_worldgen_slope_tile (worldgen_tile_core.c).
 * WorldGen.SlopeTile, WorldGen.cs 59808-59833. Default slope 0.
 * WorldGen.gen is true, so KillTile / SoundEngine / SquareTileFrame /
 * player snap are skipped.
 */
static int slope_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int32_t slope)
{
    tr_world_t *w;
    size_t id;
    int can;

    can = tr_worldgen_can_pound_tile(sim, i, j);
    if (can < 0)
        return can;
    if (!can)
        return 0;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    /* Tile.halfBrick(false) then Tile.slope((byte)slope), Tile.cs 577, 597. */
    set_half(w, id, 0);
    set_slope(w, id, (uint32_t)slope);
    return 1;
}

static int place_tile_empty(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, i, j))
        return 0;
    id = tr_tile_id(w, i, j);
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
        return 0;
    return 1;
}

static int place_tile_liquid_blocked(const tr_world_t *w, size_t id,
                                     int32_t num)
{
    if (w->liquid[id].amount == 0
        && (w->liquid[id].flags & TR_LIQUID_CHECKING) == 0)
        return 0;
    switch (num) {
    case 3:
    case 24:
    case 27:
    case 32:
    case 51:
    case 69:
    case 72:
    case 201:
    case 352:
    case 529:
    case 624:
    case 637:
    case 656:
        return 1;
    default:
        return 0;
    }
}

static int grass_place_rejected(const tr_world_t *w, size_t id, int32_t num)
{
    int active;
    uint16_t type;

    active = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    type = w->tile_type[id];
    if (num == 23 && (type != 0u || !active))
        return 1;
    if (num == 199 && (type != 0u || !active))
        return 1;
    if (num == 2 && (type != 0u || !active))
        return 1;
    if (num == 109 && (type != 0u || !active))
        return 1;
    if (num == 60 && (type != 59u || !active))
        return 1;
    if (num == 661 && (type != 59u || !active))
        return 1;
    if (num == 662 && (type != 59u || !active))
        return 1;
    if (num == 70 && (type != 59u || !active))
        return 1;
    if (num == 633 && (type != 57u || !active))
        return 1;
    if (tr_worldgen_tbl_moss(num)
        && ((type != 1u && type != 38u) || !active))
        return 1;
    return 0;
}

/*
 * INTEGRATE: replace with tr_worldgen_place_tile once PlaceTile default
 * solids (WorldGen.cs 43604-43621) are in worldgen_tile_core.c.
 * Mute/forced/plr/style stay at PlaceTile defaults. generatingWorld mutes
 * sound. WorldGen.cs 43607 paints sand/hardened/sandstone color 7 on tenth.
 */
static int place_tile_default(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int32_t type)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int rc;
    int solid_num;
    int placed;

    w = sim->world;
    num = type;
    if (sim->gen && in_array(w, i, j)
        && (w->state[tr_tile_id(w, i, j)].bits & TR_STATE_ACTIVE) != 0
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return 0;
    if (i < 0 || j < 0 || i >= sim->identity.max_tiles_x
        || j >= sim->identity.max_tiles_y)
        return 0;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    solid_num = tr_worldgen_tile_solid(sim, num);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(num);
    if (!(place_tile_empty(sim, i, j) || !solid_num))
        return 0;
    if (grass_place_rejected(w, id, num))
        return 0;
    if (place_tile_liquid_blocked(w, id, num))
        return 0;
    if (tr_tile_sets_resets_half_brick_placement_attempt(num)
        && (((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            || !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))) {
        set_half(w, id, 0);
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    if (tr_worldgen_tbl_frame_important(num)) {
        /* WorldGen.cs 42134-42900 PlaceTile (e.g. 43367-43377 PlaceOnTable1x1
         * for tile 50 Books): delegate frame-important types to tile_core. */
        rc = tr_worldgen_place_tile(sim, i, j, num, false, false, -1, 0);
        return log_unimp(rc, "place_frame_important", i, j, num);
    }
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)num;
    /* WorldGen.cs 43607-43608. */
    if (sim->identity.tenth_anniversary && !sim->identity.remix
        && (num == 53 || num == 396 || num == 397)) {
        tr_tile_color_cache_t paint;

        paint.color = 7;
        paint.fullbright = 0;
        paint.invisible = 0;
        tr_worldgen_use_block_colors(w, id, paint);
    }
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
        if (tr_tile_sets_blocks_water_drawing_behind_self(
                (int32_t)w->tile_type[id])) {
            rc = tr_worldgen_square_wall_frame(sim, i, j, true);
            if (rc < 0)
                return log_unimp(rc, "place_wall_frame", i, j, num);
        }
        rc = square_tile_frame_p54(sim, i, j, 1);
        if (rc < 0)
            return log_unimp(rc, "place_square_frame", i, j, num);
        placed = 1;
    } else {
        placed = 0;
    }
    return placed;
}

static void kill_common_clear(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].frame_x = (int16_t)-1;
    w->state[id].frame_y = (int16_t)-1;
    w->state[id].bits &= ~TR_STATE_TILE_COLOR_MASK;
    w->visibility[id] = (uint8_t)(w->visibility[id]
        & (uint8_t)~(TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE));
    set_frame_number(w, id, 0);
}

/*
 * INTEGRATE: replace cracked-brick path with tr_worldgen_kill_tile_basic
 * once types 481-483 are in pass_015_support.c is_kill_special_unimp.
 * WorldGen.KillTile 46207; 481/482/483 only change the gen-skipped sound.
 */
static int kill_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t type;
    int rc;

    rc = tr_worldgen_kill_tile_basic(sim, x, y);
    if (rc != TR_WG_ERR_UNIMPLEMENTED) {
        if (rc < 0)
            return log_unimp(rc, "kill_basic", x, y,
                             in_array(sim->world, x, y)
                                 ? (int32_t)sim->world->tile_type[tr_tile_id(
                                       sim->world, x, y)]
                                 : -1);
        return rc;
    }
    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0) {
        rc = square_tile_frame_p54(sim, x, y, 1);
        return log_unimp(rc, "kill_frame_after", x, y,
                         (int32_t)w->tile_type[id]);
    }
    type = (int32_t)w->tile_type[id];
    if (type != TR_P54_TILE_CRACKED_DUNGEON_BRICK
        && type != TR_P54_TILE_CRACKED_DUNGEON_BRICK2
        && type != TR_P54_TILE_CRACKED_DUNGEON_BRICK3)
        return log_unimp(TR_WG_ERR_UNIMPLEMENTED, "kill_tile", x, y, type);
    kill_common_clear(w, id);
    w->tile_type[id] = 0;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    rc = square_tile_frame_p54(sim, x, y, 1);
    return log_unimp(rc, "kill_cracked_frame", x, y, type);
}

static int ignore_helper(int rc)
{
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int log_unimp(int rc, const char *what, int32_t x, int32_t y,
                     int32_t type)
{
    if (rc == TR_WG_ERR_UNIMPLEMENTED) {
        fprintf(stderr, "UNIMP pass 54 %s type=%d x=%d y=%d\n", what, (int)type,
                (int)x, (int)y);
        fflush(stderr);
    }
    return rc;
}

void tr_worldgen_pass_054_bind_driver(void)
{
    size_t count = 0;
    tr_worldgen_pass_info_t *table;

    table = (tr_worldgen_pass_info_t *)tr_worldgen_pass_table(&count);
    if (table != NULL && count > 54)
        table[54].fn = tr_worldgen_pass_054_smooth_world;
}

__attribute__((constructor))
static void bind_pass_054_ctor(void)
{
    tr_worldgen_pass_054_bind_driver();
}

int tr_worldgen_pass_054_smooth_world(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t num583;
    int32_t num585;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    x_hi = cs_sub(max_x, TR_P54_EDGE);
    y_hi = cs_sub(max_y, TR_P54_EDGE);

    /* WorldGen.cs 9889 Main.tileSolid[GenVars.crackedType] = true. */
    sim->tile_solid[sim->cracked_type] = 1;

    /*
     * WorldGen.cs 9890-9982 first scan. Outer x, inner y. progress.Set is
     * skipped. SolidTile is tr_worldgen_solid_tile (tile_query.h),
     * WorldGen.cs 51917. Type filter does not check active().
     */
    for (num583 = TR_P54_EDGE; num583 < x_hi; num583 = cs_add(num583, 1)) {
        int32_t num584;

        for (num584 = TR_P54_EDGE; num584 < y_hi;
             num584 = cs_add(num584, 1)) {
            uint16_t center_type;
            int solid;
            int can_clear;
            int left;
            int right;
            int below;
            int above;
            int32_t roll;

            center_type = tile_type_at(w, num583, num584);
            if (skip_first_loop_type(center_type))
                continue;
            left = cs_sub(num583, 1);
            right = cs_add(num583, 1);
            below = cs_add(num584, 1);
            above = cs_sub(num584, 1);
            if (!in_array(w, left, above) || !in_array(w, right, cs_add(num584, 2)))
                return TR_WG_ERR_RANGE;

            if (!tile_active(w, num583, above)
                && tile_type_at(w, left, num584) != (uint16_t)TR_P54_TILE_SWITCH
                && tile_type_at(w, right, num584)
                    != (uint16_t)TR_P54_TILE_SWITCH) {
                rc = solid_at(sim, num583, num584, &solid);
                if (rc != TR_WG_OK)
                    return rc;
                can_clear = tr_tile_can_be_cleared_during_generation(
                    (int32_t)center_type);
                if (solid && can_clear) {
                    if (!tile_half(w, left, num584)
                        && !tile_half(w, right, num584)
                        && tile_slope(w, left, num584) == 0
                        && tile_slope(w, right, num584) == 0) {
                        int solid_below;
                        int solid_left;
                        int solid_right;
                        int solid_left_below;
                        int solid_right_below;
                        int solid_left_below2;
                        int solid_right_below2;
                        int solid_here2;

                        rc = solid_at(sim, num583, below, &solid_below);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (solid_below) {
                            rc = solid_at(sim, left, num584, &solid_left);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, right, num584, &solid_right);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, left, below, &solid_left_below);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, right, below,
                                          &solid_right_below);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (!solid_left && !tile_half(w, left, below)
                                && solid_left_below && solid_right
                                && !tile_active(w, right, above)) {
                                rc = next_max_or_throw(&sim->gen_rand, 2,
                                                       SITE_P54_SLOPE_OR_POUND,
                                                       &roll);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (roll == 0)
                                    rc = slope_tile(sim, num583, num584, 2);
                                else
                                    rc = pound_tile(sim, num583, num584);
                                rc = ignore_helper(rc);
                                if (rc != TR_WG_OK)
                                    return rc;
                            } else if (!solid_right
                                       && !tile_half(w, right, below)
                                       && solid_right_below && solid_left
                                       && !tile_active(w, left, above)) {
                                rc = next_max_or_throw(&sim->gen_rand, 2,
                                                       SITE_P54_SLOPE_OR_POUND,
                                                       &roll);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (roll == 0)
                                    rc = slope_tile(sim, num583, num584, 1);
                                else
                                    rc = pound_tile(sim, num583, num584);
                                rc = ignore_helper(rc);
                                if (rc != TR_WG_OK)
                                    return rc;
                            } else if (solid_right_below && solid_left_below
                                       && !tile_active(w, right, num584)
                                       && !tile_active(w, left, num584)) {
                                rc = pound_tile(sim, num583, num584);
                                rc = ignore_helper(rc);
                                if (rc != TR_WG_OK)
                                    return rc;
                            }

                            rc = solid_at(sim, num583, num584, &solid_here2);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (solid_here2) {
                                rc = solid_at(sim, left, num584, &solid_left);
                                if (rc != TR_WG_OK)
                                    return rc;
                                rc = solid_at(sim, right, cs_add(num584, 2),
                                              &solid_right_below2);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (solid_left && solid_right_below2
                                    && !tile_active(w, right, num584)
                                    && !tile_active(w, right, below)
                                    && !tile_active(w, left, above)) {
                                    rc = kill_tile(sim, num583, num584);
                                    if (rc < 0)
                                        return log_unimp(rc, "kill", num583,
                                                         num584,
                                                         (int32_t)center_type);
                                } else {
                                    rc = solid_at(sim, right, num584,
                                                  &solid_right);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    rc = solid_at(sim, left, cs_add(num584, 2),
                                                  &solid_left_below2);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (solid_right && solid_left_below2
                                        && !tile_active(w, left, num584)
                                        && !tile_active(w, left, below)
                                        && !tile_active(w, right, above)) {
                                        rc = kill_tile(sim, num583, num584);
                                        if (rc < 0)
                                            return log_unimp(rc, "kill2",
                                                             num583, num584,
                                                             (int32_t)center_type);
                                    } else if (!tile_active(w, left, below)
                                               && !tile_active(w, left, num584)
                                               && solid_right) {
                                        int solid_down2;

                                        rc = solid_at(sim, num583,
                                                      cs_add(num584, 2),
                                                      &solid_down2);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        if (solid_down2) {
                                            rc = next_max_or_throw(
                                                &sim->gen_rand, 5,
                                                SITE_P54_KILL_OR, &roll);
                                            if (rc != TR_WG_OK)
                                                return rc;
                                            if (roll == 0) {
                                                rc = kill_tile(sim, num583,
                                                               num584);
                                                if (rc < 0)
                                                    return rc;
                                            } else {
                                                rc = next_max_or_throw(
                                                    &sim->gen_rand, 5,
                                                    SITE_P54_KILL_OR, &roll);
                                                if (rc != TR_WG_OK)
                                                    return rc;
                                                if (roll == 0)
                                                    rc = pound_tile(sim, num583,
                                                                    num584);
                                                else
                                                    rc = slope_tile(sim, num583,
                                                                    num584, 2);
                                                rc = ignore_helper(rc);
                                                if (rc != TR_WG_OK)
                                                    return rc;
                                            }
                                        }
                                    } else {
                                        rc = solid_at(sim, left, num584,
                                                      &solid_left);
                                        if (rc != TR_WG_OK)
                                            return rc;
                                        if (!tile_active(w, right, below)
                                            && !tile_active(w, right, num584)
                                            && solid_left) {
                                            int solid_down2;

                                            rc = solid_at(sim, num583,
                                                          cs_add(num584, 2),
                                                          &solid_down2);
                                            if (rc != TR_WG_OK)
                                                return rc;
                                            if (solid_down2) {
                                                rc = next_max_or_throw(
                                                    &sim->gen_rand, 5,
                                                    SITE_P54_KILL_OR, &roll);
                                                if (rc != TR_WG_OK)
                                                    return rc;
                                                if (roll == 0) {
                                                    rc = kill_tile(sim, num583,
                                                                   num584);
                                                    if (rc < 0)
                                                        return rc;
                                                } else {
                                                    rc = next_max_or_throw(
                                                        &sim->gen_rand, 5,
                                                        SITE_P54_KILL_OR,
                                                        &roll);
                                                    if (rc != TR_WG_OK)
                                                        return rc;
                                                    if (roll == 0)
                                                        rc = pound_tile(
                                                            sim, num583,
                                                            num584);
                                                    else
                                                        rc = slope_tile(
                                                            sim, num583,
                                                            num584, 1);
                                                    rc = ignore_helper(rc);
                                                    if (rc != TR_WG_OK)
                                                        return rc;
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        rc = solid_at(sim, num583, num584, &solid);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (solid && !tile_active(w, left, num584)
                            && !tile_active(w, right, num584)) {
                            rc = kill_tile(sim, num583, num584);
                            if (rc < 0)
                                return log_unimp(rc, "kill_float", num583,
                                                 num584, (int32_t)center_type);
                        }
                    }
                } else if (!tile_active(w, num583, num584)
                           && tile_type_at(w, num583, below)
                               != (uint16_t)TR_P54_TILE_SANDSTONE_BRICK
                           && tile_type_at(w, num583, below)
                               != (uint16_t)TR_P54_TILE_MARBLE_BRICK) {
                    int solid_left_below;
                    int solid_right;
                    int solid_right_below;
                    int solid_left;
                    int32_t place_type;

                    if (tile_type_at(w, right, num584)
                            != (uint16_t)TR_P54_TILE_CLOUD
                        && tile_type_at(w, right, num584)
                            != (uint16_t)TR_P54_TILE_SPIKE
                        && tile_type_at(w, right, num584)
                            != (uint16_t)TR_P54_TILE_WOODEN_SPIKE) {
                        rc = solid_at(sim, left, below, &solid_left_below);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = solid_at(sim, right, num584, &solid_right);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (solid_left_below && solid_right
                            && !tile_active(w, left, num584)
                            && !tile_active(w, right, above)) {
                            if (tile_type_at(w, right, num584)
                                == (uint16_t)TR_P54_TILE_SHELL_PILE)
                                place_type = (int32_t)tile_type_at(w, right,
                                                                   num584);
                            else
                                place_type = (int32_t)tile_type_at(w, num583,
                                                                   below);
                            rc = place_tile_default(sim, num583, num584,
                                                    place_type);
                            if (rc < 0)
                                return log_unimp(rc, "place_tile", num583,
                                                 num584, place_type);
                            rc = next_max_or_throw(&sim->gen_rand, 2,
                                                   SITE_P54_SLOPE_OR_POUND,
                                                   &roll);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (roll == 0)
                                rc = slope_tile(sim, num583, num584, 2);
                            else
                                rc = pound_tile(sim, num583, num584);
                            rc = ignore_helper(rc);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }

                    if (tile_type_at(w, left, num584)
                            != (uint16_t)TR_P54_TILE_CLOUD
                        && tile_type_at(w, left, num584)
                            != (uint16_t)TR_P54_TILE_SPIKE
                        && tile_type_at(w, left, num584)
                            != (uint16_t)TR_P54_TILE_WOODEN_SPIKE) {
                        rc = solid_at(sim, right, below, &solid_right_below);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = solid_at(sim, left, num584, &solid_left);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (solid_right_below && solid_left
                            && !tile_active(w, right, num584)
                            && !tile_active(w, left, above)) {
                            if (tile_type_at(w, left, num584)
                                == (uint16_t)TR_P54_TILE_SHELL_PILE)
                                place_type = (int32_t)tile_type_at(w, left,
                                                                   num584);
                            else
                                place_type = (int32_t)tile_type_at(w, num583,
                                                                   below);
                            rc = place_tile_default(sim, num583, num584,
                                                    place_type);
                            if (rc < 0)
                                return log_unimp(rc, "place_tile", num583,
                                                 num584, place_type);
                            rc = next_max_or_throw(&sim->gen_rand, 2,
                                                   SITE_P54_SLOPE_OR_POUND,
                                                   &roll);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (roll == 0)
                                rc = slope_tile(sim, num583, num584, 1);
                            else
                                rc = pound_tile(sim, num583, num584);
                            rc = ignore_helper(rc);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                }
            } else if (!tile_active(w, num583, below)) {
                int solid_here;
                int solid_above;
                int solid_left;
                int solid_right;
                int solid_left_above;
                int solid_right_above;

                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P54_UNDER_SLOPE,
                                       &roll);
                if (rc != TR_WG_OK)
                    return rc;
                if (roll == 0) {
                    rc = solid_at(sim, num583, num584, &solid_here);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (solid_here && !tile_half(w, left, num584)
                        && !tile_half(w, right, num584)
                        && tile_slope(w, left, num584) == 0
                        && tile_slope(w, right, num584) == 0) {
                        rc = solid_at(sim, num583, above, &solid_above);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (solid_above) {
                            rc = solid_at(sim, left, num584, &solid_left);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, right, num584, &solid_right);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, left, above, &solid_left_above);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = solid_at(sim, right, above,
                                          &solid_right_above);
                            if (rc != TR_WG_OK)
                                return rc;
                            if (solid_left && !solid_right && solid_left_above) {
                                rc = slope_tile(sim, num583, num584, 3);
                                rc = ignore_helper(rc);
                                if (rc != TR_WG_OK)
                                    return rc;
                            } else if (solid_right && !solid_left
                                       && solid_right_above) {
                                rc = slope_tile(sim, num583, num584, 4);
                                rc = ignore_helper(rc);
                                if (rc != TR_WG_OK)
                                    return rc;
                            }
                        }
                    }
                }
            }

            if (tr_tile_sets_conversion_sand((int32_t)tile_type_at(w, num583,
                                                                   num584))) {
                rc = tr_worldgen_smooth_slope(sim, num583, num584, 0);
                if (rc < 0)
                    return log_unimp(rc, "smooth_slope", num583, num584,
                                     (int32_t)tile_type_at(w, num583, num584));
            }
        }
    }

    /*
     * WorldGen.cs 9984-10004 second scan. genRand.Next(2) is first in the
     * short-circuit, so every inner cell draws.
     */
    for (num585 = TR_P54_EDGE; num585 < x_hi; num585 = cs_add(num585, 1)) {
        int32_t num586;

        for (num586 = TR_P54_EDGE; num586 < y_hi;
             num586 = cs_add(num586, 1)) {
            int32_t left;
            int32_t right;
            int32_t below;
            int32_t above;
            int32_t roll;
            int solid;
            int solid_below;
            int solid_left;
            int solid_right;
            uint16_t center_type;

            left = cs_sub(num585, 1);
            right = cs_add(num585, 1);
            below = cs_add(num586, 1);
            above = cs_sub(num586, 1);
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P54_LOOP2, &roll);
            if (rc != TR_WG_OK)
                return rc;
            center_type = tile_type_at(w, num585, num586);
            if (roll == 0 && !tile_active(w, num585, above)
                && !skip_second_loop_type(center_type)) {
                rc = solid_at(sim, num585, num586, &solid);
                if (rc != TR_WG_OK)
                    return rc;
                if (solid
                    && tile_type_at(w, left, num586)
                        != (uint16_t)TR_P54_TILE_DART_TRAP
                    && tile_type_at(w, right, num586)
                        != (uint16_t)TR_P54_TILE_DART_TRAP) {
                    rc = solid_at(sim, num585, below, &solid_below);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = solid_at(sim, right, num586, &solid_right);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (solid_below && solid_right
                        && !tile_active(w, left, num586)) {
                        rc = slope_tile(sim, num585, num586, 2);
                        rc = ignore_helper(rc);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    rc = solid_at(sim, num585, below, &solid_below);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = solid_at(sim, left, num586, &solid_left);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (solid_below && solid_left
                        && !tile_active(w, right, num586)) {
                        rc = slope_tile(sim, num585, num586, 1);
                        rc = ignore_helper(rc);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }

            if (tile_slope(w, num585, num586) == 1) {
                rc = solid_at(sim, left, num586, &solid_left);
                if (rc != TR_WG_OK)
                    return rc;
                if (!solid_left) {
                    rc = slope_tile(sim, num585, num586, 0);
                    rc = ignore_helper(rc);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = pound_tile(sim, num585, num586);
                    rc = ignore_helper(rc);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            if (tile_slope(w, num585, num586) == 2) {
                rc = solid_at(sim, right, num586, &solid_right);
                if (rc != TR_WG_OK)
                    return rc;
                if (!solid_right) {
                    rc = slope_tile(sim, num585, num586, 0);
                    rc = ignore_helper(rc);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = pound_tile(sim, num585, num586);
                    rc = ignore_helper(rc);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    /* WorldGen.cs 10006-10009. */
    sim->tile_solid[TR_P54_TILE_DART_TRAP] = 1;
    sim->tile_solid[TR_P54_TILE_CLOUD] = 0;
    sim->tile_solid[TR_P54_TILE_LEAF_BLOCK] = 0;
    sim->tile_solid[sim->cracked_type] = 0;
    return TR_WG_OK;
}
