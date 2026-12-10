#include "terraria/worldgen_desert_entrances.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_desert.h"
#include "terraria/worldgen_desert_hive.h"

enum {
    SITE_BIOME_CHANCE = 2240,
    SITE_BIOME_KIND = 2241
};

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
    return TR_WG_OK;
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t rect_right(tr_rect_i32_t r)
{
    return cs_add(r.x, r.width);
}

static int32_t rect_bottom(tr_rect_i32_t r)
{
    return cs_add(r.y, r.height);
}

static void rect_inflate(tr_rect_i32_t *r, int32_t horizontal, int32_t vertical)
{
    r->x = cs_sub(r->x, horizontal);
    r->y = cs_sub(r->y, vertical);
    r->width = cs_add(r->width, horizontal * 2);
    r->height = cs_add(r->height, vertical * 2);
}

int tr_worldgen_desert_export_description_to_engine(
    tr_worldgen_sim_t *sim, const tr_desert_description_t *description)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (description == NULL || !description->is_valid)
        return TR_WG_ERR_INVAL;
    sim->underground_desert_location = description->combined_area;
    rect_inflate(&sim->underground_desert_location, TR_DESERT_EXPORT_INFLATE,
                 TR_DESERT_EXPORT_INFLATE);
    sim->underground_desert_hive_location = description->hive;
    return TR_WG_OK;
}

int tr_worldgen_desert_cleanup_area(tr_worldgen_sim_t *sim, tr_rect_i32_t area)
{
    int32_t i;
    int32_t j;
    int32_t i0;
    int32_t i1;
    int32_t j0;
    int32_t j1;
    int32_t max_x;
    int32_t max_y;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    i0 = cs_add(-TR_DESERT_CLEANUP_PAD, area.x);
    i1 = cs_add(rect_right(area), TR_DESERT_CLEANUP_PAD);
    j0 = cs_add(-TR_DESERT_CLEANUP_PAD, area.y);
    j1 = cs_add(rect_bottom(area), TR_DESERT_CLEANUP_PAD);
    for (i = i0; i < i1; i++) {
        for (j = j0; j < j1; j++) {
            if (i > 0 && i < max_x - 1 && j > 0 && j < max_y - 1) {
                rc = tr_worldgen_square_wall_frame(sim, i, j, true);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_world_utils_tile_frame(sim, i, j, 1);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_desert_add_structure(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                                     int32_t padding)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count >= sim->structure_cap)
        return TR_WG_ERR_OVERFLOW;
    rect_inflate(&area, padding, padding);
    sim->structures[sim->structure_count] = area;
    sim->structure_count++;
    return TR_WG_OK;
}

static int update_surface_map(tr_worldgen_sim_t *sim,
                              tr_desert_description_t *description)
{
    tr_desert_surface_map_t surface;
    int32_t start_x;
    int32_t width;
    int rc;

    start_x = cs_sub(description->combined_area.x, 5);
    width = cs_add(description->combined_area.width, 10);
    rc = tr_worldgen_desert_surface_map_from_area(sim, start_x, width, &surface);
    if (rc != TR_WG_OK)
        return rc;
    description->surface = surface;
    return TR_WG_OK;
}

int tr_worldgen_desert_biome_place(tr_worldgen_sim_t *sim, int32_t origin_x,
                                   int32_t origin_y)
{
    tr_desert_description_t description;
    tr_worldgen_desert_hive_description_t hive;
    tr_rect_i32_t area;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_desert_description_create_from_placement(sim, origin_x,
                                                              origin_y,
                                                              &description);
    if (rc != TR_WG_OK)
        return rc;
    if (!description.is_valid)
        return 0;

    rc = tr_worldgen_desert_export_description_to_engine(sim, &description);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_desert_sand_mound_place(sim, &description);
    if (rc != TR_WG_OK)
        return rc;
    rc = update_surface_map(sim, &description);
    if (rc != TR_WG_OK)
        return rc;

    /* Configuration.json ChanceOfEntrance is 0.5, not the 0.3333 field default. */
    if (!sim->identity.tenth_anniversary
        && tr_rng_next_double(&sim->gen_rand, SITE_BIOME_CHANCE) <= 0.5) {
        int32_t kind = tr_rng_next_max(&sim->gen_rand, 4, SITE_BIOME_KIND);

        rc = tr_worldgen_desert_entrance_place(sim, &description, kind);
        if (rc != TR_WG_OK)
            return rc;
    }

    hive.hive = description.hive;
    hive.block_scale = description.block_scale;
    hive.block_column_count = description.block_column_count;
    hive.block_row_count = description.block_row_count;
    rc = tr_worldgen_desert_hive_place(sim, &hive);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_desert_cleanup_area(sim, description.hive);
    if (rc != TR_WG_OK)
        return rc;
    area.x = description.combined_area.x;
    area.y = 50;
    area.width = description.combined_area.width;
    area.height = cs_sub(rect_bottom(description.combined_area), 20);
    rc = tr_worldgen_desert_add_structure(sim, area, TR_DESERT_STRUCTURE_PADDING);
    if (rc != TR_WG_OK)
        return rc;
    return 1;
}
