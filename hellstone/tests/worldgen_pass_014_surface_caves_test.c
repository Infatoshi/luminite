#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_014_surface_caves.h"

#define B014 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b014"
#define B015 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b015"

enum {
    SITE_SC_X1 = 1400,
    SITE_SC_STR1 = 1401,
    SITE_SC_STEPS1 = 1402,
    SITE_SC_SPEED1 = 1403,
    SITE_SC_X2 = 1404,
    SITE_SC_STR2 = 1405,
    SITE_SC_STEPS2 = 1406,
    SITE_SC_SPEED2 = 1407,
    SITE_SC_X3 = 1408,
    SITE_SC_STR3A = 1409,
    SITE_SC_STEPS3A = 1410,
    SITE_SC_SPEED3A = 1411,
    SITE_SC_STR3B = 1412,
    SITE_SC_STEPS3B = 1413,
    SITE_SC_SPEED3B = 1414,
    SITE_SC_STR3C = 1415,
    SITE_SC_STEPS3C = 1416,
    SITE_SC_SPEED3C = 1417,
    SITE_SC_X4 = 1418,
    SITE_SC_STR4 = 1419,
    SITE_SC_STEPS4 = 1420,
    SITE_SC_CV_X = 1421,
    SITE_SC_CV_Y = 1422,
    SITE_CV_KIND = 1450,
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
    sim->left_beach_end = 0;
    sim->right_beach_start = width;
    sim->surface_caves_beach_avoidance2 = 0;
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
    return memcmp(a->tiles, b->tiles, 16) == 0 && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws && a->gen_state == b->gen_state
        && a->main_state == b->main_state && a->gen_digest == b->gen_digest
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

static int surface_reject(int32_t x, int32_t max_x, int32_t left, int32_t right,
                          double lo, double hi)
{
    int mid = (double)x > (double)max_x * lo
        && (double)x < (double)max_x * hi;

    return mid || x < left || x > right;
}

static void test_counts(void)
{
    check_i32(tr_f64_to_i32(4200.0 * 0.002), 8, "loop1 4200*0.002");
    check_i32(tr_f64_to_i32(4200.0 * 0.0007), 2, "loop2 4200*0.0007");
    check_i32(tr_f64_to_i32(4200.0 * 0.0003), 1, "loop3 4200*0.0003");
    check_i32(tr_f64_to_i32(4200.0 * 0.0004), 1, "loop4 4200*0.0004");
    check_i32(wrap_mul(tr_f64_to_i32(4200.0 * 0.002), 3), 24, "remix loop1 *3");
    check_i32(tr_f64_to_i32(500.0 * 0.002), 1, "loop1 unit 500");
    check_i32(tr_f64_to_i32(500.0 * 0.0007), 0, "loop2 unit 500");
    check(0.5700000000000001 != 0.57, "0.5700000000000001 is a distinct double");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_surface_caves(NULL) == TR_WG_ERR_INVAL, "null sim");

    setup_unit(&sim, &w, 50, 20, 12345, calls);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_ERR_INVAL,
          "null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "null liquid atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 500, 20, 12345, calls);
    fill(&w, 1, 0);
    sim.gen_world_surface_high = 40.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_ERR_RANGE,
          "scan y out of world");
    {
        char tiles[17];

        tr_world_hash(&w, tiles);
        check(memcmp(before.tiles, tiles, 16) == 0, "scan OOB no tiles");
    }
    check(sim.gen_rand.draw_count > before.gen_draws, "scan OOB after pick_x");
    tr_world_free(&w);
}

