#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_terrain_runners.h"
#include "terraria/worldgen_tile_rules.h"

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

static void check_hash(const char *got, const char *want, const char *name)
{
    if (memcmp(got, want, 16) != 0) {
        fprintf(stderr, "FAIL %s got=%s want=%s\n", name, got, want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static uint16_t twall(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tid(w, x, y)];
}

static uint8_t lamount(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tid(w, x, y)].amount;
}

static uint8_t ltype(const tr_world_t *w, int32_t x, int32_t y)
{
    return (uint8_t)(w->liquid[tid(w, x, y)].flags & TR_LIQUID_TYPE_MASK);
}

static uint8_t lflags(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tid(w, x, y)].flags;
}

enum { SNAP_W = 16, SNAP_H = 16, SNAP_REC = SNAP_W * SNAP_H * TR_TILE_RECORD_BYTES };

static void encode_all(const tr_world_t *w, uint8_t *out)
{
    int32_t x;
    int32_t y;
    size_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            tr_tile_encode(w, tid(w, x, y), out + n);
            n += (size_t)TR_TILE_RECORD_BYTES;
        }
    }
}

static int records_match(const tr_world_t *w, const uint8_t *want)
{
    uint8_t rec[TR_TILE_RECORD_BYTES];
    int32_t x;
    int32_t y;
    size_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            tr_tile_encode(w, tid(w, x, y), rec);
            if (memcmp(rec, want + n, (size_t)TR_TILE_RECORD_BYTES) != 0)
                return 0;
            n += (size_t)TR_TILE_RECORD_BYTES;
        }
    }
    return 1;
}

static void paint_distinct(tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);
            w->tile_type[id] = (uint16_t)(1u + (uint16_t)x);
            w->wall_type[id] = (uint16_t)(2u + (uint16_t)y);
            w->liquid[id].amount = (uint8_t)(x + y + 3);
            w->liquid[id].flags =
                (uint8_t)(3u | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
            w->visibility[id] = (uint8_t)((x ^ y) | TR_VIS_TILE_FULLBRIGHT);
            w->state[id].frame_x = (int16_t)(x - 4);
            w->state[id].frame_y = (int16_t)(y - 5);
            w->state[id].bits = TR_STATE_ACTIVE | ((uint32_t)x << 3)
                | UINT32_C(0x01000000);
        }
    }
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active, uint16_t wall)
{
    size_t id = tid(w, x, y);
    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill(tr_world_t *w, uint16_t type, int active, uint16_t wall)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            set_tile(w, x, y, type, active, wall);
    }
}

static void setup(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                  int32_t height, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 30.0;
    sim->water_line = 25;
    sim->lava_line = 35;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    sim->gen_rand.verify = 1;
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 1;
}

static int run_early(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                     double strength, int32_t steps, int32_t type, int add_tile,
                     double sx, double sy, int no_y, int over, int32_t ignore)
{
    return tr_worldgen_tile_runner_early(sim, i, j, strength, steps, type,
                                         add_tile != 0, sx, sy, no_y != 0,
                                         over != 0, ignore);
}

enum {
    CALL_CAP = 65536,
    SITE_TR_DRUNK_STR = 800,
    SITE_TR_DRUNK_STEPS = 801,
    SITE_TR_REMIX_STR = 802,
    SITE_TR_GETGOOD_STR = 803,
    SITE_TR_GETGOOD_STEPS = 804,
    SITE_TR_VEL_X = 805,
    SITE_TR_VEL_Y = 806,
    SITE_TR_LAVA = 807,
    SITE_TR_DRUNK_MOVE = 808,
    SITE_TR_DRUNK_MOVE_X = 809,
    SITE_TR_DRUNK_MOVE_Y = 810,
    SITE_TR_MANHATTAN = 811,
    SITE_TR_MUD_Y = 812,
    SITE_TR_MUD_MANHATTAN = 813,
    SITE_TR_MUD_LAVA = 814,
    SITE_TR_MARBLE = 815,
    SITE_TR_GRANITE = 816,
    SITE_TR_STONE59 = 817,
    SITE_TR_EXTRA_DRUNK = 818,
    SITE_TR_EXTRA_Y = 819,
    SITE_TR_EXTRA_X = 820,
    SITE_TR_VEL2_X = 821,
    SITE_TR_DRUNK_VEL_X = 822,
    SITE_TR_VEL2_Y = 823,
    SITE_WF_FRAME_NUMBER = 5710
};

#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK UINT32_C(0x0e000000)

static tr_rng_call_t g_calls[CALL_CAP];

static int run_full(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                    double strength, int32_t steps, int32_t type, int add_tile,
                    double sx, double sy, int no_y, int over, int32_t ignore)
{
    return tr_worldgen_tile_runner(sim, i, j, strength, steps, type,
                                   add_tile != 0, sx, sy, no_y != 0, over != 0,
                                   ignore);
}

static void setup_calls(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                        int32_t height, int32_t seed)
{
    setup(sim, w, width, height, seed);
    tr_rng_stream_set_verify(&sim->gen_rand, g_calls, CALL_CAP);
}

static int32_t count_site(size_t n, uint32_t site)
{
    size_t i;
    int32_t c = 0;
    for (i = 0; i < n; i++) {
        if (g_calls[i].site == site)
            c++;
    }
    return c;
}

static int has_site_result(size_t n, uint32_t site, int32_t result)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (g_calls[i].site == site && g_calls[i].result_i32 == result)
            return 1;
    }
    return 0;
}

static int32_t first_site_result(size_t n, uint32_t site)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (g_calls[i].site == site)
            return g_calls[i].result_i32;
    }
    fprintf(stderr, "FAIL missing site %u\n", site);
    g_fails++;
    return 0;
}

static void rec_at(const tr_world_t *w, int32_t x, int32_t y, uint8_t *out)
{
    tr_tile_encode(w, tid(w, x, y), out);
}

static int rec_same(const tr_world_t *w, int32_t x, int32_t y, const uint8_t *want)
{
    uint8_t rec[TR_TILE_RECORD_BYTES];
    rec_at(w, x, y, rec);
    return memcmp(rec, want, (size_t)TR_TILE_RECORD_BYTES) == 0;
}

static int rec_diff(const tr_world_t *w, int32_t x, int32_t y, const uint8_t *want)
{
    return !rec_same(w, x, y, want);
}

static size_t snap_off(const tr_world_t *w, int32_t x, int32_t y)
{
    return ((size_t)x * (size_t)w->height + (size_t)y)
        * (size_t)TR_TILE_RECORD_BYTES;
}

static int col_same(const tr_world_t *w, int32_t x, const uint8_t *snap)
{
    int32_t y;
    for (y = 0; y < w->height; y++) {
        if (!rec_same(w, x, y, snap + snap_off(w, x, y)))
            return 0;
    }
    return 1;
}

static int row_same(const tr_world_t *w, int32_t y, const uint8_t *snap)
{
    int32_t x;
    for (x = 0; x < w->width; x++) {
        if (!rec_same(w, x, y, snap + snap_off(w, x, y)))
            return 0;
    }
    return 1;
}

static void check_main_frozen(const tr_worldgen_sim_t *sim, uint64_t draws,
                              uint64_t state, const char *name)
{
    check_u64(sim->main_rand.draw_count, draws, name);
    check_u64(tr_rng_state_digest(&sim->main_rand), state, name);
}

static void check_gen_pin(const tr_worldgen_sim_t *sim, const char *hash,
                          const char *hash_want, uint64_t draws, uint64_t state,
                          uint64_t digest, const char *name)
{
    check_hash(hash, hash_want, name);
    check_u64(sim->gen_rand.draw_count, draws, name);
    check_u64(tr_rng_state_digest(&sim->gen_rand), state, name);
    check_u64(sim->gen_rand.digest, digest, name);
}

static void type_x_range(const tr_world_t *w, uint16_t type, int32_t *xmin,
                         int32_t *xmax)
{
    int32_t x;
    int32_t y;
    *xmin = w->width;
    *xmax = -1;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (ttype(w, x, y) == type) {
                if (x < *xmin)
                    *xmin = x;
                if (x > *xmax)
                    *xmax = x;
            }
        }
    }
}

static void type_y_range(const tr_world_t *w, uint16_t type, int32_t *ymin,
                         int32_t *ymax)
{
    int32_t x;
    int32_t y;
    *ymin = w->height;
    *ymax = -1;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (ttype(w, x, y) == type) {
                if (y < *ymin)
                    *ymin = y;
                if (y > *ymax)
                    *ymax = y;
            }
        }
    }
}

static uint32_t slope_of(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
        >> TR_STATE_SLOPE_SHIFT;
}

