/* Registered pass 89: WorldGen "Jungle Plants" lambda, WorldGen.cs 12376-12394.
 * PlaceJunglePlant: WorldGen.cs 33078-33198. */

#include "terraria/worldgen_pass_089_jungle_plants.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"

enum {
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_JUNGLE_PLANTS = 233,
    SITE_P89_X = 8900,
    SITE_P89_Y = 8901,
    SITE_P89_STYLE_3X2 = 8902,
    SITE_P89_STYLE_2X2 = 8903
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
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

/* WorldGen.cs 33095 / 33151: cuttable cells PlaceJunglePlant may overwrite. */
static int jungle_plant_replaceable(const tr_world_t *w, size_t id,
                                    uint16_t place_type)
{
    int32_t t;

    if (!active_at(w, id))
        return 1;
    t = (int32_t)w->tile_type[id];
    if (t == 61 || t == 62 || t == 655 || t == 69 || t == 74)
        return 1;
    if (place_type == 236 && t == 233)
        return 1;
    if (place_type == 238 && t == 233)
        return 1;
    if (t == 185 && w->state[id].frame_y == 0)
        return 1;
    return 0;
}

static void write_jungle_plant_cell(tr_world_t *w, int32_t x, int32_t y,
                                    uint16_t type, int16_t fx, int16_t fy)
{
    size_t id = tr_tile_id(w, x, y);

    /* WorldGen.cs 33124-33139 and 33173-33196: active, frameY, frameX, type. */
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->state[id].frame_y = fy;
    w->state[id].frame_x = fx;
    w->tile_type[id] = type;
}

static int kill_active_cell(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (!in_array(w, x, y))
        return TR_WG_OK;
    id = tr_tile_id(w, x, y);
    if (!active_at(w, id))
        return TR_WG_OK;
    rc = tr_worldgen_kill_tile_basic(sim, x, y);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 33078-33198 PlaceJunglePlant. */
int tr_worldgen_place_jungle_plant(tr_worldgen_sim_t *sim, int32_t x2,
                                   int32_t y2, uint16_t type, int32_t style_x,
                                   int32_t style_y)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num;
    int32_t i;
    int32_t j;
    int flag;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;

    /* WorldGen.cs 33080: styleY > 0 || type == 236 || type == 238 -> 2x2. */
    if (style_y > 0 || type == 236 || type == 238) {
        num = y2;
        if (type == 95 || type == 126)
            num = cs_add(num, 1);

        /* WorldGen.cs 33085. */
        if (x2 < 5 || x2 > cs_sub(max_x, 5) || num < 5
            || num > cs_sub(max_y, 5))
            return TR_WG_OK;

        flag = 1;
        for (i = cs_sub(x2, 1); i < cs_add(x2, 1); i = cs_add(i, 1)) {
            for (j = cs_sub(num, 1); j < cs_add(num, 1); j = cs_add(j, 1)) {
                size_t id;

                if (!in_array(w, i, j)) {
                    flag = 0;
                    continue;
                }
                id = tr_tile_id(w, i, j);
                if (!jungle_plant_replaceable(w, id, type))
                    flag = 0;
                if (type == 98 && w->liquid[id].amount > 0)
                    flag = 0;
            }

            {
                int solid;
                size_t below;
                int32_t by = cs_add(num, 1);

                solid = tr_worldgen_solid_tile(sim, i, by, 0);
                if (solid < 0)
                    return solid;
                if (!in_array(w, i, by))
                    flag = 0;
                else {
                    below = tr_tile_id(w, i, by);
                    if (!solid
                        || w->tile_type[below] != (uint16_t)TR_TILE_JUNGLE_GRASS)
                        flag = 0;
                }
            }
        }

        if (!flag)
            return TR_WG_OK;

        for (i = cs_sub(x2, 1); i < cs_add(x2, 1); i = cs_add(i, 1)) {
            for (j = cs_sub(num, 1); j < cs_add(num, 1); j = cs_add(j, 1)) {
                rc = kill_active_cell(sim, i, j);
                if (rc < 0)
                    return rc;
            }
        }

        {
            int16_t num2 = 36;
            int16_t num3;

            if (type == 236 || type == 238)
                num2 = 0;
            num3 = (int16_t)(36 * style_x);
            write_jungle_plant_cell(w, cs_sub(x2, 1), cs_sub(num, 1), type, num3,
                                    num2);
            write_jungle_plant_cell(w, x2, cs_sub(num, 1), type,
                                    (int16_t)(18 + num3), num2);
            write_jungle_plant_cell(w, cs_sub(x2, 1), num, type, num3,
                                    (int16_t)(num2 + 18));
            write_jungle_plant_cell(w, x2, num, type, (int16_t)(18 + num3),
                                    (int16_t)(num2 + 18));
        }
        return TR_WG_OK;
    }

    /* WorldGen.cs 33142-33197: 3x2. */
    if (x2 < 5 || x2 > cs_sub(max_x, 5) || y2 < 5 || y2 > cs_sub(max_y, 5))
        return TR_WG_OK;

    flag = 1;
    for (i = cs_sub(x2, 1); i < cs_add(x2, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(y2, 1); j < cs_add(y2, 1); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, i, j)) {
                flag = 0;
                continue;
            }
            id = tr_tile_id(w, i, j);
            if (!jungle_plant_replaceable(w, id, type))
                flag = 0;
        }

