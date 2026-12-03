#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_core.h"

_Static_assert(TR_WG_CS_EXCEPTION == 1, "TR_WG_CS_EXCEPTION is positive 1");
_Static_assert(TR_WG15_CS_EXCEPTION == TR_WG_CS_EXCEPTION,
               "pass-15 alias equals generic exception");

enum {
    W = 24,
    H = 24,
    CX = 12,
    CY = 12,
    SEED = 12345
};

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void place(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
}

static void set_liquid(tr_world_t *w, int32_t x, int32_t y, uint8_t amount,
                       uint8_t flags)
{
    size_t id = tid(w, x, y);

    w->liquid[id].amount = amount;
    w->liquid[id].flags = flags;
}

static int active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static int16_t fx(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_x;
}

static int16_t fy(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].frame_y;
}

static uint8_t lflags(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tid(w, x, y)].flags;
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    memset(sim, 0, sizeof(*sim));
    memset(world, 0, sizeof(*world));
    if (tr_world_alloc(world, W, H) != 0)
        return -1;
    sim->world = world;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->identity.dedicated_server = true;
    sim->gen = true;
    sim->generating_world = true;
    sim->no_tile_actions = true;
    sim->liquid.max_liquid = TR_WG_LIQUID_CAP;
    sim->liquid.cur_max_liquid = TR_WG_LIQUID_CAP;
    sim->liquid_cap = TR_WG_LIQUID_CAP;
    sim->liquid_buffer_cap = TR_WG_LIQUID_BUFFER_CAP;
    sim->liquids = (tr_worldgen_liquid_t *)calloc((size_t)TR_WG_LIQUID_CAP,
                                                 sizeof(tr_worldgen_liquid_t));
    sim->liquid_buffer = (tr_worldgen_liquid_buffer_t *)calloc(
        (size_t)TR_WG_LIQUID_BUFFER_CAP, sizeof(tr_worldgen_liquid_buffer_t));
    sim->tile_solid_len = 699;
    sim->tile_solid = (uint8_t *)calloc((size_t)TR_WG_TILE_SOLID_MAX, 1u);
    if (sim->liquids == NULL || sim->liquid_buffer == NULL
        || sim->tile_solid == NULL)
        return -1;
    sim->tile_solid[0] = 1;
    sim->tile_solid[1] = 1;
    sim->tile_solid[2] = 1;
    sim->tile_solid[5] = 0;
    sim->tile_solid[10] = 1;
    sim->tile_solid[23] = 1;
    sim->tile_solid[40] = 1;
    sim->tile_solid[53] = 1;
    sim->tile_solid[57] = 1;
    sim->tile_solid[58] = 1;
    sim->tile_solid[59] = 1;
    sim->tile_solid[60] = 1;
    sim->tile_solid[63] = 1;
    sim->tile_solid[64] = 1;
    sim->tile_solid[65] = 1;
    sim->tile_solid[66] = 1;
    sim->tile_solid[67] = 1;
    sim->tile_solid[68] = 1;
    sim->tile_solid[70] = 1;
    sim->tile_solid[109] = 1;
    sim->tile_solid[147] = 1;
    sim->tile_solid[161] = 1;
    sim->tile_solid[199] = 1;
    sim->tile_solid[477] = 1;
    sim->tile_solid[492] = 1;
    sim->tile_solid[633] = 1;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    free(sim->liquids);
    free(sim->liquid_buffer);
    free(sim->tile_solid);
    sim->liquids = NULL;
    sim->liquid_buffer = NULL;
    sim->tile_solid = NULL;
    tr_world_free(world);
}

static void test_inval_and_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check_i32(tr_worldgen_add_water(NULL, 8, 8), TR_WG_ERR_INVAL, "add null sim");
    check_i32(tr_worldgen_kill_tile_basic(NULL, 8, 8), TR_WG_ERR_INVAL,
              "kill null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_add_water(&sim, 8, 8), TR_WG_ERR_INVAL, "add null world");
    check_i32(tr_worldgen_kill_tile_basic(&sim, 8, 8), TR_WG_ERR_INVAL,
              "kill null world");
    check(setup(&sim, &w) == 0, "inval setup");
    check_i32(tr_worldgen_kill_tile_basic(&sim, -1, 8), TR_WG15_OK,
              "kill x<0 is C# return");
    check_i32(tr_worldgen_kill_tile_basic(&sim, 8, H), TR_WG15_OK,
              "kill y==H is C# return");
    check_i32(tr_worldgen_add_water(&sim, -1, 8), TR_WG15_CS_EXCEPTION,
              "add x<0 throws");
    check_i32(tr_worldgen_add_water(&sim, W, 8), TR_WG15_CS_EXCEPTION,
              "add x==W throws");
    check_i32(tr_worldgen_add_water(&sim, 8, -1), TR_WG15_CS_EXCEPTION,
              "add y<0 throws");
    check_i32(tr_worldgen_add_water(&sim, 8, H), TR_WG15_CS_EXCEPTION,
              "add y==H throws");
    teardown(&sim, &w);
}

