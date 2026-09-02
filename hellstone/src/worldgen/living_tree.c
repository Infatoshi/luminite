#include "terraria/worldgen_living_tree.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_TILE_CLOSED_DOOR = 10,
    TR_TILE_CHAIR = 15,
    TR_TILE_PLATFORM = 19,
    TR_TILE_SPIKE = 48,
    TR_TILE_SMALL_PILE = 185,
    TR_TILE_LIVING_LOOM = 304,
    SITE_LT_TRUNK_L = 4310,
    SITE_LT_TRUNK_R = 4311,
    SITE_LT_WIDE = 4312,
    SITE_LT_WIDE_DIR = 4313,
    SITE_LT_PATCH_L = 4314,
    SITE_LT_PATCH_R = 4315,
    SITE_LT_LEAN = 4316,
    SITE_LT_LEAN_DIR = 4317,
    SITE_LT_LEAN_H = 4318,
    SITE_LT_LEAN_RESET = 4319,
    SITE_LT_LEAN_Y = 4320,
    SITE_LT_LEAN_FLIP = 4321,
    SITE_LT_LEAN_IN = 4322,
    SITE_LT_ARM_LEN = 4323,
    SITE_LT_ARM_KINK = 4324,
    SITE_LT_ARM_KINK_DIR = 4325,
    SITE_LT_ARM_TWIG = 4326,
    SITE_LT_ARM_TWIG_DIR = 4327,
    SITE_LT_CROWN_LEN = 4328,
    SITE_LT_CROWN_SIDE = 4329,
    SITE_LT_CROWN_SIDE_LEN = 4330,
    SITE_LT_CROWN_COOL = 4331,
    SITE_LT_CROWN_DIP = 4332,
    SITE_LT_CROWN_DIP_DIR = 4333,
    SITE_LT_CROWN_TWIG = 4334,
    SITE_LT_CROWN_TWIG_H = 4335,
    SITE_LT_CROWN_TWIG_DIR = 4336,
    SITE_LT_CROWN_TWIG_JX = 4337,
    SITE_LT_CROWN_TWIG_JY = 4338,
    SITE_LT_CROWN_WOBBLE = 4339,
    SITE_LT_CROWN_WOBBLE_DIR = 4340,
    SITE_LT_ROOT_H = 4341,
    SITE_LT_ROOT_N = 4342,
    SITE_LT_ROOT_LEN = 4343,
    SITE_LT_ROOT_TURN = 4344,
    SITE_LT_ROOT_DX = 4345,
    SITE_LT_ROOT_DY = 4346,
    SITE_LT_BLOB_R = 4347,
    SITE_LT_BLOB_LEAF = 4348,
    SITE_LT_BLOB_OVAL = 4349,
    SITE_LT_HANG = 4350,
    SITE_LT_HANG_STYLE = 4351,
    SITE_LT_VINE = 4352,
    SITE_LT_VINE_KIND = 4353,
    SITE_LT_VINE_PILE = 4354,
    SITE_LT_VINE_PILE_B = 4355,
    SITE_LT_TUN_DIR = 4356,
    SITE_LT_TUN_DOOR = 4357,
    SITE_LT_PASS_LEN = 4358,
    SITE_LT_PASS_TURN_H = 4359,
    SITE_LT_PASS_TURN = 4360,
    SITE_LT_PASS_TUN_FAIL = 4361,
    SITE_LT_PASS_TUN_OK = 4362,
    SITE_LT_ROOM_DIR = 4363,
    SITE_LT_ROOM_W = 4364,
    SITE_LT_ROOM_CHAIR = 4365,
    SITE_LT_ROOM_CHAIR2 = 4366,
    SITE_LT_ROOM_LOOT = 4367,
    SITE_TF_FRAME_NUMBER = 5720
};

typedef struct tr_lt_frame_ctx {
    bool merge_up;
    bool merge_down;
    bool merge_left;
    bool merge_right;
    int32_t reframe_count;
} tr_lt_frame_ctx_t;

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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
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

static int actuated_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATED) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && !actuated_at(w, id);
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

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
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

static int tile_solid_tbl(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        s = tr_worldgen_tbl_solid(type);
    return s;
}

static int wall_dungeon(uint16_t wall)
{
    return tr_wall_sets_main_wall_dungeon((int32_t)wall);
}

static int set_living_wood(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int was_active;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    (void)was_active;
    w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
    set_active(w, id, 1);
    set_half(w, id, 0);
    return TR_WG_OK;
}