static int half_of(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static void test_null_early_exit(void)
{
    check_i32(tr_worldgen_tile_runner_early(NULL, 0, 0, 4.0, 1, 53, false, 0.0,
                                           0.0, false, true, -1),
              -1, "null sim fail closed");
    tr_worldgen_mountinater(NULL, 0, 0);
}

static void test_fail_closed_before_mutation(void)
{
    static const int32_t k_blocked[] = {-2, -1, 1, 7, 40, 57, 59, 63, 367, 368};
    size_t n;
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char before[17];
    char after[17];
    uint64_t draws;
    uint64_t state;

    for (n = 0; n < sizeof(k_blocked) / sizeof(k_blocked[0]); n++) {
        setup(&sim, &w, 16, 16, 9);
        fill(&w, 1, 1, 11);
        w.liquid[tid(&w, 8, 8)].amount = 40;
        w.liquid[tid(&w, 8, 8)].flags = 1;
        tr_world_hash(&w, before);
        draws = sim.gen_rand.draw_count;
        state = tr_rng_state_digest(&sim.gen_rand);
        check_i32(run_early(&sim, 8, 8, 8.0, 4, k_blocked[n], 1, -2.0, -0.3, 1,
                            1, -1),
                  -1, "unsupported type fail closed");
        tr_world_hash(&w, after);
        check(memcmp(before, after, 16) == 0, "unsupported type no tile writes");
        check_u64(sim.gen_rand.draw_count, draws, "unsupported type no RNG");
        check_u64(tr_rng_state_digest(&sim.gen_rand), state,
                  "unsupported type RNG state");
        check_i32((int32_t)ttype(&w, 8, 8), 1, "sentinel type kept");
        check_i32((int32_t)twall(&w, 8, 8), 11, "sentinel wall kept");
        check_i32((int32_t)lamount(&w, 8, 8), 40, "sentinel liquid kept");
        tr_world_free(&w);
    }

    setup(&sim, &w, 16, 16, 9);
    sim.mud_wall = true;
    fill(&w, 0, 1, 4);
    tr_world_hash(&w, before);
    draws = sim.gen_rand.draw_count;
    check_i32(run_early(&sim, 8, 8, 8.0, 4, 0, 1, 0.0, 0.0, 0, 1, -1), -1,
              "mudWall type 0 fail closed");
    tr_world_hash(&w, after);
    check(memcmp(before, after, 16) == 0, "mudWall type 0 no writes");
    check_u64(sim.gen_rand.draw_count, draws, "mudWall type 0 no RNG");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    sim.mud_wall = true;
    fill(&w, 0, 1, 4);
    tr_world_hash(&w, before);
    check_i32(run_early(&sim, 8, 8, 8.0, 4, 53, 0, 0.0, 0.0, 0, 1, -1), -1,
              "mudWall type 53 fail closed");
    tr_world_hash(&w, after);
    check(memcmp(before, after, 16) == 0, "mudWall type 53 no writes");
    check_u64(sim.gen_rand.draw_count, 0, "mudWall type 53 no RNG");
    tr_world_free(&w);
}

static void test_sand_override_keeps_inactive(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int rc;

    setup(&sim, &w, 32, 32, 12345);
    fill(&w, 0, 1, 7);
    set_tile(&w, 16, 16, 0, 0, 9);
    rc = run_early(&sim, 16, 16, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32(rc, 0, "type 53 early slice ran");
    check(ttype(&w, 16, 16) == 53, "overRide writes type on inactive");
    check(!is_active(&w, 16, 16), "addTile false leaves inactive");
    check(twall(&w, 16, 16) == 9, "inactive wall kept");
    check(is_active(&w, 15, 16) && ttype(&w, 15, 16) == 53,
          "nearby dirt became sand");
    check(twall(&w, 15, 16) == 7, "converted cell keeps wall");
    check_u64(sim.main_rand.draw_count, 0, "sand patch uses genRand only");
    tr_world_free(&w);
}

static void test_add_tile_tunnels_style(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t draws_with_speed;
    int rc;

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags = 1;
    rc = run_early(&sim, 10, 10, 5.0, 2, 0, 1, -2.0, -0.3, 0, 1, -1);
    check_i32(rc, 0, "type 0 early slice ran");
    check(is_active(&w, 10, 10), "addTile activates origin");
    check_i32((int32_t)ttype(&w, 10, 10), 0, "addTile type dirt");
    check_i32((int32_t)lamount(&w, 10, 10), 0, "addTile liquid 0");
    check_i32((int32_t)ltype(&w, 10, 10), 0, "addTile lava false");
    tr_world_free(&w);

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    rc = run_early(&sim, 10, 10, 5.0, 0, 0, 1, -2.0, -0.3, 0, 1, -1);
    check_i32(rc, 0, "steps 0 still enters early slice");
    draws_with_speed = sim.gen_rand.draw_count;
    tr_world_free(&w);
    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    run_early(&sim, 10, 10, 5.0, 0, 0, 1, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, draws_with_speed,
              "speedX/Y still draw initial velocity");
    tr_world_free(&w);
}

static void test_ignore_exact_draws(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 21);
    fill(&w, 1, 1, 0);
    check_i32(run_early(&sim, 10, 10, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1), 0,
              "ignore path ran");
    check_u64(sim.gen_rand.draw_count, 4,
              "ignore path: two vel init + two post vel");
    check_i32((int32_t)ttype(&w, 10, 10), 1, "ignored active type kept");
    tr_world_free(&w);
}

static void test_mode_preludes(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 16, 16, 5);
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 2, "classic steps 0: velocity only");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.remix = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 3, "remix prelude one Next(-50,51)");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.drunk = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 4, "drunk prelude two draws");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 5, "getGood type 0: strength, steps, lava");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 5, "getGood type 53: strength, steps, lava");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.identity.remix = true;
    sim.identity.drunk = true;
    fill(&w, 0, 1, 0);
    run_early(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_u64(sim.gen_rand.draw_count, 4, "drunk else-if wins over remix prelude");
    tr_world_free(&w);
}

static void test_flag3_type0_and_53(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 396, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 396, "type 0 keeps uncleared 396");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 396, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 396, "type 53 keeps uncleared 396");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 189, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 189, "cloud type blocked");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "surface sand blocked for type 0");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 1, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 0, "below-surface sand becomes dirt");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 1, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "type 53 overwrites stone");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 367, 1, 0);
    run_early(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 367, "granite uncleared for type 0");
    tr_world_free(&w);
}

static void test_override_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 6);
    fill(&w, 1, 1, 0);
    set_tile(&w, 10, 10, 1, 0, 0);
    run_early(&sim, 10, 10, 4.0, 1, 53, 0, 0.0, 0.0, 0, 0, -1);
    check_i32((int32_t)ttype(&w, 10, 10), 53, "overRide false writes inactive");
    check(ttype(&w, 9, 10) == 1, "overRide false keeps active");
    tr_world_free(&w);
}

static void test_noychange_wall_type0(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 20, 20, 2);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    run_early(&sim, 10, 10, 4.0, 1, 0, 0, 0.0, 0.0, 1, 1, -1);
    check_i32((int32_t)twall(&w, 10, 10), 2, "noYChange type 0 writes wall 2");
    tr_world_free(&w);
}

static void test_steps_zero_and_strength_zero(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char hash0[17];
    char hash1[17];

    setup(&sim, &w, 12, 12, 1);
    fill(&w, 0, 1, 0);
    tr_world_hash(&w, hash0);
    run_early(&sim, 6, 6, 8.0, 0, 53, 0, 0.0, 0.0, 0, 1, -1);
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "steps 0 writes no tiles");
    check_u64(sim.gen_rand.draw_count, 2, "steps 0 still draws velocity");
    tr_world_free(&w);

    setup(&sim, &w, 12, 12, 1);
    fill(&w, 0, 1, 0);
    tr_world_hash(&w, hash0);
    run_early(&sim, 6, 6, 0.0, 3, 53, 0, 0.0, 0.0, 0, 1, -1);
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "strength 0 writes no tiles");
    check_u64(sim.gen_rand.draw_count, 2, "strength 0 still draws velocity");
    tr_world_free(&w);
}

static void test_edge_clamp_keeps_x0(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 8, 8, 17);
    fill(&w, 0, 1, 5);
    run_early(&sim, 0, 0, 40.0, 2, 53, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 0, 0), 0, "x0 clamp leaves column 0 type");
    check_i32((int32_t)twall(&w, 0, 0), 5, "x0 clamp leaves column 0 wall");
    check(is_active(&w, 0, 0), "x0 clamp leaves column 0 active");
    tr_world_free(&w);
}

static void test_mountinater_pins(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char hash[17];

    setup(&sim, &w, 64, 64, 42);
    fill(&w, 1, 0, 0);
    tr_worldgen_mountinater(&sim, 32, 40);
    tr_world_hash(&w, hash);
    check_hash(hash, "49c6ac1fa857fd95", "mountinater 64x64 seed 42 pin");
    check_u64(sim.gen_rand.draw_count, 172, "mountinater 64 classic draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0xb6c324c5dfd15108ull,
              "mountinater 64 classic state pin");
    check_u64(sim.gen_rand.digest, 0x062ea1e807e8f66eull,
              "mountinater 64 classic transcript pin");
    check_u64(sim.main_rand.draw_count, 0, "mountinater genRand only");
    tr_world_free(&w);

    setup(&sim, &w, 64, 64, 42);
    sim.identity.remix = true;
    fill(&w, 1, 0, 0);
    tr_worldgen_mountinater(&sim, 32, 40);
    tr_world_hash(&w, hash);
    check_hash(hash, "87b0b787e3908acc", "mountinater remix 64x64 pin");
    check_u64(sim.gen_rand.draw_count, 256, "mountinater remix draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0x055bd2993b3cca03ull,
              "mountinater remix state pin");
    check_u64(sim.gen_rand.digest, 0x00120ba1426dcb0bull,
              "mountinater remix transcript pin");
    tr_world_free(&w);

    setup(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 0, 3);
    set_tile(&w, 40, 40, 1, 1, 3);
    tr_worldgen_mountinater(&sim, 40, 50);
    tr_world_hash(&w, hash);
    check_hash(hash, "38a58a75cac95a6d", "mountinater 80x80 seed 12345 pin");
    check_u64(sim.gen_rand.draw_count, 168, "mountinater 80 draws pin");
    check_u64(tr_rng_state_digest(&sim.gen_rand), 0x274324acf5e7195eull,
              "mountinater 80 state pin");
    check_u64(sim.gen_rand.digest, 0x5451e51a0fd52a6bull,
              "mountinater 80 transcript pin");
    check(is_active(&w, 40, 40) && ttype(&w, 40, 40) == 1,
          "Mountinater does not overwrite active");
    check_i32((int32_t)twall(&w, 40, 40), 3, "active wall kept");
    tr_world_free(&w);
}

static void test_f64_bound_casts(void)
{
    check_i32(tr_f64_to_i32(8.9 - 4.0 * 0.5), 6, "bound trunc toward zero");
    check_i32(tr_f64_to_i32(-1.9), -1, "neg trunc toward zero");
}

