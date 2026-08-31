#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_016_generate_ice_biome.h"

#define B016 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b016"
#define B017 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b017"
#define SIDECAR_P016 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p016.json"
#define ID_B016 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b016/sections/identity.json"

static const char k_oracle_binary[] =
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f";
static const char k_oracle_source[] =
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95";
static const char k_schema[] =
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420";
static const char k_input_root[] =
    "97a329c4ec05cd8079c4a74ca17b0d1c8b1f16009391456b2f594d54253508c5";
static const char k_output_root[] =
    "72c77cb47bb31147436ecd40820c1c5b044c13836fe9b3a7c40e5699f90ef0c3";

enum {
    SITE_P16_CUT_CLASSIC = 1600,
    SITE_P16_CUT_REMIX = 1601,
    SITE_P16_LEFT = 1602,
    SITE_P16_RIGHT = 1603,
    SITE_P16_SHIFT = 1604,
    SITE_P16_THICK = 1605,
    SITE_P16_THICK2_GATE = 1606,
    SITE_P16_THICK2 = 1607,
    SITE_P16_THICK3_GATE = 1608,
    SITE_P16_THICK3 = 1609,
    SITE_P16_THICK_LO = 1610,
    SITE_P16_THICK_HI = 1611,
    UNIT_CALL_CAP = 65536,
    UNIT_BLOCK_CAP = 16,
    ORACLE_BLOCK_CALLS = 4096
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
           "gen_oracle=%016llx main_oracle=%016llx overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           (unsigned long long)sim->gen_rand.oracle_digest,
           (unsigned long long)sim->main_rand.oracle_digest,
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

static void set_xy(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                   uint16_t wall)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    w->wall_type[id] = wall;
    w->state[id].bits |= TR_STATE_ACTIVE;
}

static uint16_t get_type(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t get_wall(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tr_tile_id(w, x, y)];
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
    sim->main_world_surface = 20.9;
    sim->main_rock_layer = 80.0;
    sim->gen_world_surface = 20.9;
    sim->lava_line = 200;
    sim->snow_origin_left = width / 2 - 60;
    sim->snow_origin_right = width / 2 + 60;
    sim->dungeon_side = -1;
    sim->snow_top = 0;
    sim->snow_bottom = 0;
    sim->snow_min_x = (int32_t *)calloc((size_t)height, sizeof(int32_t));
    sim->snow_max_x = (int32_t *)calloc((size_t)height, sizeof(int32_t));
    sim->snow_min_x_len = height;
    sim->snow_max_x_len = height;
    check(sim->snow_min_x != NULL && sim->snow_max_x != NULL, "unit snow arrays");
    check_i32(sim->snow_min_x_len, height, "unit snow_min_x_len");
    check_i32(sim->snow_max_x_len, height, "unit snow_max_x_len");
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, 1, 1);
}

static void teardown_unit(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    free(sim->snow_min_x);
    free(sim->snow_max_x);
    sim->snow_min_x = NULL;
    sim->snow_max_x = NULL;
    sim->snow_min_x_len = 0;
    sim->snow_max_x_len = 0;
    tr_world_free(w);
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
    int32_t snow_top;
    int32_t snow_bottom;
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
    s->snow_top = sim->snow_top;
    s->snow_bottom = sim->snow_bottom;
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
        && a->snow_top == b->snow_top
        && a->snow_bottom == b->snow_bottom;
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

static void expect_max(const tr_rng_stream_t *s, uint32_t site, int32_t maxv,
                       const char *name)
{
    const tr_rng_call_t *c = first_site(s, site);

    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->op, (int32_t)TR_RNG_OP_NEXT_MAX, name);
    check_i32(c->arg0, maxv, name);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static void test_casts(void)
{
    check_i32(tr_f64_to_i32(20.9), 20, "snowTop (int)worldSurface 20.9");
    check_i32(tr_f64_to_i32(-1.9), -1, "snowTop toward-zero negative");
    check_i32(cs_add(7, 4) / 2, 5, "snow edge integer average (7+4)/2");
    check_i32(cs_add(-5, -2) / 2, -3, "negative average toward zero");
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    check(tr_worldgen_pass_generate_ice_biome(NULL) == TR_WG_ERR_INVAL,
          "null sim");

    setup_unit(&sim, &w, 80, 250, 12345, calls);
    take_snap(&sim, &before);
    hold = w.liquid;
    w.liquid = NULL;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_INVAL,
          "null liquid");
    check_u64(sim.gen_rand.draw_count, before.gen_draws, "null liquid no rng");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "null liquid atomic");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 80, 250, 12345, calls);
    sim.snow_origin_left = -8;
    sim.snow_origin_right = 4;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "x out of world");
    check_u64(sim.gen_rand.draw_count, 4ull, "OOB x: cut+left+right+shift");
    check_i32(sim.snow_top, 20, "OOB x still sets snowTop");
    {
        const tr_rng_call_t *lf = first_site(&sim.gen_rand, SITE_P16_LEFT);
        const tr_rng_call_t *rt = first_site(&sim.gen_rand, SITE_P16_RIGHT);
        const tr_rng_call_t *sh = first_site(&sim.gen_rand, SITE_P16_SHIFT);
        int32_t want_l;
        int32_t want_r;
        char tiles[17];

        check(lf != NULL && rt != NULL && sh != NULL, "OOB x row rng");
        want_l = -8 + lf->result_i32;
        want_r = 4 + rt->result_i32;
        if (sh->result_i32 == 0) {
            want_l -= 1;
            want_r -= 1;
        }
        check_i32(sim.snow_min_x[0], want_l, "OOB x prior snowMinX[0]");
        check_i32(sim.snow_max_x[0], want_r, "OOB x prior snowMaxX[0]");
        tr_world_hash(&w, tiles);
        check(memcmp(before.tiles, tiles, 16) == 0,
              "OOB first x throws before any tile write");
    }
    teardown_unit(&sim, &w);
}

