#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/world.h"
#include "terraria/worldgen_pass_019_mud_caves_grass.h"
#include "terraria/worldgen_spread_grass.h"

enum {
    W = 32,
    H = 32,
    SOLID_LEN = 699,
    TR_TILE_STONE = 1
};

static uint8_t g_solid[SOLID_LEN];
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

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active)
{
    size_t id;

    id = tid(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    memset(sim, 0, sizeof(*sim));
    if (tr_world_alloc(w, W, H) != 0)
        return -1;
    sim->world = w;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->identity.not_the_bees = false;
    sim->gen = 1;
    sim->main_world_surface = 100.0;
    memset(g_solid, 0, sizeof(g_solid));
    g_solid[0] = 1;
    g_solid[1] = 1;
    g_solid[59] = 1;
    g_solid[60] = 1;
    g_solid[396] = 1;
    sim->tile_solid = g_solid;
    sim->tile_solid_len = SOLID_LEN;
    return 0;
}

static void test_native_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check_i32(tr_worldgen_pass_mud_caves_to_grass(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_ERR_INVAL,
              "null world");
    check(setup(&sim, &w) == 0, "inval setup");
    sim.identity.max_tiles_x = 0;
    set_tile(&w, 15, 15, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_ERR_INVAL,
              "zero identity");
    check(type_at(&w, 15, 15) == TR_TILE_MUD, "inval no mutation");
    tr_world_free(&w);
}

static void test_not_the_bees_rejects_before_mutation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "bees setup");
    set_tile(&w, 15, 15, TR_TILE_MUD, 1);
    sim.small_consecutives_found = 7;
    sim.small_consecutives_eliminated = 3;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim),
              TR_WG_ERR_UNIMPLEMENTED, "bees true");
    check(type_at(&w, 15, 15) == TR_TILE_MUD, "bees no grass");
    check(active_at(&w, 15, 15), "bees no kill");
    check_i32(sim.small_consecutives_found, 7, "bees found unchanged");
    check_i32(sim.small_consecutives_eliminated, 3, "bees elim unchanged");
    tr_world_free(&w);
}

static void test_zero_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "rng setup");
    set_tile(&w, 15, 15, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "rng pass");
    check_i32((int32_t)sim.gen_rand.call_count, 0, "gen calls 0");
    check_i32((int32_t)sim.main_rand.call_count, 0, "main calls 0");
    check_i32((int32_t)sim.gen_rand.draw_count, 0, "gen draws 0");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "main draws 0");
    tr_world_free(&w);
}

static void test_identity_y_exceeds_world(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "idy setup");
    sim.identity.max_tiles_y = 40;
    set_tile(&w, 0, 0, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_ERR_RANGE,
              "maxY > height");
    tr_world_free(&w);
}

static void test_identity_x_exceeds_world(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "idx setup");
    sim.identity.max_tiles_x = 40;
    set_tile(&w, 0, 0, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_ERR_RANGE,
              "maxX > width");
    tr_world_free(&w);
}

static void test_isolated_mud_becomes_grass_then_killed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "iso setup");
    set_tile(&w, 15, 15, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "iso pass");
    check(type_at(&w, 15, 15) == TR_TILE_JUNGLE_GRASS, "spread 59 to 60");
    check(!active_at(&w, 15, 15), "isolated clump killed");
    check_i32(sim.small_consecutives_found, 1, "iso found");
    check_i32(sim.small_consecutives_eliminated, 1, "iso elim");
    tr_world_free(&w);
}

static void test_enclosed_block_survives(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w) == 0, "enc setup");
    for (x = 12; x < 18; x++) {
        for (y = 12; y < 18; y++)
            set_tile(&w, x, y, TR_TILE_MUD, 1);
    }
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "enc pass");
    check(type_at(&w, 15, 15) == TR_TILE_MUD, "interior stays mud");
    check(active_at(&w, 15, 15), "large blob kept");
    check(type_at(&w, 12, 12) == TR_TILE_JUNGLE_GRASS, "exposed corner grass");
    check(active_at(&w, 12, 12), "corner kept");
    check(sim.small_consecutives_found > 0, "short columns found");
    check_i32(sim.small_consecutives_eliminated, 0, "flood >=20 not elim");
    tr_world_free(&w);
}

static void test_inactive_skips_spread(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "ina setup");
    set_tile(&w, 15, 15, TR_TILE_MUD, 0);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "ina pass");
    check(type_at(&w, 15, 15) == TR_TILE_MUD, "inactive type");
    check(!active_at(&w, 15, 15), "stays inactive");
    tr_world_free(&w);
}

static void test_clump_x_half_open(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "xh setup");
    set_tile(&w, 8, 15, TR_TILE_STONE, 1);
    set_tile(&w, 10, 15, TR_TILE_STONE, 1);
    set_tile(&w, 21, 15, TR_TILE_STONE, 1);
    set_tile(&w, 23, 15, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "xh pass");
    check(active_at(&w, 8, 15), "x 8 disconnected from scan");
    check(!active_at(&w, 10, 15), "x 10 scanned");
    check(!active_at(&w, 21, 15), "x 21 scanned");
    check(active_at(&w, 23, 15), "x 23 disconnected from scan");
    tr_world_free(&w);
}

static void test_two_by_two_killed_once(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "2x2 setup");
    set_tile(&w, 14, 14, TR_TILE_STONE, 1);
    set_tile(&w, 15, 14, TR_TILE_STONE, 1);
    set_tile(&w, 14, 15, TR_TILE_STONE, 1);
    set_tile(&w, 15, 15, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "2x2 pass");
    check(!active_at(&w, 14, 14), "2x2 a");
    check(!active_at(&w, 15, 14), "2x2 b");
    check(!active_at(&w, 14, 15), "2x2 c");
    check(!active_at(&w, 15, 15), "2x2 d");
    check_i32(sim.small_consecutives_found, 1, "first column only");
    check_i32(sim.small_consecutives_eliminated, 1, "one elim");
    tr_world_free(&w);
}

static void test_null_tile_solid_inactive_ok(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "nts setup");
    sim.tile_solid = NULL;
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK,
              "all inactive no solid");
    set_tile(&w, 15, 15, TR_TILE_MUD, 1);
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_ERR_INVAL,
              "active needs tileSolid");
    check(type_at(&w, 15, 15) == TR_TILE_MUD, "solid-null no spread");
    tr_world_free(&w);
}

static void test_found_reset_after_grass(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "rst setup");
    sim.small_consecutives_found = 50;
    sim.small_consecutives_eliminated = 40;
    check_i32(tr_worldgen_pass_mud_caves_to_grass(&sim), TR_WG_OK, "rst pass");
    check_i32(sim.small_consecutives_found, 0, "found reset");
    check_i32(sim.small_consecutives_eliminated, 0, "elim reset");
    tr_world_free(&w);
}

int main(void)
{
    test_native_inval();
    test_not_the_bees_rejects_before_mutation();
    test_zero_rng();
    test_identity_y_exceeds_world();
    test_identity_x_exceeds_world();
    test_isolated_mud_becomes_grass_then_killed();
    test_enclosed_block_survives();
    test_inactive_skips_spread();
    test_clump_x_half_open();
    test_two_by_two_killed_once();
    test_null_tile_solid_inactive_ok();
    test_found_reset_after_grass();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_pass_019_mud_caves_grass %d checks\n",
                g_fails);
        return 1;
    }
    printf("PASS worldgen_pass_019_mud_caves_grass\n");
    return 0;
}