static void test_full_fail_closed_atomicity(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t live;
    tr_world_t probe;
    uint16_t *own_type;
    uint16_t *own_wall;
    tr_liquid_t *own_liq;
    uint8_t *own_vis;
    tr_tile_state_t *own_state;
    char before[17];
    char after[17];
    uint64_t draws;
    uint64_t state;
    uint64_t digest;
    uint64_t main_draws;
    uint64_t main_state;

    check_i32(tr_worldgen_tile_runner(NULL, 8, 8, 8.0, 4, 0, true, 0.0, 0.0,
                                      false, true, -1),
              TR_WG_ERR_INVAL, "full null sim");

    setup(&sim, &live, 16, 16, 9);
    fill(&live, 1, 1, 11);
    live.liquid[tid(&live, 8, 8)].amount = 40;
    own_type = live.tile_type;
    own_wall = live.wall_type;
    own_liq = live.liquid;
    own_vis = live.visibility;
    own_state = live.state;
    tr_world_hash(&live, before);
    draws = sim.gen_rand.draw_count;
    state = tr_rng_state_digest(&sim.gen_rand);
    digest = sim.gen_rand.digest;
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    sim.world = NULL;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, 0, 1, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "full null world");
    sim.world = &live;
    tr_world_hash(&live, after);
    check(memcmp(before, after, 16) == 0, "full null world no writes");
    check_u64(sim.gen_rand.draw_count, draws, "full null world no RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state,
              "full null world RNG state");
    check_u64(sim.gen_rand.digest, digest, "full null world transcript");
    check_u64(sim.main_rand.draw_count, main_draws, "full null world main draws");
    check_u64(tr_rng_state_digest(&sim.main_rand), main_state,
              "full null world main state");
    check(live.tile_type == own_type && live.wall_type == own_wall
              && live.liquid == own_liq && live.visibility == own_vis
              && live.state == own_state,
          "null world keeps live pointers");
    tr_world_free(&live);

    setup(&sim, &live, 16, 16, 9);
    fill(&live, 1, 1, 11);
    own_type = live.tile_type;
    own_wall = live.wall_type;
    own_liq = live.liquid;
    own_vis = live.visibility;
    own_state = live.state;
    tr_world_hash(&live, before);
    draws = sim.gen_rand.draw_count;
    state = tr_rng_state_digest(&sim.gen_rand);
    digest = sim.gen_rand.digest;
    probe = live;
    probe.tile_type = NULL;
    sim.world = &probe;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, -1, 0, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "full null tile_type");
    sim.world = &live;
    tr_world_hash(&live, after);
    check(memcmp(before, after, 16) == 0, "null tile_type no writes");
    check_u64(sim.gen_rand.draw_count, draws, "null tile_type no RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state,
              "null tile_type RNG state");
    check_u64(sim.gen_rand.digest, digest, "null tile_type transcript");
    check(live.tile_type == own_type && live.wall_type == own_wall
              && live.liquid == own_liq && live.visibility == own_vis
              && live.state == own_state,
          "probe null type does not steal live pointers");
    tr_world_free(&live);

    setup(&sim, &live, 16, 16, 9);
    fill(&live, 1, 1, 11);
    own_type = live.tile_type;
    own_wall = live.wall_type;
    own_liq = live.liquid;
    own_vis = live.visibility;
    own_state = live.state;
    tr_world_hash(&live, before);
    draws = sim.gen_rand.draw_count;
    state = tr_rng_state_digest(&sim.gen_rand);
    probe = live;
    probe.visibility = NULL;
    sim.world = &probe;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, 368, 0, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "full null visibility");
    sim.world = &live;
    tr_world_hash(&live, after);
    check(memcmp(before, after, 16) == 0, "null visibility no writes");
    check_u64(sim.gen_rand.draw_count, draws, "null visibility no RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state,
              "null visibility RNG state");
    check(live.tile_type == own_type && live.wall_type == own_wall
              && live.liquid == own_liq && live.visibility == own_vis
              && live.state == own_state,
          "probe null vis does not steal live pointers");
    tr_world_free(&live);

    memset(&sim, 0, sizeof(sim));
    memset(&probe, 0, sizeof(probe));
    probe.width = 16;
    probe.height = 16;
    sim.world = &probe;
    draws = sim.gen_rand.draw_count;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, 59, 0, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "full arrays missing");
    check_u64(sim.gen_rand.draw_count, draws, "full arrays missing no RNG");

    memset(&sim, 0, sizeof(sim));
    memset(&probe, 0, sizeof(probe));
    sim.world = &probe;
    check_i32(run_full(&sim, 0, 0, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "full zero dims");
}

static void test_full_legal_border_not_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 8, 8, 17);
    fill(&w, 0, 1, 5);
    check_i32(run_full(&sim, 0, 0, 40.0, 2, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "origin 0,0 legal");
    check_i32((int32_t)ttype(&w, 0, 0), 0, "column 0 type kept");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 3);
    fill(&w, 0, 1, 0);
    check_i32(run_full(&sim, -8, -8, 4.0, 2, 0, 0, 0.0, 0.0, 0, 1, -1), 0,
              "negative origin legal");
    check_i32(run_full(&sim, 80, 80, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1), 0,
              "far origin legal");
    tr_world_free(&w);
}

static void test_b01_mudwall_skips_prelude(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;

    setup_calls(&sim, &w, 16, 16, 5);
    sim.mud_wall = true;
    sim.identity.drunk = true;
    sim.identity.remix = true;
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    check_i32(run_full(&sim, 8, 8, 3.0, 0, 59, 0, 0.0, 0.0, 0, 1, -1), 0,
              "mudWall full runs");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_DRUNK_STR), 0, "B01 no drunk str");
    check_i32(count_site(n, SITE_TR_DRUNK_STEPS), 0, "B01 no drunk steps");
    check_i32(count_site(n, SITE_TR_REMIX_STR), 0, "B01 no remix str");
    check_i32(count_site(n, SITE_TR_GETGOOD_STR), 0, "B01 no getGood str");
    check_i32(count_site(n, SITE_TR_GETGOOD_STEPS), 0, "B01 no getGood steps");
    check_i32(count_site(n, SITE_TR_VEL_X), 1, "B01 still vel x");
    check_i32(count_site(n, SITE_TR_VEL_Y), 1, "B01 still vel y");
    check_i32(count_site(n, SITE_TR_LAVA), 1, "B01 still lava draw");
    check_u64(sim.gen_rand.draw_count, 3, "mudWall getGood steps0: vel+lava");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 5);
    sim.mud_wall = true;
    fill(&w, 0, 1, 4);
    check_i32(run_early(&sim, 8, 8, 8.0, 4, 0, 1, 0.0, 0.0, 0, 1, -1), -1,
              "early mudWall still fail closed");
    tr_world_free(&w);
}

static void test_b04_type57_skips_getgood_jitter(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;

    setup_calls(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    check_i32(run_full(&sim, 8, 8, 3.0, 0, 57, 0, 0.0, 0.0, 0, 1, -1), 0,
              "type 57 full runs");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_GETGOOD_STR), 0, "B04 type57 no str jitter");
    check_i32(count_site(n, SITE_TR_GETGOOD_STEPS), 0,
              "B04 type57 no steps jitter");
    check_i32(count_site(n, SITE_TR_LAVA), 1, "B04 type57 still lava");
    check_u64(sim.gen_rand.draw_count, 3, "type57 getGood steps0: vel+lava");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_full(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_GETGOOD_STR), 1, "B04 type0 str jitter");
    check_i32(count_site(n, SITE_TR_GETGOOD_STEPS), 1, "B04 type0 steps jitter");
    check_i32(count_site(n, SITE_TR_LAVA), 1, "B04 type0 lava");
    tr_world_free(&w);
}

static void test_b09_lava_stored_and_b14_beach(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t seed;
    int found_lava = 0;
    int found_water = 0;
    size_t n;

    for (seed = 0; seed < 800 && (!found_lava || !found_water); seed++) {
        int lava_draw;
        setup_calls(&sim, &w, 1000, 40, seed);
        sim.mud_wall = true;
        sim.identity.for_the_worthy = true;
        sim.water_line = 30;
        sim.lava_line = 38;
        fill(&w, 1, 1, 7);
        set_tile(&w, 500, 10, 1, 1, 7);
        w.state[tid(&w, 500, 10)].bits |= TR_STATE_HALF_BLOCK;
        w.state[tid(&w, 500, 10)].bits |= (3u << TR_STATE_SLOPE_SHIFT);
        w.state[tid(&w, 500, 10)].frame_x = 18;
        run_full(&sim, 500, 10, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
        n = (size_t)sim.gen_rand.call_count;
        check_i32(count_site(n, SITE_TR_LAVA), 1, "B09 lava site");
        lava_draw = 0;
        if (has_site_result(n, SITE_TR_LAVA, 0))
            lava_draw = 1;
        if (!is_active(&w, 500, 10) && lamount(&w, 500, 10) == 255) {
            if (lava_draw) {
                check_i32((int32_t)ltype(&w, 500, 10), 1,
                          "B09 interior getGood lava true");
                found_lava = 1;
            } else {
                check_i32((int32_t)ltype(&w, 500, 10), 0,
                          "B09 interior getGood lava false");
                found_water = 1;
            }
        }
        check_i32((int32_t)twall(&w, 500, 10), 7, "type -2 keeps wall");
        check_i32((int32_t)ttype(&w, 500, 10), 1, "type -2 keeps type");
        check(half_of(&w, 500, 10), "type -2 keeps half block");
        check_i32((int32_t)slope_of(&w, 500, 10), 3, "type -2 keeps slope");
        check_i32((int32_t)w.state[tid(&w, 500, 10)].frame_x, 18,
                  "type -2 keeps frame");
        tr_world_free(&w);
    }
    check(found_lava, "B09 found lava true seed");
    check(found_water, "B09 found lava false seed");

    setup_calls(&sim, &w, 1000, 40, 1);
    sim.mud_wall = true;
    sim.identity.for_the_worthy = true;
    sim.water_line = 30;
    sim.lava_line = 38;
    fill(&w, 1, 1, 7);
    run_full(&sim, 10, 10, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check(!is_active(&w, 10, 10), "B14 beach carve");
    check_i32((int32_t)lamount(&w, 10, 10), 255, "B14 beach liquid");
    check_i32((int32_t)ltype(&w, 10, 10), 0, "B14 beach clears lava flag");
    tr_world_free(&w);
}

static void test_b11_drunk_jump(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t seed;
    int found_jump = 0;
    int found_stay = 0;
    size_t n;

    for (seed = 0; seed < 4000 && (!found_jump || !found_stay); seed++) {
        setup_calls(&sim, &w, 16, 16, seed);
        sim.mud_wall = true;
        sim.identity.drunk = true;
        fill(&w, 1, 1, 0);
        run_full(&sim, 8, 8, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1);
        n = (size_t)sim.gen_rand.call_count;
        check(count_site(n, SITE_TR_DRUNK_MOVE) > 0, "B11 move site");
        if (has_site_result(n, SITE_TR_DRUNK_MOVE, 0)) {
            check(count_site(n, SITE_TR_DRUNK_MOVE_X) > 0, "B11 jump x");
            check(count_site(n, SITE_TR_DRUNK_MOVE_Y) > 0, "B11 jump y");
            found_jump = 1;
        } else if (count_site(n, SITE_TR_DRUNK_MOVE) > 0) {
            check_i32(count_site(n, SITE_TR_DRUNK_MOVE_X), 0, "B11 no jump x");
            check_i32(count_site(n, SITE_TR_DRUNK_MOVE_Y), 0, "B11 no jump y");
            found_stay = 1;
        }
        check(count_site(n, SITE_TR_DRUNK_VEL_X) > 0, "B37 drunk vel x");
        check(count_site(n, SITE_TR_EXTRA_DRUNK) > 0, "B35 drunk extra draw");
        tr_world_free(&w);
    }
    check(found_jump, "B11 found jump");
    check(found_stay, "B11 found no jump");
}

static void test_b12_type59_y_negative(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup_calls(&sim, &w, 16, 16, 11);
    fill(&w, 1, 1, 0);
    check_i32(run_full(&sim, 8, -4, 8.0, 5, 59, 0, 0.0, 0.0, 0, 1, 1), 0,
              "B12 ran");
    check_u64(sim.gen_rand.draw_count, 4, "B12 one step vel only");
    check_i32(count_site((size_t)sim.gen_rand.call_count, SITE_TR_MANHATTAN), 0,
              "B12 no manhattan after abort");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 11);
    fill(&w, 1, 1, 0);
    run_full(&sim, 8, 8, 8.0, 5, 59, 0, 0.0, 0.0, 0, 1, 1);
    check(sim.gen_rand.draw_count > 4, "in-world type59 walks steps");
    tr_world_free(&w);
}

static void test_b15_drunk_hellstone_skip(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;

    setup_calls(&sim, &w, 24, 400, 21);
    sim.mud_wall = true;
    sim.identity.drunk = true;
    fill(&w, 1, 1, 0);
    set_tile(&w, 12, 20, 0, 1, 0);
    run_full(&sim, 12, 20, 6.0, 1, 57, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_MANHATTAN), 0, "B15 shallow skip manhattan");
    check_i32((int32_t)ttype(&w, 12, 20), 0, "B15 shallow type kept");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 400, 21);
    sim.mud_wall = true;
    sim.identity.drunk = true;
    fill(&w, 1, 1, 0);
    set_tile(&w, 12, 350, 0, 1, 0);
    run_full(&sim, 12, 350, 6.0, 1, 57, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MANHATTAN) > 0, "B15 deep draws manhattan");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 400, 21);
    fill(&w, 1, 1, 0);
    set_tile(&w, 12, 20, 0, 1, 0);
    run_full(&sim, 12, 20, 6.0, 1, 57, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MANHATTAN) > 0,
          "classic type57 still draws manhattan");
    tr_world_free(&w);
}

