#include <math.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_008_rocks_in_dirt.h"
#include "terraria/worldgen_pass_009_dirt_in_rocks.h"
#include "terraria/worldgen_pass_010_clay.h"

#define B008 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b008/manifest.json"
#define B009 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b009/manifest.json"
#define B010 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b010/manifest.json"
#define B011 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b011/manifest.json"

enum {
    SITE_P8_X = 8000,
    SITE_P8_Y_LOW = 8001,
    SITE_P8_STR_LOW = 8002,
    SITE_P8_STEPS_LOW = 8003,
    SITE_P8_Y_MID = 8004,
    SITE_P8_STR_MID = 8005,
    SITE_P8_STEPS_MID = 8006,
    SITE_P8_Y_HIGH = 8007,
    SITE_P8_STR_HIGH = 8008,
    SITE_P8_STEPS_HIGH = 8009,
    SITE_P9_X = 9000,
    SITE_P9_Y = 9001,
    SITE_P9_STR = 9002,
    SITE_P9_STEPS = 9003,
    SITE_P9_REMIX_JITTER = 9004,
    SITE_P10_X = 10000,
    SITE_P10_Y_LOW = 10001,
    SITE_P10_STR_LOW = 10002,
    SITE_P10_STEPS_LOW = 10003,
    SITE_P10_Y_REMIX = 10004,
    SITE_P10_STR_REMIX = 10005,
    SITE_P10_STEPS_REMIX = 10006,
    SITE_P10_Y_MID = 10007,
    SITE_P10_STR_MID = 10008,
    SITE_P10_STEPS_MID = 10009,
    SITE_P10_Y_HIGH = 10010,
    SITE_P10_STR_HIGH = 10011,
    SITE_P10_STEPS_HIGH = 10012,
    SITE_TR_VEL_X = 805,
    SITE_TR_REMIX_STR = 802,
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type, int active)
{
    size_t id = tid(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            set_tile(w, x, y, type, active);
    }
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

static void expect_range(const tr_rng_stream_t *s, uint32_t site, int32_t lo,
                         int32_t hi, const char *name)
{
    const tr_rng_call_t *c = first_site(s, site);
    check(c != NULL, name);
    if (c != NULL) {
        check_i32(c->arg0, lo, name);
        check_i32(c->arg1, hi, name);
        check_i32((int32_t)c->op, TR_RNG_OP_NEXT_RANGE, name);
    }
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
    sim->main_world_surface = 25.0;
    sim->main_rock_layer = 45.0;
    sim->gen_world_surface = 25.0;
    sim->gen_world_surface_low = 20.0;
    sim->gen_world_surface_high = 35.0;
    sim->gen_rock_layer = 45.0;
    sim->gen_rock_layer_low = 40.0;
    sim->gen_rock_layer_high = 55.0;
    sim->water_line = 30;
    sim->lava_line = 60;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

typedef struct {
    char hash[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
} snap_t;

static void snap_take(snap_t *s, const tr_worldgen_sim_t *sim)
{
    memset(s, 0, sizeof(*s));
    tr_world_hash(sim->world, s->hash);
    s->gen_draws = sim->gen_rand.draw_count;
    s->main_draws = sim->main_rand.draw_count;
    s->gen_state = tr_rng_state_digest(&sim->gen_rand);
    s->main_state = tr_rng_state_digest(&sim->main_rand);
    s->gen_digest = sim->gen_rand.digest;
    s->main_digest = sim->main_rand.digest;
}

static void snap_eq(const snap_t *a, const snap_t *b, const char *name)
{
    check(memcmp(a->hash, b->hash, 16) == 0, name);
    check_u64(a->gen_draws, b->gen_draws, name);
    check_u64(a->main_draws, b->main_draws, name);
    check_u64(a->gen_state, b->gen_state, name);
    check_u64(a->main_state, b->main_state, name);
    check_u64(a->gen_digest, b->gen_digest, name);
    check_u64(a->main_digest, b->main_digest, name);
}

static int32_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int32_t)w->tile_type[tid(w, x, y)];
}

static const char *k_required_arr[] = {
    "tile_type", "wall_type", "liquid", "visibility", "state"
};

static void *null_required_array(tr_world_t *w, int which)
{
    void *saved;

    switch (which) {
    case 0:
        saved = w->tile_type;
        w->tile_type = NULL;
        return saved;
    case 1:
        saved = w->wall_type;
        w->wall_type = NULL;
        return saved;
    case 2:
        saved = w->liquid;
        w->liquid = NULL;
        return saved;
    case 3:
        saved = w->visibility;
        w->visibility = NULL;
        return saved;
    default:
        saved = w->state;
        w->state = NULL;
        return saved;
    }
}

static void restore_required_array(tr_world_t *w, int which, void *saved)
{
    switch (which) {
    case 0:
        w->tile_type = (uint16_t *)saved;
        break;
    case 1:
        w->wall_type = (uint16_t *)saved;
        break;
    case 2:
        w->liquid = (tr_liquid_t *)saved;
        break;
    case 3:
        w->visibility = (uint8_t *)saved;
        break;
    default:
        w->state = (tr_tile_state_t *)saved;
        break;
    }
}

static void expect_null_array(int (*fn)(tr_worldgen_sim_t *), const char *owner,
                              int which)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    void *saved;
    char rc_name[96];
    char snap_name[96];
    const char *arr = k_required_arr[which];

    (void)snprintf(rc_name, sizeof(rc_name), "%s null %s rc", owner, arr);
    (void)snprintf(snap_name, sizeof(snap_name), "%s null %s atomic", owner, arr);

    setup_unit(&sim, &w, 250, 200, 12345, calls);
    fill(&w, 0, 1);
    snap_take(&before, &sim);
    saved = null_required_array(&w, which);
    check(fn(&sim) == TR_WG_ERR_INVAL, rc_name);
    restore_required_array(&w, which, saved);
    snap_take(&after, &sim);
    snap_eq(&before, &after, snap_name);
    tr_world_free(&w);
}

