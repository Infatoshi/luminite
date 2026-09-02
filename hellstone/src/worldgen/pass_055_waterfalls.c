#include "terraria/worldgen_pass_055_waterfalls.h"

#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P55_EDGE = 20,
    TR_P55_TILE_LIVING_WOOD = 191,
    TR_P55_TILE_SPIKE = 48,
    TR_P55_TILE_WOODEN_SPIKE = 232,
    TR_P55_TILE_OBSIDIAN_BRICK = 75,
    TR_P55_TILE_HELLSTONE_BRICK = 76,
    TR_P55_SPAN_MIN = 8,
    TR_P55_SPAN_MAX = 20,
    TR_P55_BRICK_ROLL = 10,
    SITE_P55_SPAN_UP = 5500,
    SITE_P55_SPAN_DOWN = 5501,
    SITE_P55_BRICK = 5502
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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P55_TILE_LIVING_WOOD
        || sim->tile_solid_top_len <= TR_P55_TILE_LIVING_WOOD)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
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

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tr_tile_id(w, x, y)].amount;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

/*
 * INTEGRATE: replace with tr_worldgen_pound_tile (worldgen_tile_core.c).
 * WorldGen.PoundTile, WorldGen.cs 59835-59861.
 * WorldGen.CanPoundTile, WorldGen.cs 59749-59806, is already
 * tr_worldgen_can_pound_tile in worldgen_tile_core.h.
 * WorldGen.gen is true during worldgen, so KillTile / SoundEngine /
 * SquareTileFrame are skipped.
 */
static int pound_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int can;

    can = tr_worldgen_can_pound_tile(sim, i, j);
    if (can < 0)
        return can;
    if (!can)
        return 0;
    w = sim->world;
    if (!in_array(w, i, j))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, i, j);
    /* Tile.halfBrick setter, Tile.cs 577-583. Only the half bit. */
    if (!tile_half(w, i, j))
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    return 1;
}