static void test_classic_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *left0;
    const tr_rng_call_t *right0;
    const tr_rng_call_t *shift0;
    const tr_rng_call_t *left1;
    const tr_rng_call_t *right1;
    int32_t want_left;
    int32_t want_right;
    int32_t y_last;
    int32_t cut;
    int32_t x;
    int32_t y;

    setup_unit(&sim, &w, 800, 260, 12345, calls);
    fill_wall(&w, 2);
    set_xy(&w, 400, 2, 0, 2);
    set_xy(&w, 401, 2, 2, 2);
    set_xy(&w, 402, 2, 23, 2);
    set_xy(&w, 403, 2, 40, 2);
    set_xy(&w, 404, 2, 53, 2);
    set_xy(&w, 405, 2, 1, 2);
    set_xy(&w, 406, 2, 59, 2);
    set_xy(&w, 10, 2, 0, 7);

    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK, "classic unit rc");
    check_u64(sim.main_rand.draw_count, 0, "classic main unused");
    check_i32(sim.snow_top, 20, "classic snowTop");
    expect_range(&sim.gen_rand, SITE_P16_CUT_CLASSIC,
                 (uint8_t)TR_RNG_OP_NEXT_RANGE, 160, 200,
                 "classic Next(160,200)");
    expect_range(&sim.gen_rand, SITE_P16_LEFT, (uint8_t)TR_RNG_OP_NEXT_RANGE, -4,
                 4, "Next(-4,4)");
    expect_range(&sim.gen_rand, SITE_P16_RIGHT, (uint8_t)TR_RNG_OP_NEXT_RANGE, -3,
                 5, "Next(-3,5)");
    expect_max(&sim.gen_rand, SITE_P16_SHIFT, 4, "Next(4) dungeon shift");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_REMIX), 0,
              "classic skips remix cut");
    check(count_site(&sim.gen_rand, SITE_P16_LEFT) >= 1u, "at least one row");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT),
              (int32_t)count_site(&sim.gen_rand, SITE_P16_RIGHT),
              "left/right wobble paired");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT),
              (int32_t)count_site(&sim.gen_rand, SITE_P16_SHIFT),
              "shift once per row");

    {
        const tr_rng_call_t *cutc = first_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC);

        check(cutc != NULL, "classic cut present");
        cut = (cutc != NULL) ? 200 - cutc->result_i32 : 0;
    }
    y_last = 200 - 140;
    check_i32(sim.snow_bottom, y_last, "snowBottom last row");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), y_last + 1,
              "rows 0..lavaLine-140 inclusive");
    check(count_site(&sim.gen_rand, SITE_P16_THICK) > 0u,
          "classic thickness rows observed");

    left0 = first_site(&sim.gen_rand, SITE_P16_LEFT);
    right0 = first_site(&sim.gen_rand, SITE_P16_RIGHT);
    shift0 = first_site(&sim.gen_rand, SITE_P16_SHIFT);
    want_left = 340 + left0->result_i32;
    want_right = 460 + right0->result_i32;
    if (shift0->result_i32 == 0) {
        want_left -= 1;
        want_right -= 1;
    }
    check_i32(sim.snow_min_x[0], want_left, "row0 snowMinX");
    check_i32(sim.snow_max_x[0], want_right, "row0 snowMaxX");

    left1 = nth_site(&sim.gen_rand, SITE_P16_LEFT, 1);
    right1 = nth_site(&sim.gen_rand, SITE_P16_RIGHT, 1);
    check(left1 != NULL && right1 != NULL, "row1 wobble present");
    if (left1 != NULL && right1 != NULL) {
        int32_t avg_l;
        int32_t avg_r;
        const tr_rng_call_t *shift1 = nth_site(&sim.gen_rand, SITE_P16_SHIFT, 1);

        avg_l = cs_add(cs_add(want_left, left1->result_i32), sim.snow_min_x[0])
            / 2;
        avg_r = cs_add(cs_add(want_right, right1->result_i32), sim.snow_max_x[0])
            / 2;
        if (shift1 != NULL && shift1->result_i32 == 0) {
            avg_l -= 1;
            avg_r -= 1;
        }
        check_i32(sim.snow_min_x[1], avg_l, "row1 averaged snowMinX");
        check_i32(sim.snow_max_x[1], avg_r, "row1 averaged snowMaxX");
    }

    if (2 < cut) {
        int32_t lo = sim.snow_min_x[2];
        int32_t hi = sim.snow_max_x[2];

        for (x = lo; x < hi; x++) {
            if (x == 400)
                check_i32((int32_t)get_type(&w, x, 2), 147, "dirt->snow");
            if (x == 401)
                check_i32((int32_t)get_type(&w, x, 2), 147, "grass->snow");
            if (x == 402)
                check_i32((int32_t)get_type(&w, x, 2), 147, "corrupt->snow");
            if (x == 403)
                check_i32((int32_t)get_type(&w, x, 2), 147, "clay->snow");
            if (x == 404)
                check_i32((int32_t)get_type(&w, x, 2), 147, "sand->snow");
            if (x == 405)
                check_i32((int32_t)get_type(&w, x, 2), 161, "stone->ice");
            if (x == 406)
                check_i32((int32_t)get_type(&w, x, 2), 59, "mud unchanged");
            if (x >= 400 && x <= 406)
                check_i32((int32_t)get_wall(&w, x, 2), 40, "dirt wall->snow");
        }
        check_i32((int32_t)get_type(&w, 10, 2), 0, "outside band dirt stays");
        check_i32((int32_t)get_wall(&w, 10, 2), 7, "outside band wall stays");
        if (hi >= 0 && hi < w.width)
            check_i32((int32_t)get_type(&w, hi, 2), 1,
                      "snowMaxX exclusive right stays stone");
        if (hi > lo && hi - 1 >= 0 && hi - 1 < w.width)
            check((int32_t)get_type(&w, hi - 1, 2) != 1
                      || get_wall(&w, hi - 1, 2) == 40,
                  "last inclusive x is inside the band");
    }

    for (y = 0; y < 2 && y < cut; y++) {
        int32_t lo = sim.snow_min_x[y];
        int32_t hi = sim.snow_max_x[y];

        for (x = lo; x < hi; x++)
            check_i32((int32_t)get_wall(&w, x, y), 40, "band wall converted");
    }

    check(sim.gen_rand.overflow == 0, "classic unit no overflow");
    teardown_unit(&sim, &w);
}