static void test_b18_b19_mud_walls(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    sim.lava_line = 200;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 40, 0, 1, 0);
    check_i32(run_full(&sim, 8, 40, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1), 0,
              "mudWall high cell");
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MUD_Y) > 0, "B18 Next(3)");
    check(count_site(n, SITE_TR_MUD_MANHATTAN) > 0, "B18 mud manhattan");
    check(count_site(n, SITE_TR_MUD_LAVA) > 0, "B19 lavaLine offset");
    check_i32((int32_t)twall(&w, 8, 40), 64, "B19 high wall 64");
    check(count_site(n, SITE_WF_FRAME_NUMBER) > 0, "PlaceWall frames wall 64");
    check_u64(sim.main_rand.draw_count, 0, "mudWall genRand only");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    sim.lava_line = 200;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 180, 0, 1, 0);
    run_full(&sim, 8, 180, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    check_i32((int32_t)twall(&w, 8, 180), 15, "B19 deep wall 15");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    sim.lava_line = 200;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 180, 0, 1, 0);
    w.wall_type[tid(&w, 8, 179)] = 64;
    run_full(&sim, 8, 180, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    check_i32((int32_t)twall(&w, 8, 180), 0, "B19 neighbor 64 blocks 15");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    sim.lava_line = 200;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 40, 0, 1, 0);
    w.wall_type[tid(&w, 8, 39)] = 15;
    run_full(&sim, 8, 40, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    check_i32((int32_t)twall(&w, 8, 40), 0, "B19 neighbor 15 blocks 64");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 40, 0, 1, 0);
    w.wall_type[tid(&w, 8, 39)] = 2;
    run_full(&sim, 8, 40, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_MUD_Y), 0, "B18 above wall 2 skips Next(3)");
    check_i32(count_site(n, SITE_TR_MUD_MANHATTAN), 0,
              "B18 above wall 2 skips mud manhattan");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 50.0;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 40, 0, 1, 0);
    run_full(&sim, 8, 40, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_MUD_Y), 0, "B18 l<=surface skips Next(3)");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 200, 0, 1, 0);
    run_full(&sim, 8, 200, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MUD_Y) > 0, "B18 y-bound still Next(3)");
    check_i32(count_site(n, SITE_TR_MUD_MANHATTAN), 0,
              "B18 y-bound fail skips mud manhattan");
    check_i32(count_site(n, SITE_TR_MUD_LAVA), 0, "B18 fail skips lava Next");
    tr_world_free(&w);
}

static void test_b20_type_neg_carve(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, 24, 24, 4);
    fill(&w, 1, 1, 9);
    set_tile(&w, 12, 12, 53, 1, 9);
    w.state[tid(&w, 12, 12)].bits |= TR_STATE_HALF_BLOCK;
    run_full(&sim, 12, 12, 6.0, 1, -1, 1, 0.0, 0.0, 0, 1, -1);
    check(is_active(&w, 12, 12), "B20 sand skip keeps active");
    check_i32((int32_t)ttype(&w, 12, 12), 53, "B20 sand type kept");
    check_i32((int32_t)twall(&w, 12, 12), 9, "B20 sand wall kept");
    check(half_of(&w, 12, 12), "B20 sand half kept");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    fill(&w, 1, 1, 9);
    set_tile(&w, 12, 12, 1, 1, 9);
    w.liquid[tid(&w, 12, 12)].amount = 40;
    w.state[tid(&w, 12, 12)].bits |= TR_STATE_HALF_BLOCK;
    w.state[tid(&w, 12, 12)].bits |= (2u << TR_STATE_SLOPE_SHIFT);
    run_full(&sim, 12, 12, 6.0, 1, -1, 1, 0.0, 0.0, 0, 1, -1);
    check(!is_active(&w, 12, 12), "B20 type -1 clears active");
    check_i32((int32_t)ttype(&w, 12, 12), 1, "B20 type -1 keeps tile type");
    check_i32((int32_t)twall(&w, 12, 12), 9, "B20 type -1 keeps wall");
    check_i32((int32_t)lamount(&w, 12, 12), 40, "B20 type -1 keeps liquid");
    check(half_of(&w, 12, 12), "B20 type -1 keeps half");
    check_i32((int32_t)slope_of(&w, 12, 12), 2, "B20 type -1 keeps slope");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 1, 9);
    set_tile(&w, 12, 12, 1, 1, 9);
    run_full(&sim, 12, 12, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check(!is_active(&w, 12, 12), "B20 mid-band inactive");
    check_i32((int32_t)lamount(&w, 12, 12), 0, "B20 mid-band no liquid");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 0, 9);
    set_tile(&w, 12, 20, 1, 0, 9);
    run_full(&sim, 12, 20, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)lamount(&w, 12, 20), 0, "B20 inactive skips liquid");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 1, 9);
    set_tile(&w, 12, 20, 1, 1, 9);
    run_full(&sim, 12, 20, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)lamount(&w, 12, 20), 255, "B20 below lavaLine liquid");
    check_i32((int32_t)ltype(&w, 12, 20), 1, "B20 non-remix forces lava");
    tr_world_free(&w);

    setup(&sim, &w, 900, 80, 4);
    sim.identity.remix = true;
    sim.main_world_surface = 20.0;
    sim.main_rock_layer = 30.0;
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 1, 9);
    set_tile(&w, 450, 60, 1, 1, 9);
    run_full(&sim, 450, 60, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ltype(&w, 450, 60), 1, "B20 remix inland forces lava");
    tr_world_free(&w);

    setup(&sim, &w, 900, 80, 4);
    sim.identity.remix = true;
    sim.main_world_surface = 20.0;
    sim.main_rock_layer = 30.0;
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 1, 9);
    set_tile(&w, 10, 60, 1, 1, 9);
    run_full(&sim, 10, 60, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)lamount(&w, 10, 60), 255, "B20 remix ocean liquid");
    check_i32((int32_t)ltype(&w, 10, 60), 0,
              "B20 remix oceanDepths blocks forced lava");
    tr_world_free(&w);
}

static void test_b21_b22_marble_granite_walls(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    uint64_t with_frame;
    uint64_t skip_frame;

    setup_calls(&sim, &w, 16, 16, 12);
    fill(&w, 1, 1, 4);
    set_tile(&w, 8, 8, 0, 1, 0);
    check_i32(run_full(&sim, 8, 8, 6.0, 1, 368, 0, 0.0, 0.0, 0, 1, 1), 0,
              "type 368 ran");
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MARBLE) > 0, "B21 type 368 manhattan 0.3");
    check_i32(count_site(n, SITE_TR_GRANITE), 0, "B21 not type 367 site");
    check_i32((int32_t)twall(&w, 8, 8), 180, "B21 PlaceWall 180");
    check(count_site(n, SITE_WF_FRAME_NUMBER) > 0, "B21 nested wall frame RNG");
    with_frame = sim.gen_rand.draw_count;
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 12);
    sim.generating_world = true;
    sim.skip_framing_during_gen = true;
    fill(&w, 1, 1, 4);
    set_tile(&w, 8, 8, 0, 1, 0);
    run_full(&sim, 8, 8, 6.0, 1, 368, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32((int32_t)twall(&w, 8, 8), 180, "skip framing still writes 180");
    check_i32(count_site(n, SITE_WF_FRAME_NUMBER), 0, "skip framing no 5710");
    skip_frame = sim.gen_rand.draw_count;
    check(with_frame > skip_frame, "framing RNG is extra draws");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 12);
    fill(&w, 1, 1, 4);
    set_tile(&w, 8, 8, 0, 1, 5);
    run_full(&sim, 8, 8, 6.0, 1, 368, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32((int32_t)twall(&w, 8, 8), 5, "occupied wall not replaced");
    check_i32(count_site(n, SITE_WF_FRAME_NUMBER), 0, "occupied wall no frame");
    check(count_site(n, SITE_TR_MARBLE) > 0, "occupied still draws 0.3");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 12);
    fill(&w, 1, 1, 4);
    set_tile(&w, 8, 8, 0, 1, 0);
    run_full(&sim, 8, 8, 6.0, 1, 367, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_GRANITE) > 0, "B22 type 367 manhattan 0.3");
    check_i32(count_site(n, SITE_TR_MARBLE), 0, "B22 not type 368 site");
    check_i32((int32_t)twall(&w, 8, 8), 178, "B22 PlaceWall 178");
    tr_world_free(&w);
}

static void test_b24_b26_b28_b29_b30_flag3(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 0, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 63, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 0, "B24 stone runner keeps dirt");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 1, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 63, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 63, "B24 stone runner writes stone");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 226, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 226, "B25 uncleared 226");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    sim.underground_desert_location.x = 10;
    sim.underground_desert_location.y = 10;
    sim.underground_desert_location.width = 5;
    sim.underground_desert_location.height = 5;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "B26 desert sand+mud blocked");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 40, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 53, "B26 type 40 sand blocked");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 53, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 59, "B26 below-surface sand to mud");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 396, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 7, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 7, "B28 ore replaces 396");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 1, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_STONE59) > 0, "B29 Next(-50,50)");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 200, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 100, 1, 1, 0);
    run_full(&sim, 12, 100, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_STONE59) > 0, "B29 deep still draws");
    check_i32((int32_t)ttype(&w, 12, 100), 59, "B29 deep stone becomes mud");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 367, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 367, "B30 granite blocked for 59");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 368, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ttype(&w, 12, 12), 368, "B30 marble blocked for 59");
    tr_world_free(&w);
}

