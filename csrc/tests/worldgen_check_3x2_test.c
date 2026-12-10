#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_tile_core.h"

enum {
    W = 32,
    H = 32,
    OX = 10,
    OY = 10,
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
    sim->skip_framing_during_gen = true;
    sim->destroy_object = false;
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
    sim->tile_solid[53] = 1;
    sim->tile_solid[59] = 1;
    sim->tile_solid[112] = 1;
    sim->tile_solid[116] = 1;
    sim->tile_solid[165] = 1;
    sim->tile_solid[187] = 0;
    sim->tile_solid[234] = 1;
    sim->tile_solid[396] = 1;
    sim->tile_solid[397] = 1;
    sim->tile_solid[398] = 1;
    sim->tile_solid[399] = 1;
    sim->tile_solid[400] = 1;
    sim->tile_solid[401] = 1;
    sim->tile_solid[402] = 1;
    sim->tile_solid[403] = 1;
    sim->tile_solid[404] = 1;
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

static void place_cell(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                       int16_t frame_x, int16_t frame_y)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = frame_x;
    w->state[id].frame_y = frame_y;
}

static void place_pile(tr_world_t *w, int32_t ox, int32_t oy, int32_t style,
                       int32_t support)
{
    int32_t k;
    int32_t l;
    int32_t origin = style * 54;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            place_cell(w, ox + k, oy + l, (uint16_t)TR_TILE_LARGE_PILE2,
                       (int16_t)(k * 18 + origin), (int16_t)(l * 18));
        }
        place_cell(w, ox + k, oy + 2, (uint16_t)support, 0, 0);
    }
}

static int pile_intact(const tr_world_t *w, int32_t ox, int32_t oy, int32_t style)
{
    int32_t k;
    int32_t l;
    int32_t origin = style * 54;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            if (!active(w, ox + k, oy + l)
                || ttype(w, ox + k, oy + l) != (uint16_t)TR_TILE_LARGE_PILE2
                || fx(w, ox + k, oy + l) != (int16_t)(k * 18 + origin)
                || fy(w, ox + k, oy + l) != (int16_t)(l * 18))
                return 0;
        }
    }
    return 1;
}

static int pile_gone(const tr_world_t *w, int32_t ox, int32_t oy)
{
    int32_t k;
    int32_t l;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 2; l++) {
            if (active(w, ox + k, oy + l)
                && ttype(w, ox + k, oy + l) == (uint16_t)TR_TILE_LARGE_PILE2)
                return 0;
        }
    }
    return 1;
}

static void test_inval_and_recursion(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check_i32(tr_worldgen_check_3x2(NULL, OX, OY, TR_TILE_LARGE_PILE2),
              TR_WG_ERR_INVAL, "null sim");
    check(setup(&sim, &w) == 0, "inval setup");
    check_i32(tr_worldgen_check_3x2(&sim, -1, OY, TR_TILE_LARGE_PILE2),
              TR_WG_CS_EXCEPTION, "oob x");
    check_i32(tr_worldgen_check_3x2(&sim, OX, OY, 14), TR_WG_ERR_UNIMPLEMENTED,
              "unsupported type");
    place_pile(&w, OX, OY, 29, 53);
    sim.destroy_object = true;
    check_i32(tr_worldgen_check_3x2(&sim, OX, OY, TR_TILE_LARGE_PILE2), TR_WG_OK,
              "recursion guard");
    check(sim.destroy_object, "recursion leaves destroy_object true");
    check(pile_intact(&w, OX, OY, 29), "recursion does not mutate");
    sim.destroy_object = false;
    teardown(&sim, &w);
}

static void test_false_before_after_keep(int32_t style, int32_t support,
                                         const char *name)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char buf[128];

    check(setup(&sim, &w) == 0, name);
    place_pile(&w, OX, OY, style, support);
    check(!sim.destroy_object, name);
    snprintf(buf, sizeof(buf), "%s check", name);
    check_i32(tr_worldgen_check_3x2(&sim, OX + 1, OY + 1, TR_TILE_LARGE_PILE2),
              TR_WG_OK, buf);
    check(!sim.destroy_object, name);
    snprintf(buf, sizeof(buf), "%s intact", name);
    check(pile_intact(&w, OX, OY, style), buf);
    snprintf(buf, sizeof(buf), "%s support", name);
    check(ttype(&w, OX, OY + 2) == (uint16_t)support, buf);
    teardown(&sim, &w);
}

