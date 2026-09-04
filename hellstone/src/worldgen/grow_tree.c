#include "terraria/worldgen_grow_tree.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    SITE_GT_HEIGHT = 18500,
    SITE_GT_FRAME_NUM = 18501,
    SITE_GT_KIND = 18502,
    SITE_GT_STYLE = 18503,
    SITE_GT_RETRY = 18504,
    SITE_GT_BRANCH = 18505,
    SITE_GT_BRANCH2 = 18506,
    SITE_GT_ROOT = 18507,
    SITE_GT_DROP_L = 18508,
    SITE_GT_DROP_R = 18509,
    SITE_GT_BASE = 18510,
    SITE_GT_TOP13 = 18511,
    SITE_GT_TOP3 = 18512,
    SITE_GT_TENTH = 18513,
    SITE_GT_FRAME = 18514,
    SITE_GT_ROOT_MODE = 18515,
    SITE_GT_EPIC_HEIGHT = 18516,
    SITE_GT_PALM_HEIGHT = 18517,
    SITE_GT_PALM_CURVE = 18518,
    SITE_GT_PALM_TOP = 18519,
    SITE_GT_PALM_C13 = 18520,
    SITE_GT_PALM_C9 = 18521,
    SITE_GT_PALM_C5 = 18522,
    SITE_GT_PALM_TRUNK = 18523,
    SITE_GT_CHECK_PALM = 18524,
    SITE_ADDTREES_PALM1 = 18525,
    SITE_ADDTREES_PALM2 = 18526,
    SITE_ADDTREES_PALM_ROLL1 = 18527,
    SITE_ADDTREES_PALM_ROLL2 = 18528,
    SITE_ADDTREES_VANITY = 18529,
    SITE_ADDTREES_VANITY_CHOICE = 18530,
    SITE_ADDTREES_STEP3 = 18531,
    SITE_ADDTREES_STEP4 = 18532
};

typedef struct tr_gt_frame_ctx {
    int merge_up;
    int merge_down;
    int merge_left;
    int merge_right;
    int32_t reframe_count;
} tr_gt_frame_ctx_t;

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

static int tile_is_tree_sapling(const tr_world_t *w, int32_t x, int32_t y)
{
    /* TileID.Sets.TreeSapling. WorldGen.cs 15734 / 15645 / 18062. */
    if (!in_array(w, x, y))
        return 0;
    return tr_tile_sets_tree_sapling((int32_t)w->tile_type[tr_tile_id(w, x, y)]);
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

static int active_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return 0;
    return active_at(w, tr_tile_id(w, x, y));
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
    return TR_WG_OK;
}

static int secret_seed_blocked(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.for_the_worthy || sim->identity.not_the_bees
        || sim->identity.no_traps || sim->identity.zenith)
        return 1;
    return 0;
}

static void set_grown(int *grown, int v)
{
    if (grown != NULL)
        *grown = v;
}

static tr_tile_color_cache_t block_color(const tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = (uint8_t)((w->state[id].bits >> TR_STATE_TILE_COLOR_SHIFT)
                        & 0x1fu);
    c.fullbright = (w->visibility[id] & TR_VIS_TILE_FULLBRIGHT) != 0;
    c.invisible = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    return c;
}

static int ground_test_run(int32_t kind, int32_t tile_type)
{
    if (kind == TR_WG_TREE_GROUND_GEM)
        return tr_worldgen_gem_tree_ground_test(tile_type);
    if (kind == TR_WG_TREE_GROUND_VANITY)
        return tr_worldgen_vanity_tree_ground_test(tile_type);
    if (kind == TR_WG_TREE_GROUND_ASH)
        return tr_worldgen_ash_tree_ground_test(tile_type);
    if (kind == TR_WG_TREE_GROUND_REGULAR)
        return tr_worldgen_regular_tree_ground_test(tile_type);
    return -1;
}

static int wall_test_run(int32_t kind, int32_t wall_type)
{
    if (kind == TR_WG_TREE_WALL_DEFAULT)
        return tr_worldgen_default_tree_wall_test(wall_type);
    if (kind == TR_WG_TREE_WALL_GEM)
        return tr_worldgen_gem_tree_wall_test(wall_type);
    return -1;
}

int tr_worldgen_default_tree_wall_test(int32_t wall_type)
{
    /* WorldGen.cs 18473-18478. */
    if (wall_type >= 0 && tr_wall_sets_allows_plants_to_grow(wall_type))
        return 1;
    return 0;
}

int tr_worldgen_gem_tree_wall_test(int32_t wall_type)
{
    /* WorldGen.cs 18481-18511. */
    if (tr_worldgen_default_tree_wall_test(wall_type))
        return 1;
    switch (wall_type) {
    case 2:
    case 54:
    case 55:
    case 56:
    case 57:
    case 58:
    case 59:
    case 61:
    case 185:
    case 196:
    case 197:
    case 198:
    case 199:
    case 208:
    case 209:
    case 210:
    case 211:
    case 212:
    case 213:
    case 214:
    case 215:
        return 1;
    default:
        return 0;
    }
}

int tr_worldgen_gem_tree_ground_test(int32_t tile_type)
{
    /* WorldGen.cs 18514-18522. */
    if (tile_type < 0)
        return 0;
    if (tr_tile_sets_conversion_stone(tile_type)
        || tr_tile_sets_conversion_moss(tile_type))
        return 1;
    return 0;
}

int tr_worldgen_vanity_tree_ground_test(int32_t tile_type)
{
    /* WorldGen.cs 18525-18533. */
    if (tile_type < 0)
        return 0;
    if (tr_tile_sets_conversion_grass(tile_type))
        return 1;
    return 0;
}

int tr_worldgen_ash_tree_ground_test(int32_t tile_type)
{
    /* WorldGen.cs 18536-18544. */
    if (tile_type < 0)
        return 0;
    if (tile_type == TR_WG_TILE_ASH_GRASS)
        return 1;
    return 0;
}

int tr_worldgen_regular_tree_ground_test(int32_t tile_type)
{
    /* WorldGen.cs 39507-39529 CheckTree remaps these to type 2. */
    return tile_type == 2 || tile_type == 23 || tile_type == 60
        || tile_type == 70 || tile_type == 109 || tile_type == 147
        || tile_type == 199 || tile_type == 477 || tile_type == 492
        || tile_type == 661 || tile_type == 662;
}

int tr_worldgen_is_tile_type_fit_for_tree(uint16_t type)
{
    /* WorldGen.cs 18035-18056. Empty-mod CanGrowModTree is false. */
    switch (type) {
    case 2:
    case 23:
    case 60:
    case 70:
    case 109:
    case 147:
    case 199:
    case 477:
    case 492:
    case 633:
    case 661:
    case 662:
        return 1;
    default:
        return 0;
    }
}

const tr_worldgen_grow_tree_settings_t tr_worldgen_grow_tree_profile_gem_ruby = {
    587, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
};
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_diamond = {
        588, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
    };
const tr_worldgen_grow_tree_settings_t tr_worldgen_grow_tree_profile_gem_topaz = {
    583, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
};
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_amethyst = {
        584, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
    };
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_sapphire = {
        585, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
    };
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_gem_emerald = {
        586, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
    };
const tr_worldgen_grow_tree_settings_t tr_worldgen_grow_tree_profile_gem_amber = {
    589, 7, 12, 4, TR_WG_TREE_GROUND_GEM, TR_WG_TREE_WALL_GEM, 590
};
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_vanity_sakura = {
        596, 7, 12, 4, TR_WG_TREE_GROUND_VANITY, TR_WG_TREE_WALL_DEFAULT, 595
    };
const tr_worldgen_grow_tree_settings_t
    tr_worldgen_grow_tree_profile_vanity_willow = {
        616, 7, 12, 4, TR_WG_TREE_GROUND_VANITY, TR_WG_TREE_WALL_DEFAULT, 615
    };
const tr_worldgen_grow_tree_settings_t tr_worldgen_grow_tree_profile_ash = {
    634, 7, 12, 4, TR_WG_TREE_GROUND_ASH, TR_WG_TREE_WALL_DEFAULT, 20
};

