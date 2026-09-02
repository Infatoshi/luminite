/* WorldGen.cs 9557-9683 Jungle Chests pass lambda.
 * AddBuriedChest (WorldGen.cs 25904) is not called; JChestX/Y feed a later
 * pass. */
#include "terraria/worldgen_pass_049_jungle_chests.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_P49_TILE_JUNGLE_GRASS = 60,
    TR_P49_TILE_MUD = 59,
    TR_P49_TILE_TORCH = 4,
    TR_P49_TILE_HIVE = 225,
    TR_P49_TILE_CRISPY_HONEY = 229,
    TR_P49_TILE_LIHZAHRD = 226,
    TR_P49_TILE_IRIDESCENT = 119,
    TR_P49_TILE_MUDSTONE = 120,
    TR_P49_WALL_HIVE = 86,
    TR_P49_WALL_LIHZAHRD = 87,
    TR_P49_X_PAD = 40,
    TR_P49_Y_FLOOR = 400,
    TR_P49_COUNT_MIN = 7,
    TR_P49_COUNT_MAX = 12,
    TR_P49_SIZE_MIN = 2,
    TR_P49_SIZE_MAX = 4,
    TR_P49_HIVE_R = 30,
    TR_P49_HIVE_STEP = 3,
    TR_P49_TORCH_TRIES = 100,
    TR_P49_TORCH_STYLE = 3,
    TR_P49_MUD_DROP = 4,
    TR_P49_RETRY_MUL = 10,
    TR_P49_SCALE = 4200,
    SITE_P49_INIT_X = 4900,
    SITE_P49_INIT_Y = 4901,
    SITE_P49_COUNT = 4902,
    SITE_P49_X = 4903,
    SITE_P49_Y = 4904,
    SITE_P49_W = 4905,
    SITE_P49_H = 4906,
    SITE_P49_TORCH_X = 4907,
    SITE_P49_TORCH_Y = 4908,
    SITE_P49_ROOF = 4909,
    SITE_P49_ROOF_STEP = 4910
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P49_TILE_TRAP
        || sim->tile_solid_top_len <= TR_P49_TILE_TRAP)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_structures(const tr_worldgen_sim_t *sim)
{
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structures == NULL || sim->protected_structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structure_count < 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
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

static int32_t frame_number_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_FRAME_NUMBER_MASK)
                     >> TR_STATE_FRAME_NUMBER_SHIFT);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

/* Tile.lava(false): bTileHeader &= 223 clears bit 5, native type bit 0. */
static void lava_false(tr_world_t *w, size_t id)
{
    w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & (uint8_t)~1u);
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static uint16_t jungle_wall(uint16_t hut)
{
    if (hut == 119)
        return 23;
    if (hut == 120)
        return 24;
    if (hut == 158)
        return 42;
    if (hut == 175)
        return 45;
    if (hut == 45)
        return 10;
    return 0;
}

static int hut_type(int32_t type)
{
    return type == 45 || type == 119 || type == 120 || type == 158
        || type == 175;
}

static int rect_intersects(tr_rect_i32_t a, tr_rect_i32_t b)
{
    return b.x < cs_add(a.x, a.width) && a.x < cs_add(b.x, b.width)
        && b.y < cs_add(a.y, a.height) && a.y < cs_add(b.y, b.height);
}

/*
 * INTEGRATE: replace with tr_worldgen_structure_can_place when structure_map.c
 * owns StructureMap.CanPlace. Oracle: StructureMap.cs 24-52.
 */