static void test_remix_and_dungeon(void)
{
    tr_worldgen_sim_t classic;
    tr_worldgen_sim_t remix;
    tr_worldgen_sim_t right;
    tr_world_t wc;
    tr_world_t wr;
    tr_world_t wd;
    tr_rng_call_t cc[UNIT_CALL_CAP];
    tr_rng_call_t cr[UNIT_CALL_CAP];
    tr_rng_call_t cd[UNIT_CALL_CAP];
    int32_t y_last_remix;

    setup_unit(&classic, &wc, 800, 500, 99, cc);
    setup_unit(&remix, &wr, 800, 500, 99, cr);
    remix.identity.remix = true;
    check(tr_worldgen_pass_generate_ice_biome(&classic) == TR_WG_OK,
          "classic sibling rc");
    check(tr_worldgen_pass_generate_ice_biome(&remix) == TR_WG_OK, "remix rc");
    check_i32((int32_t)count_site(&remix.gen_rand, SITE_P16_CUT_CLASSIC), 1,
              "remix still draws discarded lavaLine cut");
    expect_range(&remix.gen_rand, SITE_P16_CUT_REMIX,
                 (uint8_t)TR_RNG_OP_NEXT_RANGE, 160, 200, "remix Next(160,200)");
    check_i32((int32_t)cr[0].site, SITE_P16_CUT_CLASSIC,
              "remix call0 is classic cut");
    check_i32((int32_t)cr[1].site, SITE_P16_CUT_REMIX, "remix call1 overwrites cut");
    y_last_remix = 500 - 250 - 140;
    check_i32((int32_t)count_site(&remix.gen_rand, SITE_P16_LEFT),
              y_last_remix + 1, "remix rows through maxY-250-140");
    check_i32(remix.snow_bottom, y_last_remix, "remix snowBottom");
    check(classic.snow_bottom != remix.snow_bottom,
          "remix loop bound differs from classic");
    check_i32((int32_t)count_site(&classic.gen_rand, SITE_P16_CUT_REMIX), 0,
              "classic sibling skips remix cut");
    printf("note remix branch covered in unit tests only; not a remix parity proof\n");
    teardown_unit(&classic, &wc);
    teardown_unit(&remix, &wr);

    setup_unit(&right, &wd, 800, 260, 12345, cd);
    right.dungeon_side = 1;
    check(tr_worldgen_pass_generate_ice_biome(&right) == TR_WG_OK,
          "dungeonSide>0 rc");
    expect_max(&right.gen_rand, SITE_P16_SHIFT, 4, "dungeonSide>0 still Next(4)");
    {
        const tr_rng_call_t *sh = first_site(&right.gen_rand, SITE_P16_SHIFT);
        const tr_rng_call_t *lf = first_site(&right.gen_rand, SITE_P16_LEFT);
        int32_t want;

        check(sh != NULL && lf != NULL, "dungeon right rng");
        want = 340 + lf->result_i32;
        if (sh->result_i32 == 0)
            want += 1;
        check_i32(right.snow_min_x[0], want, "dungeonSide>0 increments");
    }
    teardown_unit(&right, &wd);

    setup_unit(&right, &wd, 800, 260, 12345, cd);
    right.dungeon_side = 0;
    check(tr_worldgen_pass_generate_ice_biome(&right) == TR_WG_OK,
          "dungeonSide==0 rc");
    {
        const tr_rng_call_t *sh = first_site(&right.gen_rand, SITE_P16_SHIFT);
        const tr_rng_call_t *lf = first_site(&right.gen_rand, SITE_P16_LEFT);
        int32_t want;

        check(sh != NULL && lf != NULL, "dungeonSide==0 rng");
        want = 340 + lf->result_i32;
        if (sh->result_i32 == 0)
            want -= 1;
        check_i32(right.snow_min_x[0], want, "dungeonSide==0 uses decrement");
    }
    teardown_unit(&right, &wd);
}

