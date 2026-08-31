#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_shroom_patch.h"
#include "terraria/worldgen_sim.h"

enum {
    W = 96,
    H = 96,
    CX = 48,
    CY = 48,
    LW = 420,
    LH = 120,
    LCX = 210,
    LCY = 60,
    SEED = 12345,
    CALL_CAP = 131072,
    TR_TILE_MUD = 59,
    TR_WALL_MUSHROOM = 80,
    SITE_SP_NUM = 2250,
    SITE_SP_NUM2 = 2251,
    SITE_SP_VEL_X = 2252,
    SITE_SP_VEL_Y = 2253,
    SITE_SP_SHRINK = 2254,
    SITE_SP_NUM5 = 2255,
    SITE_SP_CELL = 2256,
    SITE_SP_ACCEL_X = 2257,
    SITE_SP_ACCEL_Y = 2258,
    SITE_SP_TRY_X = 2259,
    SITE_SP_TRY_Y = 2260,
    SITE_SP_TR_STR = 2261,
    SITE_SP_TR_STEPS = 2262,
    SITE_TR_VEL_X = 805,
    SITE_TR_VEL_Y = 806
};

static int g_fails;
static tr_rng_call_t g_calls[CALL_CAP];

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

static uint8_t lflags(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->liquid[tid(w, x, y)].flags;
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

static int setup(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                 int32_t height, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    if (tr_world_alloc(w, width, height) != 0)
        return -1;
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.worldfile_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 40.0;
    sim->water_line = 50;
    sim->lava_line = 70;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    sim->gen_rand.verify = 1;
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 1;
    return 0;
}

static void setup_calls(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                        int32_t height, int32_t seed)
{
    check(setup(sim, w, width, height, seed) == 0, "setup_calls alloc");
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

static int32_t count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (ttype(w, x, y) == type)
                n++;
        }
    }
    return n;
}

static int32_t count_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (twall(w, x, y) == wall)
                n++;
        }
    }
    return n;
}

static int32_t count_active_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (is_active(w, x, y) && ttype(w, x, y) == type)
                n++;
        }
    }
    return n;
}

static void expect_range(const tr_rng_stream_t *s, size_t idx, uint32_t site,
                         int32_t minv, int32_t maxv, const char *name)
{
    check(idx < (size_t)s->call_count, name);
    if (idx >= (size_t)s->call_count)
        return;
    check_i32((int32_t)s->calls[idx].site, (int32_t)site, name);
    check_i32((int32_t)s->calls[idx].op, (int32_t)TR_RNG_OP_NEXT_RANGE, name);
    check_i32(s->calls[idx].arg0, minv, name);
    check_i32(s->calls[idx].arg1, maxv, name);
    check_i32((int32_t)s->calls[idx].stream_id, (int32_t)TR_RNG_STREAM_GEN,
              name);
}

static void expect_max(const tr_rng_stream_t *s, size_t idx, uint32_t site,
                       int32_t maxv, const char *name)
{
    check(idx < (size_t)s->call_count, name);
    if (idx >= (size_t)s->call_count)
        return;
    check_i32((int32_t)s->calls[idx].site, (int32_t)site, name);
    check_i32((int32_t)s->calls[idx].op, (int32_t)TR_RNG_OP_NEXT_MAX, name);
    check_i32(s->calls[idx].arg0, maxv, name);
    check_i32((int32_t)s->calls[idx].stream_id, (int32_t)TR_RNG_STREAM_GEN,
              name);
}

static char *read_all(const char *path)
{
    FILE *f;
    long len;
    char *text;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len <= 0) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    text = (char *)malloc((size_t)len + 1u);
    if (text == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(text, 1, (size_t)len, f) != (size_t)len) {
        free(text);
        fclose(f);
        return NULL;
    }
    text[len] = 0;
    fclose(f);
    return text;
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check_i32(tr_worldgen_shroom_patch(NULL, CX, CY), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_INVAL,
              "null world");
    check(setup(&sim, &w, W, H, SEED) == 0, "inval alloc");
    sim.identity.max_tiles_x = 0;
    fill(&w, 1, 1, 7);
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_INVAL,
              "zero maxTilesX");
    tr_world_free(&w);
}

