#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_025_dirt_to_mud.h"
#include "terraria/worldgen_pass_026_silt.h"

#define B025 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b025"
#define B026 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b026"
#define B027 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b027"

enum {
    SITE_P25_X = 2500,
    SITE_P25_Y_CLASSIC = 2501,
    SITE_P25_Y_REMIX = 2502,
    SITE_P25_STR = 2503,
    SITE_P25_STEPS = 2504,
    SITE_P26_X = 2600,
    SITE_P26_Y_CLASSIC = 2601,
    SITE_P26_Y_REMIX = 2602,
    SITE_P26_STR1 = 2603,
    SITE_P26_STEPS1 = 2604,
    SITE_P26_STR2 = 2605,
    SITE_P26_STEPS2 = 2606,
    SITE_TR_REMIX_STR = 802,
    SITE_TR_VEL_X = 805,
    UNIT_CALL_CAP = 65536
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

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%llu want=%llu\n", name,
                (unsigned long long)got, (unsigned long long)want);
        g_fails++;
    }
}

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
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

static const tr_rng_call_t *first_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return NULL;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            return &s->calls[i];
    }
    return NULL;
}

static void fill(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);
            w->tile_type[id] = type;
            if (active)
                w->state[id].bits |= TR_STATE_ACTIVE;
            else
                w->state[id].bits &= ~TR_STATE_ACTIVE;
        }
    }
}

static void fill_wall(tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            w->wall_type[tr_tile_id(w, x, y)] = wall;
    }
}

static int32_t count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tr_tile_id(w, x, y)] == type)
                n++;
        }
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
    sim->main_world_surface = 12.0;
    sim->main_rock_layer = 24.0;
    sim->gen_world_surface = 12.0;
    sim->gen_world_surface_low = 8.0;
    sim->gen_world_surface_high = 16.0;
    sim->gen_rock_layer = 24.0;
    sim->gen_rock_layer_low = 20.0;
    sim->gen_rock_layer_high = 28.0;
    sim->water_line = 30;
    sim->lava_line = 50;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, 1, 1);
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
} snap_t;

static void take_snap(const tr_worldgen_sim_t *sim, snap_t *s)
{
    memset(s, 0, sizeof(*s));
    if (sim->world != NULL)
        tr_world_hash(sim->world, s->tiles);
    s->gen_draws = sim->gen_rand.draw_count;
    s->main_draws = sim->main_rand.draw_count;
    s->gen_state = tr_rng_state_digest(&sim->gen_rand);
    s->main_state = tr_rng_state_digest(&sim->main_rand);
    s->gen_digest = sim->gen_rand.digest;
    s->main_digest = sim->main_rand.digest;
}

static int snap_eq(const snap_t *a, const snap_t *b)
{
    return memcmp(a->tiles, b->tiles, 16) == 0
        && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws
        && a->gen_state == b->gen_state
        && a->main_state == b->main_state
        && a->gen_digest == b->gen_digest
        && a->main_digest == b->main_digest;
}

static int32_t wrap_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static void expect_range(const tr_rng_stream_t *s, uint32_t site, uint8_t op,
                         int32_t a0, int32_t a1, const char *name)
{
    const tr_rng_call_t *c = first_site(s, site);
    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->op, (int32_t)op, name);
    check_i32(c->arg0, a0, name);
    check_i32(c->arg1, a1, name);
}

