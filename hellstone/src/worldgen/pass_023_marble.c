#include "terraria/worldgen_pass_023_marble.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_P23_SCALE = 3,
    TR_P23_SLAB_W = 56,
    TR_P23_SLAB_H = 26,
    TR_P23_COUNT_MIN = 4,
    TR_P23_COUNT_MAX = 8,
    TR_P23_BEACH_DISTANCE = 380,
    TR_P23_STRUCT_PAD = 8,
    TR_P23_BIOME_SCAN = 50,
    TR_P23_TILE_MARBLE = 367,
    TR_P23_TILE_GRANITE = 368,
    TR_P23_TILE_SNOW = 147,
    TR_P23_TILE_ICE = 161,
    TR_P23_TILE_THIN_ICE = 162,
    TR_P23_TILE_MUSHROOM = 70,
    TR_P23_TILE_MUSHROOM_VINE = 72,
    TR_P23_TILE_SANDSTONE = 396,
    TR_P23_TILE_HARDENED_SAND = 397,
    TR_P23_WALL_MARBLE = 178,
    TR_P23_WALL_GRANITE = 180,
    TR_P23_WALL_SANDSTONE = 187,
    TR_P23_WALL_HARDENED_SAND = 216,
    TR_P23_RETRY_MUL = 10,
    SITE_P23_COUNT = 2300,
    SITE_P23_RECT_X = 2301,
    SITE_P23_RECT_Y = 2302,
    SITE_P23_CENTER_X = 2303,
    SITE_P23_WIDTH = 2304,
    SITE_P23_HEIGHT = 2305,
    SITE_P23_DEPTH = 2306,
    SITE_P23_SLAB_COIN = 2307,
    SITE_P23_EDGE = 2308,
    SITE_P23_WARP_A = 2309,
    SITE_P23_WARP_B = 2310,
    SITE_P23_WARP_C = 2311,
    SITE_P23_COL_SKIP = 2312,
    SITE_P23_COL_LO = 2313,
    SITE_P23_COL_HI = 2314,
    SITE_P23_TIGHT_CHANCE = 2315,
    SITE_P23_TIGHT_SMALL = 2316,
    SITE_P23_TIGHT_VAR = 2317,
    SITE_P23_TIGHT_STYLE = 2318
};

enum {
    SLAB_EMPTY = 0,
    SLAB_SOLID = 1,
    SLAB_HALF = 2,
    SLAB_BR = 3,
    SLAB_BL = 4,
    SLAB_TR = 5,
    SLAB_TL = 6
};