static void test_thickness_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int seed;
    int found_lo = 0;
    int found_hi = 0;
    int found_nest = 0;

    for (seed = 1; seed <= 80; seed++) {
        setup_unit(&sim, &w, 800, 260, seed, calls);
        sim.snow_origin_left = 300;
        sim.snow_origin_right = 500;
        check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
              "thickness hunt rc");
        if (count_site(&sim.gen_rand, SITE_P16_THICK_LO) > 0u)
            found_lo = 1;
        if (count_site(&sim.gen_rand, SITE_P16_THICK_HI) > 0u)
            found_hi = 1;
        if (count_site(&sim.gen_rand, SITE_P16_THICK3) > 0u)
            found_nest = 1;
        if (found_lo && found_hi && found_nest) {
            expect_max(&sim.gen_rand, SITE_P16_THICK_LO, 3, "Next(3) low clamp");
            expect_max(&sim.gen_rand, SITE_P16_THICK_HI, 3, "Next(3) high clamp");
            expect_range(&sim.gen_rand, SITE_P16_THICK3,
                         (uint8_t)TR_RNG_OP_NEXT_RANGE, -6, 7,
                         "nested Next(-6,7)");
            teardown_unit(&sim, &w);
            break;
        }
        teardown_unit(&sim, &w);
    }
    check(found_lo, "unobserved num979<0 clamp exercised");
    check(found_hi, "unobserved num979>50 clamp exercised");
    check(found_nest, "unobserved nested thickness rng exercised");
}

static void test_empty_loop(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;

    setup_unit(&sim, &w, 40, 80, 7, calls);
    sim.lava_line = 100;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "lavaLine-140 < 0 skips rows");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC), 1,
              "empty loop still rolls cut");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 0,
              "empty loop no row rng");
    check_i32(sim.snow_top, 20, "empty loop sets snowTop");
    check_i32(sim.snow_bottom, before.snow_bottom, "empty loop keeps snowBottom");
    check_i32(sim.snow_min_x[0], 0, "empty loop leaves snowMinX");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 40, 80, 7, calls);
    sim.identity.remix = true;
    sim.identity.max_tiles_y = 300;
    sim.lava_line = 100;
    take_snap(&sim, &before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "remix maxY-250-140 < 0 skips rows");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC), 1,
              "remix empty loop still rolls classic cut");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_REMIX), 1,
              "remix empty loop still rolls remix cut");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 0,
              "remix empty loop no row rng");
    check_i32(sim.snow_bottom, before.snow_bottom,
              "remix empty loop keeps snowBottom");
    teardown_unit(&sim, &w);
}

static void test_oracle_edges(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    size_t id;
    char tiles_before[17];
    char tiles_after[17];

    setup_unit(&sim, &w, 800, 260, 12345, calls);
    sim.snow_origin_left = 500;
    sim.snow_origin_right = 400;
    tr_world_hash(&w, tiles_before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "inverted band rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 61,
              "inverted band still walks rows");
    check(sim.snow_min_x[0] >= sim.snow_max_x[0], "inverted band left>=right");
    tr_world_hash(&w, tiles_after);
    check(memcmp(tiles_before, tiles_after, 16) == 0,
          "inverted band converts no tiles");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 260, 12345, calls);
    fill(&w, 0, 0);
    fill_wall(&w, 2);
    set_xy(&w, 400, 2, 109, 3);
    id = tr_tile_id(&w, 400, 2);
    w.state[id].bits &= ~TR_STATE_ACTIVE;
    set_xy(&w, 401, 2, 199, 40);
    w.state[tr_tile_id(&w, 401, 2)].bits &= ~TR_STATE_ACTIVE;
    set_xy(&w, 402, 2, 60, 2);
    set_xy(&w, 403, 2, 147, 2);
    set_xy(&w, 404, 2, 0, 2);
    w.state[tr_tile_id(&w, 404, 2)].bits &= ~TR_STATE_ACTIVE;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "inactive/unlisted rc");
    {
        const tr_rng_call_t *cutc = first_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC);
        int32_t cut = (cutc != NULL) ? 200 - cutc->result_i32 : 0;
        int32_t lo = sim.snow_min_x[2];
        int32_t hi = sim.snow_max_x[2];

        check(2 < cut && 400 >= lo && 404 < hi, "unlisted tiles sit in band");
        check_i32((int32_t)get_type(&w, 400, 2), 109, "hallow grass unchanged");
        check_i32((int32_t)get_wall(&w, 400, 2), 3, "wall 3 unchanged");
        check((w.state[tr_tile_id(&w, 400, 2)].bits & TR_STATE_ACTIVE) == 0,
              "hallow stays inactive");
        check_i32((int32_t)get_type(&w, 401, 2), 199, "crimson grass unchanged");
        check_i32((int32_t)get_wall(&w, 401, 2), 40, "snow wall stays snow");
        check_i32((int32_t)get_type(&w, 402, 2), 60, "jungle grass unchanged");
        check_i32((int32_t)get_type(&w, 403, 2), 147, "snow stays snow");
        check_i32((int32_t)get_type(&w, 404, 2), 147, "inactive dirt->snow");
        check((w.state[tr_tile_id(&w, 404, 2)].bits & TR_STATE_ACTIVE) == 0,
              "converted dirt stays inactive");
        check_i32((int32_t)get_wall(&w, 404, 2), 40, "inactive dirt wall->snow");
    }
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 260, 99, calls);
    sim.snow_bottom = 1000;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "snowBottom already high rc");
    check_i32(sim.snow_bottom, 1000, "snowBottom only increases");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 500, 99, calls);
    sim.identity.remix = true;
    sim.identity.max_tiles_y = 400;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "remix uses Main.maxTilesY not world height");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 11,
              "remix y_last = maxTilesY-250-140");
    check_i32(sim.snow_bottom, 10, "remix snowBottom from maxTilesY");
    teardown_unit(&sim, &w);
}

