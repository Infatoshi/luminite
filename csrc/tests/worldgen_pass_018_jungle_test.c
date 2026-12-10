#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/unified_random.h"
#include "terraria/world.h"
#include "terraria/worldgen_mud_wall_runner.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_pass_018_jungle.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_TR_VEL_X = 805,
    SITE_TR_VEL_Y = 806,
    SITE_P18_MOVE_X = 1800,
    SITE_P18_MOVE_Y = 1801,
    SITE_P18_MUD_STR = 1802,
    SITE_P18_MUD_STEPS = 1803,
    SITE_P18_GEM_DX = 1804,
    SITE_P18_GEM_DY = 1805,
    SITE_P18_GEM_STR = 1806,
    SITE_P18_GEM_STEPS = 1807,
    SITE_P18_GEM_TYPE = 1808,
    SITE_P18_CENTER_STR = 1809,
    SITE_P18_TUN_WIDTH = 1810,
    SITE_P18_TUN_VX = 1811,
    SITE_P18_TUN_VY = 1812,
    SITE_P18_TUN_WJIT = 1813,
    SITE_P18_TUN_THRESH = 1814,
    SITE_P18_TUN_BRANCH = 1815,
    SITE_P18_TUN_DIR = 1816,
    SITE_P18_TUN_BR_STR = 1817,
    SITE_P18_TUN_BR_STEPS = 1818,
    SITE_P18_TUN_AY = 1819,
    SITE_P18_TUN_AX = 1820,
    SITE_P18_TUN_AX_L = 1821,
    SITE_P18_TUN_AX_R = 1822,
    SITE_P18_HOLE_X = 1823,
    SITE_P18_HOLE_Y = 1824,
    SITE_P18_HOLE_XR = 1825,
    SITE_P18_HOLE_YR = 1826,
    SITE_P18_FIN_DX = 1827,
    SITE_P18_FIN_DY = 1828,
    SITE_P18_FIN_STR = 1829,
    SITE_P18_FIN_STEPS = 1830,
    UNIT_W = 80,
    UNIT_H = 80,
    HOLE_W = 48,
    HOLE_H = 240,
    WIDE_W = 4200,
    WIDE_H = 80,
    TR_CAP = 4096,
    MWR_CAP = 4096,
    KILL_CAP = 65536,
    UNIT_CALL_CAP = 65536,
    TR_TILE_STONE = 1,
    TR_TILE_MUD = 59,
    TR_WALL_MUD_UNSAFE = 15,
    TR_WALL_JUNGLE_UNSAFE = 64
};

_Static_assert(TR_WG15_OK == 0, "TR_WG15_OK is 0");
_Static_assert(TR_WG15_CS_EXCEPTION == 1, "TR_WG15_CS_EXCEPTION is positive 1");
_Static_assert(TR_WG_ERR_INVAL == -1, "INVAL is negative");
_Static_assert(TR_WG_ERR_UNIMPLEMENTED == -3, "UNIMPLEMENTED is negative");
_Static_assert(TR_WG_ERR_RANGE == -4, "RANGE is negative");

/*
 * Independent C# JunglePass world-size formulas. Not taken from
 * tr_worldgen_pass_jungle. worldScale = (double)maxTilesX / 4200.0 * 1.5.
 * Gems: (double)i < 6.0 * worldScale
 * Holes: i < maxTilesX / 4
 * Finishing mud: (double)i <= 20.0 * worldScale
 * Searches: (double)i <= 10.0 * worldScale
 * Negative inner: (double)i < 8.0 * worldScale
 * Stone: (double)i <= 300.0 * worldScale
 * Center Next((int)(400.0 * worldScale), (int)(600.0 * worldScale))
 * Margin (int)(25.0 * worldScale)
 */
static const int32_t k_gem_4200 = 9;
static const int32_t k_hole_4200 = 1050;
static const int32_t k_mud_4200 = 31;
static const int32_t k_search_4200 = 16;
static const int32_t k_neg_4200 = 12;
static const int32_t k_stone_4200 = 451;
static const int32_t k_center_lo_4200 = 600;
static const int32_t k_center_hi_4200 = 900;
static const int32_t k_margin_4200 = 37;

static const int32_t k_gem_6400 = 14;
static const int32_t k_hole_6400 = 1600;
static const int32_t k_mud_6400 = 46;
static const int32_t k_search_6400 = 23;
static const int32_t k_neg_6400 = 19;
static const int32_t k_stone_6400 = 686;

static const int32_t k_gem_8400 = 18;
static const int32_t k_hole_8400 = 2100;
static const int32_t k_mud_8400 = 61;
static const int32_t k_search_8400 = 31;
static const int32_t k_neg_8400 = 24;
static const int32_t k_stone_8400 = 901;

static const int32_t k_gem_80 = 1;
static const int32_t k_hole_80 = 20;
static const int32_t k_mud_80 = 1;
static const int32_t k_search_80 = 1;
static const int32_t k_neg_80 = 1;
static const int32_t k_stone_80 = 9;

static const int32_t k_gem_48 = 1;
static const int32_t k_hole_48 = 12;
static const int32_t k_mud_48 = 1;
static const int32_t k_search_48 = 1;
static const int32_t k_neg_48 = 1;
static const int32_t k_stone_48 = 6;

static const int32_t k_seed = 12345;
static const int32_t k_b018_jungle_x = 0;
static const int32_t k_b019_jungle_x = 633;

typedef struct {
    int32_t i;
    int32_t j;
    int32_t steps;
    int32_t type;
    int32_t ignore;
    double strength;
    double speed_x;
    double speed_y;
    int add_tile;
    int no_y_change;
    int over_ride;
    int mud_wall;
    int32_t jungle_x;
    int32_t vel_x;
    int32_t vel_y;
    uint64_t rng_calls;
} tr_rec_t;