static int set_leaf(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int was_active;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    (void)was_active;
    w->tile_type[id] = (uint16_t)TR_TILE_LEAF_BLOCK;
    set_active(w, id, 1);
    set_half(w, id, 0);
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

static void dirt_merge_frames(tr_lt_frame_ctx_t *ctx, int32_t num, int32_t n,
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

static void merge_lookfor(int32_t my, int32_t look, int32_t *v)
{
    if (*v == look)
        *v = my;
}

static void merge_eight_val(int32_t my, int32_t look, int32_t *up, int32_t *down,
                            int32_t *left, int32_t *right, int32_t *up_left,
                            int32_t *up_right, int32_t *down_left,
                            int32_t *down_right)
{
    merge_lookfor(my, look, up);
    merge_lookfor(my, look, down);
    merge_lookfor(my, look, left);
    merge_lookfor(my, look, right);
    merge_lookfor(my, look, up_left);
    merge_lookfor(my, look, up_right);
    merge_lookfor(my, look, down_left);
    merge_lookfor(my, look, down_right);
}

static void merge_dirt_set(int32_t my, int32_t *v)
{
    if (*v > -1 && tr_tile_sets_dirt(*v))
        *v = my;
}

static void merge_eight_dirt(int32_t my, int32_t *up, int32_t *down,
                             int32_t *left, int32_t *right, int32_t *up_left,
                             int32_t *up_right, int32_t *down_left,
                             int32_t *down_right)
{
    merge_dirt_set(my, up);
    merge_dirt_set(my, down);
    merge_dirt_set(my, left);
    merge_dirt_set(my, right);
    merge_dirt_set(my, up_left);
    merge_dirt_set(my, up_right);
    merge_dirt_set(my, down_left);
    merge_dirt_set(my, down_right);
}

static void merge_tile_merge(int32_t my, int32_t *v)
{
    if (*v > -1 && tr_tile_merges(my, *v))
        *v = my;
}

static void merge_eight_tile_merge(int32_t my, int32_t *up, int32_t *down,
                                   int32_t *left, int32_t *right,
                                   int32_t *up_left, int32_t *up_right,
                                   int32_t *down_left, int32_t *down_right)
{
    merge_tile_merge(my, up);
    merge_tile_merge(my, down);
    merge_tile_merge(my, left);
    merge_tile_merge(my, right);
    merge_tile_merge(my, up_left);
    merge_tile_merge(my, up_right);
    merge_tile_merge(my, down_left);
    merge_tile_merge(my, down_right);
}

static void merge_weird(const tr_worldgen_sim_t *sim, int32_t my, int32_t *v)
{
    int solid;

    if (*v <= -1 || *v == my)
        return;
    solid = tile_solid_tbl(sim, *v);
    if (solid < 0)
        return;
    if (!solid)
        *v = -1;
}

static void merge_weird_eight(const tr_worldgen_sim_t *sim, int32_t my,
                              int32_t *up, int32_t *down, int32_t *left,
                              int32_t *right, int32_t *up_left,
                              int32_t *up_right, int32_t *down_left,
                              int32_t *down_right)
{
    merge_weird(sim, my, up);
    merge_weird(sim, my, down);
    merge_weird(sim, my, left);
    merge_weird(sim, my, right);
    merge_weird(sim, my, up_left);
    merge_weird(sim, my, up_right);
    merge_weird(sim, my, down_left);
    merge_weird(sim, my, down_right);
}

static void drop_non_num(int32_t num, int32_t *v)
{
    if (*v > -1 && *v != num)
        *v = -1;
}

static int frame_cell(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx, int32_t i,
                      int32_t j, int reset_frame);

static int merge_frametest(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx,
                           int32_t i, int32_t j, int32_t my, int32_t look,
                           int32_t *up, int32_t *down, int32_t *left,
                           int32_t *right, int32_t *up_left, int32_t *up_right,
                           int32_t *down_left, int32_t *down_right)
{
    int rc;

    if (*up == look) {
        rc = frame_cell(sim, ctx, i, j - 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_down)
            *up = my;
    }
    if (*down == look) {
        rc = frame_cell(sim, ctx, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_up)
            *down = my;
    }
    if (*left == look) {
        rc = frame_cell(sim, ctx, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (ctx->merge_right)
            *left = my;
    }
    if (*right == look) {
        rc = frame_cell(sim, ctx, i + 1, j, 0);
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

static int maybe_reframe_one(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx,
                             int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    /* C# TileFrame of 191/192 still visits furniture, but shared Check3x2
     * then tile_core-frames 191/192 and fail-closes. Skip frame-important
     * cardinals here; SquareTileFrame still Check3x2s them as 9-neighbors. */
    if (tr_worldgen_tbl_frame_important(type))
        return TR_WG_OK;
    return frame_cell(sim, ctx, x, y, 0);
}

static int maybe_reframe(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx,
                         int32_t i, int32_t j, int16_t old_x, int16_t old_y,
                         int16_t new_x, int16_t new_y)
{
    int rc;
    bool mu;
    bool md;
    bool ml;
    bool mr;

    if (!((new_x != old_x && new_y != old_y && old_x >= 0 && old_y >= 0)))
        return TR_WG_OK;
    ctx->reframe_count = cs_add(ctx->reframe_count, 1);
    if (ctx->reframe_count < 25) {
        mu = ctx->merge_up;
        md = ctx->merge_down;
        ml = ctx->merge_left;
        mr = ctx->merge_right;
        rc = maybe_reframe_one(sim, ctx, i - 1, j);
        if (rc < 0)
            return rc;
        rc = maybe_reframe_one(sim, ctx, i + 1, j);
        if (rc < 0)
            return rc;
        rc = maybe_reframe_one(sim, ctx, i, j - 1);
        if (rc < 0)
            return rc;
        rc = maybe_reframe_one(sim, ctx, i, j + 1);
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

/* INTEGRATE: replace with tr_worldgen_tile_frame once 191/192 are in
 * is_supported_frame_center and the 191/192 TileMergeAttempt branches land.
 * WorldGen.cs 61840-61846. */
static int frame_living_wood_leaf(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx,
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
    int32_t sl;
    int mx;
    int my;

    mx = max_x(sim);
    my = max_y(sim);
    if (!(i > 5 && j > 5 && i < mx - 5 && j < my - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    if (num != TR_TILE_LIVING_WOOD && num != TR_TILE_LEAF_BLOCK)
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
    if (half_xy(w, i, j - 1) && up > -1)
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
    if (num == TR_TILE_LEAF_BLOCK) {
        rc = merge_frametest(sim, ctx, i, j, num, TR_TILE_LIVING_WOOD, &up,
                             &down, &left, &right, &up_left, &up_right,
                             &down_left, &down_right);
        if (rc != TR_WG_OK)
            return rc;
    } else {
        merge_eight_val(-2, TR_TILE_LEAF_BLOCK, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        merge_eight_dirt(num, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
    }
    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left, &up_right,
                      &down_left, &down_right);
    drop_non_num(num, &up);
    drop_non_num(num, &down);
    drop_non_num(num, &left);
    drop_non_num(num, &right);
    /* ChecksForMerge includes 191, not 192. WorldGen.cs 63010. */
    if (num == TR_TILE_LIVING_WOOD)
        dirt_merge_frames(ctx, num, n, up, down, left, right, up_left, up_right,
                          down_left, down_right, &rx, &ry);
    if (rx < 0 || ry < 0)
        generic_frames(num, n, up, down, left, right, up_left, up_right,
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
    if (rx < 0)
        rx = 18;
    if (ry < 0)
        ry = 18;
    w->state[id].frame_x = (int16_t)rx;
    w->state[id].frame_y = (int16_t)ry;
    sim->merge_up = ctx->merge_up;
    sim->merge_down = ctx->merge_down;
    sim->merge_left = ctx->merge_left;
    sim->merge_right = ctx->merge_right;
    return maybe_reframe(sim, ctx, i, j, old_x, old_y, (int16_t)rx, (int16_t)ry);
}

static int furniture_ok(int32_t type)
{
    return type == TR_TILE_CLOSED_DOOR || type == TR_TILE_CHAIR
        || type == TR_TILE_PLATFORM || type == TR_TILE_SMALL_PILE
        || type == TR_TILE_LARGE_PILE2 || type == TR_TILE_LIVING_LOOM
        || type == 21;
}

static int kill_local(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return TR_WG_OK;
    set_active(w, id, 0);
    w->tile_type[id] = 0;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    set_half(w, id, 0);
    set_slope(w, id, 0);
    return TR_WG_OK;
}

static int check_door_closed(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t frame_y;
    int32_t num;
    int32_t type;
    int flag = 0;
    int solid;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    type = (int32_t)w->tile_type[id];
    frame_y = (int32_t)w->state[id].frame_y;
    num = cs_sub(j, (frame_y % 54) / 18);
    if (!in_array(w, i, cs_sub(num, 1)) || !in_array(w, i, cs_add(num, 3)))
        return TR_WG_OK;
    solid = tr_worldgen_solid_tile(sim, i, cs_sub(num, 1), 0);
    if (solid < 0)
        return TR_WG_ERR_INVAL;
    if (!solid)
        flag = 1;
    solid = tr_worldgen_solid_tile(sim, i, cs_add(num, 3), 0);
    if (solid < 0)
        return TR_WG_ERR_INVAL;
    if (!solid)
        flag = 1;
    if (!active_at(w, tr_tile_id(w, i, num))
        || (int32_t)w->tile_type[tr_tile_id(w, i, num)] != type)
        flag = 1;
    if (!active_at(w, tr_tile_id(w, i, cs_add(num, 1)))
        || (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(num, 1))] != type)
        flag = 1;
    if (!active_at(w, tr_tile_id(w, i, cs_add(num, 2)))
        || (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(num, 2))] != type)
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    rc = kill_local(w, i, num);
    if (rc != TR_WG_OK) {
        sim->destroy_object = false;
        return rc;
    }
    rc = kill_local(w, i, cs_add(num, 1));
    if (rc != TR_WG_OK) {
        sim->destroy_object = false;
        return rc;
    }
    rc = kill_local(w, i, cs_add(num, 2));
    sim->destroy_object = false;
    return rc;
}

static int check_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t j, uint16_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t num2;
    int32_t num3 = 0;
    int flag = 1;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, x, num) || !in_array(w, x, cs_add(num, 1)))
        return TR_WG_OK;
    num2 = (int32_t)w->state[tr_tile_id(w, x, num)].frame_y;
    while (num2 >= 40) {
        num2 = cs_sub(num2, 40);
        num3 = cs_add(num3, 1);
    }
    if (num2 == 18)
        num = cs_sub(num, 1);
    if (!in_array(w, x, num) || !in_array(w, x, cs_add(num, 1)))
        return TR_WG_OK;
    if (w->state[tr_tile_id(w, x, num)].frame_y == (int16_t)(40 * num3)
        && w->state[tr_tile_id(w, x, cs_add(num, 1))].frame_y
            == (int16_t)(40 * num3 + 18)
        && w->tile_type[tr_tile_id(w, x, num)] == type
        && w->tile_type[tr_tile_id(w, x, cs_add(num, 1))] == type)
        flag = 0;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, cs_add(num, 2));
    if (allow < 0)
        return TR_WG_ERR_INVAL;
    if (!allow
        && !(in_array(w, x, cs_add(num, 2))
             && tr_tile_sets_platforms(
                 (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(num, 2))])))
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    rc = kill_local(w, x, num);
    if (rc != TR_WG_OK) {
        sim->destroy_object = false;
        return rc;
    }
    rc = kill_local(w, x, cs_add(num, 1));
    sim->destroy_object = false;
    return rc;
}

static int check_3x3(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num;
    int32_t num3 = 0;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t k;
    int32_t l;
    int flag = 0;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    num = (int32_t)w->state[tr_tile_id(w, i, j)].frame_x / 18;
    while (num >= 3) {
        num3 = cs_add(num3, 1);
        num = cs_sub(num, 3);
    }
    num4 = cs_sub(i, num);
    num5 = cs_mul(54, num3);
    num6 = (int32_t)w->state[tr_tile_id(w, i, j)].frame_y / 54;
    num7 = ((int32_t)w->state[tr_tile_id(w, i, j)].frame_y % 54) / 18;
    num = i - num;
    for (k = num; k < cs_add(num, 3); k = cs_add(k, 1)) {
        for (l = cs_sub(j, num7); l < cs_add(cs_sub(j, num7), 3);
             l = cs_add(l, 1)) {
            if (!in_array(w, k, l))
                return TR_WG_OK;
            if (!active_at(w, tr_tile_id(w, k, l))
                || (int32_t)w->tile_type[tr_tile_id(w, k, l)] != type
                || w->state[tr_tile_id(w, k, l)].frame_x
                    != (int16_t)((k - num4) * 18 + num5)
                || w->state[tr_tile_id(w, k, l)].frame_y
                    != (int16_t)((l - (j - num7)) * 18 + num6 * 54))
                flag = 1;
        }
    }
    for (k = num; k < cs_add(num, 3); k = cs_add(k, 1)) {
        allow = tr_worldgen_solid_tile_allow_bottom_slope(
            sim, k, cs_add(cs_sub(j, num7), 3));
        if (allow < 0)
            return TR_WG_ERR_INVAL;
        if (!allow)
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < cs_add(num, 3); k = cs_add(k, 1)) {
        for (l = cs_sub(j, num7); l < cs_add(cs_sub(j, num7), 3);
             l = cs_add(l, 1)) {
            if (in_array(w, k, l)
                && (int32_t)w->tile_type[tr_tile_id(w, k, l)] == type
                && active_at(w, tr_tile_id(w, k, l))) {
                rc = kill_local(w, k, l);
                if (rc != TR_WG_OK) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    sim->destroy_object = false;
    return TR_WG_OK;
}

static int check_3x2_living(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int32_t type)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t num2 = 36;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6 = 0;
    int32_t num7;
    int32_t num8;
    int32_t k;
    int32_t l;
    int flag = 0;
    int allow;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (type != TR_TILE_LARGE_PILE2)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (!in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    num = j;
    num3 = (int32_t)w->state[id].frame_y / num2;
    num4 = (int32_t)w->state[id].frame_y % num2;
    num = cs_sub(num, num4 / 18);
    num5 = (int32_t)w->state[id].frame_x / 18;
    while (num5 > 2) {
        num5 = cs_sub(num5, 3);
        num6 = cs_add(num6, 1);
    }
    num5 = cs_sub(i, num5);
    num7 = cs_mul(num6, 54);
    num8 = cs_add(num, 2);
    for (k = num5; k < cs_add(num5, 3); k = cs_add(k, 1)) {
        for (l = num; l < num8; l = cs_add(l, 1)) {
            if (!in_array(w, k, l))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, k, l);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || w->state[id].frame_x != (int16_t)((k - num5) * 18 + num7)
                || w->state[id].frame_y
                    != (int16_t)((l - num) * 18 + num3 * 36))
                flag = 1;
        }
        allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, k, num8);
        if (allow < 0)
            return TR_WG_CS_EXCEPTION;
        if (!allow)
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num5; k < cs_add(num5, 3); k = cs_add(k, 1)) {
        for (l = num; l < cs_add(num, 3); l = cs_add(l, 1)) {
            if (!in_array(w, k, l)) {
                sim->destroy_object = false;
                return TR_WG_CS_EXCEPTION;
            }
            id = tr_tile_id(w, k, l);
            if ((int32_t)w->tile_type[id] == type && active_at(w, id)) {
                rc = kill_local(w, k, l);
                if (rc != TR_WG_OK) {
                    sim->destroy_object = false;
                    return rc;
                }
            }
        }
    }
    sim->destroy_object = false;
    {
        tr_lt_frame_ctx_t ctx;

        memset(&ctx, 0, sizeof(ctx));
        for (k = cs_sub(num5, 1); k < cs_add(num5, 4); k = cs_add(k, 1)) {
            for (l = cs_sub(num, 1); l < cs_add(num, 4); l = cs_add(l, 1)) {
                rc = frame_cell(sim, &ctx, k, l, 0);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int frame_platform(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num4 = -1;
    int32_t num5 = -1;
    int32_t rx = 90;
    int sl;

    if (!in_array(w, i, j) || !in_array(w, i - 1, j) || !in_array(w, i + 1, j)
        || !in_array(w, i - 1, j + 1) || !in_array(w, i + 1, j + 1)
        || !in_array(w, i - 1, j - 1) || !in_array(w, i + 1, j - 1))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (active_at(w, tr_tile_id(w, i - 1, j))) {
        num5 = (int32_t)w->tile_type[tr_tile_id(w, i - 1, j)];
        if (tr_tile_is_stone(num5))
            num5 = 1;
        if (tr_tile_sets_platforms(num5))
            num5 = (int32_t)w->tile_type[id];
    }
    if (active_at(w, tr_tile_id(w, i + 1, j))) {
        num4 = (int32_t)w->tile_type[tr_tile_id(w, i + 1, j)];
        if (tr_tile_is_stone(num4))
            num4 = 1;
        if (tr_tile_sets_platforms(num4))
            num4 = (int32_t)w->tile_type[id];
    }
    if (num4 >= 0 && !tile_solid_tbl(sim, num4))
        num4 = -1;
    if (num5 >= 0 && !tile_solid_tbl(sim, num5))
        num5 = -1;
    sl = (int32_t)w->tile_type[id];
    if (num5 == sl && half_at(w, tr_tile_id(w, i - 1, j)) != half_at(w, id))
        num5 = -1;
    if (num4 == sl && half_at(w, tr_tile_id(w, i + 1, j)) != half_at(w, id))
        num4 = -1;
    if (num5 != -1 && num5 != sl && half_at(w, id))
        num5 = -1;
    if (num4 != -1 && num4 != sl && half_at(w, id))
        num4 = -1;
    if (num5 == sl && num4 == sl)
        rx = 0;
    else if (num5 == sl && num4 == -1)
        rx = 18;
    else if (num5 == -1 && num4 == sl)
        rx = 36;
    else if (num5 != sl && num4 == sl)
        rx = 54;
    else if (num5 == sl && num4 != sl)
        rx = 72;
    else if (num5 != sl && num5 != -1 && num4 == -1)
        rx = 108;
    else if (num5 == -1 && num4 != sl && num4 != -1)
        rx = 126;
    else
        rx = 90;
    w->state[id].frame_x = (int16_t)rx;
    return TR_WG_OK;
}

static int frame_cell(tr_worldgen_sim_t *sim, tr_lt_frame_ctx_t *ctx, int32_t i,
                      int32_t j, int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int rc;
    int mx;
    int my;

    mx = max_x(sim);
    my = max_y(sim);
    if (!(i > 5 && j > 5 && i < mx - 5 && j < my - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        set_half(w, id, 0);
        set_slope(w, id, 0);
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
    if (type == TR_TILE_LIVING_WOOD || type == TR_TILE_LEAF_BLOCK)
        return frame_living_wood_leaf(sim, ctx, i, j, reset_frame);
    if (tr_worldgen_tbl_frame_important(type)) {
        switch (type) {
        case TR_TILE_CLOSED_DOOR:
            return check_door_closed(sim, i, j);
        case TR_TILE_CHAIR:
            return check_1x2(sim, i, j, (uint16_t)type);
        case TR_TILE_PLATFORM:
            return frame_platform(sim, i, j);
        case TR_TILE_LARGE_PILE2:
            /* INTEGRATE: tr_worldgen_check_3x2 kill path SquareTileFrames
             * 191/192 neighbors and fails closed. Local validate/kill. */
            return check_3x2_living(sim, i, j, type);
        case TR_TILE_LIVING_LOOM:
            return check_3x3(sim, i, j, type);
        case TR_TILE_SMALL_PILE:
            return TR_WG_OK;
        default:
            if (furniture_ok(type))
                return TR_WG_OK;
            rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
            if (rc == TR_WG_ERR_UNIMPLEMENTED)
                return TR_WG_OK;
            return rc;
        }
    }
    {
        int16_t old_x = w->state[id].frame_x;
        int16_t old_y = w->state[id].frame_y;

        rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
        if (rc == TR_WG_ERR_UNIMPLEMENTED)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
        if (w->state[id].frame_x != old_x && w->state[id].frame_y != old_y
            && old_x >= 0 && old_y >= 0) {
            int32_t nx[4];
            int32_t ny[4];
            int32_t q;

            nx[0] = i - 1;
            ny[0] = j;
            nx[1] = i + 1;
            ny[1] = j;
            nx[2] = i;
            ny[2] = j - 1;
            nx[3] = i;
            ny[3] = j + 1;
            for (q = 0; q < 4; q = cs_add(q, 1)) {
                size_t nid;
                int32_t nt;

                if (!in_array(w, nx[q], ny[q]))
                    continue;
                nid = tr_tile_id(w, nx[q], ny[q]);
                if (!active_at(w, nid))
                    continue;
                nt = (int32_t)w->tile_type[nid];
                if (nt == TR_TILE_LIVING_WOOD || nt == TR_TILE_LEAF_BLOCK) {
                    rc = frame_living_wood_leaf(sim, ctx, nx[q], ny[q], 0);
                    if (rc < 0)
                        return rc;
                }
            }
        }
        return rc;
    }
}

static int square_tile_frame_living(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame)
{
    tr_lt_frame_ctx_t ctx;
    int rc;

    memset(&ctx, 0, sizeof(ctx));
    rc = frame_cell(sim, &ctx, i - 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i - 1, j, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i - 1, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i, j + 1, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i + 1, j - 1, 0);
    if (rc < 0)
        return rc;
    rc = frame_cell(sim, &ctx, i + 1, j, 0);
    if (rc < 0)
        return rc;
    return frame_cell(sim, &ctx, i + 1, j + 1, 0);
}

static int place_empty(const tr_worldgen_sim_t *sim, int32_t i, int32_t j)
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

static int place_3x2_187(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t num;
    int flag2 = 1;
    int st;
    int16_t num2;

    if (x < 5 || x > max_x(sim) - 5 || y < 5 || y > max_y(sim) - 5)
        return TR_WG_OK;
    num = cs_sub(y, 1);
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = num; j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag2 = 0;
        }
        if (!in_array(w, i, cs_add(y, 1)))
            return TR_WG_OK;
        st = tr_worldgen_solid_tile2(sim, i, cs_add(y, 1));
        if (st < 0)
            return st;
        if (!st)
            flag2 = 0;
    }
    if (!flag2)
        return TR_WG_OK;
    num2 = (int16_t)(54 * style);
    for (i = 0; i < 3; i = cs_add(i, 1)) {
        for (j = 0; j < 2; j = cs_add(j, 1)) {
            int32_t tx = cs_add(cs_sub(x, 1), i);
            int32_t ty = cs_add(cs_sub(y, 1), j);
            size_t id = tr_tile_id(w, tx, ty);

            w->tile_type[id] = (uint16_t)TR_TILE_LARGE_PILE2;
            set_active(w, id, 1);
            w->state[id].frame_x = (int16_t)((int32_t)num2 + i * 18);
            w->state[id].frame_y = (int16_t)(j * 18);
        }
    }
    return TR_WG_OK;
}

static int place_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j, int32_t style)
{
    tr_world_t *w = sim->world;
    int32_t num = style / 36;
    int32_t num2 = style % 36;
    int32_t num3 = cs_mul(54, num);
    int32_t num4 = cs_mul(54, num2);
    int solid_up;
    int solid_dn;
    int32_t draw;
    size_t id;

    if (!in_array(w, i, cs_sub(j, 2)) || !in_array(w, i, cs_add(j, 2)))
        return 0;
    id = tr_tile_id(w, i, cs_sub(j, 2));
    solid_up = nactive_at(w, id) && tile_solid_tbl(sim, (int32_t)w->tile_type[id]);
    solid_dn = tr_worldgen_solid_tile(sim, i, cs_add(j, 2), 0);
    if (solid_dn < 0)
        return solid_dn;
    if (!(solid_up && solid_dn))
        return 0;
    id = tr_tile_id(w, i, cs_sub(j, 1));
    set_active(w, id, 1);
    w->tile_type[id] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[id].frame_y = tr_i32_to_i16(num4);
    draw = tr_rng_next_max(&sim->gen_rand, 3, 19805u);
    w->state[id].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    id = tr_tile_id(w, i, j);
    set_active(w, id, 1);
    w->tile_type[id] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[id].frame_y = tr_i32_to_i16(cs_add(num4, 18));
    draw = tr_rng_next_max(&sim->gen_rand, 3, 19809u);
    w->state[id].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    id = tr_tile_id(w, i, cs_add(j, 1));
    set_active(w, id, 1);
    w->tile_type[id] = (uint16_t)TR_TILE_CLOSED_DOOR;
    w->state[id].frame_y = tr_i32_to_i16(cs_add(num4, 36));
    draw = tr_rng_next_max(&sim->gen_rand, 3, 19813u);
    w->state[id].frame_x = tr_i32_to_i16(cs_add(num3, cs_mul(draw, 18)));
    return 1;
}

static int place_1x2(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w = sim->world;
    int st;
    int16_t num;
    size_t id;

    if (!in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    st = tr_worldgen_solid_tile2(sim, x, cs_add(y, 1));
    if (st < 0)
        return st;
    if (!(st && !active_at(w, tr_tile_id(w, x, cs_sub(y, 1)))))
        return TR_WG_OK;
    num = (int16_t)(style * 40);
    id = tr_tile_id(w, x, cs_sub(y, 1));
    set_active(w, id, 1);
    w->state[id].frame_y = num;
    w->state[id].frame_x = 0;
    w->tile_type[id] = type;
    id = tr_tile_id(w, x, y);
    set_active(w, id, 1);
    w->state[id].frame_y = (int16_t)((int32_t)num + 18);
    w->state[id].frame_x = 0;
    w->tile_type[id] = type;
    return TR_WG_OK;
}

static int place_3x3_loom(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t style)
{
    tr_world_t *w = sim->world;
    int flag = 1;
    int32_t i;
    int32_t j;
    int32_t num = -2;
    int st;
    int16_t num2;

    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        for (j = cs_add(y, num); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, cs_add(y, 1)))
            return TR_WG_OK;
        st = tr_worldgen_solid_tile2(sim, i, cs_add(y, 1));
        if (st < 0)
            return st;
        if (!st)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    num2 = (int16_t)(style * 18 * 3);
    for (j = 0; j < 3; j = cs_add(j, 1)) {
        for (i = 0; i < 3; i = cs_add(i, 1)) {
            int32_t tx = cs_add(cs_sub(x, 1), i);
            int32_t ty = cs_add(cs_add(y, num), j);
            size_t id = tr_tile_id(w, tx, ty);

            set_active(w, id, 1);
            w->state[id].frame_y = (int16_t)(j * 18);
            w->state[id].frame_x = (int16_t)((int32_t)num2 + i * 18);
            w->tile_type[id] = (uint16_t)TR_TILE_LIVING_LOOM;
        }
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with tr_worldgen_place_tile types 10, 15, 19, 304.
 * WorldGen.cs 43257 (10), 43408 (15), 43587 (19), 43352 (304 via 300-308). */
static int place_tile_living(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t type, int32_t style)
{
    tr_world_t *w;
    size_t id;
    int solid_num;
    int rc;
    int placed = 0;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    solid_num = tile_solid_tbl(sim, type);
    if (solid_num < 0)
        solid_num = 0;
    if (!(place_empty(sim, i, j) || !solid_num))
        return TR_WG_OK;
    if (type == TR_TILE_LARGE_PILE2) {
        rc = place_3x2_187(sim, i, j, style);
        if (rc < 0)
            return rc;
        rc = square_tile_frame_living(sim, i, j, 1);
        if (rc < 0)
            return rc;
    } else if (type == TR_TILE_CLOSED_DOOR) {
        if (!in_array(w, i, cs_sub(j, 3)) || !in_array(w, i, cs_add(j, 3)))
            return TR_WG_OK;
        if (!active_at(w, tr_tile_id(w, i, cs_sub(j, 1)))
            && !active_at(w, tr_tile_id(w, i, cs_sub(j, 2)))
            && active_at(w, tr_tile_id(w, i, cs_sub(j, 3)))
            && tile_solid_tbl(sim, (int32_t)w->tile_type[tr_tile_id(
                                       w, i, cs_sub(j, 3))])) {
            placed = place_door(sim, i, cs_sub(j, 1), style);
            if (placed < 0)
                return placed;
            rc = square_tile_frame_living(sim, i, j, 1);
            if (rc < 0)
                return rc;
        } else {
            if (active_at(w, tr_tile_id(w, i, cs_add(j, 1)))
                || active_at(w, tr_tile_id(w, i, cs_add(j, 2)))
                || !active_at(w, tr_tile_id(w, i, cs_add(j, 3)))
                || !tile_solid_tbl(sim, (int32_t)w->tile_type[tr_tile_id(
                                            w, i, cs_add(j, 3))]))
                return TR_WG_OK;
            placed = place_door(sim, i, cs_add(j, 1), style);
            if (placed < 0)
                return placed;
            rc = square_tile_frame_living(sim, i, j, 1);
            if (rc < 0)
                return rc;
        }
    } else if (type == TR_TILE_CHAIR) {
        rc = place_1x2(sim, i, j, (uint16_t)type, style);
        if (rc < 0)
            return rc;
        rc = square_tile_frame_living(sim, i, j, 1);
        if (rc < 0)
            return rc;
    } else if (type == TR_TILE_PLATFORM) {
        w->state[id].frame_y = (int16_t)(18 * style);
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)type;
    } else if (type == TR_TILE_LIVING_LOOM) {
        rc = place_3x3_loom(sim, i, j, style);
        if (rc < 0)
            return rc;
        rc = square_tile_frame_living(sim, i, j, 1);
        if (rc < 0)
            return rc;
    } else {
        return TR_WG_ERR_UNIMPLEMENTED;
    }
    if (active_at(w, id)) {
        rc = square_tile_frame_living(sim, i, j, 1);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static int place_small_pile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int16_t frame_y;
    int16_t frame_x;
    int st0;
    int st1;
    size_t id;

    if (!in_array(w, i, j) || !in_array(w, cs_add(i, 1), j)
        || !in_array(w, i, cs_add(j, 1))
        || !in_array(w, cs_add(i, 1), cs_add(j, 1)))
        return TR_WG_OK;
    if (tr_worldgen_tile_lava_with_amount(w, tr_tile_id(w, i, j)))
        return TR_WG_OK;
    frame_y = (int16_t)(y * 18);
    frame_x = (int16_t)(x * 18);
    if (y == 1) {
        int flag = 0;

        frame_x = (int16_t)(x * 36);
        st0 = tr_worldgen_solid_tile2(sim, i, cs_add(j, 1));
        st1 = tr_worldgen_solid_tile2(sim, cs_add(i, 1), cs_add(j, 1));
        if (st0 < 0)
            return st0;
        if (st1 < 0)
            return st1;
        if (st0 && st1 && !active_at(w, tr_tile_id(w, i, j))
            && !active_at(w, tr_tile_id(w, cs_add(i, 1), j)))
            flag = 1;
        if (flag) {
            id = tr_tile_id(w, i, j);
            set_active(w, id, 1);
            w->state[id].frame_y = frame_y;
            w->state[id].frame_x = frame_x;
            w->tile_type[id] = (uint16_t)TR_TILE_SMALL_PILE;
            id = tr_tile_id(w, cs_add(i, 1), j);
            set_active(w, id, 1);
            w->state[id].frame_y = frame_y;
            w->state[id].frame_x = (int16_t)((int32_t)frame_x + 18);
            w->tile_type[id] = (uint16_t)TR_TILE_SMALL_PILE;
        }
        return TR_WG_OK;
    }
    st0 = tr_worldgen_solid_tile2(sim, i, cs_add(j, 1));
    if (st0 < 0)
        return st0;
    if (st0 && !active_at(w, tr_tile_id(w, i, j))) {
        id = tr_tile_id(w, i, j);
        set_active(w, id, 1);
        w->state[id].frame_y = frame_y;
        w->state[id].frame_x = frame_x;
        w->tile_type[id] = (uint16_t)TR_TILE_SMALL_PILE;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 17426 / 17228: current 19/15/304/21/10, above 15/304/21/10,
 * below 10 only. */
static int skip_carve_furniture(uint16_t cur, uint16_t above, uint16_t below)
{
    if (cur == 19u || cur == 15u || cur == 304u || cur == 21u || cur == 10u)
        return 1;
    if (above == 15u || above == 304u || above == 21u || above == 10u)
        return 1;
    if (below == 10u)
        return 1;
    return 0;
}

/* WorldGen.cs 17090-17269 GrowLivingTree_HorizontalTunnel. */
int tr_worldgen_grow_living_tree_horizontal_tunnel(tr_worldgen_sim_t *sim,
                                                   int32_t i, int32_t j,
                                                   int *ok)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3 = 80;
    int32_t num4 = 1;
    int32_t k;
    int flag4 = 0;
    int flag5 = 0;
    int32_t num10;
    int32_t num11;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ok)
        *ok = 0;
    w = sim->world;
    num = i;
    num2 = i;
    if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_TUN_DIR) == 0)
        num4 = cs_mul(num4, -1);
    for (k = 0; k < 2; k = cs_add(k, 1)) {
        int flag = 0;

        if (num == i && num4 > 0) {
            int32_t l;

            for (l = cs_add(i, 5); l < cs_add(i, num3); l = cs_add(l, 1)) {
                int32_t m;
                int32_t n;

                if (!tr_worldgen_in_world_sim(sim, l, j, 10)) {
                    if (ok)
                        *ok = 0;
                    return TR_WG_OK;
                }
                if ((double)j < sim->main_world_surface) {
                    for (m = cs_sub(j, 7);
                         m <= cs_add(j, 7) && in_array(w, l, m)
                         && w->wall_type[tr_tile_id(w, l, m)] != 0;
                         m = cs_add(m, 1)) {
                    }
                }
                if (!in_array(w, l, j))
                    return TR_WG_CS_EXCEPTION;
                if (w->tile_type[tr_tile_id(w, l, j)] == (uint16_t)TR_TILE_SPIKE) {
                    flag = 1;
                    break;
                }
                if (w->tile_type[tr_tile_id(w, l, j)]
                    == (uint16_t)TR_TILE_LIVING_WOOD) {
                    for (n = cs_sub(j, 2); n <= j; n = cs_add(n, 1)) {
                        if (!in_array(w, cs_add(l, 2), n))
                            return TR_WG_CS_EXCEPTION;
                        if (w->wall_type[tr_tile_id(w, cs_add(l, 2), n)]
                            != (uint16_t)TR_WALL_LIVING_WOOD)
                            flag = 1;
                    }
                    if (!flag) {
                        k = 2;
                        num2 = cs_add(l, 2);
                    }
                    break;
                }
                if (active_at(w, tr_tile_id(w, l, j)))
                    continue;
                {
                    int flag2 = 1;
                    int32_t num5;

                    for (num5 = cs_sub(j, 2); num5 <= j; num5 = cs_add(num5, 1)) {
                        if ((double)j < sim->main_world_surface + 3.0
                            && (w->wall_type[tr_tile_id(w, cs_add(l, 1), num5)]
                                    == 0
                                || w->wall_type[tr_tile_id(w, cs_add(l, 2),
                                                           num5)]
                                    == 0
                                || w->wall_type[tr_tile_id(w, cs_add(l, 3),
                                                           num5)]
                                    == 0)) {
                            if (ok)
                                *ok = 0;
                            return TR_WG_OK;
                        }
                        if (active_at(w, tr_tile_id(w, l, num5))
                            || active_at(w, tr_tile_id(w, cs_add(l, 1), num5))
                            || active_at(w, tr_tile_id(w, cs_add(l, 2), num5)))
                            flag2 = 0;
                    }
                    if (flag2) {
                        k = 2;
                        num2 = l;
                        break;
                    }
                }
            }
        }
        flag = 0;
        if (num2 == i && num4 < 0) {
            int32_t num6;

            for (num6 = cs_sub(i, 5); num6 > cs_sub(i, num3);
                 num6 = cs_sub(num6, 1)) {
                int32_t num7;
                int32_t num8;

                if (!tr_worldgen_in_world_sim(sim, num6, j, 10)) {
                    if (ok)
                        *ok = 0;
                    return TR_WG_OK;
                }
                if ((double)j < sim->main_world_surface) {
                    for (num7 = cs_sub(j, 7);
                         num7 <= cs_add(j, 7) && in_array(w, num6, num7)
                         && w->wall_type[tr_tile_id(w, num6, num7)] != 0;
                         num7 = cs_add(num7, 1)) {
                    }
                }
                if (!in_array(w, num6, j))
                    return TR_WG_CS_EXCEPTION;
                if (w->tile_type[tr_tile_id(w, num6, j)]
                    == (uint16_t)TR_TILE_SPIKE) {
                    flag = 1;
                    break;
                }
                if (w->tile_type[tr_tile_id(w, num6, j)]
                    == (uint16_t)TR_TILE_LIVING_WOOD) {
                    for (num8 = cs_sub(j, 2); num8 <= j; num8 = cs_add(num8, 1)) {
                        if (!in_array(w, cs_sub(num6, 3), num8))
                            return TR_WG_CS_EXCEPTION;
                        if (w->wall_type[tr_tile_id(w, cs_sub(num6, 3), num8)]
                            != (uint16_t)TR_WALL_LIVING_WOOD)
                            flag = 1;
                    }
                    if (!flag) {
                        k = 2;
                        num = cs_sub(num6, 2);
                    }
                    break;
                }
                if (!active_at(w, tr_tile_id(w, num6, j))) {
                    int flag3 = 1;
                    int32_t num9;

                    for (num9 = cs_sub(j, 2); num9 <= j; num9 = cs_add(num9, 1)) {
                        if ((double)j < sim->main_world_surface + 3.0
                            && (w->wall_type[tr_tile_id(w, cs_sub(num6, 1),
                                                        num9)]
                                    == 0
                                || w->wall_type[tr_tile_id(w, cs_sub(num6, 2),
                                                           num9)]
                                    == 0
                                || w->wall_type[tr_tile_id(w, cs_sub(num6, 3),
                                                           num9)]
                                    == 0)) {
                            if (ok)
                                *ok = 0;
                            return TR_WG_OK;
                        }
                        if (active_at(w, tr_tile_id(w, num6, num9))
                            || active_at(w, tr_tile_id(w, cs_sub(num6, 1), num9))
                            || active_at(w, tr_tile_id(w, cs_sub(num6, 2), num9)))
                            flag3 = 0;
                    }
                    if (flag3) {
                        k = 2;
                        num = num6;
                        break;
                    }
                }
            }
        }
        num4 = cs_mul(num4, -1);
    }
    if (num == num2) {
        if (ok)
            *ok = 0;
        return TR_WG_OK;
    }
    for (num10 = cs_sub(j, 5); num10 <= cs_add(j, 1); num10 = cs_add(num10, 1)) {
        for (num11 = num; num11 <= num2; num11 = cs_add(num11, 1)) {
            int32_t num12 = 2;
            size_t id;
            int32_t abs_r;
            int32_t abs_l;

            if (!in_array(w, num11, num10) || !in_array(w, num11, cs_sub(num10, 1))
                || !in_array(w, num11, cs_add(num10, 1)))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, num11, num10);
            abs_r = num11 - num2;
            if (abs_r < 0)
                abs_r = -abs_r;
            abs_l = num11 - num;
            if (abs_l < 0)
                abs_l = -abs_l;
            if (abs_r > 3 && abs_l > 3)
                num12 = 4;
            if (w->wall_type[id] != (uint16_t)TR_WALL_LIVING_WOOD
                && w->tile_type[id] != 19u && w->tile_type[id] != 15u
                && w->tile_type[id] != 304u && w->tile_type[id] != 21u
                && w->tile_type[id] != 10u) {
                if (!wall_dungeon(w->wall_type[id])
                    && (!active_at(w, id)
                        || (!wall_dungeon(
                                w->wall_type[tr_tile_id(w, num11,
                                                        cs_sub(num10, 1))])
                            && !wall_dungeon(w->wall_type[tr_tile_id(
                                w, num11, cs_add(num10, 1))])))) {
                    set_active(w, id, 1);
                    w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
                    set_half(w, id, 0);
                }
                if (w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] == 40u)
                    w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] = 0;
                if (w->tile_type[tr_tile_id(w, num11, cs_add(num10, 1))] == 40u)
                    w->tile_type[tr_tile_id(w, num11, cs_add(num10, 1))] = 0;
            }
            if (num10 >= cs_sub(j, num12) && num10 <= j
                && w->tile_type[id] != 19u && w->tile_type[id] != 15u
                && w->tile_type[id] != 304u && w->tile_type[id] != 21u
                && w->tile_type[id] != 10u
                && w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] != 15u
                && w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] != 304u
                && w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] != 21u
                && w->tile_type[tr_tile_id(w, num11, cs_sub(num10, 1))] != 10u
                && w->tile_type[tr_tile_id(w, num11, cs_add(num10, 1))] != 10u) {
                if (!wall_dungeon(w->wall_type[id]))
                    w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
                w->liquid[id].amount = 0;
                set_active(w, id, 0);
            }
            if (num10 != j)
                continue;
            {
                int32_t style = 7;

                if (wall_dungeon(w->wall_type[id])
                    || wall_dungeon(
                        w->wall_type[tr_tile_id(w, num11, cs_sub(num10, 1))])
                    || wall_dungeon(
                        w->wall_type[tr_tile_id(w, num11, cs_sub(num10, 2))]))
                    style = 13;
                if (num11 <= cs_add(num, 4) && !flag4) {
                    if (w->tile_type[tr_tile_id(w, cs_sub(num11, 1), num10)]
                            == 10u
                        || w->tile_type[tr_tile_id(w, cs_add(num11, 1), num10)]
                            == 10u) {
                        flag4 = 1;
                    } else if (tr_rng_next_max(&sim->gen_rand, 3,
                                               SITE_LT_TUN_DOOR)
                               == 0) {
                        rc = place_tile_living(sim, num11, num10,
                                               TR_TILE_CLOSED_DOOR, style);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[tr_tile_id(w, num11, num10)] == 10u)
                            flag4 = 1;
                    }
                }
                if (num11 < cs_sub(num2, 4) || flag5)
                    continue;
                if (w->tile_type[tr_tile_id(w, cs_sub(num11, 1), num10)] == 10u
                    || w->tile_type[tr_tile_id(w, cs_add(num11, 1), num10)]
                        == 10u) {
                    flag5 = 1;
                } else if (tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_TUN_DOOR)
                           == 0) {
                    rc = place_tile_living(sim, num11, num10,
                                           TR_TILE_CLOSED_DOOR, style);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->tile_type[tr_tile_id(w, num11, num10)] == 10u)
                        flag5 = 1;
                }
            }
        }
    }
    if (ok)
        *ok = 1;
    return TR_WG_OK;
}

