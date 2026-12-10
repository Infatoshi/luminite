#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_wavy_caves.h"

enum {
    SITE_P15_Y = 1500,
    SITE_P15_STR = 1501,
    SITE_P15_PCT = 1502,
    SITE_P15_STEPS = 1503,
    SITE_P15_WMIN = 1504,
    SITE_P15_WMAX = 1505,
    SITE_P15_WRAMP = 1506,
    SITE_P15_SLOPE = 1507,
    SITE_P15_AMP = 1508,
    SITE_P15_FREQ = 1509,
    UNIT_CALL_CAP = 65536,
    KILL_CAP = 65536
};

_Static_assert(TR_WG15_OK == 0, "TR_WG15_OK is 0");
_Static_assert(TR_WG15_CS_EXCEPTION == 1, "TR_WG15_CS_EXCEPTION is positive 1");
_Static_assert(TR_WG_ERR_INVAL == -1, "INVAL is negative");
_Static_assert(TR_WG_ERR_UNIMPLEMENTED == -3, "UNIMPLEMENTED is negative");
_Static_assert(TR_WG_ERR_RANGE == -4, "RANGE is negative");
_Static_assert(TR_WG_ERR_OVERFLOW == -6, "OVERFLOW is negative");

/*
 * Independent C# (int)(35.0 * (maxTilesX / 4200.0)^2) literals, then remix
 * integer divide by 3. Not taken from tr_worldgen_pass_wavy_caves.
 */
static const int32_t k_n984_500 = 0;
static const int32_t k_n984_710 = 1;
static const int32_t k_n984_840 = 1;
static const int32_t k_n984_1200 = 2;
static const int32_t k_n984_1260 = 3;
static const int32_t k_n984_1260_remix = 1;
static const int32_t k_n984_4200 = 35;
static const int32_t k_n984_4200_remix = 11;
static const int32_t k_start_x_nan = -2147483568; /* 80 + conv.i4(NaN) */

/*
 * Independent UnifiedRandom seed 12345 WavyCaverer-direct setup, no prior
 * pass draws: Next(2)=0, Next(11)=0, Next(2)=1, num=2, num2=15, num3=2,
 * num4=8, num7=0.
 *
 * Pass seed 12345, height 500, surface 50, Next(150,200)=153, then
 * Next(3,6)=3, Next(300,500)=402. First cave startX=80, go right.
 * First-column tiles after width 3->4 and Y drop 1:
 */
static const int32_t k_pass_y0 = 153;
static const int32_t k_pass_steps0 = 402;
static const int32_t k_pass_str0 = 3;
static const int32_t k_cave1_y_draws = 101;
static const int32_t k_pass_y_total_two = 102; /* 1 + 101 */

typedef struct {
    int32_t x;
    int32_t y;
} xy_t;

static const xy_t k_right_ramp5[] = {
    {41, 39}, {41, 40}, {41, 41}, {41, 42},
    {42, 38}, {42, 39}, {42, 40}, {42, 41}, {42, 42}, {42, 43},
    {43, 37}, {43, 38}, {43, 39}, {43, 40}, {43, 41}, {43, 42}, {43, 43}, {43, 44},
    {44, 36}, {44, 37}, {44, 38}, {44, 39}, {44, 40}, {44, 41}, {44, 42}, {44, 43},
    {44, 44}, {44, 45},
    {45, 35}, {45, 36}, {45, 37}, {45, 38}, {45, 39}, {45, 40}, {45, 41}, {45, 42},
    {45, 43}, {45, 44}, {45, 45}, {45, 46}
};

static const xy_t k_left_ramp5[] = {
    {69, 39}, {69, 40}, {69, 41}, {69, 42},
    {68, 38}, {68, 39}, {68, 40}, {68, 41}, {68, 42}, {68, 43},
    {67, 37}, {67, 38}, {67, 39}, {67, 40}, {67, 41}, {67, 42}, {67, 43}, {67, 44},
    {66, 36}, {66, 37}, {66, 38}, {66, 39}, {66, 40}, {66, 41}, {66, 42}, {66, 43},
    {66, 44}, {66, 45},
    {65, 35}, {65, 36}, {65, 37}, {65, 38}, {65, 39}, {65, 40}, {65, 41}, {65, 42},
    {65, 43}, {65, 44}, {65, 45}, {65, 46}
};

