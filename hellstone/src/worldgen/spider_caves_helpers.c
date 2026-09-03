#include "terraria/worldgen_spider_caves_helpers.h"

#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_SP_TIGHT_SMALL = 64013,
    SITE_SP_TIGHT_VAR = 64014,
    SITE_SP_CHEST_POT = 64010,
    SITE_SP_CHEST_OR_POT = 64011,
    SITE_SP_POT_STYLE = 64012,
    SITE_SP_POT_FRAME = 64019,
    SITE_SP_187_STYLE = 64018,
    SITE_SP_PILE_CHANCE = 64015,
    SITE_SP_PILE_X1 = 64016,
    SITE_SP_PILE_X0 = 64017,
    SITE_SP_STALAG = 64020,
    TR_SPIDER_WEB_CONTAIN = 939,
    TR_SPIDER_WEB_CHEST_STYLE = 15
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

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id)
        && (w->state[id].bits & TR_STATE_ACTUATED) == 0;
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

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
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

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void clear_block_paint(tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(w, id, c);
}

/* Tile.cs 402-408: lava(false) clears bTileHeader bit 5 (flags &= ~1). */
static void tile_set_lava(tr_world_t *w, size_t id, int lava)
{
    uint8_t flags;

    flags = w->liquid[id].flags;
    if (lava)
        flags = (uint8_t)((flags & (uint8_t)~3u) | (uint8_t)TR_LIQUID_LAVA);
    else
        flags = (uint8_t)(flags & (uint8_t)~1u);
    w->liquid[id].flags = flags;
}