static void test_nulls(void)
{
    int which;

    check(tr_worldgen_pass_rocks_in_dirt(NULL) == TR_WG_ERR_INVAL, "p8 null");
    check(tr_worldgen_pass_dirt_in_rocks(NULL) == TR_WG_ERR_INVAL, "p9 null");
    check(tr_worldgen_pass_clay(NULL) == TR_WG_ERR_INVAL, "p10 null");

    for (which = 0; which < 5; which++) {
        expect_null_array(tr_worldgen_pass_rocks_in_dirt, "p8", which);
        expect_null_array(tr_worldgen_pass_dirt_in_rocks, "p9", which);
        expect_null_array(tr_worldgen_pass_clay, "p10", which);
    }
}

static void test_pass8_ranges_and_short_circuit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    uint32_t mid_y_active;
    uint32_t mid_y_inactive;
    uint32_t mid_iters;

    setup_unit(&sim, &w, 84, 80, 12345, calls);
    fill(&w, 0, 1);
    check(tr_worldgen_pass_rocks_in_dirt(&sim) == TR_WG_OK, "p8 classic rc");
    check_u64(sim.main_rand.draw_count, 0, "p8 main unused");
    expect_range(&sim.gen_rand, SITE_P8_X, 0, 84, "p8 X Next(0,maxX)");
    expect_range(&sim.gen_rand, SITE_P8_Y_LOW, 0, 21, "p8 Y1 Next(0,low+1)");
    expect_range(&sim.gen_rand, SITE_P8_STR_LOW, 4, 15, "p8 str1 Next(4,15)");
    expect_range(&sim.gen_rand, SITE_P8_STEPS_LOW, 5, 40, "p8 steps1 Next(5,40)");
    expect_range(&sim.gen_rand, SITE_P8_Y_MID, 20, 36, "p8 Y2 Next(low,high+1)");
    expect_range(&sim.gen_rand, SITE_P8_STR_MID, 4, 10, "p8 str2 Next(4,10)");
    expect_range(&sim.gen_rand, SITE_P8_STEPS_MID, 5, 30, "p8 steps2 Next(5,30)");
    expect_range(&sim.gen_rand, SITE_P8_Y_HIGH, 35, 56, "p8 Y3 Next(high,rockHigh+1)");
    expect_range(&sim.gen_rand, SITE_P8_STR_HIGH, 2, 7, "p8 str3 Next(2,7)");
    expect_range(&sim.gen_rand, SITE_P8_STEPS_HIGH, 2, 23, "p8 steps3 Next(2,23)");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) > 0u, "p8 calls TileRunner");
    mid_y_active = count_site(&sim.gen_rand, SITE_P8_Y_MID);
    mid_iters = count_site(&sim.gen_rand, SITE_P8_STR_MID);
    check(mid_iters > 0u, "p8 mid loop ran");
    check_i32((int32_t)mid_y_active, (int32_t)mid_iters,
              "p8 active y-10 skips retry");
    tr_world_free(&w);

    setup_unit(&sim, &w, 84, 80, 12345, calls);
    fill(&w, 0, 0);
    check(tr_worldgen_pass_rocks_in_dirt(&sim) == TR_WG_OK, "p8 inactive rc");
    mid_y_inactive = count_site(&sim.gen_rand, SITE_P8_Y_MID);
    mid_iters = count_site(&sim.gen_rand, SITE_P8_STR_MID);
    check_i32((int32_t)mid_y_inactive, (int32_t)(mid_iters * 2u),
              "p8 inactive y-10 retries Y");
    tr_world_free(&w);
}