static void test_add_water_edge_and_primary(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "edge setup");
    set_liquid(&w, 4, CX, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, 4, CX), TR_WG15_OK, "x<5 return");
    check_i32(sim.liquid.num_liquid, 0, "x<5 no enqueue");

    set_liquid(&w, CX, 4, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, CX, 4), TR_WG15_OK, "y<5 return");
    check_i32(sim.liquid.num_liquid, 0, "y<5 no enqueue");

    set_liquid(&w, W - 5, CX, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, W - 5, CX), TR_WG15_OK, "x>=max-5");
    check_i32(sim.liquid.num_liquid, 0, "x>=max-5 no enqueue");

    set_liquid(&w, CX, CY, 0, 0);
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK, "liquid 0");
    check_i32(sim.liquid.num_liquid, 0, "liquid 0 no enqueue");

    place(&w, CX, CY, 1);
    set_liquid(&w, CX, CY, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK,
              "active solid liquid");
    check_i32(sim.liquid.num_liquid, 0, "solid nactive blocks enqueue");

    w.state[tid(&w, CX, CY)].bits &= ~TR_STATE_ACTIVE;
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK, "inactive liquid");
    check_i32(sim.liquid.num_liquid, 1, "primary length 1");
    check_i32(sim.liquids[0].kill, 0, "kill 0");
    check_i32(sim.liquids[0].x, CX, "primary x");
    check_i32(sim.liquids[0].y, CY, "primary y");
    check_i32(sim.liquids[0].delay, 0, "delay 0");
    check((lflags(&w, CX, CY) & TR_LIQUID_CHECKING) != 0, "checking set");
    check((lflags(&w, CX, CY) & TR_LIQUID_SKIP) == 0, "skip cleared");
    check_i32(sim.num_liquid_buffer, 0, "buffer unused");

    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK, "duplicate");
    check_i32(sim.liquid.num_liquid, 1, "duplicate does not enqueue");
    teardown(&sim, &w);
}

static void test_skip_flag_and_buffer(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "buffer setup");
    set_liquid(&w, CX, CY, 200, TR_LIQUID_SKIP);
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK, "primary skip");
    check((lflags(&w, CX, CY) & TR_LIQUID_SKIP) == 0, "primary clears skip");
    check((lflags(&w, CX, CY) & TR_LIQUID_CHECKING) != 0, "primary checking");

    /* Spill at curMaxLiquid - 1. */
    sim.liquid.num_liquid = 0;
    sim.liquid.cur_max_liquid = 8;
    set_liquid(&w, CX + 1, CY, 255, TR_LIQUID_SKIP);
    sim.liquid.num_liquid = 7;
    check_i32(tr_worldgen_add_water(&sim, CX + 1, CY), TR_WG15_OK, "spill");
    check_i32(sim.liquid.num_liquid, 7, "spill does not bump primary");
    check_i32(sim.num_liquid_buffer, 1, "spill buffer 1");
    check_i32(sim.liquid_buffer[0].x, CX + 1, "buffer x");
    check_i32(sim.liquid_buffer[0].y, CY, "buffer y");
    check((lflags(&w, CX + 1, CY) & TR_LIQUID_CHECKING) != 0, "buffer checking");
    check((lflags(&w, CX + 1, CY) & TR_LIQUID_SKIP) != 0,
          "buffer leaves skip");

    /* checkingLiquid short-circuit into AddBuffer. */
    sim.liquid.num_liquid = 7;
    sim.num_liquid_buffer = 0;
    set_liquid(&w, CX + 2, CY, 255, TR_LIQUID_CHECKING);
    check_i32(tr_worldgen_add_water(&sim, CX + 2, CY), TR_WG15_OK,
              "checking short");
    check_i32(sim.num_liquid_buffer, 0, "checking skips buffer");
    check_i32(sim.liquid.num_liquid, 7, "checking skips primary");

    sim.num_liquid_buffer = 49997;
    set_liquid(&w, CX + 3, CY, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, CX + 3, CY), TR_WG15_OK, "buf 49997");
    check_i32(sim.num_liquid_buffer, 49998, "49997 becomes 49998");
    check_i32(sim.liquid_buffer[49997].x, CX + 3, "slot 49997 x");
    check_i32(sim.liquid_buffer[49997].y, CY, "slot 49997 y");
    check((lflags(&w, CX + 3, CY) & TR_LIQUID_CHECKING) != 0, "49997 checking");

    sim.num_liquid_buffer = 49998;
    set_liquid(&w, CX + 4, CY, 255, 0);
    check_i32(tr_worldgen_add_water(&sim, CX + 4, CY), TR_WG15_OK, "buf 49998");
    check_i32(sim.num_liquid_buffer, 49998, "49998 cannot add");
    check((lflags(&w, CX + 4, CY) & TR_LIQUID_CHECKING) == 0,
          "49998 leaves checking false");
    teardown(&sim, &w);
}

static void test_kill_four_types_and_inactive(void)
{
    static const uint16_t types[4] = {1, 0, 53, 40};
    static const char *names[4] = {"stone", "dirt", "sand", "clay"};
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int i;

    for (i = 0; i < 4; i++) {
        char buf[64];

        check(setup(&sim, &w) == 0, "kill setup");
        place(&w, CX, CY, types[i]);
        set_liquid(&w, CX, CY, 0, 0);
        snprintf(buf, sizeof(buf), "kill %s", names[i]);
        check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, buf);
        check(!active(&w, CX, CY), "killed inactive");
        check_i32((int32_t)ttype(&w, CX, CY), 0, "type 0 after kill");
        check_i32(fx(&w, CX, CY), -1, "frameX -1");
        check_i32(fy(&w, CX, CY), -1, "frameY -1");
        check_i32(sim.liquid.num_liquid, 0, "no liquid enqueue");
        check(sim.gen_rand.draw_count == 0, "isolated kill no gen rng");
        check(sim.main_rand.draw_count == 0, "isolated kill no main rng");
        check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
                  "inactive second kill");
        check(!active(&w, CX, CY), "still inactive");
        teardown(&sim, &w);
    }
}