static void test_b33_b34_b40_b41_type59(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t y;
    int32_t mud_low;
    int32_t mud_high;
    size_t n;

    setup(&sim, &w, 20, 20, 2);
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    run_full(&sim, 10, 10, 4.0, 1, 59, 0, 0.0, 0.0, 1, 1, -1);
    check_i32((int32_t)twall(&w, 10, 10), 0, "B33 type 59 noYChange no wall 2");
    tr_world_free(&w);

    setup(&sim, &w, 20, 20, 2);
    sim.main_world_surface = 5.0;
    sim.water_line = 8;
    fill(&w, 0, 1, 0);
    set_tile(&w, 10, 10, 0, 1, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags = 1;
    run_full(&sim, 10, 10, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)lamount(&w, 10, 10), 0, "B34 liquid cleared");
    check_i32((int32_t)ltype(&w, 10, 10), 0, "B34 lava false");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 2);
    fill(&w, 1, 1, 0);
    run_full(&sim, 8, 8, 2.0, 1, 0, 0, 0.0, 0.0, 1, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 0, "B40 noYChange no vel2y");
    check_i32(count_site(n, SITE_TR_VEL2_X), 1, "B40 still vel2x");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 500, 6);
    sim.main_rock_layer = 30.0;
    fill(&w, 0, 1, 0);
    run_full(&sim, 12, 40, 4.0, 8, 59, 0, 0.0001, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_VEL2_Y) > 0, "B41 still B39 vel2y");
    mud_low = 0;
    mud_high = 0;
    for (y = 1; y < 500; y++) {
        if (ttype(&w, 12, y) == 59) {
            if (y < 40)
                mud_low++;
            if (y > 40)
                mud_high++;
        }
    }
    check(mud_high > mud_low, "B41 rock force walks down");
    tr_world_free(&w);

    setup(&sim, &w, 24, 500, 6);
    sim.main_rock_layer = 30.0;
    fill(&w, 0, 1, 0);
    run_full(&sim, 12, 400, 4.0, 8, 59, 0, 0.0001, 0.0, 0, 1, -1);
    mud_low = 0;
    mud_high = 0;
    for (y = 1; y < 500; y++) {
        if (ttype(&w, 12, y) == 59) {
            if (y < 400)
                mud_low++;
            if (y > 400)
                mud_high++;
        }
    }
    check(mud_low > mud_high, "B41 hell force walks up");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 2);
    fill(&w, 1, 1, 0);
    run_full(&sim, 8, 8, 2.0, 1, 59, 0, 0.0, 0.0, 1, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 0, "type59 noYChange skips B39");
    tr_world_free(&w);
}

static void test_b35_extra_walk_rungs(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    static const double k_str[] = {
        50.0, 51.0, 101.0, 151.0, 201.0, 251.0, 301.0,
        401.0, 501.0, 601.0, 701.0, 801.0, 901.0
    };
    static const int32_t k_rungs[] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12
    };
    size_t i;
    int32_t seed;
    int found_skip = 0;
    int found_run = 0;

    for (i = 0; i < sizeof(k_str) / sizeof(k_str[0]); i++) {
        setup_calls(&sim, &w, 16, 16, 3);
        fill(&w, 1, 1, 0);
        run_full(&sim, 8, 8, k_str[i], 1, 0, 0, 0.0, 0.0, 0, 1, 1);
        n = (size_t)sim.gen_rand.call_count;
        check_i32(count_site(n, SITE_TR_EXTRA_Y), k_rungs[i], "B35 extra Y");
        check_i32(count_site(n, SITE_TR_EXTRA_X), k_rungs[i], "B35 extra X");
        check_u64(sim.gen_rand.draw_count, (uint64_t)(4 + 2 * k_rungs[i]),
                  "B35 draw count");
        tr_world_free(&w);
    }

    for (seed = 0; seed < 400 && (!found_skip || !found_run); seed++) {
        setup_calls(&sim, &w, 16, 16, seed);
        sim.mud_wall = true;
        sim.identity.drunk = true;
        fill(&w, 1, 1, 0);
        run_full(&sim, 8, 8, 51.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1);
        n = (size_t)sim.gen_rand.call_count;
        check(count_site(n, SITE_TR_EXTRA_DRUNK) > 0, "B35 drunk Next(3)");
        if (has_site_result(n, SITE_TR_EXTRA_DRUNK, 0)) {
            check_i32(count_site(n, SITE_TR_EXTRA_Y), 0, "B35 skip extra Y");
            found_skip = 1;
        } else if (count_site(n, SITE_TR_EXTRA_DRUNK) > 0) {
            check(count_site(n, SITE_TR_EXTRA_Y) > 0, "B35 run extra Y");
            found_run = 1;
        }
        tr_world_free(&w);
    }
    check(found_skip, "B35 found extra skip");
    check(found_run, "B35 found extra run");
}

static void test_determinism_repeated(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    char ha[17];
    char hb[17];
    int32_t types[] = {0, 53, -1, -2, 59, 57, 367, 368, 7, 40};
    size_t i;

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++) {
        setup(&a, &wa, 32, 32, 12345);
        setup(&b, &wb, 32, 32, 12345);
        a.mud_wall = types[i] == 59;
        b.mud_wall = types[i] == 59;
        a.identity.for_the_worthy = true;
        b.identity.for_the_worthy = true;
        fill(&wa, 1, 1, 0);
        fill(&wb, 1, 1, 0);
        run_full(&a, 16, 16, 8.0, 3, types[i], types[i] == 0, 0.0, 0.0, 0, 1,
                 -1);
        run_full(&b, 16, 16, 8.0, 3, types[i], types[i] == 0, 0.0, 0.0, 0, 1,
                 -1);
        tr_world_hash(&wa, ha);
        tr_world_hash(&wb, hb);
        check(memcmp(ha, hb, 16) == 0, "repeated tile hash");
        check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count,
                  "repeated draws");
        check_u64(tr_rng_state_digest(&a.gen_rand),
                  tr_rng_state_digest(&b.gen_rand), "repeated state");
        check_u64(a.gen_rand.digest, b.gen_rand.digest, "repeated transcript");
        check_u64(a.main_rand.draw_count, 0, "main unused");
        tr_world_free(&wa);
        tr_world_free(&wb);
    }
}

static void test_all_named_rng_sites_covered(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    int32_t seed;
    int saw_jump = 0;
    int saw_extra_skip = 0;

    setup_calls(&sim, &w, 16, 16, 5);
    sim.identity.drunk = true;
    fill(&w, 0, 1, 0);
    run_full(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_DRUNK_STR) > 0, "site 800");
    check(count_site(n, SITE_TR_DRUNK_STEPS) > 0, "site 801");
    check(count_site(n, SITE_TR_VEL_X) > 0, "site 805");
    check(count_site(n, SITE_TR_VEL_Y) > 0, "site 806");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 5);
    sim.identity.remix = true;
    fill(&w, 0, 1, 0);
    run_full(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_REMIX_STR) > 0, "site 802");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 5);
    sim.identity.for_the_worthy = true;
    fill(&w, 0, 1, 0);
    run_full(&sim, 8, 8, 3.0, 0, 0, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_GETGOOD_STR) > 0, "site 803");
    check(count_site(n, SITE_TR_GETGOOD_STEPS) > 0, "site 804");
    check(count_site(n, SITE_TR_LAVA) > 0, "site 807");
    tr_world_free(&w);

    for (seed = 0; seed < 4000 && !saw_jump; seed++) {
        setup_calls(&sim, &w, 16, 16, seed);
        sim.identity.drunk = true;
        fill(&w, 1, 1, 0);
        run_full(&sim, 8, 8, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1);
        n = (size_t)sim.gen_rand.call_count;
        if (count_site(n, SITE_TR_DRUNK_MOVE_X) > 0)
            saw_jump = 1;
        tr_world_free(&w);
    }
    check(saw_jump, "site 809/810");

    setup_calls(&sim, &w, 16, 16, 21);
    fill(&w, 0, 1, 0);
    run_full(&sim, 8, 8, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MANHATTAN) > 0, "site 811");
    check(count_site(n, SITE_TR_VEL2_X) > 0, "site 821");
    check(count_site(n, SITE_TR_VEL2_Y) > 0, "site 823");
    tr_world_free(&w);

    setup_calls(&sim, &w, 20, 400, 8);
    sim.mud_wall = true;
    sim.main_world_surface = 10.0;
    sim.lava_line = 200;
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 40, 0, 1, 0);
    run_full(&sim, 8, 40, 8.0, 1, 59, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MUD_Y) > 0, "site 812");
    check(count_site(n, SITE_TR_MUD_MANHATTAN) > 0, "site 813");
    check(count_site(n, SITE_TR_MUD_LAVA) > 0, "site 814");
    check(count_site(n, SITE_WF_FRAME_NUMBER) > 0, "nested wall frame 5710");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 12);
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 8, 0, 1, 0);
    run_full(&sim, 8, 8, 6.0, 1, 368, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_MARBLE) > 0, "site 815");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 12);
    fill(&w, 1, 1, 0);
    set_tile(&w, 8, 8, 0, 1, 0);
    run_full(&sim, 8, 8, 6.0, 1, 367, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_GRANITE) > 0, "site 816");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 24, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 0);
    set_tile(&w, 12, 12, 1, 1, 0);
    run_full(&sim, 12, 12, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_STONE59) > 0, "site 817");
    tr_world_free(&w);

    setup_calls(&sim, &w, 16, 16, 3);
    fill(&w, 1, 1, 0);
    run_full(&sim, 8, 8, 51.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1);
    n = (size_t)sim.gen_rand.call_count;
    check(count_site(n, SITE_TR_EXTRA_Y) > 0, "site 819");
    check(count_site(n, SITE_TR_EXTRA_X) > 0, "site 820");
    tr_world_free(&w);

    for (seed = 0; seed < 400 && !saw_extra_skip; seed++) {
        setup_calls(&sim, &w, 16, 16, seed);
        sim.identity.drunk = true;
        fill(&w, 1, 1, 0);
        run_full(&sim, 8, 8, 51.0, 1, 0, 0, 0.0, 0.0, 0, 1, 1);
        n = (size_t)sim.gen_rand.call_count;
        if (count_site(n, SITE_TR_EXTRA_DRUNK) > 0)
            saw_extra_skip = 1;
        if (count_site(n, SITE_TR_DRUNK_VEL_X) > 0)
            saw_extra_skip = 1;
        tr_world_free(&w);
    }
    check(saw_extra_skip, "site 818/822");
}