typedef struct {
    int32_t i;
    int32_t j;
    int mud_wall;
    int32_t jungle_x;
    uint64_t rng_calls;
} mwr_rec_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t jungle_x;
    uint64_t rng_calls;
    uint32_t last_site;
} kill_rec_t;

static tr_rec_t g_tr[TR_CAP];
static int32_t g_tr_n;
static int g_tr_rc[TR_CAP];
static uint8_t g_tr_rc_set[TR_CAP];
static int g_tr_default_rc;

static mwr_rec_t g_mwr[MWR_CAP];
static int32_t g_mwr_n;
static int g_mwr_rc[MWR_CAP];
static uint8_t g_mwr_rc_set[MWR_CAP];
static int g_mwr_default_rc;

static kill_rec_t g_kill[KILL_CAP];
static int32_t g_kill_n;
static int g_kill_rc[KILL_CAP];
static uint8_t g_kill_rc_set[KILL_CAP];
static int g_kill_default_rc;

static tr_rng_call_t g_calls[UNIT_CALL_CAP];
static int g_fails;

int tr_worldgen_tile_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            double strength, int32_t steps, int32_t type,
                            bool add_tile, double speed_x, double speed_y,
                            bool no_y_change, bool over_ride,
                            int32_t ignore_tile_type)
{
    int32_t vx;
    int32_t vy;
    int rc;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    vx = tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_TR_VEL_X);
    vy = tr_rng_next_range(&sim->gen_rand, -10, 11, SITE_TR_VEL_Y);
    rc = g_tr_default_rc;
    if (g_tr_n < TR_CAP && g_tr_rc_set[g_tr_n])
        rc = g_tr_rc[g_tr_n];
    if (g_tr_n < TR_CAP) {
        g_tr[g_tr_n].i = i;
        g_tr[g_tr_n].j = j;
        g_tr[g_tr_n].steps = steps;
        g_tr[g_tr_n].type = type;
        g_tr[g_tr_n].ignore = ignore_tile_type;
        g_tr[g_tr_n].strength = strength;
        g_tr[g_tr_n].speed_x = speed_x;
        g_tr[g_tr_n].speed_y = speed_y;
        g_tr[g_tr_n].add_tile = add_tile ? 1 : 0;
        g_tr[g_tr_n].no_y_change = no_y_change ? 1 : 0;
        g_tr[g_tr_n].over_ride = over_ride ? 1 : 0;
        g_tr[g_tr_n].mud_wall = sim->mud_wall ? 1 : 0;
        g_tr[g_tr_n].jungle_x = sim->jungle_x;
        g_tr[g_tr_n].vel_x = vx;
        g_tr[g_tr_n].vel_y = vy;
        g_tr[g_tr_n].rng_calls = sim->gen_rand.call_count;
        g_tr_n++;
        return rc;
    }
    g_tr_n++;
    return rc;
}

int tr_worldgen_mud_wall_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    int rc;

    rc = g_mwr_default_rc;
    if (g_mwr_n < MWR_CAP && g_mwr_rc_set[g_mwr_n])
        rc = g_mwr_rc[g_mwr_n];
    if (g_mwr_n < MWR_CAP) {
        g_mwr[g_mwr_n].i = i;
        g_mwr[g_mwr_n].j = j;
        g_mwr[g_mwr_n].mud_wall = (sim != NULL && sim->mud_wall) ? 1 : 0;
        g_mwr[g_mwr_n].jungle_x = sim != NULL ? sim->jungle_x : 0;
        g_mwr[g_mwr_n].rng_calls = sim != NULL ? sim->gen_rand.call_count : 0;
        g_mwr_n++;
        return rc;
    }
    g_mwr_n++;
    return rc;
}

int tr_worldgen_kill_tile_basic(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int rc;
    uint32_t last = 0;

    rc = g_kill_default_rc;
    if (g_kill_n < KILL_CAP && g_kill_rc_set[g_kill_n])
        rc = g_kill_rc[g_kill_n];
    if (sim != NULL && sim->gen_rand.calls != NULL
        && sim->gen_rand.call_count > 0) {
        uint64_t idx = sim->gen_rand.call_count - 1;

        if (idx < sim->gen_rand.call_cap)
            last = sim->gen_rand.calls[idx].site;
    }
    if (g_kill_n < KILL_CAP) {
        g_kill[g_kill_n].x = x;
        g_kill[g_kill_n].y = y;
        g_kill[g_kill_n].jungle_x = sim != NULL ? sim->jungle_x : 0;
        g_kill[g_kill_n].rng_calls = sim != NULL ? sim->gen_rand.call_count : 0;
        g_kill[g_kill_n].last_site = last;
        g_kill_n++;
        return rc;
    }
    g_kill_n++;
    return rc;
}

static void mocks_reset(void)
{
    g_tr_n = 0;
    g_mwr_n = 0;
    g_kill_n = 0;
    g_tr_default_rc = TR_WG_OK;
    g_mwr_default_rc = TR_WG_OK;
    g_kill_default_rc = TR_WG15_OK;
    memset(g_tr_rc_set, 0, sizeof(g_tr_rc_set));
    memset(g_mwr_rc_set, 0, sizeof(g_mwr_rc_set));
    memset(g_kill_rc_set, 0, sizeof(g_kill_rc_set));
}

static void tr_program(int32_t index, int rc)
{
    if (index >= 0 && index < TR_CAP) {
        g_tr_rc[index] = rc;
        g_tr_rc_set[index] = 1;
    }
}

static void mwr_program(int32_t index, int rc)
{
    if (index >= 0 && index < MWR_CAP) {
        g_mwr_rc[index] = rc;
        g_mwr_rc_set[index] = 1;
    }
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

static void check_f64(double got, double want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%.17g want=%.17g\n", name, got, want);
        g_fails++;
    }
}