int tr_worldgen_empty_tile_check(const tr_worldgen_sim_t *sim, int32_t start_x,
                                 int32_t end_x, int32_t start_y, int32_t end_y,
                                 int32_t ignore_id, int *ok)
{
    /* WorldGen.cs 19513-19599. */
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int flag = 0;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ok == NULL)
        return TR_WG_ERR_INVAL;
    *ok = 0;
    w = sim->world;
    if (start_x < 0)
        return TR_WG_OK;
    if (end_x >= max_x(sim))
        return TR_WG_OK;
    if (start_y < 0)
        return TR_WG_OK;
    if (end_y >= max_y(sim))
        return TR_WG_OK;
    if (ignore_id != -1 && tr_tile_sets_common_sapling(ignore_id))
        flag = 1;
    for (i = start_x; i < cs_add(end_x, 1); i = cs_add(i, 1)) {
        for (j = start_y; j < cs_add(end_y, 1); j = cs_add(j, 1)) {
            int32_t type;

            if (!in_array(w, i, j))
                return TR_WG_CS_EXCEPTION;
            if (!active_at(w, tr_tile_id(w, i, j)))
                continue;
            if (ignore_id == -1)
                return TR_WG_OK;
            type = (int32_t)w->tile_type[tr_tile_id(w, i, j)];
            if (ignore_id == 11) {
                if (type == 11)
                    continue;
                return TR_WG_OK;
            }
            if (ignore_id == 71) {
                if (type == 71)
                    continue;
                return TR_WG_OK;
            }
            if (flag) {
                if (tr_tile_sets_common_sapling(type))
                    break;
                if (tr_tile_sets_ignored_by_growing_saplings(type))
                    continue;
                return TR_WG_OK;
            }
        }
    }
    *ok = 1;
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

static void dirt_merge_frames(tr_gt_frame_ctx_t *ctx, int32_t num, int32_t n,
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

static int is_hell_special(int32_t type)
{
    return tr_tile_sets_hell_special(type);
}

static int frame_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame);

static int merge_frametest_hell(tr_worldgen_sim_t *sim, tr_gt_frame_ctx_t *ctx,
                                int32_t i, int32_t j, int32_t my, int32_t *up,
                                int32_t *down, int32_t *left, int32_t *right,
                                int32_t *up_left, int32_t *up_right,
                                int32_t *down_left, int32_t *down_right)
{
    /* WorldGen.cs 60009-60046 TileMergeAttemptFrametest bool[] HellSpecial. */
    int rc;

    if (*up > -1 && is_hell_special(*up)) {
        rc = frame_cell(sim, i, j - 1, 0);
        if (rc < 0)
            return rc;
        /* 58/75/76 go through tr_worldgen_tile_frame, which writes sim merge
         * flags. Draw 12510440 was HellFort; ash under trees still missed
         * hellstone merge because this ctx was never updated. */
        if (sim->merge_down)
            *up = my;
    }
    if (*down > -1 && is_hell_special(*down)) {
        rc = frame_cell(sim, i, j + 1, 0);
        if (rc < 0)
            return rc;
        if (sim->merge_up)
            *down = my;
    }
    if (*left > -1 && is_hell_special(*left)) {
        rc = frame_cell(sim, i - 1, j, 0);
        if (rc < 0)
            return rc;
        if (sim->merge_right)
            *left = my;
    }
    if (*right > -1 && is_hell_special(*right)) {
        rc = frame_cell(sim, i + 1, j, 0);
        if (rc < 0)
            return rc;
        if (sim->merge_left)
            *right = my;
    }
    if (*up_left > -1 && is_hell_special(*up_left))
        *up_left = my;
    if (*up_right > -1 && is_hell_special(*up_right))
        *up_right = my;
    if (*down_left > -1 && is_hell_special(*down_left))
        *down_left = my;
    if (*down_right > -1 && is_hell_special(*down_right))
        *down_right = my;
    return TR_WG_OK;
}

