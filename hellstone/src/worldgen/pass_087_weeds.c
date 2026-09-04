/* Registered pass 87: WorldGen "Weeds" lambda, WorldGen.cs 12312-12350. */

#include "terraria/worldgen_pass_087_weeds.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_GRASS = 2,
    TR_TILE_CORRUPT_GRASS = 23,
    TR_TILE_CRIMSON_GRASS = 199,
    TR_TILE_ASH_GRASS = 633,
    TR_TILE_PLANTS = 3,
    TR_TILE_CORRUPT_PLANTS = 24,
    TR_TILE_CRIMSON_PLANTS = 201,
    TR_TILE_ASH_PLANTS = 637
};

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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0
        && (w->state[id].bits & TR_STATE_ACTUATED) == 0;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

/* Tile.CopyPaintAndCoating. WorldGen.cs 12334. */
static void copy_paint_and_coating(tr_world_t *w, size_t dst, size_t src)
{
    tr_tile_color_cache_t c;

    c.color = (uint8_t)((w->state[src].bits & TR_STATE_TILE_COLOR_MASK)
                        >> TR_STATE_TILE_COLOR_SHIFT);
    c.fullbright = (w->visibility[src] & TR_VIS_TILE_FULLBRIGHT) != 0;
    c.invisible = (w->visibility[src] & TR_VIS_TILE_INVISIBLE) != 0;
    tr_worldgen_use_block_colors(w, dst, c);
}

static int place_weed(tr_worldgen_sim_t *sim, int32_t x, int32_t y_up,
                      int32_t plant, int copy_paint, size_t id, size_t id_up)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, x, y_up, plant, true, false, -1, 0);
    if (rc < 0)
        return rc;
    if (copy_paint)
        copy_paint_and_coating(sim->world, id_up, id);
    return TR_WG_OK;
}

/* WorldGen.cs 12312-12350 Pass 87 "Weeds" */
int tr_worldgen_pass_087_weeds(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num263;
    int32_t num264;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 12314-12326. PlacePumpkin / GrowPumpkin are unported. */
    if (sim->halloween)
        return TR_WG_ERR_UNIMPLEMENTED;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    tr_wg_rng_scope("Weeds");

    /* WorldGen.cs 12328-12348. */
    for (num263 = 0; num263 < max_x; num263 = cs_add(num263, 1)) {
        for (num264 = 1; num264 < max_y; num264 = cs_add(num264, 1)) {
            size_t id;
            size_t id_up;
            int32_t y_up;
            uint16_t type;

            y_up = cs_sub(num264, 1);
            if (!tr_worldgen_tile_in_array(w, num263, num264)
                || !tr_worldgen_tile_in_array(w, num263, y_up))
                return TR_WG_ERR_RANGE;

            id = tr_tile_id(w, num263, num264);
            id_up = tr_tile_id(w, num263, y_up);
            type = w->tile_type[id];

            if (type == (uint16_t)TR_TILE_GRASS && nactive_at(w, id)) {
                if (!active_at(w, id_up)) {
                    rc = place_weed(sim, num263, y_up, TR_TILE_PLANTS, 1, id,
                                    id_up);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else if (type == (uint16_t)TR_TILE_CORRUPT_GRASS
                       && nactive_at(w, id)) {
                if (!active_at(w, id_up)) {
                    rc = place_weed(sim, num263, y_up, TR_TILE_CORRUPT_PLANTS, 0,
                                    id, id_up);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else if (type == (uint16_t)TR_TILE_CRIMSON_GRASS
                       && nactive_at(w, id)) {
                if (!active_at(w, id_up)) {
                    rc = place_weed(sim, num263, y_up, TR_TILE_CRIMSON_PLANTS, 0,
                                    id, id_up);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else if (type == (uint16_t)TR_TILE_ASH_GRASS && nactive_at(w, id)
                       && !active_at(w, id_up)) {
                rc = place_weed(sim, num263, y_up, TR_TILE_ASH_PLANTS, 0, id,
                                id_up);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    return TR_WG_OK;
}
