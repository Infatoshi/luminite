#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_wood_tree_walls.h"

static const char k_in[] =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b044/manifest.json";
static const char k_out[] =
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b045/manifest.json";

enum {
    TR_TILE_LIVING_WOOD = 191,
    TR_WALL_LIVING_WOOD_UNSAFE = 244
};

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_u16(uint16_t got, uint16_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%u want=%u\n", name, (unsigned)got,
                (unsigned)want);
        g_fails++;
    }
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;
    if (sim->verify) {
        (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls,
                                       TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls,
                                       TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest);
}

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tr_tile_id(w, x, y)];
}

static void set_type(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    w->tile_type[tr_tile_id(w, x, y)] = type;
}

static void set_wall(tr_world_t *w, int32_t x, int32_t y, uint16_t wall)
{
    w->wall_type[tr_tile_id(w, x, y)] = wall;
}

static void fill_3x3_type(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    int32_t dx;
    int32_t dy;
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++)
            set_type(w, x + dx, y + dy, type);
    }
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, 80, 80) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = 80;
    sim->identity.max_tiles_y = 80;
    sim->main_world_surface = 50.0;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static void test_units(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(tr_worldgen_wood_tree_walls(NULL) == TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_ERR_INVAL, "null world");

    setup_unit(&sim, &w, 12345);
    fill_3x3_type(&w, 40, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    set_type(&w, 40, 39, 1);
    set_type(&w, 39, 40, 1);
    set_type(&w, 41, 40, 1);
    set_type(&w, 40, 41, 1);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "diagonal rc");
    check_u16(wall_at(&w, 40, 40), (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE,
              "cardinal holes still write wall 244");
    check(sim.gen_rand.draw_count == 0 && sim.main_rand.draw_count == 0,
          "unit draws stay 0");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12345);
    fill_3x3_type(&w, 40, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    set_type(&w, 39, 39, 1);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "bad corner rc");
    check_u16(wall_at(&w, 40, 40), 0, "bad diagonal blocks write");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12345);
    fill_3x3_type(&w, 40, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    set_type(&w, 39, 39, 1);
    set_wall(&w, 39, 39, (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "wall244 corner rc");
    check_u16(wall_at(&w, 40, 40), (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE,
              "diagonal wall 244 allows write");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12345);
    fill_3x3_type(&w, 40, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    set_type(&w, 40, 40, 0);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "neighbor trigger rc");
    check_u16(wall_at(&w, 40, 40), (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE,
              "cardinal type 191 triggers center");
    check_u16(type_at(&w, 40, 40), 0, "pass does not write tile type");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12345);
    fill_3x3_type(&w, 40, 24, (uint16_t)TR_TILE_LIVING_WOOD);
    fill_3x3_type(&w, 24, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "margin skip rc");
    check_u16(wall_at(&w, 40, 24), 0, "y=24 is not scanned");
    check_u16(wall_at(&w, 24, 40), 0, "x=24 is not scanned");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12345);
    sim.main_world_surface = 40.5;
    fill_3x3_type(&w, 40, 40, (uint16_t)TR_TILE_LIVING_WOOD);
    fill_3x3_type(&w, 50, 41, (uint16_t)TR_TILE_LIVING_WOOD);
    check(tr_worldgen_wood_tree_walls(&sim) == TR_WG_OK, "surface double rc");
    check_u16(wall_at(&w, 40, 40), (uint16_t)TR_WALL_LIVING_WOOD_UNSAFE,
              "y=40 < 40.5 is scanned");
    check_u16(wall_at(&w, 50, 41), 0, "y=41 < 40.5 is false");
    tr_world_free(&w);
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_units();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL wood_tree_walls unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS wood_tree_walls unit\n");

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL wood_tree_walls init rc=%d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, k_in);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL wood_tree_walls load b044 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    seed_pass_streams(&sim);
    rc = tr_worldgen_wood_tree_walls(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL wood_tree_walls pass 44 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL wood_tree_walls rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.draw_count != 0 || sim.main_rand.draw_count != 0) {
        fprintf(stderr, "FAIL wood_tree_walls expected 0 draws\n");
        print_rng("wood_tree_walls mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, k_out, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL wood_tree_walls b044->b045 rc=%d first field above\n",
                rc);
        print_rng("wood_tree_walls mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("PASS wood_tree_walls b044->b045 ");
    print_rng("wood_tree_walls", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