/* WorldGen.cs 17563-17732 GrowLivingTreePassageRoom. */
int tr_worldgen_grow_living_tree_passage_room(tr_worldgen_sim_t *sim,
                                              int32_t minl, int32_t minr,
                                              int32_t y)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;
    int32_t j;
    int32_t i2;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t contain;
    int placed;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num = tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_ROOM_DIR);
    if (num == 0)
        num = -1;
    num2 = cs_sub(y, 2);
    num3 = (minl + minr) / 2;
    if (num < 0)
        num3 = cs_sub(num3, 1);
    if (num > 0)
        num3 = cs_add(num3, 1);
    rc = next_range_or_throw(&sim->gen_rand, 15, 30, SITE_LT_ROOM_W, &num4);
    if (rc != TR_WG_OK)
        return rc;
    num5 = cs_add(num3, num4);
    if (num < 0) {
        num5 = num3;
        num3 = cs_sub(num3, num4);
    }
    for (i = num3; i < num5; i = cs_add(i, 1)) {
        for (j = cs_sub(y, 20); j < cs_add(y, 10); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            if (w->wall_type[tr_tile_id(w, i, j)] == 0
                && !active_at(w, tr_tile_id(w, i, j))
                && (double)j < sim->main_world_surface)
                return TR_WG_OK;
        }
    }
    sim->d_min_x = num3;
    sim->d_max_x = num5;
    if (num < 0)
        sim->d_min_x = cs_sub(sim->d_min_x, 40);
    else
        sim->d_max_x = cs_add(sim->d_max_x, 40);
    for (i = num3; i <= num5; i = cs_add(i, 1)) {
        for (j = cs_sub(num2, 2); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, cs_sub(i, 1), j) || !in_array(w, cs_add(i, 1), j)
                || !in_array(w, i, cs_sub(j, 1))
                || !in_array(w, i, cs_add(j, 1)))
                return TR_WG_CS_EXCEPTION;
            if (w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] == 40u)
                w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] = 0;
            if (w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] == 40u)
                w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] = 0;
            if (w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))] == 40u)
                w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))] = 0;
            if (w->tile_type[tr_tile_id(w, i, cs_add(j, 1))] == 40u)
                w->tile_type[tr_tile_id(w, i, cs_add(j, 1))] = 0;
            id = tr_tile_id(w, i, j);
            if (w->wall_type[id] != (uint16_t)TR_WALL_LIVING_WOOD
                && w->tile_type[id] != 19u) {
                set_active(w, id, 1);
                w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
                set_half(w, id, 0);
            }
            if (j >= num2 && j <= y) {
                w->liquid[id].amount = 0;
                w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
                set_active(w, id, 0);
            }
        }
    }
    i2 = cs_add((minl + minr) / 2, cs_mul(3, num));
    rc = place_tile_living(sim, i2, y, TR_TILE_CLOSED_DOOR, 7);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 5, 9, SITE_LT_ROOM_CHAIR, &num6);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 4, 6, SITE_LT_ROOM_CHAIR2, &num7);
    if (rc != TR_WG_OK)
        return rc;
    if (num < 0) {
        num5 = cs_add(num3, num6);
        num3 = cs_sub(num3, num6);
    } else {
        num3 = cs_sub(num5, num6);
        num5 = cs_add(num5, num6);
    }
    num2 = cs_sub(y, num7);
    for (i = cs_sub(num3, 2); i <= cs_add(num5, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(num2, 2); j <= cs_add(y, 2); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            /* C# writes type 40 back onto type 40. Preserve the reads. */
            if (w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] == 40u)
                w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] = 40;
            if (w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] == 40u)
                w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] = 40;
            if (w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))] == 40u)
                w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))] = 40;
            if (w->tile_type[tr_tile_id(w, i, cs_add(j, 1))] == 40u)
                w->tile_type[tr_tile_id(w, i, cs_add(j, 1))] = 40;
            id = tr_tile_id(w, i, j);
            if (w->wall_type[id] != (uint16_t)TR_WALL_LIVING_WOOD
                && w->tile_type[id] != 19u) {
                set_active(w, id, 1);
                w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
                set_half(w, id, 0);
            }
            if (j >= num2 && j <= y && i >= num3 && i <= num5) {
                w->liquid[id].amount = 0;
                w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
                set_active(w, id, 0);
            }
        }
    }
    i2 = cs_sub(num3, 2);
    if (num < 0)
        i2 = cs_add(num5, 2);
    rc = place_tile_living(sim, i2, y, TR_TILE_CLOSED_DOOR, 7);
    if (rc != TR_WG_OK)
        return rc;
    num8 = num5;
    if (num < 0)
        num8 = num3;
    num9 = 2;
    if (tr_rng_next_max(&sim->gen_rand, num9, SITE_LT_ROOM_CHAIR) == 0) {
        num9 = cs_add(num9, 2);
        rc = place_tile_living(sim, num8, y, TR_TILE_CHAIR, 5);
        if (rc != TR_WG_OK)
            return rc;
        if (num < 0) {
            if (!in_array(w, num8, cs_sub(y, 1)) || !in_array(w, num8, y))
                return TR_WG_CS_EXCEPTION;
            w->state[tr_tile_id(w, num8, cs_sub(y, 1))].frame_x
                = (int16_t)((int32_t)w->state[tr_tile_id(w, num8,
                                                         cs_sub(y, 1))]
                                .frame_x
                            + 18);
            w->state[tr_tile_id(w, num8, y)].frame_x
                = (int16_t)((int32_t)w->state[tr_tile_id(w, num8, y)].frame_x
                            + 18);
        }
    }
    num8 = cs_sub(num5, 2);
    if (num < 0)
        num8 = cs_add(num3, 2);
    rc = place_tile_living(sim, num8, y, TR_TILE_LIVING_LOOM, 0);
    if (rc != TR_WG_OK)
        return rc;
    num8 = cs_sub(num5, 4);
    if (num < 0)
        num8 = cs_add(num3, 4);
    if (tr_rng_next_max(&sim->gen_rand, num9, SITE_LT_ROOM_CHAIR2) == 0) {
        rc = place_tile_living(sim, num8, y, TR_TILE_CHAIR, 5);
        if (rc != TR_WG_OK)
            return rc;
        if (num > 0) {
            if (!in_array(w, num8, cs_sub(y, 1)) || !in_array(w, num8, y))
                return TR_WG_CS_EXCEPTION;
            w->state[tr_tile_id(w, num8, cs_sub(y, 1))].frame_x
                = (int16_t)((int32_t)w->state[tr_tile_id(w, num8,
                                                         cs_sub(y, 1))]
                                .frame_x
                            + 18);
            w->state[tr_tile_id(w, num8, y)].frame_x
                = (int16_t)((int32_t)w->state[tr_tile_id(w, num8, y)].frame_x
                            + 18);
        }
    }
    num8 = cs_sub(num5, 7);
    if (num < 0)
        num8 = cs_add(num3, 8);
    contain = 832;
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_ROOM_LOOT) == 0)
        contain = 4281;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_add_buried_chest(sim, sim->chests, num8, y, contain, 0, 12,
                                      0, 0, &placed);
    if (rc != TR_WG_OK)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 17390-17561 GrowLivingTree_MakePassage. */