        {
            int solid;
            size_t below;
            int32_t by = cs_add(y2, 1);

            solid = tr_worldgen_solid_tile(sim, i, by, 0);
            if (solid < 0)
                return solid;
            if (!in_array(w, i, by))
                flag = 0;
            else {
                below = tr_tile_id(w, i, by);
                if (!solid
                    || w->tile_type[below] != (uint16_t)TR_TILE_JUNGLE_GRASS)
                    flag = 0;
            }
        }
    }

    if (!flag)
        return TR_WG_OK;

    for (i = cs_sub(x2, 1); i < cs_add(x2, 2); i = cs_add(i, 1)) {
        for (j = cs_sub(y2, 1); j < cs_add(y2, 1); j = cs_add(j, 1)) {
            rc = kill_active_cell(sim, i, j);
            if (rc < 0)
                return rc;
        }
    }

    {
        int16_t num6 = (int16_t)(54 * style_x);

        write_jungle_plant_cell(w, cs_sub(x2, 1), cs_sub(y2, 1), type, num6, 0);
        write_jungle_plant_cell(w, x2, cs_sub(y2, 1), type, (int16_t)(num6 + 18),
                                0);
        write_jungle_plant_cell(w, cs_add(x2, 1), cs_sub(y2, 1), type,
                                (int16_t)(num6 + 36), 0);
        write_jungle_plant_cell(w, cs_sub(x2, 1), y2, type, num6, 18);
        write_jungle_plant_cell(w, x2, y2, type, (int16_t)(num6 + 18), 18);
        write_jungle_plant_cell(w, cs_add(x2, 1), y2, type, (int16_t)(num6 + 36),
                                18);
    }
    return TR_WG_OK;
}

/* WorldGen.cs 12376-12394 Pass 89 "Jungle Plants". */
int tr_worldgen_pass_089_jungle_plants(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t iter_hi;
    int32_t x_hi;
    int32_t y_limit;
    int32_t num254;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 12379: Next(40, Main.maxTilesX / 2 - 40). */
    x_hi = cs_sub(max_x / 2, 40);
    if (x_hi <= 40)
        return TR_WG_ERR_RANGE;
    y_limit = cs_sub(max_y, 300);
    if (y_limit <= 0)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 12378: Main.maxTilesX * 100. */
    iter_hi = (int32_t)((uint32_t)max_x * 100u);

    for (num254 = 0; num254 < iter_hi; num254 = cs_add(num254, 1)) {
        int32_t num255;
        int32_t num256;
        size_t id;

        num255 = tr_rng_next_range(&sim->gen_rand, 40, x_hi, SITE_P89_X);
        if (sim->dungeon_side < 0)
            num255 = cs_add(num255, max_x / 2);

        num256 = tr_rng_next_max(&sim->gen_rand, y_limit, SITE_P89_Y);
        if (!in_array(w, num255, num256))
            return TR_WG_ERR_RANGE;

        /* WorldGen.cs 12384: scan down to the first active tile. */
        for (;;) {
            id = tr_tile_id(w, num255, num256);
            if (active_at(w, id) || num256 >= y_limit)
                break;
            num256 = cs_add(num256, 1);
            if (!in_array(w, num255, num256))
                return TR_WG_ERR_RANGE;
        }

        id = tr_tile_id(w, num255, num256);
        if (active_at(w, id)
            && w->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_GRASS) {
            int32_t style;

            num256 = cs_sub(num256, 1);
            if (!in_array(w, num255, num256))
                return TR_WG_ERR_RANGE;

            style = tr_rng_next_max(&sim->gen_rand, 8, SITE_P89_STYLE_3X2);
            rc = tr_worldgen_place_jungle_plant(sim, num255, num256,
                                                (uint16_t)TR_TILE_JUNGLE_PLANTS,
                                                style, 0);
            if (rc < 0)
                return rc;

            id = tr_tile_id(w, num255, num256);
            if (w->tile_type[id] != (uint16_t)TR_TILE_JUNGLE_PLANTS) {
                style = tr_rng_next_max(&sim->gen_rand, 12, SITE_P89_STYLE_2X2);
                rc = tr_worldgen_place_jungle_plant(
                    sim, num255, num256, (uint16_t)TR_TILE_JUNGLE_PLANTS, style,
                    1);
                if (rc < 0)
                    return rc;
            }
        }
    }

    return TR_WG_OK;
}
