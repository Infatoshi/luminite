#include "terraria/worldgen_pyramid.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_PY_TOP = 41100,
    SITE_PY_SPAN = 41101,
    SITE_PY_DEPTH = 41102,
    SITE_PY_DIR = 41103,
    SITE_PY_HALL_H = 41104,
    SITE_PY_TURN = 41105,
    SITE_PY_ROOM_H = 41106,
    SITE_PY_ROOM_W = 41107,
    SITE_PY_LOOT = 41108,
    SITE_PY_LOOT2 = 41109,
    SITE_PY_PILE_N = 41110,
    SITE_PY_PILE_X = 41111,
    SITE_PY_PILE_STYLE = 41112,
    SITE_PY_BANNER = 41113,
    SITE_PY_POT_STYLE = 41114,
    SITE_PY_TURN_A = 41115,
    SITE_PY_TURN_B = 41116,
    SITE_PY_TURN_C = 41117,
    SITE_PY_TUN_LEN = 41118,
    SITE_PY_TUN_MAX = 41119,
    SITE_PY_TUN_TURN = 41120,
    SITE_PY_TUN_PAD = 41121,
    SITE_PY_TUN_L = 41122,
    SITE_PY_TUN_R = 41123,
    SITE_PY_TUN_RETUNE = 41124,
    SITE_PY_POT_FRAME = 41125,
    TR_PY_WALK_CAP = 16384,
    TR_ITEM_SANDSTORM_IN_A_BOTTLE = 857,
    TR_ITEM_PHYLACTERY = 848,
    TR_ITEM_SNAKE_CHARMER_FLUTE = 934,
    TR_TILE_PLANTER_BOX = 380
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
        || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_SANDSTONE_BRICK
        || sim->tile_solid_top_len <= TR_TILE_SANDSTONE_BRICK)
        return TR_WG_ERR_RANGE;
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

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int max_x(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_x;
}

static int max_y(const tr_worldgen_sim_t *sim)
{
    return sim->identity.max_tiles_y;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_worldgen_tile_in_array(w, x, y);
}