static const xy_t k_pass_first4[] = {
    {81, 152}, {81, 153}, {81, 154}, {81, 155}
};

static const xy_t k_inworld_first[] = {
    {20, 34}, {20, 35}, {20, 36}, {20, 37}, {20, 38}, {20, 39}, {20, 40},
    {20, 41}, {20, 42}, {20, 43}, {20, 44}
};

static const xy_t k_wave20_mid[] = {
    {49, 34}, {49, 35}, {49, 36}, {49, 37}, {49, 38}, {49, 39}, {49, 40},
    {49, 41}, {49, 42}, {49, 43}, {49, 44}, {49, 45}, {49, 46}, {49, 47},
    {49, 48}
};

static const xy_t k_ramp_end_first[] = {
    {53, 37}, {53, 38}, {53, 39}, {53, 40}, {53, 41}, {53, 42}, {53, 43},
    {53, 44}, {53, 45}, {53, 46}, {53, 47}, {53, 48}, {53, 49}
};

static const xy_t k_ramp_end_last[] = {
    {60, 43}, {60, 44}
};

static int g_fails;

static xy_t g_kills[KILL_CAP];
static int32_t g_kill_n;
static int g_kill_rc[KILL_CAP];
static uint8_t g_kill_rc_set[KILL_CAP];
static int g_kill_default_rc;

int tr_worldgen_kill_tile_basic(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;

    (void)sim;
    rc = g_kill_default_rc;
    if (g_kill_n < KILL_CAP && g_kill_rc_set[g_kill_n])
        rc = g_kill_rc[g_kill_n];
    if (g_kill_n < KILL_CAP) {
        g_kills[g_kill_n].x = x;
        g_kills[g_kill_n].y = y;
        g_kill_n++;
        return rc;
    }
    g_kill_n++;
    return rc;
}

static void kill_reset(void)
{
    g_kill_n = 0;
    g_kill_default_rc = TR_WG15_OK;
    memset(g_kill_rc_set, 0, sizeof(g_kill_rc_set));
}

static void kill_program(int32_t index, int rc)
{
    if (index >= 0 && index < KILL_CAP) {
        g_kill_rc[index] = rc;
        g_kill_rc_set[index] = 1;
    }
}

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

static const tr_rng_call_t *nth_site(const tr_rng_stream_t *s, uint32_t site,
                                     uint32_t n)
{
    uint64_t i;
    uint64_t cap = s->call_count;
    uint32_t seen = 0;

    if (s->calls == NULL)
        return NULL;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site) {
            if (seen == n)
                return &s->calls[i];
            seen++;
        }
    }
    return NULL;
}

static const tr_rng_call_t *first_site(const tr_rng_stream_t *s, uint32_t site)
{
    return nth_site(s, site, 0);
}

static void expect_call(const tr_rng_stream_t *s, uint64_t idx, uint32_t site,
                        uint8_t op, int32_t a0, int32_t a1, const char *name)
{
    if (s->calls == NULL || idx >= s->call_count || idx >= s->call_cap) {
        check(0, name);
        return;
    }
    check_i32((int32_t)s->calls[idx].site, (int32_t)site, name);
    check_i32((int32_t)s->calls[idx].op, (int32_t)op, name);
    check_i32(s->calls[idx].arg0, a0, name);
    check_i32(s->calls[idx].arg1, a1, name);
}

static void expect_kills(const xy_t *want, int32_t n, int32_t off,
                         const char *name)
{
    int32_t i;

    check(g_kill_n >= off + n, name);
    if (g_kill_n < off + n)
        return;
    for (i = 0; i < n; i++) {
        if (g_kills[off + i].x != want[i].x || g_kills[off + i].y != want[i].y) {
            fprintf(stderr, "FAIL %s i=%d got=(%d,%d) want=(%d,%d)\n", name,
                    (int)i, (int)g_kills[off + i].x, (int)g_kills[off + i].y,
                    (int)want[i].x, (int)want[i].y);
            g_fails++;
            return;
        }
    }
}

