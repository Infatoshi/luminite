/* Registered pass 99: WorldGen "Cactus, Palm Trees, & Coral" lambda,
 * WorldGen.cs 12971-13131. */

#include "terraria/worldgen_pass_099_cactus_palm_coral.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_SAND = 53,
    TR_TILE_CACTUS = 80,
    TR_TILE_CORAL = 81,
    TR_TILE_EBONSAND = 112,
    TR_TILE_PEARLSAND = 116,
    TR_TILE_CRIMSAND = 234,
    TR_TILE_PALM = 323,
    TR_TILE_SEASHELL = 324,
    TR_TILE_SEA_OAT = 529,
    TR_TILE_OASIS_PLANT = 530,
    TR_P99_CACTUS_WATER_WIDTH = 50,
    TR_P99_CACTUS_WATER_HEIGHT = 25,
    TR_P99_CACTUS_WATER_LIMIT = 25,
    TR_P99_NUM132 = 8,
    TR_P99_NUM133 = 400,
    TR_P99_NUM138 = 380,
    SITE_P99_NUM134 = 9900,
    SITE_P99_NUM135 = 9901,
    SITE_P99_NUM136 = 9902,
    SITE_P99_NUM137 = 9903,
    SITE_P99_PALM_ROLL = 9904,
    SITE_P99_SEA_OAT_A = 9905,
    SITE_P99_SEA_OAT_B = 9906,
    SITE_P99_COL = 9907,
    SITE_P99_CORAL_OR_SHELL = 9908,
    SITE_P99_SHELL_A = 9909,
    SITE_P99_SHELL_B = 9910,
    SITE_P99_SHELL_C = 9911,
    SITE_P99_SHELL_D = 9912,
    SITE_P99_OASIS_STYLE = 9913,
    SITE_P99_SEA_OAT_FRAME = 9914,
    SITE_P99_CACTUS_SLOPE = 9915,
    SITE_P99_CACTUS_COUNT = 9916,
    SITE_P99_CACTUS_DIR = 9917,
    SITE_P99_CACTUS_HEIGHT = 9918,
    SITE_P99_PLANT_X = 9919,
    SITE_P99_PLANT_Y = 9920,
    SITE_P99_DESERT_PALM = 9921
};

_Static_assert(TR_P99_CACTUS_WATER_WIDTH == 50, "cactusWaterWidth");
_Static_assert(TR_P99_CACTUS_WATER_HEIGHT == 25, "cactusWaterHeight");
_Static_assert(TR_P99_CACTUS_WATER_LIMIT == 25, "cactusWaterLimit");
_Static_assert((int)TR_P99_NUM138 == (int)TR_WORLDGEN_BEACH_DISTANCE,
               "num138 is beachDistance");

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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && (w->state[id].bits & TR_STATE_ACTUATED) == 0;
}