static void test_rejection(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    char hash0[17];
    char hash1[17];
    uint64_t gen0;
    uint64_t main0;
    uint64_t state0;
    uint8_t rec0[TR_TILE_RECORD_BYTES];
    uint8_t rec1[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, W, H, SEED) == 0, "reject alloc");
    fill(&w, 1, 1, 7);
    tr_tile_encode(&w, tid(&w, CX, CY), rec0);
    tr_world_hash(&w, hash0);
    gen0 = sim.gen_rand.draw_count;
    main0 = sim.main_rand.draw_count;
    state0 = tr_rng_state_digest(&sim.gen_rand);

    sim.identity.remix = true;
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_UNIMPLEMENTED,
              "remix reject");
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "remix no mutation");
    check_u64(sim.gen_rand.draw_count, gen0, "remix no gen RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state0, "remix gen state");
    check_u64(sim.main_rand.draw_count, main0, "remix no main RNG");
    tr_tile_encode(&w, tid(&w, CX, CY), rec1);
    check(memcmp(rec0, rec1, (size_t)TR_TILE_RECORD_BYTES) == 0,
          "remix sentinel");
    sim.identity.remix = false;

    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_UNIMPLEMENTED,
              "getGood reject");
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "getGood no mutation");
    check_u64(sim.gen_rand.draw_count, gen0, "getGood no gen RNG");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state0, "getGood gen state");
    check_u64(sim.main_rand.draw_count, main0, "getGood no main RNG");
    sim.identity.for_the_worthy = false;

    sim.identity.remix = true;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_UNIMPLEMENTED,
              "remix+getGood reject");
    check_u64(sim.gen_rand.draw_count, gen0, "both no gen RNG");
    tr_world_free(&w);
}

static void test_range_preflight(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t gen0;
    char hash0[17];
    char hash1[17];

    check(setup(&sim, &w, W, H, SEED) == 0, "range alloc");
    fill(&w, 1, 1, 7);
    sim.identity.max_tiles_x = W + 8;
    sim.identity.max_tiles_y = H;
    tr_world_hash(&w, hash0);
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_RANGE,
              "maxTilesX > width");
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "oversize X no mutation");
    check_u64(sim.gen_rand.draw_count, gen0, "oversize X no RNG");
    tr_world_free(&w);

    check(setup(&sim, &w, W, H, SEED) == 0, "range Y alloc");
    fill(&w, 1, 1, 7);
    sim.identity.max_tiles_x = W;
    sim.identity.max_tiles_y = H + 8;
    tr_world_hash(&w, hash0);
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_ERR_RANGE,
              "maxTilesY > height");
    tr_world_hash(&w, hash1);
    check(memcmp(hash0, hash1, 16) == 0, "oversize Y no mutation");
    check_u64(sim.gen_rand.draw_count, gen0, "oversize Y no RNG");
    tr_world_free(&w);
}