static void test_false_before_after_destroy(int32_t style, int32_t support,
                                            const char *name)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char buf[128];

    check(setup(&sim, &w) == 0, name);
    place_pile(&w, OX, OY, style, support);
    check(!sim.destroy_object, name);
    snprintf(buf, sizeof(buf), "%s check", name);
    check_i32(tr_worldgen_check_3x2(&sim, OX, OY, TR_TILE_LARGE_PILE2), TR_WG_OK,
              buf);
    check(!sim.destroy_object, name);
    snprintf(buf, sizeof(buf), "%s gone", name);
    check(pile_gone(&w, OX, OY), buf);
    snprintf(buf, sizeof(buf), "%s support remains", name);
    check(active(&w, OX, OY + 2) && ttype(&w, OX, OY + 2) == (uint16_t)support,
          buf);
    teardown(&sim, &w);
}

static void test_type_187_goldens(void)
{
    int32_t style;

    for (style = 29; style <= 34; style++) {
        char buf[64];

        snprintf(buf, sizeof(buf), "sand style %d", (int)style);
        test_false_before_after_keep(style, 53, buf);
        snprintf(buf, sizeof(buf), "hardened style %d", (int)style);
        test_false_before_after_keep(style, TR_TILE_HARDENED_SAND, buf);
        snprintf(buf, sizeof(buf), "sandstone style %d", (int)style);
        test_false_before_after_keep(style, TR_TILE_SANDSTONE, buf);
        snprintf(buf, sizeof(buf), "fossil 404 style %d", (int)style);
        test_false_before_after_destroy(style, TR_TILE_DESERT_FOSSIL, buf);
    }
    test_false_before_after_keep(29, 112, "ebonsand");
    test_false_before_after_keep(30, 397, "hardened 397");
    test_false_before_after_keep(31, 396, "sandstone 396");
    test_false_before_after_destroy(32, 0, "dirt support");
}

static void test_atomic_failure(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t oy = H - 3;

    check(setup(&sim, &w) == 0, "atomic setup");
    place_pile(&w, OX, oy, 29, TR_TILE_DESERT_FOSSIL);
    /* 3x3 KillTile visits y=H-1. KillTile of that row is a C# exception. */
    place_cell(&w, OX, H - 1, (uint16_t)TR_TILE_LARGE_PILE2, 0, 0);
    check(!sim.destroy_object, "atomic before");
    check_i32(tr_worldgen_check_3x2(&sim, OX, oy, TR_TILE_LARGE_PILE2),
              TR_WG_CS_EXCEPTION, "atomic KillTile fail");
    check(!sim.destroy_object, "atomic restores false");
    teardown(&sim, &w);
}

static void test_kill_tile_named_path(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "kill setup");
    place_cell(&w, OX, OY, 53, 0, 0);
    check_i32(tr_worldgen_kill_tile_basic(&sim, OX, OY), TR_WG_OK, "kill sand");
    check(!active(&w, OX, OY), "sand cleared");
    check_i32(ttype(&w, OX, OY), 0, "sand type 0");
    teardown(&sim, &w);
}

static void test_direct_tile_core_frame_api(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "frame api setup");
    place_pile(&w, OX, OY, 29, 53);
    check_i32(tr_worldgen_tile_frame(&sim, OX, OY, 0), TR_WG_OK,
              "tile_frame routes 187");
    check(pile_intact(&w, OX, OY, 29), "tile_frame keep");
    check_i32(tr_worldgen_square_tile_frame(&sim, OX, OY, 1), TR_WG_OK,
              "square_tile_frame");
    check(!sim.destroy_object, "frame api leaves false");
    teardown(&sim, &w);
}

int main(void)
{
    test_inval_and_recursion();
    test_type_187_goldens();
    test_atomic_failure();
    test_kill_tile_named_path();
    test_direct_tile_core_frame_api();
    if (g_fails) {
        fprintf(stderr, "FAIL worldgen_check_3x2 failures=%d\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_check_3x2 destroy_object recursion atomic goldens "
           "styles=29-34 supports=sand,hardened,sandstone,fossil404\n");
    return 0;
}
