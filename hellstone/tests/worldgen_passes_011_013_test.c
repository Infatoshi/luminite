#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_011_small_holes.h"
#include "terraria/worldgen_pass_012_dirt_layer_caves.h"
#include "terraria/worldgen_pass_013_rock_layer_caves.h"

#define B011 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b011"
#define B012 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b012"
#define B013 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b013"
#define B014 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b014"

enum {
    SITE_SH_TYPE = 1100,
    SITE_SH_X = 1101,
    SITE_SH_Y = 1102,
    SITE_SH_STR = 1103,
    SITE_SH_STEPS = 1104,
    SITE_SH_STR2 = 1105,
    SITE_SH_STEPS2 = 1106,
    SITE_DL_TYPE = 1200,
    SITE_DL_X = 1201,
    SITE_DL_Y = 1202,
    SITE_DL_STR = 1203,
    SITE_DL_STEPS = 1204,
    SITE_RL_TYPE = 1300,
    SITE_RL_STR = 1301,
    SITE_RL_STEPS = 1302,
    SITE_RL_X = 1303,
    SITE_RL_Y = 1304,
    SITE_RL_TYPE2 = 1305,
    SITE_RL_STR2 = 1306,
    SITE_RL_STEPS2 = 1307,
    SITE_RL_SPEED = 1308,
    SITE_RL_ANGLE = 1309,
    SITE_RL_X2 = 1310,
    SITE_RL_Y2 = 1311,
    SITE_TR_REMIX_STR = 802,
    SITE_TR_VEL_X = 805,
    SITE_TR_VEL2_X = 821,
    SITE_TR_VEL2_Y = 823,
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
    sim->main_world_surface = 15.0;
    sim->main_rock_layer = 25.0;
    sim->gen_world_surface = 15.0;
    sim->gen_world_surface_low = 10.0;
    sim->gen_world_surface_high = 19.5;
    sim->gen_rock_layer = 30.0;
    sim->gen_rock_layer_low = 25.0;
    sim->gen_rock_layer_high = 35.0;
    sim->small_holes_beach_avoidance = 8;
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

static void check_hash(const char *got, const char *want, const char *name)
{
    if (memcmp(got, want, 16) != 0) {
        fprintf(stderr, "FAIL %s got=%s want=%s\n", name, got, want);
        g_fails++;
    }
}

static void check_pin(const tr_worldgen_sim_t *sim, const char *hash_want,
                      uint64_t draws, uint64_t state, uint64_t digest,
                      const char *name)
{
    char hash[17];
    tr_world_hash(sim->world, hash);
    check_hash(hash, hash_want, name);
    check_u64(sim->gen_rand.draw_count, draws, name);
    check_u64(tr_rng_state_digest(&sim->gen_rand), state, name);
    check_u64(sim->gen_rand.digest, digest, name);
    check_u64(sim->main_rand.draw_count, 0, name);
}

static int64_t find_site_from(const tr_rng_stream_t *s, uint32_t site,
                              uint64_t from)
{
    uint64_t i;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return -1;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = from; i < cap; i++) {
        if (s->calls[i].site == site)
            return (int64_t)i;
    }
    return -1;
}