static void print_kills(const char *tag, int32_t n)
{
    int32_t i;
    int32_t lim = n;

    if (lim > g_kill_n)
        lim = g_kill_n;
    printf("SEQ %s n=%d", tag, (int)g_kill_n);
    for (i = 0; i < lim; i++)
        printf(" (%d,%d)", (int)g_kills[i].x, (int)g_kills[i].y);
    printf("\n");
}

static void print_rng_seq(const char *tag, const tr_rng_stream_t *s, uint64_t n)
{
    uint64_t i;
    uint64_t lim = n;

    if (lim > s->call_count)
        lim = s->call_count;
    if (lim > s->call_cap)
        lim = s->call_cap;
    printf("SEQ %s rng_calls=%llu", tag, (unsigned long long)s->call_count);
    for (i = 0; i < lim; i++) {
        printf(" [site=%u op=%u a0=%d a1=%d r=%d]",
               s->calls[i].site, (unsigned)s->calls[i].op,
               (int)s->calls[i].arg0, (int)s->calls[i].arg1,
               (int)s->calls[i].result_i32);
    }
    printf("\n");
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
    sim->identity.dont_starve = true;
    sim->identity.remix = false;
    sim->main_world_surface = 50.0;
    sim->main_rock_layer = 200.0;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, 1, 1);
    kill_reset();
}

static void test_literals(void)
{
    double nan = 0.0 / 0.0;

    check_i32(tr_f64_to_i32(35.0 * ((500.0 / 4200.0) * (500.0 / 4200.0))),
              k_n984_500, "literal n984 500");
    check_i32(tr_f64_to_i32(35.0 * ((710.0 / 4200.0) * (710.0 / 4200.0))),
              k_n984_710, "literal n984 710");
    check_i32(tr_f64_to_i32(35.0 * ((840.0 / 4200.0) * (840.0 / 4200.0))),
              k_n984_840, "literal n984 840");
    check_i32(tr_f64_to_i32(35.0 * ((1200.0 / 4200.0) * (1200.0 / 4200.0))),
              k_n984_1200, "literal n984 1200");
    check_i32(tr_f64_to_i32(35.0 * ((1260.0 / 4200.0) * (1260.0 / 4200.0))),
              k_n984_1260, "literal n984 1260");
    check_i32(k_n984_1260 / 3, k_n984_1260_remix, "literal n984 1260 remix");
    check_i32(tr_f64_to_i32(35.0 * 1.0), k_n984_4200, "literal n984 4200");
    check_i32(k_n984_4200 / 3, k_n984_4200_remix, "literal n984 4200 remix");
    check_i32(80 + tr_f64_to_i32(nan), k_start_x_nan, "literal startX NaN");
    check_i32(tr_f64_to_i32(ceil(15.0 / 2.0)), 8, "ceil 15/2");
    check_i32(tr_f64_to_i32(ceil(24.0 / 1.0)), 24, "ceil 24/1");
}

static void test_dont_starve_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    sim.identity.dont_starve = false;
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "dontStarve false rc");
    check_u64(sim.gen_rand.draw_count, 0, "dontStarve false zero gen draws");
    check_u64(sim.main_rand.draw_count, 0, "dontStarve false zero main draws");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), 0,
              "dontStarve false zero Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), 0,
              "dontStarve false zero STR");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_WMIN), 0,
              "dontStarve false zero WavyCaverer");
    check_i32(g_kill_n, 0, "dontStarve false zero kills");
    tr_world_free(&w);
}

static void test_inval_null(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];

    check_i32(tr_worldgen_pass_wavy_caves(NULL), TR_WG_ERR_INVAL, "null pass sim");
    check_i32(tr_worldgen_wavy_caverer(NULL, 40, 40, 12.0, 1.0, 5, -1),
              TR_WG_ERR_INVAL, "null wavy sim");

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    sim.identity.dont_starve = true;
    sim.world = NULL;
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG_ERR_INVAL,
              "dontStarve true null world");
    check_u64(sim.gen_rand.draw_count, 0, "null world no rng");
    sim.world = &w;
    tr_world_free(&w);
}

