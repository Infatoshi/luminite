#include "terraria/worldgen_ice_helpers.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    SITE_TF_FRAME_NUMBER = 5720,
    TR_TILE_THIN_ICE = 162,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_CORRUPT_ICE = 163,
    TR_TILE_HALLOW_ICE = 164,
    TR_TILE_FLESH_ICE = 200,
    TR_P56_FLOOR_PAD = 50,
    TR_P56_TOP_PAD = 10
};

typedef struct tr_ice_frame_ctx {
    bool merge_up;
    bool merge_down;
    bool merge_left;
    bool merge_right;
    int32_t reframe_count;
} tr_ice_frame_ctx_t;

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_x > 0)
        return sim->identity.max_tiles_x;
    return sim->world->width;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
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

static int is_dirt_set(int32_t type)
{
    return type == 0 || type == 668;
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

static int is_ices(int32_t type)
{
    return type == TR_TILE_ICE || type == TR_TILE_FLESH_ICE
        || type == TR_TILE_CORRUPT_ICE || type == TR_TILE_HALLOW_ICE;
}

static int is_ices_snow(int32_t type)
{
    return is_ices(type) || type == TR_TILE_SNOW;
}

static int is_ices_slush(int32_t type)
{
    return is_ices(type) || type == 224;
}

static int is_snow_family(int32_t type)
{
    return type == TR_TILE_THIN_ICE || type == TR_TILE_SNOW || is_ices(type)
        || type == 224;
}

static int is_grass(int32_t type)
{
    return type == 2 || type == 23 || type == 109 || type == 199
        || type == 477 || type == 492 || type == 633;
}

static int is_grass_special(int32_t type)
{
    return type == 70 || type == 60 || type == 661 || type == 662;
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

static int neighbor_id(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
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

static void merge_lookfor_dirt(int32_t my_type, int32_t *v)
{
    if (*v > -1 && is_dirt_set(*v))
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

static void merge_lookfor_brick_exclude(int32_t my_type, int32_t *v,
                                        int (*exclude)(int32_t))
{
    if (*v > -1 && tr_worldgen_tbl_brick(*v) && !exclude(*v))
        *v = my_type;
}

static void merge_eight_brick_exclude(int32_t my_type, int (*exclude)(int32_t),
                                      int32_t *up, int32_t *down, int32_t *left,
                                      int32_t *right, int32_t *up_left,
                                      int32_t *up_right, int32_t *down_left,
                                      int32_t *down_right)
{
    merge_lookfor_brick_exclude(my_type, up, exclude);
    merge_lookfor_brick_exclude(my_type, down, exclude);
    merge_lookfor_brick_exclude(my_type, left, exclude);
    merge_lookfor_brick_exclude(my_type, right, exclude);
    merge_lookfor_brick_exclude(my_type, up_left, exclude);
    merge_lookfor_brick_exclude(my_type, up_right, exclude);
    merge_lookfor_brick_exclude(my_type, down_left, exclude);
    merge_lookfor_brick_exclude(my_type, down_right, exclude);
}

static int exclude_ices(int32_t type)
{
    return is_ices(type);
}

static int exclude_snow(int32_t type)
{
    return type == TR_TILE_SNOW;
}

static int exclude_ices_snow(int32_t type)
{
    return is_ices_snow(type);
}

static void merge_lookfor_ices_snow(int32_t my_type, int32_t *v)
{
    if (*v > -1 && is_ices_snow(*v))
        *v = my_type;
}

static void merge_eight_ices_snow(int32_t my_type, int32_t *up, int32_t *down,
                                  int32_t *left, int32_t *right,
                                  int32_t *up_left, int32_t *up_right,
                                  int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_ices_snow(my_type, up);
    merge_lookfor_ices_snow(my_type, down);
    merge_lookfor_ices_snow(my_type, left);
    merge_lookfor_ices_snow(my_type, right);
    merge_lookfor_ices_snow(my_type, up_left);
    merge_lookfor_ices_snow(my_type, up_right);
    merge_lookfor_ices_snow(my_type, down_left);
    merge_lookfor_ices_snow(my_type, down_right);
}

static void merge_lookfor_cobweb(int32_t *v)
{
    if (*v > -1 && !tr_tile_sets_main_tile_no_attach(*v))
        *v = 51;
}

static void merge_lookfor_val(int32_t my_type, int32_t lookfor, int32_t *v)
{
    if (*v == lookfor)
        *v = my_type;
}

static void merge_eight_val(int32_t my_type, int32_t lookfor, int32_t *up,
                            int32_t *down, int32_t *left, int32_t *right,
                            int32_t *up_left, int32_t *up_right,
                            int32_t *down_left, int32_t *down_right)
{
    merge_lookfor_val(my_type, lookfor, up);
    merge_lookfor_val(my_type, lookfor, down);
    merge_lookfor_val(my_type, lookfor, left);
    merge_lookfor_val(my_type, lookfor, right);
    merge_lookfor_val(my_type, lookfor, up_left);
    merge_lookfor_val(my_type, lookfor, up_right);
    merge_lookfor_val(my_type, lookfor, down_left);
    merge_lookfor_val(my_type, lookfor, down_right);
}

static int frame_cell(tr_worldgen_sim_t *sim, tr_ice_frame_ctx_t *ctx,
                      int32_t i, int32_t j, int reset_frame);

static int merge_frametest_ices_slush(tr_worldgen_sim_t *sim,
                                      tr_ice_frame_ctx_t *ctx, int32_t i,
                                      int32_t j, int32_t my, int32_t *up,
                                      int32_t *down, int32_t *left,
                                      int32_t *right, int32_t *up_left,
                                      int32_t *up_right, int32_t *down_left,
                                      int32_t *down_right)
{
    int rc;

    /* WorldGen.cs 60009-60046 TileMergeAttemptFrametest IcesSlush. */
    if (*up > -1 && is_ices_slush(*up)) {
        rc = frame_cell(sim, ctx, i, cs_sub(j, 1), 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down > -1 && is_ices_slush(*down)) {
        rc = frame_cell(sim, ctx, i, cs_add(j, 1), 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left > -1 && is_ices_slush(*left)) {
        rc = frame_cell(sim, ctx, cs_sub(i, 1), j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right > -1 && is_ices_slush(*right)) {
        rc = frame_cell(sim, ctx, cs_add(i, 1), j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_left)
            *right = my;
    }
    if (*up_left > -1 && is_ices_slush(*up_left))
        *up_left = my;
    if (*up_right > -1 && is_ices_slush(*up_right))
        *up_right = my;
    if (*down_left > -1 && is_ices_slush(*down_left))
        *down_left = my;
    if (*down_right > -1 && is_ices_slush(*down_right))
        *down_right = my;
    return TR_WG_OK;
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

static void merge_weird_nonsolid(const tr_worldgen_sim_t *sim, int32_t my_type,
                                 int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my_type)
        return;
    solid = tr_worldgen_tile_solid(sim, *v);
    if (solid < 0) {
        if (sim->tile_solid == NULL)
            solid = tr_worldgen_tbl_solid(*v);
        else
            return;
    }
    if (!solid)
        *v = -1;
}

static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my_type,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird_nonsolid(sim, my_type, up);
    merge_weird_nonsolid(sim, my_type, down);
    merge_weird_nonsolid(sim, my_type, left);
    merge_weird_nonsolid(sim, my_type, right);
    merge_weird_nonsolid(sim, my_type, up_left);
    merge_weird_nonsolid(sim, my_type, up_right);
    merge_weird_nonsolid(sim, my_type, down_left);
    merge_weird_nonsolid(sim, my_type, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static void dirt_merge_frames(tr_ice_frame_ctx_t *ctx, int32_t num, int32_t n,
                              int32_t up, int32_t down, int32_t left,
                              int32_t right, int32_t up_left, int32_t up_right,
                              int32_t down_left, int32_t down_right,
                              int32_t *rx, int32_t *ry)
{
    if (up != -1 && down != -1 && left != -1 && right != -1) {
        if (up == -2 && down == num && left == num && right == num) {
            var3(n, rx, ry, 144, 108, 162, 108, 180, 108);
            ctx->merge_up = true;
        } else if (up == num && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 90, 162, 90, 180, 90);
            ctx->merge_down = true;
        } else if (up == num && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 162, 126, 162, 144, 162, 162);
            ctx->merge_left = true;
        } else if (up == num && down == num && left == num && right == -2) {
            var3(n, rx, ry, 144, 126, 144, 144, 144, 162);
            ctx->merge_right = true;
        } else if (up == -2 && down == num && left == -2 && right == num) {
            var3(n, rx, ry, 36, 90, 36, 126, 36, 162);
            ctx->merge_up = true;
            ctx->merge_left = true;
        } else if (up == -2 && down == num && left == num && right == -2) {
            var3(n, rx, ry, 54, 90, 54, 126, 54, 162);
            ctx->merge_up = true;
            ctx->merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 36, 108, 36, 144, 36, 180);
            ctx->merge_down = true;
            ctx->merge_left = true;
        } else if (up == num && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 54, 108, 54, 144, 54, 180);
            ctx->merge_down = true;
            ctx->merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 180, 126, 180, 144, 180, 162);
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 144, 180, 162, 180, 180, 180);
            ctx->merge_up = true;
            ctx->merge_down = true;
        } else if (up == -2 && down == num && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 90, 198, 108, 198, 126);
            ctx->merge_up = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == num && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 198, 144, 198, 162, 198, 180);
            ctx->merge_down = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == num && right == -2) {
            var3(n, rx, ry, 216, 144, 216, 162, 216, 180);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_right = true;
        } else if (up == -2 && down == -2 && left == -2 && right == num) {
            var3(n, rx, ry, 216, 90, 216, 108, 216, 126);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_left = true;
        } else if (up == -2 && down == -2 && left == -2 && right == -2) {
            var3(n, rx, ry, 108, 198, 126, 198, 144, 198);
            ctx->merge_up = true;
            ctx->merge_down = true;
            ctx->merge_left = true;
            ctx->merge_right = true;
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

    if (!is_grass(num) && !is_grass_special(num)) {
        if (up == -1 && down == -2 && left == num && right == num) {
            var3(n, rx, ry, 234, 0, 252, 0, 270, 0);
            ctx->merge_down = true;
        } else if (up == -2 && down == -1 && left == num && right == num) {
            var3(n, rx, ry, 234, 18, 252, 18, 270, 18);
            ctx->merge_up = true;
        } else if (up == num && down == num && left == -1 && right == -2) {
            var3(n, rx, ry, 234, 36, 252, 36, 270, 36);
            ctx->merge_right = true;
        } else if (up == num && down == num && left == -2 && right == -1) {
            var3(n, rx, ry, 234, 54, 252, 54, 270, 54);
            ctx->merge_left = true;
        }
    }

    if (up != -1 && down != -1 && left == -1 && right == num) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 72, 144, 72, 162, 72, 180);
            ctx->merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 72, 90, 72, 108, 72, 126);
            ctx->merge_down = true;
        }
    } else if (up != -1 && down != -1 && left == num && right == -1) {
        if (up == -2 && down == num) {
            var3(n, rx, ry, 90, 144, 90, 162, 90, 180);
            ctx->merge_up = true;
        } else if (down == -2 && up == num) {
            var3(n, rx, ry, 90, 90, 90, 108, 90, 126);
            ctx->merge_down = true;
        }
    } else if (up == -1 && down == num && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 198, 18, 198, 36, 198);
            ctx->merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 198, 72, 198, 90, 198);
            ctx->merge_right = true;
        }
    } else if (up == num && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == num) {
            var3(n, rx, ry, 0, 216, 18, 216, 36, 216);
            ctx->merge_left = true;
        } else if (right == -2 && left == num) {
            var3(n, rx, ry, 54, 216, 72, 216, 90, 216);
            ctx->merge_right = true;
        }
    } else if (up != -1 && down != -1 && left == -1 && right == -1) {
        if (up == -2 && down == -2) {
            var3(n, rx, ry, 108, 216, 108, 234, 108, 252);
            ctx->merge_up = true;
            ctx->merge_down = true;
        } else if (up == -2) {
            var3(n, rx, ry, 126, 144, 126, 162, 126, 180);
            ctx->merge_up = true;
        } else if (down == -2) {
            var3(n, rx, ry, 126, 90, 126, 108, 126, 126);
            ctx->merge_down = true;
        }
    } else if (up == -1 && down == -1 && left != -1 && right != -1) {
        if (left == -2 && right == -2) {
            var3(n, rx, ry, 162, 198, 180, 198, 198, 198);
            ctx->merge_left = true;
            ctx->merge_right = true;
        } else if (left == -2) {
            var3(n, rx, ry, 0, 252, 18, 252, 36, 252);
            ctx->merge_left = true;
        } else if (right == -2) {
            var3(n, rx, ry, 54, 252, 72, 252, 90, 252);
            ctx->merge_right = true;
        }
    } else if (up == -2 && down == -1 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 144, 108, 162, 108, 180);
        ctx->merge_up = true;
    } else if (up == -1 && down == -2 && left == -1 && right == -1) {
        var3(n, rx, ry, 108, 90, 108, 108, 108, 126);
        ctx->merge_down = true;
    } else if (up == -1 && down == -1 && left == -2 && right == -1) {
        var3(n, rx, ry, 0, 234, 18, 234, 36, 234);
        ctx->merge_left = true;
    } else if (up == -1 && down == -1 && left == -1 && right == -2) {
        var3(n, rx, ry, 54, 234, 72, 234, 90, 234);
        ctx->merge_right = true;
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

static int frame_cell(tr_worldgen_sim_t *sim, tr_ice_frame_ctx_t *ctx,
                      int32_t i, int32_t j, int reset_frame);

static int frame_162_inner(tr_worldgen_sim_t *sim, tr_ice_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w;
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

    /* INTEGRATE: replace with tr_worldgen_tile_frame once type 162 is a
     * supported frame center. WorldGen.cs TileFrame 60252 and case 162
     * merges at 61405-61406 and 61818-61819. */
    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    if (!(i > 5 && j > 5 && i < cs_sub(mx, 5) && j < cs_sub(my, 5)))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        {
            tr_tile_color_cache_t c;

            c.color = 0;
            c.fullbright = 0;
            c.invisible = 0;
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
    num = (int32_t)w->tile_type[id];
    if (tr_worldgen_tbl_frame_important(num))
        return TR_WG_ERR_UNIMPLEMENTED;
    old_x = w->state[id].frame_x;
    old_y = w->state[id].frame_y;
    rc = neighbor_id(w, i, j - 1, &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i, j + 1, &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j - 1, &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j - 1, &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i - 1, j + 1, &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_id(w, i + 1, j + 1, &down_right);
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
    if (num == TR_TILE_SNOW)
        merge_eight_brick_exclude(num, exclude_ices, &up, &down, &left, &right,
                                  &up_left, &up_right, &down_left, &down_right);
    else if (is_ices(num))
        merge_eight_brick_exclude(num, exclude_snow, &up, &down, &left, &right,
                                  &up_left, &up_right, &down_left, &down_right);
    else if (num == TR_TILE_THIN_ICE)
        merge_eight_brick_exclude(num, exclude_ices_snow, &up, &down, &left,
                                  &right, &up_left, &up_right, &down_left,
                                  &down_right);

    if ((is_ices(num) || num == TR_TILE_SNOW) && down == 165)
        down = num;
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

    ctx->merge_up = false;
    ctx->merge_down = false;
    ctx->merge_left = false;
    ctx->merge_right = false;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_TF_FRAME_NUMBER);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }

    if (num == TR_TILE_SNOW) {
        /* WorldGen.cs 61806 TileMergeAttemptFrametest IcesSlush. */
        rc = merge_frametest_ices_slush(sim, ctx, i, j, num, &up, &down, &left,
                                        &right, &up_left, &up_right, &down_left,
                                        &down_right);
        if (rc < 0)
            return rc;
    } else if (is_ices(num) || num == 224) {
        /* WorldGen.cs 61815-61817 TileMergeAttempt(-2, 147). */
        merge_eight_val(-2, TR_TILE_SNOW, &up, &down, &left, &right, &up_left,
                        &up_right, &down_left, &down_right);
    } else if (num == TR_TILE_THIN_ICE) {
        /* WorldGen.cs 61818-61819 TileMergeAttempt(-2, IcesSnow). */
        merge_eight_ices_snow(-2, &up, &down, &left, &right, &up_left, &up_right,
                              &down_left, &down_right);
    } else if (num == 51) {
        /* WorldGen.cs 61838 TileMergeAttempt(51, AllTiles, tileNoAttach). */
        merge_lookfor_cobweb(&up);
        merge_lookfor_cobweb(&down);
        merge_lookfor_cobweb(&left);
        merge_lookfor_cobweb(&right);
        merge_lookfor_cobweb(&up_left);
        merge_lookfor_cobweb(&up_right);
        merge_lookfor_cobweb(&down_left);
        merge_lookfor_cobweb(&down_right);
    }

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

    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    if (rx < 0 && ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
                              &up_right, &down_left, &down_right);
        }
        drop_non_num(num, &up);
        drop_non_num(num, &down);
        drop_non_num(num, &left);
        drop_non_num(num, &right);
        dirt_merge_frames(ctx, num, n, up, down, left, right, up_left, up_right,
                          down_left, down_right, &rx, &ry);
    }
    if (rx < 0 || ry < 0) {
        if (!flag) {
            flag = 1;
            merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left,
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
    ctx->reframe_count = cs_add(ctx->reframe_count, 1);
    if (ctx->reframe_count < 25) {
        bool mu = ctx->merge_up;
        bool md = ctx->merge_down;
        bool ml = ctx->merge_left;
        bool mr = ctx->merge_right;

        rc = frame_cell(sim, ctx, cs_sub(i, 1), j, 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, ctx, cs_add(i, 1), j, 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, ctx, i, cs_sub(j, 1), 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, ctx, i, cs_add(j, 1), 0);
        if (rc < 0)
            return rc;
        ctx->merge_up = mu;
        ctx->merge_down = md;
        ctx->merge_left = ml;
        ctx->merge_right = mr;
    }
    ctx->reframe_count = cs_sub(ctx->reframe_count, 1);
    return TR_WG_OK;
}

static int frame_cell(tr_worldgen_sim_t *sim, tr_ice_frame_ctx_t *ctx,
                      int32_t i, int32_t j, int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (active_at(w, id)) {
        int32_t type = (int32_t)w->tile_type[id];

        if (is_snow_family(type) || type == 51 || type == 123) {
            rc = frame_162_inner(sim, ctx, i, j, reset_frame);
            if (rc == TR_WG_CS_EXCEPTION)
                return TR_WG_OK;
            return rc;
        }
    }
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return TR_WG_OK;
    return rc;
}

static int square_tile_frame_162(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int reset_frame)
{
    tr_ice_frame_ctx_t ctx;
    int rc;

    memset(&ctx, 0, sizeof(ctx));
    rc = frame_cell(sim, &ctx, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, cs_sub(i, 1), j, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, cs_add(i, 1), j, 0);
    if (rc < 0)
        return rc;
    return frame_cell(sim, &ctx, cs_add(i, 1), cs_add(j, 1), 0);
}

static int place_tile_empty(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, i, j))
        return 0;
    id = tr_tile_id(w, i, j);
    if (active_at(w, id))
        return 0;
    return 1;
}