static void test_kill_liquid_and_no_liquid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "liq kill setup");
    place(&w, CX, CY, 1);
    set_liquid(&w, CX, CY, 180, TR_LIQUID_SKIP);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill liquid stone");
    check(!active(&w, CX, CY), "liquid kill inactive");
    check_i32((int32_t)w.liquid[tid(&w, CX, CY)].amount, 180, "liquid kept");
    check_i32(sim.liquid.num_liquid, 1, "kill enqueues liquid");
    check_i32(sim.liquids[0].x, CX, "queued x");
    check_i32(sim.liquids[0].y, CY, "queued y");
    check((lflags(&w, CX, CY) & TR_LIQUID_CHECKING) != 0, "kill checking");
    check((lflags(&w, CX, CY) & TR_LIQUID_SKIP) == 0, "kill cleared skip");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "no-liq setup");
    place(&w, CX, CY, 0);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill dry dirt");
    check_i32(sim.liquid.num_liquid, 0, "dry no queue");
    teardown(&sim, &w);
}

static void test_frames_pair_and_merge(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    /* Isolated remaining stone below a killed stone: 16-way none connected. */
    check(setup(&sim, &w) == 0, "pair setup");
    place(&w, CX, CY, 1);
    place(&w, CX, CY + 1, 1);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill pair");
    check_i32(fx(&w, CX, CY + 1), 162, "pair frameX");
    check_i32(fy(&w, CX, CY + 1), 54, "pair frameY");
    check_i32((int32_t)((w.state[tid(&w, CX, CY + 1)].bits >> 13) & 3), 0,
              "pair frameNumber");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "dirt pair");
    place(&w, CX, CY, 0);
    place(&w, CX, CY + 1, 0);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill dirt");
    check_i32(fx(&w, CX, CY + 1), 162, "dirt pair X");
    check_i32(fy(&w, CX, CY + 1), 54, "dirt pair Y");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "sand pair");
    place(&w, CX, CY, 53);
    place(&w, CX, CY + 1, 53);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill sand");
    check_i32(fx(&w, CX, CY + 1), 162, "sand pair X");
    check_i32(fy(&w, CX, CY + 1), 54, "sand pair Y");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "clay pair");
    place(&w, CX, CY, 40);
    place(&w, CX, CY + 1, 40);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill clay");
    check_i32(fx(&w, CX, CY + 1), 162, "clay pair X");
    check_i32(fy(&w, CX, CY + 1), 54, "clay pair Y");
    teardown(&sim, &w);

    /* Stone above remaining dirt: dirt-merge overlay on the stone. */
    check(setup(&sim, &w) == 0, "merge setup");
    place(&w, CX - 1, CY, 40);
    place(&w, CX, CY, 1);
    place(&w, CX, CY + 1, 0);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX - 1, CY), TR_WG15_OK,
              "kill clay beside stone-dirt");
    check_i32(fx(&w, CX, CY), 108, "stone merge X");
    check_i32(fy(&w, CX, CY), 90, "stone merge Y");
    teardown(&sim, &w);
}

static void apply_prefix(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    set_liquid(w, 8, 8, 255, 0);
    check_i32(tr_worldgen_add_water(sim, 8, 8), TR_WG15_OK, "prefix add");
    place(w, CX, CY, 1);
    check_i32(tr_worldgen_kill_tile_basic(sim, CX, CY), TR_WG15_OK, "prefix kill");
}

static void test_result_contract_and_prior_mutation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "contract unimp setup");
    apply_prefix(&sim, &w);
    place(&w, CX + 2, CY, 334);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 2, CY),
              TR_WG_ERR_UNIMPLEMENTED, "weapon rack type after prefix");
    check(active(&w, CX + 2, CY), "type 334 remains");
    check_i32((int32_t)ttype(&w, CX + 2, CY), 334, "type 334 unchanged");
    check_i32(sim.liquid.num_liquid, 1, "prefix liquid kept on unimp");
    check(!active(&w, CX, CY), "prefix kill kept on unimp");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "contract cs setup");
    apply_prefix(&sim, &w);
    place(&w, CX, H - 1, 1);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, H - 1), TR_WG15_CS_EXCEPTION,
              "CheckTileBreakability y+1 throws");
    check(active(&w, CX, H - 1), "edge stone remains");
    check_i32((int32_t)ttype(&w, CX, H - 1), 1, "edge type remains");
    check_i32(sim.liquid.num_liquid, 1, "prefix liquid kept on cs");
    check(!active(&w, CX, CY), "prefix kill kept on cs");
    check((int)TR_WG15_CS_EXCEPTION > 0, "cs is positive");
    check((int)TR_WG_CS_EXCEPTION == 1, "generic cs is 1");
    check((int)TR_WG15_CS_EXCEPTION == (int)TR_WG_CS_EXCEPTION,
          "alias equals generic");
    check((int)TR_WG_ERR_UNIMPLEMENTED < 0, "unimp is negative");
    check((int)TR_WG15_CS_EXCEPTION != (int)TR_WG_ERR_UNIMPLEMENTED,
          "distinct results");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "add oob vs unimp");
    apply_prefix(&sim, &w);
    check_i32(tr_worldgen_add_water(&sim, -2, CY), TR_WG15_CS_EXCEPTION,
              "add oob cs after prefix");
    check_i32(tr_worldgen_add_water(&sim, -2, CY), TR_WG_CS_EXCEPTION,
              "add oob generic alias");
    check_i32(sim.liquid.num_liquid, 1, "add oob keeps prefix");
    place(&w, 9, 9, 334);
    check_i32(tr_worldgen_kill_tile_basic(&sim, 9, 9), TR_WG_ERR_UNIMPLEMENTED,
              "weapon rack kill unimp after same prefix");
    check(active(&w, 9, 9), "weapon rack remains");
    teardown(&sim, &w);
}