static int frame_obsidian_ash_inner(tr_worldgen_sim_t *sim,
                                    tr_gt_frame_ctx_t *ctx, int32_t i,
                                    int32_t j, int reset_frame)
{
    /* WorldGen.TileFrame for types 56 and 57. WorldGen.cs 61534+ and
     * 61743-61766. INTEGRATE: replace with tr_worldgen_tile_frame. */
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
    if (!(i > 5 && j > 5 && i < mx - 5 && j < my - 5))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    if (num != TR_WG_TILE_OBSIDIAN && num != TR_WG_TILE_ASH)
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
    merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                     &down_left, &down_right);
    if (tr_worldgen_tbl_brick(num))
        merge_eight_brick(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);
    ctx->merge_up = 0;
    ctx->merge_down = 0;
    ctx->merge_left = 0;
    ctx->merge_right = 0;
    if (reset_frame) {
        n = tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_GT_FRAME);
        set_frame_number(w, id, n);
    } else {
        n = frame_number_at(w, id);
    }
    if (tr_worldgen_tbl_merge_dirt(num)) {
        merge_eight_dirt(-2, &up, &down, &left, &right, &up_left, &up_right,
                         &down_left, &down_right);
    } else if (num == TR_WG_TILE_ASH) {
        merge_eight_val(-2, 1, &up, &down, &left, &right, &up_left, &up_right,
                        &down_left, &down_right);
        merge_eight_val(num, TR_WG_TILE_ASH_GRASS, &up, &down, &left, &right,
                        &up_left, &up_right, &down_left, &down_right);
        rc = merge_frametest_hell(sim, ctx, i, j, num, &up, &down, &left,
                                  &right, &up_left, &up_right, &down_left,
                                  &down_right);
        if (rc < 0)
            return rc;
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
    if (rx < 0 && ry < 0 && num == TR_WG_TILE_ASH) {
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

        rc = frame_cell(sim, i - 1, j, 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, i + 1, j, 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, i, j - 1, 0);
        if (rc < 0)
            return rc;
        rc = frame_cell(sim, i, j + 1, 0);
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

static void set_tree_frame_num(tr_world_t *w, size_t id, int32_t fn, int16_t x0,
                               int16_t y0, int16_t y1, int16_t y2)
{
    w->state[id].frame_x = x0;
    if (fn == 0)
        w->state[id].frame_y = y0;
    else if (fn == 1)
        w->state[id].frame_y = y1;
    else
        w->state[id].frame_y = y2;
}

int tr_worldgen_check_tree_with_settings(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y, int32_t ground_kind);

static int is_settings_tree(int32_t type)
{
    switch (type) {
    case 583:
    case 584:
    case 585:
    case 586:
    case 587:
    case 588:
    case 589:
    case 596:
    case 616:
    case 634:
        return 1;
    default:
        return 0;
    }
}

static int ground_kind_for_tree(int32_t type)
{
    if (type == 634)
        return TR_WG_TREE_GROUND_ASH;
    if (type == 596 || type == 616)
        return TR_WG_TREE_GROUND_VANITY;
    return TR_WG_TREE_GROUND_GEM;
}

int tr_worldgen_check_palm_tree(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    /* WorldGen.cs 39118-39163. */
    tr_world_t *w;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    size_t id;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;

    if (in_array(w, i, cs_sub(j, 1)) && active_xy(w, i, cs_sub(j, 1)))
        num = (int32_t)w->tile_type[tr_tile_id(w, i, cs_sub(j, 1))];
    if (in_array(w, i, cs_add(j, 1)) && active_xy(w, i, cs_add(j, 1)))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, i, cs_add(j, 1))];

    if (num2 == 53)
        num2 = 53;
    if (num2 == 234)
        num2 = 53;
    if (num2 == 116)
        num2 = 53;
    if (num2 == 112)
        num2 = 53;

    if (num2 != 53 && num2 != type) {
        rc = tr_worldgen_kill_tile_basic(sim, i, j);
        if (rc < 0)
            return rc;
    }
    if ((w->state[id].frame_x == 66 || w->state[id].frame_x == 220)
        && num2 != 53) {
        rc = tr_worldgen_kill_tile_basic(sim, i, j);
        if (rc < 0)
            return rc;
    }

    if (num != type && w->state[id].frame_x <= 44) {
        w->state[id].frame_x = (int16_t)(tr_rng_next_range(&sim->gen_rand, 7, 10,
                                                           SITE_GT_CHECK_PALM)
                                         * 22);
    } else if (num != type && w->state[id].frame_x == 66) {
        w->state[id].frame_x = 220;
    }

    if (w->state[id].frame_x != (int16_t)frame_x
        && w->state[id].frame_y != (int16_t)frame_y
        && frame_x >= 0 && frame_y >= 0) {
        rc = frame_cell(sim, cs_sub(i, 1), j, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, cs_add(i, 1), j, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, i, cs_sub(j, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, i, cs_add(j, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
    }

    return TR_WG_OK;
}

static int frame_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                      int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int rc;
    tr_gt_frame_ctx_t ctx;
    tr_wg_rng_scope("TileFrame");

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
    if (is_settings_tree(type))
        return tr_worldgen_check_tree_with_settings(sim, i, j,
                                                    ground_kind_for_tree(type));
    if (type == 5)
        return tr_worldgen_check_tree(sim, i, j);
    if (type == 323)
        return tr_worldgen_check_palm_tree(sim, i, j);
    if (type == TR_WG_TILE_OBSIDIAN || type == TR_WG_TILE_ASH) {
        ctx.merge_up = 0;
        ctx.merge_down = 0;
        ctx.merge_left = 0;
        ctx.merge_right = 0;
        ctx.reframe_count = 0;
        return frame_obsidian_ash_inner(sim, &ctx, i, j, reset_frame);
    }
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED)
        return TR_WG_OK;
    return rc;
}

int tr_worldgen_tile_frame_obsidian_ash(tr_worldgen_sim_t *sim, int32_t i,
                                        int32_t j, int reset_frame)
{
    tr_gt_frame_ctx_t ctx;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    ctx.merge_up = 0;
    ctx.merge_down = 0;
    ctx.merge_left = 0;
    ctx.merge_right = 0;
    ctx.reframe_count = 0;
    return frame_obsidian_ash_inner(sim, &ctx, i, j, reset_frame);
}

int tr_worldgen_check_tree_with_settings(tr_worldgen_sim_t *sim, int32_t x,
                                         int32_t y, int32_t ground_kind)
{
    /* WorldGen.cs 39165-39472. */
    tr_wg_rng_scope("CheckTreeWithSettings");
    tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int flag;
    int flag2;
    int flag3;
    int32_t fn;
    int rc;
    int gt;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (in_array(w, cs_sub(x, 1), y) && active_xy(w, cs_sub(x, 1), y))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), y)];
    if (in_array(w, cs_add(x, 1), y) && active_xy(w, cs_add(x, 1), y))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), y)];
    if (in_array(w, x, cs_sub(y, 1)) && active_xy(w, x, cs_sub(y, 1)))
        num = (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))];
    if (in_array(w, x, cs_add(y, 1)) && active_xy(w, x, cs_add(y, 1)))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))];
    gt = ground_test_run(ground_kind, num4);
    if (gt < 0)
        return TR_WG_ERR_UNIMPLEMENTED;
    flag = gt;
    flag2 = num3 == type;
    flag3 = num2 == type;
    if (!flag && num4 != type
        && ((w->state[id].frame_x == 0 && w->state[id].frame_y <= 130)
            || (w->state[id].frame_x == 22 && w->state[id].frame_y <= 130)
            || (w->state[id].frame_x == 44 && w->state[id].frame_y <= 130))) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc < 0)
            return rc;
    }
    if (w->state[id].frame_x >= 22 && w->state[id].frame_x <= 44
        && w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (!(w->state[id].frame_x == 22 && flag3)
                   && !(w->state[id].frame_x == 44 && flag2)) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
    } else if ((w->state[id].frame_x == 88 && w->state[id].frame_y >= 0
                && w->state[id].frame_y <= 44)
               || (w->state[id].frame_x == 66 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 130)
               || (w->state[id].frame_x == 110 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 110)
               || (w->state[id].frame_x == 132 && w->state[id].frame_y >= 0
                   && w->state[id].frame_y <= 176)) {
        if (flag3 && flag2)
            set_tree_frame_num(w, id, fn, 110, 66, 88, 110);
        else if (flag3)
            set_tree_frame_num(w, id, fn, 88, 0, 22, 44);
        else if (flag2)
            set_tree_frame_num(w, id, fn, 66, 66, 88, 110);
        else
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
    }
    if (w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176
        && (w->state[id].frame_x == 0 || w->state[id].frame_x == 66
            || w->state[id].frame_x == 88)) {
        if (!flag) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
        if (!flag3 && !flag2)
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
        else if (!flag3)
            set_tree_frame_num(w, id, fn, 0, 132, 154, 176);
        else if (!flag2)
            set_tree_frame_num(w, id, fn, 66, 132, 154, 176);
        else
            set_tree_frame_num(w, id, fn, 88, 132, 154, 176);
    }
    {
        int16_t fx = w->state[id].frame_x;
        int16_t fy = w->state[id].frame_y;

        if ((fx == 66 && (fy == 0 || fy == 22 || fy == 44))
            || (fx == 44 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag2) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if ((fx == 88 && (fy == 66 || fy == 88 || fy == 110))
                   || (fx == 66 && (fy == 198 || fy == 220 || fy == 242))) {
            if (!flag3) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if (num4 == -1) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (num != type && fy < 198
                   && ((fx != 22 && fx != 44) || fy < 132)) {
            if (flag3 || flag2) {
                if (num4 == type) {
                    if (flag3 && flag2)
                        set_tree_frame_num(w, id, fn, 132, 132, 154, 176);
                    else if (flag3)
                        set_tree_frame_num(w, id, fn, 132, 0, 22, 44);
                    else if (flag2)
                        set_tree_frame_num(w, id, fn, 132, 66, 88, 110);
                } else if (flag3 && flag2) {
                    set_tree_frame_num(w, id, fn, 154, 132, 154, 176);
                } else if (flag3) {
                    set_tree_frame_num(w, id, fn, 154, 0, 22, 44);
                } else if (flag2) {
                    set_tree_frame_num(w, id, fn, 154, 66, 88, 110);
                }
            } else {
                set_tree_frame_num(w, id, fn, 110, 0, 22, 44);
            }
        }
    }
    if ((w->state[id].frame_x != (int16_t)frame_x
         && w->state[id].frame_y != (int16_t)frame_y)
        && frame_x >= 0 && frame_y >= 0) {
        rc = frame_cell(sim, cs_sub(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, cs_add(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_sub(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_add(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_check_tree(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.cs 39474-39816. Not CheckTreeWithSettings: remaps grass
     * under the trunk to type 2, then tests num4 == 2. */
    tr_wg_rng_scope("CheckTree");
    tr_world_t *w;
    size_t id;
    int32_t type;
    int32_t frame_x;
    int32_t frame_y;
    int32_t num = -1;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t fn;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    type = (int32_t)w->tile_type[id];
    frame_x = (int32_t)w->state[id].frame_x;
    frame_y = (int32_t)w->state[id].frame_y;
    fn = frame_number_at(w, id);
    if (in_array(w, cs_sub(x, 1), y) && active_xy(w, cs_sub(x, 1), y))
        num2 = (int32_t)w->tile_type[tr_tile_id(w, cs_sub(x, 1), y)];
    if (in_array(w, cs_add(x, 1), y) && active_xy(w, cs_add(x, 1), y))
        num3 = (int32_t)w->tile_type[tr_tile_id(w, cs_add(x, 1), y)];
    if (in_array(w, x, cs_sub(y, 1)) && active_xy(w, x, cs_sub(y, 1)))
        num = (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))];
    if (in_array(w, x, cs_add(y, 1)) && active_xy(w, x, cs_add(y, 1)))
        num4 = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 1))];
    /* WorldGen.cs 39495-39505: diagonal type reads discarded. */
    if (num4 == 23 || num4 == 661)
        num4 = 2;
    if (num4 == 477)
        num4 = 2;
    if (num4 == 60)
        num4 = 2;
    if (num4 == 70)
        num4 = 2;
    if (num4 == 109)
        num4 = 2;
    if (num4 == 147)
        num4 = 2;
    if (num4 == 199 || num4 == 662)
        num4 = 2;
    if (num4 == 492)
        num4 = 2;
    if (num4 != 2 && num4 != type
        && ((w->state[id].frame_x == 0 && w->state[id].frame_y <= 130)
            || (w->state[id].frame_x == 22 && w->state[id].frame_y <= 130)
            || (w->state[id].frame_x == 44 && w->state[id].frame_y <= 130))) {
        rc = tr_worldgen_kill_tile_basic(sim, x, y);
        if (rc < 0)
            return rc;
    }
    if (w->state[id].frame_x >= 22 && w->state[id].frame_x <= 44
        && w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176) {
        if (num4 != 2) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if ((w->state[id].frame_x != 22 || num2 != type)
                   && (w->state[id].frame_x != 44 || num3 != type)) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
    } else if ((w->state[id].frame_x == 88 && w->state[id].frame_y >= 0
                && w->state[id].frame_y <= 44)
               || (w->state[id].frame_x == 66 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 130)
               || (w->state[id].frame_x == 110 && w->state[id].frame_y >= 66
                   && w->state[id].frame_y <= 110)
               || (w->state[id].frame_x == 132 && w->state[id].frame_y >= 0
                   && w->state[id].frame_y <= 176)) {
        if (num2 == type && num3 == type)
            set_tree_frame_num(w, id, fn, 110, 66, 88, 110);
        else if (num2 == type)
            set_tree_frame_num(w, id, fn, 88, 0, 22, 44);
        else if (num3 == type)
            set_tree_frame_num(w, id, fn, 66, 66, 88, 110);
        else
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
    }
    if (w->state[id].frame_y >= 132 && w->state[id].frame_y <= 176
        && (w->state[id].frame_x == 0 || w->state[id].frame_x == 66
            || w->state[id].frame_x == 88)) {
        if (num4 != 2) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        }
        if (num2 != type && num3 != type)
            set_tree_frame_num(w, id, fn, 0, 0, 22, 44);
        else if (num2 != type)
            set_tree_frame_num(w, id, fn, 0, 132, 154, 176);
        else if (num3 != type)
            set_tree_frame_num(w, id, fn, 66, 132, 154, 176);
        else
            set_tree_frame_num(w, id, fn, 88, 132, 154, 176);
    }
    {
        int16_t fx = w->state[id].frame_x;
        int16_t fy = w->state[id].frame_y;

        if ((fx == 66 && (fy == 0 || fy == 22 || fy == 44))
            || (fx == 44 && (fy == 198 || fy == 220 || fy == 242))) {
            if (num3 != type) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if ((fx == 88 && (fy == 66 || fy == 88 || fy == 110))
                   || (fx == 66 && (fy == 198 || fy == 220 || fy == 242))) {
            if (num2 != type) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0)
                    return rc;
            }
        } else if (num4 == -1 || num4 == 23) {
            rc = tr_worldgen_kill_tile_basic(sim, x, y);
            if (rc < 0)
                return rc;
        } else if (num != type && fy < 198
                   && ((fx != 22 && fx != 44) || fy < 132)) {
            if (num2 == type || num3 == type) {
                if (num4 == type) {
                    if (num2 == type && num3 == type)
                        set_tree_frame_num(w, id, fn, 132, 132, 154, 176);
                    else if (num2 == type)
                        set_tree_frame_num(w, id, fn, 132, 0, 22, 44);
                    else if (num3 == type)
                        set_tree_frame_num(w, id, fn, 132, 66, 88, 110);
                } else if (num2 == type && num3 == type) {
                    set_tree_frame_num(w, id, fn, 154, 132, 154, 176);
                } else if (num2 == type) {
                    set_tree_frame_num(w, id, fn, 154, 0, 22, 44);
                } else if (num3 == type) {
                    set_tree_frame_num(w, id, fn, 154, 66, 88, 110);
                }
            } else {
                set_tree_frame_num(w, id, fn, 110, 0, 22, 44);
            }
        }
    }
    if ((w->state[id].frame_x != (int16_t)frame_x
         && w->state[id].frame_y != (int16_t)frame_y)
        && frame_x >= 0 && frame_y >= 0) {
        rc = frame_cell(sim, cs_sub(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, cs_add(x, 1), y, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_sub(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = frame_cell(sim, x, cs_add(y, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int range_frame(tr_worldgen_sim_t *sim, int32_t start_x, int32_t start_y,
                       int32_t end_x, int32_t end_y)
{
    /* WorldGen.cs 59551-59561. */
    tr_wg_rng_scope("RangeFrame");
    int32_t num = cs_add(end_x, 1);
    int32_t num2 = cs_add(end_y, 1);
    int32_t i;
    int32_t j;
    int rc;

    for (i = cs_sub(start_x, 1); i < cs_add(num, 1); i = cs_add(i, 1)) {
        for (j = cs_sub(start_y, 1); j < cs_add(num2, 1); j = cs_add(j, 1)) {
            rc = frame_cell(sim, i, j, 0);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_wall_frame(sim, i, j, false);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static void write_trunk_style(tr_world_t *w, size_t id, int32_t num5,
                              int32_t num4)
{
    switch (num5) {
    case 1:
        if (num4 == 0) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 66;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 88;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 110;
        }
        break;
    case 2:
        if (num4 == 0) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 0;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 22;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 44;
        }
        break;
    case 3:
        if (num4 == 0) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 66;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 88;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 110;
        }
        break;
    case 4:
        if (num4 == 0) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 66;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 88;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 110;
        }
        break;
    case 5:
        if (num4 == 0) {
            w->state[id].frame_x = 88;
            w->state[id].frame_y = 0;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 88;
            w->state[id].frame_y = 22;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 88;
            w->state[id].frame_y = 44;
        }
        break;
    case 6:
        if (num4 == 0) {
            w->state[id].frame_x = 66;
            w->state[id].frame_y = 66;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 66;
            w->state[id].frame_y = 88;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 66;
            w->state[id].frame_y = 110;
        }
        break;
    case 7:
        if (num4 == 0) {
            w->state[id].frame_x = 110;
            w->state[id].frame_y = 66;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 110;
            w->state[id].frame_y = 88;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 110;
            w->state[id].frame_y = 110;
        }
        break;
    default:
        if (num4 == 0) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 22;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 44;
        }
        break;
    }
}

int tr_worldgen_grow_tree_with_settings(
    tr_worldgen_sim_t *sim, int32_t checked_x, int32_t checked_y,
    const tr_worldgen_grow_tree_settings_t *settings, int *grown)
{
    /* WorldGen.cs 18589-18987. Call order matches underworld_helpers.c
     * ash_tree_with_settings. */
    tr_wg_rng_scope("GrowTreeWithSettings");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t i;
    int32_t num = 2;
    int32_t num2;
    int32_t num3;
    int32_t j;
    int32_t num4;
    int32_t num5;
    int flag2 = 0;
    int flag3 = 0;
    int flag4 = 0;
    int flag5 = 0;
    int rc;
    int empty_ok = 0;
    int gt;
    int wt;
    tr_tile_color_cache_t cache;
    size_t gid;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (settings == NULL)
        return TR_WG_ERR_INVAL;
    set_grown(grown, 0);
    if (secret_seed_blocked(sim))
        return TR_WG_ERR_UNIMPLEMENTED;
    w = sim->world;
    rng = &sim->gen_rand;
    i = checked_y;
    while (in_array(w, checked_x, i)
           && w->tile_type[tr_tile_id(w, checked_x, i)]
               == settings->sapling_tile_type)
        i = cs_add(i, 1);
    if (!in_array(w, cs_sub(checked_x, 1), cs_sub(i, 1))
        || !in_array(w, checked_x, cs_sub(i, 1))
        || !in_array(w, cs_add(checked_x, 1), cs_sub(i, 1))
        || !in_array(w, checked_x, i))
        return TR_WG_OK;
    if (w->liquid[tr_tile_id(w, cs_sub(checked_x, 1), cs_sub(i, 1))].amount != 0
        || w->liquid[tr_tile_id(w, checked_x, cs_sub(i, 1))].amount != 0
        || w->liquid[tr_tile_id(w, cs_add(checked_x, 1), cs_sub(i, 1))].amount
            != 0)
        return TR_WG_OK;
    gid = tr_tile_id(w, checked_x, i);
    if (!nactive_at(w, gid) || half_at(w, gid) || slope_at(w, gid) != 0)
        return TR_WG_OK;
    wt = wall_test_run(settings->wall_test,
                       (int32_t)w->wall_type[tr_tile_id(w, checked_x,
                                                        cs_sub(i, 1))]);
    if (wt < 0)
        return TR_WG_ERR_UNIMPLEMENTED;
    gt = ground_test_run(settings->ground_test, (int32_t)w->tile_type[gid]);
    if (gt < 0)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (!gt || !wt)
        return TR_WG_OK;
    if (!(active_xy(w, cs_sub(checked_x, 1), i)
          && ground_test_run(settings->ground_test,
                             (int32_t)w->tile_type[tr_tile_id(
                                 w, cs_sub(checked_x, 1), i)])
              == 1)
        && !(active_xy(w, cs_add(checked_x, 1), i)
             && ground_test_run(settings->ground_test,
                                (int32_t)w->tile_type[tr_tile_id(
                                    w, cs_add(checked_x, 1), i)])
                 == 1))
        return TR_WG_OK;
    cache = block_color(w, gid);
    if (sim->identity.tenth_anniversary && !sim->gen
        && (settings->tree_tile_type == 596 || settings->tree_tile_type == 616))
        cache.color = (uint8_t)tr_rng_next_range(rng, 1, 13, SITE_GT_TENTH);
    num2 = tr_rng_next_range(rng, settings->tree_height_min,
                             cs_add(settings->tree_height_max, 1),
                             SITE_GT_HEIGHT);
    num3 = cs_add(num2, settings->tree_top_padding_needed);
    rc = tr_worldgen_empty_tile_check(sim, cs_sub(checked_x, num),
                                      cs_add(checked_x, num), cs_sub(i, num3),
                                      cs_sub(i, 1), 20, &empty_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!empty_ok)
        return TR_WG_OK;
    for (j = cs_sub(i, num2); j < i; j = cs_add(j, 1)) {
        size_t id;
        int32_t roll;

        if (!in_array(w, checked_x, j))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, checked_x, j);
        roll = tr_rng_next_max(rng, 3, SITE_GT_FRAME_NUM);
        set_frame_number(w, id, roll);
        set_active(w, id, 1);
        w->tile_type[id] = settings->tree_tile_type;
        tr_worldgen_use_block_colors(w, id, cache);
        num4 = tr_rng_next_max(rng, 3, SITE_GT_KIND);
        num5 = tr_rng_next_max(rng, 10, SITE_GT_STYLE);
        if (j == cs_sub(i, 1) || j == cs_sub(i, num2))
            num5 = 0;
        while (((num5 == 5 || num5 == 7) && flag2)
               || ((num5 == 6 || num5 == 7) && flag3))
            num5 = tr_rng_next_max(rng, 10, SITE_GT_RETRY);
        flag2 = 0;
        flag3 = 0;
        if (num5 == 5 || num5 == 7)
            flag2 = 1;
        if (num5 == 6 || num5 == 7)
            flag3 = 1;
        write_trunk_style(w, id, num5, num4);
        if (num5 == 5 || num5 == 7) {
            size_t lid;
            int32_t br;

            if (!in_array(w, cs_sub(checked_x, 1), j))
                return TR_WG_ERR_RANGE;
            lid = tr_tile_id(w, cs_sub(checked_x, 1), j);
            set_active(w, lid, 1);
            w->tile_type[lid] = settings->tree_tile_type;
            tr_worldgen_use_block_colors(w, lid, cache);
            num4 = tr_rng_next_max(rng, 3, SITE_GT_BRANCH);
            br = tr_rng_next_max(rng, 3, SITE_GT_BRANCH2);
            if (br < 2) {
                if (num4 == 0) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 198;
                }
                if (num4 == 1) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 220;
                }
                if (num4 == 2) {
                    w->state[lid].frame_x = 44;
                    w->state[lid].frame_y = 242;
                }
            } else {
                if (num4 == 0) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 0;
                }
                if (num4 == 1) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 22;
                }
                if (num4 == 2) {
                    w->state[lid].frame_x = 66;
                    w->state[lid].frame_y = 44;
                }
            }
        }
        if (num5 != 6 && num5 != 7)
            continue;
        {
            size_t rid;
            int32_t br;

            if (!in_array(w, cs_add(checked_x, 1), j))
                return TR_WG_ERR_RANGE;
            rid = tr_tile_id(w, cs_add(checked_x, 1), j);
            set_active(w, rid, 1);
            w->tile_type[rid] = settings->tree_tile_type;
            tr_worldgen_use_block_colors(w, rid, cache);
            num4 = tr_rng_next_max(rng, 3, SITE_GT_BRANCH);
            br = tr_rng_next_max(rng, 3, SITE_GT_BRANCH2);
            if (br < 2) {
                if (num4 == 0) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 198;
                }
                if (num4 == 1) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 220;
                }
                if (num4 == 2) {
                    w->state[rid].frame_x = 66;
                    w->state[rid].frame_y = 242;
                }
            } else {
                if (num4 == 0) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 66;
                }
                if (num4 == 1) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 88;
                }
                if (num4 == 2) {
                    w->state[rid].frame_x = 88;
                    w->state[rid].frame_y = 110;
                }
            }
        }
    }
    if (in_array(w, cs_sub(checked_x, 1), i)) {
        size_t id = tr_tile_id(w, cs_sub(checked_x, 1), i);

        if (nactive_at(w, id) && !half_at(w, id) && slope_at(w, id) == 0
            && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[id]))
            flag4 = 1;
    }
    if (in_array(w, cs_add(checked_x, 1), i)) {
        size_t id = tr_tile_id(w, cs_add(checked_x, 1), i);

        if (nactive_at(w, id) && !half_at(w, id) && slope_at(w, id) == 0
            && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[id]))
            flag5 = 1;
    }
    if (tr_rng_next_max(rng, 3, SITE_GT_DROP_L) == 0)
        flag4 = 0;
    if (tr_rng_next_max(rng, 3, SITE_GT_DROP_R) == 0)
        flag5 = 0;
    if (flag5) {
        size_t id = tr_tile_id(w, cs_add(checked_x, 1), cs_sub(i, 1));

        set_active(w, id, 1);
        w->tile_type[id] = settings->tree_tile_type;
        tr_worldgen_use_block_colors(w, id, cache);
        num4 = tr_rng_next_max(rng, 3, SITE_GT_ROOT);
        if (num4 == 0) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 132;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 154;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 22;
            w->state[id].frame_y = 176;
        }
    }
    if (flag4) {
        size_t id = tr_tile_id(w, cs_sub(checked_x, 1), cs_sub(i, 1));

        set_active(w, id, 1);
        w->tile_type[id] = settings->tree_tile_type;
        tr_worldgen_use_block_colors(w, id, cache);
        num4 = tr_rng_next_max(rng, 3, SITE_GT_ROOT);
        if (num4 == 0) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 132;
        }
        if (num4 == 1) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 154;
        }
        if (num4 == 2) {
            w->state[id].frame_x = 44;
            w->state[id].frame_y = 176;
        }
    }
    num4 = tr_rng_next_max(rng, 3, SITE_GT_BASE);
    {
        size_t bid = tr_tile_id(w, checked_x, cs_sub(i, 1));

        if (flag4 && flag5) {
            if (num4 == 0) {
                w->state[bid].frame_x = 88;
                w->state[bid].frame_y = 132;
            }
            if (num4 == 1) {
                w->state[bid].frame_x = 88;
                w->state[bid].frame_y = 154;
            }
            if (num4 == 2) {
                w->state[bid].frame_x = 88;
                w->state[bid].frame_y = 176;
            }
        } else if (flag4) {
            if (num4 == 0) {
                w->state[bid].frame_x = 0;
                w->state[bid].frame_y = 132;
            }
            if (num4 == 1) {
                w->state[bid].frame_x = 0;
                w->state[bid].frame_y = 154;
            }
            if (num4 == 2) {
                w->state[bid].frame_x = 0;
                w->state[bid].frame_y = 176;
            }
        } else if (flag5) {
            if (num4 == 0) {
                w->state[bid].frame_x = 66;
                w->state[bid].frame_y = 132;
            }
            if (num4 == 1) {
                w->state[bid].frame_x = 66;
                w->state[bid].frame_y = 154;
            }
            if (num4 == 2) {
                w->state[bid].frame_x = 66;
                w->state[bid].frame_y = 176;
            }
        }
    }
    if (tr_rng_next_max(rng, 13, SITE_GT_TOP13) != 0) {
        num4 = tr_rng_next_max(rng, 3, SITE_GT_TOP3);
        {
            size_t tid = tr_tile_id(w, checked_x, cs_sub(i, num2));

            if (num4 == 0) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 198;
            }
            if (num4 == 1) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 220;
            }
            if (num4 == 2) {
                w->state[tid].frame_x = 22;
                w->state[tid].frame_y = 242;
            }
        }
    } else {
        num4 = tr_rng_next_max(rng, 3, SITE_GT_TOP3);
        {
            size_t tid = tr_tile_id(w, checked_x, cs_sub(i, num2));

            if (num4 == 0) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 198;
            }
            if (num4 == 1) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 220;
            }
            if (num4 == 2) {
                w->state[tid].frame_x = 0;
                w->state[tid].frame_y = 242;
            }
        }
    }
    rc = range_frame(sim, cs_sub(checked_x, 2), cs_sub(cs_sub(i, num2), 1),
                     cs_add(checked_x, 2), cs_add(i, 1));
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 1);
    return TR_WG_OK;
}