/* INTEGRATE: replace with tr_worldgen_place_tile type 162.
 * WorldGen.PlaceTile 42857-43653 mute true, forced false, style 0. */
static int place_tile_162(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int solid_num;
    int rc;

    w = sim->world;
    if (sim->gen && in_array(w, i, j)
        && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return 0;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return 0;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    solid_num = tr_worldgen_tile_solid(sim, TR_TILE_THIN_ICE);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(TR_TILE_THIN_ICE);
    if (!(place_tile_empty(sim, i, j) || !solid_num))
        return 0;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)TR_TILE_THIN_ICE;
    /* Newly activated cells use the vanilla Tile default frames (0,0).
     * Checkpoint unused tiles store -1; SquareTileFrame maybe_reframe
     * requires old frameX/Y >= 0 (WorldGen.cs 64381). */
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    rc = square_tile_frame_162(sim, i, j, 1);
    if (rc < 0)
        return rc;
    if (active_at(w, id))
        return 1;
    return 0;
}

static int watery_scan_down(const tr_worldgen_sim_t *sim, int32_t i, int32_t *num)
{
    const tr_world_t *w = sim->world;
    int32_t floor_lim;
    int32_t y;

    y = *num;
    floor_lim = cs_sub(max_y(sim), TR_P56_FLOOR_PAD);
    while (1) {
        size_t id;

        if (!in_array(w, i, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, y);
        if (active_at(w, id) || w->liquid[id].amount == 0)
            break;
        y = cs_add(y, 1);
        if (y > floor_lim)
            return 2;
    }
    *num = y;
    return TR_WG_OK;
}

static int watery_scan_up(const tr_worldgen_sim_t *sim, int32_t i, int32_t *num)
{
    const tr_world_t *w = sim->world;
    int32_t y;

    y = *num;
    while (1) {
        size_t id;

        if (!in_array(w, i, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, i, y);
        if (w->liquid[id].amount == 0)
            break;
        y = cs_sub(y, 1);
        if (y < TR_P56_TOP_PAD)
            return 2;
    }
    *num = y;
    return TR_WG_OK;
}

static int watery_left_ok(const tr_world_t *w, int32_t num2, int32_t num,
                          int *ok)
{
    size_t id;
    size_t above;
    size_t side;

    *ok = 0;
    if (!in_array(w, num2, num) || !in_array(w, num2, cs_sub(num, 1)))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, num2, num);
    above = tr_tile_id(w, num2, cs_sub(num, 1));
    if (active_at(w, id) || w->liquid[id].amount == 0
        || w->liquid[above].amount != 0 || active_at(w, above))
        return TR_WG_OK;
    if (!in_array(w, cs_sub(num2, 1), num))
        return TR_WG_ERR_RANGE;
    side = tr_tile_id(w, cs_sub(num2, 1), num);
    if (half_at(w, side))
        return TR_WG_OK;
    *ok = 1;
    return TR_WG_OK;
}

static int watery_right_ok(const tr_world_t *w, int32_t num2, int32_t num,
                           int *ok)
{
    size_t id;
    size_t above;
    size_t side;

    *ok = 0;
    if (!in_array(w, num2, num) || !in_array(w, num2, cs_sub(num, 1)))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, num2, num);
    above = tr_tile_id(w, num2, cs_sub(num, 1));
    if (active_at(w, id) || w->liquid[id].amount == 0
        || w->liquid[above].amount != 0 || active_at(w, above))
        return TR_WG_OK;
    if (!in_array(w, cs_add(num2, 1), num))
        return TR_WG_ERR_RANGE;
    side = tr_tile_id(w, cs_add(num2, 1), num);
    if (half_at(w, side))
        return TR_WG_OK;
    *ok = 1;
    return TR_WG_OK;
}