static void test_positive_type_boundary(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t draws;
    uint64_t state;
    uint64_t digest;
    uint64_t main_draws;

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 0, 1, 4);
    check_i32(run_full(&sim, 8, 8, 4.0, 1, TR_TILE_ID_COUNT - 1, 0, 0.0, 0.0, 0,
                       1, -1),
              TR_WG_OK, "type Count-1 runs");
    check_i32((int32_t)ttype(&w, 8, 8), TR_TILE_ID_COUNT - 1,
              "type Count-1 written");
    check(sim.gen_rand.draw_count > 0, "type Count-1 draws RNG");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 0, 1, 4);
    draws = sim.gen_rand.draw_count;
    state = tr_rng_state_digest(&sim.gen_rand);
    digest = sim.gen_rand.digest;
    main_draws = sim.main_rand.draw_count;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, TR_TILE_ID_COUNT, 1, 1.0, 1.0, 1, 1,
                       -1),
              TR_WG_ERR_INVAL, "type Count INVAL");
    check_i32((int32_t)ttype(&w, 8, 8), 0, "type Count no write");
    check_u64(sim.gen_rand.draw_count, draws, "type Count no gen RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state, "type Count gen state");
    check_u64(sim.gen_rand.digest, digest, "type Count gen digest");
    check_u64(sim.main_rand.draw_count, main_draws, "type Count no main RNG");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 0, 1, 4);
    check_i32(run_full(&sim, 8, 8, 8.0, 4, TR_TILE_ID_COUNT + 1, 1, 0.0, 0.0, 0,
                       1, -1),
              TR_WG_ERR_INVAL, "type Count+1 INVAL");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 0, 1, 4);
    check_i32(run_full(&sim, 8, 8, 8.0, 4, INT32_MAX, 1, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "type INT32_MAX INVAL");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 1, 1, 4);
    check_i32(run_full(&sim, 8, 8, 4.0, 1, -1, 0, 0.0, 0.0, 0, 1, -1), 0,
              "type -1 carve stays valid");
    check(!is_active(&w, 8, 8), "type -1 carves origin");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 1, 1, 4);
    check_i32(run_full(&sim, 8, 8, 4.0, 1, INT32_MIN, 0, 0.0, 0.0, 0, 1, -1), 0,
              "type INT32_MIN carve stays valid");
    check(!is_active(&w, 8, 8), "type INT32_MIN carves origin");
    tr_world_free(&w);

    setup(&sim, &w, 16, 16, 9);
    fill(&w, 0, 1, 4);
    check_i32(run_full(&sim, 8, 8, 4.0, 1, 0, 0, 0.0, 0.0, 0, 1,
                       TR_TILE_ID_COUNT),
              0, "ignore Count is not range-checked");
    check_i32((int32_t)ttype(&w, 8, 8), 0, "ignore Count still writes type 0");
    tr_world_free(&w);
}

static void test_invalid_positive_type_atomicity(void)
{
    static const int32_t k_bad[] = {TR_TILE_ID_COUNT, TR_TILE_ID_COUNT + 1,
                                    INT32_MAX};
    size_t n;
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[SNAP_REC];
    uint64_t gen_draws;
    uint64_t gen_state;
    uint64_t gen_digest;
    uint64_t main_draws;
    uint64_t main_state;
    uint64_t main_digest;

    for (n = 0; n < sizeof(k_bad) / sizeof(k_bad[0]); n++) {
        setup(&sim, &w, SNAP_W, SNAP_H, 11);
        paint_distinct(&w);
        encode_all(&w, before);
        gen_draws = sim.gen_rand.draw_count;
        gen_state = tr_rng_state_digest(&sim.gen_rand);
        gen_digest = sim.gen_rand.digest;
        main_draws = sim.main_rand.draw_count;
        main_state = tr_rng_state_digest(&sim.main_rand);
        main_digest = sim.main_rand.digest;
        check_i32(run_full(&sim, 8, 8, 8.0, 4, k_bad[n], 1, 1.0, 1.0, 1, 1,
                           4000),
                  TR_WG_ERR_INVAL, "invalid positive type");
        check(records_match(&w, before), "invalid type 15-byte records");
        check_u64(sim.gen_rand.draw_count, gen_draws, "invalid type gen draws");
        check_u64(tr_rng_state_digest(&sim.gen_rand), gen_state,
                  "invalid type gen state");
        check_u64(sim.gen_rand.digest, gen_digest, "invalid type gen digest");
        check_u64(sim.main_rand.draw_count, main_draws,
                  "invalid type main draws");
        check_u64(tr_rng_state_digest(&sim.main_rand), main_state,
                  "invalid type main state");
        check_u64(sim.main_rand.digest, main_digest, "invalid type main digest");
        tr_world_free(&w);
    }
}