int tr_worldgen_try_growing_tree_by_type(tr_worldgen_sim_t *sim,
                                         int32_t tree_tile_type,
                                         int32_t checked_x, int32_t checked_y,
                                         int *grown)
{
    /* WorldGen.cs 18547-18587. */
    tr_wg_rng_scope("TryGrowingTreeByType");
    const tr_worldgen_grow_tree_settings_t *profile = NULL;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 0);
    if (secret_seed_blocked(sim))
        return TR_WG_ERR_UNIMPLEMENTED;
    switch (tree_tile_type) {
    case 5:
        return TR_WG_ERR_UNIMPLEMENTED;
    case 587:
        profile = &tr_worldgen_grow_tree_profile_gem_ruby;
        break;
    case 588:
        profile = &tr_worldgen_grow_tree_profile_gem_diamond;
        break;
    case 583:
        profile = &tr_worldgen_grow_tree_profile_gem_topaz;
        break;
    case 584:
        profile = &tr_worldgen_grow_tree_profile_gem_amethyst;
        break;
    case 589:
        profile = &tr_worldgen_grow_tree_profile_gem_amber;
        break;
    case 586:
        profile = &tr_worldgen_grow_tree_profile_gem_emerald;
        break;
    case 585:
        profile = &tr_worldgen_grow_tree_profile_gem_sapphire;
        break;
    case 596:
        profile = &tr_worldgen_grow_tree_profile_vanity_sakura;
        break;
    case 616:
        profile = &tr_worldgen_grow_tree_profile_vanity_willow;
        break;
    case 634:
        profile = &tr_worldgen_grow_tree_profile_ash;
        break;
    default:
        return TR_WG_OK;
    }
    return tr_worldgen_grow_tree_with_settings(sim, checked_x, checked_y,
                                               profile, grown);
}