static int32_t wrap_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t wrap_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static double world_scale(int32_t max_x)
{
    return (double)max_x / 4200.0 * 1.5;
}

static int32_t count_lt(double limit)
{
    int32_t i;
    int32_t n = 0;

    for (i = 0; (double)i < limit; i++)
        n++;
    return n;
}

static int32_t count_le(double limit)
{
    int32_t i;
    int32_t n = 0;

    for (i = 0; (double)i <= limit; i++)
        n++;
    return n;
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

static const tr_rng_call_t *call_at(const tr_rng_stream_t *s, uint64_t i)
{
    if (s->calls == NULL || i >= s->call_count || i >= s->call_cap)
        return NULL;
    return &s->calls[i];
}

static void expect_range(const tr_rng_stream_t *s, uint32_t site, int32_t lo,
                         int32_t hi, const char *name)
{
    const tr_rng_call_t *c = first_site(s, site);

    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->op, (int32_t)TR_RNG_OP_NEXT_RANGE, name);
    check_i32(c->arg0, lo, name);
    check_i32(c->arg1, hi, name);
}

static void fill_cell(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                      uint16_t wall, int active)
{
    size_t id;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return;
    id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill_world(tr_world_t *w, uint16_t type, uint16_t wall, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            fill_cell(w, x, y, type, wall, active);
    }
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->identity.drunk = false;
    sim->identity.remix = false;
    sim->dungeon_side = 1;
    sim->jungle_origin_x = width / 2;
    sim->jungle_x = k_b018_jungle_x;
    sim->left_beach_end = 8;
    sim->right_beach_start = wrap_sub(width, 8);
    sim->main_world_surface = 10000.0;
    sim->main_rock_layer = 20.0;
    sim->gen_world_surface = 10.0;
    sim->mud_wall = false;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, g_calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill_world(w, 0, 0, 0);
    mocks_reset();
}

static int32_t start_y(int32_t max_y, double rock)
{
    return tr_f64_to_i32((double)max_y + rock) / 2;
}

static int32_t count_tr_type(int32_t type)
{
    int32_t i;
    int32_t n = 0;

    for (i = 0; i < g_tr_n && i < TR_CAP; i++) {
        if (g_tr[i].type == type)
            n++;
    }
    return n;
}

static void test_formulas(void)
{
    double s4200 = world_scale(4200);
    double s6400 = world_scale(6400);
    double s8400 = world_scale(8400);
    double s80 = world_scale(80);
    double s48 = world_scale(48);

    check_i32(count_lt(6.0 * s4200), k_gem_4200, "formula gem 4200");
    check_i32(4200 / 4, k_hole_4200, "formula hole 4200");
    check_i32(count_le(20.0 * s4200), k_mud_4200, "formula mud 4200");
    check_i32(count_le(10.0 * s4200), k_search_4200, "formula search 4200");
    check_i32(count_lt(8.0 * s4200), k_neg_4200, "formula neg 4200");
    check_i32(count_le(300.0 * s4200), k_stone_4200, "formula stone 4200");
    check_i32(tr_f64_to_i32(400.0 * s4200), k_center_lo_4200, "formula center lo");
    check_i32(tr_f64_to_i32(600.0 * s4200), k_center_hi_4200, "formula center hi");
    check_i32(tr_f64_to_i32(25.0 * s4200), k_margin_4200, "formula margin 37");

    check_i32(count_lt(6.0 * s6400), k_gem_6400, "formula gem 6400");
    check_i32(6400 / 4, k_hole_6400, "formula hole 6400");
    check_i32(count_le(20.0 * s6400), k_mud_6400, "formula mud 6400");
    check_i32(count_le(10.0 * s6400), k_search_6400, "formula search 6400");
    check_i32(count_lt(8.0 * s6400), k_neg_6400, "formula neg 6400");
    check_i32(count_le(300.0 * s6400), k_stone_6400, "formula stone 6400");

    check_i32(count_lt(6.0 * s8400), k_gem_8400, "formula gem 8400");
    check_i32(8400 / 4, k_hole_8400, "formula hole 8400");
    check_i32(count_le(20.0 * s8400), k_mud_8400, "formula mud 8400");
    check_i32(count_le(10.0 * s8400), k_search_8400, "formula search 8400");
    check_i32(count_lt(8.0 * s8400), k_neg_8400, "formula neg 8400");
    check_i32(count_le(300.0 * s8400), k_stone_8400, "formula stone 8400");

    check_i32(count_lt(6.0 * s80), k_gem_80, "formula gem 80");
    check_i32(80 / 4, k_hole_80, "formula hole 80");
    check_i32(count_le(20.0 * s80), k_mud_80, "formula mud 80");
    check_i32(count_le(10.0 * s80), k_search_80, "formula search 80");
    check_i32(count_lt(8.0 * s80), k_neg_80, "formula neg 80");
    check_i32(count_le(300.0 * s80), k_stone_80, "formula stone 80");

    check_i32(count_lt(6.0 * s48), k_gem_48, "formula gem 48");
    check_i32(48 / 4, k_hole_48, "formula hole 48");
    check_i32(count_le(20.0 * s48), k_mud_48, "formula mud 48");
    check_i32(count_le(10.0 * s48), k_search_48, "formula search 48");
    check_i32(count_lt(8.0 * s48), k_neg_48, "formula neg 48");
    check_i32(count_le(300.0 * s48), k_stone_48, "formula stone 48");

    check(k_gem_6400 != k_gem_4200, "medium gem not standard");
    check(k_gem_8400 != k_gem_4200, "large gem not standard");
    check(k_stone_6400 != k_stone_4200, "medium stone not standard");
    check(k_b018_jungle_x == 0 && k_b019_jungle_x == 633, "JungleX pins");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint16_t *saved;

    check_i32(tr_worldgen_pass_jungle(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_INVAL, "null world");
    check_u64(sim.gen_rand.call_count, 0, "null world zero draws");

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    saved = w.wall_type;
    w.wall_type = NULL;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_INVAL, "null wall_type");
    check_u64(sim.gen_rand.call_count, 0, "null wall zero draws");
    w.wall_type = saved;
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    w.width = 0;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_INVAL, "width 0");
    check_u64(sim.gen_rand.call_count, 0, "width 0 zero draws");
    w.width = UNIT_W;
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_INVAL, "identity max_x 0");
    check_u64(sim.gen_rand.call_count, 0, "identity 0 zero draws");
    tr_world_free(&w);
}