static int map_index(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                     size_t *out)
{
    int32_t mh;

    if (x < 0 || y < 0 || x >= TR_SPIDER_MAP_W || y >= TR_SPIDER_MAP_H)
        return TR_WG_ERR_RANGE;
    if (x >= max_x(sim) || y >= max_y(sim))
        return TR_WG_ERR_RANGE;
    mh = max_y(sim);
    *out = (size_t)x * (size_t)mh + (size_t)y;
    if (*out >= (size_t)TR_SPIDER_MAP_BITS)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static int bit_get(const uint8_t *bits, size_t idx)
{
    return (bits[idx / 8u] & (uint8_t)(1u << (idx % 8u))) != 0;
}

static void bit_set(uint8_t *bits, size_t idx)
{
    bits[idx / 8u] = (uint8_t)(bits[idx / 8u] | (uint8_t)(1u << (idx % 8u)));
}

static int map_has(const tr_worldgen_sim_t *sim, const uint8_t *bits, int32_t x,
                   int32_t y, int *has)
{
    size_t idx;
    int rc;

    rc = map_index(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    *has = bit_get(bits, idx);
    return TR_WG_OK;
}

static int map_add(const tr_worldgen_sim_t *sim, uint8_t *bits, int32_t x,
                   int32_t y)
{
    size_t idx;
    int rc;

    rc = map_index(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    bit_set(bits, idx);
    return TR_WG_OK;
}

/* WorldGen.CountedTiles.Add(new Point(x, y), true). Insertion order. */
static int counted_tiles_add(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t n;

    n = sim->counted_tiles.count;
    if (n < 0 || n >= TR_WG_COUNTED_TILES_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->counted_tiles.x[n] = x;
    sim->counted_tiles.y[n] = y;
    sim->counted_tiles.val[n] = 1;
    sim->counted_tiles.count = cs_add(n, 1);
    return TR_WG_OK;
}

static void map_clear(uint8_t *bits, const tr_worldgen_sim_t *sim)
{
    size_t n;

    n = ((size_t)max_x(sim) * (size_t)max_y(sim) + 7u) / 8u;
    if (n > (size_t)TR_SPIDER_MAP_BYTES)
        n = (size_t)TR_SPIDER_MAP_BYTES;
    memset(bits, 0, n);
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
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

static int tile_id_ok(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int write_tile_frame(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                            int16_t fx, int16_t fy)
{
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
    return TR_WG_OK;
}

static int kill_common_clear(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].frame_x = (int16_t)-1;
    w->state[id].frame_y = (int16_t)-1;
    clear_block_paint(w, id);
    w->state[id].bits &= ~TR_STATE_FRAME_NUMBER_MASK;
    return TR_WG_OK;
}

static int tile_frame_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int reset_frame);

static int square_tile_frame_standin(tr_worldgen_sim_t *sim, int32_t i,
                                     int32_t j, int reset_frame)
{
    int rc;

    /* WorldGen.cs 59379-59390 SquareTileFrame order. */
    rc = tile_frame_standin(sim, cs_sub(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, cs_sub(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, cs_sub(i, 1), cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, i, cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, i, j, reset_frame);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, i, cs_add(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, cs_add(i, 1), cs_sub(j, 1), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = tile_frame_standin(sim, cs_add(i, 1), j, 0);
    if (rc != TR_WG_OK)
        return rc;
    return tile_frame_standin(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

/* INTEGRATE: replace with tr_worldgen_kill_tile_basic once TileFrame of
 * 165/185/187/28/21 is owned by worldgen_tile_core.c. WorldGen.cs:46207. */
static int kill_tile_standin(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int32_t type;

    w = sim->world;
    if (x < 0 || y < 0 || x >= max_x(sim) || y >= max_y(sim))
        return TR_WG_OK;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return TR_WG_OK;
    type = (int32_t)w->tile_type[id];
    if (type != TR_TILE_SPIDER_TIGHT && type != TR_TILE_SPIDER_SMALL_PILE
        && type != TR_TILE_SPIDER_POT && type != TR_TILE_SPIDER_LARGE_PILE2
        && type != TR_TILE_SPIDER_CHEST)
        return tr_worldgen_kill_tile_basic(sim, x, y);
    kill_common_clear(w, id);
    w->tile_type[id] = 0;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    return square_tile_frame_standin(sim, x, y, 1);
}

static int get_stalagtite_style(const tr_world_t *w, int32_t x, int32_t y,
                                int32_t *style)
{
    int32_t fx;

    if (!in_array(w, x, y))
        return 0;
    fx = (int32_t)w->state[tr_tile_id(w, x, y)].frame_x / 54;
    switch (fx) {
    case 0:
        *style = 7;
        return 1;
    case 1:
        *style = 0;
        return 1;
    case 4:
        *style = 1;
        return 1;
    case 5:
        *style = 2;
        return 1;
    case 6:
        *style = 3;
        return 1;
    case 7:
        *style = 4;
        return 1;
    case 8:
        *style = 5;
        return 1;
    case 9:
        *style = 6;
        return 1;
    case 10:
        *style = 8;
        return 1;
    case 11:
        *style = 9;
        return 1;
    case 12:
        *style = 10;
        return 1;
    default:
        return 0;
    }
}

static int get_desired_stalagtite_style(const tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t j, int32_t *desired,
                                        int32_t *height, int32_t *y_out)
{
    const tr_world_t *w = sim->world;
    int32_t y = j;
    int32_t fy;
    int32_t host;

    if (!in_array(w, x, y))
        return 0;
    fy = w->state[tr_tile_id(w, x, y)].frame_y;
    *height = 1;
    if (fy == 72) {
        if (!in_array(w, x, y - 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
    } else if (fy == 90) {
        if (!in_array(w, x, y + 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    } else if (fy >= 36) {
        if (fy == 54)
            y = cs_sub(y, 1);
        *height = 2;
        if (!in_array(w, x, cs_add(y, 2)))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, cs_add(y, 2))];
    } else {
        if (fy == 18)
            y = cs_sub(y, 1);
        *height = 2;
        if (!in_array(w, x, cs_sub(y, 1)))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, cs_sub(y, 1))];
    }
    *y_out = y;
    if (host == 1 || tr_worldgen_tbl_moss(host))
        *desired = 0;
    else if (host == 200)
        *desired = 10;
    else if (host == 164)
        *desired = 8;
    else if (host == 163)
        *desired = 9;
    else if (host == 117 || host == 402 || host == 403)
        *desired = 1;
    else if (host == 25 || host == 398 || host == 400)
        *desired = 2;
    else if (host == 203 || host == 399 || host == 401)
        *desired = 3;
    else if (host == 396 || host == 397)
        *desired = 4;
    else if (host == 367)
        *desired = 6;
    else if (host == 368)
        *desired = 5;
    else if (host == 161 || host == 147)
        *desired = 7;
    else
        return 0;
    return 1;
}

/* INTEGRATE: replace with tile_core UpdateStalagtiteStyle. WorldGen.cs:28190. */
static int update_stalagtite_style(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t style;
    int32_t desired;
    int32_t height;
    int32_t y;
    int32_t num;
    int32_t i;
    int rc;

    if (!in_array(w, x, j))
        return 1;
    if (!get_stalagtite_style(w, x, j, &style))
        return 0;
    if (!get_desired_stalagtite_style(sim, x, j, &desired, &height, &y))
        return 0;
    if (style != desired) {
        rc = next_range_or_throw(&sim->gen_rand, 0, 3, SITE_SP_STALAG, &num);
        if (rc != TR_WG_OK)
            return rc < 0 ? rc : 0;
        num = cs_mul(num, 18);
        switch (desired) {
        case 0:
            num = cs_add(num, 54);
            break;
        case 1:
            num = cs_add(num, 216);
            break;
        case 2:
            num = cs_add(num, 270);
            break;
        case 3:
            num = cs_add(num, 324);
            break;
        case 4:
            num = cs_add(num, 378);
            break;
        case 5:
            num = cs_add(num, 432);
            break;
        case 6:
            num = cs_add(num, 486);
            break;
        case 7:
            break;
        case 8:
            num = cs_add(num, 540);
            break;
        case 9:
            num = cs_add(num, 594);
            break;
        case 10:
            num = cs_add(num, 648);
            break;
        default:
            return 0;
        }
        for (i = y; i < cs_add(y, height); i = cs_add(i, 1)) {
            if (!in_array(w, x, i))
                return TR_WG_ERR_RANGE;
            w->state[tr_tile_id(w, x, i)].frame_x = tr_i32_to_i16(num);
        }
    }
    return 1;
}

static int restore_destroy(tr_worldgen_sim_t *sim, int rc)
{
    sim->destroy_object = false;
    return rc;
}

/* INTEGRATE: replace with tile_core CheckTight. WorldGen.cs:28352-28489. */
static int check_tight_standin(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t fy;
    int flag;
    int upd;
    size_t id;
    uint16_t type;
    int rc;
    int solid;

    if (!in_array(w, x, j))
        return TR_WG_OK;
    id = tr_tile_id(w, x, j);
    fy = w->state[id].frame_y;
    if (fy == 72) {
        solid = tr_worldgen_solid_tile(sim, x, cs_sub(num, 1), 0);
        if (solid < 0)
            return solid;
        flag = solid ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            type = w->tile_type[id];
            sim->destroy_object = true;
            rc = kill_tile_standin(sim, x, num);
            if (rc < 0)
                return restore_destroy(sim, rc);
            (void)type;
            return restore_destroy(sim, TR_WG_OK);
        }
        return TR_WG_OK;
    }
    if (fy == 90) {
        solid = tr_worldgen_solid_tile(sim, x, cs_add(num, 1), 0);
        if (solid < 0)
            return solid;
        flag = solid ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            sim->destroy_object = true;
            rc = kill_tile_standin(sim, x, num);
            if (rc < 0)
                return restore_destroy(sim, rc);
            return restore_destroy(sim, TR_WG_OK);
        }
        return TR_WG_OK;
    }
    if (fy >= 36) {
        if (fy == 54)
            num = cs_sub(num, 1);
        solid = tr_worldgen_solid_tile(sim, x, cs_add(num, 2), 0);
        if (solid < 0)
            return solid;
        flag = solid ? 0 : 1;
        if (!in_array(w, x, cs_add(num, 1)) || !in_array(w, x, num))
            return TR_WG_ERR_UNIMPLEMENTED;
        if (w->tile_type[tr_tile_id(w, x, cs_add(num, 1))]
            != w->tile_type[tr_tile_id(w, x, num)])
            flag = 1;
        if (w->state[tr_tile_id(w, x, cs_add(num, 1))].frame_x
            != w->state[tr_tile_id(w, x, num)].frame_x)
            flag = 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag) {
            type = w->tile_type[id];
            sim->destroy_object = true;
            rc = kill_tile_standin(sim, x, num);
            if (rc < 0)
                return restore_destroy(sim, rc);
            if (in_array(w, x, cs_add(num, 1))
                && w->tile_type[tr_tile_id(w, x, cs_add(num, 1))] == type)
                rc = kill_tile_standin(sim, x, cs_add(num, 1));
            if (rc < 0)
                return restore_destroy(sim, rc);
            return restore_destroy(sim, TR_WG_OK);
        }
        return TR_WG_OK;
    }
    if (fy == 18)
        num = cs_sub(num, 1);
    solid = tr_worldgen_solid_tile(sim, x, cs_sub(num, 1), 0);
    if (solid < 0)
        return solid;
    flag = solid ? 0 : 1;
    if (!in_array(w, x, cs_add(num, 1)) || !in_array(w, x, num))
        return TR_WG_ERR_UNIMPLEMENTED;
    if (w->tile_type[tr_tile_id(w, x, cs_add(num, 1))]
        != w->tile_type[tr_tile_id(w, x, num)])
        flag = 1;
    if (w->state[tr_tile_id(w, x, cs_add(num, 1))].frame_x
        != w->state[tr_tile_id(w, x, num)].frame_x)
        flag = 1;
    if (!flag) {
        upd = update_stalagtite_style(sim, x, num);
        if (upd < 0)
            return upd;
        if (!upd)
            flag = 1;
    }
    if (flag) {
        type = w->tile_type[id];
        sim->destroy_object = true;
        rc = kill_tile_standin(sim, x, num);
        if (rc < 0)
            return restore_destroy(sim, rc);
        if (in_array(w, x, cs_add(num, 1))
            && w->tile_type[tr_tile_id(w, x, cs_add(num, 1))] == type)
            rc = kill_tile_standin(sim, x, cs_add(num, 1));
        if (rc < 0)
            return restore_destroy(sim, rc);
        return restore_destroy(sim, TR_WG_OK);
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with Check2x1 owner. WorldGen.cs:32145. */
static int check_2x1_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t y,
                             uint16_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = i;
    int flag = 1;
    int32_t num2;
    int32_t s0;
    int32_t s1;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, num, y))
        return TR_WG_OK;
    num2 = (int32_t)w->state[tr_tile_id(w, num, y)].frame_x / 18;
    num2 %= 2;
    num = cs_sub(num, num2);
    if (!in_array(w, num, y) || !in_array(w, cs_add(num, 1), y))
        return TR_WG_OK;
    if (w->state[tr_tile_id(w, cs_add(num, 1), y)].frame_x
            == (int16_t)cs_add((int32_t)w->state[tr_tile_id(w, num, y)].frame_x,
                               18)
        && w->tile_type[tr_tile_id(w, num, y)] == type
        && w->tile_type[tr_tile_id(w, cs_add(num, 1), y)] == type)
        flag = 0;
    s0 = tr_worldgen_solid_tile_allow_bottom_slope(sim, num, cs_add(y, 1));
    if (s0 < 0)
        return s0;
    s1 = tr_worldgen_solid_tile_allow_bottom_slope(sim, cs_add(num, 1),
                                                   cs_add(y, 1));
    if (s1 < 0)
        return s1;
    if (!s0 || !s1)
        flag = 1;
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    if (w->tile_type[tr_tile_id(w, num, y)] == type)
        rc = kill_tile_standin(sim, num, y);
    else
        rc = TR_WG_OK;
    if (rc < 0)
        return restore_destroy(sim, rc);
    if (in_array(w, cs_add(num, 1), y)
        && w->tile_type[tr_tile_id(w, cs_add(num, 1), y)] == type)
        rc = kill_tile_standin(sim, cs_add(num, 1), y);
    if (rc < 0)
        return restore_destroy(sim, rc);
    return restore_destroy(sim, TR_WG_OK);
}

/* INTEGRATE: replace with CheckPile owner. WorldGen.cs:32061. */
static int check_pile_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int32_t fy;
    int allow;

    if (!in_array(w, i, y))
        return TR_WG_OK;
    id = tr_tile_id(w, i, y);
    fy = w->state[id].frame_y;
    if (fy == 18 || w->tile_type[id] == 649u)
        return check_2x1_standin(sim, i, y, w->tile_type[id]);
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, i, cs_add(y, 1));
    if (allow < 0)
        return allow;
    if (!allow)
        return kill_tile_standin(sim, i, y);
    return TR_WG_OK;
}

/* INTEGRATE: replace with CheckOrb owner. WorldGen.cs:38961. */
static int check_orb_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num;
    int32_t num2;
    int32_t fx;
    int32_t fy;
    int32_t k;
    int32_t l;
    int allow;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    fx = (int32_t)w->state[id].frame_x;
    fy = (int32_t)w->state[id].frame_y;
    num = (fx != 0 && fx != 36) ? cs_sub(i, 1) : i;
    num2 = (fy != 0) ? cs_sub(j, 1) : j;
    for (k = 0; k < 2; k = cs_add(k, 1)) {
        for (l = 0; l < 2; l = cs_add(l, 1)) {
            if (!in_array(w, cs_add(num, k), cs_add(num2, l)))
                return TR_WG_OK;
            id = tr_tile_id(w, cs_add(num, k), cs_add(num2, l));
            if (!nactive_at(w, id) || (int32_t)w->tile_type[id] != type)
                return TR_WG_OK;
        }
        if (type == 12 || type == 639) {
            allow = tr_worldgen_solid_tile_allow_bottom_slope(
                sim, cs_add(num, k), cs_add(num2, 2));
            if (allow < 0)
                return allow;
            if (!allow)
                return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with CheckChest owner. WorldGen.cs:41735. */
static int check_chest_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                               int32_t type)
{
    tr_world_t *w = sim->world;
    int32_t num = 0;
    int32_t num2 = j;
    int32_t k;
    int32_t l;
    int32_t num3;
    size_t id;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    num = cs_add(num, (int32_t)w->state[tr_tile_id(w, i, j)].frame_x / 18);
    num2 = cs_add(num2, cs_mul((int32_t)w->state[tr_tile_id(w, i, j)].frame_y / 18,
                               -1));
    while (num > 1)
        num = cs_sub(num, 2);
    num = cs_mul(num, -1);
    num = cs_add(num, i);
    for (k = num; k < cs_add(num, 2); k = cs_add(k, 1)) {
        for (l = num2; l < cs_add(num2, 2); l = cs_add(l, 1)) {
            if (!in_array(w, k, l))
                return TR_WG_OK;
            id = tr_tile_id(w, k, l);
            num3 = (int32_t)w->state[id].frame_x / 18;
            while (num3 > 1)
                num3 = cs_sub(num3, 2);
            if (!active_at(w, id) || (int32_t)w->tile_type[id] != type
                || num3 != cs_sub(k, num)
                || w->state[id].frame_y
                    != (int16_t)cs_mul(cs_sub(l, num2), 18))
                return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with CheckPot owner. WorldGen.cs:40945. */
static int check_pot_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t type)
{
    tr_world_t *w = sim->world;
    int flag = 0;
    int32_t num = 0;
    int32_t num2 = j;
    int32_t num3;
    int32_t num4 = 0;
    int32_t k;
    int32_t l;
    int32_t num5;
    int solid;
    int rc;

    if (sim->destroy_object)
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_OK;
    num = cs_add(num, (int32_t)w->state[tr_tile_id(w, i, j)].frame_x / 18);
    while (num > 1)
        num = cs_sub(num, 2);
    num = cs_mul(num, -1);
    num = cs_add(num, i);
    num3 = (int32_t)w->state[tr_tile_id(w, i, j)].frame_y / 18;
    while (num3 > 1) {
        num3 = cs_sub(num3, 2);
        num4 = cs_add(num4, 1);
    }
    num2 = cs_sub(num2, num3);
    for (k = num; k < cs_add(num, 2); k = cs_add(k, 1)) {
        for (l = num2; l < cs_add(num2, 2); l = cs_add(l, 1)) {
            if (!in_array(w, k, l))
                return TR_WG_OK;
            num5 = (int32_t)w->state[tr_tile_id(w, k, l)].frame_x / 18;
            while (num5 > 1)
                num5 = cs_sub(num5, 2);
            if (!active_at(w, tr_tile_id(w, k, l))
                || (int32_t)w->tile_type[tr_tile_id(w, k, l)] != type
                || num5 != cs_sub(k, num)
                || w->state[tr_tile_id(w, k, l)].frame_y
                    != (int16_t)cs_add(cs_mul(cs_sub(l, num2), 18),
                                       cs_mul(num4, 36)))
                flag = 1;
        }
        solid = tr_worldgen_solid_tile2(sim, k, cs_add(num2, 2));
        if (solid < 0)
            return solid;
        if (!solid)
            flag = 1;
    }
    if (!flag)
        return TR_WG_OK;
    sim->destroy_object = true;
    for (k = num; k < cs_add(num, 2); k = cs_add(k, 1)) {
        for (l = num2; l < cs_add(num2, 2); l = cs_add(l, 1)) {
            if (in_array(w, k, l)
                && (int32_t)w->tile_type[tr_tile_id(w, k, l)] == type
                && active_at(w, tr_tile_id(w, k, l))) {
                rc = kill_tile_standin(sim, k, l);
                if (rc < 0)
                    return restore_destroy(sim, rc);
            }
        }
    }
    return restore_destroy(sim, TR_WG_OK);
}

static int tile_frame_standin(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int reset_frame)
{
    tr_world_t *w;
    size_t id;
    int32_t num;
    int rc;

    w = sim->world;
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
        clear_block_paint(w, id);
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
    num = (int32_t)w->tile_type[id];
    if (tr_worldgen_tbl_frame_important(num)) {
        switch (num) {
        case TR_TILE_SPIDER_TIGHT:
            return check_tight_standin(sim, i, j);
        case TR_TILE_SPIDER_LARGE_PILE2:
            return tr_worldgen_check_3x2(sim, i, j, num);
        case TR_TILE_SPIDER_SMALL_PILE:
            return check_pile_standin(sim, i, j);
        case TR_TILE_SPIDER_POT:
            return check_pot_standin(sim, i, j, num);
        case 12:
        case 31:
        case 639:
            return check_orb_standin(sim, i, j, num);
        case TR_TILE_SPIDER_CHEST:
        case 467:
            return check_chest_standin(sim, i, j, num);
        default:
            /* INTEGRATE: tile_core TileFrame switch for remaining
             * frame-important types. Valid objects Check* as no-ops. */
            (void)reset_frame;
            return TR_WG_OK;
        }
    }
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_ERR_UNIMPLEMENTED) {
        /* INTEGRATE: add this type to is_supported_frame_center in
         * worldgen_tile_core.c. Neighbor SquareTileFrame of PlaceTile 187
         * visits silt 123 and other cave solids. reset_frame is false on
         * neighbors; C# merge with 187 drops to empty so frames stay. */
        if (reset_frame)
            (void)tr_rng_next_range(&sim->gen_rand, 0, 3, SITE_SP_STALAG);
        return TR_WG_OK;
    }
    return rc;
}

/* INTEGRATE: replace with tr_worldgen_place_tight spiders:true.
 * WorldGen.cs:27943-27976. */
static int place_tight_spiders(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t prefer;
    int32_t variation;
    int32_t num;
    int solid;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_OK;
    if (liquid_type_at(w, tr_tile_id(w, x, y)) == TR_LIQUID_SHIMMER)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_SP_TIGHT_SMALL, &prefer);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_SP_TIGHT_VAR, &variation);
    if (rc != TR_WG_OK)
        return rc;
    (void)prefer;
    if (variation < 0)
        variation = 0;
    if (variation > 2)
        variation = 2;
    if (!in_array(w, x, cs_sub(y, 1)) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_OK;
    solid = tr_worldgen_solid_tile(sim, x, cs_sub(y, 1), 0);
    if (solid < 0)
        return solid;
    if (solid && !active_at(w, tr_tile_id(w, x, y))
        && !active_at(w, tr_tile_id(w, x, cs_add(y, 1)))) {
        num = cs_add(108, cs_mul(variation, 18));
        rc = write_tile_frame(w, x, y, (uint16_t)TR_TILE_SPIDER_TIGHT,
                              tr_i32_to_i16(num), 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = write_tile_frame(w, x, cs_add(y, 1),
                              (uint16_t)TR_TILE_SPIDER_TIGHT,
                              tr_i32_to_i16(num), 18);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (in_array(w, x, y) && w->tile_type[tr_tile_id(w, x, y)] == 165u
        && active_at(w, tr_tile_id(w, x, y)))
        return check_tight_standin(sim, x, y);
    return TR_WG_OK;
}

/* INTEGRATE: replace with tr_worldgen_place_pot. WorldGen.cs:38872-38912. */
static int place_pot(tr_worldgen_sim_t *sim, int32_t x, int32_t y, uint16_t type,
                     int32_t style)
{
    tr_world_t *w;
    int flag;
    int32_t i;
    int32_t num;
    int32_t k;
    int32_t l;
    int rc;

    w = sim->world;
    flag = 1;
    if (sim->identity.remix && (double)x > (double)max_x(sim) * 0.48
        && (double)x < (double)max_x(sim) * 0.52
        && y > cs_sub(max_y(sim), 220))
        flag = 0;
    for (i = x; i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;
        size_t below;
        int solid;

        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            if (!in_array(w, i, j))
                return TR_WG_OK;
            if (active_at(w, tr_tile_id(w, i, j)))
                flag = 0;
        }
        if (!in_array(w, i, cs_add(y, 1)))
            return TR_WG_OK;
        below = tr_tile_id(w, i, cs_add(y, 1));
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[below]);
        if (solid < 0)
            solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[below]);
        if (!nactive_at(w, below) || half_at(w, below) || slope_at(w, below) != 0
            || !solid)
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_SP_POT_FRAME, &num);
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
            if (!in_array(w, tx, ty))
                return TR_WG_OK;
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

/* INTEGRATE: replace with tr_worldgen_place_small_pile. WorldGen.cs:32013. */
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

    w = sim->world;
    if (!in_array(w, i, j) || !in_array(w, cs_add(i, 1), j)
        || !in_array(w, i, cs_add(j, 1))
        || !in_array(w, cs_add(i, 1), cs_add(j, 1)))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_tile_lava(w, id))
        return TR_WG_OK;
    frame_y = tr_i32_to_i16(cs_mul(y_style, 18));
    frame_x = tr_i32_to_i16(cs_mul(x_style, 18));
    if (y_style == 1) {
        int flag = 0;

        frame_x = tr_i32_to_i16(cs_mul(x_style, 36));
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

static int resets_half_brick_placement_attempt(int32_t num)
{
    switch (num) {
    case 2:
    case 23:
    case 60:
    case 70:
    case 109:
    case 179:
    case 180:
    case 181:
    case 182:
    case 183:
    case 199:
    case 381:
    case 477:
    case 492:
    case 512:
    case 513:
    case 514:
    case 515:
    case 516:
    case 517:
    case 534:
    case 535:
    case 536:
    case 537:
    case 539:
    case 540:
    case 625:
    case 626:
    case 627:
    case 628:
    case 633:
    case 661:
    case 662:
        return 0;
    default:
        return 1;
    }
}

static void reset_half_brick_placement_attempt(tr_world_t *w, size_t id,
                                               int32_t num)
{
    if (!resets_half_brick_placement_attempt(num))
        return;
    if (active_at(w, id)
        && tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return;
    set_half(w, id, 0);
    w->state[id].frame_y = 0;
    w->state[id].frame_x = 0;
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
    int rc;

    if (x < 5 || x > cs_sub(max_x(sim), 5) || y < 5
        || y > cs_sub(max_y(sim), 5))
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
    num2 = (int16_t)cs_mul(54, style);
    rc = write_tile_frame(w, cs_sub(x, 1), cs_sub(y, 1),
                          (uint16_t)TR_TILE_SPIDER_LARGE_PILE2, num2, 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = write_tile_frame(w, x, cs_sub(y, 1),
                          (uint16_t)TR_TILE_SPIDER_LARGE_PILE2,
                          (int16_t)cs_add((int32_t)num2, 18), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = write_tile_frame(w, cs_add(x, 1), cs_sub(y, 1),
                          (uint16_t)TR_TILE_SPIDER_LARGE_PILE2,
                          (int16_t)cs_add((int32_t)num2, 36), 0);
    if (rc != TR_WG_OK)
        return rc;
    rc = write_tile_frame(w, cs_sub(x, 1), y,
                          (uint16_t)TR_TILE_SPIDER_LARGE_PILE2, num2, 18);
    if (rc != TR_WG_OK)
        return rc;
    rc = write_tile_frame(w, x, y, (uint16_t)TR_TILE_SPIDER_LARGE_PILE2,
                          (int16_t)cs_add((int32_t)num2, 18), 18);
    if (rc != TR_WG_OK)
        return rc;
    return write_tile_frame(w, cs_add(x, 1), y,
                            (uint16_t)TR_TILE_SPIDER_LARGE_PILE2,
                            (int16_t)cs_add((int32_t)num2, 36), 18);
}

/* INTEGRATE: replace with tr_worldgen_place_tile type 187 once TileFrame of
 * 187 is in is_supported_frame_center. WorldGen.cs:43377-43385, 43617-43622. */
static int place_tile_187(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t style)
{
    tr_world_t *w;
    size_t id;
    int32_t num = TR_TILE_SPIDER_LARGE_PILE2;
    int solid_num;
    int rc;

    w = sim->world;
    if (sim->gen && in_array(w, i, j) && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    if (!in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    solid_num = tr_worldgen_tile_solid(sim, num);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(num);
    if (!(0 || !active_at(w, id) || !solid_num))
        return TR_WG_OK;
    reset_half_brick_placement_attempt(w, id, num);
    rc = place_3x2_187(sim, i, j, style);
    if (rc != TR_WG_OK)
        return rc;
    rc = square_tile_frame_standin(sim, i, j, 1);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, tr_tile_id(w, i, j))) {
        rc = square_tile_frame_standin(sim, i, j, 1);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int decorate_spider_cell(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int solid;
    int32_t draw;
    int placed;
    int rc;

    tr_wg_rng_scope("SpiderDecorate");
    w = sim->world;
    id = tr_tile_id(w, x, y);
    if (active_at(w, id))
        return TR_WG_OK;
    w->liquid[id].amount = 0;
    tile_set_lava(w, id, 0);
    solid = tr_worldgen_solid_tile(sim, x, cs_add(y, 1), 0);
    if (solid < 0)
        return solid;
    if (solid) {
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_SP_CHEST_POT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0) {
            rc = next_max_or_throw(&sim->gen_rand, 15, SITE_SP_CHEST_OR_POT,
                                   &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                if (sim->chests == NULL)
                    return TR_WG_ERR_INVAL;
                placed = 0;
                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, x, y, TR_SPIDER_WEB_CONTAIN, 1,
                    TR_SPIDER_WEB_CHEST_STYLE, 0, 0, &placed);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                rc = next_range_or_throw(&sim->gen_rand, 19, 21,
                                         SITE_SP_POT_STYLE, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                rc = place_pot(sim, x, y, (uint16_t)TR_TILE_SPIDER_POT, draw);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    if (active_at(w, id))
        return TR_WG_OK;
    /* WorldGen.cs 406-418:
     * if (SolidTile(x, y-1) && Next(3)==0) PlaceTight;
     * else if (SolidTile(x, y+1)) PlaceTile 187 then maybe small piles.
     * Next(3) is only drawn when the ceiling is solid. A failed PlaceTight
     * roll still takes the else-if floor path. */
    solid = tr_worldgen_solid_tile(sim, x, cs_sub(y, 1), 0);
    if (solid < 0)
        return solid;
    if (solid) {
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_SP_CHEST_POT, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            return place_tight_spiders(sim, x, y);
    }
    solid = tr_worldgen_solid_tile(sim, x, cs_add(y, 1), 0);
    if (solid < 0)
        return solid;
    if (!solid)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 5, SITE_SP_187_STYLE, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_tile_187(sim, x, y, cs_add(9, draw));
    if (rc != TR_WG_OK)
        return rc;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_SP_PILE_CHANCE, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw != 0)
        return TR_WG_OK;
    if (!active_at(w, id)) {
        rc = next_max_or_throw(&sim->gen_rand, 4, SITE_SP_PILE_X1, &draw);
        if (rc != TR_WG_OK)
            return rc;
        rc = place_small_pile(sim, x, y, cs_add(34, draw), 1,
                              (uint16_t)TR_TILE_SPIDER_SMALL_PILE);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (!active_at(w, id)) {
        rc = next_max_or_throw(&sim->gen_rand, 6, SITE_SP_PILE_X0, &draw);
        if (rc != TR_WG_OK)
            return rc;
        rc = place_small_pile(sim, x, y, cs_add(48, draw), 0,
                              (uint16_t)TR_TILE_SPIDER_SMALL_PILE);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 4943-4954 countTiles, 4956-5018 nextCount. */
int tr_worldgen_count_tiles(tr_worldgen_sim_t *sim,
                            tr_worldgen_spider_caves_workspace_t *ws, int32_t x,
                            int32_t y, int jungle, int lava_ok, int32_t *count)
{
    const tr_world_t *w;
    int32_t sp;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL || count == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    /* WorldGen.cs 4945-4951: reset leftover scalars and CountedTiles. */
    sim->num_tile_count = 0;
    sim->shroom_count = 0;
    sim->lava_count = 0;
    sim->ice_count = 0;
    sim->sand_count = 0;
    sim->rock_count = 0;
    sim->counted_tiles.count = 0;
    map_clear(ws->counted, sim);
    sp = 0;
    if (sp >= TR_SPIDER_COUNT_STACK)
        return TR_WG_ERR_OVERFLOW;
    ws->count_sx[sp] = x;
    ws->count_sy[sp] = y;
    sp = 1;
    while (sp > 0) {
        int32_t cx;
        int32_t cy;
        size_t id;
        int solid;

        sp = cs_sub(sp, 1);
        cx = ws->count_sx[sp];
        cy = ws->count_sy[sp];
        if (sim->num_tile_count >= sim->max_tile_count)
            continue;
        if (cx <= 1 || cx >= cs_sub(max_x(sim), 1) || cy <= 1
            || cy >= cs_sub(max_y(sim), 1)) {
            sim->num_tile_count = sim->max_tile_count;
            continue;
        }
        {
            int seen = 0;

            rc = map_has(sim, ws->counted, cx, cy, &seen);
            if (rc != TR_WG_OK)
                return rc;
            if (seen)
                continue;
        }
        if (!in_array(w, cx, cy))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, cx, cy);
        if (w->wall_type[id] == (uint16_t)TR_WALL_SPIDER_LAVA) {
            sim->num_tile_count = sim->max_tile_count;
            continue;
        }
        if (liquid_type_at(w, id) == TR_LIQUID_SHIMMER
            && w->liquid[id].amount > 0) {
            sim->num_tile_count = sim->max_tile_count;
            continue;
        }
        if (!jungle) {
            if (w->wall_type[id] != 0) {
                sim->num_tile_count = sim->max_tile_count;
                continue;
            }
            if (tr_worldgen_tile_lava(w, id) && w->liquid[id].amount > 0) {
                sim->lava_count = cs_add(sim->lava_count, 1);
                if (!lava_ok) {
                    sim->num_tile_count = sim->max_tile_count;
                    continue;
                }
            }
        }
        if (active_at(w, id)) {
            if (w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_SHROOM)
                sim->shroom_count = cs_add(sim->shroom_count, 1);
            if (w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_STONE)
                sim->rock_count = cs_add(sim->rock_count, 1);
            if (w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_SNOW
                || w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_ICE)
                sim->ice_count = cs_add(sim->ice_count, 1);
            if (w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_SAND
                || w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_SANDSTONE
                || w->tile_type[id] == (uint16_t)TR_TILE_SPIDER_HARD_SAND)
                sim->sand_count = cs_add(sim->sand_count, 1);
        }
        solid = tr_worldgen_solid_tile(sim, cx, cy, 0);
        if (solid < 0)
            return solid;
        if (!solid) {
            rc = map_add(sim, ws->counted, cx, cy);
            if (rc != TR_WG_OK)
                return rc;
            rc = counted_tiles_add(sim, cx, cy);
            if (rc != TR_WG_OK)
                return rc;
            sim->num_tile_count = cs_add(sim->num_tile_count, 1);
            if (sp + 4 > TR_SPIDER_COUNT_STACK)
                return TR_WG_ERR_OVERFLOW;
            /* Push reverse of WorldGen.cs 5013-5016 so LIFO is left, right,
             * up, down. */
            ws->count_sx[sp] = cx;
            ws->count_sy[sp] = cs_add(cy, 1);
            sp = cs_add(sp, 1);
            ws->count_sx[sp] = cx;
            ws->count_sy[sp] = cs_sub(cy, 1);
            sp = cs_add(sp, 1);
            ws->count_sx[sp] = cs_add(cx, 1);
            ws->count_sy[sp] = cy;
            sp = cs_add(sp, 1);
            ws->count_sx[sp] = cs_sub(cx, 1);
            ws->count_sy[sp] = cy;
            sp = cs_add(sp, 1);
        }
    }
    *count = sim->num_tile_count;
    return TR_WG_OK;
}

/* WorldGen.cs 362-438 Spread.Spider. */
int tr_worldgen_spread_spider(tr_worldgen_sim_t *sim,
                              tr_worldgen_spider_caves_workspace_t *ws,
                              int32_t x, int32_t y)
{
    tr_world_t *w;
    int32_t list_n;
    int32_t list2_n;
    int32_t head;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;
    tr_wg_rng_scope("Spread.Spider");
    w = sim->world;
    map_clear(ws->vis, sim);
    list2_n = 1;
    ws->list2_x[0] = x;
    ws->list2_y[0] = y;
    while (list2_n > 0) {
        int32_t i;

        if (list2_n > TR_SPIDER_BFS_QCAP)
            return TR_WG_ERR_OVERFLOW;
        for (i = 0; i < list2_n; i = cs_add(i, 1)) {
            ws->list_x[i] = ws->list2_x[i];
            ws->list_y[i] = ws->list2_y[i];
        }
        list_n = list2_n;
        list2_n = 0;
        head = 0;
        while (head < list_n) {
            int32_t px;
            int32_t py;
            size_t id;
            int solid;
            int32_t nx[4];
            int32_t ny[4];
            int k;

            px = ws->list_x[head];
            py = ws->list_y[head];
            head = cs_add(head, 1);
            if (!tr_worldgen_in_world_sim(sim, px, py, 1))
                continue;
            rc = map_add(sim, ws->vis, px, py);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_ok(w, px, py, &id);
            if (rc != TR_WG_OK)
                return rc;
            solid = tr_worldgen_solid_tile(sim, px, py, 0);
            if (solid < 0)
                return solid;
            if (solid || w->wall_type[id] != 0) {
                if (active_at(w, id) && w->wall_type[id] == 0)
                    w->wall_type[id] = (uint16_t)TR_SPIDER_WALL;
                continue;
            }
            w->wall_type[id] = (uint16_t)TR_SPIDER_WALL;
            rc = tr_worldgen_square_wall_frame(sim, px, py, true);
            if (rc != TR_WG_OK)
                return rc;
            rc = decorate_spider_cell(sim, px, py);
            if (rc != TR_WG_OK)
                return rc;
            nx[0] = cs_sub(px, 1);
            ny[0] = py;
            nx[1] = cs_add(px, 1);
            ny[1] = py;
            nx[2] = px;
            ny[2] = cs_sub(py, 1);
            nx[3] = px;
            ny[3] = cs_add(py, 1);
            for (k = 0; k < 4; k = cs_add(k, 1)) {
                {
                    int seen = 0;

                    rc = map_has(sim, ws->vis, nx[k], ny[k], &seen);
                    if (rc == TR_WG_ERR_RANGE) {
                        seen = 0;
                        rc = TR_WG_OK;
                    }
                    if (rc != TR_WG_OK)
                        return rc;
                    if (seen)
                        continue;
                }
                if (list2_n >= TR_SPIDER_BFS_QCAP)
                    return TR_WG_ERR_OVERFLOW;
                ws->list2_x[list2_n] = nx[k];
                ws->list2_y[list2_n] = ny[k];
                list2_n = cs_add(list2_n, 1);
            }
        }
    }
    return TR_WG_OK;
}
