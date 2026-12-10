#include "terraria/worldgen_hive_biome.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_HIVE_LIQUID_HONEY = 2,
    TR_HIVE_CORRUPT_WALL = 3,
    TR_HIVE_CRIMSON_WALL = 83,
    TR_HIVE_LIHZARD_WALL = 87,
    TR_HIVE_TIGHT = 165,
    TR_HIVE_SCAN_RADIUS = 15,
    SITE_HIVE_TF_FRAME = 4810,
    SITE_HIVE_TUNNEL_A = 4811,
    SITE_HIVE_TUNNEL_B = 4812,
    SITE_HIVE_VEL_X = 4813,
    SITE_HIVE_VEL_Y = 4814,
    SITE_HIVE_RAD = 4815,
    SITE_HIVE_INNER = 4816,
    SITE_HIVE_MID = 4817,
    SITE_HIVE_OUTER = 4818,
    SITE_HIVE_LIQ = 4819,
    SITE_HIVE_WALK_Y = 4820,
    SITE_HIVE_WALK_X = 4821,
    SITE_HIVE_DIR = 4822,
    SITE_HIVE_COUNT = 4823,
    SITE_HIVE_DRUNK_N = 4824,
    SITE_HIVE_DRUNK_A = 4825,
    SITE_HIVE_DRUNK_B = 4826,
    SITE_HIVE_DRUNK_HONEY = 4827,
    SITE_HIVE_DRUNK_LX = 4828,
    SITE_HIVE_DRUNK_LY = 4829
};

typedef struct {
    int merge_up;
    int merge_down;
    int merge_left;
    int merge_right;
    int32_t reframe_count;
} tr_hive_frame_ctx_t;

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

static int32_t cs_abs(int32_t x)
{
    if (x < 0)
        return (int32_t)(0u - (uint32_t)x);
    return x;
}

static int32_t cs_max_i32(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

static int32_t cs_min_i32(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v > hi)
        return hi;
    if (v < lo)
        return lo;
    return v;
}

static int require_sim(const tr_worldgen_sim_t *sim)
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

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t slope_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return slope_at(w, tr_tile_id(w, x, y));
}

static int half_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return half_at(w, tr_tile_id(w, x, y));
}

static int invis_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return (w->visibility[tr_tile_id(w, x, y)] & TR_VIS_TILE_INVISIBLE) != 0;
}

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_frame_number(tr_world_t *w, size_t id, int32_t n)
{
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    w->state[id].bits |= ((uint32_t)n & 3u) << TR_STATE_FRAME_NUMBER_SHIFT;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_honey(tr_world_t *w, size_t id)
{
    uint8_t flags;

    flags = w->liquid[id].flags;
    flags = (uint8_t)(flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    flags = (uint8_t)(flags | (uint8_t)TR_HIVE_LIQUID_HONEY);
    w->liquid[id].flags = flags;
}

static int is_platform(int32_t type)
{
    switch (type) {
    case 19:
    case 427:
    case 435:
    case 436:
    case 437:
    case 438:
    case 439:
        return 1;
    default:
        return 0;
    }
}

static int is_checks_for_merge(int32_t type)
{
    return tr_tile_sets_checks_for_merge(type);
}

static int hive_frame_owns(int32_t type)
{
    return type == TR_HIVE_TILE || type == TR_HIVE_HONEY_TILE
        || type == TR_HIVE_MUD;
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

static void merge_lookfor(int32_t my_type, int32_t lookfor, int32_t *v)
{
    if (*v == lookfor)
        *v = my_type;
}

static void merge_eight_val(int32_t my_type, int32_t lookfor, int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor(my_type, lookfor, up);
    merge_lookfor(my_type, lookfor, down);
    merge_lookfor(my_type, lookfor, left);
    merge_lookfor(my_type, lookfor, right);
    merge_lookfor(my_type, lookfor, up_left);
    merge_lookfor(my_type, lookfor, up_right);
    merge_lookfor(my_type, lookfor, down_left);
    merge_lookfor(my_type, lookfor, down_right);
}

static void merge_lookfor_dirt(int32_t my_type, int32_t *v)
{
    if (*v > -1 && (*v == 0 || *v == 668))
        *v = my_type;
}

static void merge_eight_dirt(int32_t my_type, int32_t *up, int32_t *down,
                             int32_t *left, int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    merge_lookfor_dirt(my_type, up);
    merge_lookfor_dirt(my_type, down);
    merge_lookfor_dirt(my_type, left);
    merge_lookfor_dirt(my_type, right);
    merge_lookfor_dirt(my_type, up_left);
    merge_lookfor_dirt(my_type, up_right);
    merge_lookfor_dirt(my_type, down_left);
    merge_lookfor_dirt(my_type, down_right);
}

static void merge_lookfor_mud(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_sets_mud(*v))
        *v = my_type;
}

static void merge_eight_mud(int32_t my_type, int32_t *up, int32_t *down,
                            int32_t *left, int32_t *right, int32_t *up_left,
                            int32_t *up_right, int32_t *down_left,
                            int32_t *down_right)
{
    merge_lookfor_mud(my_type, up);
    merge_lookfor_mud(my_type, down);
    merge_lookfor_mud(my_type, left);
    merge_lookfor_mud(my_type, right);
    merge_lookfor_mud(my_type, up_left);
    merge_lookfor_mud(my_type, up_right);
    merge_lookfor_mud(my_type, down_left);
    merge_lookfor_mud(my_type, down_right);
}

static void merge_lookfor_grass_special(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_sets_grass_special(*v))
        *v = my_type;
}

static void merge_eight_grass_special(int32_t my_type, int32_t *up, int32_t *down,
                                      int32_t *left, int32_t *right,
                                      int32_t *up_left, int32_t *up_right,
                                      int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_grass_special(my_type, up);
    merge_lookfor_grass_special(my_type, down);
    merge_lookfor_grass_special(my_type, left);
    merge_lookfor_grass_special(my_type, right);
    merge_lookfor_grass_special(my_type, up_left);
    merge_lookfor_grass_special(my_type, up_right);
    merge_lookfor_grass_special(my_type, down_left);
    merge_lookfor_grass_special(my_type, down_right);
}

static void merge_lookfor_brick(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_worldgen_tbl_brick(*v))
        *v = my_type;
}