typedef struct {
    uint8_t state;
    uint8_t has_wall;
} tr_p23_slab_t;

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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int uncaught(int rc)
{
    if (rc == TR_WG_OK)
        return TR_WG_OK;
    if (rc < 0)
        return rc;
    return TR_WG_ERR_RANGE;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int scale_count_value(int32_t max_x, int32_t max_y, int32_t value,
                             int32_t *out)
{
    int32_t area;
    double scaled;

    area = cs_mul(max_x, max_y);
    scaled = (double)area / 5040000.0 * (double)value;
    return conv_i32(scaled, out);
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P23_TILE_MARBLE
        || sim->tile_solid_top_len <= TR_P23_TILE_MARBLE)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_structures(const tr_worldgen_sim_t *sim)
{
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int add_structure(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                         int32_t padding)
{
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count >= sim->structure_cap)
        return TR_WG_ERR_OVERFLOW;
    area.x = cs_sub(area.x, padding);
    area.y = cs_sub(area.y, padding);
    area.width = cs_add(area.width, cs_mul(padding, 2));
    area.height = cs_add(area.height, cs_mul(padding, 2));
    sim->structures[sim->structure_count] = area;
    sim->structure_count = cs_add(sim->structure_count, 1);
    return TR_WG_OK;
}

static int biome_tile_blocked(int32_t type)
{
    return type == TR_P23_TILE_GRANITE || type == TR_P23_TILE_MARBLE
        || type == TR_P23_TILE_SNOW || type == TR_P23_TILE_ICE
        || type == TR_P23_TILE_THIN_ICE || type == TR_P23_TILE_MUSHROOM
        || type == TR_P23_TILE_MUSHROOM_VINE || type == TR_P23_TILE_SANDSTONE
        || type == TR_P23_TILE_HARDENED_SAND;
}

static int biome_wall_blocked(uint16_t wall)
{
    return wall == (uint16_t)TR_P23_WALL_SANDSTONE
        || wall == (uint16_t)TR_P23_WALL_HARDENED_SAND;
}

static int biome_tile_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int *blocked)
{
    const tr_world_t *w;
    int32_t i;
    int32_t x1;
    int32_t y1;
    int rc;

    w = sim->world;
    *blocked = 0;
    x1 = cs_add(x, TR_P23_BIOME_SCAN);
    y1 = cs_add(y, TR_P23_BIOME_SCAN);
    for (i = cs_sub(x, TR_P23_BIOME_SCAN); i <= x1; i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, TR_P23_BIOME_SCAN); j <= y1; j = cs_add(j, 1)) {
            size_t id;
            int32_t type;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            rc = tile_id_at(w, i, j, &id);
            if (rc != TR_WG_OK)
                return rc;
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                type = (int32_t)w->tile_type[id];
                if (biome_tile_blocked(type)) {
                    *blocked = 1;
                    return TR_WG_OK;
                }
            }
            if (biome_wall_blocked(w->wall_type[id])) {
                *blocked = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

static int is_group_solid(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          int32_t scale, int *out)
{
    int32_t num;
    int32_t i;

    num = 0;
    for (i = 0; i < scale; i = cs_add(i, 1)) {
        int32_t j;

        for (j = 0; j < scale; j = cs_add(j, 1)) {
            int sloped;

            sloped = tr_worldgen_solid_or_sloped_tile(sim, cs_add(x, i),
                                                      cs_add(y, j));
            if (sloped < 0)
                return TR_WG_ERR_RANGE;
            if (sloped)
                num = cs_add(num, 1);
        }
    }
    *out = num > (scale / 4) * 3;
    return TR_WG_OK;
}

static int slab_is_solid(uint8_t state)
{
    return state != (uint8_t)SLAB_EMPTY;
}

static int slab_filled(uint8_t state, int32_t x, int32_t y, int32_t scale)
{
    switch (state) {
    case SLAB_EMPTY:
        return 0;
    case SLAB_SOLID:
        return 1;
    case SLAB_HALF:
        return y >= scale / 2;
    case SLAB_BR:
        return x >= cs_sub(scale, y);
    case SLAB_BL:
        return x < y;
    case SLAB_TR:
        return x > y;
    case SLAB_TL:
        return x < cs_sub(scale, y);
    default:
        return 1;
    }
}

static void smooth_slope_slab(tr_p23_slab_t slabs[TR_P23_SLAB_W][TR_P23_SLAB_H],
                              int32_t x, int32_t y)
{
    tr_p23_slab_t slab;
    int packed;

    slab = slabs[x][y];
    if (!slab_is_solid(slab.state))
        return;
    packed = ((slab_is_solid(slabs[x][y - 1].state) ? 1 : 0) << 3)
        | ((slab_is_solid(slabs[x][y + 1].state) ? 1 : 0) << 2)
        | ((slab_is_solid(slabs[x - 1][y].state) ? 1 : 0) << 1)
        | (slab_is_solid(slabs[x + 1][y].state) ? 1 : 0);
    switch (packed) {
    case 10:
        slabs[x][y].state = (uint8_t)SLAB_TL;
        break;
    case 9:
        slabs[x][y].state = (uint8_t)SLAB_TR;
        break;
    case 6:
        slabs[x][y].state = (uint8_t)SLAB_BL;
        break;
    case 5:
        slabs[x][y].state = (uint8_t)SLAB_BR;
        break;
    case 4:
        slabs[x][y].state = (uint8_t)SLAB_HALF;
        break;
    default:
        slabs[x][y].state = (uint8_t)SLAB_SOLID;
        break;
    }
}

static int clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int liquid_type_at(const tr_world_t *w, size_t id)
{
    return (int)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void write_tile_frame(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                             int16_t fx, int16_t fy)
{
    size_t id;

    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_x = fx;
    w->state[id].frame_y = fy;
}

static int get_stalagtite_style(const tr_world_t *w, int32_t x, int32_t y,
                                int32_t *style)
{
    int32_t fx;
    int32_t bucket;

    fx = (int32_t)w->state[tr_tile_id(w, x, y)].frame_x;
    bucket = fx / 54;
    switch (bucket) {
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

    fy = (int32_t)w->state[tr_tile_id(w, x, y)].frame_y;
    *height = 1;
    if (fy == 72) {
        if (!tr_worldgen_tile_in_array(w, x, y - 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
    } else if (fy == 90) {
        if (!tr_worldgen_tile_in_array(w, x, y + 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    } else if (fy >= 36) {
        if (fy == 54)
            y--;
        *height = 2;
        if (!tr_worldgen_tile_in_array(w, x, y + 2))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 2)];
    } else {
        if (fy == 18)
            y--;
        *height = 2;
        if (!tr_worldgen_tile_in_array(w, x, y - 1))
            return 0;
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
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

static int update_stalagtite_style(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t style;
    int32_t desired;
    int32_t height;
    int32_t y;
    int32_t num;
    int32_t i;
    int32_t draw;
    int rc;

    if (!tr_worldgen_tile_in_array(w, x, j))
        return 1;
    if (!get_stalagtite_style(w, x, j, &style))
        return 0;
    if (!get_desired_stalagtite_style(sim, x, j, &desired, &height, &y))
        return 0;
    if (style != desired) {
        rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P23_TIGHT_STYLE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num = draw * 18;
        switch (desired) {
        case 0:
            num += 54;
            break;
        case 1:
            num += 216;
            break;
        case 2:
            num += 270;
            break;
        case 3:
            num += 324;
            break;
        case 4:
            num += 378;
            break;
        case 5:
            num += 432;
            break;
        case 6:
            num += 486;
            break;
        case 7:
            break;
        case 8:
            num += 540;
            break;
        case 9:
            num += 594;
            break;
        case 10:
            num += 648;
            break;
        default:
            return 0;
        }
        for (i = y; i < y + height; i = cs_add(i, 1)) {
            if (!tr_worldgen_tile_in_array(w, x, i))
                return TR_WG_ERR_RANGE;
            w->state[tr_tile_id(w, x, i)].frame_x = (int16_t)num;
        }
    }
    return 1;
}

static int check_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t fy;
    int flag;
    int upd;
    size_t id;

    if (!tr_worldgen_tile_in_array(w, x, j))
        return TR_WG_OK;
    id = tr_tile_id(w, x, j);
    fy = (int32_t)w->state[id].frame_y;
    if (fy == 72) {
        flag = tr_worldgen_solid_tile(sim, x, num - 1, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag)
            return TR_WG_ERR_UNIMPLEMENTED;
        return TR_WG_OK;
    }
    if (fy == 90) {
        flag = tr_worldgen_solid_tile(sim, x, num + 1, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag)
            return TR_WG_ERR_UNIMPLEMENTED;
        return TR_WG_OK;
    }
    if (fy >= 36) {
        if (fy == 54)
            num--;
        flag = tr_worldgen_solid_tile(sim, x, num + 2, 0);
        if (flag < 0)
            return flag;
        flag = flag ? 0 : 1;
        if (!tr_worldgen_tile_in_array(w, x, num + 1)
            || !tr_worldgen_tile_in_array(w, x, num))
            return TR_WG_ERR_UNIMPLEMENTED;
        if (w->tile_type[tr_tile_id(w, x, num + 1)]
            != w->tile_type[tr_tile_id(w, x, num)])
            flag = 1;
        if (w->state[tr_tile_id(w, x, num + 1)].frame_x
            != w->state[tr_tile_id(w, x, num)].frame_x)
            flag = 1;
        if (!flag) {
            upd = update_stalagtite_style(sim, x, num);
            if (upd < 0)
                return upd;
            if (!upd)
                flag = 1;
        }
        if (flag)
            return TR_WG_ERR_UNIMPLEMENTED;
        return TR_WG_OK;
    }
    if (fy == 18)
        num--;
    flag = tr_worldgen_solid_tile(sim, x, num - 1, 0);
    if (flag < 0)
        return flag;
    flag = flag ? 0 : 1;
    if (!tr_worldgen_tile_in_array(w, x, num + 1)
        || !tr_worldgen_tile_in_array(w, x, num))
        return TR_WG_ERR_UNIMPLEMENTED;
    if (w->tile_type[tr_tile_id(w, x, num + 1)]
        != w->tile_type[tr_tile_id(w, x, num)])
        flag = 1;
    if (w->state[tr_tile_id(w, x, num + 1)].frame_x
        != w->state[tr_tile_id(w, x, num)].frame_x)
        flag = 1;
    if (!flag) {
        upd = update_stalagtite_style(sim, x, num);
        if (upd < 0)
            return upd;
        if (!upd)
            flag = 1;
    }
    if (flag)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int place_unchecked_stalactite(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y, int prefer_small,
                                      int32_t variation)
{
    tr_world_t *w = sim->world;
    int32_t host;
    int32_t num;
    int solid;
    int active_here;
    int active_below;
    int active_above;

    variation = clamp_i32(variation, 0, 2);
    if (!tr_worldgen_tile_in_array(w, x, y)
        || !tr_worldgen_tile_in_array(w, x, y - 1)
        || !tr_worldgen_tile_in_array(w, x, y + 1))
        return TR_WG_ERR_RANGE;
    solid = tr_worldgen_solid_tile(sim, x, y - 1, 0);
    if (solid < 0)
        return solid;
    active_here = active_at(w, tr_tile_id(w, x, y));
    active_below = active_at(w, tr_tile_id(w, x, y + 1));
    if (solid && !active_here && !active_below) {
        host = (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)];
        if (host == 147 || host == 161 || host == 163 || host == 164
            || host == 200) {
            num = variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 1 || tr_worldgen_tbl_moss(host) || host == 117
            || host == 25 || host == 203) {
            num = 54 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 225) {
            num = 162 + variation * 18;
            write_tile_frame(w, x, y, 165, (int16_t)num, 72);
        }
        if (host == 396 || host == 397) {
            num = 378 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 368) {
            num = 432 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        if (host == 367) {
            num = 486 + variation * 18;
            if (prefer_small)
                write_tile_frame(w, x, y, 165, (int16_t)num, 72);
            else {
                write_tile_frame(w, x, y, 165, (int16_t)num, 0);
                write_tile_frame(w, x, y + 1, 165, (int16_t)num, 18);
            }
        }
        return TR_WG_OK;
    }
    solid = tr_worldgen_solid_tile(sim, x, y + 1, 0);
    if (solid < 0)
        return solid;
    active_above = active_at(w, tr_tile_id(w, x, y - 1));
    if (!solid || active_here || active_above)
        return TR_WG_OK;
    host = (int32_t)w->tile_type[tr_tile_id(w, x, y + 1)];
    if (host == 1 || tr_worldgen_tbl_moss(host)
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 117
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 25
        || (int32_t)w->tile_type[tr_tile_id(w, x, y - 1)] == 203) {
        num = 54 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 225) {
        num = 162 + variation * 18;
        write_tile_frame(w, x, y, 165, (int16_t)num, 90);
    }
    if (host == 396 || host == 397) {
        num = 378 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 368) {
        num = 432 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    if (host == 367) {
        num = 486 + variation * 18;
        if (prefer_small)
            write_tile_frame(w, x, y, 165, (int16_t)num, 90);
        else {
            write_tile_frame(w, x, y - 1, 165, (int16_t)num, 36);
            write_tile_frame(w, x, y, 165, (int16_t)num, 54);
        }
    }
    return TR_WG_OK;
}

static int place_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w;
    size_t id;
    int prefer;
    int32_t variation;
    int32_t draw;
    int rc;

    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, x, y)
        || !tr_worldgen_tile_in_array(w, x, y - 1)
        || !tr_worldgen_tile_in_array(w, x, y + 1))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (liquid_type_at(w, id) == TR_LIQUID_SHIMMER)
        return TR_WG_OK;
    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P23_TIGHT_SMALL, &draw);
    if (rc != TR_WG_OK)
        return rc;
    prefer = draw == 0;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_P23_TIGHT_VAR, &variation);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_unchecked_stalactite(sim, x, y, prefer, variation);
    if (rc != TR_WG_OK)
        return rc;
    if (w->tile_type[tr_tile_id(w, x, y)] == 165u)
        return check_tight(sim, x, y);
    return TR_WG_OK;
}

static int place_slab(tr_worldgen_sim_t *sim, tr_p23_slab_t slab, int32_t origin_x,
                      int32_t origin_y, int32_t scale)
{
    tr_world_t *w;
    uint16_t num;
    uint16_t wall;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;
    int rc;

    w = sim->world;
    num = (uint16_t)TR_P23_TILE_MARBLE;
    wall = (uint16_t)TR_P23_WALL_MARBLE;
    /* WorldGen.cs MarbleBiome.PlaceSlab 78-80: drunk swaps marble for granite. */
    if (sim->identity.drunk) {
        num = (uint16_t)TR_P23_TILE_GRANITE;
        wall = (uint16_t)TR_P23_WALL_GRANITE;
    }
    num2 = -1;
    num3 = cs_add(scale, 1);
    num4 = 0;
    num5 = scale;
    for (i = num2; i < num3; i = cs_add(i, 1)) {
        int32_t j;
        int32_t draw;

        if (i == num2 || i == cs_sub(num3, 1)) {
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P23_COL_SKIP, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                continue;
        }
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P23_COL_LO, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            num4 = cs_sub(num4, 1);
        rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P23_COL_HI, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            num5 = cs_add(num5, 1);
        for (j = num4; j < num5; j = cs_add(j, 1)) {
            int32_t tx;
            int32_t ty;
            size_t id;
            int32_t type;
            uint16_t reset_type;
            int active;
            int solid;

            tx = cs_add(origin_x, i);
            ty = cs_add(origin_y, j);
            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            type = (int32_t)w->tile_type[id];
            if (type < 0 || type >= TR_TILE_ID_COUNT)
                return TR_WG_ERR_RANGE;
            reset_type = tr_tile_is_ore(type) ? (uint16_t)type : num;
            tr_tile_reset_to_type(w, id, reset_type);
            active = slab_filled(slab.state, i, j, scale);
            if (active)
                w->state[id].bits |= TR_STATE_ACTIVE;
            else
                w->state[id].bits &= ~TR_STATE_ACTIVE;
            if (slab.has_wall)
                w->wall_type[id] = wall;
            rc = tr_world_utils_tile_frame(sim, tx, ty, 1);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_worldgen_square_wall_frame(sim, tx, ty, true);
            if (rc != TR_WG_OK)
                return rc;
            rc = uncaught(tr_worldgen_smooth_slope(sim, tx, ty, 1));
            if (rc != TR_WG_OK)
                return rc;
            solid = tr_worldgen_solid_tile(sim, tx, cs_sub(ty, 1), 0);
            if (solid < 0)
                return solid;
            if (solid) {
                rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P23_TIGHT_CHANCE,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = place_tight(sim, tx, ty);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            solid = tr_worldgen_solid_tile(sim, tx, ty, 0);
            if (solid < 0)
                return solid;
            if (solid) {
                rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P23_TIGHT_CHANCE,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = place_tight(sim, tx, cs_sub(ty, 1));
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}

static double cs_lerp(double a, double b, double t)
{
    return a + (b - a) * t;
}

static int marble_place(tr_worldgen_sim_t *sim, int32_t origin_x, int32_t origin_y,
                        int *placed)
{
    tr_p23_slab_t slabs[TR_P23_SLAB_W][TR_P23_SLAB_H];
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t draw;
    int32_t i;
    int32_t k;
    int32_t m;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num13;
    double value;
    double num10;
    double value2;
    double num11;
    tr_rect_i32_t area;
    int blocked;
    int rc;

    *placed = 0;
    rc = biome_tile_check(sim, origin_x, origin_y, &blocked);
    if (rc != TR_WG_OK)
        return rc;
    if (blocked)
        return TR_WG_OK;

    memset(slabs, 0, sizeof(slabs));
    rc = next_range_or_throw(&sim->gen_rand, 80, 150, SITE_P23_WIDTH, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = draw / 3;
    rc = next_range_or_throw(&sim->gen_rand, 40, 60, SITE_P23_HEIGHT, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = draw / 3;
    rc = next_range_or_throw(&sim->gen_rand, 20, 30, SITE_P23_DEPTH, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num3 = (cs_mul(num2, 3) - draw) / 3;
    if (num < 2 || num2 < 2)
        return TR_WG_ERR_RANGE;
    if (cs_add(num, 1) >= TR_P23_SLAB_W || cs_add(num2, 1) >= TR_P23_SLAB_H)
        return TR_WG_ERR_OVERFLOW;
    origin_x = cs_sub(origin_x, cs_mul(num, 3) / 2);
    origin_y = cs_sub(origin_y, cs_mul(num2, 3) / 2);

    for (i = -1; i < cs_add(num, 1); i = cs_add(i, 1)) {
        double num4;
        int32_t num5;
        int32_t j;

        num4 = (double)(i - num / 2) / (double)num + 0.5;
        rc = conv_i32((0.5 - fabs(num4 - 0.5)) * 5.0, &num5);
        if (rc != TR_WG_OK)
            return rc;
        num5 = cs_sub(num5, 2);
        for (j = -1; j < cs_add(num2, 1); j = cs_add(j, 1)) {
            int has_wall;
            int flag;
            int flag2;
            int32_t num6;
            double edge;

            has_wall = 1;
            flag = 0;
            rc = is_group_solid(sim, cs_add(cs_mul(i, 3), origin_x),
                                cs_add(cs_mul(j, 3), origin_y), TR_P23_SCALE,
                                &flag2);
            if (rc != TR_WG_OK)
                return rc;
            num6 = cs_add(cs_sub(cs_abs(j - num2 / 2), num3 / 4), num5);
            if (num6 > 3) {
                flag = flag2;
                has_wall = 0;
            } else if (num6 > 0) {
                flag = (j - num2 / 2 > 0) || flag2;
                has_wall = (j - num2 / 2 < 0) || num6 <= 2;
            } else if (num6 == 0) {
                rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P23_SLAB_COIN,
                                       &draw);
                if (rc != TR_WG_OK)
                    return rc;
                flag = (draw == 0) && ((j - num2 / 2 > 0) || flag2);
            }
            edge = tr_rng_next_double(&sim->gen_rand, SITE_P23_EDGE);
            if (fabs(num4 - 0.5) > 0.35 + edge * 0.1 && !flag2) {
                has_wall = 0;
                flag = 0;
            }
            slabs[i + 1][j + 1].state = flag ? (uint8_t)SLAB_SOLID
                                             : (uint8_t)SLAB_EMPTY;
            slabs[i + 1][j + 1].has_wall = has_wall ? 1 : 0;
        }
    }

    for (k = 0; k < num; k = cs_add(k, 1)) {
        int32_t l;

        for (l = 0; l < num2; l = cs_add(l, 1))
            smooth_slope_slab(slabs, cs_add(k, 1), cs_add(l, 1));
    }

    num7 = num / 2;
    num8 = num2 / 2;
    num9 = cs_mul(cs_add(num8, 1), cs_add(num8, 1));
    value = tr_rng_next_double(&sim->gen_rand, SITE_P23_WARP_A) * 2.0 - 1.0;
    num10 = tr_rng_next_double(&sim->gen_rand, SITE_P23_WARP_B) * 2.0 - 1.0;
    value2 = tr_rng_next_double(&sim->gen_rand, SITE_P23_WARP_C) * 2.0 - 1.0;
    num11 = 0.0;
    for (m = 0; m <= num; m = cs_add(m, 1)) {
        double num12;
        double inner;
        int32_t n;
        int32_t warp;

        num12 = (double)num8 / (double)num7 * (double)(m - num7);
        inner = (double)num9 - num12 * num12;
        if (inner < 0.0)
            inner = 0.0;
        rc = conv_i32(sqrt(inner), &num13);
        if (rc != TR_WG_OK)
            return rc;
        if (num13 > num8)
            num13 = num8;
        if (m >= num / 2)
            num11 = num11
                + cs_lerp(num10, value2,
                          (double)m / (double)(num / 2) - 1.0);
        else
            num11 = num11
                + cs_lerp(value, num10, (double)m / (double)(num / 2));
        rc = conv_i32(num11, &warp);
        if (rc != TR_WG_OK)
            return rc;
        for (n = cs_sub(num8, num13); n <= cs_add(num8, num13);
             n = cs_add(n, 1)) {
            int32_t sx;
            int32_t sy;

            if (cs_add(m, 1) < 0 || cs_add(m, 1) >= TR_P23_SLAB_W
                || cs_add(n, 1) < 0 || cs_add(n, 1) >= TR_P23_SLAB_H)
                return TR_WG_ERR_RANGE;
            sx = cs_add(cs_mul(m, 3), origin_x);
            sy = cs_add(cs_add(cs_mul(n, 3), origin_y), warp);
            rc = place_slab(sim, slabs[cs_add(m, 1)][cs_add(n, 1)], sx, sy,
                            TR_P23_SCALE);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    area.x = origin_x;
    area.y = origin_y;
    area.width = cs_mul(num, 3);
    area.height = cs_mul(num2, 3);
    rc = add_structure(sim, area, TR_P23_STRUCT_PAD);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}

static int random_rectangle_point(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                  int32_t width, int32_t height, int32_t *ox,
                                  int32_t *oy)
{
    int rc;

    rc = next_range_or_throw(&sim->gen_rand, x, cs_add(x, width), SITE_P23_RECT_X,
                             ox);
    if (rc != TR_WG_OK)
        return rc;
    return next_range_or_throw(&sim->gen_rand, y, cs_add(y, height),
                               SITE_P23_RECT_Y, oy);
}

int tr_worldgen_pass_023_marble(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t scaled_min;
    int32_t scaled_max;
    int32_t num922;
    int32_t num924;
    int32_t num925;
    int32_t rock;
    int32_t rect_y;
    int32_t rect_h;
    int32_t retry_lim;
    int32_t beach_hi;
    double num923;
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
    rc = preflight_structures(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = scale_count_value(max_x, max_y, TR_P23_COUNT_MIN, &scaled_min);
    if (rc != TR_WG_OK)
        return rc;
    rc = scale_count_value(max_x, max_y, TR_P23_COUNT_MAX, &scaled_max);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, scaled_min, cs_add(scaled_max, 1),
                             SITE_P23_COUNT, &num922);
    if (rc != TR_WG_OK)
        return rc;
    num923 = (double)cs_sub(max_x, 160) / (double)num922;
    rc = conv_i32(sim->gen_rock_layer, &rock);
    if (rc != TR_WG_OK)
        return rc;
    rect_y = cs_add(rock, 20);
    rect_h = cs_sub(cs_sub(max_y, cs_add(rock, 40)), 200);
    retry_lim = cs_mul(max_x, TR_P23_RETRY_MUL);
    beach_hi = cs_sub(max_x, TR_P23_BEACH_DISTANCE);
    if (num922 > 0) {
        int32_t width_i;

        rc = conv_i32(num923, &width_i);
        if (rc != TR_WG_OK)
            return rc;
        if (width_i < 0 || rect_h < 0)
            return TR_WG_ERR_RANGE;
        if (TR_P23_BEACH_DISTANCE > beach_hi)
            return TR_WG_ERR_RANGE;
    }

    num924 = 0;
    num925 = 0;
    while (num925 < num922) {
        double num926;
        int32_t origin_x;
        int32_t origin_y;
        int32_t width_i;
        int placed;

        num926 = (double)num925 / (double)num922;
        rc = conv_i32(num926 * (double)cs_sub(max_x, 160), &origin_x);
        if (rc != TR_WG_OK)
            return rc;
        origin_x = cs_add(origin_x, 80);
        rc = conv_i32(num923, &width_i);
        if (rc != TR_WG_OK)
            return rc;
        rc = random_rectangle_point(sim, origin_x, rect_y, width_i, rect_h,
                                    &origin_x, &origin_y);
        if (rc != TR_WG_OK)
            return rc;
        while ((double)origin_x > (double)max_x * 0.45
               && (double)origin_x < (double)max_x * 0.55) {
            rc = next_range_or_throw(&sim->gen_rand, TR_P23_BEACH_DISTANCE,
                                     beach_hi, SITE_P23_CENTER_X, &origin_x);
            if (rc != TR_WG_OK)
                return rc;
        }
        num924 = cs_add(num924, 1);
        rc = marble_place(sim, origin_x, origin_y, &placed);
        if (rc != TR_WG_OK)
            return rc;
        if (placed) {
            num925 = cs_add(num925, 1);
            num924 = 0;
        } else if (num924 > retry_lim) {
            num922 = num925;
            num925 = cs_add(num925, 1);
            num924 = 0;
        }
    }
    return TR_WG_OK;
}