static void test_skip_framing_and_gen_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "skip setup");
    sim.skip_framing_during_gen = true;
    place(&w, CX, CY, 1);
    set_liquid(&w, CX, CY, 255, 0);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill while skip framing");
    check(!active(&w, CX, CY), "skip still kills");
    check_i32(sim.liquid.num_liquid, 0, "skip framing skips AddWater");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "gen false");
    sim.gen = false;
    place(&w, CX, CY, 1);
    set_liquid(&w, CX, CY, 100, 0);
    w.state[tid(&w, CX, CY)].bits &= ~TR_STATE_ACTIVE;
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG15_OK,
              "gen false inactive");
    check_i32(sim.liquid.num_liquid, 1, "gen false still enqueues");
    place(&w, CX + 1, CY, 1);
    set_liquid(&w, CX + 1, CY, 50, 0);
    w.state[tid(&w, CX + 1, CY)].bits &= ~TR_STATE_ACTIVE;
    /* After enqueue, tile is inactive so C# still returns. */
    check_i32(tr_worldgen_add_water(&sim, CX + 1, CY), TR_WG15_OK,
              "gen false inactive 2");
    place(&w, CX + 2, CY, 1);
    set_liquid(&w, CX + 2, CY, 40, 0);
    w.state[tid(&w, CX + 2, CY)].bits |= TR_STATE_ACTUATED;
    /* nactive is false (actuated), so solid guard does not apply; gen false
     * and HasTile true hits the water-death path. */
    check_i32(tr_worldgen_add_water(&sim, CX + 2, CY), TR_WG_ERR_UNIMPLEMENTED,
              "gen false active water death");
    check_i32(sim.liquid.num_liquid, 3, "water death after enqueue");
    check((lflags(&w, CX + 2, CY) & TR_LIQUID_CHECKING) != 0,
          "water death kept checking");
    teardown(&sim, &w);
}

static void test_overflow_and_repeated(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t i;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w) == 0, "rep setup");
    sim.liquid.num_liquid = -1;
    set_liquid(&w, CX, CY, 10, 0);
    check_i32(tr_worldgen_add_water(&sim, CX, CY), TR_WG_ERR_RANGE,
              "neg numLiquid");
    sim.liquid.num_liquid = 0;
    sim.liquid.cur_max_liquid = TR_WG_LIQUID_CAP + 2;
    sim.liquid.num_liquid = TR_WG_LIQUID_CAP;
    set_liquid(&w, CX, CY + 1, 10, 0);
    check_i32(tr_worldgen_add_water(&sim, CX, CY + 1), TR_WG_ERR_OVERFLOW,
              "primary overflow");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "repeat setup");
    for (i = 0; i < 40; i++) {
        x = 6 + (i % 10);
        y = 6 + (i / 10);
        set_liquid(&w, x, y, (uint8_t)(20 + i), 0);
        check_i32(tr_worldgen_add_water(&sim, x, y), TR_WG15_OK, "repeat add");
    }
    check_i32(sim.liquid.num_liquid, 40, "40 unique adds");
    for (i = 0; i < 40; i++) {
        x = 6 + (i % 10);
        y = 6 + (i / 10);
        check_i32(tr_worldgen_add_water(&sim, x, y), TR_WG15_OK, "repeat dup");
    }
    check_i32(sim.liquid.num_liquid, 40, "dups stay 40");
    for (i = 0; i < 16; i++) {
        x = 8 + (i % 4);
        y = 8 + (i / 4);
        place(&w, x, y, (uint16_t)((i % 2) ? 1 : 0));
        check_i32(tr_worldgen_kill_tile_basic(&sim, x, y), TR_WG15_OK,
                  "repeat kill");
        check(!active(&w, x, y), "repeat killed");
    }
    teardown(&sim, &w);
}

static uint32_t color_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].bits & UINT32_C(0x000000f8);
}

static void test_census_types_and_frames(void)
{
    static const uint16_t types[] = {
        0, 1, 2, 40, 53, 59, 63, 64, 65, 66, 67, 68, 70, 147, 161
    };
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t i;

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        char buf[64];

        check(setup(&sim, &w) == 0, "census type setup");
        place(&w, CX, CY, types[i]);
        snprintf(buf, sizeof(buf), "census kill type %u", (unsigned)types[i]);
        check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, buf);
        check(!active(&w, CX, CY), "census type inactive");
        check_i32((int32_t)ttype(&w, CX, CY), 0, "census type 0");
        check_i32(fx(&w, CX, CY), -1, "census frameX");
        check_i32(fy(&w, CX, CY), -1, "census frameY");
        teardown(&sim, &w);
    }

    check(setup(&sim, &w) == 0, "grass pair");
    place(&w, CX, CY, 2);
    place(&w, CX, CY + 1, 2);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill grass pair");
    check(!active(&w, CX, CY), "grass killed");
    check(active(&w, CX, CY + 1), "grass neighbor remains");
    check(fx(&w, CX, CY + 1) >= 0, "grass neighbor framed");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "mud pair");
    place(&w, CX, CY, 59);
    place(&w, CX, CY + 1, 59);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill mud");
    check(active(&w, CX, CY + 1), "mud neighbor remains");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "gem pair");
    place(&w, CX, CY, 63);
    place(&w, CX, CY + 1, 1);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK, "kill gem");
    check(active(&w, CX, CY + 1), "stone beside gem remains");
    teardown(&sim, &w);
}