static void merge_eight_brick(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_lookfor_brick(my_type, up);
    merge_lookfor_brick(my_type, down);
    merge_lookfor_brick(my_type, left);
    merge_lookfor_brick(my_type, right);
    merge_lookfor_brick(my_type, up_left);
    merge_lookfor_brick(my_type, up_right);
    merge_lookfor_brick(my_type, down_left);
    merge_lookfor_brick(my_type, down_right);
}

static void merge_lookfor_tile_merge(int32_t my_type, int32_t *v)
{
    if (*v > -1 && tr_tile_merges(my_type, *v))
        *v = my_type;
}

static void merge_eight_tile_merge(int32_t my_type, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_tile_merge(my_type, up);
    merge_lookfor_tile_merge(my_type, down);
    merge_lookfor_tile_merge(my_type, left);
    merge_lookfor_tile_merge(my_type, right);
    merge_lookfor_tile_merge(my_type, up_left);
    merge_lookfor_tile_merge(my_type, up_right);
    merge_lookfor_tile_merge(my_type, down_left);
    merge_lookfor_tile_merge(my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static void merge_weird_nonsolid(int32_t my_type, int32_t *v)
{
    if (*v <= -1 || *v == my_type)
        return;
    if (!tr_worldgen_tbl_solid(*v))
        *v = -1;
}

static void merge_weird_eight(int32_t my_type, int32_t *up, int32_t *down,
                              int32_t *left, int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(my_type, up);
    merge_weird_nonsolid(my_type, down);
    merge_weird_nonsolid(my_type, left);
    merge_weird_nonsolid(my_type, right);
    merge_weird_nonsolid(my_type, up_left);
    merge_weird_nonsolid(my_type, up_right);
    merge_weird_nonsolid(my_type, down_left);
    merge_weird_nonsolid(my_type, down_right);
}

static void dirt_merge_frames(tr_hive_frame_ctx_t *ctx, int32_t num, int32_t n,
                              int32_t up, int32_t down, int32_t left,
                              int32_t right, int32_t up_left, int32_t up_right,
                              int32_t down_left, int32_t down_right,
                              int32_t *rx, int32_t *ry)
{
    if (up != -1 && down != -1 && left != -1 && right != -1) {
        if (up == -2 && down == num && left == num && right == num) {
            var3(n, rx, ry, 144, 108, 162, 108, 180, 108);
            ctx->merge_up = 1;
        } else if (up == num && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 90, 162, 90, 180, 90);
            ctx->merge_down = 1;
        } else if (up == num && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 162, 126, 162, 144, 162, 162);
            ctx->merge_left = 1;
        } else if (up == num && down == num && left == num && right == -2) {
            var3(n, rx, ry, 144, 126, 144, 144, 144, 162);
            ctx->merge_right = 1;
        } else if (up == -2 && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
            ctx->merge_up = 1;
            ctx->merge_left = 1;
        } else if (up == -2 && down == num && left == num && right == -2) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
            ctx->merge_up = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
            ctx->merge_down = 1;
            ctx->merge_left = 1;
        } else if (up == num && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
            ctx->merge_down = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 180, 126, 180, 144, 180, 162);
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 180, 162, 180, 180, 180);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
        } else if (up == -2 && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 90, 198, 108, 198, 126);
            ctx->merge_up = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 144, 198, 162, 198, 180);
            ctx->merge_down = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 216, 144, 216, 162, 216, 180);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_right = 1;
        } else if (up == -2 && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 216, 90, 216, 108, 216, 126);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_left = 1;
        } else if (up == -2 && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (up == num && down == num && left == num && right == num) {
            if (up_left == -2)
                var3(n, rx, ry, 18, 108, 18, 144, 18, 180);
            if (up_right == -2)
                var3(n, rx, ry, 0, 108, 0, 144, 0, 180);
            if (down_left == -2)
                var3(n, rx, ry, 18, 90, 18, 126, 18, 162);
            if (down_right == -2)
                var3(n, rx, ry, 0, 90, 0, 126, 0, 162);
        }
        return;
    }
    if (up == -1 && down == -2 && left == num && right == num) {
        var3(n, rx, ry, 234, 0, 252, 0, 270, 0);
        ctx->merge_down = 1;
    } else if (up == -2 && down == -1 && left == num && right == num) {
        var3(n, rx, ry, 234, 18, 252, 18, 270, 18);
        ctx->merge_up = 1;
    } else if (up == num && down == num && left == -1 && right == -2) {
        var3(n, rx, ry, 234, 36, 252, 36, 270, 36);
        ctx->merge_right = 1;
    } else if (up == num && down == num && left == -2 && right == -1) {
        var3(n, rx, ry, 234, 54, 252, 54, 270, 54);
        ctx->merge_left = 1;
    }
    if (up != -1 && down != -1 && left == -1 && right == num) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
            ctx->merge_up = 1;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
            ctx->merge_down = 1;
        }
    } else if (up != -1 && down != -1 && left == num && right == -1) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
            ctx->merge_up = 1;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
            ctx->merge_down = 1;
        }
    } else if (up == -1 && down == num && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
            ctx->merge_left = 1;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
            ctx->merge_right = 1;
        }
    } else if (up == num && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
            ctx->merge_left = 1;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
            ctx->merge_right = 1;
        }
    } else if (up != -1 && down != -1 && left == -1 && right == -1) {
        if (up == -2 && down == -2) {
            var3(n, rx, ry, 108, 216, 108, 234, 108, 252);
            ctx->merge_up = 1;
            ctx->merge_down = 1;
        } else if (up == -2) {
            var3(n, rx, ry, 126, 144, 126, 162, 126, 180);
            ctx->merge_up = 1;
        } else if (down == -2) {
            var3(n, rx, ry, 126, 90, 126, 108, 126, 126);
            ctx->merge_down = 1;
        }
    } else if (up == -1 && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == -2) {
            var3(n, rx, ry, 162, 198, 180, 198, 198, 198);
            ctx->merge_left = 1;
            ctx->merge_right = 1;
        } else if (left == -2) {
            var3(n, rx, ry, 0, 252, 18, 252, 36, 252);
            ctx->merge_left = 1;
        } else if (right == -2) {
            var3(n, rx, ry, 54, 252, 72, 252, 90, 252);
            ctx->merge_right = 1;
        }
    } else if (up == -2 && down == -1 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 144, 108, 162, 108, 180);
        ctx->merge_up = 1;
    } else if (up == -1 && down == -2 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 90, 108, 108, 108, 126);
        ctx->merge_down = 1;
    } else if (up == -1 && down == -1 && left == -2 && right == -1) {
        var3(n, rx, ry, 0, 234, 18, 234, 36, 234);
        ctx->merge_left = 1;
    } else if (up == -1 && down == -1 && left == -1 && right == -2) {
        var3(n, rx, ry, 54, 234, 72, 234, 90, 234);
        ctx->merge_right = 1;
    }
}

