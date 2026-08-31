#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/world.h"
#include "terraria/worldgen_queries.h"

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

static void test_ocean_level(void)
{
    check(tr_worldgen_ocean_level(10.0, 20.0) == 55.0,
          "oceanLevel (10+20)/2+40");
    check(tr_worldgen_ocean_level(0.0, 0.0) == 40.0, "oceanLevel zero layers");
    check(TR_WORLDGEN_BEACH_DISTANCE == 380, "beachDistance 380");
}

static void test_ocean_depths_null(void)
{
    check_i32(tr_worldgen_ocean_depths(NULL, 0, 0), 0, "null sim not ocean");
}

static void test_ocean_depths_identity_width(void)
{
    tr_worldgen_sim_t sim;

    memset(&sim, 0, sizeof(sim));
    sim.main_world_surface = 10.0;
    sim.main_rock_layer = 20.0;
    sim.identity.max_tiles_x = 1200;

    check_i32(tr_worldgen_ocean_depths(&sim, 0, 56), 0, "y > oceanLevel");
    check_i32(tr_worldgen_ocean_depths(&sim, 0, 55), 1,
              "left beach at oceanLevel");
    check_i32(tr_worldgen_ocean_depths(&sim, 379, 55), 1, "x 379 < 380");
    check_i32(tr_worldgen_ocean_depths(&sim, 380, 55), 0, "x 380 not beach");
    check_i32(tr_worldgen_ocean_depths(&sim, 600, 10), 0, "inland shallow");
    check_i32(tr_worldgen_ocean_depths(&sim, 820, 55), 0,
              "x == max-beach not ocean");
    check_i32(tr_worldgen_ocean_depths(&sim, 821, 55), 1, "x > max-beach");
    check_i32(tr_worldgen_ocean_depths(&sim, 1199, 0), 1, "right edge");
}

static void test_ocean_depths_world_width(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    memset(&sim, 0, sizeof(sim));
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 800, 40) == 0, "query world alloc");
    sim.world = &w;
    sim.main_world_surface = 4.0;
    sim.main_rock_layer = 6.0;
    sim.identity.max_tiles_x = 9999;
    check_i32(tr_worldgen_ocean_depths(&sim, 379, 5), 1,
              "world width left beach");
    check_i32(tr_worldgen_ocean_depths(&sim, 400, 5), 0,
              "world width inland wins over identity");
    check_i32(tr_worldgen_ocean_depths(&sim, 421, 5), 1,
              "world width right beach 800-380");
    tr_world_free(&w);
}

int main(void)
{
    test_ocean_level();
    test_ocean_depths_null();
    test_ocean_depths_identity_width();
    test_ocean_depths_world_width();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_queries %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_queries\n");
    return 0;
}