static void test_rng_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    int32_t shrink;
    int32_t runners;
    size_t i;
    int saw_double_before_accel;

    setup_calls(&sim, &w, LW, LH, SEED);
    fill(&w, 1, 1, 7);
    check_i32(tr_worldgen_shroom_patch(&sim, LCX, LCY), TR_WG_OK,
              "rng order ran");
    check(sim.gen_rand.overflow == 0, "rng order no overflow");
    n = (size_t)sim.gen_rand.call_count;
    check(n >= 4, "rng order has prelude");
    expect_range(&sim.gen_rand, 0, SITE_SP_NUM, 80, 100, "Next(80,100)");
    expect_range(&sim.gen_rand, 1, SITE_SP_NUM2, 20, 26, "Next(20,26)");
    expect_range(&sim.gen_rand, 2, SITE_SP_VEL_X, -100, 101, "Next(-100,101)");
    expect_range(&sim.gen_rand, 3, SITE_SP_VEL_Y, -200, -100,
                 "Next(-200,-100)");
    expect_max(&sim.gen_rand, 4, SITE_SP_SHRINK, 3, "Next(3)");
    expect_range(&sim.gen_rand, 5, SITE_SP_NUM5, 80, 120, "Next(80,120)");

    shrink = count_site(n, SITE_SP_SHRINK);
    check(shrink > 0, "at least one walk step");
    check_i32(count_site(n, SITE_SP_NUM5), shrink, "num5 once per step");
    check_i32(count_site(n, SITE_SP_ACCEL_X), shrink, "accel X once per step");
    check_i32(count_site(n, SITE_SP_ACCEL_Y), shrink, "accel Y once per step");
    runners = count_site(n, SITE_SP_TR_STR);
    check_i32(runners, shrink * 2, "two TileRunner strengths per step");
    check_i32(count_site(n, SITE_SP_TR_STEPS), shrink * 2,
              "two TileRunner steps per step");
    check_i32(count_site(n, SITE_TR_VEL_X), shrink * 2,
              "two nested TileRunner vel X");
    check_i32(count_site(n, SITE_TR_VEL_Y), shrink * 2,
              "two nested TileRunner vel Y");
    check(count_site(n, SITE_SP_TRY_X) >= shrink * 2, "try X at least two/step");
    check(count_site(n, SITE_SP_TRY_Y) >= shrink * 2, "try Y at least two/step");
    check_i32(count_site(n, SITE_SP_TRY_X), count_site(n, SITE_SP_TRY_Y),
              "try X/Y paired");
    check(count_site(n, SITE_SP_CELL) > 0, "NextDouble during else-if cells");
    check_u64(sim.main_rand.draw_count, 0, "main unused");
    check_i32((int32_t)sim.main_rand.call_count, 0, "main call_count 0");

    saw_double_before_accel = 0;
    for (i = 0; i + 1 < n; i++) {
        if (g_calls[i].site == (uint32_t)SITE_SP_NUM5) {
            size_t j;

            for (j = i + 1; j < n; j++) {
                if (g_calls[j].site == (uint32_t)SITE_SP_ACCEL_X)
                    break;
                if (g_calls[j].site == (uint32_t)SITE_SP_CELL) {
                    check_i32((int32_t)g_calls[j].op,
                              (int32_t)TR_RNG_OP_NEXT_DOUBLE,
                              "cell is NextDouble");
                    saw_double_before_accel = 1;
                }
            }
        }
    }
    (void)saw_double_before_accel;
    tr_world_free(&w);
}