static void test_three_phases(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t i;
    int32_t gem63 = 0;
    int32_t gem65 = 0;
    int32_t gem67 = 0;
    int32_t mud_n = 0;
    const tr_rec_t *central;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "air prefix hole scan");
    check_i32(g_tr_n, 3 + 3 * k_gem_80 + 1, "prefix TR count");
    check_i32(g_mwr_n, 0, "no MWR after wall scan");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_MOVE_X), 3,
              "three move X");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_MOVE_Y), 3,
              "three move Y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_GEM_TYPE), 3 * k_gem_80,
              "three gem phases");
    expect_range(&sim.gen_rand, SITE_P18_MOVE_X,
                 tr_f64_to_i32((double)wrap_sub(0, 100) * world_scale(UNIT_W)),
                 wrap_add(1, tr_f64_to_i32((double)100 * world_scale(UNIT_W))),
                 "move 100 x range uses first phase site");

    for (i = 0; i < g_tr_n && i < TR_CAP; i++) {
        if (g_tr[i].type == TR_TILE_MUD)
            mud_n++;
        if (g_tr[i].type == 63 || g_tr[i].type == 64)
            gem63++;
        if (g_tr[i].type == 65 || g_tr[i].type == 66)
            gem65++;
        if (g_tr[i].type == 67 || g_tr[i].type == 68)
            gem67++;
    }
    check_i32(mud_n, 4, "3 first-pass mud + central");
    check_i32(gem63, k_gem_80, "phase1 gems 63/64");
    check_i32(gem65, k_gem_80, "phase2 gems 65/66");
    check_i32(gem67, k_gem_80, "phase3 gems 67/68");
    check_i32(g_tr[0].type, TR_TILE_MUD, "first TR mud");
    check_f64(g_tr[0].speed_x, 3.0, "phase1 speed +3");
    check_f64(g_tr[0].speed_y, 0.0, "phase1 speed y default");
    check_i32(g_tr[0].mud_wall, 1, "phase1 mud_wall true");
    check_i32(g_tr[1].mud_wall, 0, "gems after clear");
    check_i32(g_tr[1 + k_gem_80].type, TR_TILE_MUD, "phase2 mud");
    check_f64(g_tr[1 + k_gem_80].speed_x, 0.0, "phase2 speed 0");
    check_f64(g_tr[1 + k_gem_80].speed_y, 0.0, "phase2 speed y 0");
    check_i32(g_tr[2 + 2 * k_gem_80].type, TR_TILE_MUD, "phase3 mud");
    check_f64(g_tr[2 + 2 * k_gem_80].speed_x, -3.0, "phase3 speed -3");
    central = &g_tr[3 + 3 * k_gem_80];
    check_i32(central->type, TR_TILE_MUD, "central type 59");
    check_i32(central->steps, 10000, "central steps 10000");
    check_f64(central->speed_x, 0.0, "central speed x 0");
    check_f64(central->speed_y, -20.0, "central speed y -20");
    check_i32(central->no_y_change, 1, "central noYChange");
    check_i32(central->add_tile, 0, "central addTile false");
    check_i32(central->over_ride, 1, "central overRide default");
    check_i32(central->ignore, -1, "central ignore default");
    check_i32(central->mud_wall, 1, "central mud_wall true");
    check_i32(sim.mud_wall ? 1 : 0, 0, "mud_wall cleared after tunnel");
    check(sim.jungle_x != k_b018_jungle_x || central->i == 0,
          "JungleX written or start x 0");
    check_u64(sim.main_rand.draw_count, 0, "Main.rand unused");
    tr_world_free(&w);
}

static void test_vel_before_override(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rng_call_t *c;
    tr_unified_random_t u;
    int32_t want_vx;
    int32_t want_vy;
    double scale = world_scale(UNIT_W);
    int32_t i;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    tr_program(0, TR_WG_ERR_UNIMPLEMENTED);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "stop at first mud TR");
    check_i32(g_tr_n, 1, "only first TR");
    check_i32(g_kill_n, 0, "no kill before first TR error");
    check_i32(g_mwr_n, 0, "no MWR before first TR error");
    check_f64(g_tr[0].speed_x, 3.0, "explicit +3 override");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_X), 1,
              "vel X drawn");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_TR_VEL_Y), 1,
              "vel Y drawn");

    tr_urand_init(&u, k_seed);
    (void)tr_urand_next_range(&u, tr_f64_to_i32((double)wrap_sub(0, 100) * scale),
                              wrap_add(1, tr_f64_to_i32((double)100 * scale)));
    (void)tr_urand_next_range(&u, tr_f64_to_i32((double)wrap_sub(0, 100) * scale),
                              wrap_add(1, tr_f64_to_i32((double)100 * scale)));
    (void)tr_urand_next_range(&u, tr_f64_to_i32(250.0 * scale),
                              tr_f64_to_i32(500.0 * scale));
    (void)tr_urand_next_range(&u, 50, 150);
    want_vx = tr_urand_next_range(&u, -10, 11);
    want_vy = tr_urand_next_range(&u, -10, 11);
    check_i32(g_tr[0].vel_x, want_vx, "independent vel X");
    check_i32(g_tr[0].vel_y, want_vy, "independent vel Y");

    c = call_at(&sim.gen_rand, sim.gen_rand.call_count - 2);
    check(c != NULL && c->site == SITE_TR_VEL_X, "vel X last-but-one");
    c = call_at(&sim.gen_rand, sim.gen_rand.call_count - 1);
    check(c != NULL && c->site == SITE_TR_VEL_Y, "vel Y last");
    for (i = 0; i < (int32_t)sim.gen_rand.call_count - 2; i++)
        check(g_calls[i].site != SITE_TR_VEL_X, "no early vel X");
    tr_world_free(&w);
}