static void test_shimmer_to_honey_lava_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t flags = (uint8_t)(3u | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags = flags;
    check_i32(run_full(&sim, 10, 10, 5.0, 2, 0, 1, -2.0, -0.3, 0, 1, -1), 0,
              "addTile shimmer ran");
    check(is_active(&w, 10, 10), "addTile activates origin");
    check_i32((int32_t)lamount(&w, 10, 10), 0, "addTile liquid 0");
    check_i32((int32_t)ltype(&w, 10, 10), 2, "addTile shimmer becomes honey");
    check((lflags(&w, 10, 10) & TR_LIQUID_SKIP) != 0, "addTile skip kept");
    check((lflags(&w, 10, 10) & TR_LIQUID_CHECKING) != 0,
          "addTile checking kept");
    tr_world_free(&w);

    setup(&sim, &w, 32, 32, 7);
    fill(&w, 1, 0, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags =
        (uint8_t)(2u | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
    run_full(&sim, 10, 10, 5.0, 2, 0, 1, -2.0, -0.3, 0, 1, -1);
    check_i32((int32_t)ltype(&w, 10, 10), 2, "addTile honey stays honey");
    check((lflags(&w, 10, 10) & TR_LIQUID_SKIP) != 0, "addTile honey skip kept");
    tr_world_free(&w);

    setup(&sim, &w, 20, 20, 2);
    sim.main_world_surface = 5.0;
    sim.water_line = 8;
    fill(&w, 0, 1, 0);
    set_tile(&w, 10, 10, 0, 1, 0);
    w.liquid[tid(&w, 10, 10)].amount = 90;
    w.liquid[tid(&w, 10, 10)].flags = flags;
    check_i32(run_full(&sim, 10, 10, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1), 0,
              "type59 shimmer ran");
    check_i32((int32_t)lamount(&w, 10, 10), 0, "type59 liquid 0");
    check_i32((int32_t)ltype(&w, 10, 10), 2, "type59 shimmer becomes honey");
    check((lflags(&w, 10, 10) & TR_LIQUID_SKIP) != 0, "type59 skip kept");
    check((lflags(&w, 10, 10) & TR_LIQUID_CHECKING) != 0, "type59 checking kept");
    tr_world_free(&w);

    setup(&sim, &w, 24, 24, 4);
    sim.water_line = 10;
    sim.lava_line = 16;
    fill(&w, 1, 1, 9);
    set_tile(&w, 12, 20, 1, 1, 9);
    w.liquid[tid(&w, 12, 20)].flags = flags;
    run_full(&sim, 12, 20, 6.0, 1, -2, 0, 0.0, 0.0, 0, 1, -1);
    check_i32((int32_t)ltype(&w, 12, 20), 1, "lava true type exactly 1");
    check((lflags(&w, 12, 20) & TR_LIQUID_SKIP) != 0, "lava true skip kept");
    check((lflags(&w, 12, 20) & TR_LIQUID_CHECKING) != 0,
          "lava true checking kept");
    tr_world_free(&w);
}

static void test_fail_closed_ownership(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t live;
    tr_world_t other;
    tr_world_t probe;
    uint16_t *live_type;
    uint16_t *live_wall;
    tr_liquid_t *live_liq;
    uint8_t *live_vis;
    tr_tile_state_t *live_state;
    uint16_t *other_type;
    uint16_t *other_wall;
    tr_liquid_t *other_liq;
    uint8_t *other_vis;
    tr_tile_state_t *other_state;

    setup(&sim, &live, 16, 16, 9);
    setup(&sim, &other, 16, 16, 9);
    fill(&live, 1, 1, 11);
    fill(&other, 2, 1, 12);
    live_type = live.tile_type;
    live_wall = live.wall_type;
    live_liq = live.liquid;
    live_vis = live.visibility;
    live_state = live.state;
    other_type = other.tile_type;
    other_wall = other.wall_type;
    other_liq = other.liquid;
    other_vis = other.visibility;
    other_state = other.state;
    check(live_type != other_type && live_wall != other_wall
              && live_liq != other_liq && live_vis != other_vis
              && live_state != other_state,
          "two allocs own distinct pointers");
    probe = live;
    probe.tile_type = NULL;
    sim.world = &probe;
    check_i32(run_full(&sim, 8, 8, 8.0, 4, 0, 1, 0.0, 0.0, 0, 1, -1),
              TR_WG_ERR_INVAL, "ownership probe null type");
    check(live.tile_type == live_type && live.wall_type == live_wall
              && live.liquid == live_liq && live.visibility == live_vis
              && live.state == live_state,
          "live originals unchanged after probe");
    check(other.tile_type == other_type && other.wall_type == other_wall
              && other.liquid == other_liq && other.visibility == other_vis
              && other.state == other_state,
          "other originals unchanged after probe");
    sim.world = &live;
    tr_world_free(&live);
    tr_world_free(&other);
    check(live.tile_type == NULL && live.wall_type == NULL && live.liquid == NULL
              && live.visibility == NULL && live.state == NULL,
          "live free nulls its own pointers");
    check(other.tile_type == NULL && other.wall_type == NULL
              && other.liquid == NULL && other.visibility == NULL
              && other.state == NULL,
          "other free nulls its own pointers");
}

static void test_b13_four_box_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before_small[8 * 8 * TR_TILE_RECORD_BYTES];
    uint8_t before[SNAP_REC];
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];
    size_t n;
    int32_t x;
    int32_t y;
    int interior;

    setup_calls(&sim, &w, 8, 8, 17);
    paint_distinct(&w);
    encode_all(&w, before_small);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 0, 0, 40.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B13 all-four ran");
    n = (size_t)sim.gen_rand.call_count;
    check(col_same(&w, 0, before_small), "B13 lower X col 0 identical");
    check(col_same(&w, 7, before_small), "B13 upper X col 7 identical");
    check(row_same(&w, 0, before_small), "B13 lower Y row 0 identical");
    check(row_same(&w, 7, before_small), "B13 upper Y row 7 identical");
    interior = 0;
    for (x = 1; x < 7; x++) {
        for (y = 1; y < 7; y++) {
            rec_at(&w, x, y, rec);
            if (memcmp(rec, before_small + snap_off(&w, x, y),
                       (size_t)TR_TILE_RECORD_BYTES)
                != 0)
                interior = 1;
        }
    }
    check(interior, "B13 interior mutated");
    check_i32((int32_t)ttype(&w, 1, 1), 53, "B13 interior (1,1) type 53");
    check_i32((int32_t)ttype(&w, 0, 0), 1, "B13 origin border type kept");
    check(count_site(n, SITE_TR_MANHATTAN) > 0, "B13 manhattan site");
    check_i32(count_site(n, SITE_TR_VEL_X), 1, "B13 vel x");
    check_i32(count_site(n, SITE_TR_VEL_Y), 1, "B13 vel y");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "b4397048b74e3025", 40,
                 0x30864e44a409cb98ull, 0xc6b54d6786a3eba4ull, "B13 all-four");
    check_main_frozen(&sim, main_draws, main_state, "B13 all-four main");
    tr_world_free(&w);

    setup_calls(&sim, &w, SNAP_W, SNAP_H, 17);
    paint_distinct(&w);
    encode_all(&w, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    rec_at(&w, 1, 8, rec);
    check_i32(run_full(&sim, 0, 8, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B13 lower X ran");
    check(col_same(&w, 0, before), "B13 isolated lower X col 0");
    check(rec_diff(&w, 1, 8, rec), "B13 isolated lower X interior");
    check_i32((int32_t)ttype(&w, 1, 8), 53, "B13 lower X (1,8) type 53");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "e1276dad86e96049", 16,
                 0x0f7058399c149b55ull, 0x3089d4a557c92eecull, "B13 lower X");
    check_main_frozen(&sim, main_draws, main_state, "B13 lower X main");
    tr_world_free(&w);

    setup_calls(&sim, &w, SNAP_W, SNAP_H, 17);
    paint_distinct(&w);
    encode_all(&w, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    rec_at(&w, 14, 8, rec);
    check_i32(run_full(&sim, 15, 8, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B13 upper X ran");
    check(col_same(&w, 15, before), "B13 isolated upper X col 15");
    check(rec_diff(&w, 14, 8, rec), "B13 isolated upper X interior");
    check_i32((int32_t)ttype(&w, 14, 8), 53, "B13 upper X (14,8) type 53");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "684256d82ba3cfa3", 22,
                 0x9ae675f13b7a1235ull, 0x622c608f6f049e40ull, "B13 upper X");
    check_main_frozen(&sim, main_draws, main_state, "B13 upper X main");
    tr_world_free(&w);

    setup_calls(&sim, &w, SNAP_W, SNAP_H, 17);
    paint_distinct(&w);
    encode_all(&w, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    rec_at(&w, 8, 1, rec);
    check_i32(run_full(&sim, 8, 0, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B13 lower Y ran");
    check(row_same(&w, 0, before), "B13 isolated lower Y row 0");
    check(rec_diff(&w, 8, 1, rec), "B13 isolated lower Y interior");
    check_i32((int32_t)ttype(&w, 8, 1), 53, "B13 lower Y (8,1) type 53");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "2dfd013a49d4d2c7", 16,
                 0x0f7058399c149b55ull, 0x3089d4a557c92eecull, "B13 lower Y");
    check_main_frozen(&sim, main_draws, main_state, "B13 lower Y main");
    tr_world_free(&w);

    setup_calls(&sim, &w, SNAP_W, SNAP_H, 17);
    paint_distinct(&w);
    encode_all(&w, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    rec_at(&w, 8, 14, rec);
    check_i32(run_full(&sim, 8, 15, 6.0, 1, 53, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B13 upper Y ran");
    check(row_same(&w, 15, before), "B13 isolated upper Y row 15");
    check(rec_diff(&w, 8, 14, rec), "B13 isolated upper Y interior");
    check_i32((int32_t)ttype(&w, 8, 14), 53, "B13 upper Y (8,14) type 53");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "33f14b9dbbca9e7d", 22,
                 0x9ae675f13b7a1235ull, 0x622c608f6f049e40ull, "B13 upper Y");
    check_main_frozen(&sim, main_draws, main_state, "B13 upper Y main");
    tr_world_free(&w);
}

static void test_b29_stone59_both_outcomes(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[TR_TILE_RECORD_BYTES];
    uint8_t after[TR_TILE_RECORD_BYTES];
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];
    size_t n;
    int32_t stone;

    setup_calls(&sim, &w, 24, 80, 4);
    sim.main_world_surface = 80.0;
    fill(&w, 0, 1, 7);
    set_tile(&w, 12, 10, 1, 1, 7);
    rec_at(&w, 12, 10, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 12, 10, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B29 blocked ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_STONE59), 1, "B29 blocked one STONE59");
    stone = first_site_result(n, SITE_TR_STONE59);
    check((double)10 < 80.0 + (double)stone, "B29 y above threshold");
    rec_at(&w, 12, 10, after);
    check(memcmp(after, before, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "B29 blocked 15-byte identical");
    check_i32((int32_t)ttype(&w, 12, 10), 1, "B29 blocked stays type 1");
    check_i32((int32_t)twall(&w, 12, 10), 7, "B29 blocked wall kept");
    check_i32(stone, 5, "B29 blocked STONE59 result");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "5f520d3357474d27", 21,
                 0x0c029eb0d96c8a7full, 0x1eac1fc97b78fa70ull, "B29 blocked");
    check_main_frozen(&sim, main_draws, main_state, "B29 blocked main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 80, 4);
    sim.main_world_surface = 5.0;
    fill(&w, 0, 1, 7);
    set_tile(&w, 12, 60, 1, 1, 7);
    rec_at(&w, 12, 60, before);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 12, 60, 4.0, 1, 59, 0, 0.0, 0.0, 0, 1, -1), 0,
              "B29 allowed ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_STONE59), 1, "B29 allowed one STONE59");
    stone = first_site_result(n, SITE_TR_STONE59);
    check(!((double)60 < 5.0 + (double)stone), "B29 y below threshold");
    rec_at(&w, 12, 60, after);
    check(memcmp(after, before, (size_t)TR_TILE_RECORD_BYTES) != 0,
          "B29 allowed 15-byte changed");
    check_i32((int32_t)ttype(&w, 12, 60), 59, "B29 allowed becomes 59");
    check_i32((int32_t)twall(&w, 12, 60), 7, "B29 allowed wall kept");
    check_i32(stone, 5, "B29 allowed STONE59 result");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "7905bad3e5e91c9d", 21,
                 0x0c029eb0d96c8a7full, 0x1eac1fc97b78fa70ull, "B29 allowed");
    check_main_frozen(&sim, main_draws, main_state, "B29 allowed main");
    tr_world_free(&w);
}

static void test_b37_b38_drunk_x_accel_and_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t rec_left[TR_TILE_RECORD_BYTES];
    uint8_t rec_right[TR_TILE_RECORD_BYTES];
    uint8_t rec_far[TR_TILE_RECORD_BYTES];
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];
    size_t n;
    int32_t xmin;
    int32_t xmax;

    setup_calls(&sim, &w, 48, 24, 0);
    sim.mud_wall = true;
    sim.identity.drunk = true;
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    rec_at(&w, 21, 12, rec_left);
    rec_at(&w, 26, 12, rec_right);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 24, 12, 4.0, 8, 53, 0, 0.0001, 0.0001, 1, 1, -1), 0,
              "B37 +accel ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_DRUNK_VEL_X), 8, "B37 +accel drunk vel count");
    check_i32(count_site(n, SITE_TR_VEL2_X), 8, "B37 +accel vel2x count");
    check(!has_site_result(n, SITE_TR_DRUNK_MOVE, 0), "B37 +accel no jump");
    check_i32(first_site_result(n, SITE_TR_DRUNK_VEL_X), 7, "B37 +accel vel result");
    type_x_range(&w, 53, &xmin, &xmax);
    check_i32(xmin, 22, "B37 +accel xmin");
    check_i32(xmax, 28, "B37 +accel xmax");
    check_i32((int32_t)ttype(&w, 26, 12), 53, "B37 +accel paints right");
    check_i32((int32_t)ttype(&w, 21, 12), 0, "B37 +accel skips far left");
    check(rec_same(&w, 21, 12, rec_left), "B37 +accel left 15-byte");
    check(!rec_same(&w, 26, 12, rec_right), "B37 +accel right mutated");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "2b46937dc2585515", 84,
                 0x29a9c57180fd3d99ull, 0x2e98a73ced1deba6ull, "B37 +accel");
    check_main_frozen(&sim, main_draws, main_state, "B37 +accel main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 48, 24, 5);
    sim.mud_wall = true;
    sim.identity.drunk = true;
    sim.main_world_surface = 40.0;
    fill(&w, 0, 1, 0);
    rec_at(&w, 21, 12, rec_left);
    rec_at(&w, 26, 12, rec_right);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 24, 12, 4.0, 8, 53, 0, 0.0001, 0.0001, 1, 1, -1), 0,
              "B37 -accel ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_DRUNK_VEL_X), 8, "B37 -accel drunk vel count");
    check(!has_site_result(n, SITE_TR_DRUNK_MOVE, 0), "B37 -accel no jump");
    check_i32(first_site_result(n, SITE_TR_DRUNK_VEL_X), -9, "B37 -accel vel result");
    type_x_range(&w, 53, &xmin, &xmax);
    check_i32(xmin, 20, "B37 -accel xmin");
    check_i32(xmax, 25, "B37 -accel xmax");
    check_i32((int32_t)ttype(&w, 21, 12), 53, "B37 -accel paints left");
    check_i32((int32_t)ttype(&w, 26, 12), 0, "B37 -accel skips far right");
    check(rec_same(&w, 26, 12, rec_right), "B37 -accel right 15-byte");
    check(!rec_same(&w, 21, 12, rec_left), "B37 -accel left mutated");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "1c85128f1cc74a5d", 84,
                 0x52c6cff6cea9cfd9ull, 0x3d1311c6f9a1e9f6ull, "B37 -accel");
    check_main_frozen(&sim, main_draws, main_state, "B37 -accel main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 48, 24, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 26, 8, rec_right);
    rec_at(&w, 30, 8, rec_far);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 20, 8, 6.0, 3, 53, 0, 5.0, 0.0, 1, 1, -1), 0,
              "B38 +1 clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_X), 3, "B38 +1 three vel2x");
    check_i32(count_site(n, SITE_TR_DRUNK_VEL_X), 0, "B38 +1 no drunk vel");
    check_i32((int32_t)ttype(&w, 20, 8), 53, "B38 +1 origin painted");
    check_i32((int32_t)ttype(&w, 26, 8), 53, "B38 +1 clamped third step");
    check_i32((int32_t)ttype(&w, 30, 8), 1, "B38 +1 unclamped x+10 kept");
    check(!rec_same(&w, 26, 8, rec_right), "B38 +1 (26,8) mutated");
    check(rec_same(&w, 30, 8, rec_far), "B38 +1 (30,8) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "9a11cc9a68dee705", 61,
                 0x5253903400c2a680ull, 0xec313ad1e8ed5a37ull, "B38 +1");
    check_main_frozen(&sim, main_draws, main_state, "B38 +1 main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 48, 24, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 14, 8, rec_left);
    rec_at(&w, 10, 8, rec_far);
    check_i32(run_full(&sim, 20, 8, 6.0, 3, 53, 0, -5.0, 0.0, 1, 1, -1), 0,
              "B38 -1 clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_X), 3, "B38 -1 three vel2x");
    check_i32((int32_t)ttype(&w, 20, 8), 53, "B38 -1 origin painted");
    check_i32((int32_t)ttype(&w, 14, 8), 53, "B38 -1 clamped third step");
    check_i32((int32_t)ttype(&w, 10, 8), 1, "B38 -1 unclamped x-10 kept");
    check(!rec_same(&w, 14, 8, rec_left), "B38 -1 (14,8) mutated");
    check(rec_same(&w, 10, 8, rec_far), "B38 -1 (10,8) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "c2d7293e1ad16545", 61,
                 0x5253903400c2a680ull, 0xec313ad1e8ed5a37ull, "B38 -1");
    check_u64(sim.main_rand.draw_count, 0, "B38 -1 main draws");
    tr_world_free(&w);
}

static void test_b39_y_accel_and_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_worldgen_sim_t locked;
    tr_world_t wlocked;
    uint8_t rec_low[TR_TILE_RECORD_BYTES];
    uint8_t rec_high[TR_TILE_RECORD_BYTES];
    uint8_t rec_far[TR_TILE_RECORD_BYTES];
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];
    char hash_locked[17];
    size_t n;
    int32_t ymin;
    int32_t ymax;

    setup_calls(&sim, &w, 24, 48, 21);
    setup_calls(&locked, &wlocked, 24, 48, 21);
    sim.main_world_surface = 0.0;
    locked.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    fill(&wlocked, 1, 1, 0);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 12, 16, 4.0, 12, 53, 0, 0.0001, 0.0001, 0, 1, -1),
              0, "B39 accel ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 12, "B39 vel2y count");
    check_i32(first_site_result(n, SITE_TR_VEL2_Y), -1, "B39 vel2y first");
    check_i32(run_full(&locked, 12, 16, 4.0, 12, 53, 0, 0.0001, 0.0001, 1, 1, -1),
              0, "B39 locked ran");
    check_i32(count_site((size_t)locked.gen_rand.call_count, SITE_TR_VEL2_Y), 0,
              "B39 locked skips vel2y");
    type_y_range(&w, 53, &ymin, &ymax);
    check_i32(ymin, 14, "B39 accel ymin");
    check_i32(ymax, 19, "B39 accel ymax");
    tr_world_hash(&w, hash);
    tr_world_hash(&wlocked, hash_locked);
    check(memcmp(hash, hash_locked, 16) != 0, "B39 accel changes world vs locked");
    check_gen_pin(&sim, hash, "12aeecd268277ef1", 88,
                 0x07ab0168268d7f7cull, 0x6769372fef243b9aull, "B39 accel");
    check_main_frozen(&sim, main_draws, main_state, "B39 accel main");
    tr_world_free(&w);
    tr_world_free(&wlocked);

    setup_calls(&sim, &w, 24, 48, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 12, 26, rec_high);
    rec_at(&w, 12, 30, rec_far);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 12, 20, 6.0, 3, 53, 0, 0.0001, 5.0, 0, 1, -1), 0,
              "B39 +1 clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 3, "B39 +1 three vel2y");
    check_i32((int32_t)ttype(&w, 12, 20), 53, "B39 +1 origin painted");
    check_i32((int32_t)ttype(&w, 12, 26), 53, "B39 +1 clamped third step");
    check_i32((int32_t)ttype(&w, 12, 30), 1, "B39 +1 unclamped y+10 kept");
    check(!rec_same(&w, 12, 26, rec_high), "B39 +1 (12,26) mutated");
    check(rec_same(&w, 12, 30, rec_far), "B39 +1 (12,30) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "3054107efb212b65", 64,
                 0xadb5d7b69e6fdde9ull, 0x3be12f43983e4434ull, "B39 +1");
    check_main_frozen(&sim, main_draws, main_state, "B39 +1 main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 48, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 12, 14, rec_low);
    rec_at(&w, 12, 10, rec_far);
    check_i32(run_full(&sim, 12, 20, 6.0, 3, 53, 0, 0.0001, -5.0, 0, 1, -1), 0,
              "B39 -1 clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 3, "B39 -1 three vel2y");
    check_i32((int32_t)ttype(&w, 12, 20), 53, "B39 -1 origin painted");
    check_i32((int32_t)ttype(&w, 12, 14), 53, "B39 -1 clamped third step");
    check_i32((int32_t)ttype(&w, 12, 10), 1, "B39 -1 unclamped y-10 kept");
    check(!rec_same(&w, 12, 14, rec_low), "B39 -1 (12,14) mutated");
    check(rec_same(&w, 12, 10, rec_far), "B39 -1 (12,10) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "f2e548fca15a0c85", 64,
                 0xadb5d7b69e6fdde9ull, 0x3be12f43983e4434ull, "B39 -1");
    check_u64(sim.main_rand.draw_count, 0, "B39 -1 main draws");
    tr_world_free(&w);
}

static void test_b40_noychange_speed_y_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t rec_hit[TR_TILE_RECORD_BYTES];
    uint8_t rec_far[TR_TILE_RECORD_BYTES];
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];
    size_t n;
    int32_t ymin;
    int32_t ymax;

    setup_calls(&sim, &w, 24, 48, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 12, 26, rec_hit);
    rec_at(&w, 12, 30, rec_far);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 12, 20, 2.9, 8, 53, 0, 0.0, 5.0, 1, 1, -1), 0,
              "B40 +Y clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 0, "B40 noYChange skips vel2y");
    check_i32(count_site(n, SITE_TR_VEL2_X), 8, "B40 still vel2x");
    type_y_range(&w, 53, &ymin, &ymax);
    check_i32(ymin, 19, "B40 +Y ymin");
    check_i32(ymax, 26, "B40 +Y ymax");
    check_i32((int32_t)ttype(&w, 12, 20), 53, "B40 +Y origin painted");
    check_i32((int32_t)ttype(&w, 12, 26), 53, "B40 +Y clamped walk");
    check_i32((int32_t)ttype(&w, 12, 30), 1, "B40 +Y unclamped y+10 kept");
    check(!rec_same(&w, 12, 26, rec_hit), "B40 +Y (12,26) mutated");
    check(rec_same(&w, 12, 30, rec_far), "B40 +Y (12,30) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "5862739744fb9fe5", 39,
                 0x4e9cbbd83171f277ull, 0xd9400b61687359d1ull, "B40 +Y");
    check_main_frozen(&sim, main_draws, main_state, "B40 +Y main");
    tr_world_free(&w);

    setup_calls(&sim, &w, 24, 48, 21);
    sim.main_world_surface = 0.0;
    fill(&w, 1, 1, 0);
    rec_at(&w, 12, 12, rec_hit);
    rec_at(&w, 12, 10, rec_far);
    check_i32(run_full(&sim, 12, 20, 2.9, 8, 53, 0, 0.0, -5.0, 1, 1, -1), 0,
              "B40 -Y clamp ran");
    n = (size_t)sim.gen_rand.call_count;
    check_i32(count_site(n, SITE_TR_VEL2_Y), 0, "B40 -Y no vel2y");
    type_y_range(&w, 53, &ymin, &ymax);
    check_i32(ymin, 12, "B40 -Y ymin");
    check_i32(ymax, 20, "B40 -Y ymax");
    check_i32((int32_t)ttype(&w, 12, 20), 53, "B40 -Y origin painted");
    check_i32((int32_t)ttype(&w, 12, 12), 53, "B40 -Y clamped walk");
    check_i32((int32_t)ttype(&w, 12, 10), 1, "B40 -Y unclamped y-10 kept");
    check(!rec_same(&w, 12, 12, rec_hit), "B40 -Y (12,12) mutated");
    check(rec_same(&w, 12, 10, rec_far), "B40 -Y (12,10) 15-byte identical");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "5bb05821008511b1", 39,
                 0x4e9cbbd83171f277ull, 0xd9400b61687359d1ull, "B40 -Y");
    check_u64(sim.main_rand.draw_count, 0, "B40 -Y main draws");
    tr_world_free(&w);
}