int tr_worldgen_grow_living_tree_make_passage(
    tr_worldgen_sim_t *sim, tr_worldgen_living_tree_workspace_t *ws, int32_t j,
    int32_t width, int32_t *minl, int32_t *minr, int no_secret_room)
{
    tr_world_t *w;
    int flag;
    int32_t num;
    int32_t num2;
    int flag2 = 0;
    int32_t num3 = 5;
    int32_t num4;
    int32_t num5 = 50;
    int32_t num6;
    int32_t num7 = 0;
    int flag3 = 1;
    int32_t num8;
    int rc;

    (void)ws;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    flag = no_secret_room;
    num = *minl;
    num2 = *minr;
    num4 = cs_sub(j, 6);
    rc = next_range_or_throw(&sim->gen_rand, 400, 700, SITE_LT_PASS_LEN, &num6);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 5, 16, SITE_LT_PASS_TURN_H, &num8);
    if (rc != TR_WG_OK)
        return rc;
    while (num6 > 0) {
        int32_t num9;
        int32_t num10;
        int32_t i;

        num4 = cs_add(num4, 1);
        num6 = cs_sub(num6, 1);
        num5 = cs_sub(num5, 1);
        num9 = (*minl + *minr) / 2;
        if (!in_array(w, *minl, num4) || !in_array(w, *minr, num4))
            return TR_WG_CS_EXCEPTION;
        if (!active_at(w, tr_tile_id(w, *minl, num4))
            && w->wall_type[tr_tile_id(w, *minl, num4)]
                == (uint16_t)TR_WALL_LIVING_WOOD
            && !active_at(w, tr_tile_id(w, *minr, num4))
            && w->wall_type[tr_tile_id(w, *minr, num4)]
                == (uint16_t)TR_WALL_LIVING_WOOD) {
            num6 = 0;
            break;
        }
        num10 = 1;
        if (num4 > j && width <= 4)
            num10 = cs_add(num10, 1);
        for (i = cs_sub(*minl, num10); i <= cs_add(*minr, num10);
             i = cs_add(i, 1)) {
            size_t id;

            if (!in_array(w, i, num4) || !in_array(w, cs_sub(i, 1), num4)
                || !in_array(w, cs_add(i, 1), num4)
                || !in_array(w, i, cs_sub(num4, 1))
                || !in_array(w, i, cs_add(num4, 1)))
                return TR_WG_CS_EXCEPTION;
            id = tr_tile_id(w, i, num4);
            if (wall_dungeon(w->wall_type[id])) {
                flag = 1;
                flag2 = 1;
            }
            if (i > cs_sub(num9, 2) && i <= cs_add(num9, 1)) {
                if (num4 > cs_sub(j, 4)) {
                    if (!skip_carve_furniture(
                            w->tile_type[id],
                            w->tile_type[tr_tile_id(w, i, cs_sub(num4, 1))],
                            w->tile_type[tr_tile_id(w, i, cs_add(num4, 1))]))
                        set_active(w, id, 0);
                    if (!wall_dungeon(w->wall_type[id]))
                        w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (!wall_dungeon(
                            w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)])
                        && (w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)] > 0
                            || (double)num4 >= sim->main_world_surface))
                        w->wall_type[tr_tile_id(w, cs_sub(i, 1), num4)]
                            = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (!wall_dungeon(
                            w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)])
                        && (w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)] > 0
                            || (double)num4 >= sim->main_world_surface))
                        w->wall_type[tr_tile_id(w, cs_add(i, 1), num4)]
                            = (uint16_t)TR_WALL_LIVING_WOOD;
                    if (num4 == j && i > cs_sub(num9, 2) && i <= cs_add(num9, 1)) {
                        set_active(w, tr_tile_id(w, i, cs_add(num4, 1)), 0);
                        rc = place_tile_living(sim, i, cs_add(num4, 1),
                                               TR_TILE_PLATFORM, 23);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            } else {
                if (w->tile_type[id] != 15u && w->tile_type[id] != 304u
                    && w->tile_type[id] != 21u && w->tile_type[id] != 10u
                    && w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] != 10u
                    && w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] != 10u) {
                    if (!wall_dungeon(w->wall_type[id])) {
                        w->tile_type[id] = (uint16_t)TR_TILE_LIVING_WOOD;
                        set_active(w, id, 1);
                        set_half(w, id, 0);
                    }
                    if (w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] == 40u)
                        w->tile_type[tr_tile_id(w, cs_sub(i, 1), num4)] = 0;
                    if (w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] == 40u)
                        w->tile_type[tr_tile_id(w, cs_add(i, 1), num4)] = 0;
                }
                if (num4 <= j && num4 > cs_sub(j, 4) && i > cs_sub(*minl, num10)
                    && i <= cs_sub(cs_add(*minr, num10), 1))
                    w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
            }
            if (!sim->gen) {
                rc = square_tile_frame_living(sim, i, num4, 1);
                if (rc < 0)
                    return rc;
                rc = tr_worldgen_square_wall_frame(sim, i, num4, true);
                if (rc < 0)
                    return rc;
            }
        }
        num7 = cs_add(num7, 1);
        if (num7 >= 6) {
            int32_t num11;

            num7 = 0;
            num11 = tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_PASS_TURN);
            if (num11 == 0)
                num11 = -1;
            if (flag3)
                num11 = 2;
            if (num11 == -1
                && in_array(w, cs_sub(*minl, num3), num4)
                && w->wall_type[tr_tile_id(w, cs_sub(*minl, num3), num4)]
                    == (uint16_t)TR_WALL_LIVING_WOOD)
                num11 = 1;
            else if (num11 == 1
                     && in_array(w, cs_add(*minr, num3), num4)
                     && w->wall_type[tr_tile_id(w, cs_add(*minr, num3), num4)]
                         == (uint16_t)TR_WALL_LIVING_WOOD)
                num11 = -1;
            if (num11 == 2) {
                int32_t style = 23;
                int32_t k;

                flag3 = 0;
                if (wall_dungeon(
                        w->wall_type[tr_tile_id(w, *minl, cs_add(num4, 1))])
                    || wall_dungeon(w->wall_type[tr_tile_id(
                        w, cs_add(*minl, 1), cs_add(num4, 1))])
                    || wall_dungeon(w->wall_type[tr_tile_id(
                        w, cs_add(*minl, 2), cs_add(num4, 1))]))
                    style = 12;
                for (k = *minl; k <= *minr; k = cs_add(k, 1)) {
                    if (k > cs_sub(num9, 2) && k <= cs_add(num9, 1)) {
                        set_active(w, tr_tile_id(w, k, cs_add(num4, 1)), 0);
                        rc = place_tile_living(sim, k, cs_add(num4, 1),
                                               TR_TILE_PLATFORM, style);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            } else {
                *minl = cs_add(*minl, num11);
                *minr = cs_add(*minr, num11);
            }
            if (no_secret_room) {
                int ok_tun = 0;

                num8 = cs_sub(num8, 1);
                if (num8 <= 0) {
                    rc = tr_worldgen_grow_living_tree_horizontal_tunnel(
                        sim, num9, num4, &ok_tun);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!ok_tun)
                        rc = next_range_or_throw(&sim->gen_rand, 2, 11,
                                                 SITE_LT_PASS_TUN_FAIL, &num8);
                    else
                        rc = next_range_or_throw(&sim->gen_rand, 5, 21,
                                                 SITE_LT_PASS_TUN_OK, &num8);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            if (num5 <= 0 && !flag) {
                flag = 1;
                rc = tr_worldgen_grow_living_tree_passage_room(sim, *minl, *minr,
                                                               num4);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (flag2) {
            int flag4 = 1;
            int32_t l;
            int32_t m;

            for (l = *minl; l <= *minr; l = cs_add(l, 1)) {
                for (m = cs_add(num4, 1); m <= cs_add(num4, 2); m = cs_add(m, 1)) {
                    int solid = tr_worldgen_solid_tile(sim, l, m, 0);

                    if (solid < 0)
                        return TR_WG_ERR_INVAL;
                    if (solid)
                        flag4 = 0;
                }
            }
            if (flag4)
                num6 = 0;
        } else {
            if (num5 > 0)
                continue;
            {
                int flag5 = 1;
                int32_t n;
                int32_t num12;

                for (n = *minl; n <= *minr; n = cs_add(n, 1)) {
                    for (num12 = cs_add(num4, 1); num12 <= cs_add(num4, 4);
                         num12 = cs_add(num12, 1)) {
                        int solid = tr_worldgen_solid_tile(sim, n, num12, 0);

                        if (solid < 0)
                            return TR_WG_ERR_INVAL;
                        if (solid)
                            flag5 = 0;
                    }
                }
                if (flag5)
                    num6 = 0;
            }
        }
    }
    *minl = num;
    *minr = num2;
    {
        int32_t num13;
        int32_t num14;

        for (num13 = *minl; num13 <= *minr; num13 = cs_add(num13, 1)) {
            for (num14 = cs_sub(j, 3); num14 <= j; num14 = cs_add(num14, 1)) {
                int flag6 = 1;
                int32_t num15;
                int32_t num16;
                size_t id;

                if (!in_array(w, num13, num14))
                    return TR_WG_CS_EXCEPTION;
                id = tr_tile_id(w, num13, num14);
                set_active(w, id, 0);
                for (num15 = cs_sub(num13, 1); num15 <= cs_add(num13, 1);
                     num15 = cs_add(num15, 1)) {
                    for (num16 = cs_sub(num14, 1); num16 <= cs_add(num14, 1);
                         num16 = cs_add(num16, 1)) {
                        if (!in_array(w, num15, num16))
                            return TR_WG_CS_EXCEPTION;
                        if (!active_at(w, tr_tile_id(w, num15, num16))
                            && w->wall_type[tr_tile_id(w, num15, num16)] == 0)
                            flag6 = 0;
                    }
                }
                if (flag6 && !wall_dungeon(w->wall_type[id]))
                    w->wall_type[id] = (uint16_t)TR_WALL_LIVING_WOOD;
            }
        }
    }
    return TR_WG_OK;
}

static int blob_push(tr_worldgen_living_tree_workspace_t *ws, int32_t x,
                     int32_t y, int leaf, int32_t *num2)
{
    if (*num2 >= TR_WG_LIVING_TREE_BLOB_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->blob_x[*num2] = x;
    ws->blob_y[*num2] = y;
    ws->blob_leaf[*num2] = leaf ? 1u : 0u;
    *num2 = cs_add(*num2, 1);
    return TR_WG_OK;
}

/* WorldGen.cs 16357-16754 GrowLivingTree. */
int tr_worldgen_grow_living_tree(tr_worldgen_sim_t *sim,
                                 tr_worldgen_living_tree_workspace_t *ws,
                                 int32_t i, int32_t j, int patch, int *grown)
{
    tr_world_t *w;
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int flag;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t minl;
    int32_t minr;
    int flag2 = 1;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    int32_t num13;
    int32_t n;
    int32_t num18;
    int32_t num19;
    int32_t num20;
    int32_t num21 = 0;
    int32_t num22 = 0;
    int32_t num30;
    int32_t num41;
    int solid;
    int rc;
    uint16_t ground;

    if (grown)
        *grown = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    memset(ws, 0, sizeof(*ws));
    solid = tr_worldgen_solid_tile(sim, i, cs_add(j, 1), 0);
    if (solid < 0)
        return TR_WG_ERR_INVAL;
    if (!solid)
        return TR_WG_OK;
    if (!in_array(w, i, j) || !in_array(w, i, cs_add(j, 1)))
        return TR_WG_OK;
    if (active_at(w, tr_tile_id(w, i, j)))
        return TR_WG_OK;
    ground = w->tile_type[tr_tile_id(w, i, cs_add(j, 1))];
    if (ground != 0 && ground != 2 && ground != 1 && ground != 40
        && !tr_tile_is_ore((int32_t)ground))
        return TR_WG_OK;
    if (j < 150)
        return TR_WG_OK;
    rc = next_range_or_throw(&sim->gen_rand, 2, 3, SITE_LT_TRUNK_L, &num3);
    if (rc != TR_WG_OK)
        return rc;
    num3 = cs_sub(i, num3);
    rc = next_range_or_throw(&sim->gen_rand, 2, 3, SITE_LT_TRUNK_R, &num4);
    if (rc != TR_WG_OK)
        return rc;
    num4 = cs_add(i, num4);
    if (tr_rng_next_max(&sim->gen_rand, 5, SITE_LT_WIDE) == 0) {
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_WIDE_DIR) == 0)
            num3 = cs_sub(num3, 1);
        else
            num4 = cs_add(num4, 1);
    }
    num5 = cs_sub(num4, num3);
    flag = num5 >= 4;
    num6 = cs_sub(i, 50);
    num7 = cs_add(i, 50);
    if (patch) {
        int32_t t;

        num6 = cs_sub(i, 20);
        num7 = cs_add(i, 20);
        rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_LT_PATCH_L, &t);
        if (rc != TR_WG_OK)
            return rc;
        num3 = cs_sub(i, t);
        rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_LT_PATCH_R, &t);
        if (rc != TR_WG_OK)
            return rc;
        num4 = cs_add(i, t);
        flag = num5 >= 4;
    }
    {
        int32_t k;
        int32_t l;

        for (k = num6; k <= num7; k = cs_add(k, 1)) {
            for (l = 5; l < cs_sub(j, 5); l = cs_add(l, 1)) {
                if (!in_array(w, k, l))
                    return TR_WG_CS_EXCEPTION;
                if (active_at(w, tr_tile_id(w, k, l))) {
                    int32_t type;

                    if (!patch)
                        return TR_WG_OK;
                    type = (int32_t)w->tile_type[tr_tile_id(w, k, l)];
                    if (type != 2 && type != 0 && type != 1 && type != 191
                        && type != 192)
                        return TR_WG_OK;
                }
            }
        }
    }
    num8 = num3;
    num9 = num4;
    minl = num3;
    minr = num4;
    rc = next_range_or_throw(&sim->gen_rand, -8, -4, SITE_LT_LEAN, &num10);
    if (rc != TR_WG_OK)
        return rc;
    num11 = tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_LEAN_DIR);
    num12 = j;
    rc = next_range_or_throw(&sim->gen_rand, 5, 15, SITE_LT_LEAN_H, &num13);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL || sim->tile_solid_len <= TR_TILE_SPIKE)
        return TR_WG_ERR_INVAL;
    sim->tile_solid[TR_TILE_SPIKE] = 0;
    while (flag2) {
        int32_t m;

        num10 = cs_add(num10, 1);
        if (num10 > num13) {
            rc = next_range_or_throw(&sim->gen_rand, 5, 15, SITE_LT_LEAN_RESET,
                                     &num13);
            if (rc != TR_WG_OK)
                return rc;
            num10 = 0;
            if (num >= TR_WG_LIVING_TREE_BRANCH_CAP)
                return TR_WG_ERR_OVERFLOW;
            {
                int32_t off;

                rc = next_range_or_throw(&sim->gen_rand, 0, 5, SITE_LT_LEAN_Y,
                                         &off);
                if (rc != TR_WG_OK)
                    return rc;
                ws->branch_y[num] = cs_add(num12, off);
            }
            if (tr_rng_next_max(&sim->gen_rand, 5, SITE_LT_LEAN_FLIP) == 0)
                num11 = (num11 == 0) ? 1 : 0;
            if (num11 == 0) {
                ws->branch_dir[num] = -1;
                ws->branch_x[num] = num3;
                ws->branch_w[num] = cs_sub(num4, num3);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_LEAN_IN) == 0)
                    num3 = cs_add(num3, 1);
                num8 = cs_add(num8, 1);
                num11 = 1;
            } else {
                ws->branch_dir[num] = 1;
                ws->branch_x[num] = num4;
                ws->branch_w[num] = cs_sub(num4, num3);
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_LEAN_IN) == 0)
                    num4 = cs_sub(num4, 1);
                num9 = cs_sub(num9, 1);
                num11 = 0;
            }
            if (num8 == num9)
                flag2 = 0;
            num = cs_add(num, 1);
        }
        for (m = num3; m <= num4; m = cs_add(m, 1)) {
            rc = set_living_wood(w, m, num12);
            if (rc != TR_WG_OK)
                return rc;
        }
        num12 = cs_sub(num12, 1);
    }
    for (n = 0; n < cs_sub(num, 1); n = cs_add(n, 1)) {
        int32_t num14 = cs_add(ws->branch_x[n], ws->branch_dir[n]);
        int32_t num15 = ws->branch_y[n];
        int32_t num16;
        int32_t num17;
        int32_t scale;

        rc = next_range_or_throw(&sim->gen_rand, 20, 30, SITE_LT_ARM_LEN, &scale);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32((double)ws->branch_w[n] * (1.0 + (double)scale * 0.1),
                      &num16);
        if (rc != TR_WG_OK)
            return rc;
        rc = set_living_wood(w, num14, cs_add(num15, 1));
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, 3, 5, SITE_LT_ARM_TWIG, &num17);
        if (rc != TR_WG_OK)
            return rc;
        while (num16 > 0) {
            num16 = cs_sub(num16, 1);
            rc = set_living_wood(w, num14, num15);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_rng_next_max(&sim->gen_rand, 10, SITE_LT_ARM_KINK) == 0)
                num15 = (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_ARM_KINK_DIR)
                         != 0)
                    ? cs_add(num15, 1)
                    : cs_sub(num15, 1);
            else
                num14 = cs_add(num14, ws->branch_dir[n]);
            if (num17 > 0) {
                num17 = cs_sub(num17, 1);
            } else if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_ARM_TWIG)
                       == 0) {
                rc = next_range_or_throw(&sim->gen_rand, 2, 5, SITE_LT_ARM_TWIG,
                                         &num17);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_ARM_TWIG_DIR)
                    == 0) {
                    rc = set_living_wood(w, num14, num15);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = set_living_wood(w, num14, cs_sub(num15, 1));
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num14, num15, 0, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    rc = set_living_wood(w, num14, num15);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = set_living_wood(w, num14, cs_add(num15, 1));
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num14, num15, 0, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            if (num16 == 0) {
                rc = blob_push(ws, num14, num15, 0, &num2);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    num18 = (num3 + num4) / 2;
    num19 = num12;
    rc = next_range_or_throw(&sim->gen_rand, cs_mul(num5, 3), cs_mul(num5, 5),
                             SITE_LT_CROWN_LEN, &num20);
    if (rc != TR_WG_OK)
        return rc;
    while (num20 > 0) {
        int32_t num23;

        rc = set_living_wood(w, num18, num19);
        if (rc != TR_WG_OK)
            return rc;
        if (num21 > 0)
            num21 = cs_sub(num21, 1);
        if (num22 > 0)
            num22 = cs_sub(num22, 1);
        for (num23 = -1; num23 < 2; num23 = cs_add(num23, 1)) {
            int32_t num24;
            int32_t num25;
            int32_t num26;
            int32_t num27;

            if (num23 == 0
                || ((num23 >= 0 || num21 != 0) && (num23 <= 0 || num22 != 0))
                || tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_CROWN_SIDE) != 0)
                continue;
            num24 = num18;
            num25 = num19;
            rc = next_range_or_throw(&sim->gen_rand, num5, cs_mul(num5, 3),
                                     SITE_LT_CROWN_SIDE_LEN, &num26);
            if (rc != TR_WG_OK)
                return rc;
            if (num23 < 0) {
                rc = next_range_or_throw(&sim->gen_rand, 3, 5,
                                         SITE_LT_CROWN_COOL, &num21);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (num23 > 0) {
                rc = next_range_or_throw(&sim->gen_rand, 3, 5,
                                         SITE_LT_CROWN_COOL, &num22);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num27 = 0;
            while (num26 > 0) {
                num26 = cs_sub(num26, 1);
                num24 = cs_add(num24, num23);
                rc = set_living_wood(w, num24, num25);
                if (rc != TR_WG_OK)
                    return rc;
                if (num26 == 0) {
                    rc = blob_push(ws, num24, num25, 1, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->gen_rand, 5, SITE_LT_CROWN_DIP) == 0) {
                    num25 = (tr_rng_next_max(&sim->gen_rand, 2,
                                             SITE_LT_CROWN_DIP_DIR)
                             != 0)
                        ? cs_add(num25, 1)
                        : cs_sub(num25, 1);
                    rc = set_living_wood(w, num24, num25);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (num27 > 0) {
                    num27 = cs_sub(num27, 1);
                } else if (tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_CROWN_TWIG)
                           == 0) {
                    int32_t num28;
                    int32_t num29;
                    int32_t jx;
                    int32_t jy;

                    rc = next_range_or_throw(&sim->gen_rand, 2, 4,
                                             SITE_LT_CROWN_TWIG_H, &num27);
                    if (rc != TR_WG_OK)
                        return rc;
                    num28 = num24;
                    num29 = num25;
                    num29 = (tr_rng_next_max(&sim->gen_rand, 2,
                                              SITE_LT_CROWN_TWIG_DIR)
                             != 0)
                        ? cs_add(num29, 1)
                        : cs_sub(num29, 1);
                    rc = set_living_wood(w, num28, num29);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, num28, num29, 1, &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, -5, 6,
                                             SITE_LT_CROWN_TWIG_JX, &jx);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, -5, 6,
                                             SITE_LT_CROWN_TWIG_JY, &jy);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = blob_push(ws, cs_add(num28, jx), cs_add(num29, jy), 1,
                                   &num2);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
        rc = blob_push(ws, num18, num19, 0, &num2);
        if (rc != TR_WG_OK)
            return rc;
        if (tr_rng_next_max(&sim->gen_rand, 4, SITE_LT_CROWN_WOBBLE) == 0) {
            num18 = (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_CROWN_WOBBLE_DIR)
                     != 0)
                ? cs_add(num18, 1)
                : cs_sub(num18, 1);
            rc = set_living_wood(w, num18, num19);
            if (rc != TR_WG_OK)
                return rc;
        }
        num19 = cs_sub(num19, 1);
        num20 = cs_sub(num20, 1);
    }
    for (num30 = minl; num30 <= minr; num30 = cs_add(num30, 1)) {
        int32_t num31;
        int32_t num32;
        int32_t num33;
        int32_t num34;
        int32_t num35;

        rc = next_range_or_throw(&sim->gen_rand, 1, 6, SITE_LT_ROOT_H, &num31);
        if (rc != TR_WG_OK)
            return rc;
        num32 = cs_add(j, 1);
        while (num31 > 0) {
            solid = tr_worldgen_solid_tile(sim, num30, num32, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            if (solid)
                num31 = cs_sub(num31, 1);
            rc = set_living_wood(w, num30, num32);
            if (rc != TR_WG_OK)
                return rc;
            num32 = cs_add(num32, 1);
        }
        num33 = num32;
        rc = next_range_or_throw(&sim->gen_rand, 2, cs_add(num5, 1),
                                 SITE_LT_ROOT_N, &num34);
        if (rc != TR_WG_OK)
            return rc;
        for (num35 = 0; num35 < num34; num35 = cs_add(num35, 1)) {
            int32_t num36;
            int32_t num37;
            int32_t num38 = 1;
            int32_t num39;
            int32_t num40;
            int32_t lo;
            double span;

            num32 = num33;
            num36 = (minl + minr) / 2;
            num37 = (num30 >= num36) ? 1 : -1;
            if (num30 == num36
                || (num5 > 6
                    && (num30 == cs_sub(num36, 1) || num30 == cs_add(num36, 1))))
                num37 = 0;
            num39 = num37;
            num40 = num30;
            span = (double)num5 * 3.5;
            rc = conv_i32(span, &lo);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, lo, cs_mul(num5, 6),
                                     SITE_LT_ROOT_LEN, &num31);
            if (rc != TR_WG_OK)
                return rc;
            while (num31 > 0) {
                num31 = cs_sub(num31, 1);
                num40 = cs_add(num40, num37);
                if (!in_array(w, num40, num32) || !in_array(w, num40, cs_add(num32, 1)))
                    return TR_WG_CS_EXCEPTION;
                if (w->wall_type[tr_tile_id(w, num40, num32)]
                    != (uint16_t)TR_WALL_LIVING_WOOD) {
                    rc = set_living_wood(w, num40, num32);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                num32 = cs_add(num32, num38);
                if (w->wall_type[tr_tile_id(w, num40, num32)]
                    != (uint16_t)TR_WALL_LIVING_WOOD) {
                    rc = set_living_wood(w, num40, num32);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (!active_at(w, tr_tile_id(w, num40, cs_add(num32, 1)))) {
                    num37 = 0;
                    num38 = 1;
                }
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_ROOT_TURN) == 0) {
                    if (num39 < 0)
                        num37 = (num37 == 0) ? -1 : 0;
                    else if (num39 <= 0)
                        rc = next_range_or_throw(&sim->gen_rand, -1, 2,
                                                 SITE_LT_ROOT_DX, &num37);
                    else
                        num37 = (num37 == 0) ? 1 : 0;
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_LT_ROOT_DY) == 0)
                    num38 = (num38 == 0) ? 1 : 0;
            }
        }
    }
    for (num41 = 0; num41 < num2; num41 = cs_add(num41, 1)) {
        int32_t num42;
        int32_t num43;
        int32_t num44;
        int32_t num45;
        int32_t num46;
        int32_t num48;
        double num47;

        rc = next_range_or_throw(&sim->gen_rand, 5, 8, SITE_LT_BLOB_R, &num42);
        if (rc != TR_WG_OK)
            return rc;
        rc = conv_i32((double)num42 * (1.0 + (double)num5 * 0.05), &num42);
        if (rc != TR_WG_OK)
            return rc;
        if (ws->blob_leaf[num41]) {
            int32_t extra;

            rc = next_range_or_throw(&sim->gen_rand, 6, 12, SITE_LT_BLOB_LEAF,
                                     &extra);
            if (rc != TR_WG_OK)
                return rc;
            num42 = cs_add(extra, num5);
        }
        num43 = cs_sub(ws->blob_x[num41], cs_mul(num42, 2));
        num44 = cs_add(ws->blob_x[num41], cs_mul(num42, 2));
        num45 = cs_sub(ws->blob_y[num41], cs_mul(num42, 2));
        num46 = cs_add(ws->blob_y[num41], cs_mul(num42, 2));
        num47 = 2.0
            - (double)tr_rng_next_max(&sim->gen_rand, 5, SITE_LT_BLOB_OVAL) * 0.1;
        for (num48 = num43; num48 <= num44; num48 = cs_add(num48, 1)) {
            int32_t num49;
            int32_t num50;
            int32_t num51;

            for (num49 = num45; num49 <= num46; num49 = cs_add(num49, 1)) {
                double dx;
                double dy;
                int ax;
                int ay;

                if (!in_array(w, num48, num49))
                    continue;
                if (w->tile_type[tr_tile_id(w, num48, num49)]
                    == (uint16_t)TR_TILE_LIVING_WOOD)
                    continue;
                if (ws->blob_leaf[num41]) {
                    dx = (double)ws->blob_x[num41] - (double)num48;
                    dy = (double)ws->blob_y[num41] - (double)num49;
                    if (sqrt(dx * dx + dy * dy) < (double)num42 * 0.9) {
                        rc = set_leaf(w, num48, num49);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                } else {
                    ax = ws->blob_x[num41] - num48;
                    if (ax < 0)
                        ax = -ax;
                    ay = ws->blob_y[num41] - num49;
                    if (ay < 0)
                        ay = -ay;
                    if ((double)ax + (double)ay * num47 < (double)num42) {
                        rc = set_leaf(w, num48, num49);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
            if (tr_rng_next_max(&sim->gen_rand, 30, SITE_LT_HANG) == 0) {
                num50 = num45;
                if (in_array(w, num48, num50)
                    && !active_at(w, tr_tile_id(w, num48, num50))) {
                    while (in_array(w, num48, cs_add(num50, 1))
                           && !active_at(w, tr_tile_id(w, num48,
                                                       cs_add(num50, 1)))
                           && num50 < num46)
                        num50 = cs_add(num50, 1);
                    if (in_array(w, num48, cs_add(num50, 1))
                        && w->tile_type[tr_tile_id(w, num48, cs_add(num50, 1))]
                            == (uint16_t)TR_TILE_LEAF_BLOCK) {
                        int32_t st;

                        rc = next_range_or_throw(&sim->gen_rand, 50, 52,
                                                 SITE_LT_HANG_STYLE, &st);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = place_tile_living(sim, num48, num50,
                                               TR_TILE_LARGE_PILE2, st);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
            if (ws->blob_leaf[num41]
                || tr_rng_next_max(&sim->gen_rand, 15, SITE_LT_VINE) != 0)
                continue;
            num51 = num46;
            {
                int32_t num52 = cs_add(num51, 100);

                if (!in_array(w, num48, num51)
                    || active_at(w, tr_tile_id(w, num48, num51)))
                    continue;
                while (in_array(w, num48, cs_add(num51, 1))
                       && !active_at(w, tr_tile_id(w, num48, cs_add(num51, 1)))
                       && num51 < num52)
                    num51 = cs_add(num51, 1);
                if (!in_array(w, num48, cs_add(num51, 1)))
                    continue;
                if (w->tile_type[tr_tile_id(w, num48, cs_add(num51, 1))]
                    == (uint16_t)TR_TILE_LEAF_BLOCK)
                    continue;
                if (tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_VINE_KIND) == 0) {
                    int32_t st;

                    rc = next_range_or_throw(&sim->gen_rand, 47, 50,
                                             SITE_LT_HANG_STYLE, &st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_tile_living(sim, num48, num51,
                                           TR_TILE_LARGE_PILE2, st);
                    if (rc != TR_WG_OK)
                        return rc;
                    continue;
                }
                {
                    int32_t num53;
                    int32_t px = 72;

                    num53 = tr_rng_next_max(&sim->gen_rand, 2, SITE_LT_VINE_PILE);
                    if (num53 == 1) {
                        rc = next_range_or_throw(&sim->gen_rand, 59, 62,
                                                 SITE_LT_VINE_PILE_B, &px);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    rc = place_small_pile(sim, num48, num51, px, num53);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    if (flag) {
        int flag3 = 0;
        int32_t num54;
        int32_t num55;

        for (num54 = j;
             num54 < cs_add(j, 20)
             && !((double)num54 >= sim->main_world_surface - 2.0);
             num54 = cs_add(num54, 1)) {
            for (num55 = minl; num55 <= minr; num55 = cs_add(num55, 1)) {
                if (!in_array(w, num55, num54))
                    return TR_WG_CS_EXCEPTION;
                solid = tr_worldgen_solid_tile(sim, num55, num54, 0);
                if (solid < 0)
                    return TR_WG_ERR_INVAL;
                if (w->wall_type[tr_tile_id(w, num55, num54)] == 0 && !solid)
                    flag3 = 1;
            }
        }
        if (!flag3) {
            rc = tr_worldgen_grow_living_tree_make_passage(sim, ws, j, num5,
                                                           &minl, &minr, patch);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    sim->tile_solid[TR_TILE_SPIKE] = 1;
    if (grown)
        *grown = 1;
    return TR_WG_OK;
}