static void generic_frames(int32_t num, int32_t n, int32_t up, int32_t down,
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
    } else if (up != num && down == num && left == num && right == num) {
        var3(n, rx, ry, 18, 0, 36, 0, 54, 0);
    } else if (up == num && down != num && left == num && right == num) {
        var3(n, rx, ry, 18, 36, 36, 36, 54, 36);
    } else if (up == num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 0, 0, 18, 0, 36);
    } else if (up == num && down == num && left == num && right != num) {
        var3(n, rx, ry, 72, 0, 72, 18, 72, 36);
    } else if (up != num && down == num && left != num && right == num) {
        var3(n, rx, ry, 0, 54, 36, 54, 72, 54);
    } else if (up != num && down == num && left == num && right != num) {
        var3(n, rx, ry, 18, 54, 54, 54, 90, 54);
    } else if (up == num && down != num && left != num && right == num) {
        var3(n, rx, ry, 0, 72, 36, 72, 72, 72);
    } else if (up == num && down != num && left == num && right != num) {
        var3(n, rx, ry, 18, 72, 54, 72, 90, 72);
    } else if (up == num && down == num && left != num && right != num) {
        var3(n, rx, ry, 90, 0, 90, 18, 90, 36);
    } else if (up != num && down != num && left == num && right == num) {
        var3(n, rx, ry, 108, 72, 126, 72, 144, 72);
    } else if (up != num && down == num && left != num && right != num) {
        var3(n, rx, ry, 108, 0, 126, 0, 144, 0);
    } else if (up == num && down != num && left != num && right != num) {
        var3(n, rx, ry, 108, 54, 126, 54, 144, 54);
    } else if (up != num && down != num && left != num && right == num) {
        var3(n, rx, ry, 162, 0, 162, 18, 162, 36);
    } else if (up != num && down != num && left == num && right != num) {
        var3(n, rx, ry, 216, 0, 216, 18, 216, 36);
    } else if (up != num && down != num && left != num && right != num) {
        var3(n, rx, ry, 162, 54, 180, 54, 198, 54);
    }
}

static int neighbor_type(const tr_world_t *w, int32_t x, int32_t y,
                         int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id)) {
        *out = -1;
        return TR_WG_OK;
    }
    type = (int32_t)w->tile_type[id];
    if (tr_tile_is_stone(type))
        type = 1;
    *out = type;
    return TR_WG_OK;
}

static int hive_frame_cell(tr_worldgen_sim_t *sim, tr_hive_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int reset_frame);

