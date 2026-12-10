#include "terraria/worldgen_pass_048_hives.h"

/* Oracle: WorldGen.cs 9523-9557 Hives lambda. HiveBiome.cs whole file.
 * HoneyPatchBiome.cs 7-30. */

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_hive_biome.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P48_HONEY_LIQUID = 2,
    TR_P48_MUD = 59,
    TR_P48_HONEY_TILE = 229,
    TR_P48_RETRY = 10000,
    TR_P48_PATCH_TRIES = 10000,
    TR_P48_TWO_PI = 0,
    SITE_P48_COUNT = 4800,
    SITE_P48_X = 4801,
    SITE_P48_Y = 4802,
    SITE_P48_PATCH_N = 4803,
    SITE_P48_ANG_U = 4804,
    SITE_P48_ANG_V = 4805,
    SITE_P48_DITHER = 4806
};

static const double k_two_pi = 6.2831854820251465;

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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P48_HONEY_TILE
        || sim->tile_solid_top_len <= TR_P48_HONEY_TILE)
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

static int random_world_point(tr_worldgen_sim_t *sim, int32_t top, int32_t right,
                              int32_t bottom, int32_t left, int32_t *ox,
                              int32_t *oy)
{
    int32_t mx;
    int32_t my;
    int rc;

    mx = sim->identity.max_tiles_x;
    my = sim->identity.max_tiles_y;
    rc = next_range_or_throw(&sim->gen_rand, left, cs_sub(mx, right), SITE_P48_X,
                             ox);
    if (rc != TR_WG_OK)
        return rc;
    return next_range_or_throw(&sim->gen_rand, top, cs_sub(my, bottom),
                               SITE_P48_Y, oy);
}

static int set_tile_frames(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           uint16_t type)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    w->tile_type[id] = 0;
    w->wall_type[id] = 0;
    w->liquid[id].amount = 0;
    w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & TR_LIQUID_SKIP);
    w->visibility[id] = (uint8_t)(w->visibility[id] & TR_VIS_RESERVED_MASK);
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits &= (TR_STATE_ACTUATED | TR_STATE_ACTUATOR
                          | UINT32_C(0xf0000000) | TR_STATE_FRAME_NUMBER_MASK
                          | UINT32_C(0x00018000));
    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
    return tr_worldgen_hive_world_utils_tile_frame(sim, x, y, 1);
}

static int search_down_solid(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                             int32_t max_dist, int32_t *rx, int32_t *ry,
                             int *found)
{
    const tr_world_t *w;
    int32_t i;
    int32_t my;

    w = sim->world;
    *found = 0;
    my = sim->identity.max_tiles_y;
    for (i = 0; i < max_dist && cs_add(oy, i) < my; i = cs_add(i, 1)) {
        int32_t x;
        int32_t y;
        size_t id;
        int solid;
        int rc;

        x = ox;
        y = cs_add(oy, i);
        if (!tr_worldgen_in_world_sim(sim, x, y, 10))
            continue;
        rc = tile_id_at(w, x, y, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (!active_at(w, id))
            continue;
        solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[id]);
        if (solid < 0)
            return TR_WG_ERR_INVAL;
        if (!solid)
            continue;
        *rx = x;
        *ry = y;
        *found = 1;
        return TR_WG_OK;
    }
    return TR_WG_OK;
}

static int circle_scan_solid(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                             int32_t radius, int32_t *count)
{
    const tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t num3;
    double num2;
    int rc;

    w = sim->world;
    *count = 0;
    num = (int32_t)((uint32_t)(radius + 1) * (uint32_t)(radius + 1));
    for (i = cs_sub(oy, radius); i <= cs_add(oy, radius); i = cs_add(i, 1)) {
        int32_t j;

        num2 = (double)radius / (double)radius * (double)cs_sub(i, oy);
        rc = conv_i32(sqrt((double)num - num2 * num2), &num3);
        if (rc != TR_WG_OK)
            return rc;
        if (num3 > radius)
            num3 = radius;
        for (j = cs_sub(ox, num3); j <= cs_add(ox, num3); j = cs_add(j, 1)) {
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
            if (sloped)
                *count = cs_add(*count, 1);
        }
    }
    return TR_WG_OK;
}