static int build_tree_structure(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                int32_t height, tr_tile_color_cache_t cache,
                                int flag_l, int flag_r, int underworld_flip,
                                int paint)
{
    /* WorldGen.cs 15748-16116 GrowEpicTree / 18091-18460 GrowTree. */
    tr_world_t *w = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t k;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int flag2 = 0;
    int flag3 = 0;
    int rc;

    for (k = cs_sub(j, height); k < j; k = cs_add(k, 1)) {
        if (!in_array(w, i, k))
            return TR_WG_ERR_RANGE;
        size_t id = tr_tile_id(w, i, k);
        int32_t roll = tr_rng_next_max(rng, 3, SITE_GT_FRAME_NUM);
        set_frame_number(w, id, roll);
        set_active(w, id, 1);
        w->tile_type[id] = 5;
        if (paint)
            tr_worldgen_use_block_colors(w, id, cache);
        num4 = tr_rng_next_max(rng, 3, SITE_GT_KIND);
        num5 = tr_rng_next_max(rng, 10, SITE_GT_STYLE);
        if (k == cs_sub(j, 1) || k == cs_sub(j, height))
            num5 = 0;

        while (((num5 == 5 || num5 == 7) && flag2)
               || ((num5 == 6 || num5 == 7) && flag3))
            num5 = tr_rng_next_max(rng, 10, SITE_GT_RETRY);

        flag2 = 0;
        flag3 = 0;
        if (num5 == 5 || num5 == 7)
            flag2 = 1;
        if (num5 == 6 || num5 == 7)
            flag3 = 1;

        write_trunk_style(w, id, num5, num4);

        if (num5 == 5 || num5 == 7) {
            if (!in_array(w, cs_sub(i, 1), k))
                return TR_WG_ERR_RANGE;
            size_t lid = tr_tile_id(w, cs_sub(i, 1), k);
            set_active(w, lid, 1);
            w->tile_type[lid] = 5;
            if (paint)
                tr_worldgen_use_block_colors(w, lid, cache);
            num4 = tr_rng_next_max(rng, 3, SITE_GT_BRANCH);
            int32_t br = tr_rng_next_max(rng, 3, SITE_GT_BRANCH2);
            if (br < 2 && !underworld_flip) {
                w->state[lid].frame_x = 44;
                w->state[lid].frame_y = (int16_t)(198 + num4 * 22);
            } else {
                w->state[lid].frame_x = 66;
                w->state[lid].frame_y = (int16_t)(num4 * 22);
            }
        }

        if (num5 == 6 || num5 == 7) {
            if (!in_array(w, cs_add(i, 1), k))
                return TR_WG_ERR_RANGE;
            size_t rid = tr_tile_id(w, cs_add(i, 1), k);
            set_active(w, rid, 1);
            w->tile_type[rid] = 5;
            if (paint)
                tr_worldgen_use_block_colors(w, rid, cache);
            num4 = tr_rng_next_max(rng, 3, SITE_GT_BRANCH);
            int32_t br = tr_rng_next_max(rng, 3, SITE_GT_BRANCH2);
            if (br < 2 && !underworld_flip) {
                w->state[rid].frame_x = 66;
                w->state[rid].frame_y = (int16_t)(198 + num4 * 22);
            } else {
                w->state[rid].frame_x = 88;
                w->state[rid].frame_y = (int16_t)(66 + num4 * 22);
            }
        }
    }

    int32_t num_root_mode = tr_rng_next_max(rng, 3, SITE_GT_ROOT_MODE);
    if (!flag_l) {
        if (num_root_mode == 0)
            num_root_mode = 2;
        if (num_root_mode == 1)
            num_root_mode = 3;
    }
    if (!flag_r) {
        if (num_root_mode == 0)
            num_root_mode = 1;
        if (num_root_mode == 2)
            num_root_mode = 3;
    }
    if (flag_l && !flag_r)
        num_root_mode = 2;
    if (flag_r && !flag_l)
        num_root_mode = 1;

    if (num_root_mode == 0 || num_root_mode == 1) {
        if (!in_array(w, cs_add(i, 1), cs_sub(j, 1)))
            return TR_WG_ERR_RANGE;
        size_t rid = tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1));
        set_active(w, rid, 1);
        w->tile_type[rid] = 5;
        if (paint)
            tr_worldgen_use_block_colors(w, rid, cache);
        num3 = tr_rng_next_max(rng, 3, SITE_GT_ROOT);
        w->state[rid].frame_x = 22;
        w->state[rid].frame_y = (int16_t)(132 + num3 * 22);
    }

    if (num_root_mode == 0 || num_root_mode == 2) {
        if (!in_array(w, cs_sub(i, 1), cs_sub(j, 1)))
            return TR_WG_ERR_RANGE;
        size_t lid = tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1));
        set_active(w, lid, 1);
        w->tile_type[lid] = 5;
        if (paint)
            tr_worldgen_use_block_colors(w, lid, cache);
        num3 = tr_rng_next_max(rng, 3, SITE_GT_ROOT);
        w->state[lid].frame_x = 44;
        w->state[lid].frame_y = (int16_t)(132 + num3 * 22);
    }

    num3 = tr_rng_next_max(rng, 3, SITE_GT_BASE);
    if (!in_array(w, i, cs_sub(j, 1)))
        return TR_WG_ERR_RANGE;
    size_t bid = tr_tile_id(w, i, cs_sub(j, 1));
    switch (num_root_mode) {
    case 0:
        w->state[bid].frame_x = 88;
        w->state[bid].frame_y = (int16_t)(132 + num3 * 22);
        break;
    case 1:
        w->state[bid].frame_x = 0;
        w->state[bid].frame_y = (int16_t)(132 + num3 * 22);
        break;
    case 2:
        w->state[bid].frame_x = 66;
        w->state[bid].frame_y = (int16_t)(132 + num3 * 22);
        break;
    default:
        break;
    }

    if (tr_rng_next_max(rng, 13, SITE_GT_TOP13) != 0 && !underworld_flip) {
        num3 = tr_rng_next_max(rng, 3, SITE_GT_TOP3);
        if (!in_array(w, i, cs_sub(j, height)))
            return TR_WG_ERR_RANGE;
        size_t tid = tr_tile_id(w, i, cs_sub(j, height));
        w->state[tid].frame_x = 22;
        w->state[tid].frame_y = (int16_t)(198 + num3 * 22);
    } else {
        num3 = tr_rng_next_max(rng, 3, SITE_GT_TOP3);
        if (!in_array(w, i, cs_sub(j, height)))
            return TR_WG_ERR_RANGE;
        size_t tid = tr_tile_id(w, i, cs_sub(j, height));
        w->state[tid].frame_x = 0;
        w->state[tid].frame_y = (int16_t)(198 + num3 * 22);
    }

    rc = range_frame(sim, cs_sub(i, 2), cs_sub(cs_sub(j, height), 1),
                     cs_add(i, 2), cs_add(j, 1));
    if (rc != TR_WG_OK)
        return rc;

    return TR_WG_OK;
}