int tr_worldgen_make_watery_ice_thing(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t t;
    int rc;
    int ok;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    /* WorldGen.cs 58897-58934 MakeWateryIceThing. 58899: liquid <= 0 ||
     * active() || (lava() && !remixWorld). */
    if (w->liquid[id].amount <= 0 || active_at(w, id)
        || tr_worldgen_tile_lava(w, id))
        return TR_WG_OK;

    num = j;
    rc = watery_scan_down(sim, i, &num);
    if (rc < 0)
        return rc;
    if (rc == 2)
        return TR_WG_OK;
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    t = (int32_t)w->tile_type[tr_tile_id(w, i, num)];
    if (t != TR_TILE_SNOW && t != TR_TILE_ICE)
        return TR_WG_OK;

    num = cs_sub(num, 1);
    rc = watery_scan_up(sim, i, &num);
    if (rc < 0)
        return rc;
    if (rc == 2)
        return TR_WG_OK;
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    if (active_at(w, tr_tile_id(w, i, num)))
        return TR_WG_OK;

    num = cs_add(num, 1);
    if (!in_array(w, i, num))
        return TR_WG_ERR_RANGE;
    if (!active_at(w, tr_tile_id(w, i, num))) {
        num2 = i;
        rc = watery_left_ok(w, num2, num, &ok);
        if (rc != TR_WG_OK)
            return rc;
        while (ok) {
            rc = place_tile_162(sim, num2, num);
            if (rc < 0)
                return rc;
            num2 = cs_sub(num2, 1);
            rc = watery_left_ok(w, num2, num, &ok);
            if (rc != TR_WG_OK)
                return rc;
        }
        for (num2 = cs_add(i, 1);; num2 = cs_add(num2, 1)) {
            rc = watery_right_ok(w, num2, num, &ok);
            if (rc != TR_WG_OK)
                return rc;
            if (!ok)
                break;
            rc = place_tile_162(sim, num2, num);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}