static void test_pass9_ranges_and_remix(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;
    int32_t start;
    int32_t y;

    setup_unit(&sim, &w, 40, 80, 12345, calls);
    fill(&w, 1, 1);
    check(tr_worldgen_pass_dirt_in_rocks(&sim) == TR_WG_OK, "p9 classic rc");
    check_u64(sim.main_rand.draw_count, 0, "p9 classic main unused");
    expect_range(&sim.gen_rand, SITE_P9_X, 0, 40, "p9 X Next(0,maxX)");
    expect_range(&sim.gen_rand, SITE_P9_Y, 40, 80, "p9 Y Next(rockLow,maxY)");
    expect_range(&sim.gen_rand, SITE_P9_STR, 2, 6, "p9 str Next(2,6)");
    expect_range(&sim.gen_rand, SITE_P9_STEPS, 2, 40, "p9 steps Next(2,40)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P9_REMIX_JITTER), 0,
              "p9 classic skips remix");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12, 80, 7, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 8.0;
    fill(&w, 0, 1);
    set_tile(&w, 3, 20, 0, 0);
    check(tr_worldgen_pass_dirt_in_rocks(&sim) == TR_WG_OK, "p9 remix rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P9_REMIX_JITTER), 12,
              "p9 remix one jitter per column");
    check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) > 0u,
          "p9 remix TileRunner remix prelude");
    c = first_site(&sim.gen_rand, SITE_P9_REMIX_JITTER);
    check(c != NULL, "p9 remix jitter present");
    if (c != NULL) {
        check_i32(c->arg0, -1, "p9 jitter min");
        check_i32(c->arg1, 3, "p9 jitter max");
        start = tr_f64_to_i32(8.0) + c->result_i32;
        for (y = 0; y < start && y < w.height; y++)
            check_i32(type_at(&w, 0, y), 0, "p9 remix above start stays dirt");
        for (y = start; y < w.height; y++) {
            if (is_active(&w, 0, y))
                check_i32(type_at(&w, 0, y), 1, "p9 remix dirt->stone");
        }
        check_i32(type_at(&w, 3, 20), 0, "p9 remix inactive not swapped");
        check(!is_active(&w, 3, 20), "p9 remix inactive stays inactive");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 8, 80, 3, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 6.0;
    fill(&w, 2, 1);
    set_tile(&w, 2, 10, 1, 1);
    set_tile(&w, 2, 11, 1, 1);
    set_tile(&w, 2, 12, 53, 1);
    check(tr_worldgen_pass_dirt_in_rocks(&sim) == TR_WG_OK, "p9 remix mixed rc");
    c = first_site(&sim.gen_rand, SITE_P9_REMIX_JITTER);
    check(c != NULL, "p9 remix mixed jitter");
    if (c != NULL) {
        start = tr_f64_to_i32(6.0) + c->result_i32;
        if (start <= 10 && is_active(&w, 2, 10) && type_at(&w, 2, 10) != 1)
            check_i32(type_at(&w, 2, 10), 0, "p9 remix stone branch dirt");
        if (start <= 12)
            check(type_at(&w, 2, 12) == 53 || type_at(&w, 2, 12) == 0,
                  "p9 remix other types skip swap");
    }
    tr_world_free(&w);
}

