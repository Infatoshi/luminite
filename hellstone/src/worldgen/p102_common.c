#include "terraria/worldgen_micro_biomes.h"

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"


#define TR_STATE_WIRE_RED UINT32_C(0x10000000)
#define TR_STATE_WIRE_BLUE UINT32_C(0x20000000)
#define TR_STATE_WIRE_GREEN UINT32_C(0x40000000)
#define TR_STATE_WIRE_YELLOW UINT32_C(0x80000000)

enum {
    SITE_P102_POINT_X = 10200,
    SITE_P102_POINT_Y = 10201
};

int32_t tr_p102_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

int32_t tr_p102_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

int tr_p102_require(const tr_worldgen_sim_t *sim)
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

int tr_p102_require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->desert_shape_points == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->desert_shape_point_cap != TR_WG20_SHAPE_POINT_CAP
        || sim->desert_shape_slot_cap != TR_WG20_SHAPE_SLOT_CAP)
        return TR_WG_ERR_INVAL;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

int tr_p102_require_standard(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_p102_random_world_point(tr_worldgen_sim_t *sim, int32_t top, int32_t right,
                               int32_t bottom, int32_t left, int32_t *ox,
                               int32_t *oy)
{
    int32_t x_hi;
    int32_t y_hi;

    x_hi = tr_p102_sub(sim->identity.max_tiles_x, right);
    y_hi = tr_p102_sub(sim->identity.max_tiles_y, bottom);
    if (left > x_hi || top > y_hi)
        return TR_WG_ERR_RANGE;
    *ox = tr_rng_next_range(&sim->gen_rand, left, x_hi, SITE_P102_POINT_X);
    *oy = tr_rng_next_range(&sim->gen_rand, top, y_hi, SITE_P102_POINT_Y);
    return TR_WG_OK;
}

int tr_p102_count_wires(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                        int32_t size, int32_t *out)
{
    const tr_world_t *w;
    int32_t i;
    int32_t j;
    int32_t n;
    size_t id;
    uint32_t bits;

    w = sim->world;
    n = 0;
    for (i = tr_p102_sub(x, size); i <= tr_p102_add(x, size);
         i = tr_p102_add(i, 1)) {
        for (j = tr_p102_sub(y, size); j <= tr_p102_add(y, size);
             j = tr_p102_add(j, 1)) {
            if (!tr_worldgen_in_world_sim(sim, i, j, 0))
                continue;
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            bits = w->state[id].bits;
            if (bits & TR_STATE_WIRE_RED)
                n = tr_p102_add(n, 1);
            if (bits & TR_STATE_WIRE_BLUE)
                n = tr_p102_add(n, 1);
            if (bits & TR_STATE_WIRE_GREEN)
                n = tr_p102_add(n, 1);
            if (bits & TR_STATE_WIRE_YELLOW)
                n = tr_p102_add(n, 1);
        }
    }
    *out = n;
    return TR_WG_OK;
}

void tr_p102_fill_general(uint8_t *valid, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        valid[i] = (uint8_t)tr_tile_sets_general_placement_tiles((int32_t)i);
}
