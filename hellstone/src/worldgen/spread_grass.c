#include "terraria/worldgen_spread_grass.h"

#include "terraria/worldgen_tile_rules.h"

enum {
    TR_TILE_CORRUPT_GRASS = 23,
    TR_TILE_SUNFLOWER = 27,
    TR_TILE_HALLOW_GRASS = 109,
    TR_TILE_CRIMSON_GRASS = 199,
    TR_TILE_CORRUPT_JUNGLE_GRASS = 661,
    TR_TILE_CRIMSON_JUNGLE_GRASS = 662
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_spread(const tr_worldgen_sim_t *sim, const int32_t *grass_spread)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL || grass_spread == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int tile_id_or_throw(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return 1;
    *id = tr_tile_id(w, x, y);
    return 0;
}

static int sunflower_blocks(const tr_world_t *w, int32_t i, int32_t j,
                            int32_t grass)
{
    size_t above;
    int32_t above_type;

    if (grass != TR_TILE_CORRUPT_GRASS && grass != TR_TILE_CORRUPT_JUNGLE_GRASS
        && grass != TR_TILE_CRIMSON_GRASS
        && grass != TR_TILE_CRIMSON_JUNGLE_GRASS
        && grass != TR_TILE_HALLOW_GRASS)
        return 0;
    if (tile_id_or_throw(w, i, cs_sub(j, 1), &above) != 0)
        return -1;
    above_type = (int32_t)w->tile_type[above];
    if ((grass == TR_TILE_CORRUPT_GRASS || grass == TR_TILE_CORRUPT_JUNGLE_GRASS)
        && above_type == TR_TILE_SUNFLOWER)
        return 1;
    if ((grass == TR_TILE_CRIMSON_GRASS || grass == TR_TILE_CRIMSON_JUNGLE_GRASS)
        && above_type == TR_TILE_SUNFLOWER)
        return 1;
    if (grass == TR_TILE_HALLOW_GRASS && above_type == TR_TILE_SUNFLOWER)
        return 1;
    return 0;
}

static int evil_beach_skip(const tr_worldgen_sim_t *sim, int32_t i)
{
    int32_t num;
    int32_t max_x;
    int32_t right;

    num = TR_WORLDGEN_BEACH_DISTANCE_QUERY;
    max_x = sim->identity.max_tiles_x;
    right = cs_sub(max_x, num);
    if ((!sim->identity.tenth_anniversary
         && (double)i > (double)max_x * 0.45
         && (double)i <= (double)max_x * 0.55)
        || i < num || i >= right)
        return 1;
    return 0;
}

static int grass_not_evil(int32_t grass)
{
    return grass != TR_TILE_CRIMSON_GRASS && grass != TR_TILE_CORRUPT_GRASS
        && grass != TR_TILE_CORRUPT_JUNGLE_GRASS
        && grass != TR_TILE_CRIMSON_JUNGLE_GRASS;
}

static int grow_blocked(const tr_worldgen_sim_t *sim, int32_t j, int32_t dirt,
                        int32_t grass, size_t id)
{
    const tr_world_t *w;
    int cond_a;
    int type_ne;
    int inactive;
    int surface_dirt;

    w = sim->world;
    cond_a = sim->gen || grass_not_evil(grass);
    if (!cond_a)
        return 0;
    type_ne = (int32_t)w->tile_type[id] != dirt;
    inactive = (w->state[id].bits & TR_STATE_ACTIVE) == 0;
    surface_dirt = ((double)j >= sim->main_world_surface && dirt == 0);
    if ((type_ne || inactive || surface_dirt) && !sim->grow_grass_underground)
        return 1;
    return 0;
}

static void spread_caught(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t dirt, int32_t grass, int repeat,
                          tr_tile_color_cache_t color, int32_t *grass_spread);

static int spread_body(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                       int32_t dirt, int32_t grass, int repeat,
                       tr_tile_color_cache_t color, int32_t *grass_spread)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t k;
    int32_t l;
    int32_t m;
    int32_t n;
    size_t id;
    int flag;
    int sun;
    int solid;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (!tr_worldgen_in_world(i, j, TR_WORLDGEN_SPREAD_GRASS_FLUFF, max_x, max_y))
        return 0;
    if (tile_id_or_throw(w, i, j, &id) != 0)
        return 1;
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if ((int32_t)w->tile_type[id] != dirt)
        return 0;
    if (sim->gen && (grass == TR_TILE_CRIMSON_GRASS
                     || grass == TR_TILE_CORRUPT_GRASS)) {
        if (evil_beach_skip(sim, i))
            return 0;
    } else if (grow_blocked(sim, j, dirt, grass, id)) {
        return 0;
    }

    num2 = cs_sub(i, 1);
    num3 = cs_add(i, 2);
    num4 = cs_sub(j, 1);
    num5 = cs_add(j, 2);
    if (num2 < 0)
        num2 = 0;
    if (num3 > max_x)
        num3 = max_x;
    if (num4 < 0)
        num4 = 0;
    if (num5 > max_y)
        num5 = max_y;

    flag = 1;
    for (k = num2; k < num3; k = cs_add(k, 1)) {
        for (l = num4; l < num5; l = cs_add(l, 1)) {
            size_t nid;

            if (tile_id_or_throw(w, k, l, &nid) != 0)
                return 1;
            if ((w->state[nid].bits & TR_STATE_ACTIVE) == 0) {
                flag = 0;
            } else {
                solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[nid]);
                if (solid < 0)
                    return 1;
                if (!solid)
                    flag = 0;
            }
            if (tr_worldgen_tile_lava_with_amount(w, nid)) {
                flag = 1;
                break;
            }
        }
    }

    if (flag)
        return 0;
    if (!tr_tile_can_be_cleared_during_generation((int32_t)w->tile_type[id]))
        return 0;
    sun = sunflower_blocks(w, i, j, grass);
    if (sun < 0)
        return 1;
    if (sun)
        return 0;

    w->tile_type[id] = (uint16_t)((uint32_t)grass);
    tr_worldgen_use_block_colors(w, id, color);

    for (m = num2; m < num3; m = cs_add(m, 1)) {
        for (n = num4; n < num5; n = cs_add(n, 1)) {
            size_t nid;

            if (tile_id_or_throw(w, m, n, &nid) != 0)
                return 1;
            if ((w->state[nid].bits & TR_STATE_ACTIVE) == 0)
                continue;
            if ((int32_t)w->tile_type[nid] != dirt)
                continue;
            if (repeat && *grass_spread < TR_WORLDGEN_GRASS_SPREAD_LIMIT) {
                *grass_spread = cs_add(*grass_spread, 1);
                spread_caught(sim, m, n, dirt, grass, 1,
                              (tr_tile_color_cache_t){0, 0, 0}, grass_spread);
                *grass_spread = cs_sub(*grass_spread, 1);
            }
        }
    }
    return 0;
}

static void spread_caught(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t dirt, int32_t grass, int repeat,
                          tr_tile_color_cache_t color, int32_t *grass_spread)
{
    (void)spread_body(sim, i, j, dirt, grass, repeat, color, grass_spread);
}

int tr_worldgen_spread_grass(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                             int32_t dirt, int32_t grass, int repeat,
                             tr_tile_color_cache_t color,
                             int32_t *grass_spread)
{
    int rc;

    rc = require_spread(sim, grass_spread);
    if (rc != TR_WG_OK)
        return rc;
    spread_caught(sim, i, j, dirt, grass, repeat, color, grass_spread);
    return TR_WG_OK;
}