static void test_pass10_ranges_remix_and_scan(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t y;

    setup_unit(&sim, &w, 250, 200, 12345, calls);
    fill(&w, 0, 1);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_OK, "p10 classic rc");
    check_u64(sim.main_rand.draw_count, 0, "p10 classic main unused");
    expect_range(&sim.gen_rand, SITE_P10_X, 0, 250, "p10 X Next(0,maxX)");
    expect_range(&sim.gen_rand, SITE_P10_Y_LOW, 0, 20, "p10 Y1 Next(0,low)");
    expect_range(&sim.gen_rand, SITE_P10_STR_LOW, 4, 14, "p10 str1 Next(4,14)");
    expect_range(&sim.gen_rand, SITE_P10_STEPS_LOW, 10, 50, "p10 steps1 Next(10,50)");
    expect_range(&sim.gen_rand, SITE_P10_Y_MID, 20, 36, "p10 Y2 Next(low,high+1)");
    expect_range(&sim.gen_rand, SITE_P10_STR_MID, 8, 14, "p10 str2 Next(8,14)");
    expect_range(&sim.gen_rand, SITE_P10_STEPS_MID, 15, 45, "p10 steps2 Next(15,45)");
    expect_range(&sim.gen_rand, SITE_P10_Y_HIGH, 35, 56, "p10 Y3 Next(high,rockHigh+1)");
    expect_range(&sim.gen_rand, SITE_P10_STR_HIGH, 8, 15, "p10 str3 Next(8,15)");
    expect_range(&sim.gen_rand, SITE_P10_STEPS_HIGH, 5, 50, "p10 steps3 Next(5,50)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P10_Y_REMIX), 0,
              "p10 classic skips remix Y");
    tr_world_free(&w);

    setup_unit(&sim, &w, 40, 400, 9, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer = 50.0;
    fill(&w, 0, 1);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_OK, "p10 remix rc");
    expect_range(&sim.gen_rand, SITE_P10_Y_REMIX, 25, 50,
                 "p10 remix Y Next(rock-25,maxY-350)");
    expect_range(&sim.gen_rand, SITE_P10_STR_REMIX, 8, 15, "p10 remix str Next(8,15)");
    expect_range(&sim.gen_rand, SITE_P10_STEPS_REMIX, 5, 50,
                 "p10 remix steps Next(5,50)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P10_Y_MID), 0,
              "p10 remix skips classic mid");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P10_Y_HIGH), 0,
              "p10 remix skips classic high");
    check(count_site(&sim.gen_rand, SITE_P10_STR_REMIX) > 0u, "p10 remix loop ran");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 40, 1, calls);
    sim.main_world_surface = 12.0;
    fill(&w, 1, 0);
    for (y = 2; y < 10; y++)
        set_tile(&w, 6, y, 40, 1);
    set_tile(&w, 6, 1, 1, 0);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_OK, "p10 scan rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P10_STR_LOW), 0,
              "p10 small world no runners");
    for (y = 2; y < 7; y++)
        check_i32(type_at(&w, 6, y), 0, "p10 scan clay->dirt window");
    check_i32(type_at(&w, 6, 7), 40, "p10 scan stops at +5");
    check_i32(type_at(&w, 6, 8), 40, "p10 scan leaves later clay");
    tr_world_free(&w);
}

static void test_error_atomicity(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;

    setup_unit(&sim, &w, 84, 80, 12345, calls);
    fill(&w, 0, 1);
    sim.gen_world_surface_low = 40.0;
    sim.gen_world_surface_high = 10.0;
    snap_take(&before, &sim);
    check(tr_worldgen_pass_rocks_in_dirt(&sim) == TR_WG_ERR_RANGE,
          "p8 mid range throws");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p8 range fail atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 84, 80, 12345, calls);
    fill(&w, 0, 1);
    sim.gen_world_surface_low = 5.0;
    sim.gen_world_surface_high = 12.0;
    snap_take(&before, &sim);
    check(tr_worldgen_pass_rocks_in_dirt(&sim) == TR_WG_ERR_RANGE,
          "p8 y-10 OOB");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p8 y-10 fail atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 40, 80, 12345, calls);
    fill(&w, 1, 1);
    sim.gen_rock_layer_low = 90.0;
    snap_take(&before, &sim);
    check(tr_worldgen_pass_dirt_in_rocks(&sim) == TR_WG_ERR_RANGE,
          "p9 Y range throws");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p9 range fail atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 12, 80, 7, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 0.0;
    fill(&w, 0, 1);
    snap_take(&before, &sim);
    check(tr_worldgen_pass_dirt_in_rocks(&sim) == TR_WG_ERR_RANGE,
          "p9 remix start y negative");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p9 remix fail atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 40, 400, 9, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer = 80.0;
    fill(&w, 0, 1);
    snap_take(&before, &sim);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_ERR_RANGE,
          "p10 remix Y range throws");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p10 remix range fail atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 40, 1, calls);
    fill(&w, 1, 1);
    sim.main_world_surface = NAN;
    snap_take(&before, &sim);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_ERR_RANGE, "p10 surface nan");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p10 nan atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 20, 40, 1, calls);
    fill(&w, 1, 1);
    sim.main_world_surface = INFINITY;
    snap_take(&before, &sim);
    check(tr_worldgen_pass_clay(&sim) == TR_WG_ERR_RANGE, "p10 surface inf");
    snap_take(&after, &sim);
    snap_eq(&before, &after, "p10 inf atomic");
    tr_world_free(&w);
}