static int merge_frametest(tr_worldgen_sim_t *sim, tr_hive_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int32_t my, int32_t look,
                           int32_t *up, int32_t *down, int32_t *left,
                           int32_t *right, int32_t *up_left, int32_t *up_right,
                           int32_t *down_left, int32_t *down_right)
{
    int rc;

    if (*up == look) {
        rc = hive_frame_cell(sim, ctx, i, j - 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down == look) {
        rc = hive_frame_cell(sim, ctx, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left == look) {
        rc = hive_frame_cell(sim, ctx, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right == look) {
        rc = hive_frame_cell(sim, ctx, i + 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_left)
            *right = my;
    }
    if (*up_left == look)
        *up_left = my;
    if (*up_right == look)
        *up_right = my;
    if (*down_left == look)
        *down_left = my;
    if (*down_right == look)
        *down_right = my;
    return TR_WG_OK;
}

static int hive_frame_inner(tr_worldgen_sim_t *sim, tr_hive_frame_ctx_t *ctx,
                            int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;
    int32_t num;
    int32_t n;
    int32_t up_left = -1, up = -1, up_right = -1, left = -1, right = -1;
    int32_t down_left = -1, down = -1, down_right = -1;
    int32_t rx = -1, ry = -1;
    int16_t old_x, old_y;
    int flag = 0;
    int32_t sl;
    int center_invis;
    int mx;
    int my;

    mx = max_x(sim);
    my = max_y(sim);
    if (!(i > 5 && j > 5 && i < cs_sub(mx, 5) && j < cs_sub(my, 5)))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    if (tr_worldgen_tbl_frame_important(num) && !hive_frame_owns(num))
        return TR_WG_ERR_UNIMPLEMENTED;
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
    sl = slope_at(w, id);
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
    merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                     &down_left, &down_right);
    if (tr_worldgen_tbl_brick(num))
        merge_eight_brick(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);
    if (num == TR_HIVE_TILE) {
        if (down == TR_HIVE_TIGHT)
            down = num;
        if (up == TR_HIVE_TIGHT)
            up = num;
    }
    if ((sl == 1 || sl == 2) && down > -1 && !is_platform(down))
        down = num;
    if (up > -1 && (slope_xy(w, i, j - 1) == 1 || slope_xy(w, i, j - 1) == 2)
        && !is_platform(up))
        up = num;
    if ((sl == 3 || sl == 4) && up > -1 && !is_platform(up))
        up = num;
    if (down > -1 && (slope_xy(w, i, j + 1) == 3 || slope_xy(w, i, j + 1) == 4)
        && !is_platform(down))
        down = num;
    if (half_xy(w, i, j - 1) && up > -1 && !is_platform(up))
        up = num;
    if (half_xy(w, i - 1, j) && left > -1) {
        if (half_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i - 1, j)] != num)
            left = -1;
    }
    if (half_xy(w, i + 1, j) && right > -1) {
        if (half_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, i + 1, j)] != num)
            right = -1;
    }
    if (half_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, j + 1))
        down = -1;
    ctx->merge_up = 0;
    ctx->merge_down = 0;
    ctx->merge_left = 0;
    ctx->merge_right = 0;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_HIVE_TF_FRAME);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }
    /* WorldGen.cs 61743-61787: mergeDirt path else JungleSpecial/Mud. */
    if (tr_worldgen_tbl_merge_dirt(num)) {
        merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
    } else if (num == TR_HIVE_TILE || num == TR_HIVE_LIHZARD_TILE) {
        merge_eight_mud(-2, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
    } else if (num == TR_HIVE_MUD) {
        if ((double)j > sim->main_rock_layer)
            merge_eight_val(-2, 1, &up, &down, &left, &right, &up_left,
                            &up_right, &down_left, &down_right);
        merge_eight_grass_special(num, &up, &down, &left, &right, &up_left,
                                  &up_right, &down_left, &down_right);
        rc = merge_frametest(sim, ctx, i, j, num, 226, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 225, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
        rc = merge_frametest(sim, ctx, i, j, num, 211, &up, &down, &left,
                             &right, &up_left, &up_right, &down_left,
                             &down_right);
        if (rc < 0)
            return rc;
        if ((double)j < sim->main_rock_layer) {
            rc = merge_frametest(sim, ctx, i, j, num, 0, &up, &down, &left,
                                 &right, &up_left, &up_right, &down_left,
                                 &down_right);
            if (rc < 0)
                return rc;
            rc = merge_frametest(sim, ctx, i, j, num, 668, &up, &down, &left,
                                 &right, &up_left, &up_right, &down_left,
                                 &down_right);
            if (rc < 0)
                return rc;
        } else {
            merge_lookfor_dirt(num, &up);
            merge_lookfor_dirt(num, &down);
            merge_lookfor_dirt(num, &left);
            merge_lookfor_dirt(num, &right);
        }
    }
    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    center_invis = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    if (up > -1 && invis_xy(w, i, j - 1) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, j + 1) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, i - 1, j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, i + 1, j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, i - 1, j - 1) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, i + 1, j - 1) != center_invis)
        up_right = -1;
    if (down_left > -1 && invis_xy(w, i - 1, j + 1) != center_invis)
        down_left = -1;
    if (down_right > -1 && invis_xy(w, i + 1, j + 1) != center_invis)
        down_right = -1;
    if (rx < 0 && ry < 0
        && (tr_worldgen_tbl_merge_dirt(num) || is_checks_for_merge(num))) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        drop_non_num(num, &up);
        drop_non_num(num, &down);
        drop_non_num(num, &left);
        drop_non_num(num, &right);
        dirt_merge_frames(ctx, num, n, up, down, left, right, up_left,
                          up_right, down_left, down_right, &rx, &ry);
    }
    if (rx < 0 || ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        generic_frames(num, n, up, down, left, right, up_left, up_right,
                       down_left, down_right, &rx, &ry);
    }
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
    w->state[id].frame_x = tr_i32_to_i16(rx);
    w->state[id].frame_y = tr_i32_to_i16(ry);
    if (!((tr_i32_to_i16(rx) != old_x && tr_i32_to_i16(ry) != old_y
           && old_x >= 0 && old_y >= 0)))
        return TR_WG_OK;
    ctx->reframe_count++;
    if (ctx->reframe_count < 25) {
        int mu = ctx->merge_up;
        int md = ctx->merge_down;
        int ml = ctx->merge_left;
        int mr = ctx->merge_right;

        rc = hive_frame_cell(sim, ctx, i - 1, j, 0);
        if (rc < 0)
            return rc;
        rc = hive_frame_cell(sim, ctx, i + 1, j, 0);
        if (rc < 0)
            return rc;
        rc = hive_frame_cell(sim, ctx, i, j - 1, 0);
        if (rc < 0)
            return rc;
        rc = hive_frame_cell(sim, ctx, i, j + 1, 0);
        if (rc < 0)
            return rc;
        ctx->merge_up = mu;
        ctx->merge_down = md;
        ctx->merge_left = ml;
        ctx->merge_right = mr;
    }
    ctx->reframe_count--;
    return TR_WG_OK;
}

static int hive_frame_cell(tr_worldgen_sim_t *sim, tr_hive_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int rc;

    if (!(i > 5 && j > 5 && i < cs_sub(max_x(sim), 5)
          && j < cs_sub(max_y(sim), 5)))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        {
            tr_tile_color_cache_t c = {0, 0, 0};

            tr_worldgen_use_block_colors(w, id, c);
        }
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG_OK;
    if (rc != TR_WG_ERR_UNIMPLEMENTED)
        return rc;
    /* Frame-important Check* paths stay skipped. Non-frame-important
     * neighbors (vines 52/62) still need a merge TileFrame body so
     * SquareTileFrame of hive 225 can finish. WorldGen.cs 61534. */
    if (tr_worldgen_tbl_frame_important(type))
        return TR_WG_OK;
    return hive_frame_inner(sim, ctx, i, j, reset_frame);
}

int tr_worldgen_hive_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                int reset_frame)
{
    tr_hive_frame_ctx_t ctx;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    memset(&ctx, 0, sizeof(ctx));
    rc = hive_frame_cell(sim, &ctx, i, j, reset_frame);
    if (rc == TR_WG_OK
        && (ctx.merge_up || ctx.merge_down || ctx.merge_left || ctx.merge_right)) {
        sim->merge_up = ctx.merge_up != 0;
        sim->merge_down = ctx.merge_down != 0;
        sim->merge_left = ctx.merge_left != 0;
        sim->merge_right = ctx.merge_right != 0;
    }
    return rc;
}