static uint32_t count_site_range(const tr_rng_stream_t *s, uint32_t site,
                                 uint64_t lo, uint64_t hi)
{
    uint64_t i;
    uint32_t n = 0;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return 0;
    if (cap > s->call_cap)
        cap = s->call_cap;
    if (hi > cap)
        hi = cap;
    for (i = lo; i < hi; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static int sh_classic_reject(int32_t x, int32_t y, int32_t max_x, int32_t avoid,
                             double world_surface_high2,
                             double gen_world_surface)
{
    int32_t right = (int32_t)((uint32_t)max_x - (uint32_t)avoid);
    int beach = (x < avoid || x > right) && (double)y < world_surface_high2;
    int mid = (double)x > (double)max_x * 0.45
        && (double)x < (double)max_x * 0.55
        && (double)y < gen_world_surface;

    return beach || mid;
}

static int tile_inactive(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    return (w->state[id].bits & TR_STATE_ACTIVE) == 0;
}

static int inactive_band(const tr_world_t *w, int32_t x, int32_t y0, int32_t y1)
{
    int32_t y;
    for (y = y0; y <= y1; y++) {
        if (tile_inactive(w, x, y))
            return 1;
    }
    return 0;
}

static void test_counts(void)
{
    int32_t area = wrap_mul(4200, 1200);
    int32_t sh = tr_f64_to_i32((double)area * 0.0015);
    int32_t dl = tr_f64_to_i32((double)area * 3e-05);
    int32_t rl = tr_f64_to_i32((double)area * 0.00013);
    int32_t rl_remix = tr_f64_to_i32((double)rl * 1.1);
    int32_t rl_extra = tr_f64_to_i32((double)area * 0.00013 * 0.4);

    check_i32(area, 5040000, "classic area 4200*1200");
    check_i32(sh, 7560, "small holes 4200*1200*0.0015");
    check_i32(dl, 151, "dirt caves 4200*1200*3e-05");
    check_i32((int32_t)((uint32_t)dl * 2u), 302, "dirt caves remix *2");
    check_i32(rl, 655, "rock caves 4200*1200*0.00013");
    check_i32(rl_remix, 720, "rock caves remix (int)(655*1.1)");
    check_i32(rl_extra, 262, "rock caves remix extra 0.00013*0.4");
    check_i32(tr_f64_to_i32((double)wrap_mul(50, 14) * 0.0015), 1,
              "small holes unit count 50x14");
    check_i32(tr_f64_to_i32((double)wrap_mul(34, 20) * 0.0015), 1,
              "small holes reject-cap count 34x20");
    check_i32(tr_f64_to_i32((double)wrap_mul(1000, 80) * 3e-05), 2,
              "dirt caves unit count 1000x80");
    check_i32(tr_f64_to_i32((double)wrap_mul(400, 50) * 0.00013), 2,
              "rock caves unit count 400x50");
    check_i32(tr_f64_to_i32((double)wrap_mul(400, 50) * 0.00013 * 0.4), 1,
              "rock caves extra count 400x50");
    check_i32(tr_f64_to_i32(2.0 * 0.8), 1, "remix hole1 str 2*0.8");
    check_i32(tr_f64_to_i32(8.0 * 0.7), 5, "remix hole2 str 8*0.7");
    check_i32(tr_f64_to_i32(5.0 * 1.1), 5, "remix dirt str 5*1.1");
    check_i32(tr_f64_to_i32(30.0 * 1.9), 57, "remix dirt steps 30*1.9");
    check_i32(tr_f64_to_i32(6.0 * 0.7), 4, "remix rock str 6*0.7");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_small_holes(NULL) == TR_WG_ERR_INVAL, "sh null");
    check(tr_worldgen_pass_dirt_layer_caves(NULL) == TR_WG_ERR_INVAL, "dl null");
    check(tr_worldgen_pass_rock_layer_caves(NULL) == TR_WG_ERR_INVAL, "rl null");

    setup_unit(&sim, &w, 50, 20, 12345, calls);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_ERR_INVAL,
          "sh null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "sh null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "sh null liquid atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 20, 12345, calls);
    sim.gen_world_surface_high = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_ERR_RANGE, "sh nan high");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "sh nan high atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 20, 12345, calls);
    sim.gen_world_surface_high = 40.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_ERR_RANGE,
          "sh y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "sh y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.gen_world_surface_low = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_ERR_RANGE,
          "dl nan low");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dl nan low atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.gen_world_surface_low = 70.0;
    sim.gen_rock_layer_high = 60.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_ERR_RANGE,
          "dl y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dl y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 400, 50, 12345, calls);
    sim.gen_rock_layer_high = -1.0e20;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_rock_layer_caves(&sim) == TR_WG_ERR_RANGE,
          "rl rockLayerHigh out of i32");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "rl rockLayerHigh out of i32 atomic");
    tr_world_free(&w);
}