static void test_num984_zero_one(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];

    setup_unit(&sim, &w, 500, 500, 12345, calls);
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "n984=0 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), 0, "n984=0 zero Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_WMIN), 0,
              "n984=0 zero wavy");
    check_i32(g_kill_n, 0, "n984=0 zero kills");
    tr_world_free(&w);

    setup_unit(&sim, &w, 840, 500, 12345, calls);
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "n984=1 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), 1,
              "n984=1 one STR");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_WMIN), 1,
              "n984=1 one WavyCaverer");
    check_i32(g_kill_n, 0, "n984=1 NaN startX InWorld skips all");
    check_u64(sim.main_rand.draw_count, 0, "n984=1 main unused");
    tr_world_free(&w);
}

static void test_remix_count(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];

    setup_unit(&sim, &w, 1260, 500, 12345, calls);
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "classic 1260 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), k_n984_1260,
              "classic 1260 STR count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_WMIN), k_n984_1260,
              "classic 1260 wavy count");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1260, 500, 12345, calls);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "remix 1260 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR),
              k_n984_1260_remix, "remix 1260 STR count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_WMIN),
              k_n984_1260_remix, "remix 1260 wavy count");
    tr_world_free(&w);
}

static void test_repeated_y(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;

    /* First cave vs num985=0: Y=60, Abs<80, two retries, last Y=166. */
    setup_unit(&sim, &w, 840, 500, 12345, calls);
    sim.main_world_surface = -50.0;
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "first Y retry rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), 3,
              "first Y retry three draws");
    c = first_site(&sim.gen_rand, SITE_P15_Y);
    check(c != NULL, "first Y present");
    if (c != NULL) {
        check_i32(c->arg0, 50, "Next((int)surface+100) lo");
        check_i32(c->arg1, 200, "Next(UnderworldLayer-100) hi");
        check_i32(c->result_i32, 60, "first Y=60");
    }
    tr_world_free(&w);

    /* Two caves, Y band span 50 < 80: cave0 one draw, cave1 hits 100 limit. */
    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "100-limit rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y),
              1 + k_cave1_y_draws, "Y draws 1+101");
    check_i32(k_pass_y_total_two, 1 + k_cave1_y_draws, "literal 1+101");
    c = first_site(&sim.gen_rand, SITE_P15_Y);
    check(c != NULL, "cave0 Y present");
    if (c != NULL)
        check_i32(c->result_i32, k_pass_y0, "cave0 Y=153");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), 2,
              "two caves STR");
    tr_world_free(&w);
}

static void test_both_halves_and_pass_first_tiles(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK, "halves rc");
    c = first_site(&sim.gen_rand, SITE_P15_STEPS);
    check(c != NULL, "steps0 present");
    if (c != NULL)
        check_i32(c->result_i32, k_pass_steps0, "steps0=402");
    c = first_site(&sim.gen_rand, SITE_P15_STR);
    check(c != NULL, "str0 present");
    if (c != NULL)
        check_i32(c->result_i32, k_pass_str0, "str0=3");
    expect_kills(k_pass_first4, 4, 0, "pass first column right-going");
    check(g_kill_n > 4, "second cave also killed");
    /* Second cave startX = 1200-80 = 1120, go left: some kill x < 1120. */
    {
        int32_t i;
        int found_left = 0;

        for (i = 0; i < g_kill_n; i++) {
            if (g_kills[i].x > 1000 && g_kills[i].x < 1120) {
                found_left = 1;
                break;
            }
        }
        check(found_left, "right-half cave walks left of 1120");
    }
    print_kills("pass1200-first8", 8);
    print_rng_seq("pass1200-head", &sim.gen_rand, 8);
    check_u64(sim.main_rand.draw_count, 0, "pass main unused");
    tr_world_free(&w);
}