static void test_mutation_order_and_partial(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t id;

    check(setup(&sim, &w) == 0, "order setup");
    place(&w, CX, CY, 2);
    id = tid(&w, CX, CY);
    w.state[id].bits |= TR_STATE_ACTUATED;
    w.state[id].bits |= UINT32_C(0x00000010);
    w.visibility[id] |= TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE;
    w.state[id].bits |= UINT32_C(0x02000000);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill grass painted sloped");
    check((w.state[id].bits & TR_STATE_ACTIVE) == 0, "order active");
    check((w.state[id].bits & UINT32_C(0x01000000)) == 0, "order half");
    check_i32(w.state[id].frame_x, -1, "order fx");
    check_i32(w.state[id].frame_y, -1, "order fy");
    check(color_bits(&w, CX, CY) == 0, "order color");
    check((w.visibility[id] & (TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE))
          == 0, "order coating");
    check_i32((int32_t)((w.state[id].bits >> 13) & 3), 0, "order frameNumber");
    check_i32((int32_t)ttype(&w, CX, CY), 0, "order type");
    check((w.state[id].bits & TR_STATE_ACTUATED) == 0, "order actuated");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "partial unimp");
    apply_prefix(&sim, &w);
    place(&w, CX + 3, CY, 334);
    id = tid(&w, CX + 3, CY);
    w.state[id].bits |= UINT32_C(0x00000018);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 3, CY),
              TR_WG_ERR_UNIMPLEMENTED, "weapon rack unimp no writes");
    check(active(&w, CX + 3, CY), "weapon rack still active");
    check_i32((int32_t)ttype(&w, CX + 3, CY), 334, "weapon rack type kept");
    check(color_bits(&w, CX + 3, CY) != 0, "weapon rack paint kept");
    check(!active(&w, CX, CY), "prefix kill kept");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "partial cs");
    apply_prefix(&sim, &w);
    place(&w, CX, H - 1, 59);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, H - 1), TR_WG_CS_EXCEPTION,
              "mud y+1 throws");
    check(active(&w, CX, H - 1), "mud edge remains");
    check_i32((int32_t)ttype(&w, CX, H - 1), 59, "mud edge type");
    teardown(&sim, &w);
}

static void test_breakability_and_fail(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t above;
    size_t id;

    check(setup(&sim, &w) == 0, "tree above");
    place(&w, CX, CY, 1);
    place(&w, CX, CY - 1, 5);
    w.state[tid(&w, CX, CY - 1)].frame_x = 0;
    w.state[tid(&w, CX, CY - 1)].frame_y = 0;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "tree trunk blocks kill");
    check(active(&w, CX, CY), "blocked stone remains");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "tree top allows");
    place(&w, CX, CY, 1);
    place(&w, CX, CY - 1, 5);
    w.state[tid(&w, CX, CY - 1)].frame_x = 66;
    w.state[tid(&w, CX, CY - 1)].frame_y = 0;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "tree top allows kill");
    check(!active(&w, CX, CY), "stone already cleared before tree frame");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "locked door below");
    place(&w, CX, CY, 1);
    place(&w, CX, CY + 1, 10);
    w.state[tid(&w, CX, CY + 1)].frame_y = 594;
    w.state[tid(&w, CX, CY + 1)].frame_x = 0;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "locked door below");
    check(active(&w, CX, CY), "stone above locked door remains");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "fail grass");
    place(&w, CX, CY, 2);
    place(&w, CX, CY - 1, 0);
    /* y==0 skips breakability. Use locked-door-as-self via type 10 frames. */
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "fail convert grass");
    place(&w, CX, CY, 10);
    place(&w, CX, CY - 1, 1);
    w.state[tid(&w, CX, CY)].frame_y = 594;
    w.state[tid(&w, CX, CY)].frame_x = 0;
    /* Locked door with an active tile above: source fail=true, then
     * SquareTileFrame / CheckDoorClosed. Destroy KillTile also fails closed
     * because the stone above still blocks breakability. WorldGen.cs 64808. */
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "locked door fail then door frame");
    check(active(&w, CX, CY), "locked door still active after fail");
    check_i32((int32_t)ttype(&w, CX, CY), 10, "door type kept");
    (void)id;
    (void)above;
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "y0 skips below");
    place(&w, CX, 0, 1);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, 0), TR_WG15_OK, "kill y=0");
    check(!active(&w, CX, 0), "y=0 killed");
    teardown(&sim, &w);
}

static void test_special_unimp_and_lava(void)
{
    /* 395 / 470 / 471 / 475 (empty tile entities) and the
     * BlocksWaterDrawingBehindSelf types (54 ...) now break through the
     * common path. */
    static const uint16_t unimp[] = {
        334, 419, 423
    };
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t i;
    size_t id;

    for (i = 0; i < sizeof(unimp) / sizeof(unimp[0]); i++) {
        char buf[64];

        check(setup(&sim, &w) == 0, "unimp setup");
        apply_prefix(&sim, &w);
        place(&w, CX + 2, CY, unimp[i]);
        snprintf(buf, sizeof(buf), "unimp type %u", (unsigned)unimp[i]);
        check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 2, CY),
                  TR_WG_ERR_UNIMPLEMENTED, buf);
        check(active(&w, CX + 2, CY), "unimp remains");
        check_i32((int32_t)ttype(&w, CX + 2, CY), (int32_t)unimp[i],
                  "unimp type kept");
        check(!active(&w, CX, CY), "prefix kept before unimp");
        teardown(&sim, &w);
    }

    check(setup(&sim, &w) == 0, "hellstone lava");
    place(&w, CX, CY, 58);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill hellstone");
    check(!active(&w, CX, CY), "hellstone inactive");
    id = tid(&w, CX, CY);
    check_i32((int32_t)w.liquid[id].amount, 128, "hellstone lava amount");
    check_i32((int32_t)(w.liquid[id].flags & TR_LIQUID_TYPE_MASK), 1,
              "hellstone lava type");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "cobweb rng");
    place(&w, CX, CY, 51);
    w.wall_type[tid(&w, CX, CY)] = 62;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill cobweb wall 62");
    check(!active(&w, CX, CY), "cobweb killed");
    check(sim.gen_rand.draw_count == 1, "cobweb Next(4) draw");
    teardown(&sim, &w);

    /* WorldGen.cs 46171-46194 AttemptFossilShattering then 46536-46560.
     * Type 404 is no longer a special-unimp KillTile. */
    check(setup(&sim, &w) == 0, "fossil 404");
    place(&w, CX, CY, 404);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill desert fossil");
    check(!active(&w, CX, CY), "fossil killed");
    check_i32((int32_t)ttype(&w, CX, CY), 0, "fossil type cleared");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "ftw 57");
    sim.identity.for_the_worthy = true;
    place(&w, CX, CY, 57);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "getGood ash kill");
    check(!active(&w, CX, CY), "ash killed");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "selfframe neighbor");
    apply_prefix(&sim, &w);
    place(&w, CX + 2, CY, 1);
    place(&w, CX + 3, CY, 454);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 2, CY),
              TR_WG_ERR_UNIMPLEMENTED, "unported neighbor 454");
    check(!active(&w, CX + 2, CY), "stone cleared before 454 frame");
    check(active(&w, CX + 3, CY), "454 remains");
    check_i32((int32_t)ttype(&w, CX + 3, CY), 454, "454 type kept");
    check(!active(&w, CX, CY), "prefix kept before 454 frame");
    teardown(&sim, &w);
}

