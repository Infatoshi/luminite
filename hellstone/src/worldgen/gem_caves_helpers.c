#include "terraria/worldgen_gem_caves_helpers.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_CLAY = 40,
    TR_TILE_SAND = 53,
    TR_TILE_MUD = 59,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_AMETHYST = 67,
    TR_TILE_TOPAZ = 66,
    TR_TILE_SAPPHIRE = 63,
    TR_TILE_EMERALD = 65,
    TR_TILE_RUBY = 64,
    TR_TILE_DIAMOND = 68,
    TR_TILE_MUSHROOM_GRASS = 70,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_SANDSTONE = 396,
    TR_TILE_HARDENED_SAND = 397,
    TR_TILE_CLOSED_DOOR = 10,
    TR_WALL_ECHO = 244,
    SITE_GEM_PICK = 65010,
    SITE_GEM_EXTRA = 65011,
    SITE_RAND_GEM = 65012,
    SITE_RAND_GEM_TILE = 65013,
    SITE_SPREAD_PLACE = 65014,
    SITE_PLACE_FRAME_Y = 65015,
    SITE_FRAME_178 = 65016
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int32_t max_x(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_x > 0)
        return sim->identity.max_tiles_x;
    return sim->world->width;
}

static int32_t max_y(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.max_tiles_y > 0)
        return sim->identity.max_tiles_y;
    return sim->world->height;
}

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

static int require_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0 || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int require_ws(const tr_worldgen_gem_caves_workspace_t *ws)
{
    if (ws == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int actuated_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATED) != 0;
}