static int structure_can_place(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                               int32_t padding, int *ok)
{
    const tr_world_t *w;
    int32_t mx;
    int32_t my;
    tr_rect_i32_t padded;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t right;
    int32_t bottom;

    *ok = 0;
    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    if (area.x < 0 || area.y < 0)
        return TR_WG_OK;
    if (cs_add(area.x, area.width) > cs_sub(mx, 1))
        return TR_WG_OK;
    if (cs_add(area.y, area.height) > cs_sub(my, 1))
        return TR_WG_OK;
    padded.x = cs_sub(area.x, padding);
    padded.y = cs_sub(area.y, padding);
    padded.width = cs_add(area.width, cs_mul(padding, 2));
    padded.height = cs_add(area.height, cs_mul(padding, 2));
    for (i = 0; i < sim->protected_structure_count; i = cs_add(i, 1)) {
        if (rect_intersects(padded, sim->protected_structures[i]))
            return TR_WG_OK;
    }
    right = cs_add(padded.x, padded.width);
    bottom = cs_add(padded.y, padded.height);
    for (j = padded.x; j < right; j = cs_add(j, 1)) {
        for (k = padded.y; k < bottom; k = cs_add(k, 1)) {
            size_t id;
            int32_t type;
            int rc;

            rc = tile_id_at(w, j, k, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!active_at(w, id))
                continue;
            type = (int32_t)w->tile_type[id];
            if (type < 0 || type >= TR_TILE_SETS_COUNT)
                return TR_WG_ERR_RANGE;
            if (!tr_tile_sets_general_placement_tiles(type))
                return TR_WG_OK;
        }
    }
    *ok = 1;
    return TR_WG_OK;
}

static int y_lo(tr_worldgen_sim_t *sim, int32_t *out)
{
    int32_t sum;
    int rc;

    rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &sum);
    if (rc != TR_WG_OK)
        return rc;
    *out = sum / 2;
    return TR_WG_OK;
}

static int is_tree_type(int32_t tree)
{
    if (tree < 0)
        return 0;
    return tr_tile_sets_is_atree_trunk(tree);
}