static void test_full_owner_pin(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t main_draws;
    uint64_t main_state;
    char hash[17];

    setup_calls(&sim, &w, 32, 32, 12345);
    fill(&w, 0, 1, 0);
    main_draws = sim.main_rand.draw_count;
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(run_full(&sim, 16, 16, 8.0, 3, 59, 0, 0.0, 0.0, 0, 1, -1), 0,
              "full owner pin ran");
    tr_world_hash(&w, hash);
    check_gen_pin(&sim, hash, "9c55ab9eb5a8b7ed", 103,
                 0xa4fd341aa6966a7eull, 0xc99f1f2571f5e443ull, "full owner");
    check_u64(main_draws, 0, "full owner main draws before");
    check_u64(main_state, 0x26de7dd5e150eddaull, "full owner main state");
    check_main_frozen(&sim, 0, main_state, "full owner main");
    check_i32((int32_t)ttype(&w, 16, 16), 59, "full owner origin mud");
    tr_world_free(&w);
}

static void test_shroom_patch_call_vector(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    char ha[17];
    char hb[17];
    int rc;
    int32_t x;
    int32_t y;
    int mud;

    setup(&a, &wa, 32, 32, 12345);
    fill(&wa, 1, 1, 4);
    rc = run_full(&a, 16, 16, 12.0, 12, 59, 0, 0.0, 2.0, 1, 1, -1);
    check_i32(rc, 0, "shroom TileRunner vector ran");
    mud = 0;
    for (x = 0; x < wa.width; x++) {
        for (y = 0; y < wa.height; y++) {
            if (ttype(&wa, x, y) == 59)
                mud++;
        }
    }
    check(mud > 0, "shroom vector writes type 59");
    check_u64(a.main_rand.draw_count, 0, "shroom vector main unused");
    tr_world_hash(&wa, ha);

    setup(&b, &wb, 32, 32, 12345);
    fill(&wb, 1, 1, 4);
    rc = run_full(&b, 16, 16, 12.0, 12, 59, 0, 0.0, 2.0, 1, 1, -1);
    check_i32(rc, 0, "shroom TileRunner vector repeat");
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 16) == 0, "shroom vector repeat hash");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count,
              "shroom vector repeat draws");
    tr_world_free(&wa);
    tr_world_free(&wb);
}

int main(void)
{
    test_null_early_exit();
    test_f64_bound_casts();
    test_fail_closed_before_mutation();
    test_sand_override_keeps_inactive();
    test_add_tile_tunnels_style();
    test_ignore_exact_draws();
    test_mode_preludes();
    test_flag3_type0_and_53();
    test_override_false();
    test_noychange_wall_type0();
    test_steps_zero_and_strength_zero();
    test_edge_clamp_keeps_x0();
    test_mountinater_pins();
    test_full_fail_closed_atomicity();
    test_fail_closed_ownership();
    test_positive_type_boundary();
    test_invalid_positive_type_atomicity();
    test_shimmer_to_honey_lava_false();
    test_full_legal_border_not_range();
    test_b01_mudwall_skips_prelude();
    test_b04_type57_skips_getgood_jitter();
    test_b09_lava_stored_and_b14_beach();
    test_b11_drunk_jump();
    test_b12_type59_y_negative();
    test_b15_drunk_hellstone_skip();
    test_b18_b19_mud_walls();
    test_b20_type_neg_carve();
    test_b21_b22_marble_granite_walls();
    test_b24_b26_b28_b29_b30_flag3();
    test_b33_b34_b40_b41_type59();
    test_b35_extra_walk_rungs();
    test_determinism_repeated();
    test_all_named_rng_sites_covered();
    test_b13_four_box_clamps();
    test_b29_stone59_both_outcomes();
    test_b37_b38_drunk_x_accel_and_clamps();
    test_b39_y_accel_and_clamps();
    test_b40_noychange_speed_y_clamps();
    test_full_owner_pin();
    test_shroom_patch_call_vector();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL terrain_runners %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_terrain_runners\n");
    return 0;
}