static void test_world_scale_casts(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    double s80 = world_scale(80);
    double s48 = world_scale(48);

    setup_unit(&sim, &w, 80, UNIT_H, k_seed);
    tr_program(0, TR_WG_ERR_RANGE);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "scale 80 stop");
    expect_range(&sim.gen_rand, SITE_P18_MUD_STR, tr_f64_to_i32(250.0 * s80),
                 tr_f64_to_i32(500.0 * s80), "80 mud strength casts");
    tr_world_free(&w);

    setup_unit(&sim, &w, 48, UNIT_H, k_seed);
    tr_program(0, TR_WG_ERR_RANGE);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "scale 48 stop");
    expect_range(&sim.gen_rand, SITE_P18_MUD_STR, tr_f64_to_i32(250.0 * s48),
                 tr_f64_to_i32(500.0 * s48), "48 mud strength casts");
    check(tr_f64_to_i32(250.0 * s80) != tr_f64_to_i32(250.0 * s48),
          "scale changes mud lo");
    tr_world_free(&w);
}

static void test_beach_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rec_t *central;
    tr_unified_random_t u;
    double scale = world_scale(UNIT_W);
    int32_t x;
    int32_t y;
    int32_t zero_x = 0;
    int32_t zero_y = 0;
    int32_t gem;
    int32_t num;
    int32_t num2;
    int32_t lo;
    int32_t hi;
    int32_t want;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    sim.left_beach_end = 50;
    sim.right_beach_start = 55;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "tight beach");
    central = &g_tr[3 + 3 * k_gem_80];
    tr_urand_init(&u, k_seed);
    x = UNIT_W / 2;
    y = start_y(UNIT_H, 20.0);
    lo = tr_f64_to_i32((double)wrap_sub(0, 100) * scale);
    hi = wrap_add(1, tr_f64_to_i32((double)100 * scale));
    x = wrap_add(x, tr_urand_next_range(&u, lo, hi));
    y = wrap_add(y, tr_urand_next_range(&u, lo, hi));
    y = clamp_i32(y, tr_f64_to_i32(20.0), UNIT_H);
    zero_x = wrap_add(zero_x, x);
    zero_y = wrap_add(zero_y, y);
    (void)tr_urand_next_range(&u, tr_f64_to_i32(250.0 * scale),
                              tr_f64_to_i32(500.0 * scale));
    (void)tr_urand_next_range(&u, 50, 150);
    (void)tr_urand_next_range(&u, -10, 11);
    (void)tr_urand_next_range(&u, -10, 11);
    for (gem = 0; gem < k_gem_80; gem++) {
        int32_t rad = tr_f64_to_i32(125.0 * scale);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, 3, 7);
        (void)tr_urand_next_range(&u, 3, 8);
        (void)tr_urand_next_range(&u, 63, 65);
        (void)tr_urand_next_range(&u, -10, 11);
        (void)tr_urand_next_range(&u, -10, 11);
    }
    lo = tr_f64_to_i32((double)wrap_sub(0, 250) * scale);
    hi = wrap_add(1, tr_f64_to_i32((double)250 * scale));
    x = wrap_add(x, tr_urand_next_range(&u, lo, hi));
    lo = tr_f64_to_i32((double)wrap_sub(0, 150) * scale);
    hi = wrap_add(1, tr_f64_to_i32((double)150 * scale));
    y = wrap_add(y, tr_urand_next_range(&u, lo, hi));
    y = clamp_i32(y, tr_f64_to_i32(20.0), UNIT_H);
    zero_x = wrap_add(zero_x, x);
    zero_y = wrap_add(zero_y, y);
    (void)tr_urand_next_range(&u, tr_f64_to_i32(250.0 * scale),
                              tr_f64_to_i32(500.0 * scale));
    (void)tr_urand_next_range(&u, 50, 150);
    (void)tr_urand_next_range(&u, -10, 11);
    (void)tr_urand_next_range(&u, -10, 11);
    for (gem = 0; gem < k_gem_80; gem++) {
        int32_t rad = tr_f64_to_i32(125.0 * scale);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, 3, 7);
        (void)tr_urand_next_range(&u, 3, 8);
        (void)tr_urand_next_range(&u, 65, 67);
        (void)tr_urand_next_range(&u, -10, 11);
        (void)tr_urand_next_range(&u, -10, 11);
    }
    lo = tr_f64_to_i32((double)wrap_sub(0, 400) * scale);
    hi = wrap_add(1, tr_f64_to_i32((double)400 * scale));
    x = wrap_add(x, tr_urand_next_range(&u, lo, hi));
    lo = tr_f64_to_i32((double)wrap_sub(0, 150) * scale);
    hi = wrap_add(1, tr_f64_to_i32((double)150 * scale));
    y = wrap_add(y, tr_urand_next_range(&u, lo, hi));
    y = clamp_i32(y, tr_f64_to_i32(20.0), UNIT_H);
    zero_x = wrap_add(zero_x, x);
    zero_y = wrap_add(zero_y, y);
    (void)tr_urand_next_range(&u, tr_f64_to_i32(250.0 * scale),
                              tr_f64_to_i32(500.0 * scale));
    (void)tr_urand_next_range(&u, 50, 150);
    (void)tr_urand_next_range(&u, -10, 11);
    (void)tr_urand_next_range(&u, -10, 11);
    for (gem = 0; gem < k_gem_80; gem++) {
        int32_t rad = tr_f64_to_i32(125.0 * scale);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, wrap_sub(0, rad), rad);
        (void)tr_urand_next_range(&u, 3, 7);
        (void)tr_urand_next_range(&u, 3, 8);
        (void)tr_urand_next_range(&u, 67, 69);
        (void)tr_urand_next_range(&u, -10, 11);
        (void)tr_urand_next_range(&u, -10, 11);
    }
    x = zero_x / 3;
    y = zero_y / 3;
    num = tr_urand_next_range(&u, tr_f64_to_i32(400.0 * scale),
                              tr_f64_to_i32(600.0 * scale));
    num2 = tr_f64_to_i32(25.0 * scale);
    want = clamp_i32(x, wrap_add(50, wrap_add(num / 2, num2)),
                     wrap_sub(55, wrap_add(num / 2, num2)));
    check_i32(central->i, want, "tight beach clamp x");
    expect_range(&sim.gen_rand, SITE_P18_CENTER_STR,
                 tr_f64_to_i32(400.0 * scale), tr_f64_to_i32(600.0 * scale),
                 "center Next scaled");
    (void)y;
    tr_world_free(&w);

    setup_unit(&sim, &w, WIDE_W, WIDE_H, k_seed);
    sim.left_beach_end = 380;
    sim.right_beach_start = 3800;
    sim.jungle_origin_x = 2100;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "wide hole scan");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_GEM_TYPE),
              3 * k_gem_4200, "wide nine gems times three");
    check_i32(g_tr_n, 3 + 3 * k_gem_4200 + 1, "wide prefix TR");
    expect_range(&sim.gen_rand, SITE_P18_CENTER_STR, k_center_lo_4200,
                 k_center_hi_4200, "Next 600 to 900");
    check_i32(tr_f64_to_i32(25.0 * world_scale(WIDE_W)), k_margin_4200,
              "live margin 37 formula");
    central = &g_tr[3 + 3 * k_gem_4200];
    check_i32(central->steps, 10000, "wide central steps");
    check(central->i >= wrap_add(380, k_margin_4200), "wide left clamp floor");
    check(central->i <= wrap_sub(3800, k_margin_4200), "wide right clamp ceil");
    tr_world_free(&w);
}

