#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_muds_walls.h"
#include "terraria/worldgen_sim.h"

#define B096 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b096/manifest.json"
#define B097 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b097/manifest.json"

enum {
    SITE_MW_NEXT2 = 9600,
    SITE_MW_NEXT3 = 9601,
    UNIT_CALL_CAP = 4096,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_MUD_UNSAFE = 15,
    TR_WALL_DIRT_UNSAFE1 = 59,
    TR_WALL_JUNGLE_UNSAFE = 64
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
    printf("%s jungleMinX=%d jungleMaxX=%d gen_draws=%llu main_draws=%llu "
           "gen_state=%016llx main_state=%016llx gen_transcript=%016llx "
           "main_transcript=%016llx overflow=%d\n",
           tag,
           (int)sim->jungle_min_x,
           (int)sim->jungle_max_x,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static uint16_t wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tid(w, x, y)];
}

static uint32_t count_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint32_t n = 0;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return 0;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed, tr_rng_call_t *calls)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    /* y band is (double)y < worldSurface+20. -19.0 yields y==0 only. */
    sim->main_world_surface = -19.0;
    sim->jungle_min_x = -1;
    sim->jungle_max_x = -1;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static void place_grass(tr_world_t *w, int32_t x, int32_t y)
{
    size_t id = tid(w, x, y);
    w->tile_type[id] = (uint16_t)TR_TILE_JUNGLE_GRASS;
    w->state[id].bits |= TR_STATE_ACTIVE;
}

static void fill_walls(tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            w->wall_type[tid(w, x, y)] = wall;
    }
}

static void test_units(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    uint32_t next2;
    uint32_t next3;
    int32_t seed;
    int saw_skip3 = 0;
    int saw_paint = 0;

    check(tr_worldgen_muds_walls_in_jungle(NULL) == TR_WG_ERR_INVAL, "null sim");

    setup_unit(&sim, &w, 20, 8, 12345, calls);
    fill_walls(&w, (uint16_t)TR_WALL_DIRT_UNSAFE);
    place_grass(&w, 8, 0);
    place_grass(&w, 14, 0);
    check(tr_worldgen_muds_walls_in_jungle(&sim) == TR_WG_OK, "span rc");
    check_i32(sim.jungle_min_x, 8, "jungleMinX left scan");
    check_i32(sim.jungle_max_x, 14, "jungleMaxX right scan");
    check(sim.main_rand.draw_count == 0, "unit main_rand unused");
    next2 = count_site(&sim.gen_rand, SITE_MW_NEXT2);
    next3 = count_site(&sim.gen_rand, SITE_MW_NEXT3);
    /* interior2 x=10..12 skip Next(2). interior3 x=11 skips Next(3). */
    check_i32((int32_t)next2, 4, "Next(2) only on edge x 8,9,13,14");
    check(next3 >= 2u && next3 <= 6u, "Next(3) skips fully interior x=11");
    check_i32((int32_t)wall_at(&w, 11, 0), TR_WALL_MUD_UNSAFE,
              "interior x paints wall 15 without RNG");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 8, 12345, calls);
    fill_walls(&w, (uint16_t)TR_WALL_JUNGLE_UNSAFE);
    place_grass(&w, 8, 0);
    place_grass(&w, 14, 0);
    check(tr_worldgen_muds_walls_in_jungle(&sim) == TR_WG_OK, "keep wall 64 rc");
    check_i32((int32_t)wall_at(&w, 11, 0), TR_WALL_JUNGLE_UNSAFE,
              "non 2/59 wall is not replaced");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 8, 7, calls);
    fill_walls(&w, (uint16_t)TR_WALL_DIRT_UNSAFE1);
    place_grass(&w, 8, 0);
    place_grass(&w, 14, 0);
    check(tr_worldgen_muds_walls_in_jungle(&sim) == TR_WG_OK, "wall 59 rc");
    check_i32((int32_t)wall_at(&w, 11, 0), TR_WALL_MUD_UNSAFE,
              "wall 59 becomes 15");
    tr_world_free(&w);

    for (seed = 1; seed <= 200 && (!saw_skip3 || !saw_paint); seed++) {
        setup_unit(&sim, &w, 20, 8, seed, calls);
        fill_walls(&w, (uint16_t)TR_WALL_DIRT_UNSAFE);
        place_grass(&w, 8, 0);
        check(tr_worldgen_muds_walls_in_jungle(&sim) == TR_WG_OK, "edge column rc");
        check_i32(sim.jungle_min_x, 8, "single-column min");
        check_i32(sim.jungle_max_x, 8, "single-column max");
        next2 = count_site(&sim.gen_rand, SITE_MW_NEXT2);
        next3 = count_site(&sim.gen_rand, SITE_MW_NEXT3);
        check_i32((int32_t)next2, 1, "single column always Next(2)");
        if (next3 == 0u) {
            check_i32((int32_t)wall_at(&w, 8, 0), TR_WALL_DIRT_UNSAFE,
                      "Next(2)==0 skips Next(3) and paint");
            saw_skip3 = 1;
        } else {
            check_i32((int32_t)next3, 1, "Next(2)!=0 draws Next(3) once");
            if (wall_at(&w, 8, 0) == (uint16_t)TR_WALL_MUD_UNSAFE)
                saw_paint = 1;
            else
                check_i32((int32_t)wall_at(&w, 8, 0), TR_WALL_DIRT_UNSAFE,
                          "Next(3)==0 leaves wall 2");
        }
        tr_world_free(&w);
    }
    check(saw_skip3, "found Next(2)==0 short-circuit seed");
    check(saw_paint, "found Next(2) and Next(3) paint seed");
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
        fprintf(stderr, "FAIL muds_walls_in_jungle unit checks fails=%d\n",
                g_fails);
        return 1;
    }
    printf("PASS muds_walls_in_jungle unit short-circuit\n");

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL init rc=%d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, B096);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b096 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 96;
    rc = tr_worldgen_muds_walls_in_jungle(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL pass 96 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "FAIL main_draws=%llu want=0\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B097, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL match b097 rc=%d first field above\n", rc);
        print_rng("muds_walls mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("PASS muds_walls_in_jungle b096->b097 "
           "root=be0e195006dab1b1e1a949a2330cfb3380cd84ff7fd8e6de8966055ffcb209d3 ");
    print_rng("muds_walls", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