static void test_skip_framing_grass(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "skip grass");
    sim.skip_framing_during_gen = true;
    place(&w, CX, CY, 2);
    place(&w, CX, CY + 1, 2);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "skip framing grass");
    check(!active(&w, CX, CY), "skip killed grass");
    check_i32(fx(&w, CX, CY + 1), 0, "skip did not reframe neighbor");
    teardown(&sim, &w);
}

static int pass15_wavy_catch(int rc)
{
    /* Source WavyCaverer try/catch swallows only the exact CS exception. */
    if (rc == TR_WG_CS_EXCEPTION)
        return TR_WG15_OK;
    return rc;
}

static int jungle_no_catch(int rc)
{
    /* JunglePass has no source catch. Any nonzero result is propagated. */
    return rc;
}

static void test_alias_and_catch_propagation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int rc;

    check((int)TR_WG_CS_EXCEPTION == 1, "TR_WG_CS_EXCEPTION is 1");
    check((int)TR_WG15_CS_EXCEPTION == 1, "TR_WG15_CS_EXCEPTION is 1");
    check((int)TR_WG15_CS_EXCEPTION == (int)TR_WG_CS_EXCEPTION, "alias equal");
    check((int)TR_WG_ERR_UNIMPLEMENTED < 0, "unimp negative");
    check((int)TR_WG15_OK == (int)TR_WG_OK, "ok is 0");

    check(setup(&sim, &w) == 0, "catch setup");
    apply_prefix(&sim, &w);
    place(&w, CX, H - 1, 1);
    rc = tr_worldgen_kill_tile_basic(&sim, CX, H - 1);
    check_i32(rc, TR_WG_CS_EXCEPTION, "edge kill is generic CS exception");
    check_i32(rc, TR_WG15_CS_EXCEPTION, "edge kill aliases pass-15 CS");
    check_i32(pass15_wavy_catch(rc), TR_WG15_OK, "pass-15 catch swallows 1");
    check_i32(jungle_no_catch(rc), TR_WG_CS_EXCEPTION,
              "jungle propagates 1 unchanged");
    check(active(&w, CX, H - 1), "catch keeps edge tile");
    check(!active(&w, CX, CY), "catch keeps prefix kill");
    check_i32(sim.liquid.num_liquid, 1, "catch keeps prefix liquid");

    place(&w, CX + 2, CY, 334);
    rc = tr_worldgen_kill_tile_basic(&sim, CX + 2, CY);
    check_i32(rc, TR_WG_ERR_UNIMPLEMENTED, "weapon rack is fail-closed");
    check_i32(pass15_wavy_catch(rc), TR_WG_ERR_UNIMPLEMENTED,
              "pass-15 catch does not swallow unimp");
    check_i32(jungle_no_catch(rc), TR_WG_ERR_UNIMPLEMENTED,
              "jungle propagates unimp");
    check(active(&w, CX + 2, CY), "unimp weapon rack remains after catch test");
    teardown(&sim, &w);
}

static void test_inactive_and_edges(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "inactive grass");
    place(&w, CX, CY, 2);
    w.state[tid(&w, CX, CY)].bits &= ~TR_STATE_ACTIVE;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "inactive grass");
    check_i32((int32_t)ttype(&w, CX, CY), 2, "inactive keeps type");
    check(sim.gen_rand.draw_count == 0, "inactive no rng");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "x oob");
    check_i32(tr_worldgen_kill_tile_basic(&sim, -1, CY), TR_WG15_OK, "x<0");
    check_i32(tr_worldgen_kill_tile_basic(&sim, W, CY), TR_WG15_OK, "x==W");
    teardown(&sim, &w);
}

static uint32_t support_paint(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].bits & UINT32_C(0x000000f8);
}

static int32_t support_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int32_t)((w->state[tid(w, x, y)].bits & UINT32_C(0x0e000000)) >> 25);
}