static void test_range_throw_points(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    snap_t before;
    int32_t *hold_min;
    int32_t *hold_max;
    int32_t hold_min_len;
    int32_t hold_max_len;
    int32_t x;
    int32_t converted;

    setup_unit(&sim, &w, 40, 80, 12345, calls);
    sim.snow_origin_left = 10;
    sim.snow_origin_right = 50;
    fill(&w, 1, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "right edge OOB after in-range tiles");
    check(sim.gen_rand.draw_count >= 4ull, "right OOB after row rng");
    check_i32(sim.snow_top, 20, "right OOB sets snowTop");
    converted = 0;
    for (x = 0; x < w.width; x++) {
        if (get_type(&w, x, 0) == 161)
            converted++;
    }
    check(converted > 0, "right OOB converted in-range x first");
    check_i32((int32_t)get_type(&w, 0, 0), 1, "x=0 outside first band stays");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 80, 12345, calls);
    hold_min = sim.snow_min_x;
    hold_max = sim.snow_max_x;
    hold_min_len = sim.snow_min_x_len;
    hold_max_len = sim.snow_max_x_len;
    sim.snow_min_x = (int32_t *)calloc(20u, sizeof(int32_t));
    sim.snow_max_x = (int32_t *)calloc(20u, sizeof(int32_t));
    sim.snow_min_x_len = 20;
    sim.snow_max_x_len = 20;
    check(sim.snow_min_x != NULL && sim.snow_max_x != NULL, "short snow alloc");
    sim.lava_line = 400;
    fill(&w, 1, 1);
    take_snap(&sim, &before);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "snowMinX[num980] OOB");
    check_u64(sim.gen_rand.draw_count, 1ull + 21ull * 3ull,
              "snow index OOB after row 20 rng");
    check_i32(sim.snow_top, 20, "snow index OOB sets snowTop");
    check_i32(sim.snow_bottom, 19, "snow index OOB stops before snowBottom");
    check(sim.snow_min_x[0] >= 0 && sim.snow_min_x[0] < w.width,
          "snow index OOB prior min in world");
    check_i32((int32_t)get_type(&w, sim.snow_min_x[0], 0), 161,
              "snow index OOB converted earlier rows");
    free(sim.snow_min_x);
    free(sim.snow_max_x);
    sim.snow_min_x = hold_min;
    sim.snow_max_x = hold_max;
    sim.snow_min_x_len = hold_min_len;
    sim.snow_max_x_len = hold_max_len;
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 20, 12345, calls);
    hold_min = sim.snow_min_x;
    hold_max = sim.snow_max_x;
    hold_min_len = sim.snow_min_x_len;
    hold_max_len = sim.snow_max_x_len;
    sim.snow_min_x = (int32_t *)calloc(80u, sizeof(int32_t));
    sim.snow_max_x = (int32_t *)calloc(80u, sizeof(int32_t));
    sim.snow_min_x_len = 80;
    sim.snow_max_x_len = 80;
    check(sim.snow_min_x != NULL && sim.snow_max_x != NULL, "tall snow alloc");
    fill(&w, 1, 1);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "tile y OOB");
    check(sim.gen_rand.draw_count >= 1ull + 21ull * 3ull,
          "tile y OOB after row 20 rng");
    check_i32(sim.snow_bottom, 19, "tile y OOB stops before snowBottom");
    converted = 0;
    for (x = 0; x < w.width; x++) {
        if (get_type(&w, x, 0) == 161)
            converted++;
    }
    check(converted > 0, "tile y OOB converted y=0 first");
    free(sim.snow_min_x);
    free(sim.snow_max_x);
    sim.snow_min_x = hold_min;
    sim.snow_max_x = hold_max;
    sim.snow_min_x_len = hold_min_len;
    sim.snow_max_x_len = hold_max_len;
    teardown_unit(&sim, &w);
}