static void test_small_holes_ranges_and_tenth(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;
    int seed;
    int found_tenth = 0;
    int found_classic = 0;
    int found_remix_tenth = 0;

    setup_unit(&sim, &w, 50, 20, 12345, calls);
    sim.gen_world_surface_high = 19.5;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh classic rc");
    check_u64(sim.main_rand.draw_count, 0, "sh classic main unused");
    expect_range(&sim.gen_rand, SITE_SH_TYPE, (uint8_t)TR_RNG_OP_NEXT_MAX, 5, 0,
                 "sh Next(5)");
    expect_range(&sim.gen_rand, SITE_SH_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0, 50,
                 "sh Next(0, maxX)");
    expect_range(&sim.gen_rand, SITE_SH_Y, (uint8_t)TR_RNG_OP_NEXT_RANGE, 19, 20,
                 "sh Next((int)worldSurfaceHigh, maxY)");
    expect_range(&sim.gen_rand, SITE_SH_STR, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2, 5,
                 "sh Next(2,5)");
    expect_range(&sim.gen_rand, SITE_SH_STEPS, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2,
                 20, "sh Next(2,20)");
    expect_range(&sim.gen_rand, SITE_SH_STR2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 8,
                 15, "sh Next(8,15)");
    expect_range(&sim.gen_rand, SITE_SH_STEPS2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 7,
                 30, "sh Next(7,30)");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) >= 2u, "sh two TileRunners");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SH_STR), 1,
              "sh one hole1");
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 20, 8, calls);
    sim.gen_world_surface_high = 19.5;
    sim.gen_world_surface = 25.0;
    sim.small_holes_beach_avoidance = 8;
    sim.identity.tenth_anniversary = true;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh tenth and rc");
    check(sim.gen_rand.call_count >= 4 && sim.gen_rand.calls != NULL,
          "sh tenth and transcript");
    if (sim.gen_rand.call_count >= 4 && sim.gen_rand.calls != NULL) {
        int32_t x;
        int32_t y;
        int left;
        int right;
        int64_t str_i;
        check_i32((int32_t)sim.gen_rand.calls[1].site, SITE_SH_X,
                  "sh tenth and first X site");
        check_i32((int32_t)sim.gen_rand.calls[2].site, SITE_SH_Y,
                  "sh tenth and first Y site");
        x = sim.gen_rand.calls[1].result_i32;
        y = sim.gen_rand.calls[2].result_i32;
        left = (double)x < 50.0 * 0.2;
        right = (double)x > 50.0 * 0.8;
        check_i32(x, 8, "sh tenth and X one 0.2 bound");
        check_i32(y, 19, "sh tenth and forced Y");
        check(left && !right, "sh tenth X satisfies only the 0.2 bound");
        check((double)y < sim.gen_world_surface,
              "sh tenth Y is below gen_world_surface");
        check(!(x < 8 || x > 42), "sh tenth X is not a classic beach");
        check_i32((int32_t)sim.gen_rand.calls[3].site, SITE_SH_STR,
                  "sh tenth next pass site is strength");
        str_i = find_site_from(&sim.gen_rand, SITE_SH_STR, 0);
        check(str_i == 3, "sh tenth strength is the next pass draw");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_SH_X, 0,
                                           (uint64_t)str_i),
                  1, "sh tenth no X redraw before strength");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_SH_Y, 0,
                                           (uint64_t)str_i),
                  1, "sh tenth no Y redraw before strength");
        found_tenth = 1;
    }
    tr_world_free(&w);
    check(found_tenth, "tenth impossible 0.2 AND 0.8 does not resample");

    setup_unit(&sim, &w, 50, 20, 1, calls);
    sim.gen_world_surface_high = 19.5;
    sim.gen_world_surface = 25.0;
    sim.small_holes_beach_avoidance = 8;
    sim.identity.tenth_anniversary = true;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh tenth hole2 rc");
    {
        int64_t vel;
        int64_t hx;
        int64_t hy;
        int64_t str2;
        int32_t x;
        int32_t y;
        vel = find_site_from(&sim.gen_rand, SITE_TR_VEL_X, 0);
        hx = vel < 0 ? -1
                     : find_site_from(&sim.gen_rand, SITE_SH_X, (uint64_t)vel);
        hy = hx < 0 ? -1 : hx + 1;
        check(vel >= 0 && hx >= 0 && hy >= 0
                  && (uint64_t)hy + 2 < sim.gen_rand.call_count,
              "sh tenth hole2 extra pair after first TileRunner");
        if (vel >= 0 && hx >= 0 && hy >= 0
            && (uint64_t)hy + 2 < sim.gen_rand.call_count) {
            x = sim.gen_rand.calls[hx].result_i32;
            y = sim.gen_rand.calls[hy].result_i32;
            check_i32((int32_t)sim.gen_rand.calls[hx].site, SITE_SH_X,
                      "sh tenth hole2 first X");
            check_i32((int32_t)sim.gen_rand.calls[hy].site, SITE_SH_Y,
                      "sh tenth hole2 first Y");
            check_i32(x, 23, "sh tenth hole2 center X");
            check_i32(y, 19, "sh tenth hole2 forced Y");
            check(sh_classic_reject(x, y, 50, 8, 19.5, 25.0),
                  "sh tenth hole2 first candidate is classic reject");
            check_i32((int32_t)sim.gen_rand.calls[hy + 1].site, SITE_SH_X,
                      "sh tenth hole2 extra X after first TileRunner");
            check_i32((int32_t)sim.gen_rand.calls[hy + 2].site, SITE_SH_Y,
                      "sh tenth hole2 extra Y after first TileRunner");
            check(count_site_range(&sim.gen_rand, SITE_SH_X, (uint64_t)vel,
                                  sim.gen_rand.call_count)
                      >= 2u,
                  "sh tenth hole2 extra SITE_SH_X pair");
            check(count_site_range(&sim.gen_rand, SITE_SH_Y, (uint64_t)vel,
                                  sim.gen_rand.call_count)
                      >= 2u,
                  "sh tenth hole2 extra SITE_SH_Y pair");
            str2 = find_site_from(&sim.gen_rand, SITE_SH_STR2, (uint64_t)hy);
            check(str2 > hy + 2, "sh tenth hole2 retries before STR2");
        }
    }
    tr_world_free(&w);

    for (seed = 1; seed <= 4000; seed++) {
        int beach;
        setup_unit(&sim, &w, 50, 20, seed, calls);
        sim.gen_world_surface_high = 19.5;
        sim.small_holes_beach_avoidance = 8;
        check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh classic hunt");
        if (sim.gen_rand.call_count < 4 || sim.gen_rand.calls == NULL) {
            tr_world_free(&w);
            continue;
        }
        c = &sim.gen_rand.calls[1];
        if (c->site != (uint32_t)SITE_SH_X) {
            tr_world_free(&w);
            continue;
        }
        beach = c->result_i32 < 8 || c->result_i32 > 50 - 8;
        if (beach && sim.gen_rand.calls[3].site == (uint32_t)SITE_SH_X) {
            found_classic = 1;
            check(count_site(&sim.gen_rand, SITE_SH_X) > 2u,
                  "classic resamples beach x");
            tr_world_free(&w);
            break;
        }
        tr_world_free(&w);
    }
    check(found_classic, "classic reject loop resamples");

    for (seed = 1; seed <= 4000; seed++) {
        int beach;
        setup_unit(&sim, &w, 50, 20, seed, calls);
        sim.gen_world_surface_high = 19.5;
        sim.small_holes_beach_avoidance = 8;
        sim.identity.remix = true;
        sim.identity.tenth_anniversary = true;
        check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK,
              "sh remix+tenth rc");
        if (sim.gen_rand.call_count < 4 || sim.gen_rand.calls == NULL) {
            tr_world_free(&w);
            continue;
        }
        c = &sim.gen_rand.calls[1];
        if (c->site != (uint32_t)SITE_SH_X) {
            tr_world_free(&w);
            continue;
        }
        beach = c->result_i32 < 8 || c->result_i32 > 50 - 8;
        if (beach && sim.gen_rand.calls[3].site == (uint32_t)SITE_SH_X) {
            found_remix_tenth = 1;
            check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) >= 1u,
                  "remix+tenth still uses TileRunner remix jitter");
            tr_world_free(&w);
            break;
        }
        tr_world_free(&w);
    }
    check(found_remix_tenth, "remix+tenth uses classic reject, not tenth while");

    setup_unit(&sim, &w, 34, 20, 12345, calls);
    sim.gen_world_surface_high = 19.5;
    sim.small_holes_beach_avoidance = 1000;
    {
        snap_t before;
        take_snap(&sim, &before);
        check(tr_worldgen_pass_small_holes(&sim) == TR_WG_ERR_RANGE,
              "sh reject cap");
        {
            char tiles[17];
            tr_world_hash(&w, tiles);
            check(memcmp(before.tiles, tiles, 16) == 0,
                  "sh reject cap no tiles");
        }
        check(sim.gen_rand.draw_count > before.gen_draws,
              "sh reject cap draws while retrying");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 50, 20, 7, calls);
    sim.identity.remix = true;
    sim.main_rock_layer = 0.0;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh remix scale rc");
    check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) >= 2u,
          "sh remix y>rockLayer still calls TileRunner");
    tr_world_free(&w);
}

