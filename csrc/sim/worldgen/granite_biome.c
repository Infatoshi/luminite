#include "terraria/worldgen_granite_biome.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/fast_random.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_tile_core.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_P24_BIOME_SCAN = 50,
    TR_P24_LAVA_SCAN = 50,
    TR_P24_LAVA_LINE_OFF = 30,
    TR_P24_MAP_HALF = 100,
    TR_P24_TILE_GRANITE = 368,
    TR_P24_TILE_MARBLE = 367,
    TR_P24_TILE_SNOW = 147,
    TR_P24_TILE_ICE = 161,
    TR_P24_TILE_THIN_ICE = 162,
    TR_P24_TILE_CORRUPT_ICE = 163,
    TR_P24_TILE_HALLOW_ICE = 200,
    TR_P24_TILE_MUSHROOM = 70,
    TR_P24_TILE_MUSHROOM_VINE = 72,
    TR_P24_TILE_SANDSTONE = 396,
    TR_P24_TILE_HARDENED_SAND = 397,
    TR_P24_WALL_GRANITE = 180,
    TR_P24_WALL_MARBLE = 178,
    TR_P24_WALL_SANDSTONE = 187,
    TR_P24_WALL_HARDENED_SAND = 216,
    TR_P24_TIGHT = 165
};

_Static_assert(TR_P24_MAP_HALF == TR_GRANITE_MAGMA_MAP_SIZE / 2,
               "Place subtracts GetLength(0)/2 == 100");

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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int require_workspace(const tr_worldgen_granite_workspace_t *ws)
{
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P24_TILE_GRANITE
        || sim->tile_solid_top_len <= TR_P24_TILE_GRANITE)
        return TR_WG_ERR_RANGE;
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

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int biome_tile_blocked(int32_t type)
{
    return type == TR_P24_TILE_GRANITE || type == TR_P24_TILE_MARBLE
        || type == TR_P24_TILE_SNOW || type == TR_P24_TILE_ICE
        || type == TR_P24_TILE_THIN_ICE || type == TR_P24_TILE_MUSHROOM
        || type == TR_P24_TILE_MUSHROOM_VINE || type == TR_P24_TILE_SANDSTONE
        || type == TR_P24_TILE_HARDENED_SAND;
}

static int biome_wall_blocked(uint16_t wall)
{
    return wall == (uint16_t)TR_P24_WALL_SANDSTONE
        || wall == (uint16_t)TR_P24_WALL_HARDENED_SAND;
}

static int ice_for_lava(int32_t type)
{
    uint32_t ice_span;

    if (type == TR_P24_TILE_SNOW || type == TR_P24_TILE_HALLOW_ICE)
        return 1;
    ice_span = (uint32_t)(type - TR_P24_TILE_ICE);
    return ice_span <= 2u;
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
    x1 = cs_add(x, TR_P24_BIOME_SCAN);
    y1 = cs_add(y, TR_P24_BIOME_SCAN);
    for (i = cs_sub(x, TR_P24_BIOME_SCAN); i <= x1; i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, TR_P24_BIOME_SCAN); j <= y1; j = cs_add(j, 1)) {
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

int tr_worldgen_granite_can_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                  int32_t origin_y, int *ok)
{
    const tr_world_t *w;
    size_t id;
    int blocked;
    int rc;

    if (ok == NULL)
        return TR_WG_ERR_INVAL;
    *ok = 0;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rc = biome_tile_check(sim, origin_x, origin_y, &blocked);
    if (rc != TR_WG_OK)
        return rc;
    if (blocked)
        return TR_WG_OK;
    rc = tile_id_at(w, origin_x, origin_y, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, id))
        return TR_WG_OK;
    *ok = 1;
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