static void test_counts(void)
{
    int32_t area = wrap_mul(4200, 1200);
    int32_t silt1 = tr_f64_to_i32((double)area * 0.0001);
    int32_t silt2 = tr_f64_to_i32((double)area * 0.0005);
    int32_t unit_dtm = tr_f64_to_i32((double)wrap_mul(50, 30) * 0.001);
    int32_t unit_silt1 = tr_f64_to_i32((double)wrap_mul(100, 100) * 0.0001);
    int32_t unit_silt2 = tr_f64_to_i32((double)wrap_mul(100, 100) * 0.0005);
    int32_t frac_silt1 = tr_f64_to_i32((double)wrap_mul(123, 82) * 0.0001);
    int32_t frac_silt2 = tr_f64_to_i32((double)wrap_mul(123, 82) * 0.0005);

    check_i32(area, 5040000, "classic area 4200*1200");
    check_i32(tr_f64_to_i32((double)area * 0.001), 5040,
              "dirt to mud (int)(area*0.001)");
    check_i32(silt1, 504, "silt loop1 (int)(area*0.0001)");
    check_i32(silt2, 2520, "silt loop2 (int)(area*0.0005)");
    check_i32(unit_dtm, 1, "dirt to mud (int)(50*30*0.001) truncates 1.5");
    check_i32(unit_silt1, 1, "silt 100x100 loop1");
    check_i32(unit_silt2, 5, "silt 100x100 loop2");
    check_i32(frac_silt1, 1, "silt 123x82 (int)(1.0086)");
    check_i32(frac_silt2, 5, "silt 123x82 (int)(5.043)");
    check_i32(tr_f64_to_i32(12.9), 12, "remix worldSurface trunc");
    check_i32(tr_f64_to_i32(20.7), 20, "rockLayerLow trunc");
    check_i32(tr_f64_to_i32(28.2), 28, "rockLayerHigh trunc");
    check_i32(tr_f64_to_i32(24.9), 24, "Main.rockLayer trunc");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_dirt_to_mud(NULL) == TR_WG_ERR_INVAL, "dtm null");
    check(tr_worldgen_pass_silt(NULL) == TR_WG_ERR_INVAL, "silt null");

    setup_unit(&sim, &w, 50, 40, 12345, calls);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_ERR_INVAL,
          "dtm null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "dtm null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dtm null liquid atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 40, 12345, calls);
    sim.gen_rock_layer_low = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_ERR_RANGE, "dtm nan low");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dtm nan low atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 40, 12345, calls);
    sim.gen_rock_layer_low = 80.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_ERR_RANGE,
          "dtm classic y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dtm classic y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 40, 12345, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 30.0;
    sim.gen_rock_layer_low = 10.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_ERR_RANGE,
          "dtm remix y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dtm remix y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_ERR_RANGE, "silt nan high");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "silt nan high atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = 200.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_ERR_RANGE,
          "silt classic y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "silt classic y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 80.0;
    sim.main_rock_layer = 10.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_ERR_RANGE,
          "silt remix y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "silt remix y min > max atomic");
    tr_world_free(&w);
}

static void test_dirt_to_mud(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t mud;

    setup_unit(&sim, &w, 50, 40, 12345, calls);
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_OK, "dtm classic rc");
    check_u64(sim.main_rand.draw_count, 0, "dtm classic main unused");
    expect_range(&sim.gen_rand, SITE_P25_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0, 50,
                 "dtm Next(0, maxX)");
    expect_range(&sim.gen_rand, SITE_P25_Y_CLASSIC, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 20, 40, "dtm Next((int)rockLayerLow, maxY)");
    expect_range(&sim.gen_rand, SITE_P25_STR, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2, 6,
                 "dtm Next(2,6)");
    expect_range(&sim.gen_rand, SITE_P25_STEPS, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2,
                 40, "dtm Next(2,40)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P25_STR), 2,
              "dtm 50x40 count 2.0 two runners");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P25_Y_REMIX), 0,
              "dtm classic skips remix Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_REMIX_STR), 0,
              "dtm classic no TileRunner remix jitter");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) >= 2u, "dtm two TileRunners");
    mud = count_type(&w, 59);
    check(mud > 0, "dtm stone becomes mud");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 30, 12345, calls);
    sim.gen_rock_layer_low = 10.0;
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_OK, "dtm 1.5 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P25_STR), 2,
              "dtm double 1.5 runs two, not (int)1");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 40, 7, calls);
    fill(&w, 53, 1);
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_OK, "dtm ignore sand rc");
    check_i32(count_type(&w, 53), 50 * 40, "dtm ignoreTileType 53 keeps sand");
    check_i32(count_type(&w, 59), 0, "dtm sand does not become mud");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) >= 2u,
          "dtm still calls TileRunner on sand world");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 40, 7, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 12.0;
    sim.gen_rock_layer_low = 20.0;
    check(tr_worldgen_pass_dirt_to_mud(&sim) == TR_WG_OK, "dtm remix rc");
    check_u64(sim.main_rand.draw_count, 0, "dtm remix main unused");
    expect_range(&sim.gen_rand, SITE_P25_Y_REMIX, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 12, 20, "dtm remix Next((int)worldSurface, (int)rockLayerLow)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P25_Y_CLASSIC), 0,
              "dtm remix skips classic Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P25_STR), 2,
              "dtm remix same loop count");
    check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) >= 2u,
          "dtm remix TileRunner jitter");
    {
        uint64_t i;
        int order_ok = 0;
        for (i = 0; i + 3 < sim.gen_rand.call_count && i + 3 < UNIT_CALL_CAP;
             i++) {
            if (sim.gen_rand.calls[i].site == (uint32_t)SITE_P25_X
                && sim.gen_rand.calls[i + 1].site == (uint32_t)SITE_P25_Y_REMIX
                && sim.gen_rand.calls[i + 2].site == (uint32_t)SITE_P25_STR
                && sim.gen_rand.calls[i + 3].site == (uint32_t)SITE_P25_STEPS) {
                order_ok = 1;
                break;
            }
        }
        check(order_ok, "dtm remix draws x,y,str,steps then TileRunner");
    }
    tr_world_free(&w);
}