static int require_xy(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    uint32_t bits;

    bits = w->state[id].bits;
    return (bits & TR_STATE_ACTIVE) != 0 && (bits & TR_STATE_ACTUATED) == 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint8_t slope_at(const tr_world_t *w, size_t id)
{
    return (uint8_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int top_slope_at(const tr_world_t *w, size_t id)
{
    uint8_t s;

    s = slope_at(w, id);
    return s == 1 || s == 2;
}

static int bottom_slope_at(const tr_world_t *w, size_t id)
{
    uint8_t s;

    s = slope_at(w, id);
    return s == 3 || s == 4;
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static void set_slope(tr_world_t *w, size_t id, uint8_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= ((uint32_t)slope << TR_STATE_SLOPE_SHIFT) & TR_STATE_SLOPE_MASK;
    w->state[id].bits = bits;
}

static int tile_solid_at(const tr_worldgen_sim_t *sim, int32_t type)
{
    int v;

    v = tr_worldgen_tile_solid(sim, type);
    if (v < 0)
        return v;
    return v;
}

static int tile_solid_top_at(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= sim->tile_solid_top_len)
        return TR_WG_ERR_RANGE;
    return sim->tile_solid_top[type] ? 1 : 0;
}

static int write_brick(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = (uint16_t)TR_TILE_SANDSTONE_BRICK;
    set_active(w, id, 1);
    set_half(w, id, 0);
    set_slope(w, id, 0);
    return TR_WG_OK;
}

static int write_sand(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = (uint16_t)TR_TILE_SAND_PYRAMID;
    set_active(w, id, 1);
    set_half(w, id, 0);
    set_slope(w, id, 0);
    return TR_WG_OK;
}

static int write_wall34(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, x, y);
    w->wall_type[id] = (uint16_t)TR_WALL_SANDSTONE_BRICK;
    return TR_WG_OK;
}

static int deactivate_xy(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    int rc;

    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, x, y);
    set_active(w, id, 0);
    return TR_WG_OK;
}

static int type_at(const tr_world_t *w, int32_t x, int32_t y, uint16_t *out)
{
    int rc;

    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    *out = w->tile_type[tr_tile_id(w, x, y)];
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_worldgen_place_small_pile when that owner
 * lands. WorldGen.PlaceSmallPile, WorldGen.cs:32013-32059.
 */
static int place_small_pile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            int32_t x_style, int32_t y_style, uint16_t type)
{
    tr_world_t *w;
    int16_t frame_y;
    int16_t frame_x;
    int solid_a;
    int solid_b;
    size_t id;
    size_t id1;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = require_xy(w, i, j);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, cs_add(i, 1), j);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, i, cs_add(j, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, cs_add(i, 1), cs_add(j, 1));
    if (rc != TR_WG_OK)
        return rc;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_tile_lava(w, id))
        return TR_WG_OK;
    frame_y = tr_i32_to_i16(cs_mul(y_style, 18));
    frame_x = tr_i32_to_i16(cs_mul(x_style, 18));
    if (y_style == 1) {
        int flag;

        frame_x = tr_i32_to_i16(cs_mul(x_style, 36));
        flag = 0;
        solid_a = tr_worldgen_solid_tile2(sim, i, cs_add(j, 1));
        if (solid_a < 0)
            return solid_a;
        solid_b = tr_worldgen_solid_tile2(sim, cs_add(i, 1), cs_add(j, 1));
        if (solid_b < 0)
            return solid_b;
        if (solid_a && solid_b && !active_at(w, id)
            && !active_at(w, tr_tile_id(w, cs_add(i, 1), j)))
            flag = 1;
        if (flag) {
            id1 = tr_tile_id(w, cs_add(i, 1), j);
            set_active(w, id, 1);
            w->state[id].frame_y = frame_y;
            w->state[id].frame_x = frame_x;
            w->tile_type[id] = type;
            set_active(w, id1, 1);
            w->state[id1].frame_y = frame_y;
            w->state[id1].frame_x = tr_i32_to_i16(cs_add((int32_t)frame_x, 18));
            w->tile_type[id1] = type;
        }
        return TR_WG_OK;
    }
    solid_a = tr_worldgen_solid_tile2(sim, i, cs_add(j, 1));
    if (solid_a < 0)
        return solid_a;
    if (solid_a && !active_at(w, id)) {
        set_active(w, id, 1);
        w->state[id].frame_y = frame_y;
        w->state[id].frame_x = frame_x;
        w->tile_type[id] = type;
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_worldgen_place_pot when that owner lands.
 * WorldGen.PlacePot, WorldGen.cs:38872-38912.
 */
static int place_pot(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                     uint16_t type, int32_t style)
{
    tr_world_t *w;
    int flag;
    int32_t i;
    int32_t num;
    int32_t k;
    int32_t l;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    flag = 1;
    if (sim->identity.remix
        && (double)x > (double)max_x(sim) * 0.48
        && (double)x < (double)max_x(sim) * 0.52
        && y > cs_sub(max_y(sim), 220))
        flag = 0;
    for (i = x; i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;
        size_t below;
        int solid;

        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            rc = require_xy(w, i, j);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        rc = require_xy(w, i, cs_add(y, 1));
        if (rc != TR_WG_OK)
            return rc;
        below = tr_tile_id(w, i, cs_add(y, 1));
        solid = tile_solid_at(sim, (int32_t)w->tile_type[below]);
        if (solid < 0)
            return solid;
        if (!nactive_at(w, below) || half_at(w, below) || slope_at(w, below) != 0
            || !solid)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_PY_POT_FRAME, &num);
    if (rc != TR_WG_OK)
        return rc;
    num = cs_mul(num, 36);
    for (k = 0; k < 2; k = cs_add(k, 1)) {
        for (l = -1; l < 1; l = cs_add(l, 1)) {
            int32_t num2;
            int32_t num3;
            int32_t tx;
            int32_t ty;
            size_t id;

            num2 = cs_add(cs_mul(k, 18), num);
            num3 = cs_mul(cs_add(l, 1), 18);
            tx = cs_add(x, k);
            ty = cs_add(y, l);
            rc = require_xy(w, tx, ty);
            if (rc != TR_WG_OK)
                return rc;
            id = tr_tile_id(w, tx, ty);
            set_active(w, id, 1);
            w->state[id].frame_x = tr_i32_to_i16(num2);
            w->state[id].frame_y = tr_i32_to_i16(cs_add(num3, cs_mul(style, 36)));
            w->tile_type[id] = type;
            set_half(w, id, 0);
        }
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_worldgen_place_banner / PlaceTile type 91.
 * WorldGen.PlaceBanner, WorldGen.cs:31391-31426.
 */
static int place_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        uint16_t type, int32_t style)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    size_t above;
    int solid;
    int solid_top;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num = cs_mul(style, 18);
    num2 = 0;
    if (style >= 90) {
        num = cs_sub(num, 1620);
        num2 = cs_add(num2, 54);
    }
    rc = require_xy(w, x, cs_sub(y, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, x, y);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, x, cs_add(y, 1));
    if (rc != TR_WG_OK)
        return rc;
    rc = require_xy(w, x, cs_add(y, 2));
    if (rc != TR_WG_OK)
        return rc;
    above = tr_tile_id(w, x, cs_sub(y, 1));
    solid = tile_solid_at(sim, (int32_t)w->tile_type[above]);
    if (solid < 0)
        return solid;
    solid_top = tile_solid_top_at(sim, (int32_t)w->tile_type[above]);
    if (solid_top < 0)
        return solid_top;
    if (nactive_at(w, above) && solid && !solid_top
        && !active_at(w, tr_tile_id(w, x, y))
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 1)))
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 2)))) {
        size_t id0;
        size_t id1;
        size_t id2;

        id0 = tr_tile_id(w, x, y);
        id1 = tr_tile_id(w, x, cs_add(y, 1));
        id2 = tr_tile_id(w, x, cs_add(y, 2));
        set_active(w, id0, 1);
        w->state[id0].frame_y = tr_i32_to_i16(num2);
        w->state[id0].frame_x = tr_i32_to_i16(num);
        w->tile_type[id0] = type;
        set_active(w, id1, 1);
        w->state[id1].frame_y = tr_i32_to_i16(cs_add(num2, 18));
        w->state[id1].frame_x = tr_i32_to_i16(num);
        w->tile_type[id1] = type;
        set_active(w, id2, 1);
        w->state[id2].frame_y = tr_i32_to_i16(cs_add(num2, 36));
        w->state[id2].frame_x = tr_i32_to_i16(num);
        w->tile_type[id2] = type;
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with TileFrame type 91 / CheckBanner. WorldGen.cs:31293
 * and WorldGen.cs:60977. KillTile on a broken banner is not ported; a
 * would-destroy case fail-closes.
 */
static int check_banner(tr_worldgen_sim_t *sim, int32_t x, int32_t j,
                        uint16_t type)
{
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t frame_x;
    int32_t i;
    int flag;
    size_t above;
    int solid;
    int solid_top;
    int num3;
    int flag2;
    int flag3;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->destroy_object)
        return TR_WG_OK;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = require_xy(w, x, j);
    if (rc != TR_WG_OK)
        return rc;
    num = (int32_t)w->state[tr_tile_id(w, x, j)].frame_y / 18;
    num2 = 0;
    while (num >= 3) {
        num = cs_sub(num, 3);
        num2 = cs_add(num2, 1);
    }
    num = cs_sub(j, num);
    frame_x = (int32_t)w->state[tr_tile_id(w, x, j)].frame_x;
    flag = 0;
    for (i = 0; i < 3; i = cs_add(i, 1)) {
        size_t id;
        int32_t want_fy;

        rc = require_xy(w, x, cs_add(num, i));
        if (rc != TR_WG_OK)
            return rc;
        id = tr_tile_id(w, x, cs_add(num, i));
        want_fy = cs_add(cs_mul(i, 18), cs_mul(cs_mul(num2, 18), 3));
        if (!active_at(w, id))
            flag = 1;
        else if (w->tile_type[id] != type)
            flag = 1;
        else if ((int32_t)w->state[id].frame_y != want_fy)
            flag = 1;
        else if ((int32_t)w->state[id].frame_x != frame_x)
            flag = 1;
    }
    rc = require_xy(w, x, cs_sub(num, 1));
    if (rc != TR_WG_OK)
        return rc;
    above = tr_tile_id(w, x, cs_sub(num, 1));
    if (!nactive_at(w, above))
        flag = 1;
    solid = tile_solid_at(sim, (int32_t)w->tile_type[above]);
    if (solid < 0)
        return solid;
    solid_top = tile_solid_top_at(sim, (int32_t)w->tile_type[above]);
    if (solid_top < 0)
        return solid_top;
    num3 = (top_slope_at(w, above) || half_at(w, above) || solid) ? 1 : 0;
    flag2 = (!solid_top
             || (tr_tile_sets_platforms((int32_t)w->tile_type[above])
                 && (half_at(w, above) || top_slope_at(w, above))))
                ? 1
                : 0;
    flag3 = (num3 && flag2
             && !tr_tile_sets_not_really_solid((int32_t)w->tile_type[above])
             && !bottom_slope_at(w, above))
                ? 1
                : 0;
    if (tr_tile_sets_platforms((int32_t)w->tile_type[above])
        || w->tile_type[above] == (uint16_t)TR_TILE_PLANTER_BOX)
        flag3 = 1;
    if (!flag3)
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    return TR_WG_ERR_UNIMPLEMENTED;
}