static void test_jungle_x_and_threshold(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rec_t *central;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    check_i32(sim.jungle_x, k_b018_jungle_x, "input JungleX pin 0");
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "prefix to scan");
    central = &g_tr[3 + 3 * k_gem_80];
    check_i32(sim.jungle_x, central->i, "JungleX is tunnel start X");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT), 1,
              "one tunnel iteration");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WIDTH), 1,
              "one width draw");
    if (g_kill_n > 0) {
        check_i32(g_kill[0].jungle_x, central->i, "KillTile after JungleX write");
        check_i32((int32_t)g_kill[0].last_site, SITE_P18_TUN_THRESH,
                  "threshold before KillTile");
    }
    check(count_site(&sim.gen_rand, SITE_P18_TUN_THRESH) >= 1u
              || g_kill_n == 0,
          "threshold draws for nonempty box");
    check_i32(g_mwr_n, 0, "scan error before MWR");
    tr_world_free(&w);
}

static void test_tunnel_directions_surface_drunk(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rng_call_t *vx;
    int32_t wjit;

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "dir seed 12345");
    vx = first_site(&sim.gen_rand, SITE_P18_TUN_VX);
    check(vx != NULL, "vx present");
    if (vx != NULL)
        check(vx->result_i32 >= -10 && vx->result_i32 <= 10, "vx in range");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_AX_L)
                  + (int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_AX_R),
              0, "one-iter no 200 correction");
    wjit = (int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT);
    check_i32(wjit, 1, "surface empty exits after final iter");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_AY), 1,
              "final iter still applies accel");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, 1);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "dir seed 1");
    vx = first_site(&sim.gen_rand, SITE_P18_TUN_VX);
    check(vx != NULL, "vx seed 1");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    fill_world(&w, 1, 1, 1);
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "drunk exit");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT), 1,
              "drunk still completes one iter");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_AY), 1,
              "drunk final accel");
    check(sim.jungle_x == g_tr[3 + 3 * k_gem_80].i, "drunk JungleX write");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    sim.main_world_surface = 0.0;
    tr_program(7, TR_WG_ERR_UNIMPLEMENTED);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "below-surface skip then branch stop");
    check((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT) >= 2,
          "Y >= surface keeps iterating");
    tr_world_free(&w);
}

static void plant_fail_pos(tr_world_t *w, int32_t ty, int which, int wall_fail,
                           int active_fail)
{
    static const int32_t dy[6] = { 0, 3, 1, 4, 2, 5 };
    int32_t x;
    int32_t k;

    fill_world(w, 0, 0, 0);
    for (x = 0; x < w->width; x++) {
        for (k = 0; k < 6; k++) {
            int32_t y = wrap_sub(ty, dy[k]);
            int wall = 0;
            int active = 0;

            if (k == which) {
                if (wall_fail)
                    wall = 1;
                if (active_fail)
                    active = 1;
            }
            fill_cell(w, x, y, 0, (uint16_t)wall, active);
        }
    }
}