static void test_wavy_geometry(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t n_right;
    int32_t i;
    int32_t amp_n;
    int32_t freq_n;

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, 12.0, 1.0, 5, -1),
              TR_WG15_OK, "right ramp5 rc");
    n_right = (int32_t)(sizeof(k_right_ramp5) / sizeof(k_right_ramp5[0]));
    check_i32(g_kill_n, n_right, "right ramp5 kill count");
    expect_kills(k_right_ramp5, n_right, 0, "right ramp5 tiles");
    expect_call(&sim.gen_rand, 0, SITE_P15_WMIN, (uint8_t)TR_RNG_OP_NEXT_MAX,
                2, 0, "setup Next(2) wmin");
    expect_call(&sim.gen_rand, 1, SITE_P15_WMAX, (uint8_t)TR_RNG_OP_NEXT_MAX,
                11, 0, "setup Next(11) wmax");
    expect_call(&sim.gen_rand, 2, SITE_P15_WRAMP, (uint8_t)TR_RNG_OP_NEXT_MAX,
                2, 0, "setup Next(2) wramp");
    expect_call(&sim.gen_rand, 3, SITE_P15_SLOPE, (uint8_t)TR_RNG_OP_NEXT_DOUBLE,
                0, 0, "setup NextDouble slope");
    check_u64(sim.gen_rand.call_count, 4, "ramp5 no wave rng");
    print_kills("right-ramp5", n_right);
    print_rng_seq("right-ramp5", &sim.gen_rand, 4);
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 70, 40, 12.0, 1.0, 5, -1),
              TR_WG15_OK, "left ramp5 rc");
    check_i32(g_kill_n, n_right, "left ramp5 kill count");
    expect_kills(k_left_ramp5, n_right, 0, "left ramp5 tiles");
    print_kills("left-ramp5", 8);
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, 12.0, 1.0, 20, -1),
              TR_WG15_OK, "wave20 rc");
    expect_kills(k_right_ramp5, n_right, 0, "wave20 ramp start prefix");
    /* i=8 is first middle column at x=49, after 4+6+8+10+12+14+15+15 = 84. */
    expect_kills(k_wave20_mid, 15, 84, "wave20 first middle column");
    /* i=12 first ramp-end column at x=53: 84+15*4 = 144. */
    expect_kills(k_ramp_end_first, 13, 144, "wave20 first ramp-end column");
    expect_kills(k_ramp_end_last, 2, g_kill_n - 2, "wave20 last column");
    amp_n = (int32_t)count_site(&sim.gen_rand, SITE_P15_AMP);
    freq_n = (int32_t)count_site(&sim.gen_rand, SITE_P15_FREQ);
    check_i32(amp_n, 4, "four middle amp draws");
    check_i32(freq_n, 4, "four middle freq draws");
    check_u64(sim.gen_rand.call_count, 12, "4 setup + 8 wave");
    check_i32((int32_t)sim.gen_rand.calls[4].site, SITE_P15_AMP,
              "first middle amp before freq");
    check_i32((int32_t)sim.gen_rand.calls[5].site, SITE_P15_FREQ,
              "first middle freq after amp");
    print_rng_seq("wave20", &sim.gen_rand, 12);
    tr_world_free(&w);

    /* Ramp widths: first column 4, last column 2, never PlaceTile. */
    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, 12.0, 1.0, 20, -1),
              TR_WG15_OK, "width probe rc");
    check_i32(g_kills[0].x, 41, "ramp start x");
    check_i32(g_kills[3].x, 41, "ramp start four tiles");
    check(g_kills[4].x != 41, "ramp start width not 5");
    check_i32(g_kills[g_kill_n - 1].x, 60, "ramp end last x");
    check_i32(g_kills[g_kill_n - 2].x, 60, "ramp end two tiles");
    for (i = 0; i < g_kill_n; i++)
        check(g_kills[i].x >= 20 && g_kills[i].x < 80, "in-world x only");
    tr_world_free(&w);
}

