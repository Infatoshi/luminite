#include "terraria/tile_query.h"
#include "terraria/worldgen_structure_map.h"

#include <stdint.h>

/* StructureMap.cs 79-86: area.Inflate(padding, padding); then Add to
 * _structures and _protectedStructures. */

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

int tr_worldgen_add_protected_structure(tr_worldgen_sim_t *sim,
                                        tr_rect_i32_t area, int32_t padding)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structures == NULL || sim->protected_structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0 || sim->protected_structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count >= sim->structure_cap)
        return TR_WG_ERR_OVERFLOW;
    if (sim->protected_structure_count >= sim->protected_structure_cap)
        return TR_WG_ERR_OVERFLOW;
    area.x = cs_sub(area.x, padding);
    area.y = cs_sub(area.y, padding);
    area.width = cs_add(area.width, cs_mul(padding, 2));
    area.height = cs_add(area.height, cs_mul(padding, 2));
    sim->structures[sim->structure_count] = area;
    sim->structure_count = cs_add(sim->structure_count, 1);
    sim->protected_structures[sim->protected_structure_count] = area;
    sim->protected_structure_count = cs_add(sim->protected_structure_count, 1);
    return TR_WG_OK;
}

/* StructureMap.cs 29-47 CanPlace */
int tr_worldgen_structure_can_place(const tr_worldgen_sim_t *sim,
                                    tr_rect_i32_t area,
                                    const uint8_t *valid_tiles,
                                    size_t valid_tiles_len,
                                    int32_t padding,
                                    int *can_place)
{
    tr_rect_i32_t r;
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t k;

    if (sim == NULL || can_place == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    *can_place = 0;
    if (area.x < 0 || area.y < 0
        || area.x + area.width > sim->identity.max_tiles_x - 1
        || area.y + area.height > sim->identity.max_tiles_y - 1)
        return TR_WG_OK;

    r.x = cs_sub(area.x, padding);
    r.y = cs_sub(area.y, padding);
    r.width = cs_add(area.width, cs_mul(padding, 2));
    r.height = cs_add(area.height, cs_mul(padding, 2));

    for (i = 0; i < sim->protected_structure_count; i++) {
        tr_rect_i32_t s = sim->protected_structures[i];
        if (r.x < cs_add(s.x, s.width) && cs_add(r.x, r.width) > s.x
            && r.y < cs_add(s.y, s.height) && cs_add(r.y, r.height) > s.y)
            return TR_WG_OK;
    }

    w = sim->world;
    for (j = r.x; j < cs_add(r.x, r.width); j = cs_add(j, 1)) {
        for (k = r.y; k < cs_add(r.y, r.height); k = cs_add(k, 1)) {
            size_t id;
            uint16_t type;

            if (!tr_worldgen_tile_in_array(w, j, k))
                return TR_WG_OK;
            id = tr_tile_id(w, j, k);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                type = w->tile_type[id];
                if (valid_tiles != NULL) {
                    if ((size_t)type >= valid_tiles_len || !valid_tiles[type])
                        return TR_WG_OK;
                }
            }
        }
    }

    *can_place = 1;
    return TR_WG_OK;
}

/* StructureMap.cs 68-74 AddStructure. Inflate then append to _structures only. */
int tr_worldgen_add_structure(tr_worldgen_sim_t *sim, tr_rect_i32_t area,
                              int32_t padding)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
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