static int half_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t slope_at(const tr_world_t *w, size_t id)
{
    return (int32_t)((w->state[id].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static void set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

static void set_half(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
}

static int is_sand_grow(uint16_t type)
{
    return type == TR_TILE_SAND || type == TR_TILE_EBONSAND
        || type == TR_TILE_PEARLSAND || type == TR_TILE_CRIMSAND;
}

static int is_pass_sand(uint16_t type)
{
    /* WorldGen.cs 13047: 53 / 112 / 234. Pearlsand is not in this scan. */
    return type == TR_TILE_SAND || type == TR_TILE_EBONSAND
        || type == TR_TILE_CRIMSAND;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

/*
 * INTEGRATE: replace with checkpoint_bind apply_specials for
 * GenVars.oasisPosition / oasisWidth. Copied from pass_052_oasis.c.
 */
static int load_oasis_from_checkpoint(tr_worldgen_sim_t *sim,
                                      tr_worldgen_oasis_workspace_t *ws)
{
    const tr_ck_section_t *sec;
    int32_t i;
    int found_pos;
    int found_width;

    if (!sim->has_checkpoint)
        return TR_WG_OK;
    sec = &sim->checkpoint.bin_section[1];
    found_pos = 0;
    found_width = 0;
    for (i = 0; i < sec->field_count; i = cs_add(i, 1)) {
        const tr_ck_field_t *f = &sec->fields[i];
        int32_t k;

        if (f->name == NULL)
            continue;
        if (strcmp(f->name, "GenVars.oasisPosition") == 0) {
            found_pos = cs_add(found_pos, 1);
            if (found_pos != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY)
                return TR_WG_ERR_INVAL;
            if (f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_POINT)
                    return TR_WG_ERR_INVAL;
                ws->position_x[k] = f->value.u.seq.items[k].u.point.x;
                ws->position_y[k] = f->value.u.seq.items[k].u.point.y;
            }
        }
        if (strcmp(f->name, "GenVars.oasisWidth") == 0) {
            found_width = cs_add(found_width, 1);
            if (found_width != 1)
                return TR_WG_ERR_INVAL;
            if (f->value.kind != TR_CK_KIND_ARRAY)
                return TR_WG_ERR_INVAL;
            if (f->value.n != TR_OASIS_MAX)
                return TR_WG_ERR_INVAL;
            if (f->value.n > 0 && f->value.u.seq.items == NULL)
                return TR_WG_ERR_INVAL;
            for (k = 0; k < f->value.n; k = cs_add(k, 1)) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_I32)
                    return TR_WG_ERR_INVAL;
                ws->width[k] = f->value.u.seq.items[k].u.i32;
            }
        }
    }
    if (found_pos != 1 || found_width != 1)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

/* WorldGen.cs 40793-40797. OOB cells add 0; desert columns stay in-world. */
static int cactus_water_sum(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int32_t *out)
{
    const tr_world_t *w = sim->world;
    int32_t k;
    int32_t l;
    int32_t sum = 0;

    for (k = cs_sub(x, TR_P99_CACTUS_WATER_WIDTH);
         k < cs_add(x, TR_P99_CACTUS_WATER_WIDTH); k = cs_add(k, 1)) {
        for (l = cs_sub(y, TR_P99_CACTUS_WATER_HEIGHT);
             l < cs_add(y, TR_P99_CACTUS_WATER_HEIGHT); l = cs_add(l, 1)) {
            size_t id;

            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            sum = cs_add(sum, (int32_t)w->liquid[id].amount);
        }
    }
    *out = sum;
    return TR_WG_OK;
}

/* WorldGen.cs 30657-30669 RollRandomSeaShellStyle. */
static int32_t roll_random_sea_shell_style(tr_rng_stream_t *rng)
{
    int32_t result;

    result = tr_rng_next_max(rng, 2, SITE_P99_SHELL_A);
    if (tr_rng_next_max(rng, 10, SITE_P99_SHELL_B) == 0)
        result = 2;
    if (tr_rng_next_max(rng, 10, SITE_P99_SHELL_C) == 0)
        result = 3;
    if (tr_rng_next_max(rng, 50, SITE_P99_SHELL_D) == 0)
        result = 4;
    return result;
}

/* WorldGen.cs 32856-32880 OasisPlantWaterCheck. boost stays false. */
static int oasis_plant_water_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                   int *ok)
{
    const tr_world_t *w = sim->world;
    int32_t num = 45;
    int32_t num2 = 20;
    int32_t num3 = 20;
    int32_t num4 = 0;
    int32_t i;
    int32_t max_x = sim->identity.max_tiles_x;

    *ok = 0;
    for (i = cs_sub(x, num); i <= cs_add(x, num); i = cs_add(i, 1)) {
        int32_t j;

        if (x <= TR_WORLDGEN_BEACH_DISTANCE
            || x >= cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE))
            continue;
        for (j = cs_sub(y, num2); j <= cs_add(y, num2); j = cs_add(j, 1)) {
            int solid;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0) || !in_array(w, i, j))
                continue;
            solid = tr_worldgen_solid_tile(sim, i, j, 0);
            if (solid < 0)
                return solid;
            if (!solid)
                num4 = cs_add(num4, (int32_t)w->liquid[tr_tile_id(w, i, j)].amount);
        }
    }
    if (num4 / 255 >= num3)
        *ok = 1;
    return TR_WG_OK;
}

