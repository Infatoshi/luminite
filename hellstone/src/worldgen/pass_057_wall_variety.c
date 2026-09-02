#include "terraria/worldgen_pass_057_wall_variety.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/shape_data.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"

enum {
    SITE_P57_POINT_X = 5700,
    SITE_P57_POINT_Y = 5701,
    SITE_P57_WALL = 5702,
    TR_P57_TILE_STONE = 1,
    TR_P57_TILE_JUNGLE_GRASS = 60,
    TR_P57_TILE_MUSHROOM_GRASS = 70,
    TR_P57_TILE_SNOW = 147,
    TR_P57_TILE_ICE = 161,
    TR_P57_TILE_LIVING_WOOD = 191,
    TR_P57_TILE_SANDSTONE = 396,
    TR_P57_TILE_HARDENED_SAND = 397,
    TR_P57_WALL_LIHZAHRD = 87,
    TR_P57_WALL_DIRT = 196,
    TR_P57_WALL_JUNGLE = 204,
    TR_P57_WALL_LAVA = 208,
    TR_P57_WALL_ROCK = 212,
    TR_P57_AREA_DENOM = 5040000,
    TR_P57_COUNT_NUM = 300,
    TR_P57_PAD_RIGHT = 2,
    TR_P57_PAD_LEFT = 2,
    TR_P57_PAD_BOTTOM = 190,
    TR_P57_MIN_SHAPE = 50
};

/* Modifiers.IsTouching DIRECTIONS. Modifiers.cs 244-261. */
static const int32_t k_touch_dir[16] = {
    0, -1, 1, 0, -1, 0, 0, 1, -1, -1, 1, -1, -1, 1, 1, 1
};

/* ModShapes.OuterOutline POINT_OFFSETS. ModShapes.cs 28-45. */
static const int32_t k_outline_off[16] = {
    1, 0, -1, 0, 0, 1, 0, -1, 1, 1, 1, -1, -1, 1, -1, -1
};

static const uint16_t k_touch_snow[6] = {
    (uint16_t)TR_P57_TILE_SNOW, (uint16_t)TR_P57_TILE_ICE,
    (uint16_t)TR_P57_TILE_SANDSTONE, (uint16_t)TR_P57_TILE_HARDENED_SAND,
    (uint16_t)TR_P57_TILE_MUSHROOM_GRASS, (uint16_t)TR_P57_TILE_LIVING_WOOD
};

static const uint16_t k_touch_jungle_or_snow[7] = {
    (uint16_t)TR_P57_TILE_JUNGLE_GRASS, (uint16_t)TR_P57_TILE_SNOW,
    (uint16_t)TR_P57_TILE_ICE, (uint16_t)TR_P57_TILE_SANDSTONE,
    (uint16_t)TR_P57_TILE_HARDENED_SAND, (uint16_t)TR_P57_TILE_MUSHROOM_GRASS,
    (uint16_t)TR_P57_TILE_LIVING_WOOD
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
    if (sim->desert_shape_points == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->desert_shape_point_cap != TR_WG20_SHAPE_POINT_CAP
        || sim->desert_shape_slot_cap != TR_WG20_SHAPE_SLOT_CAP)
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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P57_TILE_HARDENED_SAND
        || sim->tile_solid_top_len <= TR_P57_TILE_HARDENED_SAND)
        return TR_WG_ERR_RANGE;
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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int rel_i16_ok(int32_t v)
{
    return v >= -32768 && v <= 32767;
}

static void queue_reset(tr_worldgen_wall_variety_workspace_t *ws)
{
    ws->q_head = 0;
    ws->q_tail = 0;
    ws->q_count = 0;
}