static void test_ranges_reject_remix(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int seed;
    int found_mid = 0;
    int found_beach = 0;

    setup_unit(&sim, &w, 500, 40, 12345, calls);
    sim.gen_world_surface_high = 10.0;
    sim.left_beach_end = 0;
    sim.right_beach_start = 500;
    check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_OK, "classic unit rc");
    check_u64(sim.main_rand.draw_count, 0, "classic main unused");
    expect_range(&sim.gen_rand, SITE_SC_X1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 500, "loop1 Next(0, maxX)");
    expect_range(&sim.gen_rand, SITE_SC_STR1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 3,
                 6, "loop1 Next(3,6)");
    expect_range(&sim.gen_rand, SITE_SC_STEPS1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 5,
                 50, "loop1 Next(5,50)");
    expect_range(&sim.gen_rand, SITE_SC_SPEED1, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 -10, 11, "loop1 Next(-10,11)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SC_STR1), 1,
              "width 500 one loop1 cave");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SC_STR2), 0,
              "width 500 skips loop2");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SC_STR4), 0,
              "width 500 skips loop4");
    expect_range(&sim.gen_rand, SITE_SC_CV_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 500, "caverer Next(avoid2, maxX-avoid2)");
    check(count_site(&sim.gen_rand, SITE_CV_KIND) >= 1u, "one Caverer");
    tr_world_free(&w);

    setup_unit(&sim, &w, 500, 40, 12345, calls);
    sim.identity.remix = true;
    sim.gen_world_surface_high = 10.0;
    check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_OK, "remix rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SC_STR1), 3,
              "remix loop1 *3");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SC_STR4), 0,
              "remix does not scale loop4");
    tr_world_free(&w);

    for (seed = 1; seed <= 4000; seed++) {
        const tr_rng_call_t *c;

        setup_unit(&sim, &w, 500, 40, seed, calls);
        sim.gen_world_surface_high = 10.0;
        sim.left_beach_end = 0;
        sim.right_beach_start = 500;
        sim.surface_caves_beach_avoidance2 = 1000;
        check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_OK, "reject hunt");
        c = first_site(&sim.gen_rand, SITE_SC_X1);
        if (c != NULL
            && surface_reject(c->result_i32, 500, 20, 480, 0.45, 0.55)
            && count_site(&sim.gen_rand, SITE_SC_X1) > 1u) {
            found_mid = 1;
        }
        if (c != NULL && (c->result_i32 < 20 || c->result_i32 > 480)
            && count_site(&sim.gen_rand, SITE_SC_X1) > 1u)
            found_beach = 1;
        tr_world_free(&w);
        if (found_mid && found_beach)
            break;
    }
    check(found_mid, "mid-band reject resamples");
    check(found_beach, "beach reject resamples");

    setup_unit(&sim, &w, 500, 40, 12345, calls);
    sim.right_beach_start = 19;
    {
        snap_t before;

        take_snap(&sim, &before);
        check(tr_worldgen_pass_surface_caves(&sim) == TR_WG_ERR_RANGE,
              "reject cap");
        {
            char tiles[17];

            tr_world_hash(&w, tiles);
            check(memcmp(before.tiles, tiles, 16) == 0, "reject cap no tiles");
        }
        check(sim.gen_rand.draw_count > before.gen_draws,
              "reject cap draws while retrying");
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

    setup_unit(&a, &wa, 500, 40, 99, ca);
    setup_unit(&b, &wb, 500, 40, 99, cb);
    a.gen_world_surface_high = 10.0;
    b.gen_world_surface_high = 10.0;
    check(tr_worldgen_pass_surface_caves(&a) == TR_WG_OK, "det a");
    check(tr_worldgen_pass_surface_caves(&b) == TR_WG_OK, "det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "repeated determinism");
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

static int run_boundary(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL surface_caves init %d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, B014);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL surface_caves load %s rc=%d\n", B014, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL surface_caves effective_seed=%d\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = 14;
    rc = tr_worldgen_pass_surface_caves(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL surface_caves pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL surface_caves rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL surface_caves tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B015, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL surface_caves match rc=%d first=%s\n", rc,
                diag[0] != '\0' ? diag : "(empty)");
        print_rng("surface_caves b014->b015", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS surface_caves b014->b015 first_mismatch=null ");
    print_rng("surface_caves b014->b015", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_counts();
    test_fail_closed();
    test_ranges_reject_remix();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit surface_caves\n");

    if (run_boundary() != 0)
        return 1;
    return 0;
}