/* WorldGen.cs 41965-42002 SeaOatWaterCheck. */
static int sea_oat_water_check(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int *ok)
{
    const tr_world_t *w = sim->world;
    int32_t num = 45;
    int32_t num2 = 20;
    int32_t num3 = 20;
    int32_t num4 = -1;
    int32_t num5;
    int32_t num6 = 0;
    int flag = 0;
    int32_t i;
    int32_t max_x = sim->identity.max_tiles_x;

    *ok = 0;
    num5 = cs_add(num, 1);
    if (x <= TR_WORLDGEN_BEACH_DISTANCE
        || x >= cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE)) {
        flag = 1;
        num4 = 40;
        num = 65;
        num2 = cs_add(num2, 5);
    }
    (void)num4;
    for (i = cs_sub(x, num); i <= cs_add(x, num); i = cs_add(i, 1)) {
        int32_t j;

        for (j = cs_sub(y, num2); j <= cs_add(y, num2); j = cs_add(j, 1)) {
            int solid;

            if (!tr_worldgen_in_world_sim(sim, i, j, 0) || !in_array(w, i, j))
                continue;
            solid = tr_worldgen_solid_tile(sim, i, j, 0);
            if (solid < 0)
                return solid;
            if (!solid && w->liquid[tr_tile_id(w, i, j)].amount > 0) {
                int32_t num7;

                num6 = cs_add(num6, (int32_t)w->liquid[tr_tile_id(w, i, j)].amount);
                num7 = i - x;
                if (num7 < 0)
                    num7 = cs_sub(0, num7);
                if (num7 < num5)
                    num5 = num7;
            }
        }
    }
    if (num6 / 255 >= num3) {
        *ok = flag ? 0 : 1;
        return TR_WG_OK;
    }
    *ok = flag ? 1 : 0;
    return TR_WG_OK;
}

/* WorldGen.cs 32883-32938 PlaceOasisPlant. Next(9) is drawn first. */
static int place_oasis_plant(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             uint16_t type)
{
    tr_wg_rng_scope("PlaceOasisPlant");
    tr_world_t *w = sim->world;
    int32_t num;
    int32_t num2 = 0;
    int32_t i;
    int flag = 1;
    int water_ok = 0;
    int rc;
    int16_t num3;
    int16_t num4;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;

    num = tr_rng_next_max(&sim->gen_rand, 9, SITE_P99_OASIS_STYLE);
    if (x < TR_WORLDGEN_BEACH_DISTANCE
        || x > cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE) || y < 5
        || y > cs_sub(max_y, 5))
        return TR_WG_OK;
    for (i = cs_sub(x, 1); i < cs_add(x, 2); i = cs_add(i, 1)) {
        int32_t j;
        int solid;
        size_t floor_id;

        for (j = cs_sub(y, 1); j < cs_add(y, 1); j = cs_add(j, 1)) {
            size_t id;

            if (!in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id) && w->tile_type[id] != TR_TILE_SEA_OAT)
                flag = 0;
            if (w->liquid[id].amount > 0)
                flag = 0;
        }
        if (!in_array(w, i, cs_add(y, 1)))
            return TR_WG_ERR_RANGE;
        solid = tr_worldgen_solid_tile(sim, i, cs_add(y, 1), 0);
        if (solid < 0)
            return solid;
        floor_id = tr_tile_id(w, i, cs_add(y, 1));
        if (!solid
            || !tr_tile_sets_conversion_sand((int32_t)w->tile_type[floor_id]))
            flag = 0;
    }
    if (!flag)
        return TR_WG_OK;
    rc = oasis_plant_water_check(sim, x, y, &water_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!water_ok)
        return TR_WG_OK;
    num3 = (int16_t)(54 * num);
    num4 = (int16_t)(36 * num2);
    {
        size_t a = tr_tile_id(w, cs_sub(x, 1), cs_sub(y, 1));
        size_t b = tr_tile_id(w, x, cs_sub(y, 1));
        size_t c = tr_tile_id(w, cs_add(x, 1), cs_sub(y, 1));
        size_t d = tr_tile_id(w, cs_sub(x, 1), y);
        size_t e = tr_tile_id(w, x, y);
        size_t f = tr_tile_id(w, cs_add(x, 1), y);

        set_active(w, a, 1);
        w->state[a].frame_y = num4;
        w->state[a].frame_x = num3;
        w->tile_type[a] = type;
        set_active(w, b, 1);
        w->state[b].frame_y = num4;
        w->state[b].frame_x = (int16_t)(num3 + 18);
        w->tile_type[b] = type;
        set_active(w, c, 1);
        w->state[c].frame_y = num4;
        w->state[c].frame_x = (int16_t)(num3 + 36);
        w->tile_type[c] = type;
        set_active(w, d, 1);
        w->state[d].frame_y = (int16_t)(num4 + 18);
        w->state[d].frame_x = num3;
        w->tile_type[d] = type;
        set_active(w, e, 1);
        w->state[e].frame_y = (int16_t)(num4 + 18);
        w->state[e].frame_x = (int16_t)(num3 + 18);
        w->tile_type[e] = type;
        set_active(w, f, 1);
        w->state[f].frame_y = (int16_t)(num4 + 18);
        w->state[f].frame_x = (int16_t)(num3 + 36);
        w->tile_type[f] = type;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 42005-42023 PlantSeaOat. *planted is the oracle bool. */
static int plant_sea_oat(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         int *planted)
{
    tr_wg_rng_scope("PlantSeaOat");
    tr_world_t *w = sim->world;
    size_t id;
    size_t below;
    int allow;
    int water_ok = 0;
    int rc;

    *planted = 0;
    if (!in_array(w, x, y) || !in_array(w, x, cs_add(y, 1)))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    below = tr_tile_id(w, x, cs_add(y, 1));
    if (w->wall_type[id] > 0 || active_at(w, id) || w->liquid[id].amount > 0)
        return TR_WG_OK;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, cs_add(y, 1));
    if (allow < 0)
        return allow;
    if (!allow)
        return TR_WG_OK;
    if (!tr_tile_sets_conversion_sand((int32_t)w->tile_type[below]))
        return TR_WG_OK;
    rc = sea_oat_water_check(sim, x, y, &water_ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!water_ok)
        return TR_WG_OK;
    set_active(w, id, 1);
    set_slope(w, id, 0);
    set_half(w, id, 0);
    w->tile_type[id] = TR_TILE_SEA_OAT;
    w->state[id].frame_x = (int16_t)(tr_rng_next_max(&sim->gen_rand, 5,
                                                     SITE_P99_SEA_OAT_FRAME)
                                     * 18);
    w->state[id].frame_y = 0;
    *planted = 1;
    return TR_WG_OK;
}