static void test_silt(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = 40.0;
    sim.main_world_surface = 20.0;
    sim.main_rock_layer = 50.0;
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt classic rc");
    check_u64(sim.main_rand.draw_count, 0, "silt classic main unused");
    expect_range(&sim.gen_rand, SITE_P26_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0, 100,
                 "silt Next(0, maxX)");
    expect_range(&sim.gen_rand, SITE_P26_Y_CLASSIC, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 40, 100, "silt Next((int)rockLayerHigh, maxY)");
    expect_range(&sim.gen_rand, SITE_P26_STR1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 5,
                 12, "silt loop1 Next(5,12)");
    expect_range(&sim.gen_rand, SITE_P26_STEPS1, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 15, 50, "silt loop1 Next(15,50)");
    expect_range(&sim.gen_rand, SITE_P26_STR2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2, 5,
                 "silt loop2 Next(2,5)");
    expect_range(&sim.gen_rand, SITE_P26_STEPS2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2,
                 5, "silt loop2 Next(2,5)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 1,
              "silt 100x100 one large patch");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR2), 5,
              "silt 100x100 five small patches");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_Y_REMIX), 0,
              "silt classic skips remix Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_X), 6,
              "silt six x draws");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) >= 6u,
          "silt six TileRunners when walls allow");
    check(count_type(&w, 123) > 0, "silt places type 123");
    tr_world_free(&w);

    setup_unit(&sim, &w, 123, 82, 9, calls);
    sim.gen_rock_layer_high = 30.0;
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt frac rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 1,
              "silt (int)1.0086 is one, not two");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR2), 5,
              "silt (int)5.043 is five, not six");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = 40.0;
    fill_wall(&w, 187);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt wall 187 rc");
    take_snap(&sim, &after);
    check(memcmp(before.tiles, after.tiles, 16) == 0,
          "silt wall 187 no tile mutation");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_X), 6,
              "silt wall 187 still draws x,y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_Y_CLASSIC), 6,
              "silt wall 187 still draws y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 0,
              "silt wall 187 skips strength");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR2), 0,
              "silt wall 187 skips loop2 strength");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_X), 0,
              "silt wall 187 skips TileRunner");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = 40.0;
    fill_wall(&w, 216);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt wall 216 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 0,
              "silt wall 216 skips strength");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR2), 0,
              "silt wall 216 skips loop2 strength");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_X), 0,
              "silt wall 216 skips TileRunner");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_X), 6,
              "silt wall 216 still draws x");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.gen_rock_layer_high = 40.0;
    fill_wall(&w, 186);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt wall 186 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 1,
              "silt wall 186 does not skip");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR2), 5,
              "silt wall 186 loop2 does not skip");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer_high = 40.0;
    sim.main_world_surface = 20.0;
    sim.main_rock_layer = 50.0;
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt remix rc");
    expect_range(&sim.gen_rand, SITE_P26_Y_CLASSIC, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 40, 100, "silt remix still Next((int)rockLayerHigh, maxY)");
    expect_range(&sim.gen_rand, SITE_P26_Y_REMIX, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 20, 50, "silt remix Next((int)worldSurface, (int)rockLayer)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_Y_CLASSIC), 6,
              "silt remix keeps discarded classic Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_Y_REMIX), 6,
              "silt remix one extra Y per site");
    check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) >= 6u,
          "silt remix TileRunner jitter");
    {
        uint64_t i;
        int order_ok = 0;
        for (i = 0; i + 4 < sim.gen_rand.call_count && i + 4 < UNIT_CALL_CAP;
             i++) {
            if (sim.gen_rand.calls[i].site == (uint32_t)SITE_P26_X
                && sim.gen_rand.calls[i + 1].site
                    == (uint32_t)SITE_P26_Y_CLASSIC
                && sim.gen_rand.calls[i + 2].site == (uint32_t)SITE_P26_Y_REMIX
                && sim.gen_rand.calls[i + 3].site == (uint32_t)SITE_P26_STR1
                && sim.gen_rand.calls[i + 4].site
                    == (uint32_t)SITE_P26_STEPS1) {
                order_ok = 1;
                break;
            }
        }
        check(order_ok, "silt remix draws classic Y then remix Y then str");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 3, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer_high = 40.0;
    sim.main_world_surface = 20.0;
    sim.main_rock_layer = 50.0;
    fill_wall(&w, 187);
    check(tr_worldgen_pass_silt(&sim) == TR_WG_OK, "silt remix wall 187 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_Y_REMIX), 6,
              "silt remix wall skip still draws remix Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P26_STR1), 0,
              "silt remix wall 187 skips TileRunner RNG");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_X), 0,
              "silt remix wall 187 no TileRunner");
    tr_world_free(&w);
}