static int top_edge_can_attach(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int solid;
    int solid_top;

    if (!in_array(w, i, j))
        return 0;
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    solid = tr_worldgen_tile_solid(sim, type);
    if (solid < 0)
        return 0;
    solid_top = tr_worldgen_tbl_solid_top(type);
    if (!(solid || solid_top))
        return 0;
    if ((slope_at(w, id) == 1 || slope_at(w, id) == 2)
        && !(tr_tile_sets_platforms(type)))
        return 0;
    if (half_at(w, id))
        return 0;
    if ((w->state[id].bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int torch_side_ok(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         int left)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int32_t sl;
    int solid;
    int solid_top;
    int32_t diag_up;
    int32_t diag_dn;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return 0;
    sl = slope_at(w, id);
    if (left) {
        if (!(sl == 0 || sl % 2 != 1))
            return 0;
    } else if (!(sl == 0 || sl % 2 != 0)) {
        return 0;
    }
    type = (int32_t)w->tile_type[id];
    solid = tr_worldgen_tile_solid(sim, type);
    if (solid < 0)
        return 0;
    solid_top = tr_worldgen_tbl_solid_top(type);
    if (solid && !solid_top && !tr_tile_sets_not_really_solid(type))
        return 1;
    if (tr_tile_sets_is_beam(type))
        return 1;
    diag_up = left ? cs_sub(y, 1) : cs_sub(y, 1);
    diag_dn = cs_add(y, 1);
    if (is_tree_type(type) && in_array(w, x, diag_up) && in_array(w, x, diag_dn)
        && is_tree_type((int32_t)w->tile_type[tr_tile_id(w, x, diag_up)])
        && is_tree_type((int32_t)w->tile_type[tr_tile_id(w, x, diag_dn)]))
        return 1;
    return 0;
}

static int torch_below_ok(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t type;
    int solid;
    int solid_top;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    solid = tr_worldgen_tile_solid(sim, type);
    if (solid < 0)
        return 0;
    if (!solid)
        return 0;
    if (tr_tile_sets_platforms(type) && top_edge_can_attach(sim, x, y))
        return 1;
    solid_top = tr_worldgen_tbl_solid_top(type);
    if ((!solid_top || (type == 380 && slope_at(w, id) == 0))
        && !tr_tile_sets_not_really_solid(type) && !half_at(w, id)
        && slope_at(w, id) == 0)
        return 1;
    return 0;
}

static int neighbor_type(const tr_world_t *w, int32_t x, int32_t y,
                         int32_t *out)
{
    size_t id;
    int32_t type;

    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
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
    if (solid < 0)
        solid = tr_worldgen_tbl_solid(*v);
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

static int is_platform(int32_t type)
{
    return tr_tile_sets_platforms(type);
}

/*
 * INTEGRATE: replace with tr_worldgen_tile_frame once is_supported_frame_center
 * includes TileID.Torch 4 and jungle hut bricks 45/119/120/158/175, and
 * tile_frame_inner CheckTorch (WorldGen.cs 64477-64539).
 */
static int check_torch(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    size_t id;
    size_t id2;
    size_t id3;
    size_t id4;
    size_t id5;
    size_t id6;
    size_t id7;
    size_t id8;
    size_t id9;
    int16_t num;
    int32_t num2 = -1;
    int32_t num3 = -1;
    int32_t num4 = -1;
    int32_t tree = -1;
    int32_t tree2 = -1;
    int32_t tree3 = -1;
    int32_t tree4 = -1;
    int32_t i;
    int32_t j;
    int solid;
    int rc;

    for (i = cs_sub(x, 1); i <= cs_add(x, 1); i = cs_add(i, 1)) {
        for (j = cs_sub(y, 1); j <= cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
        }
    }
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_sub(y, 1), &id2);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, x, cs_add(y, 1), &id3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_sub(x, 1), y, &id4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), y, &id5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_sub(x, 1), cs_add(y, 1), &id6);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), cs_add(y, 1), &id7);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_sub(x, 1), cs_sub(y, 1), &id8);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_id_at(w, cs_add(x, 1), cs_sub(y, 1), &id9);
    if (rc != TR_WG_OK)
        return rc;
    num = 0;
    if (w->state[id].frame_x >= 66)
        num = 66;
    if (active_at(w, id2) && slope_at(w, id2) != 3 && slope_at(w, id2) != 4)
        (void)w->tile_type[id2];
    if (active_at(w, id3)
        && ((tr_tile_sets_platforms((int32_t)w->tile_type[id3])
             && top_edge_can_attach(sim, x, cs_add(y, 1)))
            || (!half_at(w, id3) && slope_at(w, id3) != 1
                && slope_at(w, id3) != 2)))
        num2 = (int32_t)w->tile_type[id3];
    if (active_at(w, id4)
        && (slope_at(w, id4) == 0 || slope_at(w, id4) % 2 != 1))
        num3 = (int32_t)w->tile_type[id4];
    if (active_at(w, id5)
        && (slope_at(w, id5) == 0 || slope_at(w, id5) % 2 != 0))
        num4 = (int32_t)w->tile_type[id5];
    if (active_at(w, id6))
        tree = (int32_t)w->tile_type[id6];
    if (active_at(w, id7))
        tree2 = (int32_t)w->tile_type[id7];
    if (active_at(w, id8))
        tree3 = (int32_t)w->tile_type[id8];
    if (active_at(w, id9))
        tree4 = (int32_t)w->tile_type[id9];
    solid = 0;
    if (num2 >= 0) {
        solid = tr_worldgen_tile_solid(sim, num2);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
    }
    if (num2 >= 0 && solid
        && (!tr_tile_sets_main_tile_no_attach(num2)
            || tr_tile_sets_platforms(num2))) {
        w->state[id].frame_x = num;
        return TR_WG_OK;
    }
    if (num3 >= 0) {
        solid = tr_worldgen_tile_solid(sim, num3);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
    }
    if ((num3 >= 0 && solid && !tr_tile_sets_main_tile_no_attach(num3))
        || (num3 >= 0 && tr_tile_sets_is_beam(num3))
        || (is_tree_type(num3) && is_tree_type(tree3) && is_tree_type(tree))) {
        w->state[id].frame_x = (int16_t)cs_add(22, (int32_t)num);
        return TR_WG_OK;
    }
    if (num4 >= 0) {
        solid = tr_worldgen_tile_solid(sim, num4);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
    }
    if ((num4 >= 0 && solid && !tr_tile_sets_main_tile_no_attach(num4))
        || (num4 >= 0 && tr_tile_sets_is_beam(num4))
        || (is_tree_type(num4) && is_tree_type(tree4) && is_tree_type(tree2))) {
        w->state[id].frame_x = (int16_t)cs_add(44, (int32_t)num);
        return TR_WG_OK;
    }
    if (w->wall_type[id] > 0) {
        w->state[id].frame_x = num;
        return TR_WG_OK;
    }
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int frame_hut_brick(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int32_t n;
    int32_t up = -1, down = -1, left = -1, right = -1;
    int32_t up_left = -1, up_right = -1, down_left = -1, down_right = -1;
    int32_t rx = -1, ry = -1;
    int32_t sl;
    int center_invis;
    int rc;

    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    num = (int32_t)w->tile_type[id];
    rc = neighbor_type(w, i, cs_sub(j, 1), &up);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, i, cs_add(j, 1), &down);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), j, &left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), j, &right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_sub(j, 1), &up_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_sub(j, 1), &up_right);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_sub(i, 1), cs_add(j, 1), &down_left);
    if (rc != TR_WG_OK)
        return rc;
    rc = neighbor_type(w, cs_add(i, 1), cs_add(j, 1), &down_right);
    if (rc != TR_WG_OK)
        return rc;
    sl = slope_xy(w, cs_sub(i, 1), j);
    if (sl == 1 || sl == 3)
        left = -1;
    sl = slope_xy(w, cs_add(i, 1), j);
    if (sl == 2 || sl == 4)
        right = -1;
    sl = slope_xy(w, i, cs_sub(j, 1));
    if (sl == 3 || sl == 4)
        up = -1;
    sl = slope_xy(w, i, cs_add(j, 1));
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
    if ((sl == 1 || sl == 2) && down > -1 && !is_platform(down))
        down = num;
    if (up > -1
        && (slope_xy(w, i, cs_sub(j, 1)) == 1
            || slope_xy(w, i, cs_sub(j, 1)) == 2)
        && !is_platform(up))
        up = num;
    if ((sl == 3 || sl == 4) && up > -1 && !is_platform(up))
        up = num;
    if (down > -1
        && (slope_xy(w, i, cs_add(j, 1)) == 3
            || slope_xy(w, i, cs_add(j, 1)) == 4)
        && !is_platform(down))
        down = num;
    if (half_xy(w, i, cs_sub(j, 1)) && up > -1 && !is_platform(up))
        up = num;
    if (half_xy(w, cs_sub(i, 1), j) && left > -1) {
        if (half_at(w, id))
            left = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_sub(i, 1), j)] != num)
            left = -1;
    }
    if (half_xy(w, cs_add(i, 1), j) && right > -1) {
        if (half_at(w, id))
            right = num;
        else if ((int32_t)w->tile_type[tr_tile_id(w, cs_add(i, 1), j)] != num)
            right = -1;
    }
    if (half_at(w, id)) {
        if (left != num)
            left = -1;
        if (right != num)
            right = -1;
        up = -1;
    }
    if (half_xy(w, i, cs_add(j, 1)))
        down = -1;
    merge_eight_dirt(0, &up, &down, &left, &right, &up_left, &up_right,
                     &down_left, &down_right);
    if (tr_worldgen_tbl_brick(num))
        merge_eight_brick(num, &up, &down, &left, &right, &up_left, &up_right,
                          &down_left, &down_right);
    center_invis = (w->visibility[id] & TR_VIS_TILE_INVISIBLE) != 0;
    if (up > -1 && invis_xy(w, i, cs_sub(j, 1)) != center_invis)
        up = -1;
    if (down > -1 && invis_xy(w, i, cs_add(j, 1)) != center_invis)
        down = -1;
    if (left > -1 && invis_xy(w, cs_sub(i, 1), j) != center_invis)
        left = -1;
    if (right > -1 && invis_xy(w, cs_add(i, 1), j) != center_invis)
        right = -1;
    if (up_left > -1 && invis_xy(w, cs_sub(i, 1), cs_sub(j, 1)) != center_invis)
        up_left = -1;
    if (up_right > -1 && invis_xy(w, cs_add(i, 1), cs_sub(j, 1)) != center_invis)
        up_right = -1;
    if (down_left > -1
        && invis_xy(w, cs_sub(i, 1), cs_add(j, 1)) != center_invis)
        down_left = -1;
    if (down_right > -1
        && invis_xy(w, cs_add(i, 1), cs_add(j, 1)) != center_invis)
        down_right = -1;
    n = frame_number_at(w, id);
    merge_eight_tile_merge(num, &up, &down, &left, &right, &up_left, &up_right,
                           &down_left, &down_right);
    merge_weird_eight(sim, num, &up, &down, &left, &right, &up_left, &up_right,
                      &down_left, &down_right);
    generic_frames(num, n, up, down, left, right, up_left, up_right, down_left,
                   down_right, &rx, &ry);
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
    return TR_WG_OK;
}