static void test_spread_59_to_70_repeat_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    size_t id;
    size_t nid;
    tr_tile_color_cache_t color = {0, 0, 0};
    uint64_t g0;
    uint64_t m0;

    check(setup(&sim, &w) == 0, "spread 70 setup");
    sim.main_world_surface = 100.0;
    place(&w, CX, CY, 59);
    place(&w, CX + 1, CY, 59);
    id = tid(&w, CX, CY);
    nid = tid(&w, CX + 1, CY);
    w.state[id].bits |= TR_STATE_ACTUATED | UINT32_C(0x02000000)
        | UINT32_C(0x00000018);
    w.visibility[id] |= TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE
        | TR_VIS_WALL_INVISIBLE;
    w.liquid[id].amount = 40;
    w.liquid[id].flags = TR_LIQUID_SKIP;
    w.wall_type[id] = 80;
    w.state[id].frame_x = 18;
    w.state[id].frame_y = 36;
    gs = 7;
    g0 = sim.gen_rand.draw_count;
    m0 = sim.main_rand.draw_count;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 70, 0, color, &gs),
              TR_WG_OK, "spread 59 to 70");
    check_i32((int32_t)ttype(&w, CX, CY), 70, "center mushroom grass");
    check_i32((int32_t)ttype(&w, CX + 1, CY), 59, "repeat false keeps neighbor");
    check(active(&w, CX, CY), "spread keeps active");
    check((w.state[id].bits & TR_STATE_ACTUATED) != 0, "spread keeps actuated");
    check_i32(support_slope(&w, CX, CY), 1, "spread keeps slope");
    check_i32(fx(&w, CX, CY), 18, "spread keeps frameX");
    check_i32(fy(&w, CX, CY), 36, "spread keeps frameY");
    check(support_paint(&w, CX, CY) == 0, "default color clears paint");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) == 0,
          "spread clears fullbright");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) == 0,
          "spread clears invisible");
    check((w.visibility[id] & TR_VIS_WALL_INVISIBLE) != 0,
          "spread keeps wall invisible");
    check_i32((int32_t)w.liquid[id].amount, 40, "spread keeps liquid");
    check((w.liquid[id].flags & TR_LIQUID_SKIP) != 0, "spread keeps skip");
    check_i32((int32_t)w.wall_type[id], 80, "spread keeps wall");
    check_i32(gs, 7, "repeat false leaves grassSpread");
    check(sim.gen_rand.draw_count == g0, "spread no gen rng");
    check(sim.main_rand.draw_count == m0, "spread no main rng");
    check_i32((int32_t)w.tile_type[nid], 59, "neighbor type untouched");
    teardown(&sim, &w);
}

static void test_spread_59_to_70_buried_and_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t gs;
    tr_tile_color_cache_t color = {0, 0, 0};
    int32_t x;
    int32_t y;

    check(setup(&sim, &w) == 0, "buried spread setup");
    sim.main_world_surface = 100.0;
    for (x = CX - 1; x <= CX + 1; x++) {
        for (y = CY - 1; y <= CY + 1; y++)
            place(&w, x, y, 59);
    }
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 70, 0, color, &gs),
              TR_WG_OK, "buried spread ok");
    check_i32((int32_t)ttype(&w, CX, CY), 59, "buried mud stays mud");
    gs = 0;
    check_i32(tr_worldgen_spread_grass(&sim, CX, CY, 59, 70, 0, color, NULL),
              TR_WG_ERR_INVAL, "null grassSpread");
    teardown(&sim, &w);
}

static void test_kill_70_cleanup_and_liquid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t id;
    uint64_t g0;

    check(setup(&sim, &w) == 0, "kill 70 pair setup");
    place(&w, CX, CY, 70);
    place(&w, CX, CY + 1, 70);
    g0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill type 70");
    check(!active(&w, CX, CY), "70 killed");
    check_i32((int32_t)ttype(&w, CX, CY), 0, "70 type 0");
    check_i32(fx(&w, CX, CY), -1, "70 frameX -1");
    check_i32(fy(&w, CX, CY), -1, "70 frameY -1");
    check(active(&w, CX, CY + 1), "70 neighbor remains");
    check(fx(&w, CX, CY + 1) >= 0, "70 neighbor framed");
    check(sim.gen_rand.draw_count == g0, "kill 70 pair no extra rng");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "kill 70 liquid setup");
    place(&w, CX, CY, 70);
    id = tid(&w, CX, CY);
    w.state[id].bits |= TR_STATE_ACTUATED | UINT32_C(0x00000010)
        | UINT32_C(0x02000000);
    w.visibility[id] |= TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE;
    set_liquid(&w, CX, CY, 90, TR_LIQUID_SKIP);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill 70 liquid");
    check(!active(&w, CX, CY), "liquid 70 inactive");
    check((w.state[id].bits & TR_STATE_ACTUATED) == 0, "kill 70 clears actuated");
    check(support_paint(&w, CX, CY) == 0, "kill 70 clears paint");
    check((w.visibility[id] & (TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE))
          == 0, "kill 70 clears coating");
    check_i32((int32_t)w.liquid[id].amount, 90, "kill 70 keeps liquid");
    check_i32(sim.liquid.num_liquid, 1, "kill 70 enqueues liquid");
    check((lflags(&w, CX, CY) & TR_LIQUID_CHECKING) != 0, "kill 70 checking");
    check((lflags(&w, CX, CY) & TR_LIQUID_SKIP) == 0, "kill 70 clears skip");
    teardown(&sim, &w);
}