static void test_short_circuit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t which;
    int32_t ty;
    const int32_t prefix_tr = 3 + 3 * k_gem_80 + 1;

    /* All six open: exit after one iter. Central j is the tunnel start Y. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    fill_world(&w, 0, 0, 0);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "all open scan");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT), 1,
              "twelve-read path exits");
    check_i32(g_tr_n, prefix_tr, "no branch TR on open exit");
    ty = g_tr[prefix_tr - 1].j;
    ty = clamp_i32(ty, 10, wrap_sub(UNIT_H, 10));
    if (ty < 5)
        ty = 5;
    tr_world_free(&w);

    for (which = 0; which < 6; which++) {
        char name[64];

        setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
        plant_fail_pos(&w, ty, which, 1, 0);
        tr_program(prefix_tr, TR_WG_ERR_UNIMPLEMENTED);
        snprintf(name, sizeof(name), "wall fail pos %d", (int)which);
        {
            int rc = tr_worldgen_pass_jungle(&sim);
            check(rc == TR_WG_ERR_UNIMPLEMENTED || rc == TR_WG_ERR_RANGE, name);
        }
        check((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT) >= 2, name);
        tr_world_free(&w);

        setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
        plant_fail_pos(&w, ty, which, 0, 1);
        tr_program(prefix_tr, TR_WG_ERR_UNIMPLEMENTED);
        snprintf(name, sizeof(name), "active fail pos %d", (int)which);
        {
            int rc = tr_worldgen_pass_jungle(&sim);
            check(rc == TR_WG_ERR_UNIMPLEMENTED || rc == TR_WG_ERR_RANGE, name);
        }
        check((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT) >= 2, name);
        tr_world_free(&w);
    }

    /* Combined wall+active at pos0 still fails the chain. */
    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    plant_fail_pos(&w, ty, 0, 1, 1);
    tr_program(prefix_tr, TR_WG_ERR_UNIMPLEMENTED);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "wall and active both set pos0");
    check((int32_t)count_site(&sim.gen_rand, SITE_P18_TUN_WJIT) >= 2,
          "pos0 both-set continues");
    tr_world_free(&w);
}

static void test_holes_and_finishing(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    const tr_rng_call_t *c;

    setup_unit(&sim, &w, HOLE_W, HOLE_H, k_seed);
    sim.identity.drunk = true;
    fill_world(&w, (uint16_t)TR_TILE_MUD, (uint16_t)TR_WALL_JUNGLE_UNSAFE, 1);
    fill_cell(&w, sim.jungle_origin_x, start_y(HOLE_H, 20.0), 0, 0, 0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 1), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 2), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 3), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 4), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 5), 0, 0,
              0);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_OK, "hole+finish rc");
    check_i32(g_mwr_n, k_hole_48, "12 hole MWR");
    check_i32(sim.mud_wall ? 1 : 0, 0, "mud_wall clear before holes");
    for (x = 0; x < g_mwr_n && x < MWR_CAP; x++)
        check_i32(g_mwr[x].mud_wall, 0, "holes after mud_wall false");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_FIN_STR), k_mud_48,
              "one finishing mud");
    check_i32(count_tr_type(-1) + count_tr_type(-2), k_search_48 * k_neg_48,
              "1x1 negative runners");
    check_i32(count_tr_type(TR_TILE_STONE), k_stone_48, "6 stone runners");
    expect_range(&sim.gen_rand, SITE_P18_HOLE_X, 20, wrap_sub(HOLE_W, 20),
                 "hole X Next(20, maxX-20)");
    expect_range(&sim.gen_rand, SITE_P18_HOLE_Y,
                 wrap_add(tr_f64_to_i32(10.0), 10), wrap_sub(HOLE_H, 200),
                 "hole Y Next(surface+10, UnderworldLayer)");
    c = first_site(&sim.gen_rand, SITE_P18_HOLE_XR);
    check(c == NULL, "all walls 64: no resample");
    tr_world_free(&w);

    setup_unit(&sim, &w, HOLE_W, HOLE_H, k_seed);
    sim.identity.drunk = true;
    fill_world(&w, (uint16_t)TR_TILE_MUD, 1, 1);
    fill_cell(&w, 22, 25, (uint16_t)TR_TILE_MUD, (uint16_t)TR_WALL_MUD_UNSAFE, 1);
    fill_cell(&w, sim.jungle_origin_x, start_y(HOLE_H, 20.0), 0, 0, 0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 1), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 2), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 3), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 4), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 5), 0, 0,
              0);
    mwr_program(0, TR_WG_ERR_RANGE);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "one wall15 resample");
    check(count_site(&sim.gen_rand, SITE_P18_HOLE_XR) >= 1u
              || (g_mwr_n == 1 && g_mwr[0].i == 22 && g_mwr[0].j == 25),
          "wall-15 path resamples or hits");
    check_i32(g_mwr_n, 1, "stop at first MWR error");
    check_i32(count_tr_type(TR_TILE_STONE), 0, "no stone after MWR error");
    tr_world_free(&w);

    setup_unit(&sim, &w, HOLE_W, HOLE_H, k_seed);
    sim.identity.drunk = true;
    fill_world(&w, 1, 1, 1);
    fill_cell(&w, sim.jungle_origin_x, start_y(HOLE_H, 20.0), 0, 0, 0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 1), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 2), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 3), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 4), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 5), 0, 0,
              0);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_RANGE, "no eligible wall");
    check_i32(g_tr_n, 3 + 3 * k_gem_48 + 1, "prior TR kept");
    check(g_kill_n >= 0, "prior kills kept");
    check_i32(g_mwr_n, 0, "no MWR when scan fails");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_HOLE_X), 0,
              "scan fails before hole RNG");
    check(sim.jungle_x != 0 || g_tr[3 + 3 * k_gem_48].i == 0,
          "JungleX already written");
    tr_world_free(&w);
}