int tr_worldgen_grow_epic_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                               int32_t checked_y, int *grown)
{
    /* WorldGen.cs 15731-16125. */
    tr_wg_rng_scope("GrowEpicTree");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t i = checked_x;
    int32_t j = checked_y;
    int32_t height;
    int empty_ok = 0;
    int flag_l = 0;
    int flag_r = 0;
    tr_tile_color_cache_t cache = {0, 0, 0};
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 0);
    w = sim->world;
    rng = &sim->gen_rand;

    while (tile_is_tree_sapling(w, i, j))
        j = cs_add(j, 1);

    if (!in_array(w, cs_sub(i, 1), j) || !in_array(w, i, j)
        || !in_array(w, cs_add(i, 1), j) || !in_array(w, i, cs_sub(j, 1)))
        return TR_WG_OK;

    size_t gid = tr_tile_id(w, i, j);
    size_t above_id = tr_tile_id(w, i, cs_sub(j, 1));

    if (!active_at(w, gid) || half_at(w, gid) || slope_at(w, gid) != 0
        || w->tile_type[gid] != 2)
        return TR_WG_OK;
    if (w->wall_type[above_id] != 0 || w->liquid[above_id].amount != 0)
        return TR_WG_OK;

    size_t lid = tr_tile_id(w, cs_sub(i, 1), j);
    size_t rid = tr_tile_id(w, cs_add(i, 1), j);

    if (active_at(w, lid)) {
        uint16_t lt = w->tile_type[lid];
        if (lt == 2 || lt == 23 || lt == 60 || lt == 109)
            flag_l = 1;
    }
    if (active_at(w, rid)) {
        uint16_t rt = w->tile_type[rid];
        if (rt == 2 || rt == 23 || rt == 60 || rt == 109)
            flag_r = 1;
    }
    if (!flag_l && !flag_r)
        return TR_WG_OK;

    rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, 2), cs_add(i, 2),
                                      cs_sub(j, 55), cs_sub(j, 1),
                                      TR_WG_TILE_SAPLING, &empty_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!empty_ok)
        return TR_WG_OK;

    if (sim->identity.drunk)
        height = tr_rng_next_range(rng, 3, 7, SITE_GT_EPIC_HEIGHT);
    else
        height = tr_rng_next_range(rng, 20, 30, SITE_GT_EPIC_HEIGHT);

    if (flag_l && (half_at(w, lid) || slope_at(w, lid) != 0))
        flag_l = 0;
    if (flag_r && (half_at(w, rid) || slope_at(w, rid) != 0))
        flag_r = 0;

    rc = build_tree_structure(sim, i, j, height, cache, flag_l, flag_r, 0, 0);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 1);
    return TR_WG_OK;
}