/* WorldGen.cs 42039-42047 GrowSeaOat. Oracle bool is always false. */
static int grow_sea_oat(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;

    if (!in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (w->state[id].frame_x < 180)
        w->state[id].frame_x = (int16_t)(w->state[id].frame_x + 90);
    return TR_WG_OK;
}

static int maybe_grow_sea_oats(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int planted = 0;
    int rc;

    rc = plant_sea_oat(sim, x, y, &planted);
    if (rc != TR_WG_OK)
        return rc;
    if (planted) {
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P99_SEA_OAT_A) == 0) {
            rc = grow_sea_oat(sim, x, y);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P99_SEA_OAT_B) == 0) {
            rc = grow_sea_oat(sim, x, y);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return place_oasis_plant(sim, x, y, TR_TILE_OASIS_PLANT);
}

/* WorldGen.cs 40785-40943 GrowCactus. */
static int grow_cactus(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_wg_rng_scope("GrowCactus");
    tr_world_t *w = sim->world;
    int32_t num = j;
    int32_t num2 = i;
    size_t id;
    size_t above;
    int32_t num3 = 0;
    int rc;

    if (!in_array(w, i, j) || !in_array(w, i, cs_sub(j, 1)))
        return TR_WG_OK;
    id = tr_tile_id(w, i, j);
    above = tr_tile_id(w, i, cs_sub(j, 1));
    /* WorldGen.cs 40788. */
    if (!nactive_at(w, id) || half_at(w, id)
        || (!sim->gen && slope_at(w, id) != 0)
        || w->liquid[above].amount > 0
        || (w->tile_type[id] != TR_TILE_SAND
            && w->tile_type[id] != TR_TILE_CACTUS
            && w->tile_type[id] != TR_TILE_CRIMSAND
            && w->tile_type[id] != TR_TILE_EBONSAND
            && w->tile_type[id] != TR_TILE_PEARLSAND))
        return TR_WG_OK;

    rc = cactus_water_sum(sim, i, j, &num3);
    if (rc != TR_WG_OK)
        return rc;
    if ((!sim->identity.remix || !((double)j > sim->main_world_surface))
        && num3 / 255 > TR_P99_CACTUS_WATER_LIMIT)
        return TR_WG_OK;

    if (is_sand_grow(w->tile_type[id])) {
        int32_t num4 = 0;
        int32_t num5 = 0;
        int32_t m;
        size_t left_up;
        size_t right_up;

        if (!in_array(w, cs_sub(i, 1), cs_sub(j, 1))
            || !in_array(w, cs_add(i, 1), cs_sub(j, 1)))
            return TR_WG_OK;
        left_up = tr_tile_id(w, cs_sub(i, 1), cs_sub(j, 1));
        right_up = tr_tile_id(w, cs_add(i, 1), cs_sub(j, 1));
        if (active_at(w, above) || active_at(w, left_up)
            || active_at(w, right_up))
            return TR_WG_OK;
        for (m = cs_sub(i, 6); m <= cs_add(i, 6); m = cs_add(m, 1)) {
            int32_t n;

            for (n = cs_sub(j, 3); n <= cs_add(j, 1); n = cs_add(n, 1)) {
                size_t cid;

                if (!in_array(w, m, n))
                    continue;
                cid = tr_tile_id(w, m, n);
                if (!active_at(w, cid))
                    continue;
                if (w->tile_type[cid] == TR_TILE_CACTUS) {
                    num4 = cs_add(num4, 1);
                    if (num4 >= 4)
                        return TR_WG_OK;
                }
                if (is_sand_grow(w->tile_type[cid]))
                    num5 = cs_add(num5, 1);
            }
        }
        if (num5 > 10) {
            if (sim->gen
                && tr_rng_next_max(&sim->gen_rand, 2, SITE_P99_CACTUS_SLOPE)
                    == 0)
                set_slope(w, id, 0);
            set_active(w, above, 1);
            w->tile_type[above] = TR_TILE_CACTUS;
            rc = tr_worldgen_square_tile_frame(sim, i, cs_sub(j, 1), 1);
            if (rc < 0)
                return rc;
        }
        return TR_WG_OK;
    }
    if (w->tile_type[id] != TR_TILE_CACTUS)
        return TR_WG_OK;

    while (in_array(w, num2, num) && active_at(w, tr_tile_id(w, num2, num))
           && w->tile_type[tr_tile_id(w, num2, num)] == TR_TILE_CACTUS) {
        num = cs_add(num, 1);
        if (!in_array(w, num2, num))
            break;
        if (!active_at(w, tr_tile_id(w, num2, num))
            || w->tile_type[tr_tile_id(w, num2, num)] != TR_TILE_CACTUS) {
            if (in_array(w, cs_sub(num2, 1), num)
                && in_array(w, cs_sub(num2, 1), cs_sub(num, 1))
                && active_at(w, tr_tile_id(w, cs_sub(num2, 1), num))
                && w->tile_type[tr_tile_id(w, cs_sub(num2, 1), num)]
                    == TR_TILE_CACTUS
                && active_at(w, tr_tile_id(w, cs_sub(num2, 1),
                                           cs_sub(num, 1)))
                && w->tile_type[tr_tile_id(w, cs_sub(num2, 1),
                                           cs_sub(num, 1))]
                    == TR_TILE_CACTUS
                && num2 >= i)
                num2 = cs_sub(num2, 1);
            if (in_array(w, cs_add(num2, 1), num)
                && in_array(w, cs_add(num2, 1), cs_sub(num, 1))
                && active_at(w, tr_tile_id(w, cs_add(num2, 1), num))
                && w->tile_type[tr_tile_id(w, cs_add(num2, 1), num)]
                    == TR_TILE_CACTUS
                && active_at(w, tr_tile_id(w, cs_add(num2, 1),
                                           cs_sub(num, 1)))
                && w->tile_type[tr_tile_id(w, cs_add(num2, 1),
                                           cs_sub(num, 1))]
                    == TR_TILE_CACTUS
                && num2 <= i)
                num2 = cs_add(num2, 1);
        }
    }
    num = cs_sub(num, 1);
    {
        int32_t num6 = cs_sub(num, j);
        int32_t num7 = cs_sub(i, num2);
        int32_t num8;
        int32_t num9 = 0;
        int32_t num10;

        num2 = cs_sub(i, num7);
        num = j;
        num8 = cs_sub(11, num6);
        for (num10 = cs_sub(num2, 2); num10 <= cs_add(num2, 2);
             num10 = cs_add(num10, 1)) {
            int32_t num11;

            for (num11 = cs_sub(num, num8); num11 <= cs_add(num, num6);
                 num11 = cs_add(num11, 1)) {
                if (in_array(w, num10, num11)
                    && active_at(w, tr_tile_id(w, num10, num11))
                    && w->tile_type[tr_tile_id(w, num10, num11)]
                        == TR_TILE_CACTUS)
                    num9 = cs_add(num9, 1);
            }
        }
        if (sim->identity.drunk) {
            if (num9 >= tr_rng_next_range(&sim->gen_rand, 11, 20,
                                          SITE_P99_CACTUS_COUNT))
                return TR_WG_OK;
        } else if (num9 >= tr_rng_next_range(&sim->gen_rand, 11, 13,
                                             SITE_P99_CACTUS_COUNT)) {
            return TR_WG_OK;
        }
        num2 = i;
        num = j;
        if (num7 == 0) {
            if (num6 == 0) {
                size_t up = tr_tile_id(w, num2, cs_sub(num, 1));

                if (!active_at(w, up)) {
                    set_active(w, up, 1);
                    w->tile_type[up] = TR_TILE_CACTUS;
                    rc = tr_worldgen_square_tile_frame(sim, num2,
                                                       cs_sub(num, 1), 1);
                    if (rc < 0)
                        return rc;
                }
                return TR_WG_OK;
            }
            {
                int flag = 0;
                int flag2 = 0;
                size_t up = tr_tile_id(w, num2, cs_sub(num, 1));
                int32_t num12;

                if (active_at(w, up) && w->tile_type[up] == TR_TILE_CACTUS) {
                    if (!in_array(w, cs_sub(num2, 2), cs_add(num, 1)))
                        return TR_WG_OK;
                    if (!active_at(w, tr_tile_id(w, cs_sub(num2, 1), num))
                        && !active_at(w, tr_tile_id(w, cs_sub(num2, 2),
                                                    cs_add(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_sub(num2, 1),
                                                    cs_sub(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_sub(num2, 1),
                                                    cs_add(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_sub(num2, 2), num)))
                        flag = 1;
                    if (!in_array(w, cs_add(num2, 2), cs_add(num, 1)))
                        return TR_WG_OK;
                    if (!active_at(w, tr_tile_id(w, cs_add(num2, 1), num))
                        && !active_at(w, tr_tile_id(w, cs_add(num2, 2),
                                                    cs_add(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_add(num2, 1),
                                                    cs_sub(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_add(num2, 1),
                                                    cs_add(num, 1)))
                        && !active_at(w, tr_tile_id(w, cs_add(num2, 2), num)))
                        flag2 = 1;
                }
                num12 = tr_rng_next_max(&sim->gen_rand, 3, SITE_P99_CACTUS_DIR);
                if (num12 == 0 && flag) {
                    size_t left = tr_tile_id(w, cs_sub(num2, 1), num);

                    set_active(w, left, 1);
                    w->tile_type[left] = TR_TILE_CACTUS;
                    rc = tr_worldgen_square_tile_frame(sim, cs_sub(num2, 1),
                                                       num, 1);
                    if (rc < 0)
                        return rc;
                } else if (num12 == 1 && flag2) {
                    size_t right = tr_tile_id(w, cs_add(num2, 1), num);

                    set_active(w, right, 1);
                    w->tile_type[right] = TR_TILE_CACTUS;
                    rc = tr_worldgen_square_tile_frame(sim, cs_add(num2, 1),
                                                       num, 1);
                    if (rc < 0)
                        return rc;
                } else {
                    size_t up2;
                    size_t ur;

                    if (num6 >= tr_rng_next_range(&sim->gen_rand, 2, 8,
                                                  SITE_P99_CACTUS_HEIGHT))
                        return TR_WG_OK;
                    if (!in_array(w, cs_add(num2, 1), cs_sub(num, 1)))
                        return TR_WG_OK;
                    /* WorldGen.cs 40921-40924 discarded type==80 read. */
                    ur = tr_tile_id(w, cs_add(num2, 1), cs_sub(num, 1));
                    up2 = tr_tile_id(w, num2, cs_sub(num, 1));
                    if ((!active_at(w, ur)
                         || w->tile_type[ur] != TR_TILE_CACTUS)
                        && !active_at(w, up2)) {
                        set_active(w, up2, 1);
                        w->tile_type[up2] = TR_TILE_CACTUS;
                        rc = tr_worldgen_square_tile_frame(sim, num2,
                                                           cs_sub(num, 1), 1);
                        if (rc < 0)
                            return rc;
                    }
                }
            }
        } else if (!in_array(w, num2, cs_sub(num, 2))
                   || !in_array(w, cs_add(num2, num7), cs_sub(num, 1))
                   || !in_array(w, cs_sub(num2, num7), cs_sub(num, 1))) {
            return TR_WG_OK;
        } else {
            size_t up = tr_tile_id(w, num2, cs_sub(num, 1));
            size_t up2 = tr_tile_id(w, num2, cs_sub(num, 2));
            size_t side = tr_tile_id(w, cs_add(num2, num7), cs_sub(num, 1));
            size_t back = tr_tile_id(w, cs_sub(num2, num7), cs_sub(num, 1));

            if (!active_at(w, up) && !active_at(w, up2) && !active_at(w, side)
                && active_at(w, back)
                && w->tile_type[back] == TR_TILE_CACTUS) {
                set_active(w, up, 1);
                w->tile_type[up] = TR_TILE_CACTUS;
                rc = tr_worldgen_square_tile_frame(sim, num2, cs_sub(num, 1),
                                                   1);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 38951-38958 PlantCactus. */
static int plant_cactus(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_wg_rng_scope("PlantCactus");
    int32_t k;
    int rc;

    rc = grow_cactus(sim, i, j);
    if (rc != TR_WG_OK)
        return rc;
    for (k = 0; k < 150; k = cs_add(k, 1)) {
        int32_t i2;
        int32_t j2;

        i2 = tr_rng_next_range(&sim->gen_rand, cs_sub(i, 1), cs_add(i, 2),
                               SITE_P99_PLANT_X);
        j2 = tr_rng_next_range(&sim->gen_rand, cs_sub(j, 10), cs_add(j, 2),
                               SITE_P99_PLANT_Y);
        rc = grow_cactus(sim, i2, j2);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int grow_palm_ignore(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int grown = 0;

    return tr_worldgen_grow_palm_tree(sim, x, y, &grown);
}

static int place_coral_or_shell(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int coral)
{
    int rc;
    int32_t style = 0;

    if (coral) {
        rc = tr_worldgen_place_tile(sim, x, y, TR_TILE_CORAL, true, false, -1,
                                    0);
    } else {
        style = roll_random_sea_shell_style(&sim->gen_rand);
        rc = tr_worldgen_place_tile(sim, x, y, TR_TILE_SEASHELL, true, false, -1,
                                    style);
    }
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int handle_beach_column_hit(tr_worldgen_sim_t *sim, int32_t num151,
                                   int32_t num152, int *stop_y)
{
    const tr_world_t *w = sim->world;
    size_t a;
    size_t b;
    size_t c;
    int rc;

    *stop_y = 0;
    if (!in_array(w, num151, cs_sub(num152, 4)))
        return TR_WG_ERR_RANGE;
    a = tr_tile_id(w, num151, cs_sub(num152, 2));
    b = tr_tile_id(w, num151, cs_sub(num152, 3));
    c = tr_tile_id(w, num151, cs_sub(num152, 4));
    if (w->liquid[a].amount == 255 && w->liquid[b].amount == 255
        && w->liquid[c].amount == 255) {
        if (tr_rng_next_max(&sim->gen_rand, 2, SITE_P99_CORAL_OR_SHELL) == 0)
            rc = place_coral_or_shell(sim, num151, cs_sub(num152, 1), 1);
        else
            rc = place_coral_or_shell(sim, num151, cs_sub(num152, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        *stop_y = 1;
        return TR_WG_OK;
    }
    if (w->liquid[a].amount == 0
        && (double)num152 < sim->main_world_surface) {
        rc = place_coral_or_shell(sim, num151, cs_sub(num152, 1), 0);
        if (rc != TR_WG_OK)
            return rc;
        *stop_y = 1;
    }
    return TR_WG_OK;
}

static int handle_desert_column_hit(tr_worldgen_sim_t *sim, int32_t num151,
                                    int32_t num152)
{
    int32_t water = 0;
    int rc;

    /* WorldGen.cs 13078-13093. remixWorldGen is fail-closed above. */
    rc = cactus_water_sum(sim, num151, num152, &water);
    if (rc != TR_WG_OK)
        return rc;
    if (water / 255 > TR_P99_CACTUS_WATER_LIMIT) {
        if (tr_rng_next_max(&sim->gen_rand, 4, SITE_P99_DESERT_PALM) == 0)
            return grow_palm_ignore(sim, num151, num152);
        return TR_WG_OK;
    }
    return plant_cactus(sim, num151, num152);
}

int tr_worldgen_pass_099_cactus_palm_coral(
    tr_worldgen_sim_t *sim, tr_worldgen_oasis_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t num132 = TR_P99_NUM132;
    int32_t num133 = TR_P99_NUM133;
    int32_t num134;
    int32_t num135;
    int32_t num136;
    int32_t num137;
    int32_t num138 = TR_P99_NUM138;
    int32_t num139;
    int32_t num147;
    int rc;

    tr_wg_rng_scope("Pass99");
    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = load_oasis_from_checkpoint(sim, workspace);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->num_oasis < 0 || sim->num_oasis > TR_OASIS_MAX)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 12974-12980. num132 remix branch is fail-closed. */
    num134 = tr_rng_next_range(&sim->gen_rand, 3, 13, SITE_P99_NUM134);
    num135 = tr_rng_next_range(&sim->gen_rand, 3, 13, SITE_P99_NUM135);
    num136 = tr_rng_next_range(&sim->gen_rand, 2, 6, SITE_P99_NUM136);
    num137 = tr_rng_next_range(&sim->gen_rand, 2, 6, SITE_P99_NUM137);
    (void)num136;
    (void)num137;

    for (num139 = 0; num139 < sim->num_oasis; num139 = cs_add(num139, 1)) {
        int32_t num140;
        int32_t num141;
        int32_t ox = workspace->position_x[num139];
        int32_t oy = workspace->position_y[num139];

        num140 = tr_f64_to_i32((double)workspace->width[num139] * 1.5);
        for (num141 = cs_sub(ox, num140); num141 <= cs_add(ox, num140);
             num141 = cs_add(num141, 1)) {
            int32_t num142;

            for (num142 = cs_sub(oy, TR_OASIS_HEIGHT);
                 num142 <= cs_add(oy, TR_OASIS_HEIGHT);
                 num142 = cs_add(num142, 1)) {
                double num143 = 1.0;
                int32_t num144 = 8;
                int32_t num145;

                for (num145 = cs_sub(num141, num144);
                     num145 <= cs_add(num141, num144);
                     num145 = cs_add(num145, 1)) {
                    int32_t num146;

                    for (num146 = cs_sub(num142, num144);
                         num146 <= cs_add(num142, num144);
                         num146 = cs_add(num146, 1)) {
                        size_t pid;

                        if (!tr_worldgen_in_world_sim(sim, num145, num146, 0)
                            || !in_array(w, num145, num146))
                            continue;
                        pid = tr_tile_id(w, num145, num146);
                        if (active_at(w, pid)
                            && w->tile_type[pid] == TR_TILE_PALM)
                            num143 = 0.13;
                    }
                }
                if (tr_rng_next_double(&sim->gen_rand, SITE_P99_PALM_ROLL)
                    < num143) {
                    rc = grow_palm_ignore(sim, num141, num142);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = maybe_grow_sea_oats(sim, num141, num142);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    for (num147 = 0; num147 < 3; num147 = cs_add(num147, 1)) {
        int32_t num148;
        int32_t num149;
        int flag3;
        int32_t max_value4;
        double num150;
        int32_t num151;

        switch (num147) {
        default:
            num148 = 5;
            num149 = num138;
            flag3 = 0;
            max_value4 = num134;
            break;
        case 1:
            num148 = num133;
            num149 = cs_sub(max_x, num133);
            flag3 = 1;
            max_value4 = num132;
            break;
        case 2:
            num148 = cs_sub(max_x, num138);
            num149 = cs_sub(max_x, 5);
            flag3 = 0;
            max_value4 = num135;
            break;
        }
        num150 = sim->main_world_surface - 1.0;
        for (num151 = num148; num151 < num149; num151 = cs_add(num151, 1)) {
            if (tr_rng_next_max(&sim->gen_rand, max_value4, SITE_P99_COL)
                == 0) {
                int32_t num152;

                for (num152 = 0; (double)num152 < num150;
                     num152 = cs_add(num152, 1)) {
                    size_t id;
                    size_t above;

                    rc = tile_id_at(w, num151, num152, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!active_at(w, id) || !is_pass_sand(w->tile_type[id]))
                        continue;
                    if (!in_array(w, num151, cs_sub(num152, 1)))
                        return TR_WG_ERR_RANGE;
                    above = tr_tile_id(w, num151, cs_sub(num152, 1));
                    if (active_at(w, above) || w->wall_type[above] != 0)
                        continue;
                    if (flag3) {
                        rc = handle_desert_column_hit(sim, num151, num152);
                        if (rc != TR_WG_OK)
                            return rc;
                    } else {
                        int stop_y = 0;

                        rc = handle_beach_column_hit(sim, num151, num152,
                                                     &stop_y);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (stop_y)
                            break;
                    }
                }
            } else {
                int32_t num159;

                for (num159 = 0; (double)num159 < num150;
                     num159 = cs_add(num159, 1)) {
                    rc = maybe_grow_sea_oats(sim, num151, num159);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}