static int fill_solid_mask(tr_worldgen_sim_t *sim, int32_t origin_x,
                           int32_t origin_y, uint8_t *solid_mask)
{
    int32_t i;

    for (i = 0; i < TR_GRANITE_MAGMA_MAP_SIZE; i = cs_add(i, 1)) {
        int32_t j;

        for (j = 0; j < TR_GRANITE_MAGMA_MAP_SIZE; j = cs_add(j, 1)) {
            int solid;
            size_t idx;

            solid = tr_worldgen_solid_tile(sim, cs_add(origin_x, i),
                                           cs_add(origin_y, j), 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            idx = tr_granite_magma_index(i, j);
            solid_mask[idx] = solid ? (uint8_t)1 : (uint8_t)0;
        }
    }
    return TR_WG_OK;
}

static int cs_is_nan(double x)
{
    return x != x;
}

static int cs_is_negative(double x)
{
    uint64_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return (int)(bits >> 63);
}

/* .NET 8 System.Math.Max(double, double). */
static double cs_max_f64(double val1, double val2)
{
    if (val1 != val2) {
        if (cs_is_nan(val1))
            return val1;
        return val2 < val1 ? val1 : val2;
    }
    if (cs_is_negative(val2))
        return val1;
    return val2;
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static int should_use_lava(tr_worldgen_sim_t *sim, int32_t tile_origin_x,
                           int32_t tile_origin_y, int *use_lava)
{
    const tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t i;
    int32_t center_x;
    int32_t center_y;
    int32_t lava_cut;
    int rc;

    w = sim->world;
    *use_lava = 0;
    num = TR_GRANITE_MAGMA_MAP_SIZE / 2;
    num2 = TR_GRANITE_MAGMA_MAP_SIZE / 2;
    lava_cut = cs_sub(sim->lava_line, TR_P24_LAVA_LINE_OFF);
    if (cs_add(tile_origin_y, num2) <= lava_cut)
        return TR_WG_OK;
    center_x = cs_add(tile_origin_x, num);
    center_y = cs_add(tile_origin_y, num2);
    for (i = -TR_P24_LAVA_SCAN; i < TR_P24_LAVA_SCAN; i = cs_add(i, 1)) {
        int32_t j;

        for (j = -TR_P24_LAVA_SCAN; j < TR_P24_LAVA_SCAN; j = cs_add(j, 1)) {
            int32_t tx;
            int32_t ty;
            size_t id;

            tx = cs_add(center_x, i);
            ty = cs_add(center_y, j);
            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (active_at(w, id)
                && ice_for_lava((int32_t)w->tile_type[id]))
                return TR_WG_OK;
        }
    }
    *use_lava = 1;
    return TR_WG_OK;
}

static int set_lava_type(tr_world_t *w, size_t id)
{
    uint8_t flags;

    flags = w->liquid[id].flags;
    flags = (uint8_t)(flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    flags = (uint8_t)(flags | (uint8_t)TR_LIQUID_LAVA);
    w->liquid[id].flags = flags;
    return TR_WG_OK;
}

static int clear_tile_keep_wall(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    return TR_WG_OK;
}

static int clear_tile_frame_neighbors(tr_worldgen_sim_t *sim, int32_t x,
                                      int32_t y)
{
    int rc;

    rc = tr_worldgen_tile_frame(sim, cs_add(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, cs_sub(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, cs_add(y, 1), 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_tile_frame(sim, x, cs_sub(y, 1), 0);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int place_granite(tr_worldgen_sim_t *sim, int32_t tile_origin_x,
                         int32_t tile_origin_y, tr_rect_i32_t magma_map_area,
                         const tr_granite_magma_t *source)
{
    tr_world_t *w;
    uint16_t type;
    uint16_t wall;
    int32_t i;
    int use_lava;
    int rc;

    w = sim->world;
    rc = should_use_lava(sim, tile_origin_x, tile_origin_y, &use_lava);
    if (rc != TR_WG_OK)
        return rc;
    type = (uint16_t)TR_P24_TILE_GRANITE;
    wall = (uint16_t)TR_P24_WALL_GRANITE;
    /* WorldGen.cs GraniteBiome.PlaceGranite 177-179: drunk swaps granite for
     * marble. */
    if (sim->identity.drunk) {
        type = (uint16_t)TR_P24_TILE_MARBLE;
        wall = (uint16_t)TR_P24_WALL_MARBLE;
    }
    for (i = magma_map_area.x; i < cs_add(magma_map_area.x, magma_map_area.width);
         i = cs_add(i, 1)) {
        int32_t j;

        for (j = magma_map_area.y;
             j < cs_add(magma_map_area.y, magma_map_area.height);
             j = cs_add(j, 1)) {
            const tr_granite_magma_t *magma;
            int32_t tx;
            int32_t ty;
            size_t id;
            int32_t tile_type;
            int solid;
            double num;
            double num2;
            double left;
            double right;

            if (i < 0 || j < 0 || i >= TR_GRANITE_MAGMA_MAP_SIZE
                || j >= TR_GRANITE_MAGMA_MAP_SIZE)
                return TR_WG_ERR_RANGE;
            magma = &source[tr_granite_magma_index(i, j)];
            if (!magma->is_active)
                continue;
            tx = cs_add(tile_origin_x, i);
            ty = cs_add(tile_origin_y, j);
            rc = tile_id_at(w, tx, ty, &id);
            if (rc != TR_WG_OK)
                return rc;
            num = sin((double)ty * 0.4) * 0.7 + 1.2;
            num2 = 0.2
                + 0.5
                      / sqrt(cs_max_f64(0.0,
                                        magma->pressure - magma->resistance));
            solid = tr_worldgen_solid_tile(sim, tx, ty, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            left = cs_max_f64(1.0 - cs_max_f64(0.0, num * num2),
                              magma->pressure / 15.0);
            right = 0.35 + (solid ? 0.0 : 0.5);
            if (left > right) {
                tile_type = (int32_t)w->tile_type[id];
                if (tile_type < 0 || tile_type >= TR_TILE_ID_COUNT)
                    return TR_WG_ERR_RANGE;
                if (tr_tile_is_ore(tile_type))
                    tr_tile_reset_to_type(w, id, (uint16_t)tile_type);
                else
                    tr_tile_reset_to_type(w, id, type);
                w->wall_type[id] = wall;
            } else if (magma->resistance < 0.01) {
                rc = clear_tile_keep_wall(w, id);
                if (rc != TR_WG_OK)
                    return rc;
                w->wall_type[id] = wall;
            }
            if (w->liquid[id].amount > 0 && use_lava) {
                rc = set_lava_type(w, id);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int cleanup_tiles(tr_worldgen_sim_t *sim, int32_t tile_origin_x,
                         int32_t tile_origin_y, tr_rect_i32_t magma_map_area,
                         const tr_granite_magma_t *source,
                         tr_worldgen_granite_workspace_t *ws)
{
    tr_world_t *w;
    uint16_t wall;
    int32_t i;
    int32_t nlist;
    int32_t n;
    int rc;

    w = sim->world;
    wall = (uint16_t)TR_P24_WALL_GRANITE;
    /* WorldGen.cs GraniteBiome.CleanupTiles 213-214. */
    if (sim->identity.drunk)
        wall = (uint16_t)TR_P24_WALL_MARBLE;
    nlist = 0;
    for (i = magma_map_area.x; i < cs_add(magma_map_area.x, magma_map_area.width);
         i = cs_add(i, 1)) {
        int32_t j;

        for (j = magma_map_area.y;
             j < cs_add(magma_map_area.y, magma_map_area.height);
             j = cs_add(j, 1)) {
            int32_t num;
            int32_t num2;
            int32_t num3;
            int32_t k;
            int solid;

            if (i < 0 || j < 0 || i >= TR_GRANITE_MAGMA_MAP_SIZE
                || j >= TR_GRANITE_MAGMA_MAP_SIZE)
                return TR_WG_ERR_RANGE;
            if (!source[tr_granite_magma_index(i, j)].is_active)
                continue;
            num = 0;
            num2 = cs_add(i, tile_origin_x);
            num3 = cs_add(j, tile_origin_y);
            solid = tr_worldgen_solid_tile(sim, num2, num3, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            if (!solid)
                continue;
            for (k = -1; k <= 1; k = cs_add(k, 1)) {
                int32_t l;

                for (l = -1; l <= 1; l = cs_add(l, 1)) {
                    solid = tr_worldgen_solid_tile(sim, cs_add(num2, k),
                                                   cs_add(num3, l), 0);
                    if (solid < 0)
                        return TR_WG_ERR_INVAL;
                    if (solid)
                        num = cs_add(num, 1);
                }
            }
            if (num < 3) {
                if (nlist >= TR_GRANITE_CLEANUP_CAP)
                    return TR_WG_ERR_OVERFLOW;
                if (num2 < -32768 || num2 > 32767 || num3 < -32768
                    || num3 > 32767)
                    return TR_WG_ERR_RANGE;
                ws->cleanup[nlist].x = tr_i32_to_i16(num2);
                ws->cleanup[nlist].y = tr_i32_to_i16(num3);
                nlist = cs_add(nlist, 1);
            }
        }
    }
    for (n = 0; n < nlist; n = cs_add(n, 1)) {
        int32_t x;
        int32_t y;
        size_t id;

        x = (int32_t)ws->cleanup[n].x;
        y = (int32_t)ws->cleanup[n].y;
        rc = tile_id_at(w, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        rc = clear_tile_keep_wall(w, id);
        if (rc != TR_WG_OK)
            return rc;
        rc = clear_tile_frame_neighbors(sim, x, y);
        if (rc != TR_WG_OK)
            return rc;
        w->wall_type[id] = wall;
    }
    return TR_WG_OK;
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
        return TR_WG_ERR_INVAL;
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
        return TR_WG_ERR_INVAL;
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

static int place_decorations(tr_worldgen_sim_t *sim, int32_t tile_origin_x,
                             int32_t tile_origin_y, tr_rect_i32_t magma_map_area,
                             const tr_granite_magma_t *source)
{
    tr_world_t *w;
    tr_fast_random_t fast_random;
    int32_t i;
    int rc;

    w = sim->world;
    tr_fast_random_init_i32(&fast_random, sim->identity.worldfile_seed);
    fast_random = tr_fast_random_with_modifier_u64(&fast_random, UINT64_C(65440));
    for (i = magma_map_area.x; i < cs_add(magma_map_area.x, magma_map_area.width);
         i = cs_add(i, 1)) {
        int32_t j;

        for (j = magma_map_area.y;
             j < cs_add(magma_map_area.y, magma_map_area.height);
             j = cs_add(j, 1)) {
            const tr_granite_magma_t *magma;
            int32_t num;
            int32_t num2;
            size_t id;
            size_t id_below;
            size_t id_above;
            tr_fast_random_t fast_random2;

            if (i < 0 || j < 0 || i >= TR_GRANITE_MAGMA_MAP_SIZE
                || j >= TR_GRANITE_MAGMA_MAP_SIZE)
                return TR_WG_ERR_RANGE;
            magma = &source[tr_granite_magma_index(i, j)];
            num = cs_add(i, tile_origin_x);
            num2 = cs_add(j, tile_origin_y);
            if (!magma->is_active)
                continue;
            rc = tr_world_utils_tile_frame(sim, num, num2, 0);
            if (rc < 0)
                return rc;
            rc = tr_worldgen_square_wall_frame(sim, num, num2, true);
            if (rc < 0)
                return rc;
            fast_random2 = tr_fast_random_with_modifier_xy(&fast_random, num,
                                                           num2);
            rc = tile_id_at(w, num, num2, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_fast_random_next(&fast_random2, 8) == 0
                && active_at(w, id)) {
                rc = tile_id_at(w, num, cs_add(num2, 1), &id_below);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, id_below)) {
                    int prefer;
                    int32_t variation;

                    prefer = tr_fast_random_next(&fast_random2, 2) == 0;
                    variation = tr_fast_random_next(&fast_random2, 3);
                    rc = place_unchecked_stalactite(sim, num, cs_add(num2, 1),
                                                    prefer, variation);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = tile_id_at(w, num, cs_sub(num2, 1), &id_above);
                if (rc != TR_WG_OK)
                    return rc;
                if (!active_at(w, id_above)) {
                    int prefer;
                    int32_t variation;

                    prefer = tr_fast_random_next(&fast_random2, 2) == 0;
                    variation = tr_fast_random_next(&fast_random2, 3);
                    rc = place_unchecked_stalactite(sim, num, cs_sub(num2, 1),
                                                    prefer, variation);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
            if (tr_fast_random_next(&fast_random2, 2) == 0) {
                rc = uncaught(tr_worldgen_smooth_slope(sim, num, num2, 1));
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_granite_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                              int32_t origin_y,
                              tr_worldgen_granite_workspace_t *workspace,
                              int *placed)
{
    tr_granite_magma_maps_t maps;
    tr_rect_i32_t effected;
    size_t id;
    int32_t tile_origin_x;
    int32_t tile_origin_y;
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
    rc = require_workspace(workspace);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    rc = tile_id_at(sim->world, origin_x, origin_y, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(sim->world, id))
        return TR_WG_OK;

    tile_origin_x = cs_sub(origin_x, TR_GRANITE_MAGMA_MAP_SIZE / 2);
    tile_origin_y = cs_sub(origin_y, TR_GRANITE_MAGMA_MAP_SIZE / 2);
    maps.source = workspace->source_cells;
    maps.target = workspace->target_cells;
    rc = fill_solid_mask(sim, tile_origin_x, tile_origin_y,
                         workspace->solid_mask);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_granite_build_magma_map_from_mask(&maps,
                                                       workspace->solid_mask);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_granite_simulate_pressure(&maps, &effected);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_granite(sim, tile_origin_x, tile_origin_y, effected,
                       maps.source);
    if (rc != TR_WG_OK)
        return rc;
    rc = cleanup_tiles(sim, tile_origin_x, tile_origin_y, effected, maps.source,
                       workspace);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_decorations(sim, tile_origin_x, tile_origin_y, effected,
                           maps.source);
    if (rc != TR_WG_OK)
        return rc;
    /* SimulatePressure writes magma-map indices. The captured structure list
     * stores that rectangle in world space (tileOrigin + magma rect). */
    effected.x = cs_add(effected.x, tile_origin_x);
    effected.y = cs_add(effected.y, tile_origin_y);
    rc = add_structure(sim, effected, TR_GRANITE_STRUCT_PAD);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