static void test_dirt_and_rock(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t a;
    snap_t b;
    int seed;
    int found_reject = 0;

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.gen_world_surface_low = 20.0;
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_OK, "dl classic rc");
    check_u64(sim.main_rand.draw_count, 0, "dl main unused");
    expect_range(&sim.gen_rand, SITE_DL_TYPE, (uint8_t)TR_RNG_OP_NEXT_MAX, 6, 0,
                 "dl Next(6)");
    expect_range(&sim.gen_rand, SITE_DL_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 1000, "dl Next(0, maxX)");
    expect_range(&sim.gen_rand, SITE_DL_Y, (uint8_t)TR_RNG_OP_NEXT_RANGE, 20,
                 41, "dl Next((int)worldSurfaceLow, (int)rockLayerHigh+1)");
    expect_range(&sim.gen_rand, SITE_DL_STR, (uint8_t)TR_RNG_OP_NEXT_RANGE, 5,
                 15, "dl Next(5,15)");
    expect_range(&sim.gen_rand, SITE_DL_STEPS, (uint8_t)TR_RNG_OP_NEXT_RANGE, 30,
                 200, "dl Next(30,200)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DL_STR), 2,
              "dl width 1000 two caves");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.identity.remix = true;
    sim.gen_world_surface_low = 20.0;
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_OK, "dl remix rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DL_STR), 4,
              "dl remix doubles count");
    check(count_site(&sim.gen_rand, SITE_TR_REMIX_STR) >= 4u,
          "dl remix TileRunner jitter");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.gen_rock_layer_high = 200.0;
    take_snap(&sim, &a);
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_OK,
          "dl guard skip rc");
    take_snap(&sim, &b);
    check(snap_eq(&a, &b), "dl guard skip no rng or tiles");
    tr_world_free(&w);

    for (seed = 1; seed <= 4000; seed++) {
        setup_unit(&sim, &w, 1000, 80, seed, calls);
        sim.gen_world_surface_low = 19.0;
        sim.gen_world_surface_high = 19.5;
        sim.gen_rock_layer_high = 19.0;
        sim.main_world_surface = 10.0;
        sim.small_holes_beach_avoidance = 80;
        check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_OK,
              "dl reject hunt");
        if (count_site(&sim.gen_rand, SITE_DL_X) > 2u) {
            found_reject = 1;
            tr_world_free(&w);
            break;
        }
        tr_world_free(&w);
    }
    check(found_reject, "dl reject loop resamples");

    setup_unit(&sim, &w, 400, 50, 12345, calls);
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_rock_layer_caves(&sim) == TR_WG_OK, "rl classic rc");
    check_u64(sim.main_rand.draw_count, 0, "rl main unused");
    expect_range(&sim.gen_rand, SITE_RL_TYPE, (uint8_t)TR_RNG_OP_NEXT_MAX, 10, 0,
                 "rl Next(10)");
    expect_range(&sim.gen_rand, SITE_RL_STR, (uint8_t)TR_RNG_OP_NEXT_RANGE, 6,
                 20, "rl Next(6,20)");
    expect_range(&sim.gen_rand, SITE_RL_STEPS, (uint8_t)TR_RNG_OP_NEXT_RANGE, 50,
                 300, "rl Next(50,300)");
    expect_range(&sim.gen_rand, SITE_RL_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0, 400,
                 "rl Next(0, maxX) after str/steps");
    expect_range(&sim.gen_rand, SITE_RL_Y, (uint8_t)TR_RNG_OP_NEXT_RANGE, 40, 50,
                 "rl Next((int)rockLayerHigh, maxY)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_RL_STR), 2,
              "rl two caves");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_RL_TYPE2), 0,
              "classic skips remix extra");
    {
        uint64_t i;
        int order_ok = 0;
        for (i = 0; i + 4 < sim.gen_rand.call_count && i + 4 < UNIT_CALL_CAP;
             i++) {
            if (sim.gen_rand.calls[i].site == (uint32_t)SITE_RL_TYPE
                && sim.gen_rand.calls[i + 1].site == (uint32_t)SITE_RL_STR
                && sim.gen_rand.calls[i + 2].site == (uint32_t)SITE_RL_STEPS
                && sim.gen_rand.calls[i + 3].site == (uint32_t)SITE_RL_X
                && sim.gen_rand.calls[i + 4].site == (uint32_t)SITE_RL_Y) {
                order_ok = 1;
                break;
            }
        }
        check(order_ok, "rl draws type,str,steps,then x,y");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 400, 50, 12345, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_rock_layer_caves(&sim) == TR_WG_OK, "rl remix rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_RL_STR), 2,
              "rl remix (int)(2*1.1)=2");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_RL_TYPE2), 1,
              "rl remix extra one");
    expect_range(&sim.gen_rand, SITE_RL_STR2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 7,
                 26, "rl extra Next(7,26)");
    expect_range(&sim.gen_rand, SITE_RL_STEPS2, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 50, 200, "rl extra Next(50,200)");
    expect_range(&sim.gen_rand, SITE_RL_SPEED, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 100, 221, "rl extra Next(100,221)");
    expect_range(&sim.gen_rand, SITE_RL_ANGLE, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 -10, 11, "rl extra Next(-10,11)");
    expect_range(&sim.gen_rand, SITE_RL_X2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 400, "rl extra x");
    expect_range(&sim.gen_rand, SITE_RL_Y2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 40,
                 50, "rl extra y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_X), 4,
              "rl remix 2 first + 2 extra runners");
    tr_world_free(&w);

    setup_unit(&sim, &w, 400, 50, 12345, calls);
    sim.gen_rock_layer_high = 200.0;
    take_snap(&sim, &a);
    check(tr_worldgen_pass_rock_layer_caves(&sim) == TR_WG_OK,
          "rl guard skip rc");
    take_snap(&sim, &b);
    check(snap_eq(&a, &b), "rl guard skip no rng or tiles");
    tr_world_free(&w);
}