/*
 * INTEGRATE: TileFrame type 91 is not in is_supported_frame_center.
 * SquareTileFrame after PlaceBanner: type 91 uses CheckBanner; other
 * cells use the shared TileFrame. Add `|| type == 91` is not enough;
 * type 91 is frameImportant and takes the CheckBanner branch.
 * Neighbor sandstone brick 151 needs `|| type == 151` in
 * is_supported_frame_center.
 */
static int square_tile_frame_banner(tr_worldgen_sim_t *sim, int32_t i,
                                    int32_t j)
{
    static const int8_t ox[9] = {-1, -1, -1, 0, 0, 0, 1, 1, 1};
    static const int8_t oy[9] = {-1, 0, 1, -1, 0, 1, -1, 0, 1};
    int32_t k;
    int rc;

    for (k = 0; k < 9; k = cs_add(k, 1)) {
        int32_t x;
        int32_t y;
        int reset;

        x = cs_add(i, (int32_t)ox[k]);
        y = cs_add(j, (int32_t)oy[k]);
        reset = (k == 4) ? 1 : 0;
        if (!in_array(sim->world, x, y))
            continue;
        if (x > 5 && y > 5 && x < cs_sub(max_x(sim), 5)
            && y < cs_sub(max_y(sim), 5)
            && sim->world->tile_type[tr_tile_id(sim->world, x, y)]
                   == (uint16_t)TR_TILE_BANNER) {
            rc = check_banner(sim, x, y, (uint16_t)TR_TILE_BANNER);
            if (rc != TR_WG_OK)
                return rc;
            continue;
        }
        rc = tr_worldgen_tile_frame(sim, x, y, reset);
        if (rc == TR_WG_ERR_UNIMPLEMENTED) {
            uint16_t t;

            t = sim->world->tile_type[tr_tile_id(sim->world, x, y)];
            if (t == (uint16_t)TR_TILE_SANDSTONE_BRICK) {
                /* INTEGRATE: add `|| type == 151` to is_supported_frame_center. */
                if (tr_worldgen_skip_framing_because_of_gen(sim))
                    continue;
                return rc;
            }
            return rc;
        }
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

static int place_tile_banner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t style)
{
    int rc;

    rc = place_banner(sim, i, j, (uint16_t)TR_TILE_BANNER, style);
    if (rc != TR_WG_OK)
        return rc;
    return square_tile_frame_banner(sim, i, j);
}

int tr_worldgen_pyramid(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                        int *placed)
{
    tr_world_t *w;
    uint16_t t0;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t k;
    int32_t m;
    int32_t num8;
    int32_t dir_draw;
    int32_t num9;
    int32_t num10;
    int32_t num11;
    int32_t num12;
    int32_t num29;
    int32_t num30;
    int32_t num31;
    int32_t num32;
    int flag2;
    int flag4;
    int flag5;
    int walks;
    int rc;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (i > max_x(sim) || j > max_y(sim))
        return TR_WG_ERR_RANGE;
    rc = require_xy(w, i, j);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 16127-16355. */
    t0 = w->tile_type[tr_tile_id(w, i, j)];
    if (t0 == (uint16_t)TR_TILE_SANDSTONE_BRICK
        || w->wall_type[tr_tile_id(w, i, j)] == (uint16_t)151) {
        *placed = 0;
        return TR_WG_OK;
    }
    rc = next_range_or_throw(&sim->gen_rand, 0, 7, SITE_PY_TOP, &num2);
    if (rc != TR_WG_OK)
        return rc;
    num2 = cs_sub(j, num2);
    rc = next_range_or_throw(&sim->gen_rand, 9, 13, SITE_PY_SPAN, &num3);
    if (rc != TR_WG_OK)
        return rc;
    num4 = 1;
    rc = next_range_or_throw(&sim->gen_rand, 75, 125, SITE_PY_DEPTH, &num5);
    if (rc != TR_WG_OK)
        return rc;
    num5 = cs_add(j, num5);
    for (k = num2; k < num5; k = cs_add(k, 1)) {
        int32_t l;
        int32_t l_hi;

        l_hi = cs_sub(cs_add(i, num4), 1);
        for (l = cs_sub(i, num4); l < l_hi; l = cs_add(l, 1)) {
            rc = write_brick(w, l, k);
            if (rc != TR_WG_OK)
                return rc;
        }
        num4 = cs_add(num4, 1);
    }
    for (m = cs_sub(cs_sub(i, num4), 5); m <= cs_add(cs_add(i, num4), 5);
         m = cs_add(m, 1)) {
        int32_t n;

        for (n = cs_sub(j, 1); n <= cs_add(num5, 1); n = cs_add(n, 1)) {
            int flag;
            int32_t num6;
            int32_t num7;

            flag = 1;
            for (num6 = cs_sub(m, 1); num6 <= cs_add(m, 1);
                 num6 = cs_add(num6, 1)) {
                for (num7 = cs_sub(n, 1); num7 <= cs_add(n, 1);
                     num7 = cs_add(num7, 1)) {
                    uint16_t t;

                    rc = type_at(w, num6, num7, &t);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (t != (uint16_t)TR_TILE_SANDSTONE_BRICK)
                        flag = 0;
                }
            }
            if (flag) {
                rc = write_wall34(w, m, n);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_square_wall_frame(sim, m, n, true);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    num8 = 1;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_PY_DIR, &dir_draw);
    if (rc != TR_WG_OK)
        return rc;
    if (dir_draw == 0)
        num8 = -1;
    num9 = cs_sub(i, cs_mul(num3, num8));
    num10 = cs_add(j, num3);
    rc = next_range_or_throw(&sim->gen_rand, 5, 8, SITE_PY_HALL_H, &num11);
    if (rc != TR_WG_OK)
        return rc;
    flag2 = 1;
    rc = next_range_or_throw(&sim->gen_rand, 20, 30, SITE_PY_TURN, &num12);
    if (rc != TR_WG_OK)
        return rc;
    walks = 0;
    while (flag2) {
        int flag3;
        int32_t num13;

        walks = cs_add(walks, 1);
        if (walks > TR_PY_WALK_CAP)
            return TR_WG_ERR_OVERFLOW;
        flag2 = 0;
        flag3 = 0;
        for (num13 = num10; num13 <= cs_add(num10, num11);
             num13 = cs_add(num13, 1)) {
            int32_t num14;
            uint16_t t;
            size_t id;

            num14 = num9;
            rc = require_xy(w, num14, cs_sub(num13, 1));
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[tr_tile_id(w, num14, cs_sub(num13, 1))]
                == (uint16_t)TR_TILE_SAND_PYRAMID)
                flag3 = 1;
            rc = type_at(w, num14, num13, &t);
            if (rc != TR_WG_OK)
                return rc;
            if (t == (uint16_t)TR_TILE_SANDSTONE_BRICK) {
                rc = write_wall34(w, num14, cs_add(num13, 1));
                if (rc != TR_WG_OK)
                    return rc;
                rc = write_wall34(w, cs_add(num14, num8), num13);
                if (rc != TR_WG_OK)
                    return rc;
                rc = require_xy(w, num14, num13);
                if (rc != TR_WG_OK)
                    return rc;
                id = tr_tile_id(w, num14, num13);
                set_active(w, id, 0);
                flag2 = 1;
            }
            if (flag3) {
                rc = write_sand(w, num14, num13);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        num9 = cs_sub(num9, num8);
    }
    num9 = cs_sub(i, cs_mul(num3, num8));
    flag4 = 1;
    flag5 = 0;
    flag2 = 1;
    walks = 0;
    while (flag2) {
        int32_t num15;
        int flag6;

        walks = cs_add(walks, 1);
        if (walks > TR_PY_WALK_CAP)
            return TR_WG_ERR_OVERFLOW;
        for (num15 = num10; num15 <= cs_add(num10, num11);
             num15 = cs_add(num15, 1)) {
            rc = deactivate_xy(w, num9, num15);
            if (rc != TR_WG_OK)
                return rc;
        }
        num9 = cs_add(num9, num8);
        num10 = cs_add(num10, 1);
        num12 = cs_sub(num12, 1);
        if (num10 >= cs_sub(num5, cs_mul(num11, 2)))
            num12 = 10;
        flag6 = 0;
        if (num12 <= 0) {
            if (!flag4 && !flag5) {
                int32_t num17;
                int32_t num18;
                int32_t num19;
                int32_t num20;
                int32_t num22;
                int32_t num23;
                int32_t num24;
                int32_t num25;
                int32_t num26;
                int32_t num27;
                int32_t num28;
                int chest_placed;

                flag5 = 1;
                flag6 = 1;
                rc = next_range_or_throw(&sim->gen_rand, 7, 13, SITE_PY_ROOM_H,
                                         &num17);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 23, 28, SITE_PY_ROOM_W,
                                         &num18);
                if (rc != TR_WG_OK)
                    return rc;
                num19 = num18;
                num20 = num9;
                while (num18 > 0) {
                    int32_t num21;
                    int32_t y_lo;

                    y_lo = cs_add(cs_sub(num10, num17), num11);
                    for (num21 = y_lo; num21 <= cs_add(num10, num11);
                         num21 = cs_add(num21, 1)) {
                        if (num18 == num19 || num18 == 1) {
                            if (num21 >= cs_add(y_lo, 2)) {
                                rc = deactivate_xy(w, num9, num21);
                                if (rc != TR_WG_OK)
                                    return rc;
                            }
                        } else if (num18 == cs_sub(num19, 1) || num18 == 2
                                   || num18 == cs_sub(num19, 2)
                                   || num18 == 3) {
                            if (num21 >= cs_add(y_lo, 1)) {
                                rc = deactivate_xy(w, num9, num21);
                                if (rc != TR_WG_OK)
                                    return rc;
                            }
                        } else {
                            rc = deactivate_xy(w, num9, num21);
                            if (rc != TR_WG_OK)
                                return rc;
                        }
                    }
                    num18 = cs_sub(num18, 1);
                    num9 = cs_add(num9, num8);
                }
                num22 = cs_sub(num9, num8);
                num23 = num22;
                num24 = num20;
                if (num22 > num20) {
                    num23 = num20;
                    num24 = num22;
                }
                rc = next_max_or_throw(&sim->gen_rand, 3, SITE_PY_LOOT, &num25);
                if (rc != TR_WG_OK)
                    return rc;
                if (num25 == 0) {
                    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_PY_LOOT2,
                                           &num25);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                if (sim->identity.tenth_anniversary && num25 == 0)
                    num25 = 1;
                switch (num25) {
                case 0:
                    num25 = TR_ITEM_PHYLACTERY;
                    break;
                case 1:
                    num25 = TR_ITEM_SANDSTORM_IN_A_BOTTLE;
                    break;
                case 2:
                    num25 = TR_ITEM_SNAKE_CHARMER_FLUTE;
                    break;
                default:
                    return TR_WG_ERR_RANGE;
                }
                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, cs_add(num23, num24) / 2, num10, num25,
                    0, 1, 0, 0, &chest_placed);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, 1, 10, SITE_PY_PILE_N,
                                         &num26);
                if (rc != TR_WG_OK)
                    return rc;
                for (num27 = 0; num27 < num26; num27 = cs_add(num27, 1)) {
                    int32_t i2;
                    int32_t j2;
                    int32_t pile_x;

                    rc = next_range_or_throw(&sim->gen_rand, num23, num24,
                                             SITE_PY_PILE_X, &i2);
                    if (rc != TR_WG_OK)
                        return rc;
                    j2 = cs_add(num10, num11);
                    rc = next_range_or_throw(&sim->gen_rand, 16, 19,
                                             SITE_PY_PILE_STYLE, &pile_x);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_small_pile(sim, i2, j2, pile_x, 1,
                                          (uint16_t)TR_TILE_SMALL_PILE);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                {
                    int32_t y_lo;
                    int32_t st;

                    y_lo = cs_add(cs_sub(num10, num17), num11);
                    rc = next_range_or_throw(&sim->gen_rand, 4, 7, SITE_PY_BANNER,
                                             &st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_tile_banner(sim, cs_add(num23, 2),
                                           cs_add(y_lo, 1), st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, 4, 7, SITE_PY_BANNER,
                                             &st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_tile_banner(sim, cs_add(num23, 3), y_lo, st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, 4, 7, SITE_PY_BANNER,
                                             &st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_tile_banner(sim, cs_sub(num24, 2),
                                           cs_add(y_lo, 1), st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = next_range_or_throw(&sim->gen_rand, 4, 7, SITE_PY_BANNER,
                                             &st);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_tile_banner(sim, cs_sub(num24, 3), y_lo, st);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                for (num28 = num23; num28 <= num24; num28 = cs_add(num28, 1)) {
                    int32_t pst;

                    rc = next_range_or_throw(&sim->gen_rand, 25, 28,
                                             SITE_PY_POT_STYLE, &pst);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = place_pot(sim, num28, cs_add(num10, num11),
                                   (uint16_t)TR_TILE_POT, pst);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            if (flag4) {
                flag4 = 0;
                num8 = cs_mul(num8, -1);
                rc = next_range_or_throw(&sim->gen_rand, 15, 20, SITE_PY_TURN_A,
                                         &num12);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (flag6) {
                rc = next_range_or_throw(&sim->gen_rand, 10, 15, SITE_PY_TURN_B,
                                         &num12);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                num8 = cs_mul(num8, -1);
                rc = next_range_or_throw(&sim->gen_rand, 20, 40, SITE_PY_TURN_C,
                                         &num12);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
        if (num10 >= cs_sub(num5, num11))
            flag2 = 0;
    }
    rc = next_range_or_throw(&sim->gen_rand, 100, 200, SITE_PY_TUN_LEN, &num29);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 500, 800, SITE_PY_TUN_MAX, &num30);
    if (rc != TR_WG_OK)
        return rc;
    flag2 = 1;
    num31 = num11;
    rc = next_range_or_throw(&sim->gen_rand, 10, 50, SITE_PY_TUN_TURN, &num12);
    if (rc != TR_WG_OK)
        return rc;
    if (num8 == 1)
        num9 = cs_sub(num9, num31);
    rc = next_range_or_throw(&sim->gen_rand, 5, 10, SITE_PY_TUN_PAD, &num32);
    if (rc != TR_WG_OK)
        return rc;
    walks = 0;
    while (flag2) {
        int32_t jit_l;
        int32_t num33;

        walks = cs_add(walks, 1);
        if (walks > TR_PY_WALK_CAP)
            return TR_WG_ERR_OVERFLOW;
        num29 = cs_sub(num29, 1);
        num30 = cs_sub(num30, 1);
        num12 = cs_sub(num12, 1);
        /* WorldGen.cs 16319: Next(0, 2) in the for-init and again in the
         * condition, so the upper bound is redrawn every inner iteration. */
        rc = next_range_or_throw(&sim->gen_rand, 0, 2, SITE_PY_TUN_L, &jit_l);
        if (rc != TR_WG_OK)
            return rc;
        num33 = cs_sub(cs_sub(num9, num32), jit_l);
        for (;;) {
            int32_t jit_r;
            int32_t num34;
            int32_t right;

            rc = next_range_or_throw(&sim->gen_rand, 0, 2, SITE_PY_TUN_R, &jit_r);
            if (rc != TR_WG_OK)
                return rc;
            right = cs_add(cs_add(cs_add(num9, num31), num32), jit_r);
            if (!(num33 <= right))
                break;
            num34 = num10;
            if (num33 >= num9 && num33 <= cs_add(num9, num31)) {
                rc = deactivate_xy(w, num33, num34);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                rc = write_brick(w, num33, num34);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (num33 >= cs_sub(num9, 1)
                && num33 <= cs_add(cs_add(num9, 1), num31)) {
                rc = write_wall34(w, num33, num34);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num33 = cs_add(num33, 1);
        }
        num10 = cs_add(num10, 1);
        num9 = cs_add(num9, num8);
        if (num29 <= 0) {
            int32_t num35;

            flag2 = 0;
            for (num35 = cs_add(num9, 1); num35 <= cs_sub(cs_add(num9, num31), 1);
                 num35 = cs_add(num35, 1)) {
                rc = require_xy(w, num35, num10);
                if (rc != TR_WG_OK)
                    return rc;
                if (active_at(w, tr_tile_id(w, num35, num10)))
                    flag2 = 1;
            }
        }
        if (num12 < 0) {
            rc = next_range_or_throw(&sim->gen_rand, 10, 50, SITE_PY_TUN_RETUNE,
                                     &num12);
            if (rc != TR_WG_OK)
                return rc;
            num8 = cs_mul(num8, -1);
        }
        if (num30 <= 0)
            flag2 = 0;
    }
    *placed = 1;
    return TR_WG_OK;
}