static int queue_push(tr_worldgen_wall_variety_workspace_t *ws, int32_t x,
                      int32_t y)
{
    if (ws->q_count >= TR_P57_QUEUE_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->qx[ws->q_tail] = x;
    ws->qy[ws->q_tail] = y;
    ws->q_tail = cs_add(ws->q_tail, 1);
    if (ws->q_tail >= TR_P57_QUEUE_CAP)
        ws->q_tail = 0;
    ws->q_count = cs_add(ws->q_count, 1);
    return TR_WG_OK;
}

static int queue_pop(tr_worldgen_wall_variety_workspace_t *ws, int32_t *x,
                     int32_t *y)
{
    if (ws->q_count <= 0)
        return TR_WG_ERR_INVAL;
    *x = ws->qx[ws->q_head];
    *y = ws->qy[ws->q_head];
    ws->q_head = cs_add(ws->q_head, 1);
    if (ws->q_head >= TR_P57_QUEUE_CAP)
        ws->q_head = 0;
    ws->q_count = cs_sub(ws->q_count, 1);
    return TR_WG_OK;
}

/* WorldGen.RandomWorldPoint. WorldGen.cs 15637. */
static int random_world_point(tr_worldgen_sim_t *sim, int32_t top, int32_t right,
                              int32_t bottom, int32_t left, int32_t *ox,
                              int32_t *oy)
{
    int rc;
    int32_t x_hi;
    int32_t y_hi;

    x_hi = cs_sub(sim->identity.max_tiles_x, right);
    y_hi = cs_sub(sim->identity.max_tiles_y, bottom);
    rc = next_range_or_throw(&sim->gen_rand, left, x_hi, SITE_P57_POINT_X, ox);
    if (rc != TR_WG_OK)
        return rc;
    return next_range_or_throw(&sim->gen_rand, top, y_hi, SITE_P57_POINT_Y, oy);
}

/* Vector2D.Distance. ReLogic/Utilities/Vector2D.cs 106-111. */
static double vec2d_distance(double x0, double y0, double x1, double y1)
{
    double dx;
    double dy;

    dx = x0 - x1;
    dy = y0 - y1;
    return sqrt(dx * dx + dy * dy);
}

/*
 * INTEGRATE: replace with tr_gen_action_is_not_solid.
 * Modifiers.IsNotSolid.Apply. Modifiers.cs 461-469.
 * 1 = UnitApply (keep), 0 = Fail (reject), negative native error.
 */
static int is_not_solid(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    int sloped;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 1;
    sloped = tr_worldgen_solid_or_sloped_tile(sim, x, y);
    if (sloped < 0)
        return sloped;
    if (!sloped)
        return 1;
    return 0;
}

/*
 * INTEGRATE: replace with tr_gen_action_is_touching.
 * Modifiers.IsTouching.Apply useDiagonals=true. Modifiers.cs 271-286.
 */
static int is_touching(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                       const uint16_t *types, int32_t ntypes, int *hit)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;

    w = sim->world;
    *hit = 0;
    for (i = 0; i < 16; i = cs_add(i, 2)) {
        int32_t nx;
        int32_t ny;
        size_t id;

        nx = cs_add(x, k_touch_dir[i]);
        ny = cs_add(y, k_touch_dir[cs_add(i, 1)]);
        if (!in_array(w, nx, ny))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, nx, ny);
        if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
            continue;
        for (j = 0; j < ntypes; j++) {
            if (w->tile_type[id] == types[j]) {
                *hit = 1;
                return TR_WG_OK;
            }
        }
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with Actions.ContinueWrapper around IsTouching+Custom.
 * ContinueWrapper.Apply discards the inner result. Actions.cs 21-25.
 * Custom sets foundInvalidTile. Actions.cs 119.
 */
static int mark_invalid_if_touching(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                    int jungle, int *found_invalid)
{
    int hit;
    int rc;

    if (jungle) {
        rc = is_touching(sim, x, y, k_touch_snow, 6, &hit);
        if (rc != TR_WG_OK)
            return rc;
        if (hit)
            *found_invalid = 1;
        return TR_WG_OK;
    }
    rc = is_touching(sim, x, y, k_touch_jungle_or_snow, 7, &hit);
    if (rc != TR_WG_OK)
        return rc;
    if (!hit)
        return TR_WG_OK;
    rc = is_touching(sim, x, y, k_touch_snow, 6, &hit);
    if (rc != TR_WG_OK)
        return rc;
    if (hit)
        *found_invalid = 1;
    return TR_WG_OK;
}

static int shape_contains_abs(tr_worldgen_sim_t *sim, int32_t origin_x,
                              int32_t origin_y, int32_t x, int32_t y,
                              int *present)
{
    int32_t rx;
    int32_t ry;

    rx = cs_sub(x, origin_x);
    ry = cs_sub(y, origin_y);
    if (!rel_i16_ok(rx) || !rel_i16_ok(ry))
        return TR_WG_ERR_OVERFLOW;
    return tr_shape_data_contains(sim, TR_P57_SHAPE_SLOT, rx, ry, present);
}

static int shape_add_abs(tr_worldgen_sim_t *sim, int32_t origin_x,
                         int32_t origin_y, int32_t x, int32_t y)
{
    int32_t rx;
    int32_t ry;

    rx = cs_sub(x, origin_x);
    ry = cs_sub(y, origin_y);
    if (!rel_i16_ok(rx) || !rel_i16_ok(ry))
        return TR_WG_ERR_OVERFLOW;
    return tr_shape_data_add(sim, TR_P57_SHAPE_SLOT, rx, ry);
}

static int enqueue_neighbors(tr_worldgen_sim_t *sim,
                             tr_worldgen_wall_variety_workspace_t *ws,
                             int32_t x, int32_t y)
{
    int rc;
    int32_t max_x;
    int32_t max_y;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    /* ShapeFloodFill.Perform neighbor gates. ShapeFloodFill.cs 28-38. */
    if (cs_add(x, 1) < cs_sub(max_x, 1)) {
        rc = queue_push(ws, cs_add(x, 1), y);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cs_sub(x, 1) >= 1) {
        rc = queue_push(ws, cs_sub(x, 1), y);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cs_add(y, 1) < cs_sub(max_y, 1)) {
        rc = queue_push(ws, x, cs_add(y, 1));
        if (rc != TR_WG_OK)
            return rc;
    }
    if (cs_sub(y, 1) >= 1) {
        rc = queue_push(ws, x, cs_sub(y, 1));
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with tr_gen_shape_flood_fill(1000).
 * ShapeFloodFill.Perform. ShapeFloodFill.cs 17-51.
 * UnitApply is IsNotSolid + Blank.Output + ContinueWrapper(IsTouching+Custom).
 */
static int flood_fill(tr_worldgen_sim_t *sim,
                      tr_worldgen_wall_variety_workspace_t *ws, int32_t origin_x,
                      int32_t origin_y, int jungle, int *completed,
                      int *found_invalid)
{
    int rc;
    int32_t num;

    *completed = 0;
    *found_invalid = 0;
    queue_reset(ws);
    rc = tr_shape_data_reset(sim, TR_P57_SHAPE_SLOT);
    if (rc != TR_WG_OK)
        return rc;
    rc = queue_push(ws, origin_x, origin_y);
    if (rc != TR_WG_OK)
        return rc;
    num = TR_P57_FLOOD_LIMIT;
    while (ws->q_count > 0 && num > 0) {
        int32_t x;
        int32_t y;
        int present;
        int keep;

        rc = queue_pop(ws, &x, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = shape_contains_abs(sim, origin_x, origin_y, x, y, &present);
        if (rc != TR_WG_OK)
            return rc;
        if (present)
            continue;
        keep = is_not_solid(sim, x, y);
        if (keep < 0)
            return keep;
        if (!keep)
            continue;
        rc = shape_add_abs(sim, origin_x, origin_y, x, y);
        if (rc != TR_WG_OK)
            return rc;
        rc = mark_invalid_if_touching(sim, x, y, jungle, found_invalid);
        if (rc != TR_WG_OK)
            return rc;
        num = cs_sub(num, 1);
        rc = enqueue_neighbors(sim, ws, x, y);
        if (rc != TR_WG_OK)
            return rc;
    }
    while (ws->q_count > 0) {
        int32_t x;
        int32_t y;
        int present;

        rc = queue_pop(ws, &x, &y);
        if (rc != TR_WG_OK)
            return rc;
        rc = shape_contains_abs(sim, origin_x, origin_y, x, y, &present);
        if (rc != TR_WG_OK)
            return rc;
        if (!present) {
            rc = queue_push(ws, x, y);
            if (rc != TR_WG_OK)
                return rc;
            break;
        }
    }
    *completed = (ws->q_count == 0) ? 1 : 0;
    return TR_WG_OK;
}

/*
 * Actions.PlaceWall. Actions.cs 357-368. WorldGen.PlaceWall is a different
 * helper (edge mute + occupied-wall skip) and is not this call.
 */
static int action_place_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             uint16_t wall)
{
    tr_world_t *w;
    size_t id;
    int rc;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    w->wall_type[id] = wall;
    rc = tr_worldgen_square_wall_frame(sim, x, y, true);
    if (rc < 0)
        return rc;
    /* Neighbor SquareWallFrame centers may be OOB. Framing.WallFrame
     * no-ops those. SquareWallFrame.cs 59392 / Framing.cs 322. */
    rc = tr_worldgen_square_wall_frame(sim, cs_add(x, 1), y, true);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    if (rc < 0)
        return rc;
    rc = tr_worldgen_square_wall_frame(sim, cs_sub(x, 1), y, true);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    if (rc < 0)
        return rc;
    rc = tr_worldgen_square_wall_frame(sim, x, cs_sub(y, 1), true);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    if (rc < 0)
        return rc;
    rc = tr_worldgen_square_wall_frame(sim, x, cs_add(y, 1), true);
    if (rc == TR_WG_ERR_RANGE)
        rc = TR_WG_OK;
    return rc;
}

/* Modifiers.SkipWalls(87) then PlaceWall. Modifiers.cs 429-435. */
static int skip_lihzahrd_place_wall(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                    uint16_t wall)
{
    const tr_world_t *w;
    size_t id;

    w = sim->world;
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (w->wall_type[id] == (uint16_t)TR_P57_WALL_LIHZAHRD)
        return 0;
    return action_place_wall(sim, x, y, wall);
}

/*
 * INTEGRATE: native tr_gen_shape_mod_outer_outline_ex quits on SkipWalls
 * fail. Oracle quitOnFail is false. ModShapes.cs 56-69.
 */
static int outer_outline_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                               int32_t origin_y, uint16_t wall)
{
    const tr_point16_t *pts;
    int32_t n;
    int32_t i;
    int32_t k;
    int rc;

    rc = tr_shape_data_view(sim, TR_P57_SHAPE_SLOT, &pts, &n);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; i < n; i++) {
        int32_t px;
        int32_t py;

        px = cs_add(origin_x, (int32_t)pts[i].x);
        py = cs_add(origin_y, (int32_t)pts[i].y);
        rc = skip_lihzahrd_place_wall(sim, px, py, wall);
        if (rc < 0)
            return rc;
        for (k = 0; k < 16; k = cs_add(k, 2)) {
            int present;
            int32_t ox;
            int32_t oy;
            int32_t ax;
            int32_t ay;

            ox = k_outline_off[k];
            oy = k_outline_off[cs_add(k, 1)];
            rc = tr_shape_data_contains(sim, TR_P57_SHAPE_SLOT,
                                        cs_add((int32_t)pts[i].x, ox),
                                        cs_add((int32_t)pts[i].y, oy),
                                        &present);
            if (rc != TR_WG_OK)
                return rc;
            if (present)
                continue;
            ax = cs_add(cs_add(origin_x, (int32_t)pts[i].x), ox);
            ay = cs_add(cs_add(origin_y, (int32_t)pts[i].y), oy);
            rc = skip_lihzahrd_place_wall(sim, ax, ay, wall);
            if (rc < 0)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int pick_stone_wall(tr_worldgen_sim_t *sim, int32_t y, uint16_t *out)
{
    int rc;
    int32_t n;

    /* Standard (non-remix) branch. WorldGen.cs 10091. */
    if ((double)y < sim->gen_rock_layer) {
        rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P57_WALL, &n);
        if (rc != TR_WG_OK)
            return rc;
        *out = (uint16_t)cs_add(TR_P57_WALL_DIRT, n);
        return TR_WG_OK;
    }
    if (y >= sim->lava_line) {
        rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P57_WALL, &n);
        if (rc != TR_WG_OK)
            return rc;
        *out = (uint16_t)cs_add(TR_P57_WALL_LAVA, n);
        return TR_WG_OK;
    }
    rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P57_WALL, &n);
    if (rc != TR_WG_OK)
        return rc;
    *out = (uint16_t)cs_add(TR_P57_WALL_ROCK, n);
    return TR_WG_OK;
}

int tr_worldgen_pass_057_wall_variety(
    tr_worldgen_sim_t *sim, tr_worldgen_wall_variety_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num569;
    int32_t top;
    double num568;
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
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    workspace->q_head = 0;
    workspace->q_tail = 0;
    workspace->q_count = 0;

    /* WorldGen.cs 10072-10111. num568/num569 at 10074-10076. */
    num568 = (double)cs_mul(max_x, max_y) / (double)TR_P57_AREA_DENOM;
    num569 = tr_f64_to_i32((double)TR_P57_COUNT_NUM * num568);
    top = tr_f64_to_i32(sim->gen_world_surface);

    while (num569 > 0) {
        int32_t point_x;
        int32_t point_y;
        int32_t y_above;
        size_t id6;
        size_t id7;
        uint16_t num571;
        int jungle;

        rc = random_world_point(sim, top, TR_P57_PAD_RIGHT, TR_P57_PAD_BOTTOM,
                                TR_P57_PAD_LEFT, &point_x, &point_y);
        if (rc != TR_WG_OK)
            return rc;
        while (vec2d_distance((double)point_x, (double)point_y,
                              sim->shimmer_position.x, sim->shimmer_position.y)
               < (double)TR_P57_SHIMMER_SAFETY) {
            rc = random_world_point(sim, top, TR_P57_PAD_RIGHT,
                                    TR_P57_PAD_BOTTOM, TR_P57_PAD_LEFT,
                                    &point_x, &point_y);
            if (rc != TR_WG_OK)
                return rc;
        }

        y_above = cs_sub(point_y, 1);
        if (!in_array(w, point_x, point_y) || !in_array(w, point_x, y_above))
            return TR_WG_ERR_RANGE;
        id6 = tr_tile_id(w, point_x, point_y);
        id7 = tr_tile_id(w, point_x, y_above);
        num571 = 0;
        jungle = 0;
        if (w->tile_type[id6] == (uint16_t)TR_P57_TILE_JUNGLE_GRASS) {
            int32_t n;

            jungle = 1;
            rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P57_WALL, &n);
            if (rc != TR_WG_OK)
                return rc;
            num571 = (uint16_t)cs_add(TR_P57_WALL_JUNGLE, n);
        } else if (w->tile_type[id6] == (uint16_t)TR_P57_TILE_STONE
                   && w->wall_type[id7] == 0) {
            rc = pick_stone_wall(sim, point_y, &num571);
            if (rc != TR_WG_OK)
                return rc;
        }

        if ((w->state[id6].bits & TR_STATE_ACTIVE) != 0 && num571 != 0
            && (w->state[id7].bits & TR_STATE_ACTIVE) == 0) {
            int found_invalid;
            int completed;
            const tr_point16_t *pts;
            int32_t count;

            rc = flood_fill(sim, workspace, point_x, y_above, jungle,
                            &completed, &found_invalid);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_shape_data_view(sim, TR_P57_SHAPE_SLOT, &pts, &count);
            if (rc != TR_WG_OK)
                return rc;
            (void)pts;
            if (count > TR_P57_MIN_SHAPE && completed && !found_invalid) {
                /* OuterOutline origin is the stone/grass tile, not the
                 * flood origin one tile above. WorldGen.cs 10104. */
                rc = outer_outline_place(sim, point_x, point_y, num571);
                if (rc != TR_WG_OK)
                    return rc;
                num569 = cs_sub(num569, 1);
            }
            rc = tr_shape_data_reset(sim, TR_P57_SHAPE_SLOT);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_057_wall_variety_entry(tr_worldgen_sim_t *sim)
{
    tr_worldgen_wall_variety_workspace_t workspace;

    memset(&workspace, 0, sizeof(workspace));
    return tr_worldgen_pass_057_wall_variety(sim, &workspace);
}