int tr_worldgen_pass_055_waterfalls(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t num574;
    int32_t num580;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    x_hi = cs_sub(max_x, TR_P55_EDGE);
    y_hi = cs_sub(max_y, TR_P55_EDGE);

    /* WorldGen.cs 10014 Main.tileSolid[191] = false. Living Wood. */
    sim->tile_solid[TR_P55_TILE_LIVING_WOOD] = 0;

    /*
     * WorldGen.cs 10012-10037 pass lambda first scan. Outer x, inner y.
     * progress.Set is skipped. SolidTile is tr_worldgen_solid_tile
     * (tile_query.h), WorldGen.cs 51917. genRand.Next(8, 20) then
     * Next(8, 20) only after the full SolidTile / inactive / liquid gate.
     * Type 75/76 then Next(10) even if flag35 is already false.
     */
    for (num574 = TR_P55_EDGE; num574 < x_hi; num574 = cs_add(num574, 1)) {
        int32_t num576;

        for (num576 = TR_P55_EDGE; num576 < y_hi;
             num576 = cs_add(num576, 1)) {
            int solid;
            int solid_below;
            int flag35;
            int32_t num577;
            int32_t num578;
            int32_t num579;
            uint16_t center_type;

            /* WorldGen.SolidTile(num574, num576), noDoors default false. */
            solid = tr_worldgen_solid_tile(sim, num574, num576, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            if (!solid)
                continue;
            if (!in_array(w, cs_sub(num574, 1), num576)
                || !in_array(w, cs_add(num574, 1), num576)
                || !in_array(w, num574, cs_add(num576, 1)))
                return TR_WG_ERR_RANGE;
            /* Short-circuit: !tile[x-1].active() then SolidTile(x, y+1). */
            if (tile_active(w, cs_sub(num574, 1), num576))
                continue;
            solid_below = tr_worldgen_solid_tile(sim, num574,
                                                 cs_add(num576, 1), 0);
            if (solid_below < 0)
                return TR_WG_ERR_INVAL;
            if (!solid_below)
                continue;
            if (tile_active(w, cs_add(num574, 1), num576))
                continue;
            if (tile_liquid(w, cs_sub(num574, 1), num576) == 0
                && tile_liquid(w, cs_add(num574, 1), num576) == 0)
                continue;

            flag35 = 1;
            /* WorldGen.cs 10021-10024 genRand.Next(8, 20) twice. */
            rc = next_range_or_throw(&sim->gen_rand, TR_P55_SPAN_MIN,
                                     TR_P55_SPAN_MAX, SITE_P55_SPAN_UP,
                                     &num577);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, TR_P55_SPAN_MIN,
                                     TR_P55_SPAN_MAX, SITE_P55_SPAN_DOWN,
                                     &num578);
            if (rc != TR_WG_OK)
                return rc;
            num577 = cs_sub(num576, num577);
            num578 = cs_add(num578, num576);
            for (num579 = num577; num579 <= num578;
                 num579 = cs_add(num579, 1)) {
                if (!in_array(w, num574, num579))
                    return TR_WG_ERR_RANGE;
                /* Tile.halfBrick getter, Tile.cs 575. Scan does not break. */
                if (tile_half(w, num574, num579))
                    flag35 = 0;
            }

            center_type = tile_type_at(w, num574, num576);
            /* WorldGen.cs 10030: type 75/76 still draws Next(10). */
            if (center_type == (uint16_t)TR_P55_TILE_OBSIDIAN_BRICK
                || center_type == (uint16_t)TR_P55_TILE_HELLSTONE_BRICK) {
                int32_t roll;

                rc = next_max_or_throw(&sim->gen_rand, TR_P55_BRICK_ROLL,
                                       SITE_P55_BRICK, &roll);
                if (rc != TR_WG_OK)
                    return rc;
                if (roll != 0)
                    flag35 = 0;
            }

            if (flag35) {
                rc = pound_tile(sim, num574, num576);
                if (rc < 0)
                    return rc;
            }
        }
    }

    /*
     * WorldGen.cs 10039-10051. Type 48/232 checked before SolidTile.
     * Both neighbor half-brick branches can run; a first PoundTile may
     * toggle half, a second PoundTile may toggle it back.
     */
    for (num580 = TR_P55_EDGE; num580 < x_hi; num580 = cs_add(num580, 1)) {
        int32_t num582;

        for (num582 = TR_P55_EDGE; num582 < y_hi;
             num582 = cs_add(num582, 1)) {
            uint16_t t;
            int solid;
            int solid_below;
            int solid_right;
            int solid_left;

            if (!in_array(w, num580, num582))
                return TR_WG_ERR_RANGE;
            t = tile_type_at(w, num580, num582);
            if (t == (uint16_t)TR_P55_TILE_SPIKE
                || t == (uint16_t)TR_P55_TILE_WOODEN_SPIKE)
                continue;
            solid = tr_worldgen_solid_tile(sim, num580, num582, 0);
            if (solid < 0)
                return TR_WG_ERR_INVAL;
            if (!solid)
                continue;
            solid_below = tr_worldgen_solid_tile(sim, num580,
                                                 cs_add(num582, 1), 0);
            if (solid_below < 0)
                return TR_WG_ERR_INVAL;
            if (!solid_below)
                continue;

            if (!in_array(w, cs_sub(num580, 2), num582)
                || !in_array(w, cs_add(num580, 2), num582))
                return TR_WG_ERR_RANGE;

            solid_right = tr_worldgen_solid_tile(sim, cs_add(num580, 1),
                                                 num582, 0);
            if (solid_right < 0)
                return TR_WG_ERR_INVAL;
            if (!solid_right && tile_half(w, cs_sub(num580, 1), num582)
                && tile_liquid(w, cs_sub(num580, 2), num582) > 0) {
                rc = pound_tile(sim, num580, num582);
                if (rc < 0)
                    return rc;
            }

            solid_left = tr_worldgen_solid_tile(sim, cs_sub(num580, 1),
                                                num582, 0);
            if (solid_left < 0)
                return TR_WG_ERR_INVAL;
            if (!solid_left && tile_half(w, cs_add(num580, 1), num582)
                && tile_liquid(w, cs_add(num580, 2), num582) > 0) {
                rc = pound_tile(sim, num580, num582);
                if (rc < 0)
                    return rc;
            }
        }
    }

    /* WorldGen.cs 10053 Main.tileSolid[191] = true. */
    sim->tile_solid[TR_P55_TILE_LIVING_WOOD] = 1;
    return TR_WG_OK;
}