int tr_worldgen_grow_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                          int32_t checked_y, int *grown)
{
    /* WorldGen.cs 18059-18471. */
    tr_wg_rng_scope("GrowTree");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t i = checked_x;
    int32_t j = checked_y;
    int32_t height;
    int32_t padding;
    int empty_ok = 0;
    int flag_l = 0;
    int flag_r = 0;
    int flag = 0;
    tr_tile_color_cache_t cache;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 0);
    w = sim->world;
    rng = &sim->gen_rand;

    while (tile_is_tree_sapling(w, i, j))
        j = cs_add(j, 1);

    if (!in_array(w, cs_sub(i, 1), cs_sub(j, 1))
        || !in_array(w, i, cs_sub(j, 1))
        || !in_array(w, cs_add(i, 1), cs_sub(j, 1))
        || !in_array(w, cs_sub(i, 1), j)
        || !in_array(w, i, j)
        || !in_array(w, cs_add(i, 1), j))
        return TR_WG_OK;

    if ((w->liquid[tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1))].amount != 0
         || w->liquid[tr_tile_id(w, i, cs_sub(j, 1))].amount != 0
         || w->liquid[tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1))].amount != 0)
        && !sim->identity.not_the_bees)
        return TR_WG_OK;

    size_t gid = tr_tile_id(w, i, j);
    size_t above_id = tr_tile_id(w, i, cs_sub(j, 1));

    if (!nactive_at(w, gid) || half_at(w, gid) || slope_at(w, gid) != 0
        || !tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[gid]))
        return TR_WG_OK;

    int wall_ok = 0;
    if (sim->identity.remix && (double)j > sim->main_world_surface)
        wall_ok = 1;
    else if (w->wall_type[above_id] == 0
             || tr_worldgen_default_tree_wall_test((int32_t)w->wall_type[above_id]))
        wall_ok = 1;
    if (!wall_ok)
        return TR_WG_OK;

    size_t lid = tr_tile_id(w, cs_sub(i, 1), j);
    size_t rid = tr_tile_id(w, cs_add(i, 1), j);
    if (active_at(w, lid) && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[lid]))
        flag_l = 1;
    if (active_at(w, rid) && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[rid]))
        flag_r = 1;
    if (!flag_l && !flag_r)
        return TR_WG_OK;

    cache = block_color(w, gid);
    if (sim->identity.tenth_anniversary && !sim->gen)
        cache.color = (uint8_t)tr_rng_next_range(rng, 1, 13, SITE_GT_TENTH);

    height = tr_rng_next_range(rng, 5, 17, SITE_GT_HEIGHT);
    padding = cs_add(height, 4);
    if (w->tile_type[gid] == 60)
        padding = cs_add(padding, 5);

    if (w->tile_type[gid] == 70) {
        int ec1 = 0;
        int ec2 = 0;
        rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, 2), cs_add(i, 2),
                                          cs_sub(j, padding), cs_sub(j, 3),
                                          TR_WG_TILE_SAPLING, &ec1);
        if (rc != TR_WG_OK)
            return rc;
        if (ec1) {
            rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, 1), cs_add(i, 1),
                                              cs_sub(j, 2), cs_sub(j, 1),
                                              TR_WG_TILE_SAPLING, &ec2);
            if (rc != TR_WG_OK)
                return rc;
            if (ec2)
                flag = 1;
        }
    }

    rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, 2), cs_add(i, 2),
                                      cs_sub(j, padding), cs_sub(j, 1),
                                      TR_WG_TILE_SAPLING, &empty_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (empty_ok)
        flag = 1;

    if (!flag)
        return TR_WG_OK;

    int underworld_flip = sim->identity.remix && ((double)j < sim->main_world_surface);

    int root_l = 0;
    int root_r = 0;
    if (nactive_at(w, lid) && !half_at(w, lid) && slope_at(w, lid) == 0
        && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[lid]))
        root_l = 1;
    if (nactive_at(w, rid) && !half_at(w, rid) && slope_at(w, rid) == 0
        && tr_worldgen_is_tile_type_fit_for_tree(w->tile_type[rid]))
        root_r = 1;

    rc = build_tree_structure(sim, i, j, height, cache, root_l, root_r,
                              underworld_flip, 1);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 1);
    return TR_WG_OK;
}

