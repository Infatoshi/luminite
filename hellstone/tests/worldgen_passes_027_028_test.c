#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_027_shinies.h"
#include "terraria/worldgen_pass_028_webs.h"

#define B027 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b027"
#define B028 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b028"
#define B029 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b029"

enum {
    SITE_P27_DRUNK = 27000,
    SITE_P27_X = 27001,
    SITE_P27_Y_CU1 = 27002,
    SITE_P27_STR_CU1 = 27003,
    SITE_P27_STEPS_CU1 = 27004,
    SITE_P27_Y_AG1 = 27020,
    SITE_P27_Y_AG2 = 27023,
    SITE_P27_Y_AU1 = 27029,
    SITE_P27_Y_AU2 = 27032,
    SITE_P27_Y_DRUNK_EVIL = 27035,
    SITE_P27_Y_EVIL = 27038,
    SITE_P28_X = 28000,
    SITE_P28_Y = 28001,
    SITE_P28_DIR = 28002,
    SITE_P28_STR = 28003,
    SITE_P28_STEPS = 28004,
    SITE_TR_VEL_X = 805,
    UNIT_CALL_CAP = 262144,
    UNIT_W = 300,
    UNIT_H = 300
};

static tr_rng_call_t g_calls[UNIT_CALL_CAP];
static int32_t g_mcave_x[TR_WG_MCAVE_CAP];
static int32_t g_mcave_y[TR_WG_MCAVE_CAP];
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
            w->wall_type[id] = 0;
            if (active)
                w->state[id].bits |= TR_STATE_ACTIVE;
            else
                w->state[id].bits &= ~TR_STATE_ACTIVE;
        }
    }
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active, uint16_t wall)
{
    size_t id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int32_t count_type(const tr_world_t *w, uint16_t type)
{
    int32_t n = 0;
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tr_tile_id(w, x, y)] == type)
                n++;
        }
    }
    return n;
}

static int32_t count_type_xband(const tr_world_t *w, uint16_t type, int32_t x0,
                                int32_t x1)
{
    int32_t n = 0;
    int32_t x;
    int32_t y;
    for (x = x0; x <= x1; x++) {
        if (x < 0 || x >= w->width)
            continue;
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tr_tile_id(w, x, y)] == type)
                n++;
        }
    }
    return n;
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    memset(g_mcave_x, 0, sizeof(g_mcave_x));
    memset(g_mcave_y, 0, sizeof(g_mcave_y));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 60.0;
    sim->main_rock_layer = 100.0;
    sim->gen_world_surface = 60.0;
    sim->gen_world_surface_low = 40.0;
    sim->gen_world_surface_high = 70.0;
    sim->gen_rock_layer = 100.0;
    sim->gen_rock_layer_low = 90.0;
    sim->gen_rock_layer_high = 120.0;
    sim->copper = 7;
    sim->iron = 6;
    sim->silver = 9;
    sim->gold = 8;
    sim->m_cave_x = g_mcave_x;
    sim->m_cave_y = g_mcave_y;
    sim->m_cave_cap = TR_WG_MCAVE_CAP;
    sim->num_mcaves = 0;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, g_calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
    int32_t copper;
    int32_t iron;
    int32_t silver;
    int32_t gold;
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
    s->copper = sim->copper;
    s->iron = sim->iron;
    s->silver = sim->silver;
    s->gold = sim->gold;
}