static void test_mutation(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;
    int32_t mud;
    int32_t walls;
    int32_t drained;
    int32_t lava_kept;
    int32_t wall_zero;
    uint8_t skip_check;

    check(setup(&sim, &w, LW, LH, SEED) == 0, "mutation alloc");
    fill(&w, 1, 1, 7);
    set_tile(&w, 0, 0, 1, 1, 0);
    w.state[tid(&w, 0, 0)].frame_x = 11;
    w.state[tid(&w, 0, 0)].frame_y = 22;
    skip_check = (uint8_t)(TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
    for (x = LCX - 12; x <= LCX + 12; x++) {
        for (y = LCY - 12; y <= LCY + 12; y++) {
            size_t id = tid(&w, x, y);

            w.liquid[id].amount = 180;
            w.liquid[id].flags = (uint8_t)(TR_LIQUID_LAVA | skip_check);
        }
    }
    check_i32(tr_worldgen_shroom_patch(&sim, LCX, LCY), TR_WG_OK,
              "mutation ran");
    mud = count_type(&w, (uint16_t)TR_TILE_MUD);
    walls = count_wall(&w, (uint16_t)TR_WALL_MUSHROOM);
    check(mud > 0, "writes type 59");
    check(walls > 0, "writes wall 80");
    check(count_active_type(&w, (uint16_t)TR_TILE_MUD) > 0,
          "activates some mud");
    drained = 0;
    lava_kept = 0;
    for (x = 0; x < w.width; x++) {
        for (y = 0; y < w.height; y++) {
            if ((lflags(&w, x, y) & TR_LIQUID_TYPE_MASK)
                != (uint8_t)TR_LIQUID_LAVA)
                continue;
            lava_kept++;
            if (lamount(&w, x, y) == 0
                && (lflags(&w, x, y) & skip_check) == skip_check)
                drained++;
        }
    }
    check(lava_kept > 0, "lava type bits remain");
    check(drained > 0, "lava amount drained to 0");
    check_i32((int32_t)twall(&w, 0, 0), 0, "wall 0 stays 0");
    check_i32((int32_t)w.state[tid(&w, 0, 0)].frame_x, 11, "corner frame X");
    check_i32((int32_t)w.state[tid(&w, 0, 0)].frame_y, 22, "corner frame Y");
    wall_zero = 0;
    for (x = 0; x < w.width; x++) {
        for (y = 0; y < w.height; y++) {
            if (twall(&w, x, y) == 0)
                wall_zero++;
        }
    }
    check(wall_zero > 0, "some wall 0 cells remain");
    check_u64(sim.main_rand.draw_count, 0, "mutation main unused");
    tr_world_free(&w);
}

static void test_runner_calls(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    int32_t shrink;
    int32_t i;
    int32_t pair;

    setup_calls(&sim, &w, LW, LH, SEED);
    fill(&w, 1, 1, 7);
    check_i32(tr_worldgen_shroom_patch(&sim, LCX, LCY), TR_WG_OK, "runner ran");
    n = (size_t)sim.gen_rand.call_count;
    shrink = count_site(n, SITE_SP_SHRINK);
    pair = 0;
    for (i = 0; i + 3 < (int32_t)n; i++) {
        if (g_calls[i].site == (uint32_t)SITE_SP_TRY_X
            && g_calls[i + 1].site == (uint32_t)SITE_SP_TRY_Y
            && g_calls[i + 2].site == (uint32_t)SITE_SP_TR_STR
            && g_calls[i + 3].site == (uint32_t)SITE_SP_TR_STEPS)
            pair++;
    }
    check_i32(pair, shrink * 2, "try/strength/steps pairs twice per step");
    check_i32(g_calls[0].arg0, 80, "strength min 80");
    tr_world_free(&w);
}

static void test_repeat(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    char ha[17];
    char hb[17];

    check(setup(&a, &wa, LW, LH, SEED) == 0, "repeat a");
    check(setup(&b, &wb, LW, LH, SEED) == 0, "repeat b");
    fill(&wa, 1, 1, 7);
    fill(&wb, 1, 1, 7);
    check_i32(tr_worldgen_shroom_patch(&a, LCX, LCY), TR_WG_OK, "repeat a ran");
    check_i32(tr_worldgen_shroom_patch(&b, LCX, LCY), TR_WG_OK, "repeat b ran");
    tr_world_hash(&wa, ha);
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 16) == 0, "repeat hash");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat draws");
    check_u64(tr_rng_state_digest(&a.gen_rand), tr_rng_state_digest(&b.gen_rand),
              "repeat state");
    check_u64(a.gen_rand.digest, b.gen_rand.digest, "repeat transcript");
    check_u64(a.main_rand.draw_count, 0, "repeat main a");
    check_u64(b.main_rand.draw_count, 0, "repeat main b");
    tr_world_free(&wa);
    tr_world_free(&wb);
}