int tr_worldgen_hive_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i,
                                       int32_t j, int reset_frame)
{
    tr_hive_frame_ctx_t ctx;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    memset(&ctx, 0, sizeof(ctx));
    rc = hive_frame_cell(sim, &ctx, i - 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i - 1, j, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i - 1, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i + 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = hive_frame_cell(sim, &ctx, i + 1, j, 0);
    if (rc < 0)
        return rc;
    return hive_frame_cell(sim, &ctx, i + 1, j + 1, 0);
}

int tr_worldgen_hive_world_utils_tile_frame(tr_worldgen_sim_t *sim, int32_t x,
                                            int32_t y, int frame_neighbors)
{
    int rc;

    rc = tr_worldgen_hive_tile_frame(sim, x, y, 1);
    if (rc < 0)
        return rc;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_hive_tile_frame(sim, cs_add(x, 1), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_hive_tile_frame(sim, cs_sub(x, 1), y, 1);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_hive_tile_frame(sim, x, cs_add(y, 1), 1);
    if (rc < 0)
        return rc;
    return tr_worldgen_hive_tile_frame(sim, x, cs_sub(y, 1), 1);
}

static int rect_intersects(tr_rect_i32_t a, tr_rect_i32_t b)
{
    return a.x < cs_add(b.x, b.width) && b.x < cs_add(a.x, a.width)
        && a.y < cs_add(b.y, b.height) && b.y < cs_add(a.y, a.height);
}

int tr_worldgen_hive_structures_can_place(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y, int32_t width,
                                          int32_t height, int32_t padding,
                                          int *ok)
{
    const tr_world_t *w;
    tr_rect_i32_t area;
    tr_rect_i32_t padded;
    int32_t j;
    int32_t k;
    int32_t n;
    int32_t mx;
    int32_t my;

    if (ok == NULL)
        return TR_WG_ERR_INVAL;
    *ok = 0;
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structures == NULL || sim->protected_structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structure_count < 0)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w == NULL)
        return TR_WG_ERR_INVAL;
    mx = max_x(sim);
    my = max_y(sim);
    area.x = x;
    area.y = y;
    area.width = width;
    area.height = height;
    if (area.x < 0 || area.y < 0
        || cs_add(area.x, area.width) > cs_sub(mx, 1)
        || cs_add(area.y, area.height) > cs_sub(my, 1))
        return TR_WG_OK;
    padded.x = cs_sub(area.x, padding);
    padded.y = cs_sub(area.y, padding);
    padded.width = cs_add(area.width, cs_mul(padding, 2));
    padded.height = cs_add(area.height, cs_mul(padding, 2));
    for (n = 0; n < sim->protected_structure_count; n = cs_add(n, 1)) {
        if (rect_intersects(padded, sim->protected_structures[n]))
            return TR_WG_OK;
    }
    for (j = padded.x; j < cs_add(padded.x, padded.width); j = cs_add(j, 1)) {
        for (k = padded.y; k < cs_add(padded.y, padded.height);
             k = cs_add(k, 1)) {
            size_t id;
            int32_t type;
            int rc;

            rc = tile_id_at(w, j, k, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id))
                continue;
            type = (int32_t)w->tile_type[id];
            if (type < 0 || type >= TR_TILE_ID_COUNT)
                return TR_WG_ERR_RANGE;
            if (!tr_tile_sets_general_placement_tiles(type))
                return TR_WG_OK;
        }
    }
    *ok = 1;
    return TR_WG_OK;
}