static void test_inworld_skips(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t first_n;

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 10, 40, 12.0, 1.0, 15, -1),
              TR_WG15_OK, "inworld right skip rc");
    first_n = (int32_t)(sizeof(k_inworld_first) / sizeof(k_inworld_first[0]));
    check(g_kill_n >= first_n, "inworld some kills");
    expect_kills(k_inworld_first, first_n, 0, "first in-world column x=20");
    check_i32(g_kills[0].x, 20, "skipped x=11..19");
    check_u64(sim.gen_rand.call_count, 4, "skips still consume setup rng");
    print_kills("inworld-right-first11", first_n);
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 80, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 5, 12.0, 1.0, 3, -1),
              TR_WG15_OK, "y skip rc");
    check_i32(g_kill_n, 0, "all y < 20 skipped");
    check_u64(sim.gen_rand.call_count, 4, "y skip still setup rng");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 90, 40, 12.0, 1.0, 15, -1),
              TR_WG15_OK, "inworld left skip rc");
    check(g_kill_n > 0, "left skip eventually in world");
    check_i32(g_kills[0].x, 79, "left first in-world x=79");
    tr_world_free(&w);
}

static void test_nonfinite_and_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;
    double nan = 0.0 / 0.0;
    double inf = 1.0 / 0.0;

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    sim.main_world_surface = 150.0; /* y_lo=250 > y_hi=200 */
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG_ERR_RANGE,
              "y_lo > y_hi RANGE at Next");
    check_u64(sim.gen_rand.draw_count, 0, "RANGE before any draw");
    check_i32(g_kill_n, 0, "RANGE no tiles");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    sim.main_world_surface = nan;
    check_i32(tr_worldgen_pass_wavy_caves(&sim), TR_WG15_OK,
              "NaN surface conv.i4 then Next");
    c = first_site(&sim.gen_rand, SITE_P15_Y);
    check(c != NULL, "NaN surface still Next");
    if (c != NULL) {
        check_i32(c->arg0, (int32_t)(INT32_MIN + 100), "NaN y_lo exact");
        check_i32(c->arg1, 200, "NaN y_hi still height-300");
    }
    check(sim.gen_rand.draw_count >= 2, "large-span Next two samples");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, inf, nan, 5, -1),
              TR_WG15_OK, "nonfinite wave scalars skip tiles");
    check_i32(g_kill_n, 0, "NaN Y InWorld skip");
    check_u64(sim.gen_rand.call_count, 4, "nonfinite still setup rng");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, 12.0, 1.0, 0, -1),
              TR_WG15_OK, "steps 0");
    check_i32(g_kill_n, 0, "steps 0 no tiles");
    check_u64(sim.gen_rand.call_count, 4, "steps 0 still setup rng");
    tr_world_free(&w);

    setup_unit(&sim, &w, 100, 100, 12345, calls);
    check_i32(tr_worldgen_wavy_caverer(&sim, 40, 40, 12.0, 1.0, 5, 0),
              TR_WG_ERR_UNIMPLEMENTED, "type>=0 PlaceTile unimplemented");
    check_i32(g_kill_n, 0, "PlaceTile path never KillTile");
    check_u64(sim.gen_rand.call_count, 4, "type>=0 after setup rng");
    tr_world_free(&w);
}