static void test_retry_type59_and_active(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t n;
    int32_t shrink;
    int32_t tries;

    setup_calls(&sim, &w, W, H, SEED);
    fill(&w, (uint16_t)TR_TILE_MUD, 0, 7);
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_OK,
              "inactive type 59 ran");
    n = (size_t)sim.gen_rand.call_count;
    shrink = count_site(n, SITE_SP_SHRINK);
    tries = count_site(n, SITE_SP_TRY_X);
    check_i32(tries, shrink * 2, "type 59 stops retry");
    tr_world_free(&w);

    setup_calls(&sim, &w, W, H, SEED);
    fill(&w, 1, 1, 7);
    check_i32(tr_worldgen_shroom_patch(&sim, CX, CY), TR_WG_OK,
              "active non-59 ran");
    n = (size_t)sim.gen_rand.call_count;
    shrink = count_site(n, SITE_SP_SHRINK);
    tries = count_site(n, SITE_SP_TRY_X);
    check_i32(tries, shrink * 2, "active stops retry");
    tr_world_free(&w);
}

static void test_retry_overflow(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t gen0;
    int rc;

    check(setup(&sim, &w, W, H, SEED) == 0, "overflow alloc");
    fill(&w, 1, 0, 7);
    gen0 = sim.gen_rand.draw_count;
    rc = tr_worldgen_shroom_patch(&sim, CX, CY);
    check_i32(rc, TR_WG_ERR_OVERFLOW, "inactive non-59 overflow");
    check(sim.gen_rand.draw_count > gen0, "overflow consumed RNG");
    check_u64(sim.main_rand.draw_count, 0, "overflow main unused");
    tr_world_free(&w);
}

static void test_retry_oob_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int rc;

    check(setup(&sim, &w, 16, 16, SEED) == 0, "oob alloc");
    fill(&w, 1, 0, 7);
    rc = tr_worldgen_shroom_patch(&sim, 2, 2);
    check(rc == TR_WG_ERR_RANGE || rc == TR_WG_ERR_OVERFLOW,
          "near-origin inactive is RANGE or OVERFLOW");
    check_u64(sim.main_rand.draw_count, 0, "oob main unused");
    tr_world_free(&w);
}

static void test_allocation_free(void)
{
    char *src;
    char *hdr;

    src = read_all("hellstone/src/worldgen/shroom_patch.c");
    hdr = read_all("hellstone/include/terraria/worldgen_shroom_patch.h");
    check(src != NULL, "read shroom source");
    check(hdr != NULL, "read shroom header");
    if (src != NULL) {
        check(strstr(src, "malloc") == NULL, "src has no malloc");
        check(strstr(src, "calloc") == NULL, "src has no calloc");
        check(strstr(src, "realloc") == NULL, "src has no realloc");
        check(strstr(src, "aligned_alloc") == NULL, "src has no aligned_alloc");
        check(strstr(src, "posix_memalign") == NULL,
              "src has no posix_memalign");
        check(strstr(src, "free(") == NULL, "src has no free(");
        check(strstr(src, "mmap") == NULL, "src has no mmap");
        check(strstr(src, "(*)(") == NULL, "src has no function-pointer type");
        check(strstr(src, ")(*") == NULL, "src has no indirect call");
        {
            const char *p;
            int32_t dup = 0;

            p = src;
            while ((p = strstr(p, "pos.x += vel.x;")) != NULL) {
                dup++;
                p++;
            }
            check_i32(dup, 2, "duplicate vector X update");
        }
        free(src);
    }
    if (hdr != NULL) {
        check(strstr(hdr, "malloc") == NULL, "hdr has no malloc");
        free(hdr);
    }
}

int main(void)
{
    test_inval();
    test_rejection();
    test_range_preflight();
    test_rng_order();
    test_mutation();
    test_runner_calls();
    test_repeat();
    test_retry_type59_and_active();
    test_retry_overflow();
    test_retry_oob_range();
    test_allocation_free();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_shroom_patch_test %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_shroom_patch_test\n");
    return 0;
}