static void clear_block_paint(tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(w, id, c);
}

static int tile_frame_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int reset_frame)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num;
    int rc;

    (void)reset_frame;
    if (!(i > 5 && j > 5 && i < cs_sub(max_x(sim), 5)
          && j < cs_sub(max_y(sim), 5)))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    num = (int32_t)w->tile_type[id];
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important(num))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        clear_block_paint(w, id);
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
    if (tr_tile_sets_torch(num))
        return check_torch(sim, i, j);
    if (hut_type(num))
        return frame_hut_brick(sim, i, j);
    return TR_WG_ERR_UNIMPLEMENTED;
}

static int square_tile_frame_standin(tr_worldgen_sim_t *sim, int32_t i,
                                     int32_t j, int reset_frame)
{
    int rc;

    rc = tile_frame_standin(sim, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, cs_sub(i, 1), j, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, i, cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, i, j, reset_frame);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, i, cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_standin(sim, cs_add(i, 1), j, 0);
    if (rc < 0)
        return rc;
    return tile_frame_standin(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

/*
 * INTEGRATE: replace with tr_worldgen_place_tile once PlaceTile type 4
 * (WorldGen.cs 43237-43255) is in worldgen_tile_core.c.
 */
static int place_tile_torch(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int32_t style, int *placed)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t num = TR_P49_TILE_TORCH;
    int solid_num;
    int rc;

    *placed = 0;
    if (sim->gen && in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    rc = tile_id_at(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    solid_num = tr_worldgen_tile_solid(sim, num);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(num);
    if (!(0 || !active_at(w, id) || !solid_num))
        return TR_WG_OK;
    if (w->liquid[id].amount > 0
        || (w->liquid[id].flags & TR_LIQUID_CHECKING) != 0) {
        if (style != 8 && style != 11 && style != 17)
            return TR_WG_OK;
    }
    if (tr_tile_sets_resets_half_brick_placement_attempt(num)
        && (!active_at(w, id)
            || !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    if (!in_array(w, cs_sub(i, 1), j) || !in_array(w, cs_add(i, 1), j)
        || !in_array(w, i, cs_add(j, 1)))
        return TR_WG_ERR_RANGE;
    if (w->wall_type[id] > 0 || torch_side_ok(sim, cs_sub(i, 1), j, 1)
        || torch_side_ok(sim, cs_add(i, 1), j, 0)
        || torch_below_ok(sim, i, cs_add(j, 1))) {
        set_active(w, id, 1);
        w->tile_type[id] = (uint16_t)num;
        w->state[id].frame_y = tr_i32_to_i16(cs_mul(22, style));
        rc = square_tile_frame_standin(sim, i, j, 1);
        if (rc < 0)
            return rc;
    }
    if (active_at(w, id)) {
        if (tr_tile_sets_blocks_water_drawing_behind_self(
                (int32_t)w->tile_type[id])) {
            rc = tr_worldgen_square_wall_frame(sim, i, j, true);
            if (rc < 0)
                return rc;
        }
        rc = square_tile_frame_standin(sim, i, j, 1);
        if (rc < 0)
            return rc;
        *placed = 1;
    }
    return TR_WG_OK;
}

static int write_shell(tr_worldgen_sim_t *sim, int32_t num613, int32_t num614,
                       int32_t num618, int32_t num619, uint16_t hut)
{
    tr_world_t *w = sim->world;
    int32_t num623;
    int32_t num624;
    int32_t x0 = cs_sub(cs_sub(num613, num618), 1);
    int32_t x1 = cs_add(cs_add(num613, num618), 1);
    int32_t y0 = cs_sub(cs_sub(num614, num619), 1);
    int32_t y1 = cs_add(cs_add(num614, num619), 1);

    for (num623 = x0; num623 <= x1; num623 = cs_add(num623, 1)) {
        for (num624 = y0; num624 <= y1; num624 = cs_add(num624, 1)) {
            size_t id;
            int rc = tile_id_at(w, num623, num624, &id);

            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 1);
            w->tile_type[id] = hut;
            w->liquid[id].amount = 0;
            lava_false(w, id);
        }
    }
    return TR_WG_OK;
}

static int hollow_interior(tr_worldgen_sim_t *sim, int32_t num613,
                           int32_t num614, int32_t num618, int32_t num619,
                           uint16_t wall2)
{
    tr_world_t *w = sim->world;
    int32_t num625;
    int32_t num626;
    int32_t x0 = cs_sub(num613, num618);
    int32_t x1 = cs_add(num613, num618);
    int32_t y0 = cs_sub(num614, num619);
    int32_t y1 = cs_add(num614, num619);

    for (num625 = x0; num625 <= x1; num625 = cs_add(num625, 1)) {
        for (num626 = y0; num626 <= y1; num626 = cs_add(num626, 1)) {
            size_t id;
            int rc = tile_id_at(w, num625, num626, &id);

            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 0);
            w->wall_type[id] = wall2;
        }
    }
    return TR_WG_OK;
}

static int carve_floor(tr_worldgen_sim_t *sim, int32_t num613, int32_t num614,
                       int32_t num618, int32_t num619)
{
    tr_world_t *w = sim->world;
    int32_t num630;
    int32_t num631;
    int32_t x0 = cs_sub(cs_sub(num613, num618), 1);
    int32_t x1 = cs_add(cs_add(num613, num618), 1);
    int32_t y0 = cs_sub(cs_add(num614, num619), 2);
    int32_t y1 = cs_add(num614, num619);

    for (num630 = x0; num630 <= x1; num630 = cs_add(num630, 1)) {
        for (num631 = y0; num631 <= y1; num631 = cs_add(num631, 1)) {
            size_t id;
            int rc = tile_id_at(w, num630, num631, &id);

            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 0);
        }
    }
    y0 = cs_sub(cs_add(num614, num619), 2);
    y1 = cs_sub(cs_add(num614, num619), 1);
    for (num630 = x0; num630 <= x1; num630 = cs_add(num630, 1)) {
        for (num631 = y0; num631 <= y1; num631 = cs_add(num631, 1)) {
            size_t id;
            int rc = tile_id_at(w, num630, num631, &id);

            if (rc != TR_WG_OK)
                return rc;
            set_active(w, id, 0);
        }
    }
    return TR_WG_OK;
}

static int mud_pillars(tr_worldgen_sim_t *sim, int32_t num613, int32_t num614,
                       int32_t num618, int32_t num619)
{
    tr_world_t *w = sim->world;
    int32_t num634;
    int32_t x0 = cs_sub(cs_sub(num613, num618), 1);
    int32_t x1 = cs_add(cs_add(num613, num618), 1);

    for (num634 = x0; num634 <= x1; num634 = cs_add(num634, 1)) {
        int32_t num635 = TR_P49_MUD_DROP;
        int32_t num636 = cs_add(cs_add(num614, num619), 2);

        for (;;) {
            size_t id;
            int rc;
            int act;

            rc = tile_id_at(w, num634, num636, &id);
            if (rc != TR_WG_OK)
                return rc;
            act = active_at(w, id);
            if (!(!act && num636 < max_y(sim) && num635 > 0))
                break;
            set_active(w, id, 1);
            w->tile_type[id] = (uint16_t)TR_P49_TILE_MUD;
            num636 = cs_add(num636, 1);
            num635 = cs_sub(num635, 1);
        }
    }
    return TR_WG_OK;
}

static int place_roof(tr_worldgen_sim_t *sim, int32_t num613, int32_t num614,
                      int32_t num618, int32_t num619, uint16_t hut)
{
    tr_world_t *w = sim->world;
    int32_t step;
    int32_t num637;
    int rc;

    rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_P49_ROOF, &step);
    if (rc != TR_WG_OK)
        return rc;
    num618 = cs_sub(num618, step);
    num637 = cs_sub(cs_sub(num614, num619), 2);
    while (num618 > -1) {
        int32_t num638;
        int32_t x0 = cs_sub(cs_sub(num613, num618), 1);
        int32_t x1 = cs_add(cs_add(num613, num618), 1);

        for (num638 = x0; num638 <= x1; num638 = cs_add(num638, 1)) {
            size_t id;
            int trc = tile_id_at(w, num638, num637, &id);

            if (trc != TR_WG_OK)
                return trc;
            set_active(w, id, 1);
            w->tile_type[id] = hut;
        }
        rc = next_range_or_throw(&sim->gen_rand, 1, 3, SITE_P49_ROOF_STEP,
                                 &step);
        if (rc != TR_WG_OK)
            return rc;
        num618 = cs_sub(num618, step);
        num637 = cs_sub(num637, 1);
    }
    return TR_WG_OK;
}

static int place_hut(tr_worldgen_sim_t *sim,
                     tr_worldgen_jungle_chests_workspace_t *workspace,
                     int32_t num613, int32_t num614, int32_t num618,
                     int32_t num619, tr_rect_i32_t area)
{
    uint16_t hut = sim->jungle_hut;
    uint16_t wall2 = jungle_wall(hut);
    int flag37 = 0;
    int32_t num627 = 0;
    int rc;

    rc = write_shell(sim, num613, num614, num618, num619, hut);
    if (rc != TR_WG_OK)
        return rc;
    rc = hollow_interior(sim, num613, num614, num618, num619, wall2);
    if (rc != TR_WG_OK)
        return rc;
    while (!flag37 && num627 < TR_P49_TORCH_TRIES) {
        int32_t num628;
        int32_t num629;
        int placed = 0;
        size_t id;

        num627 = cs_add(num627, 1);
        rc = next_range_or_throw(&sim->gen_rand, cs_sub(num613, num618),
                                 cs_add(cs_add(num613, num618), 1),
                                 SITE_P49_TORCH_X, &num628);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, cs_sub(num614, num619),
                                 cs_sub(cs_add(num614, num619), 2),
                                 SITE_P49_TORCH_Y, &num629);
        if (rc != TR_WG_OK)
            return rc;
        rc = place_tile_torch(sim, num628, num629, TR_P49_TORCH_STYLE, &placed);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(sim->world, num628, num629, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tr_tile_sets_torch((int32_t)sim->world->tile_type[id]))
            flag37 = 1;
    }
    rc = carve_floor(sim, num613, num614, num618, num619);
    if (rc != TR_WG_OK)
        return rc;
    rc = mud_pillars(sim, num613, num614, num618, num619);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_roof(sim, num613, num614, num618, num619, hut);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->num_j_chests < 0 || sim->num_j_chests >= TR_WG_JCHEST_CAP)
        return TR_WG_ERR_OVERFLOW;
    workspace->j_chest_x[sim->num_j_chests] = num613;
    workspace->j_chest_y[sim->num_j_chests] = num614;
    rc = tr_worldgen_add_protected_structure(sim, area, 0);
    if (rc != TR_WG_OK)
        return rc;
    sim->num_j_chests = cs_add(sim->num_j_chests, 1);
    return TR_WG_OK;
}