static int snap_eq(const snap_t *a, const snap_t *b)
{
    return memcmp(a->tiles, b->tiles, 16) == 0
        && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws
        && a->gen_state == b->gen_state
        && a->main_state == b->main_state
        && a->gen_digest == b->gen_digest
        && a->main_digest == b->main_digest
        && a->copper == b->copper
        && a->iron == b->iron
        && a->silver == b->silver
        && a->gold == b->gold;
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

static int32_t wrap_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static void test_counts(void)
{
    int32_t area = wrap_mul(4200, 1200);
    int32_t uarea = wrap_mul(UNIT_W, UNIT_H);

    check_i32(area, 5040000, "classic area 4200*1200");
    check_i32(tr_f64_to_i32((double)area * 6E-05), 302, "shinies cu1");
    check_i32(tr_f64_to_i32((double)area * 8E-05), 403, "shinies cu2");
    check_i32(tr_f64_to_i32((double)area * 0.0002), 1008, "shinies cu3");
    check_i32(tr_f64_to_i32((double)area * 3E-05), 151, "shinies fe1");
    check_i32(tr_f64_to_i32((double)area * 2.6E-05), 131, "shinies ag1");
    check_i32(tr_f64_to_i32((double)area * 0.00015), 755, "shinies ag2");
    check_i32(tr_f64_to_i32((double)area * 0.00017), 856, "shinies ag3");
    check_i32(tr_f64_to_i32((double)area * 0.00012), 604, "shinies au");
    check_i32(tr_f64_to_i32((double)area * 2.25E-05), 113, "shinies classic evil");
    check_i32(tr_f64_to_i32((double)area * 4.25E-05), 214, "shinies remix evil");
    check_i32(tr_f64_to_i32((double)area * 2.25E-05 / 2.0), 56,
              "shinies drunk extra");
    check_i32(tr_f64_to_i32((double)area * 0.0006), 3023, "webs count");
    check_i32(tr_f64_to_i32((double)uarea * 6E-05), 5, "unit cu1");
    check_i32(tr_f64_to_i32((double)uarea * 2.25E-05 / 2.0), 1,
              "unit drunk extra");
    check_i32(tr_f64_to_i32((double)uarea * 4.25E-05), 3, "unit remix evil");
    check_i32(tr_f64_to_i32((double)uarea * 2.25E-05), 2, "unit classic evil");
    check_i32(tr_f64_to_i32(70.9), 70, "cast worldSurfaceHigh");
    check_i32((int32_t)((uint32_t)tr_f64_to_i32(40.9) + (uint32_t)(-20)), 20,
              "gold2 (int)low-20");
    check_i32((int32_t)((uint32_t)tr_f64_to_i32(100.9) + (uint32_t)(-100)), 0,
              "remix silver (int)rock-100");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_shinies(NULL) == TR_WG_ERR_INVAL, "p27 null");
    check(tr_worldgen_pass_webs(NULL) == TR_WG_ERR_INVAL, "p28 null");

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_ERR_INVAL, "p27 null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "p27 null liquid rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "p27 null liquid atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_low = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_ERR_RANGE, "p27 nan low");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "p27 nan low atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_low = 80.0;
    sim.gen_world_surface_high = 70.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_ERR_RANGE, "p27 y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "p27 y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_high = 70.0;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_webs(&sim) == TR_WG_ERR_RANGE, "p28 y min > max");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "p28 y min > max atomic");
    tr_world_free(&w);

    setup_unit(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_high = NAN;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_webs(&sim) == TR_WG_ERR_RANGE, "p28 nan high");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "p28 nan high atomic");
    tr_world_free(&w);
}

static int32_t reroll_count(int32_t area)
{
    return tr_f64_to_i32((double)area * 6E-05)
        + tr_f64_to_i32((double)area * 8E-05)
        + tr_f64_to_i32((double)area * 0.0002)
        + tr_f64_to_i32((double)area * 3E-05)
        + tr_f64_to_i32((double)area * 8E-05)
        + tr_f64_to_i32((double)area * 0.0002)
        + tr_f64_to_i32((double)area * 2.6E-05)
        + tr_f64_to_i32((double)area * 0.00015)
        + tr_f64_to_i32((double)area * 0.00017)
        + tr_f64_to_i32((double)area * 0.00012)
        + tr_f64_to_i32((double)area * 0.00012);
}

