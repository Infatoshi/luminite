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