static void test_repeated_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_rng_call_t ca[UNIT_CALL_CAP];
    tr_rng_call_t cb[UNIT_CALL_CAP];
    snap_t sa;
    snap_t sb;

    setup_unit(&a, &wa, 84, 80, 12345, ca);
    setup_unit(&b, &wb, 84, 80, 12345, cb);
    fill(&wa, 0, 1);
    fill(&wb, 0, 1);
    check(tr_worldgen_pass_rocks_in_dirt(&a) == TR_WG_OK, "p8 det a");
    check(tr_worldgen_pass_rocks_in_dirt(&b) == TR_WG_OK, "p8 det b");
    snap_take(&sa, &a);
    snap_take(&sb, &b);
    snap_eq(&sa, &sb, "p8 repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 12, 80, 7, ca);
    setup_unit(&b, &wb, 12, 80, 7, cb);
    a.identity.remix = true;
    b.identity.remix = true;
    a.main_world_surface = 8.0;
    b.main_world_surface = 8.0;
    fill(&wa, 0, 1);
    fill(&wb, 0, 1);
    check(tr_worldgen_pass_dirt_in_rocks(&a) == TR_WG_OK, "p9 det a");
    check(tr_worldgen_pass_dirt_in_rocks(&b) == TR_WG_OK, "p9 det b");
    snap_take(&sa, &a);
    snap_take(&sb, &b);
    snap_eq(&sa, &sb, "p9 remix repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 40, 400, 9, ca);
    setup_unit(&b, &wb, 40, 400, 9, cb);
    a.identity.remix = true;
    b.identity.remix = true;
    a.gen_rock_layer = 50.0;
    b.gen_rock_layer = 50.0;
    fill(&wa, 0, 1);
    fill(&wb, 0, 1);
    check(tr_worldgen_pass_clay(&a) == TR_WG_OK, "p10 det a");
    check(tr_worldgen_pass_clay(&b) == TR_WG_OK, "p10 det b");
    snap_take(&sa, &a);
    snap_take(&sb, &b);
    snap_eq(&sa, &sb, "p10 remix repeated determinism");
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

static int run_boundary(const char *in_path, const char *out_path, int32_t pass_id,
                        int (*fn)(tr_worldgen_sim_t *), const char *tag)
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
        fprintf(stderr, "FAIL %s load rc=%d\n", tag, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, in_path, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s input match rc=%d\n", tag, rc);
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

    test_nulls();
    test_pass8_ranges_and_short_circuit();
    test_pass9_ranges_and_remix();
    test_pass10_ranges_remix_and_scan();
    test_error_atomicity();
    test_repeated_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL passes 8-10 unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS passes 8-10 unit remix ranges atomicity determinism\n");

    if (run_boundary(B008, B009, 8, tr_worldgen_pass_rocks_in_dirt,
                     "rocks_in_dirt b008->b009") != 0)
        return 1;
    if (run_boundary(B009, B010, 9, tr_worldgen_pass_dirt_in_rocks,
                     "dirt_in_rocks b009->b010") != 0)
        return 1;
    if (run_boundary(B010, B011, 10, tr_worldgen_pass_clay,
                     "clay b010->b011") != 0)
        return 1;

    printf("oracle_rng_transcript_comparison=UNAVAILABLE\n");
    return 0;
}