static int hive_blocked(tr_worldgen_sim_t *sim, int32_t num613, int32_t num614,
                        int *blocked)
{
    const tr_world_t *w = sim->world;
    int32_t num621;
    int32_t num622;
    int32_t x0 = cs_sub(num613, TR_P49_HIVE_R);
    int32_t x1 = cs_add(num613, TR_P49_HIVE_R);
    int32_t y0 = cs_sub(num614, TR_P49_HIVE_R);
    int32_t y1 = cs_add(num614, TR_P49_HIVE_R);

    *blocked = 0;
    for (num621 = x0; num621 < x1; num621 = cs_add(num621, TR_P49_HIVE_STEP)) {
        for (num622 = y0; num622 < y1;
             num622 = cs_add(num622, TR_P49_HIVE_STEP)) {
            size_t id;
            int rc = tile_id_at(w, num621, num622, &id);
            uint16_t type;
            uint16_t wall;

            if (rc != TR_WG_OK)
                return rc;
            type = w->tile_type[id];
            wall = w->wall_type[id];
            if (active_at(w, id)
                && (type == (uint16_t)TR_P49_TILE_HIVE
                    || type == (uint16_t)TR_P49_TILE_CRISPY_HONEY
                    || type == (uint16_t)TR_P49_TILE_LIHZAHRD
                    || type == (uint16_t)TR_P49_TILE_IRIDESCENT
                    || type == (uint16_t)TR_P49_TILE_MUDSTONE))
                *blocked = 1;
            if (wall == (uint16_t)TR_P49_WALL_HIVE
                || wall == (uint16_t)TR_P49_WALL_LIHZAHRD)
                *blocked = 1;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_049_jungle_chests(
    tr_worldgen_sim_t *sim, tr_worldgen_jungle_chests_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t mx;
    int32_t my;
    int32_t num613;
    int32_t num614;
    double num615;
    int32_t count_i;
    int32_t num616;
    int32_t num617;
    int32_t ylo;
    int32_t yhi;
    int32_t retry_lim;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_structures(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    if (mx > w->width || my > w->height)
        return TR_WG_ERR_RANGE;
    rc = y_lo(sim, &ylo);
    if (rc != TR_WG_OK)
        return rc;
    yhi = cs_sub(my, TR_P49_Y_FLOOR);
    rc = next_range_or_throw(&sim->gen_rand, TR_P49_X_PAD,
                             cs_sub(mx, TR_P49_X_PAD), SITE_P49_INIT_X,
                             &num613);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, ylo, yhi, SITE_P49_INIT_Y,
                             &num614);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, TR_P49_COUNT_MIN, TR_P49_COUNT_MAX,
                             SITE_P49_COUNT, &count_i);
    if (rc != TR_WG_OK)
        return rc;
    num615 = (double)count_i;
    num615 *= (double)mx / (double)TR_P49_SCALE;
    num616 = 0;
    retry_lim = cs_mul(mx, TR_P49_RETRY_MUL);
    for (num617 = 0; (double)num617 < num615; num617 = cs_add(num617, 1)) {
        int flag36 = 1;

        while (flag36) {
            int32_t num618;
            int32_t num619;
            int32_t x_hi;
            tr_rect_i32_t area;
            size_t id;

            num616 = cs_add(num616, 1);
            x_hi = cs_sub(mx / 2, TR_P49_X_PAD);
            rc = next_range_or_throw(&sim->gen_rand, TR_P49_X_PAD, x_hi,
                                     SITE_P49_X, &num613);
            if (rc != TR_WG_OK)
                return rc;
            if (sim->dungeon_side < 0)
                num613 = cs_add(num613, mx / 2);
            rc = next_range_or_throw(&sim->gen_rand, ylo, yhi, SITE_P49_Y,
                                     &num614);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, TR_P49_SIZE_MIN,
                                     TR_P49_SIZE_MAX, SITE_P49_W, &num618);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, TR_P49_SIZE_MIN,
                                     TR_P49_SIZE_MAX, SITE_P49_H, &num619);
            if (rc != TR_WG_OK)
                return rc;
            area.x = cs_sub(cs_sub(num613, num618), 1);
            area.y = cs_sub(cs_sub(num614, num619), 1);
            area.width = cs_add(num618, 1);
            area.height = cs_add(num619, 1);
            rc = tile_id_at(w, num613, num614, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] == (uint16_t)TR_P49_TILE_JUNGLE_GRASS) {
                int blocked = 0;
                int can = 0;

                flag36 = 0;
                rc = hive_blocked(sim, num613, num614, &blocked);
                if (rc != TR_WG_OK)
                    return rc;
                if (blocked)
                    flag36 = 1;
                rc = structure_can_place(sim, area, 1, &can);
                if (rc != TR_WG_OK)
                    return rc;
                if (!can)
                    flag36 = 1;
            }
            if (!flag36) {
                rc = place_hut(sim, workspace, num613, num614, num618, num619,
                               area);
                if (rc != TR_WG_OK)
                    return rc;
                num616 = 0;
            } else if (num616 > retry_lim) {
                num617 = cs_add(num617, 1);
                num616 = 0;
                break;
            }
        }
    }
    sim->tile_solid[TR_P49_TILE_TRAP] = 0;
    {
        int32_t i;
        for (i = 0; i < TR_WG_JCHEST_CAP; i++) {
            sim->j_chest_x[i] = workspace->j_chest_x[i];
            sim->j_chest_y[i] = workspace->j_chest_y[i];
        }
    }
    return TR_WG_OK;
}