static void test_snow_failure_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int32_t *hold_min;
    int32_t *hold_max;
    int32_t hold_min_len;
    int32_t hold_max_len;
    snap_t before;
    char tiles[17];

    setup_unit(&sim, &w, 800, 260, 12345, calls);
    sim.identity.max_tiles_y = 0;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "classic max_tiles_y=0 rc");
    check_i32(sim.snow_top, 20, "classic max_tiles_y=0 snowTop");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC), 1,
              "classic max_tiles_y=0 still draws cut");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 61,
              "classic max_tiles_y=0 rows from lavaLine");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 80, 250, 12345, calls);
    sim.identity.remix = true;
    sim.identity.max_tiles_y = 0;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
          "remix max_tiles_y=0 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_CLASSIC), 1,
              "remix max_tiles_y=0 classic cut");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_CUT_REMIX), 1,
              "remix max_tiles_y=0 remix cut after classic");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_P16_LEFT), 0,
              "remix max_tiles_y=0 y_last negative");
    check_i32(sim.snow_top, 20, "remix max_tiles_y=0 snowTop");
    check_i32((int32_t)calls[0].site, SITE_P16_CUT_CLASSIC,
              "remix max_tiles_y=0 call0 classic");
    check_i32((int32_t)calls[1].site, SITE_P16_CUT_REMIX,
              "remix max_tiles_y=0 call1 remix");
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 80, 250, 12345, calls);
    take_snap(&sim, &before);
    hold_min = sim.snow_min_x;
    hold_min_len = sim.snow_min_x_len;
    sim.snow_min_x = NULL;
    sim.snow_min_x_len = 0;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "missing snowMinX");
    check_i32(sim.snow_top, 20, "missing snowMinX keeps snowTop");
    check_u64(sim.gen_rand.draw_count, 4ull,
              "missing snowMinX after cut+left+right+shift");
    check_i32(sim.snow_max_x[0], 0, "missing snowMinX does not write snowMaxX");
    check_i32(sim.snow_bottom, before.snow_bottom,
              "missing snowMinX no snowBottom");
    tr_world_hash(&w, tiles);
    check(memcmp(before.tiles, tiles, 16) == 0, "missing snowMinX no tiles");
    sim.snow_min_x = hold_min;
    sim.snow_min_x_len = hold_min_len;
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 80, 250, 12345, calls);
    hold_max = sim.snow_max_x;
    hold_max_len = sim.snow_max_x_len;
    sim.snow_max_x = NULL;
    sim.snow_max_x_len = 0;
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "missing snowMaxX");
    check_i32(sim.snow_top, 20, "missing snowMaxX keeps snowTop");
    check_u64(sim.gen_rand.draw_count, 4ull,
              "missing snowMaxX after cut+left+right+shift");
    {
        const tr_rng_call_t *lf = first_site(&sim.gen_rand, SITE_P16_LEFT);
        const tr_rng_call_t *sh = first_site(&sim.gen_rand, SITE_P16_SHIFT);

        check(lf != NULL && sh != NULL, "missing snowMaxX row rng");
        if (lf != NULL && sh != NULL) {
            int32_t want = sim.snow_origin_left + lf->result_i32;

            if (sh->result_i32 == 0)
                want -= 1;
            check_i32(sim.snow_min_x[0], want,
                      "missing snowMaxX keeps snowMinX[0]");
        }
    }
    sim.snow_max_x = hold_max;
    sim.snow_max_x_len = hold_max_len;
    teardown_unit(&sim, &w);

    setup_unit(&sim, &w, 800, 80, 12345, calls);
    hold_min = sim.snow_min_x;
    hold_max = sim.snow_max_x;
    hold_min_len = sim.snow_min_x_len;
    hold_max_len = sim.snow_max_x_len;
    sim.snow_min_x = (int32_t *)calloc(8u, sizeof(int32_t));
    sim.snow_max_x = (int32_t *)calloc(1u, sizeof(int32_t));
    sim.snow_min_x_len = 8;
    sim.snow_max_x_len = 1;
    check(sim.snow_min_x != NULL && sim.snow_max_x != NULL,
          "independent snow alloc");
    fill(&w, 1, 1);
    check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_ERR_RANGE,
          "short snowMaxX row 1");
    check_u64(sim.gen_rand.draw_count, 1ull + 2ull * 3ull,
              "short snowMaxX after two row rng");
    check_i32(sim.snow_top, 20, "short snowMaxX keeps snowTop");
    {
        const tr_rng_call_t *lf0 = nth_site(&sim.gen_rand, SITE_P16_LEFT, 0);
        const tr_rng_call_t *rt0 = nth_site(&sim.gen_rand, SITE_P16_RIGHT, 0);
        const tr_rng_call_t *sh0 = nth_site(&sim.gen_rand, SITE_P16_SHIFT, 0);
        const tr_rng_call_t *lf1 = nth_site(&sim.gen_rand, SITE_P16_LEFT, 1);
        const tr_rng_call_t *rt1 = nth_site(&sim.gen_rand, SITE_P16_RIGHT, 1);
        const tr_rng_call_t *sh1 = nth_site(&sim.gen_rand, SITE_P16_SHIFT, 1);

        check(lf0 != NULL && rt0 != NULL && sh0 != NULL && lf1 != NULL
                  && rt1 != NULL && sh1 != NULL,
              "short max row rng");
        if (lf0 != NULL && rt0 != NULL && sh0 != NULL && lf1 != NULL
            && rt1 != NULL && sh1 != NULL) {
            int32_t want_l0 = sim.snow_origin_left + lf0->result_i32;
            int32_t want_r0 = sim.snow_origin_right + rt0->result_i32;
            int32_t want_l1;
            if (sh0->result_i32 == 0) {
                want_l0 -= 1;
                want_r0 -= 1;
            }
            check_i32(sim.snow_min_x[0], want_l0, "short max keeps snowMinX[0]");
            check_i32(sim.snow_max_x[0], want_r0, "short max keeps snowMaxX[0]");
            want_l1 = cs_add(cs_add(want_l0, lf1->result_i32),
                             sim.snow_min_x[0]) / 2;
            if (sh1->result_i32 == 0)
                want_l1 -= 1;
            check_i32(sim.snow_min_x[1], want_l1,
                      "short max writes averaged snowMinX[1]");
            check_i32(sim.snow_min_x_len, 8, "short max min len stays 8");
            check_i32(sim.snow_max_x_len, 1, "short max max len stays 1");
        }
    }
    free(sim.snow_min_x);
    free(sim.snow_max_x);
    sim.snow_min_x = hold_min;
    sim.snow_max_x = hold_max;
    sim.snow_min_x_len = hold_min_len;
    sim.snow_max_x_len = hold_max_len;
    teardown_unit(&sim, &w);
}