static void test_remix_forced_mutation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int64_t str_i;
    int64_t steps_i;
    int64_t vel;
    int64_t x2;
    int64_t vel2;
    int64_t type_next;
    int64_t y_i;
    int64_t type2;
    int64_t steps2;
    int64_t speed_i;
    int64_t angle_i;
    int64_t x2_i;
    int64_t y2_i;
    int32_t steps;
    int32_t extra_steps;
    int32_t xx;
    int32_t yy;

    setup_unit(&sim, &w, 50, 20, 7, calls);
    sim.identity.remix = true;
    sim.main_rock_layer = 0.0;
    check(tr_worldgen_pass_small_holes(&sim) == TR_WG_OK, "sh remix pin rc");
    check_pin(&sim, "5d769e7884145105", 270, 0x3c8d6da49c927538ull,
              0x3950f25b17968b82ull, "sh remix forced pin");
    str_i = find_site_from(&sim.gen_rand, SITE_SH_STR, 0);
    steps_i = find_site_from(&sim.gen_rand, SITE_SH_STEPS, 0);
    vel = find_site_from(&sim.gen_rand, SITE_TR_VEL_X, 0);
    x2 = vel < 0 ? -1
                 : find_site_from(&sim.gen_rand, SITE_SH_X, (uint64_t)vel);
    check(str_i >= 0 && steps_i >= 0 && vel >= 0 && x2 > vel,
          "sh remix hole1 sites");
    if (str_i >= 0 && steps_i >= 0 && vel >= 0 && x2 > vel) {
        steps = sim.gen_rand.calls[steps_i].result_i32;
        check_i32(tr_f64_to_i32(
                      (double)sim.gen_rand.calls[str_i].result_i32 * 0.8),
                  3, "sh remix hole1 str 4*0.8");
        check_i32(tr_f64_to_i32((double)steps * 0.9), 15,
                  "sh remix hole1 steps 17*0.9");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_X,
                                           (uint64_t)vel, (uint64_t)x2),
                  15, "sh remix hole1 VEL2_X is scaled steps");
    }
    steps_i = find_site_from(&sim.gen_rand, SITE_SH_STEPS2, 0);
    vel2 = x2 < 0 ? -1
                  : find_site_from(&sim.gen_rand, SITE_TR_VEL_X, (uint64_t)x2);
    check(steps_i >= 0 && vel2 > x2, "sh remix hole2 sites");
    if (steps_i >= 0 && vel2 > x2) {
        steps = sim.gen_rand.calls[steps_i].result_i32;
        check_i32(tr_f64_to_i32((double)steps * 0.9), 18,
                  "sh remix hole2 steps 20*0.9");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_X,
                                           (uint64_t)vel2,
                                           sim.gen_rand.call_count),
                  18, "sh remix hole2 VEL2_X is scaled steps");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.identity.remix = true;
    sim.gen_world_surface_low = 20.0;
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_dirt_layer_caves(&sim) == TR_WG_OK,
          "dl remix pin rc");
    check_pin(&sim, "194bea0cabc435f2", 42790, 0xc7c04dcd89991bdeull,
              0x3af555476e23c3edull, "dl remix forced pin");
    str_i = find_site_from(&sim.gen_rand, SITE_DL_STR, 0);
    steps_i = find_site_from(&sim.gen_rand, SITE_DL_STEPS, 0);
    type_next = find_site_from(&sim.gen_rand, SITE_DL_TYPE, 1);
    check(str_i >= 0 && steps_i >= 0 && type_next > steps_i, "dl remix sites");
    if (str_i >= 0 && steps_i >= 0 && type_next > steps_i) {
        steps = sim.gen_rand.calls[steps_i].result_i32;
        check_i32(tr_f64_to_i32(
                      (double)sim.gen_rand.calls[str_i].result_i32 * 1.1),
                  11, "dl remix str 10*1.1");
        check_i32(tr_f64_to_i32((double)steps * 1.9), 313,
                  "dl remix steps 165*1.9");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_X,
                                           (uint64_t)steps_i,
                                           (uint64_t)type_next),
                  313, "dl remix VEL2_X is scaled steps");
    }
    tr_world_free(&w);

    setup_unit(&sim, &w, 400, 50, 12351, calls);
    sim.identity.remix = true;
    sim.gen_rock_layer_high = 40.0;
    check(tr_worldgen_pass_rock_layer_caves(&sim) == TR_WG_OK,
          "rl remix pin rc");
    check_pin(&sim, "a25823f015d3e945", 18534, 0x6d2ff8a3ed026664ull,
              0xba4e51efa6086f48ull, "rl remix forced pin");
    str_i = find_site_from(&sim.gen_rand, SITE_RL_STR, 0);
    steps_i = find_site_from(&sim.gen_rand, SITE_RL_STEPS, 0);
    y_i = find_site_from(&sim.gen_rand, SITE_RL_Y, 0);
    type_next = find_site_from(&sim.gen_rand, SITE_RL_TYPE, 1);
    type2 = find_site_from(&sim.gen_rand, SITE_RL_TYPE2, 0);
    steps2 = find_site_from(&sim.gen_rand, SITE_RL_STEPS2, 0);
    speed_i = find_site_from(&sim.gen_rand, SITE_RL_SPEED, 0);
    angle_i = find_site_from(&sim.gen_rand, SITE_RL_ANGLE, 0);
    x2_i = find_site_from(&sim.gen_rand, SITE_RL_X2, 0);
    y2_i = find_site_from(&sim.gen_rand, SITE_RL_Y2, 0);
    check(str_i >= 0 && steps_i >= 0 && y_i >= 0 && type_next > y_i
              && type2 >= 0 && steps2 >= 0 && speed_i >= 0 && angle_i >= 0
              && x2_i >= 0 && y2_i >= 0,
          "rl remix sites");
    if (str_i >= 0 && steps_i >= 0 && y_i >= 0 && type_next > y_i && type2 >= 0
        && steps2 >= 0 && speed_i >= 0 && angle_i >= 0 && x2_i >= 0
        && y2_i >= 0) {
        steps = sim.gen_rand.calls[steps_i].result_i32;
        extra_steps = sim.gen_rand.calls[steps2].result_i32;
        xx = sim.gen_rand.calls[x2_i].result_i32;
        yy = sim.gen_rand.calls[y2_i].result_i32;
        check_i32(tr_f64_to_i32(
                      (double)sim.gen_rand.calls[str_i].result_i32 * 0.7),
                  11, "rl remix str 17*0.7");
        check_i32(tr_f64_to_i32((double)steps * 0.7), 204,
                  "rl remix steps 292*0.7");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_X,
                                           (uint64_t)y_i, (uint64_t)type_next),
                  204, "rl remix first VEL2_X is scaled steps");
        check_i32(sim.gen_rand.calls[speed_i].result_i32, 180,
                  "rl extra speed");
        check_i32(sim.gen_rand.calls[angle_i].result_i32, -9, "rl extra angle");
        check_i32(xx, 168, "rl extra x");
        check_i32(yy, 43, "rl extra y");
        check_i32(extra_steps, 73, "rl extra steps");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL_X,
                                           (uint64_t)type2,
                                           sim.gen_rand.call_count),
                  2, "rl extra two TileRunners");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_X,
                                           (uint64_t)type2,
                                           sim.gen_rand.call_count),
                  146, "rl extra VEL2_X is 2*steps");
        check_i32((int32_t)count_site_range(&sim.gen_rand, SITE_TR_VEL2_Y,
                                           (uint64_t)type2,
                                           sim.gen_rand.call_count),
                  0, "rl extra noYChange skips VEL2_Y");
        check(inactive_band(&w, xx - 40, yy + 1, yy + 5),
              "rl extra left +Y from negated speed");
        check(inactive_band(&w, xx + 40, yy - 6, yy - 1),
              "rl extra right -Y from first extra speed");
    }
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

    setup_unit(&a, &wa, 50, 20, 99, ca);
    setup_unit(&b, &wb, 50, 20, 99, cb);
    check(tr_worldgen_pass_small_holes(&a) == TR_WG_OK, "sh det a");
    check(tr_worldgen_pass_small_holes(&b) == TR_WG_OK, "sh det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "sh repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 1000, 80, 99, ca);
    setup_unit(&b, &wb, 1000, 80, 99, cb);
    check(tr_worldgen_pass_dirt_layer_caves(&a) == TR_WG_OK, "dl det a");
    check(tr_worldgen_pass_dirt_layer_caves(&b) == TR_WG_OK, "dl det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "dl repeated determinism");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 400, 50, 99, ca);
    setup_unit(&b, &wb, 400, 50, 99, cb);
    a.identity.remix = true;
    b.identity.remix = true;
    check(tr_worldgen_pass_rock_layer_caves(&a) == TR_WG_OK, "rl det a");
    check(tr_worldgen_pass_rock_layer_caves(&b) == TR_WG_OK, "rl det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "rl repeated determinism");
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
                        const char *out_path,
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
    test_small_holes_ranges_and_tenth();
    test_dirt_and_rock();
    test_remix_forced_mutation();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit small_holes dirt_layer_caves rock_layer_caves\n");

    if (run_boundary(11, B011, B012, tr_worldgen_pass_small_holes,
                     "small_holes b011->b012") != 0)
        return 1;
    if (run_boundary(12, B012, B013, tr_worldgen_pass_dirt_layer_caves,
                     "dirt_layer_caves b012->b013") != 0)
        return 1;
    if (run_boundary(13, B013, B014, tr_worldgen_pass_rock_layer_caves,
                     "rock_layer_caves b013->b014") != 0)
        return 1;

    printf("oracle_rng_transcript_comparison=UNAVAILABLE\n");
    return 0;
}