int tr_worldgen_grow_palm_tree(tr_worldgen_sim_t *sim, int32_t checked_x,
                               int32_t checked_y, int *grown)
{
    /* WorldGen.cs 15639-15721. */
    tr_wg_rng_scope("GrowPalmTree");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t i = checked_x;
    int32_t num = checked_y;
    int32_t num2;
    int32_t num3;
    int16_t num4;
    int32_t j;
    int empty_ok = 0;
    tr_tile_color_cache_t cache = {0, 0, 0};
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 0);
    w = sim->world;
    rng = &sim->gen_rand;

    if (!in_array(w, i, num))
        return TR_WG_OK;

    while (tile_is_tree_sapling(w, i, num)) {
        num = cs_add(num, 1);
        if (!in_array(w, i, num))
            return TR_WG_OK;
    }

    if (!in_array(w, i, cs_sub(num, 1)))
        return TR_WG_OK;

    size_t gid = tr_tile_id(w, i, num);
    size_t above_id = tr_tile_id(w, i, cs_sub(num, 1));

    if (sim->identity.tenth_anniversary && !sim->gen)
        cache.color = (uint8_t)tr_rng_next_range(rng, 1, 13, SITE_GT_TENTH);

    if (!active_at(w, gid) || half_at(w, gid) || slope_at(w, gid) != 0)
        return TR_WG_OK;

    if (w->wall_type[above_id] != 0 || w->liquid[above_id].amount != 0)
        return TR_WG_OK;

    uint16_t gt = w->tile_type[gid];
    if (gt != 53 && gt != 234 && gt != 116 && gt != 112)
        return TR_WG_OK;

    rc = tr_worldgen_empty_tile_check(sim, i, i, cs_sub(num, 2), cs_sub(num, 1),
                                      TR_WG_TILE_SAPLING, &empty_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!empty_ok)
        return TR_WG_OK;

    rc = tr_worldgen_empty_tile_check(sim, cs_sub(i, 1), cs_add(i, 1),
                                      cs_sub(num, 30), cs_sub(num, 3),
                                      TR_WG_TILE_SAPLING, &empty_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!empty_ok)
        return TR_WG_OK;

    num2 = tr_rng_next_range(rng, 10, 21, SITE_GT_PALM_HEIGHT);
    num3 = tr_rng_next_range(rng, -8, 9, SITE_GT_PALM_CURVE);
    num3 = cs_mul(num3, 2);
    num4 = 0;

    for (j = 0; j < num2; j = cs_add(j, 1)) {
        int32_t ty = cs_sub(cs_sub(num, 1), j);
        if (!in_array(w, i, ty))
            return TR_WG_ERR_RANGE;
        size_t tid = tr_tile_id(w, i, ty);

        if (j == 0) {
            set_active(w, tid, 1);
            w->tile_type[tid] = 323;
            w->state[tid].frame_x = 66;
            w->state[tid].frame_y = 0;
            tr_worldgen_use_block_colors(w, tid, cache);
            continue;
        }

        if (j == cs_sub(num2, 1)) {
            set_active(w, tid, 1);
            w->tile_type[tid] = 323;
            w->state[tid].frame_x = (int16_t)(22 * tr_rng_next_range(rng, 4, 7, SITE_GT_PALM_TOP));
            w->state[tid].frame_y = num4;
            tr_worldgen_use_block_colors(w, tid, cache);
            continue;
        }

        if (num4 != num3) {
            double num5 = (double)j / (double)num2;
            int step = 0;
            if (!(num5 < 0.25)) {
                if (num5 < 0.5 && tr_rng_next_max(rng, 13, SITE_GT_PALM_C13) == 0) {
                    step = 1;
                } else if (num5 < 0.7 && tr_rng_next_max(rng, 9, SITE_GT_PALM_C9) == 0) {
                    step = 1;
                } else if (!(num5 < 0.95)) {
                    step = 1;
                } else if (tr_rng_next_max(rng, 5, SITE_GT_PALM_C5) != 0) {
                    step = 1;
                } else {
                    step = 1;
                }
            }
            if (step) {
                int16_t num6 = (int16_t)(num3 > 0 ? 1 : (num3 < 0 ? -1 : 0));
                num4 = (int16_t)(num4 + (int16_t)(num6 * 2));
            }
        }

        set_active(w, tid, 1);
        w->tile_type[tid] = 323;
        w->state[tid].frame_x = (int16_t)(22 * tr_rng_next_range(rng, 0, 3, SITE_GT_PALM_TRUNK));
        w->state[tid].frame_y = num4;
        tr_worldgen_use_block_colors(w, tid, cache);
    }

    rc = range_frame(sim, cs_sub(i, 2), cs_sub(cs_sub(num, num2), 1),
                     cs_add(i, 2), cs_add(num, 1));
    if (rc != TR_WG_OK)
        return rc;
    set_grown(grown, 1);
    return TR_WG_OK;
}

int tr_worldgen_add_trees(tr_worldgen_sim_t *sim, int underground_only)
{
    /* WorldGen.cs 19441-19503. */
    tr_wg_rng_scope("AddTrees");
    tr_world_t *w;
    tr_rng_stream_t *rng;
    double num;
    double num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;

    num = 0.1 + tr_rng_next_double(rng, SITE_ADDTREES_PALM1) * 0.35;
    num2 = 0.1 + tr_rng_next_double(rng, SITE_ADDTREES_PALM2) * 0.35;
    num3 = 20;
    num4 = (int32_t)sim->main_world_surface;

    if (!underground_only) {
        int32_t mx = max_x(sim);
        for (i = 1; i < cs_sub(mx, 1); i = cs_add(i, 1)) {
            int32_t j;
            for (j = num3; j < num4; j = cs_add(j, 1)) {
                size_t id = tr_tile_id(w, i, j);
                if (i < 380) {
                    if (tr_rng_next_double(rng, SITE_ADDTREES_PALM_ROLL1) < num
                        && w->liquid[id].amount == 0) {
                        int grown = 0;
                        rc = tr_worldgen_grow_palm_tree(sim, i, j, &grown);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                } else if (i > cs_sub(mx, 380)) {
                    if (tr_rng_next_double(rng, SITE_ADDTREES_PALM_ROLL2) < num2
                        && w->liquid[id].amount == 0) {
                        int grown = 0;
                        rc = tr_worldgen_grow_palm_tree(sim, i, j, &grown);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }

                int32_t num5 = 20;
                if (sim->identity.drunk)
                    num5 /= 3;
                if (sim->identity.remix)
                    num5 /= 2;

                if (w->tile_type[id] == 2
                    && (sim->identity.tenth_anniversary
                        || tr_rng_next_max(rng, num5, SITE_ADDTREES_VANITY) == 0)) {
                    int grown = 0;
                    if (tr_rng_next_max(rng, 2, SITE_ADDTREES_VANITY_CHOICE) == 0) {
                        rc = tr_worldgen_grow_tree_with_settings(
                            sim, i, j, &tr_worldgen_grow_tree_profile_vanity_willow,
                            &grown);
                    } else {
                        rc = tr_worldgen_grow_tree_with_settings(
                            sim, i, j, &tr_worldgen_grow_tree_profile_vanity_sakura,
                            &grown);
                    }
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    int grown = 0;
                    rc = tr_worldgen_grow_tree(sim, i, j, &grown);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            if (tr_rng_next_max(rng, 3, SITE_ADDTREES_STEP3) == 0)
                i = cs_add(i, 1);
            if (tr_rng_next_max(rng, 4, SITE_ADDTREES_STEP4) == 0)
                i = cs_add(i, 1);
        }
    }

    if (!sim->identity.remix)
        return TR_WG_OK;

    return TR_WG_ERR_UNIMPLEMENTED;
}