static int too_close(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                     int *close)
{
    const tr_world_t *w;
    int32_t x;
    int32_t y;
    int32_t num;
    int32_t i;
    int32_t mx;
    int32_t my;

    w = sim->world;
    *close = 0;
    x = origin_x;
    y = origin_y;
    num = 150;
    mx = max_x(sim);
    my = max_y(sim);
    for (i = cs_sub(x, num); i < cs_add(x, num); i = cs_add(i, 10)) {
        int32_t j;

        if (i <= 0 || i > cs_sub(mx, 1))
            continue;
        for (j = cs_sub(y, num); j < cs_add(y, num); j = cs_add(j, 10)) {
            size_t id;
            int rc;

            if (!(j > 0 && j <= cs_sub(my, 1)))
                continue;
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)
                && (int32_t)w->tile_type[id] == TR_HIVE_LIHZARD_TILE) {
                *close = 1;
                return TR_WG_OK;
            }
            if (w->wall_type[id] == (uint16_t)TR_HIVE_CRIMSON_WALL
                || w->wall_type[id] == (uint16_t)TR_HIVE_CORRUPT_WALL
                || w->wall_type[id] == (uint16_t)TR_HIVE_LIHZARD_WALL) {
                *close = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int scan_jungle(tr_worldgen_sim_t *sim, int32_t origin_x,
                       int32_t origin_y, int32_t *solid_n, int32_t *mud_n,
                       int32_t *grass_n)
{
    const tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t num3;
    double num2;
    int rc;

    w = sim->world;
    *solid_n = 0;
    *mud_n = 0;
    *grass_n = 0;
    num = cs_mul(cs_add(TR_HIVE_SCAN_RADIUS, 1), cs_add(TR_HIVE_SCAN_RADIUS, 1));
    for (i = cs_sub(origin_y, TR_HIVE_SCAN_RADIUS);
         i <= cs_add(origin_y, TR_HIVE_SCAN_RADIUS); i = cs_add(i, 1)) {
        int32_t j;

        num2 = (double)TR_HIVE_SCAN_RADIUS / (double)TR_HIVE_SCAN_RADIUS
            * (double)cs_sub(i, origin_y);
        rc = conv_i32(sqrt((double)num - num2 * num2), &num3);
        if (rc != TR_WG_OK)
            return rc;
        if (num3 > TR_HIVE_SCAN_RADIUS)
            num3 = TR_HIVE_SCAN_RADIUS;
        for (j = cs_sub(origin_x, num3); j <= cs_add(origin_x, num3);
             j = cs_add(j, 1)) {
            size_t id;
            int sloped;

            if (!in_array(w, j, i))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, j, i);
            if (!active_at(w, id))
                continue;
            sloped = tr_worldgen_solid_or_sloped_tile(sim, j, i);
            if (sloped < 0)
                return sloped;
            if (!sloped)
                continue;
            *solid_n = cs_add(*solid_n, 1);
            if ((int32_t)w->tile_type[id] != TR_HIVE_JUNGLE_GRASS
                && (int32_t)w->tile_type[id] != TR_HIVE_MUD)
                continue;
            *mud_n = cs_add(*mud_n, 1);
            if ((int32_t)w->tile_type[id] != TR_HIVE_JUNGLE_GRASS)
                continue;
            *grass_n = cs_add(*grass_n, 1);
        }
    }
    return TR_WG_OK;
}

static int create_hive_tunnel(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              tr_vec2d_t *out)
{
    tr_world_t *w;
    double num;
    double num2;
    double num4;
    tr_vec2d_t result;
    tr_vec2d_t vector2d;
    int32_t t;
    int rc;

    w = sim->world;
    rc = next_range_or_throw(&sim->gen_rand, 12, 21, SITE_HIVE_TUNNEL_A, &t);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)t;
    rc = next_range_or_throw(&sim->gen_rand, 10, 21, SITE_HIVE_TUNNEL_B, &t);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)t;
    if (sim->identity.remix)
        return TR_WG_ERR_UNIMPLEMENTED;
    /* HiveBiome.cs 114-121: drunk redraws a larger tunnel then scales by
     * world width. */
    if (sim->identity.drunk) {
        double scale;

        rc = next_range_or_throw(&sim->gen_rand, 8, 26, SITE_HIVE_DRUNK_A, &t);
        if (rc != TR_WG_OK)
            return rc;
        num = (double)t;
        rc = next_range_or_throw(&sim->gen_rand, 10, 41, SITE_HIVE_DRUNK_B, &t);
        if (rc != TR_WG_OK)
            return rc;
        num2 = (double)t;
        scale = (double)max_x(sim) / 4200.0;
        scale = (scale + 1.0) / 2.0;
        num *= scale;
        num2 *= scale;
    }
    num4 = num;
    result.x = (double)i;
    result.y = (double)j;
    rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_VEL_X, &t);
    if (rc != TR_WG_OK)
        return rc;
    vector2d.x = (double)t * 0.2;
    rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_VEL_Y, &t);
    if (rc != TR_WG_OK)
        return rc;
    vector2d.y = (double)t * 0.2;
    while (num > 0.0 && num2 > 0.0) {
        int32_t num5;
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t k;

        if (result.y > (double)cs_sub(max_y(sim), 250))
            num2 = 0.0;
        rc = next_range_or_throw(&sim->gen_rand, -20, 20, SITE_HIVE_RAD, &t);
        if (rc != TR_WG_OK)
            return rc;
        num = num4 * (1.0 + (double)t * 0.01);
        num2 -= 1.0;
        rc = conv_i32(result.x - num, &num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(result.x + num, &num6);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(result.y - num, &num7);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(result.y + num, &num8);
        if (rc != TR_WG_OK)
            return rc;
        if (num5 < 1)
            num5 = 1;
        if (num6 > cs_sub(max_x(sim), 1))
            num6 = cs_sub(max_x(sim), 1);
        if (num7 < 1)
            num7 = 1;
        if (num8 > cs_sub(max_y(sim), 1))
            num8 = cs_sub(max_y(sim), 1);
        for (k = num5; k < num6; k = cs_add(k, 1)) {
            int32_t l;

            for (l = num7; l < num8; l = cs_add(l, 1)) {
                size_t id;
                double num9;
                double num10;
                double num11;

                if (!tr_worldgen_in_world_sim(sim, k, l, 50)) {
                    num2 = 0.0;
                } else {
                    rc = tile_id_at(w, cs_sub(k, 10), l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] == (uint16_t)TR_HIVE_LIHZARD_WALL)
                        num2 = 0.0;
                    rc = tile_id_at(w, cs_add(k, 10), l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] == (uint16_t)TR_HIVE_LIHZARD_WALL)
                        num2 = 0.0;
                    rc = tile_id_at(w, k, cs_sub(l, 10), &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] == (uint16_t)TR_HIVE_LIHZARD_WALL)
                        num2 = 0.0;
                    rc = tile_id_at(w, k, cs_add(l, 10), &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] == (uint16_t)TR_HIVE_LIHZARD_WALL)
                        num2 = 0.0;
                }
                if ((double)l < sim->main_world_surface) {
                    rc = tile_id_at(w, k, cs_sub(l, 5), &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] == 0)
                        num2 = 0.0;
                }
                num9 = fabs((double)k - result.x);
                num10 = fabs((double)l - result.y);
                num11 = sqrt(num9 * num9 + num10 * num10);
                rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_INNER,
                                         &t);
                if (rc != TR_WG_OK)
                    return rc;
                if (num11 < num4 * 0.4 * (1.0 + (double)t * 0.005)) {
                    rc = tile_id_at(w, k, l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_HIVE_LIQ, &t);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (t == 0)
                        w->liquid[id].amount = 255;
                    /* HiveBiome.cs 184-185: drunk always fills honey. */
                    if (sim->identity.drunk)
                        w->liquid[id].amount = 255;
                    set_honey(w, id);
                    w->wall_type[id] = (uint16_t)TR_HIVE_WALL;
                    set_active(w, id, 0);
                    set_half(w, id, 0);
                    set_slope(w, id, 0);
                } else {
                    rc = next_range_or_throw(&sim->gen_rand, -10, 11,
                                             SITE_HIVE_MID, &t);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (num11 < num4 * 0.75 * (1.0 + (double)t * 0.005)) {
                        rc = tile_id_at(w, k, l, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        w->liquid[id].amount = 0;
                        if (w->wall_type[id] != (uint16_t)TR_HIVE_WALL) {
                            set_active(w, id, 1);
                            set_half(w, id, 0);
                            set_slope(w, id, 0);
                            w->tile_type[id] = (uint16_t)TR_HIVE_TILE;
                        }
                    }
                }
                rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_OUTER,
                                         &t);
                if (rc != TR_WG_OK)
                    return rc;
                if (num11 < num4 * 0.6 * (1.0 + (double)t * 0.005)) {
                    rc = tile_id_at(w, k, l, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->wall_type[id] = (uint16_t)TR_HIVE_WALL;
                    /* HiveBiome.cs 205-207. */
                    if (sim->identity.drunk) {
                        rc = next_max_or_throw(&sim->gen_rand, 2,
                                               SITE_HIVE_DRUNK_HONEY, &t);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (t == 0) {
                            w->liquid[id].amount = 255;
                            set_honey(w, id);
                        }
                    }
                }
            }
        }
        result.x += vector2d.x;
        result.y += vector2d.y;
        num2 -= 1.0;
        rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_WALK_Y, &t);
        if (rc != TR_WG_OK)
            return rc;
        vector2d.y += (double)t * 0.05;
        rc = next_range_or_throw(&sim->gen_rand, -10, 11, SITE_HIVE_WALK_X, &t);
        if (rc != TR_WG_OK)
            return rc;
        vector2d.x += (double)t * 0.05;
    }
    *out = result;
    return TR_WG_OK;
}