static void test_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_rng_call_t ca[UNIT_CALL_CAP];
    tr_rng_call_t cb[UNIT_CALL_CAP];
    snap_t sa;
    snap_t sb;

    setup_unit(&a, &wa, 50, 40, 99, ca);
    setup_unit(&b, &wb, 50, 40, 99, cb);
    check(tr_worldgen_pass_dirt_to_mud(&a) == TR_WG_OK, "dtm det a");
    check(tr_worldgen_pass_dirt_to_mud(&b) == TR_WG_OK, "dtm det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "dtm repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 100, 100, 99, ca);
    setup_unit(&b, &wb, 100, 100, 99, cb);
    a.gen_rock_layer_high = 40.0;
    b.gen_rock_layer_high = 40.0;
    a.identity.remix = true;
    b.identity.remix = true;
    a.main_world_surface = 20.0;
    b.main_world_surface = 20.0;
    a.main_rock_layer = 50.0;
    b.main_rock_layer = 50.0;
    check(tr_worldgen_pass_silt(&a) == TR_WG_OK, "silt det a");
    check(tr_worldgen_pass_silt(&b) == TR_WG_OK, "silt det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "silt remix repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);
}

static int copy_first_line(FILE *src, char *buf, size_t cap)
{
    if (src == NULL || buf == NULL || cap == 0)
        return -1;
    rewind(src);
    if (fgets(buf, (int)cap, src) == NULL) {
        buf[0] = '\0';
        return 0;
    }
    rewind(src);
    return 0;
}

static void replay_diag(FILE *src, FILE *dst)
{
    char line[512];
    if (src == NULL || dst == NULL)
        return;
    rewind(src);
    while (fgets(line, (int)sizeof(line), src) != NULL)
        fputs(line, dst);
}

static int run_boundary(int32_t pass_id, const char *in_path,
                        const char *out_path, int (*fn)(tr_worldgen_sim_t *),
                        const char *tag)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s init %d\n", tag, rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, in_path);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s load %s rc=%d\n", tag, in_path, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL %s effective_seed=%d\n", tag,
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.remix) {
        fprintf(stderr, "FAIL %s fixture is remix\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = pass_id;
    rc = fn(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s pass rc=%d\n", tag, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL %s rng overflow\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL %s tmpfile\n", tag);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, out_path, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s match rc=%d first=%s\n", tag, rc,
                diag[0] != '\0' ? diag : "(empty)");
        print_rng(tag, &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS %s first_mismatch=null ", tag);
    print_rng(tag, &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_counts();
    test_fail_closed();
    test_dirt_to_mud();
    test_silt();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit dirt_to_mud silt\n");

    if (run_boundary(25, B025, B026, tr_worldgen_pass_dirt_to_mud,
                     "dirt_to_mud b025->b026") != 0)
        return 1;
    if (run_boundary(26, B026, B027, tr_worldgen_pass_silt,
                     "silt b026->b027") != 0)
        return 1;

    printf("oracle_rng_transcript_comparison=UNAVAILABLE\n");
    return 0;
}