static void test_error_pairs(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t prior_tr;
    int32_t prior_kill;
    int32_t prior_mwr;
    uint64_t prior_calls;

    setup_unit(&sim, &w, HOLE_W, HOLE_H, k_seed);
    sim.identity.drunk = true;
    fill_world(&w, (uint16_t)TR_TILE_MUD, (uint16_t)TR_WALL_JUNGLE_UNSAFE, 1);
    fill_cell(&w, sim.jungle_origin_x, start_y(HOLE_H, 20.0), 0, 0, 0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 1), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 2), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 3), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 4), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 5), 0, 0,
              0);
    mwr_program(1, TR_WG15_CS_EXCEPTION);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG15_CS_EXCEPTION,
              "positive MWR exception");
    check_i32(g_mwr_n, 2, "two MWR then stop");
    prior_tr = g_tr_n;
    prior_kill = g_kill_n;
    prior_mwr = g_mwr_n;
    prior_calls = sim.gen_rand.call_count;
    check(prior_tr >= 7, "prior TileRunners");
    check(prior_kill >= 0, "prior KillTiles recorded");
    check_i32(count_tr_type(TR_TILE_STONE), 0, "no stone after exception");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P18_FIN_STR), 0,
              "no finishing after exception");
    tr_world_free(&w);

    setup_unit(&sim, &w, HOLE_W, HOLE_H, k_seed);
    sim.identity.drunk = true;
    fill_world(&w, (uint16_t)TR_TILE_MUD, (uint16_t)TR_WALL_JUNGLE_UNSAFE, 1);
    fill_cell(&w, sim.jungle_origin_x, start_y(HOLE_H, 20.0), 0, 0, 0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 1), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 2), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 3), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 4), 0, 0,
              0);
    fill_cell(&w, sim.jungle_origin_x, wrap_sub(start_y(HOLE_H, 20.0), 5), 0, 0,
              0);
    mwr_program(1, TR_WG_ERR_UNIMPLEMENTED);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "negative MWR unimplemented");
    check_i32(g_tr_n, prior_tr, "same prior TR");
    check_i32(g_kill_n, prior_kill, "same prior kills");
    check_i32(g_mwr_n, prior_mwr, "same MWR count");
    check_u64(sim.gen_rand.call_count, prior_calls, "same prior RNG");
    check_i32(count_tr_type(TR_TILE_STONE), 0, "no stone after negative");
    tr_world_free(&w);

    setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
    kill_program(0, TR_WG15_CS_EXCEPTION);
    check_i32(tr_worldgen_pass_jungle(&sim), TR_WG15_CS_EXCEPTION,
              "positive kill exception");
    if (g_kill_n == 0) {
        /* Empty box: no kill. Force a later helper pair via TR. */
        tr_world_free(&w);
        setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
        tr_program(3, TR_WG15_CS_EXCEPTION);
        check_i32(tr_worldgen_pass_jungle(&sim), TR_WG15_CS_EXCEPTION,
                  "positive TR exception");
        check_i32(g_tr_n, 4, "stop after TR 3");
        prior_tr = g_tr_n;
        prior_calls = sim.gen_rand.call_count;
        tr_world_free(&w);
        setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
        tr_program(3, TR_WG_ERR_UNIMPLEMENTED);
        check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
                  "negative TR unimplemented");
        check_i32(g_tr_n, prior_tr, "paired TR count");
        check_u64(sim.gen_rand.call_count, prior_calls, "paired TR rng");
        check_i32(g_mwr_n, 0, "no MWR after TR error");
    } else {
        check_i32(g_kill_n, 1, "stop at first kill exception");
        check_i32(g_mwr_n, 0, "no MWR after kill exception");
        prior_tr = g_tr_n;
        prior_kill = g_kill_n;
        prior_calls = sim.gen_rand.call_count;
        tr_world_free(&w);
        setup_unit(&sim, &w, UNIT_W, UNIT_H, k_seed);
        kill_program(0, TR_WG_ERR_UNIMPLEMENTED);
        check_i32(tr_worldgen_pass_jungle(&sim), TR_WG_ERR_UNIMPLEMENTED,
                  "negative kill unimplemented");
        check_i32(g_tr_n, prior_tr, "paired kill prior TR");
        check_i32(g_kill_n, prior_kill, "paired kill count");
        check_u64(sim.gen_rand.call_count, prior_calls, "paired kill rng");
        check_i32(g_mwr_n, 0, "no MWR after negative kill");
    }
    tr_world_free(&w);
}

static void test_replay(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    int32_t i;
    uint64_t da;
    uint64_t db;

    setup_unit(&a, &wa, UNIT_W, UNIT_H, k_seed);
    check_i32(tr_worldgen_pass_jungle(&a), TR_WG_ERR_RANGE, "replay a");
    da = tr_rng_state_digest(&a.gen_rand);
    setup_unit(&b, &wb, UNIT_W, UNIT_H, k_seed);
    check_i32(tr_worldgen_pass_jungle(&b), TR_WG_ERR_RANGE, "replay b");
    db = tr_rng_state_digest(&b.gen_rand);
    check_u64(db, da, "deterministic gen state");
    check_u64(b.gen_rand.call_count, a.gen_rand.call_count, "same calls");
    check_u64(b.gen_rand.digest, a.gen_rand.digest, "same transcript");
    check_i32(g_tr_n, 3 + 3 * k_gem_80 + 1, "replay TR count");
    check_i32(a.jungle_x, b.jungle_x, "replay JungleX");
    check_i32(a.mud_wall ? 1 : 0, 0, "replay mud_wall");
    for (i = 0; i < g_tr_n && i < TR_CAP; i++)
        check_i32(g_tr[i].type >= -2 ? 1 : 0, 1, "replay types recorded");
    check_u64(a.main_rand.draw_count, 0, "replay main unused");
    tr_world_free(&wa);
    tr_world_free(&wb);
}

int main(void)
{
    test_formulas();
    test_inval();
    test_three_phases();
    test_vel_before_override();
    test_world_scale_casts();
    test_beach_clamps();
    test_jungle_x_and_threshold();
    test_tunnel_directions_surface_drunk();
    test_short_circuit();
    test_holes_and_finishing();
    test_error_pairs();
    test_replay();
    if (g_fails) {
        fprintf(stderr, "%d FAIL\n", g_fails);
        return 1;
    }
    puts("PASS worldgen_pass_018_jungle");
    return 0;
}