static void test_shinies_classic_remix_drunk(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t area = wrap_mul(UNIT_W, UNIT_H);
    int32_t n_reroll = reroll_count(area);
    int32_t n_evil_c = tr_f64_to_i32((double)area * 2.25E-05);
    int32_t n_evil_r = tr_f64_to_i32((double)area * 4.25E-05);
    int32_t n_drunk = tr_f64_to_i32((double)area * 2.25E-05 / 2.0);
    const tr_rng_call_t *c;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_OK, "p27 classic rc");
    check_u64(sim.main_rand.draw_count, 0, "p27 classic main unused");
    check(!sim.gen_rand.overflow, "p27 classic no overflow");
    expect_range(&sim.gen_rand, SITE_P27_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 UNIT_W, "p27 Next(0,maxX)");
    expect_range(&sim.gen_rand, SITE_P27_Y_CU1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 40,
                 70, "p27 cu1 Y");
    expect_range(&sim.gen_rand, SITE_P27_STR_CU1, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 3, 6, "p27 cu1 str");
    expect_range(&sim.gen_rand, SITE_P27_STEPS_CU1, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 2, 6, "p27 cu1 steps");
    expect_range(&sim.gen_rand, SITE_P27_Y_AG1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 70,
                 120, "p27 classic silver1 Y");
    expect_range(&sim.gen_rand, SITE_P27_Y_AG2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 90,
                 UNIT_H, "p27 classic silver2 Y");
    expect_range(&sim.gen_rand, SITE_P27_Y_AU1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 90,
                 UNIT_H, "p27 classic gold1 Y");
    expect_range(&sim.gen_rand, SITE_P27_Y_AU2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 20, "p27 gold2 Y (int)low-20");
    expect_range(&sim.gen_rand, SITE_P27_Y_EVIL, (uint8_t)TR_RNG_OP_NEXT_RANGE,
                 100, UNIT_H, "p27 classic evil Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_DRUNK), 0,
              "classic no drunk reroll");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_Y_DRUNK_EVIL), 0,
              "classic no drunk extra");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_Y_EVIL), n_evil_c,
              "classic evil count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_X), n_reroll + n_evil_c,
              "classic X count");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) > 0u, "p27 calls TileRunner");
    check_i32(count_type(&w, 204), 0, "classic corruption no crimtane extra");
    check(count_type(&w, 22) > 0, "classic corruption places demonite");
    check_i32(sim.copper, 7, "classic copper field stays");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.crimson = true;
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_OK, "p27 classic crimson rc");
    check(count_type(&w, 204) > 0, "classic crimson places crimtane");
    check_i32(count_type(&w, 22), 0, "classic crimson no demonite");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.identity.remix = true;
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_OK, "p27 remix rc");
    expect_range(&sim.gen_rand, SITE_P27_Y_AG1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 50, "p27 remix silver1 Y rock-100,maxY-250");
    expect_range(&sim.gen_rand, SITE_P27_Y_AG2, (uint8_t)TR_RNG_OP_NEXT_RANGE, 60,
                 100, "p27 remix silver2 Y worldSurface,rockLayer");
    expect_range(&sim.gen_rand, SITE_P27_Y_AU1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 60,
                 100, "p27 remix gold1 Y");
    expect_range(&sim.gen_rand, SITE_P27_Y_EVIL, (uint8_t)TR_RNG_OP_NEXT_RANGE, 60,
                 100, "p27 remix evil Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_Y_EVIL), n_evil_r,
              "remix evil count 4.25E-05");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_X), n_reroll + n_evil_r,
              "remix X count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_DRUNK), 0,
              "remix no drunk reroll");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.identity.drunk = true;
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_OK, "p27 drunk rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_DRUNK), n_reroll,
              "drunk Next(2) per ore patch");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_Y_DRUNK_EVIL),
              n_drunk * 2, "drunk extra two loops");
    expect_range(&sim.gen_rand, SITE_P27_DRUNK, (uint8_t)TR_RNG_OP_NEXT_MAX, 2, 0,
                 "drunk Next(2)");
    c = first_site(&sim.gen_rand, SITE_P27_DRUNK);
    check(c != NULL && sim.gen_rand.calls != NULL, "drunk first call");
    if (c != NULL && sim.gen_rand.calls != NULL && sim.gen_rand.call_count > 1) {
        check_i32((int32_t)sim.gen_rand.calls[0].site, SITE_P27_DRUNK,
                  "drunk reroll before X");
        check_i32((int32_t)sim.gen_rand.calls[1].site, SITE_P27_X,
                  "drunk X after reroll");
    }
    check(sim.copper == 7 || sim.copper == 166, "drunk copper 7 or 166");
    check(sim.iron == 6 || sim.iron == 167, "drunk iron 6 or 167");
    check(sim.silver == 9 || sim.silver == 168, "drunk silver 9 or 168");
    check(sim.gold == 8 || sim.gold == 169, "drunk gold 8 or 169");
    check(count_type(&w, 204) > 0 && count_type(&w, 22) > 0,
          "drunk extra places both evils");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 12345);
    fill(&w, 1, 1);
    sim.identity.remix = true;
    sim.identity.drunk = true;
    check(tr_worldgen_pass_shinies(&sim) == TR_WG_OK, "p27 remix+drunk rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_DRUNK), n_reroll,
              "remix+drunk rerolls");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P27_Y_EVIL), n_evil_r,
              "remix+drunk evil count");
    expect_range(&sim.gen_rand, SITE_P27_Y_AG1, (uint8_t)TR_RNG_OP_NEXT_RANGE, 0,
                 50, "remix+drunk still remix silver Y");
    tr_world_free(&w);
}