static int frame_out_all_hive_contents(tr_worldgen_sim_t *sim,
                                       int32_t origin_x, int32_t origin_y,
                                       int32_t square_half)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int rc;

    w = sim->world;
    num = cs_max_i32(10, cs_sub(origin_x, square_half));
    num2 = cs_min_i32(cs_sub(max_x(sim), 10), cs_add(origin_x, square_half));
    num3 = cs_max_i32(10, cs_sub(origin_y, square_half));
    num4 = cs_min_i32(cs_sub(max_y(sim), 10), cs_add(origin_y, square_half));
    for (i = num; i < num2; i = cs_add(i, 1)) {
        int32_t j;

        for (j = num3; j < num4; j = cs_add(j, 1)) {
            size_t id;

            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)
                && (int32_t)w->tile_type[id] == TR_HIVE_TILE) {
                rc = tr_worldgen_hive_square_tile_frame(sim, i, j, 1);
                if (rc < 0)
                    return rc;
            }
            if (w->wall_type[id] == (uint16_t)TR_HIVE_WALL) {
                rc = tr_worldgen_square_wall_frame(sim, i, j, true);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int bad_spot_for_honey_fall(const tr_world_t *w, int32_t x, int32_t y,
                                   int *bad)
{
    size_t a;
    size_t b;
    size_t c;
    size_t d;
    int rc;

    *bad = 1;
    rc = tile_id_at(w, x, y, &a);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &b);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), y, &c);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), cs_add(y, 1), &d);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, a) && active_at(w, b) && active_at(w, c))
        *bad = !active_at(w, d);
    return TR_WG_OK;
}

static int spot_actually_not_in_hive(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, int *not_in)
{
    const tr_world_t *w;
    int32_t i;
    int32_t mx;

    w = sim->world;
    *not_in = 0;
    mx = max_x(sim);
    for (i = cs_sub(x, 1); i <= cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 1); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            size_t id;
            int rc;

            if (i < 10 || i > cs_sub(mx, 10)) {
                *not_in = 1;
                return TR_WG_OK;
            }
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)
                && (int32_t)w->tile_type[id] != TR_HIVE_TILE) {
                *not_in = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int create_blocked_honey_cube(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y)
{
    tr_world_t *w;
    int32_t i;

    w = sim->world;
    for (i = cs_sub(x, 1); i <= cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, 1); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            size_t id;
            int rc;

            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (i >= x && i <= cs_add(x, 1) && j >= y && j <= cs_add(y, 1)) {
                set_active(w, id, 0);
                w->liquid[id].amount = 255;
                set_honey(w, id);
            } else {
                set_active(w, id, 1);
                w->tile_type[id] = (uint16_t)TR_HIVE_TILE;
            }
        }
    }
    return TR_WG_OK;
}

static int pound_tile_gen(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int can;
    int rc;

    /* INTEGRATE: replace with WorldGen.PoundTile. During gen only the
     * half-brick toggle runs. WorldGen.cs 59835-59860. */
    can = tr_worldgen_can_pound_tile(sim, x, y);
    if (can < 0)
        return can;
    if (!can)
        return TR_WG_OK;
    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    set_half(w, id, half_at(w, id) ? 0 : 1);
    return TR_WG_OK;
}

static int create_dent_for_honey_fall(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y, int32_t dir)
{
    tr_world_t *w;
    int32_t num;
    int32_t mx;

    w = sim->world;
    dir = cs_mul(dir, -1);
    y = cs_add(y, 1);
    num = 0;
    mx = max_x(sim);
    while (1) {
        int solid;
        size_t id;
        int rc;

        solid = tr_worldgen_solid_tile(sim, x, y, 0);
        if (solid < 0)
            return TR_WG_ERR_INVAL;
        if (!((num < 4 || solid) && x > 10 && x < cs_sub(mx, 10)))
            break;
        num = cs_add(num, 1);
        x = cs_add(x, dir);
        solid = tr_worldgen_solid_tile(sim, x, y, 0);
        if (solid < 0)
            return TR_WG_ERR_INVAL;
        if (solid) {
            rc = pound_tile_gen(sim, x, y);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, x, cs_add(y, 1), &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id)) {
                set_active(w, id, 1);
                w->tile_type[id] = (uint16_t)TR_HIVE_TILE;
            }
        }
    }
    return TR_WG_OK;
}