static void test_cleanup_kill_pillar_and_place_gap(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    int32_t rc;

    /* 1-wide type 70 pillar: left and right inactive, cleanup KillTile. */
    check(setup(&sim, &w) == 0, "cleanup pillar setup");
    place(&w, CX, CY, 70);
    check(!active(&w, CX - 1, CY), "pillar left empty");
    check(!active(&w, CX + 1, CY), "pillar right empty");
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "cleanup kill pillar");
    check(!active(&w, CX, CY), "pillar removed");
    check_i32((int32_t)ttype(&w, CX, CY), 0, "pillar type 0");
    teardown(&sim, &w);

    /* Inactive gap between two active cells: cleanup PlaceTile 59. */
    check(setup(&sim, &w) == 0, "cleanup gap setup");
    place(&w, CX - 1, CY, 70);
    place(&w, CX + 1, CY, 59);
    rc = tr_worldgen_place_tile(&sim, CX, CY, 59, false, false, -1, 0);
    check_i32(rc, 1, "cleanup place 59 in gap");
    check(active(&w, CX, CY), "gap filled");
    check_i32((int32_t)ttype(&w, CX, CY), 59, "gap is mud");
    check_i32((int32_t)ttype(&w, CX - 1, CY), 70, "left 70 kept");
    check_i32((int32_t)ttype(&w, CX + 1, CY), 59, "right mud kept");
    teardown(&sim, &w);

    check(setup(&sim, &w) == 0, "cleanup reject setup");
    place(&w, CX, CY, 334);
    tr_tile_encode(&w, tid(&w, CX, CY), rec);
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY),
              TR_WG_ERR_UNIMPLEMENTED, "cleanup rejects weapon rack");
    tr_tile_encode(&w, tid(&w, CX, CY), rec2);
    check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "unsupported kill does not mutate");
    teardown(&sim, &w);
}

static void test_paint_and_actuated(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t id;

    check(setup(&sim, &w) == 0, "paint setup");
    place(&w, CX, CY, 1);
    id = tid(&w, CX, CY);
    w.state[id].bits |= TR_STATE_ACTUATED;
    w.state[id].bits |= UINT32_C(0x00000008);
    w.visibility[id] |= TR_VIS_TILE_FULLBRIGHT | TR_VIS_TILE_INVISIBLE;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill painted");
    check((w.state[id].bits & TR_STATE_ACTIVE) == 0, "active cleared");
    check((w.state[id].bits & TR_STATE_ACTUATED) == 0, "actuated cleared");
    check((w.state[id].bits & UINT32_C(0x000000f8)) == 0, "color cleared");
    check((w.visibility[id] & TR_VIS_TILE_FULLBRIGHT) == 0, "fullbright cleared");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) == 0, "invisible cleared");
    teardown(&sim, &w);
}

static void test_kill_chest_and_dresser_during_gen(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_worldgen_buried_chest_workspace_t *chests;

    check(setup(&sim, &w) == 0, "kill chest gen setup");
    chests = (tr_worldgen_buried_chest_workspace_t *)calloc(1, sizeof(*chests));
    check(chests != NULL, "alloc chests");
    sim.chests = chests;
    sim.skip_framing_during_gen = true;

    /* Empty chest (21) is destroyed and its slot is cleared. */
    place(&w, CX, CY, 21);
    w.state[tid(&w, CX, CY)].frame_x = 18;
    w.state[tid(&w, CX, CY)].frame_y = 18;
    chests->chests[0].occupied = 1;
    chests->chests[0].x = CX - 1;
    chests->chests[0].y = CY - 1;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX, CY), TR_WG15_OK,
              "kill empty chest 21");
    check(!active(&w, CX, CY), "empty chest tile cleared");
    check_i32(chests->chests[0].occupied, 0, "empty chest slot cleared");

    /* Non-empty chest (21) survives KillTile during worldgen. */
    place(&w, CX + 4, CY, 21);
    w.state[tid(&w, CX + 4, CY)].frame_x = 36;
    w.state[tid(&w, CX + 4, CY)].frame_y = 0;
    chests->chests[1].occupied = 1;
    chests->chests[1].x = CX + 4;
    chests->chests[1].y = CY;
    chests->chests[1].item[0].type = 29;
    chests->chests[1].item[0].stack = 1;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 4, CY), TR_WG15_OK,
              "kill filled chest 21 survives");
    check(active(&w, CX + 4, CY), "filled chest tile survives");
    check_i32((int32_t)ttype(&w, CX + 4, CY), 21, "filled chest type kept");
    check_i32(chests->chests[1].occupied, 1, "filled chest slot kept");

    /* Empty dresser (88) is destroyed. */
    place(&w, CX + 8, CY, 88);
    w.state[tid(&w, CX + 8, CY)].frame_x = 36;
    w.state[tid(&w, CX + 8, CY)].frame_y = 18;
    chests->chests[2].occupied = 1;
    chests->chests[2].x = CX + 6;
    chests->chests[2].y = CY - 1;
    check_i32(tr_worldgen_kill_tile_basic(&sim, CX + 8, CY), TR_WG15_OK,
              "kill empty dresser 88");
    check(!active(&w, CX + 8, CY), "empty dresser tile cleared");
    check_i32(chests->chests[2].occupied, 0, "empty dresser slot cleared");

    sim.chests = NULL;
    free(chests);
    teardown(&sim, &w);
}

int main(void)
{
    test_inval_and_range();
    test_add_water_edge_and_primary();
    test_skip_flag_and_buffer();
    test_kill_four_types_and_inactive();
    test_kill_liquid_and_no_liquid();
    test_frames_pair_and_merge();
    test_result_contract_and_prior_mutation();
    test_skip_framing_and_gen_false();
    test_overflow_and_repeated();
    test_paint_and_actuated();
    test_census_types_and_frames();
    test_mutation_order_and_partial();
    test_breakability_and_fail();
    test_special_unimp_and_lava();
    test_skip_framing_grass();
    test_alias_and_catch_propagation();
    test_inactive_and_edges();
    test_spread_59_to_70_repeat_false();
    test_spread_59_to_70_buried_and_inval();
    test_kill_70_cleanup_and_liquid();
    test_cleanup_kill_pillar_and_place_gap();
    test_kill_chest_and_dresser_during_gen();
    if (g_fails) {
        fprintf(stderr, "%d FAIL\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_pass_015_support_test\n");
    return 0;
}