static void test_paired_errors(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t prior_y;
    int32_t prior_str;
    int32_t prior_kills;
    uint64_t prior_draws;
    int rc;

    /* Shared prefix: cave0 Y + args + wavy setup + three successful tiles. */
    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    kill_program(3, TR_WG15_CS_EXCEPTION);
    rc = tr_worldgen_pass_wavy_caves(&sim);
    check_i32(rc, TR_WG15_OK, "CS_EXCEPTION caught, pass continues");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), k_pass_y_total_two,
              "caught: next cave Y draws run");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), 2,
              "caught: next cave STR runs");
    expect_kills(k_pass_first4, 4, 0, "caught: fourth kill is the throw site");
    check(g_kill_n > 4, "caught: later cave still kills");
    print_kills("caught-cs-first4", 4);
    print_rng_seq("caught-cs-head", &sim.gen_rand, 8);
    tr_world_free(&w);

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    kill_program(3, TR_WG_ERR_UNIMPLEMENTED);
    rc = tr_worldgen_pass_wavy_caves(&sim);
    check_i32(rc, TR_WG_ERR_UNIMPLEMENTED, "UNIMPLEMENTED propagates");
    prior_y = (int32_t)count_site(&sim.gen_rand, SITE_P15_Y);
    prior_str = (int32_t)count_site(&sim.gen_rand, SITE_P15_STR);
    prior_kills = g_kill_n;
    prior_draws = sim.gen_rand.draw_count;
    check_i32(prior_y, 1, "unimpl: no next cave Y");
    check_i32(prior_str, 1, "unimpl: no next cave STR");
    check_i32(prior_kills, 4, "unimpl: stop at failing tile");
    expect_kills(k_pass_first4, 4, 0, "unimpl: identical prior tiles");
    print_kills("unimpl-first4", 4);
    print_rng_seq("unimpl-head", &sim.gen_rand, 8);
    tr_world_free(&w);

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    kill_program(3, TR_WG_ERR_INVAL);
    rc = tr_worldgen_pass_wavy_caves(&sim);
    check_i32(rc, TR_WG_ERR_INVAL, "INVAL propagates");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), 1,
              "INVAL no next cave");
    check_i32(g_kill_n, 4, "INVAL keeps prior tiles");
    check_u64(sim.gen_rand.draw_count, prior_draws, "INVAL same draws as unimpl");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    kill_program(3, TR_WG_ERR_RANGE);
    rc = tr_worldgen_pass_wavy_caves(&sim);
    check_i32(rc, TR_WG_ERR_RANGE, "RANGE from kill propagates");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_STR), 1,
              "RANGE no next cave");
    check_i32(g_kill_n, 4, "RANGE keeps prior tiles");
    tr_world_free(&w);

    setup_unit(&sim, &w, 1200, 500, 12345, calls);
    kill_program(3, TR_WG_ERR_OVERFLOW);
    rc = tr_worldgen_pass_wavy_caves(&sim);
    check_i32(rc, TR_WG_ERR_OVERFLOW, "OVERFLOW from kill propagates");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P15_Y), 1,
              "OVERFLOW no next cave");
    check_i32(g_kill_n, 4, "OVERFLOW keeps prior tiles");
    expect_kills(k_pass_first4, 4, 0, "OVERFLOW identical prior tiles");
    tr_world_free(&w);

    /* Mapping a negative error to CS_EXCEPTION would continue the outer loop. */
    check(prior_y == 1, "negative errors must not be caught");
}

static void test_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_rng_call_t ca[UNIT_CALL_CAP];
    tr_rng_call_t cb[UNIT_CALL_CAP];
    int32_t i;

    setup_unit(&a, &wa, 100, 100, 99, ca);
    setup_unit(&b, &wb, 100, 100, 99, cb);
    check_i32(tr_worldgen_wavy_caverer(&a, 40, 40, 12.0, 1.0, 20, -1),
              TR_WG15_OK, "det a");
    check_i32(tr_worldgen_wavy_caverer(&b, 40, 40, 12.0, 1.0, 20, -1),
              TR_WG15_OK, "det b");
    check_u64(a.gen_rand.call_count, b.gen_rand.call_count, "det call count");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "det draw count");
    check_u64(a.gen_rand.digest, b.gen_rand.digest, "det digest");
    for (i = 0; i < (int32_t)a.gen_rand.call_count && i < 32; i++) {
        check_i32((int32_t)a.gen_rand.calls[i].site,
                  (int32_t)b.gen_rand.calls[i].site, "det site");
        check_i32(a.gen_rand.calls[i].result_i32, b.gen_rand.calls[i].result_i32,
                  "det result");
    }
    tr_world_free(&wa);
    tr_world_free(&wb);
}

int main(void)
{
    test_literals();
    test_dont_starve_false();
    test_inval_null();
    test_num984_zero_one();
    test_remix_count();
    test_repeated_y();
    test_both_halves_and_pass_first_tiles();
    test_wavy_geometry();
    test_inworld_skips();
    test_nonfinite_and_range();
    test_paired_errors();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL wavy caves unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit wavy_caves\n");
    return 0;
}