static int create_stand_for_larva(tr_worldgen_sim_t *sim, tr_vec2d_t position,
                                  tr_worldgen_hive_workspace_t *ws)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t mx;
    int32_t my;
    int rc;

    w = sim->world;
    rc = conv_i32(position.x, &num);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(position.y, &num2);
    if (rc != TR_WG_OK)
        return rc;
    mx = max_x(sim);
    my = max_y(sim);
    if (sim->num_larva < 0 || sim->num_larva >= TR_WG_LARVA_CAP)
        return TR_WG_ERR_OVERFLOW;
    /* HiveBiome.cs 305-309 GenVars.larvaX/Y then numLarva++. */
    sim->larva_x[sim->num_larva] = clamp_i32(num, 5, cs_sub(mx, 5));
    sim->larva_y[sim->num_larva] = clamp_i32(num2, 5, cs_sub(my, 5));
    if (ws != NULL) {
        ws->larva_x[sim->num_larva] = sim->larva_x[sim->num_larva];
        ws->larva_y[sim->num_larva] = sim->larva_y[sim->num_larva];
    }
    sim->num_larva = cs_add(sim->num_larva, 1);
    if (sim->num_larva >= TR_WG_LARVA_CAP)
        sim->num_larva = cs_sub(TR_WG_LARVA_CAP, 1);
    for (i = cs_sub(num, 1); i <= cs_add(num, 1) && i > 0 && i < mx;
         i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(num2, 2); j <= cs_add(num2, 1) && j > 0 && j < my;
             j = cs_add(j, 1)) {
            size_t id;

            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (j != cs_add(num2, 1)) {
                set_active(w, id, 0);
                continue;
            }
            set_active(w, id, 1);
            w->tile_type[id] = (uint16_t)TR_HIVE_TILE;
            set_slope(w, id, 0);
            set_half(w, id, 0);
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_hive_biome_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                 int32_t origin_y,
                                 tr_worldgen_hive_workspace_t *workspace,
                                 int *placed)
{
    tr_vec2d_t vector2d;
    int32_t num;
    int32_t num2;
    int32_t solid_n;
    int32_t mud_n;
    int32_t grass_n;
    int32_t i;
    int32_t k;
    int can;
    int close;
    int rc;
    tr_rect_i32_t protect;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structures == NULL || sim->protected_structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structure_count < 0)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_hive_structures_can_place(
        sim, cs_sub(origin_x, 50), cs_sub(origin_y, 50), 100, 100, 0, &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;
    rc = too_close(sim, origin_x, origin_y, &close);
    if (rc != TR_WG_OK)
        return rc;
    if (close)
        return TR_WG_OK;
    rc = scan_jungle(sim, origin_x, origin_y, &solid_n, &mud_n, &grass_n);
    if (rc != TR_WG_OK)
        return rc;
    if (solid_n == 0)
        return TR_WG_OK;
    if ((double)mud_n / (double)solid_n < 0.75 || grass_n < 2)
        return TR_WG_OK;
    num = 0;
    vector2d.x = (double)origin_x;
    vector2d.y = (double)origin_y;
    rc = next_range_or_throw(&sim->gen_rand, 2, 5, SITE_HIVE_COUNT, &num2);
    if (rc != TR_WG_OK)
        return rc;
    /* HiveBiome.cs 31-32: drunk adds Next(7, 10) extra tunnels. */
    if (sim->identity.drunk) {
        int32_t extra;

        rc = next_range_or_throw(&sim->gen_rand, 7, 10, SITE_HIVE_DRUNK_N,
                                 &extra);
        if (rc != TR_WG_OK)
            return rc;
        num2 = cs_add(num2, extra);
    }
    for (i = 0; i < num2; i = cs_add(i, 1)) {
        tr_vec2d_t vector2d2;
        int32_t num3;
        int32_t j;
        int32_t tx;
        int32_t ty;

        vector2d2 = vector2d;
        rc = next_range_or_throw(&sim->gen_rand, 2, 5, SITE_HIVE_COUNT, &num3);
        if (rc != TR_WG_OK)
            return rc;
        for (j = 0; j < num3; j = cs_add(j, 1)) {
            rc = conv_i32(vector2d.x, &tx);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(vector2d.y, &ty);
            if (rc != TR_WG_OK)
                return rc;
            rc = create_hive_tunnel(sim, tx, ty, &vector2d2);
            if (rc != TR_WG_OK)
                return rc;
        }
        vector2d = vector2d2;
        if (num >= TR_HIVE_TUNNEL_CAP)
            return TR_WG_ERR_OVERFLOW;
        rc = conv_i32(vector2d.x, &workspace->tunnel_x[num]);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32(vector2d.y, &workspace->tunnel_y[num]);
        if (rc != TR_WG_OK)
            return rc;
        num = cs_add(num, 1);
    }
    rc = frame_out_all_hive_contents(sim, origin_x, origin_y, 50);
    if (rc != TR_WG_OK)
        return rc;
    for (k = 0; k < num; k = cs_add(k, 1)) {
        int32_t num4;
        int32_t y;
        int32_t num5;
        int32_t coin;
        int flag;
        int not_in;

        num4 = workspace->tunnel_x[k];
        y = workspace->tunnel_y[k];
        num5 = 1;
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_HIVE_DIR, &coin);
        if (rc != TR_WG_OK)
            return rc;
        if (coin == 0)
            num5 = -1;
        flag = 0;
        while (tr_worldgen_in_world_sim(sim, num4, y, 10)) {
            int bad;

            rc = bad_spot_for_honey_fall(sim->world, num4, y, &bad);
            if (rc != TR_WG_OK)
                return rc;
            if (!bad)
                break;
            num4 = cs_add(num4, num5);
            if (cs_abs(cs_sub(num4, workspace->tunnel_x[k])) > 50) {
                flag = 1;
                break;
            }
        }
        if (!flag) {
            num4 = cs_add(num4, num5);
            rc = spot_actually_not_in_hive(sim, num4, y, &not_in);
            if (rc != TR_WG_OK)
                return rc;
            if (!not_in) {
                rc = create_blocked_honey_cube(sim, num4, y);
                if (rc != TR_WG_OK)
                    return rc;
                rc = create_dent_for_honey_fall(sim, num4, y, num5);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    rc = create_stand_for_larva(sim, vector2d, workspace);
    if (rc != TR_WG_OK)
        return rc;
    /* HiveBiome.cs 76-86: drunk tries one extra larva stand on hive wall. */
    if (sim->identity.drunk) {
        int32_t l;

        for (l = 0; l < 1000; l = cs_add(l, 1)) {
            tr_vec2d_t vector2d3;
            int32_t lx;
            int32_t ly;
            int32_t dx;
            int32_t dy;
            size_t id;
            double dist;

            vector2d3 = vector2d;
            rc = next_range_or_throw(&sim->gen_rand, -50, 51, SITE_HIVE_DRUNK_LX,
                                     &dx);
            if (rc != TR_WG_OK)
                return rc;
            vector2d3.x += (double)dx;
            rc = next_range_or_throw(&sim->gen_rand, -50, 51, SITE_HIVE_DRUNK_LY,
                                     &dy);
            if (rc != TR_WG_OK)
                return rc;
            vector2d3.y += (double)dy;
            rc = conv_i32(vector2d3.x, &lx);
            if (rc != TR_WG_OK)
                return rc;
            rc = conv_i32(vector2d3.y, &ly);
            if (rc != TR_WG_OK)
                return rc;
            dist = sqrt((vector2d.x - vector2d3.x) * (vector2d.x - vector2d3.x)
                        + (vector2d.y - vector2d3.y) * (vector2d.y - vector2d3.y));
            if (!tr_worldgen_in_world_sim(sim, lx, ly, 0) || dist <= 10.0)
                continue;
            rc = tile_id_at(sim->world, lx, ly, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(sim->world, id)
                && sim->world->wall_type[id] == (uint16_t)TR_HIVE_WALL) {
                rc = create_stand_for_larva(sim, vector2d3, workspace);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
    }
    protect.x = cs_sub(origin_x, 50);
    protect.y = cs_sub(origin_y, 50);
    protect.width = 100;
    protect.height = 100;
    rc = tr_worldgen_add_protected_structure(sim, protect, TR_HIVE_STRUCT_PAD);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