static void test_thick_zero_column(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    int seed;
    int found = 0;

    for (seed = 1; seed <= 80; seed++) {
        uint64_t i;
        uint64_t n;

        setup_unit(&sim, &w, 800, 260, seed, calls);
        sim.snow_origin_left = 300;
        sim.snow_origin_right = 500;
        check(tr_worldgen_pass_generate_ice_biome(&sim) == TR_WG_OK,
              "thick0 hunt rc");
        n = sim.gen_rand.call_count;
        if (n > sim.gen_rand.call_cap)
            n = sim.gen_rand.call_cap;
        for (i = 0; i < n; i++) {
            if (calls[i].site == (uint32_t)SITE_P16_THICK_LO
                && calls[i].result_i32 == 0) {
                found = 1;
                break;
            }
        }
        teardown_unit(&sim, &w);
        if (found)
            break;
    }
    check(found, "num979==0 from Next(3) makes empty inner y loop");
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

    setup_unit(&a, &wa, 800, 260, 99, ca);
    setup_unit(&b, &wb, 800, 260, 99, cb);
    check(tr_worldgen_pass_generate_ice_biome(&a) == TR_WG_OK, "det a");
    check(tr_worldgen_pass_generate_ice_biome(&b) == TR_WG_OK, "det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "repeated determinism");
    check(memcmp(a.snow_min_x, b.snow_min_x, (size_t)260 * sizeof(int32_t)) == 0,
          "snowMinX det");
    check(memcmp(a.snow_max_x, b.snow_max_x, (size_t)260 * sizeof(int32_t)) == 0,
          "snowMaxX det");
    teardown_unit(&a, &wa);
    teardown_unit(&b, &wb);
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

static int file_contains(const char *path, const char *needle)
{
    FILE *f;
    char *buf;
    long n;
    int ok;

    f = fopen(path, "rb");
    if (f == NULL)
        return 0;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    n = ftell(f);
    if (n < 0 || n > 1024 * 1024) {
        fclose(f);
        return 0;
    }
    rewind(f);
    buf = (char *)malloc((size_t)n + 1u);
    if (buf == NULL) {
        fclose(f);
        return 0;
    }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return 0;
    }
    buf[n] = '\0';
    fclose(f);
    ok = strstr(buf, needle) != NULL;
    free(buf);
    return ok;
}

static uint64_t parse_hex_u64(const char *hex)
{
    return (uint64_t)strtoull(hex, NULL, 16);
}

static int run_boundary(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_rng_block_t gen_blocks[UNIT_BLOCK_CAP];
    tr_rng_block_t main_blocks[UNIT_BLOCK_CAP];
    int rc;
    char diag[512];
    FILE *diagf;
    static const char *block_hex[] = {
        "1b9c946ddbde455b", "571c725614d93139", "25c1e9130b07eb85",
        "eb56f53c5dc9bc16", "2c2c7fc732281a85", "3061c62f34d28359",
        "293121312b561921", "d3571b6477bd41aa", "9ef3426f710c137d",
        "60cd58d195d5c03d"
    };
    static const char k_partial_hex[] = "3293fe041e690aaa";
    size_t i;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ice_biome init %d\n", rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, B016);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ice_biome load %s rc=%d\n", B016, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL ice_biome effective_seed=%d\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.identity.remix) {
        fprintf(stderr, "FAIL ice_biome fixture is remix\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    {
        int32_t fi;
        int found_min = 0;
        int found_max = 0;
        const tr_ck_section_t *sec = &sim.checkpoint.bin_section[1];

        for (fi = 0; fi < sec->field_count; fi++) {
            if (strcmp(sec->fields[fi].name, "GenVars.snowMinX") == 0) {
                check_i32(sim.snow_min_x_len, sec->fields[fi].value.n,
                          "load snow_min_x_len");
                found_min = 1;
            }
            if (strcmp(sec->fields[fi].name, "GenVars.snowMaxX") == 0) {
                check_i32(sim.snow_max_x_len, sec->fields[fi].value.n,
                          "load snow_max_x_len");
                found_max = 1;
            }
        }
        check(found_min && found_max, "loaded snow arrays");
        check(sim.snow_min_x != NULL && sim.snow_max_x != NULL,
              "loaded snow storage");
        if (g_fails != 0) {
            fprintf(stderr, "FAIL ice_biome snow length load fails=%d\n", g_fails);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
    }
    if (strcmp(sim.checkpoint.root_hex, k_input_root) != 0) {
        fprintf(stderr, "FAIL ice_biome input root got=%s want=%s\n",
                sim.checkpoint.root_hex, k_input_root);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (strcmp(sim.checkpoint.schema_sha256, k_schema) != 0) {
        fprintf(stderr, "FAIL ice_biome schema got=%s\n",
                sim.checkpoint.schema_sha256);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (!file_contains(ID_B016, k_oracle_binary)
        || !file_contains(ID_B016, k_oracle_source)
        || !file_contains(ID_B016, k_schema)) {
        fprintf(stderr, "FAIL ice_biome identity hashes\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (!file_contains(SIDECAR_P016, "1aeb7e12361eb654")
        || !file_contains(SIDECAR_P016, "689f0ebbaaa6ab07")) {
        fprintf(stderr, "FAIL ice_biome sidecar file mismatch\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(gen_blocks, 0, sizeof(gen_blocks));
    memset(main_blocks, 0, sizeof(main_blocks));
    seed_pass_streams(&sim);
    (void)tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks, UNIT_BLOCK_CAP,
                                   (uint64_t)ORACLE_BLOCK_CALLS);
    (void)tr_rng_stream_set_blocks(&sim.main_rand, main_blocks, UNIT_BLOCK_CAP,
                                   (uint64_t)ORACLE_BLOCK_CALLS);
    sim.last_pass_id = 16;
    rc = tr_worldgen_pass_generate_ice_biome(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ice_biome pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL ice_biome rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    check_u64(sim.gen_rand.call_count, 43148ull, "sidecar gen calls");
    check_u64(sim.gen_rand.draw_count, 43148ull, "sidecar gen draws");
    check_u64(sim.gen_rand.oracle_digest, parse_hex_u64("1aeb7e12361eb654"),
              "sidecar gen digest");
    check_u64(tr_rng_state_digest(&sim.gen_rand), parse_hex_u64("689f0ebbaaa6ab07"),
              "sidecar gen state");
    check_u64(sim.main_rand.call_count, 0, "sidecar main calls");
    check_u64(sim.main_rand.draw_count, 0, "sidecar main draws");
    check_u64(sim.main_rand.oracle_digest, parse_hex_u64("cbf29ce484222325"),
              "sidecar main digest");
    check_u64(tr_rng_state_digest(&sim.main_rand),
              parse_hex_u64("26de7dd5e150edda"), "sidecar main state");
    check_u64((uint64_t)sim.gen_rand.block_count, 10ull, "sidecar full blocks");
    for (i = 0; i < 10; i++) {
        check_u64(gen_blocks[i].calls, 4096ull, "block calls");
        check_u64(gen_blocks[i].digest, parse_hex_u64(block_hex[i]),
                  "block digest");
    }
    check_u64(sim.gen_rand.current_block_calls, 2188ull, "partial block calls");
    check_u64(sim.gen_rand.block_digest, parse_hex_u64(k_partial_hex),
              "partial block digest");
    if (g_fails != 0) {
        fprintf(stderr, "FAIL ice_biome sidecar checks fails=%d\n", g_fails);
        print_rng("ice_biome sidecar", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL ice_biome tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B017, diagf);
    (void)copy_first_line(diagf, diag, sizeof(diag));
    replay_diag(diagf, stderr);
    fclose(diagf);

    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL ice_biome match rc=%d first=%s\n", rc,
                diag[0] != '\0' ? diag : "(empty)");
        print_rng("ice_biome b016->b017", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS generate_ice_biome b016->b017 first_mismatch=null ");
    printf("input_root=%s output_root=%s ", k_input_root, k_output_root);
    print_rng("generate_ice_biome b016->b017", &sim);
    printf("pass_16_proof=classic-only\n");
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_casts();
    test_fail_closed();
    test_classic_unit();
    test_remix_and_dungeon();
    test_thickness_clamps();
    test_empty_loop();
    test_oracle_edges();
    test_range_throw_points();
    test_snow_failure_order();
    test_thick_zero_column();
    test_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit generate_ice_biome\n");

    if (run_boundary() != 0)
        return 1;
    return 0;
}