static void carve_pocket(tr_world_t *w, int32_t x0, int32_t x1, int32_t y)
{
    int32_t x;
    for (x = x0; x <= x1; x++)
        set_tile(w, x, y, 0, 0, 0);
}

static void test_webs_scans_and_mcaves(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t area;
    int32_t count;
    int found_pos = 0;
    int found_neg = 0;
    int seed;

    setup_unit(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_high = 25.0;
    sim.gen_world_surface_low = 10.0;
    sim.main_world_surface = 10.0;
    area = wrap_mul(80, 80);
    count = tr_f64_to_i32((double)area * 0.0006);
    check_i32(count, 3, "webs 80x80 count");
    check(tr_worldgen_pass_webs(&sim) == TR_WG_OK, "p28 solid rc");
    check_u64(sim.main_rand.draw_count, 0, "p28 main unused");
    expect_range(&sim.gen_rand, SITE_P28_X, (uint8_t)TR_RNG_OP_NEXT_RANGE, 20,
                 60, "p28 Next(20, maxX-20)");
    expect_range(&sim.gen_rand, SITE_P28_Y, (uint8_t)TR_RNG_OP_NEXT_RANGE, 25,
                 60, "p28 Next((int)worldSurfaceHigh, maxY-20)");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P28_X), count,
              "p28 draws X every iter");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P28_DIR), 0,
              "solid skips direction");
    check_i32(count_type(&w, 51), 0, "solid places no cobweb");
    tr_world_free(&w);

    setup_unit(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_high = 25.0;
    sim.gen_world_surface_low = 10.0;
    sim.main_world_surface = 100.0;
    sim.num_mcaves = 1;
    g_mcave_x[0] = 12;
    g_mcave_y[0] = 50;
    carve_pocket(&w, 11, 18, 50);
    check(tr_worldgen_pass_webs(&sim) == TR_WG_OK, "p28 below surface no wall");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P28_X), 3,
              "p28 still draws X when mCave replaces");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P28_DIR), 0,
              "y<=worldSurface wall==0 skips body");
    tr_world_free(&w);

    setup_unit(&sim, &w, 80, 80, 12345);
    fill(&w, 1, 1);
    sim.gen_world_surface_high = 25.0;
    sim.gen_world_surface_low = 10.0;
    sim.main_world_surface = 100.0;
    sim.num_mcaves = 1;
    g_mcave_x[0] = 12;
    g_mcave_y[0] = 50;
    carve_pocket(&w, 11, 18, 50);
    {
        int32_t xw;
        for (xw = 11; xw <= 18; xw++)
            set_tile(&w, xw, 50, 0, 0, 5);
    }
    check(tr_worldgen_pass_webs(&sim) == TR_WG_OK, "p28 below surface wall");
    check((int32_t)count_site(&sim.gen_rand, SITE_P28_DIR) >= 1,
          "wall>0 enters even when y<=worldSurface");
    expect_range(&sim.gen_rand, SITE_P28_DIR, (uint8_t)TR_RNG_OP_NEXT_MAX, 2, 0,
                 "p28 Next(2) direction");
    expect_range(&sim.gen_rand, SITE_P28_STR, (uint8_t)TR_RNG_OP_NEXT_RANGE, 4,
                 11, "p28 Next(4,11)");
    expect_range(&sim.gen_rand, SITE_P28_STEPS, (uint8_t)TR_RNG_OP_NEXT_RANGE, 2,
                 4, "p28 Next(2,4)");
    check(count_type(&w, 51) > 0, "wall path places cobweb");
    tr_world_free(&w);

    for (seed = 1; seed <= 80; seed++) {
        int32_t left;
        int32_t right;
        const tr_rng_call_t *d;
        setup_unit(&sim, &w, 80, 80, seed);
        fill(&w, 1, 1);
        sim.gen_world_surface_high = 25.0;
        sim.gen_world_surface_low = 10.0;
        sim.main_world_surface = 10.0;
        sim.num_mcaves = 1;
        g_mcave_x[0] = 12;
        g_mcave_y[0] = 50;
        carve_pocket(&w, 11, 18, 50);
        check(tr_worldgen_pass_webs(&sim) == TR_WG_OK, "p28 dir hunt rc");
        d = first_site(&sim.gen_rand, SITE_P28_DIR);
        left = count_type_xband(&w, 51, 10, 13);
        right = count_type_xband(&w, 51, 16, 20);
        if (d != NULL && d->result_i32 == 0) {
            if (left > 0)
                found_neg = 1;
        } else if (d != NULL) {
            if (right > 0)
                found_pos = 1;
        }
        tr_world_free(&w);
        if (found_pos && found_neg)
            break;
    }
    check(found_pos, "found +1 horizontal scan");
    check(found_neg, "found -1 horizontal scan");
}