static int circle_set_honey(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy,
                            int32_t radius)
{
    const tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t num3;
    double num2;
    int rc;

    w = sim->world;
    num = (int32_t)((uint32_t)(radius + 1) * (uint32_t)(radius + 1));
    for (i = cs_sub(oy, radius); i <= cs_add(oy, radius); i = cs_add(i, 1)) {
        int32_t j;

        num2 = (double)radius / (double)radius * (double)cs_sub(i, oy);
        rc = conv_i32(sqrt((double)num - num2 * num2), &num3);
        if (rc != TR_WG_OK)
            return rc;
        if (num3 > radius)
            num3 = radius;
        for (j = cs_sub(ox, num3); j <= cs_add(ox, num3); j = cs_add(j, 1)) {
            size_t id;
            int sloped;
            double dist;
            double inner;
            double outer;
            double t;

            if (!in_array(w, j, i))
                return TR_WG_ERR_RANGE;
            dist = sqrt((double)cs_sub(j, ox) * (double)cs_sub(j, ox)
                        + (double)cs_sub(i, oy) * (double)cs_sub(i, oy));
            inner = 0.0;
            outer = 10.0;
            t = (dist - inner) / (outer - inner);
            if (t < 0.0)
                t = 0.0;
            if (t > 1.0)
                t = 1.0;
            if (!(tr_rng_next_double(&sim->gen_rand, SITE_P48_DITHER) > t))
                continue;
            id = tr_tile_id(w, j, i);
            if (!active_at(w, id))
                continue;
            sloped = tr_worldgen_solid_or_sloped_tile(sim, j, i);
            if (sloped < 0)
                return sloped;
            if (!sloped)
                continue;
            rc = set_tile_frames(sim, j, i, (uint16_t)TR_P48_HONEY_TILE);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int hive_clear_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int frame_neighbors)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    w->state[id].bits &= ~TR_STATE_ACTIVE;
    w->state[id].bits &= ~TR_STATE_ACTUATED;
    if (!frame_neighbors)
        return TR_WG_OK;
    rc = tr_worldgen_hive_tile_frame(sim, cs_add(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_hive_tile_frame(sim, cs_sub(x, 1), y, 0);
    if (rc < 0)
        return rc;
    rc = tr_worldgen_hive_tile_frame(sim, x, cs_add(y, 1), 0);
    if (rc < 0)
        return rc;
    return tr_worldgen_hive_tile_frame(sim, x, cs_sub(y, 1), 0);
}

static void set_honey_liquid(tr_world_t *w, size_t id)
{
    uint8_t flags;

    flags = w->liquid[id].flags;
    flags = (uint8_t)(flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    flags = (uint8_t)(flags | (uint8_t)TR_P48_HONEY_LIQUID);
    w->liquid[id].flags = flags;
    w->liquid[id].amount = 255;
}

static int rect_mask(int32_t ox, int32_t oy, int32_t x, int32_t y, int32_t xmin,
                     int32_t xmax, int32_t ymin, int32_t ymax)
{
    return x >= cs_add(xmin, ox) && x <= cs_add(xmax, ox)
        && y >= cs_add(ymin, oy) && y <= cs_add(ymax, oy);
}

/* INTEGRATE: HoneyPatchBiome chain after RadialDither. HoneyPatchBiome.cs 26-28.
 * Blotches + IsSolid + ClearTile + RectangleMask.Output + SetLiquid(2), then
 * InnerOutline + IsEmpty + RectangleMask + SetTile(59). */
static int honey_patch_carve(tr_worldgen_sim_t *sim, int32_t ox, int32_t oy)
{
    tr_world_t *w;
    int32_t num;
    int32_t i;
    int32_t num3;
    double num2;
    int rc;
    static const int32_t k_off[16] = {
        1, 0, -1, 0, 0, 1, 0, -1, 1, 1, 1, -1, -1, 1, -1, -1
    };
    const tr_point16_t *pts;
    int32_t npts;
    int32_t p;

    w = sim->world;
    rc = tr_shape_data_reset(sim, 0);
    if (rc != TR_WG_OK)
        return rc;
    num = (int32_t)((uint32_t)(4 + 1) * (uint32_t)(4 + 1));
    for (i = cs_sub(oy, 3); i <= cs_add(oy, 3); i = cs_add(i, 1)) {
        int32_t j;

        num2 = (double)4 / (double)3 * (double)cs_sub(i, oy);
        rc = conv_i32(sqrt((double)num - num2 * num2), &num3);
        if (rc != TR_WG_OK)
            return rc;
        if (num3 > 4)
            num3 = 4;
        for (j = cs_sub(ox, num3); j <= cs_add(ox, num3); j = cs_add(j, 1)) {
            int32_t bx0;
            int32_t bx1;
            int32_t by0;
            int32_t by1;
            int32_t u;
            int apply_rect;

            (void)tr_rng_next_double(&sim->gen_rand, 2010u);
            if (tr_rng_next_double(&sim->gen_rand, 2011u) < 0.3) {
                bx0 = tr_rng_next_range(&sim->gen_rand, 1 - 2, 1, 2012u);
                bx1 = tr_rng_next_range(&sim->gen_rand, 0, 2, 2013u);
                by0 = tr_rng_next_range(&sim->gen_rand, 1 - 2, 1, 2014u);
                by1 = tr_rng_next_range(&sim->gen_rand, 0, 2, 2015u);
                apply_rect = 1;
            } else {
                bx0 = 0;
                bx1 = 0;
                by0 = 0;
                by1 = 0;
                apply_rect = 0;
            }
            for (u = bx0; u <= bx1; u = cs_add(u, 1)) {
                int32_t v;

                for (v = by0; v <= by1; v = cs_add(v, 1)) {
                    int32_t x;
                    int32_t y;
                    size_t id;
                    int sloped;

                    x = cs_add(j, apply_rect ? u : 0);
                    y = cs_add(i, apply_rect ? v : 0);
                    if (!apply_rect && (u != 0 || v != 0))
                        continue;
                    if (!in_array(w, x, y))
                        return TR_WG_ERR_RANGE;
                    id = tr_tile_id(w, x, y);
                    if (!active_at(w, id))
                        continue;
                    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y);
                    if (sloped < 0)
                        return sloped;
                    if (!sloped)
                        continue;
                    rc = hive_clear_tile(sim, x, y, 1);
                    if (rc < 0)
                        return rc;
                    if (rect_mask(ox, oy, x, y, -6, 6, 0, 3)) {
                        rc = tr_shape_data_add(sim, 0, cs_sub(x, ox),
                                               cs_sub(y, oy));
                        if (rc != TR_WG_OK)
                            return rc;
                        set_honey_liquid(sim->world, tr_tile_id(w, x, y));
                    }
                }
            }
        }
    }
    rc = tr_shape_data_view(sim, 0, &pts, &npts);
    if (rc != TR_WG_OK)
        return rc;
    for (p = 0; p < npts; p = cs_add(p, 1)) {
        int32_t x;
        int32_t y;
        int32_t o;
        int edge;
        size_t id;

        x = cs_add(ox, (int32_t)pts[p].x);
        y = cs_add(cs_add(oy, 1), (int32_t)pts[p].y);
        edge = 0;
        for (o = 0; o < 16; o = cs_add(o, 2)) {
            int has;

            rc = tr_shape_data_contains(
                sim, 0, cs_add((int32_t)pts[p].x, k_off[o]),
                cs_add((int32_t)pts[p].y, k_off[o + 1]), &has);
            if (rc != TR_WG_OK)
                return rc;
            if (!has) {
                edge = 1;
                break;
            }
        }
        if (!edge)
            continue;
        if (!in_array(w, x, y))
            continue;
        id = tr_tile_id(w, x, y);
        if (active_at(w, id))
            continue;
        if (!rect_mask(ox, cs_add(oy, 1), x, y, -6, 6, 1, 3))
            continue;
        rc = set_tile_frames(sim, x, y, (uint16_t)TR_P48_MUD);
        if (rc < 0)
            return rc;
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with Terraria.GameContent.Biomes.HoneyPatchBiome.Place.
 * HoneyPatchBiome.cs 7-30. Uses WorldUtils.Find Down(80)+IsSolid, Circle
 * scanners, RadialDither, SetTile 229, Blotches+ClearTile, RectangleMask
 * ShapeData, InnerOutline, SetLiquid(2), AddProtectedStructure.
 */
static int honey_patch_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                             int32_t origin_y, int *placed)
{
    const tr_world_t *w;
    size_t id;
    int solid;
    int found;
    int can;
    int32_t rx;
    int32_t ry;
    int32_t count;
    int rc;
    tr_rect_i32_t protect;

    *placed = 0;
    w = sim->world;
    rc = tile_id_at(w, origin_x, origin_y, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (active_at(w, id)) {
        solid = tr_worldgen_solid_tile(sim, origin_x, origin_y, 0);
        if (solid < 0)
            return TR_WG_ERR_INVAL;
        if (solid)
            return TR_WG_OK;
    }
    rc = search_down_solid(sim, origin_x, origin_y, 80, &rx, &ry, &found);
    if (rc != TR_WG_OK)
        return rc;
    if (!found)
        return TR_WG_OK;
    ry = cs_add(ry, 2);
    rc = circle_scan_solid(sim, rx, ry, 8, &count);
    if (rc != TR_WG_OK)
        return rc;
    if (count < 20)
        return TR_WG_OK;
    rc = tr_worldgen_hive_structures_can_place(sim, cs_sub(rx, 8), cs_sub(ry, 8),
                                               16, 16, 0, &can);
    if (rc != TR_WG_OK)
        return rc;
    if (!can)
        return TR_WG_OK;
    rc = circle_set_honey(sim, rx, ry, 8);
    if (rc != TR_WG_OK)
        return rc;
    rc = honey_patch_carve(sim, rx, ry);
    if (rc != TR_WG_OK)
        return rc;
    protect.x = cs_sub(rx, 8);
    protect.y = cs_sub(ry, 8);
    protect.width = 16;
    protect.height = 16;
    rc = tr_worldgen_add_protected_structure(sim, protect, 0);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}

int tr_worldgen_pass_048_hives(tr_worldgen_sim_t *sim,
                               tr_worldgen_hive_workspace_t *workspace)
{
    int32_t max_x;
    int32_t lo;
    int32_t hi;
    int32_t num641;
    double num639;
    double num640;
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
    max_x = sim->identity.max_tiles_x;
    if (max_x > sim->world->width || sim->identity.max_tiles_y > sim->world->height)
        return TR_WG_ERR_RANGE;
    num639 = (double)max_x / 4200.0;
    rc = conv_i32(5.0 * num639, &lo);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(8.0 * num639, &hi);
    if (rc != TR_WG_OK)
        return rc;
    {
        int32_t n;

        rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P48_COUNT, &n);
        if (rc != TR_WG_OK)
            return rc;
        num640 = (double)(1 + n);
    }
    /* WorldGen.cs 9527-9528. */
    if (sim->identity.drunk)
        num640 *= 0.667;
    num641 = TR_P48_RETRY;
    while (num640 > 0.0 && num641 > 0) {
        int32_t origin_x;
        int32_t origin_y;
        int32_t top;
        int placed;
        double sum;

        num641 = cs_sub(num641, 1);
        sum = sim->main_world_surface + sim->main_rock_layer;
        rc = conv_i32(sum, &top);
        if (rc != TR_WG_OK)
            return rc;
        top >>= 1;
        rc = random_world_point(sim, top, 20, 300, 20, &origin_x, &origin_y);
        if (rc != TR_WG_OK)
            return rc;
        /* WorldGen.cs 9536-9537: drunk draws a discarded surface point. */
        if (sim->identity.drunk) {
            int32_t discard_x;
            int32_t discard_y;
            int32_t surf;

            rc = conv_i32(sim->main_world_surface, &surf);
            if (rc != TR_WG_OK)
                return rc;
            rc = random_world_point(sim, surf, 20, 300, 20, &discard_x,
                                    &discard_y);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tr_worldgen_hive_biome_place(sim, origin_x, origin_y, workspace,
                                          &placed);
        if (rc != TR_WG_OK)
            return rc;
        if (placed) {
            int32_t num642;
            int32_t num643;
            int32_t num644;

            num640 -= 1.0;
            rc = next_max_or_throw(&sim->gen_rand, 5, SITE_P48_PATCH_N, &num642);
            if (rc != TR_WG_OK)
                return rc;
            num643 = 0;
            num644 = TR_P48_PATCH_TRIES;
            while (num643 < num642 && num644 > 0) {
                double num645;
                double num646;
                int32_t num647;
                int32_t y13;
                int patch_ok;

                num645 = tr_rng_next_double(&sim->gen_rand, SITE_P48_ANG_U)
                    * 60.0 + 30.0;
                num646 = tr_rng_next_double(&sim->gen_rand, SITE_P48_ANG_V)
                    * k_two_pi;
                rc = conv_i32(cos(num646) * num645, &num647);
                if (rc != TR_WG_OK)
                    return rc;
                num647 = cs_add(num647, origin_x);
                rc = conv_i32(sin(num646) * num645, &y13);
                if (rc != TR_WG_OK)
                    return rc;
                y13 = cs_add(y13, origin_y);
                num644 = cs_sub(num644, 1);
                if (num647 > 50
                    && num647 < cs_sub(sim->identity.max_tiles_x, 50)) {
                    rc = honey_patch_place(sim, num647, y13, &patch_ok);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (patch_ok)
                        num643 = cs_add(num643, 1);
                }
            }
        }
    }
    (void)TR_P48_TWO_PI;
    return TR_WG_OK;
}