static int nactive_at(const tr_world_t *w, size_t id)
{
    return active_at(w, id) && !actuated_at(w, id);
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

static int top_slope_at(const tr_world_t *w, size_t id)
{
    int32_t s;

    s = slope_at(w, id);
    return s == 1 || s == 2;
}

static int bottom_slope_at(const tr_world_t *w, size_t id)
{
    int32_t s;

    s = slope_at(w, id);
    return s == 3 || s == 4;
}

static int left_slope_at(const tr_world_t *w, size_t id)
{
    int32_t s;

    s = slope_at(w, id);
    return s == 2 || s == 4;
}

static int right_slope_at(const tr_world_t *w, size_t id)
{
    int32_t s;

    s = slope_at(w, id);
    return s == 1 || s == 3;
}

static int tile_shimmer(const tr_world_t *w, size_t id)
{
    uint8_t ltype;

    ltype = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
    return ltype == (uint8_t)TR_LIQUID_SHIMMER;
}

static int tile_solid_lookup(const tr_worldgen_sim_t *sim, int32_t type)
{
    int s;

    s = tr_worldgen_tile_solid(sim, type);
    if (s < 0)
        return -1;
    return s;
}

static int tile_solid_top_lookup(const tr_worldgen_sim_t *sim, int32_t type)
{
    if (sim->tile_solid_top == NULL)
        return tr_worldgen_tbl_solid_top(type);
    if (type < 0 || type >= sim->tile_solid_top_len)
        return -1;
    return sim->tile_solid_top[type] != 0;
}

static uint32_t point_hash(int32_t x, int32_t y)
{
    return (uint32_t)x * 0x9e3779b9u ^ (uint32_t)y * 0x85ebca6bu;
}

static void counted_clear(tr_worldgen_gem_caves_workspace_t *ws)
{
    ws->counted_gen = 0;
}

static int counted_contains(const tr_worldgen_gem_caves_workspace_t *ws,
                            int32_t x, int32_t y)
{
    uint32_t i;

    for (i = 0; i < ws->counted_gen; i++) {
        if (ws->counted_x[i] == x && ws->counted_y[i] == y)
            return 1;
    }
    return 0;
}

static int counted_add(tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                       int32_t y)
{
    if (ws->counted_gen >= (uint32_t)TR_GEM_CAVES_COUNTED_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->counted_x[ws->counted_gen] = x;
    ws->counted_y[ws->counted_gen] = y;
    ws->counted_gen++;
    return TR_WG_OK;
}

static void spread_clear(tr_worldgen_gem_caves_workspace_t *ws)
{
    ws->spread_gen = (uint32_t)(ws->spread_gen + 1u);
    if (ws->spread_gen == 0u) {
        memset(ws->spread_stamp, 0, sizeof(ws->spread_stamp));
        ws->spread_gen = 1u;
    }
}

static int spread_contains(const tr_worldgen_gem_caves_workspace_t *ws,
                           int32_t x, int32_t y)
{
    uint32_t h;
    uint32_t i;
    uint32_t cap = (uint32_t)TR_GEM_CAVES_SPREAD_HASH;

    h = point_hash(x, y) & (cap - 1u);
    for (i = 0; i < cap; i++) {
        uint32_t s = (h + i) & (cap - 1u);

        if (ws->spread_stamp[s] != ws->spread_gen)
            return 0;
        if (ws->spread_x[s] == x && ws->spread_y[s] == y)
            return 1;
    }
    return 0;
}

static int spread_add(tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                      int32_t y)
{
    uint32_t h;
    uint32_t i;
    uint32_t cap = (uint32_t)TR_GEM_CAVES_SPREAD_HASH;

    h = point_hash(x, y) & (cap - 1u);
    for (i = 0; i < cap; i++) {
        uint32_t s = (h + i) & (cap - 1u);

        if (ws->spread_stamp[s] != ws->spread_gen) {
            ws->spread_stamp[s] = ws->spread_gen;
            ws->spread_x[s] = x;
            ws->spread_y[s] = y;
            return TR_WG_OK;
        }
        if (ws->spread_x[s] == x && ws->spread_y[s] == y)
            return TR_WG_OK;
    }
    return TR_WG_ERR_OVERFLOW;
}

/* WorldGen.cs 490-496 Spread.Gemmable. */
static int gemmable(int32_t type)
{
    if (type != TR_TILE_DIRT && type != TR_TILE_STONE && type != TR_TILE_CLAY
        && type != TR_TILE_MUD && type != TR_TILE_JUNGLE_GRASS
        && type != TR_TILE_MUSHROOM_GRASS && type != TR_TILE_SNOW)
        return type == TR_TILE_ICE;
    return 1;
}

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive <= 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

/* WorldGen.cs 5093-5101 randGem. */
static int rand_gem(tr_worldgen_sim_t *sim,
                    tr_worldgen_gem_caves_workspace_t *ws, int32_t *out)
{
    int32_t num;
    int rc;
    int32_t spins = 0;

    rc = next_max_or_throw(&sim->gen_rand, TR_GEM_CAVES_GEM_COUNT, SITE_RAND_GEM,
                           &num);
    if (rc != TR_WG_OK)
        return rc;
    while (!ws->gem[num]) {
        spins = cs_add(spins, 1);
        if (spins > 64)
            return TR_WG_ERR_OVERFLOW;
        rc = next_max_or_throw(&sim->gen_rand, TR_GEM_CAVES_GEM_COUNT,
                               SITE_RAND_GEM, &num);
        if (rc != TR_WG_OK)
            return rc;
    }
    *out = num;
    return TR_WG_OK;
}

/* WorldGen.cs 5103-5122 randGemTile. */
static int rand_gem_tile(tr_worldgen_sim_t *sim,
                         tr_worldgen_gem_caves_workspace_t *ws, uint16_t *out)
{
    int32_t roll;
    int32_t gem;
    int rc;

    rc = next_max_or_throw(&sim->gen_rand, 20, SITE_RAND_GEM_TILE, &roll);
    if (rc != TR_WG_OK)
        return rc;
    if (roll != 0) {
        *out = (uint16_t)TR_TILE_STONE;
        return TR_WG_OK;
    }
    rc = rand_gem(sim, ws, &gem);
    if (rc != TR_WG_OK)
        return rc;
    switch ((uint16_t)gem) {
    case 0:
        *out = (uint16_t)TR_TILE_AMETHYST;
        return TR_WG_OK;
    case 1:
        *out = (uint16_t)TR_TILE_TOPAZ;
        return TR_WG_OK;
    case 2:
        *out = (uint16_t)TR_TILE_SAPPHIRE;
        return TR_WG_OK;
    case 3:
        *out = (uint16_t)TR_TILE_EMERALD;
        return TR_WG_OK;
    case 4:
        *out = (uint16_t)TR_TILE_RUBY;
        return TR_WG_OK;
    default:
        *out = (uint16_t)TR_TILE_DIAMOND;
        return TR_WG_OK;
    }
}

static int resets_half_brick_178(void)
{
    /* TileID.Sets.ResetsHalfBrickPlacementAttempt default true; 178 is not
     * in the false list. worldgen_tile_core.c 2918-2963. */
    return 1;
}

static void clear_block_paint(tr_world_t *w, size_t id)
{
    tr_tile_color_cache_t c;

    c.color = 0;
    c.fullbright = 0;
    c.invisible = 0;
    tr_worldgen_use_block_colors(w, id, c);
}

static int is_closed_door(int32_t type)
{
    /* TileLoader.IsClosedDoor. Vanilla ClosedDoor is 10. */
    return type == TR_TILE_CLOSED_DOOR;
}

/* INTEGRATE: replace with tr_worldgen_tile_frame once type 178 is a
 * supported frame center. WorldGen.cs TileFrame 60252 and case 178 at
 * 60401-60449. */
static int tile_frame_178(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    size_t id;
    int rc;
    int32_t mx;
    int32_t my;
    int32_t num;
    int32_t num15 = -1;
    int32_t num16 = -1;
    int32_t num17 = -1;
    int32_t num18 = -1;
    int32_t roll;
    int16_t num19;
    int solid;
    int solid_top;

    w = sim->world;
    mx = max_x(sim);
    my = max_y(sim);
    if (!(i > 5 && j > 5 && i < cs_add(mx, -5) && j < cs_add(my, -5)))
        return TR_WG_OK;
    if (!tr_worldgen_tile_in_array(w, i, j))
        return TR_WG_CS_EXCEPTION;
    id = tr_tile_id(w, i, j);
    if (tr_worldgen_skip_framing_because_of_gen(sim)
        && !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (!active_at(w, id)) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        clear_block_paint(w, id);
        w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    }
    if (w->liquid[id].amount > 0) {
        rc = tr_worldgen_add_water(sim, i, j);
        if (rc == TR_WG_CS_EXCEPTION)
            rc = TR_WG_OK;
        if (rc < 0)
            return rc;
    }
    if (!active_at(w, id))
        return TR_WG_OK;
    num = (int32_t)w->tile_type[id];
    if (num != TR_TILE_EXPOSED_GEM)
        return TR_WG_ERR_UNIMPLEMENTED;
    if (!tr_worldgen_tile_in_array(w, i, j - 1)
        || !tr_worldgen_tile_in_array(w, i, j + 1)
        || !tr_worldgen_tile_in_array(w, i - 1, j)
        || !tr_worldgen_tile_in_array(w, i + 1, j))
        return TR_WG_CS_EXCEPTION;
    {
        size_t up = tr_tile_id(w, i, j - 1);
        size_t down = tr_tile_id(w, i, j + 1);
        size_t left = tr_tile_id(w, i - 1, j);
        size_t right = tr_tile_id(w, i + 1, j);

        if (nactive_at(w, up) && !bottom_slope_at(w, up))
            num16 = (int32_t)w->tile_type[up];
        if (nactive_at(w, down) && !half_at(w, down) && !top_slope_at(w, down))
            num15 = (int32_t)w->tile_type[down];
        if (nactive_at(w, left) && !half_at(w, left) && !right_slope_at(w, left))
            num17 = (int32_t)w->tile_type[left];
        if (nactive_at(w, right) && !half_at(w, right)
            && !left_slope_at(w, right))
            num18 = (int32_t)w->tile_type[right];
    }
    if (is_closed_door(num17))
        num17 = -1;
    if (is_closed_door(num18))
        num18 = -1;
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_FRAME_178, &roll);
    if (rc != TR_WG_OK)
        return rc;
    num19 = tr_i32_to_i16(cs_mul(roll, 18));
    if (num15 >= 0) {
        solid = tile_solid_lookup(sim, num15);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        solid_top = tile_solid_top_lookup(sim, num15);
        if (solid_top < 0)
            return TR_WG_ERR_RANGE;
        if (solid && !solid_top) {
            if (w->state[id].frame_y < 0 || w->state[id].frame_y > 36)
                w->state[id].frame_y = num19;
            return TR_WG_OK;
        }
    }
    if (num17 >= 0) {
        solid = tile_solid_lookup(sim, num17);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        solid_top = tile_solid_top_lookup(sim, num17);
        if (solid_top < 0)
            return TR_WG_ERR_RANGE;
        if (solid && !solid_top) {
            if (w->state[id].frame_y < 108 || w->state[id].frame_y > 144)
                w->state[id].frame_y = tr_i32_to_i16(cs_add(108, (int32_t)num19));
            return TR_WG_OK;
        }
    }
    if (num18 >= 0) {
        solid = tile_solid_lookup(sim, num18);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        solid_top = tile_solid_top_lookup(sim, num18);
        if (solid_top < 0)
            return TR_WG_ERR_RANGE;
        if (solid && !solid_top) {
            if (w->state[id].frame_y < 162 || w->state[id].frame_y > 198)
                w->state[id].frame_y = tr_i32_to_i16(cs_add(162, (int32_t)num19));
            return TR_WG_OK;
        }
    }
    if (num16 >= 0) {
        solid = tile_solid_lookup(sim, num16);
        if (solid < 0)
            return TR_WG_ERR_RANGE;
        solid_top = tile_solid_top_lookup(sim, num16);
        if (solid_top < 0)
            return TR_WG_ERR_RANGE;
        if (solid && !solid_top) {
            if (w->state[id].frame_y < 54 || w->state[id].frame_y > 90)
                w->state[id].frame_y = tr_i32_to_i16(cs_add(54, (int32_t)num19));
            return TR_WG_OK;
        }
    }
    /* WorldGen.cs 60446 KillTile(i, j). */
    rc = tr_worldgen_kill_tile_basic(sim, i, j);
    if (rc == TR_WG_CS_EXCEPTION)
        rc = TR_WG_OK;
    return rc;
}

static int tile_frame_cell(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int reset_frame)
{
    const tr_world_t *w = sim->world;
    int rc;

    (void)reset_frame;
    if (tr_worldgen_tile_in_array(w, i, j)) {
        size_t id = tr_tile_id(w, i, j);

        if (active_at(w, id)
            && (int32_t)w->tile_type[id] == TR_TILE_EXPOSED_GEM)
            return tile_frame_178(sim, i, j);
    }
    rc = tr_worldgen_tile_frame(sim, i, j, reset_frame);
    if (rc == TR_WG_CS_EXCEPTION)
        rc = TR_WG_OK;
    if (rc == TR_WG_ERR_UNIMPLEMENTED && tr_worldgen_tile_in_array(w, i, j)) {
        size_t id = tr_tile_id(w, i, j);
        int32_t typ = (int32_t)w->tile_type[id];

        /* INTEGRATE: replace with tr_worldgen_tile_frame once
         * is_supported_frame_center includes type 56 (Obsidian) and any
         * other generic solid this pass SquareTileFrame-s. Type 178 is
         * handled above. Same skip as ice_helpers.c frame_cell. */
        if (tr_worldgen_tbl_frame_important(typ))
            return TR_WG_ERR_UNIMPLEMENTED;
        rc = TR_WG_OK;
    }
    return rc;
}

/* WorldGen.cs SquareTileFrame 59379-59390. */
static int square_tile_frame_178(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    int rc;

    rc = tile_frame_cell(sim, cs_add(i, -1), cs_add(j, -1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, cs_add(i, -1), j, 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, cs_add(i, -1), cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, i, cs_add(j, -1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, i, j, 1);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, i, cs_add(j, 1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, cs_add(i, 1), cs_add(j, -1), 0);
    if (rc < 0)
        return rc;
    rc = tile_frame_cell(sim, cs_add(i, 1), j, 0);
    if (rc < 0)
        return rc;
    return tile_frame_cell(sim, cs_add(i, 1), cs_add(j, 1), 0);
}

/* INTEGRATE: replace with tr_worldgen_place_tile type 178.
 * WorldGen.PlaceTile 42857-43160, case 178 at 43153-43160. */
static int place_tile_178(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t style)
{
    tr_world_t *w;
    size_t id;
    int32_t num = TR_TILE_EXPOSED_GEM;
    int solid_left;
    int solid_right;
    int solid_up;
    int solid_down;
    int32_t roll;
    int rc;

    w = sim->world;
    if (sim->gen && tr_worldgen_tile_in_array(w, i, j)
        && active_at(w, tr_tile_id(w, i, j))
        && w->tile_type[tr_tile_id(w, i, j)] == 488u)
        return TR_WG_OK;
    if (i < 0 || j < 0 || i >= max_x(sim) || j >= max_y(sim))
        return TR_WG_OK;
    if (!tr_worldgen_tile_in_array(w, i, j))
        return TR_WG_ERR_INVAL;
    id = tr_tile_id(w, i, j);
    /* forced is false. EmptyTile short-circuits on inactive. Type 178 is
     * not solid, so the PlaceTile gate is open. */
    if (w->liquid[id].amount > 0
        || (w->liquid[id].flags & TR_LIQUID_CHECKING) != 0) {
        switch (num) {
        case 3:
        case 24:
        case 27:
        case 32:
        case 51:
        case 69:
        case 72:
        case 201:
        case 352:
        case 529:
        case 624:
        case 637:
        case 656:
            return TR_WG_OK;
        default:
            break;
        }
    }
    if (resets_half_brick_178()) {
        if (!active_at(w, id)
            || !tr_worldgen_tbl_frame_important((int32_t)w->tile_type[id])) {
            w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
            w->state[id].frame_y = 0;
            w->state[id].frame_x = 0;
        }
    }
    solid_left = tr_worldgen_solid_tile(sim, cs_add(i, -1), j, 1);
    if (solid_left < 0)
        solid_left = 0;
    solid_right = tr_worldgen_solid_tile(sim, cs_add(i, 1), j, 1);
    if (solid_right < 0)
        solid_right = 0;
    solid_up = tr_worldgen_solid_tile(sim, i, cs_add(j, -1), 0);
    if (solid_up < 0)
        solid_up = 0;
    solid_down = tr_worldgen_solid_tile(sim, i, cs_add(j, 1), 0);
    if (solid_down < 0)
        solid_down = 0;
    if (!(solid_left || solid_right || solid_up || solid_down))
        return TR_WG_OK;
    w->state[id].bits |= TR_STATE_ACTIVE;
    w->tile_type[id] = (uint16_t)num;
    w->state[id].frame_x = tr_i32_to_i16(cs_mul(style, 18));
    rc = next_max_or_throw(&sim->gen_rand, 3, SITE_PLACE_FRAME_Y, &roll);
    if (rc != TR_WG_OK)
        return rc;
    w->state[id].frame_y = tr_i32_to_i16(cs_mul(roll, 18));
    return square_tile_frame_178(sim, i, j);
}

static int next_count(tr_worldgen_sim_t *sim,
                      tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                      int32_t y, int jungle, int lava_ok)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int32_t mx;
    int32_t my;
    int solid;
    int rc;

    /* WorldGen.cs 4956-5019 nextCount. */
    if (ws->num_tile_count >= ws->max_tile_count)
        return TR_WG_OK;
    mx = max_x(sim);
    my = max_y(sim);
    if (x <= 1 || x >= cs_add(mx, -1) || y <= 1 || y >= cs_add(my, -1)) {
        ws->num_tile_count = ws->max_tile_count;
        return TR_WG_OK;
    }
    if (counted_contains(ws, x, y))
        return TR_WG_OK;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (w->wall_type[id] == (uint16_t)TR_WALL_ECHO) {
        ws->num_tile_count = ws->max_tile_count;
        return TR_WG_OK;
    }
    if (tile_shimmer(w, id) && w->liquid[id].amount > 0) {
        ws->num_tile_count = ws->max_tile_count;
        return TR_WG_OK;
    }
    if (!jungle) {
        if (w->wall_type[id] != 0) {
            ws->num_tile_count = ws->max_tile_count;
            return TR_WG_OK;
        }
        if (!lava_ok) {
            if (tr_worldgen_tile_lava_with_amount(w, id)) {
                ws->lava_count = cs_add(ws->lava_count, 1);
                ws->num_tile_count = ws->max_tile_count;
                return TR_WG_OK;
            }
        } else if (tr_worldgen_tile_lava_with_amount(w, id)) {
            ws->lava_count = cs_add(ws->lava_count, 1);
        }
    }
    if (active_at(w, id)) {
        uint16_t type = w->tile_type[id];

        if (type == (uint16_t)TR_TILE_MUSHROOM_GRASS)
            ws->shroom_count = cs_add(ws->shroom_count, 1);
        if (type == (uint16_t)TR_TILE_STONE)
            ws->rock_count = cs_add(ws->rock_count, 1);
        if (type == (uint16_t)TR_TILE_SNOW || type == (uint16_t)TR_TILE_ICE)
            ws->ice_count = cs_add(ws->ice_count, 1);
        if (type == (uint16_t)TR_TILE_SAND
            || type == (uint16_t)TR_TILE_SANDSTONE
            || type == (uint16_t)TR_TILE_HARDENED_SAND)
            ws->sand_count = cs_add(ws->sand_count, 1);
    }
    solid = tr_worldgen_solid_tile(sim, x, y, 0);
    if (solid < 0)
        solid = 0;
    if (!solid) {
        rc = counted_add(ws, x, y);
        if (rc != TR_WG_OK)
            return rc;
        ws->num_tile_count = cs_add(ws->num_tile_count, 1);
        rc = next_count(sim, ws, cs_add(x, -1), y, jungle, lava_ok);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_count(sim, ws, cs_add(x, 1), y, jungle, lava_ok);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_count(sim, ws, x, cs_add(y, -1), jungle, lava_ok);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_count(sim, ws, x, cs_add(y, 1), jungle, lava_ok);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_count_tiles(tr_worldgen_sim_t *sim,
                            tr_worldgen_gem_caves_workspace_t *workspace,
                            int32_t x, int32_t y, int jungle, int lava_ok,
                            int32_t *out_count)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_ws(workspace);
    if (rc != TR_WG_OK)
        return rc;
    if (out_count == NULL)
        return TR_WG_ERR_INVAL;
    /* WorldGen.cs 4943-4954. */
    workspace->num_tile_count = 0;
    workspace->shroom_count = 0;
    workspace->lava_count = 0;
    workspace->ice_count = 0;
    workspace->sand_count = 0;
    workspace->rock_count = 0;
    counted_clear(workspace);
    rc = next_count(sim, workspace, x, y, jungle, lava_ok);
    if (rc != TR_WG_OK)
        return rc;
    *out_count = workspace->num_tile_count;
    return TR_WG_OK;
}

static int maybe_enqueue(tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                         int32_t y, int32_t *n2)
{
    if (spread_contains(ws, x, y))
        return TR_WG_OK;
    if (*n2 >= TR_GEM_CAVES_LIST_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->list2_x[*n2] = x;
    ws->list2_y[*n2] = y;
    *n2 = cs_add(*n2, 1);
    return TR_WG_OK;
}

static int apply_gemmable(tr_worldgen_sim_t *sim,
                          tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                          int32_t y)
{
    tr_world_t *w = sim->world;
    size_t id;
    uint16_t gem;
    int rc;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    /* Spread.Gem reads tile2.type with no active() check. WorldGen.cs 320-334. */
    if (!gemmable((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    rc = rand_gem_tile(sim, ws, &gem);
    if (rc != TR_WG_OK)
        return rc;
    w->tile_type[id] = gem;
    return TR_WG_OK;
}

/* WorldGen.cs 292-360 Spread.Gem. */
static int spread_gem(tr_worldgen_sim_t *sim,
                      tr_worldgen_gem_caves_workspace_t *ws, int32_t x,
                      int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t n = 0;
    int32_t n2 = 0;
    int32_t k;
    int rc;

    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;
    spread_clear(ws);
    if (n2 >= TR_GEM_CAVES_LIST_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->list2_x[n2] = x;
    ws->list2_y[n2] = y;
    n2 = cs_add(n2, 1);
    while (n2 > 0) {
        n = n2;
        for (k = 0; k < n; k = cs_add(k, 1)) {
            ws->list_x[k] = ws->list2_x[k];
            ws->list_y[k] = ws->list2_y[k];
        }
        n2 = 0;
        for (k = 0; k < n; k = cs_add(k, 1)) {
            int32_t ix = ws->list_x[k];
            int32_t iy = ws->list_y[k];
            size_t id;
            int solid;
            int32_t gem_i;
            int32_t place_roll;

            if (!tr_worldgen_in_world_sim(sim, ix, iy, 1))
                continue;
            rc = spread_add(ws, ix, iy);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_worldgen_tile_in_array(w, ix, iy))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, ix, iy);
            solid = tr_worldgen_solid_tile(sim, ix, iy, 0);
            if (solid < 0)
                solid = 0;
            if (solid || w->wall_type[id] != 0) {
                if (active_at(w, id)) {
                    if (gemmable((int32_t)w->tile_type[id])) {
                        uint16_t gem;

                        rc = rand_gem_tile(sim, ws, &gem);
                        if (rc != TR_WG_OK)
                            return rc;
                        w->tile_type[id] = gem;
                    }
                    rc = apply_gemmable(sim, ws, cs_add(ix, -1), iy);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = apply_gemmable(sim, ws, cs_add(ix, 1), iy);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = apply_gemmable(sim, ws, ix, cs_add(iy, -1));
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = apply_gemmable(sim, ws, ix, cs_add(iy, 1));
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else {
                rc = rand_gem(sim, ws, &gem_i);
                if (rc != TR_WG_OK)
                    return rc;
                w->wall_type[id] = (uint16_t)cs_add(TR_WALL_GEM_BASE, gem_i);
                if (!active_at(w, id)) {
                    rc = next_max_or_throw(&sim->gen_rand, 2, SITE_SPREAD_PLACE,
                                           &place_roll);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (place_roll == 0) {
                        rc = rand_gem(sim, ws, &gem_i);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = place_tile_178(sim, ix, iy, gem_i);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
                rc = maybe_enqueue(ws, cs_add(ix, -1), iy, &n2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = maybe_enqueue(ws, cs_add(ix, 1), iy, &n2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = maybe_enqueue(ws, ix, cs_add(iy, -1), &n2);
                if (rc != TR_WG_OK)
                    return rc;
                rc = maybe_enqueue(ws, ix, cs_add(iy, 1), &n2);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_gem_cave(tr_worldgen_sim_t *sim,
                         tr_worldgen_gem_caves_workspace_t *workspace,
                         int32_t x, int32_t y)
{
    int32_t count;
    int32_t i;
    int32_t pick;
    int32_t extra;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_ws(workspace);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 5077-5091 gemCave. */
    rc = tr_worldgen_count_tiles(sim, workspace, x, y, 0, 0, &count);
    if (rc != TR_WG_OK)
        return rc;
    (void)count;
    for (i = 0; i < TR_GEM_CAVES_GEM_COUNT; i = cs_add(i, 1))
        workspace->gem[i] = 0;
    rc = next_max_or_throw(&sim->gen_rand, TR_GEM_CAVES_GEM_COUNT, SITE_GEM_PICK,
                           &pick);
    if (rc != TR_WG_OK)
        return rc;
    workspace->gem[pick] = 1;
    for (i = 0; i < TR_GEM_CAVES_GEM_COUNT; i = cs_add(i, 1)) {
        rc = next_max_or_throw(&sim->gen_rand, TR_GEM_CAVES_GEM_COUNT,
                               SITE_GEM_EXTRA, &extra);
        if (rc != TR_WG_OK)
            return rc;
        if (extra == 0)
            workspace->gem[i] = 1;
    }
    return spread_gem(sim, workspace, x, y);
}