static void test_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    snap_t sa;
    snap_t sb;

    setup_unit(&a, &wa, UNIT_W, UNIT_H, 99);
    fill(&wa, 1, 1);
    a.identity.remix = true;
    a.identity.drunk = true;
    check(tr_worldgen_pass_shinies(&a) == TR_WG_OK, "p27 det a");
    take_snap(&a, &sa);
    tr_world_free(&wa);

    setup_unit(&b, &wb, UNIT_W, UNIT_H, 99);
    fill(&wb, 1, 1);
    b.identity.remix = true;
    b.identity.drunk = true;
    check(tr_worldgen_pass_shinies(&b) == TR_WG_OK, "p27 det b");
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "p27 remix+drunk repeated determinism");
    tr_world_free(&wb);

    setup_unit(&a, &wa, 80, 80, 99);
    fill(&wa, 1, 1);
    a.num_mcaves = 2;
    g_mcave_x[0] = 12;
    g_mcave_y[0] = 50;
    g_mcave_x[1] = 40;
    g_mcave_y[1] = 55;
    carve_pocket(&wa, 11, 18, 50);
    carve_pocket(&wa, 38, 45, 55);
    a.gen_world_surface_high = 25.0;
    a.gen_world_surface_low = 10.0;
    a.main_world_surface = 10.0;
    check(tr_worldgen_pass_webs(&a) == TR_WG_OK, "p28 det a");
    take_snap(&a, &sa);
    tr_world_free(&wa);

    setup_unit(&b, &wb, 80, 80, 99);
    fill(&wb, 1, 1);
    b.num_mcaves = 2;
    g_mcave_x[0] = 12;
    g_mcave_y[0] = 50;
    g_mcave_x[1] = 40;
    g_mcave_y[1] = 55;
    carve_pocket(&wb, 11, 18, 50);
    carve_pocket(&wb, 38, 45, 55);
    b.gen_world_surface_high = 25.0;
    b.gen_world_surface_low = 10.0;
    b.main_world_surface = 10.0;
    check(tr_worldgen_pass_webs(&b) == TR_WG_OK, "p28 det b");
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "p28 mcave repeated determinism");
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
    test_shinies_classic_remix_drunk();
    test_webs_scans_and_mcaves();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit shinies webs remix drunk scans\n");

    if (run_boundary(27, B027, B028, tr_worldgen_pass_shinies,
                     "shinies b027->b028") != 0)
        return 1;
    if (run_boundary(28, B028, B029, tr_worldgen_pass_webs,
                     "webs b028->b029") != 0)
        return 1;

    printf("oracle_rng_transcript_comparison=UNAVAILABLE\n");
    return 0;
}
