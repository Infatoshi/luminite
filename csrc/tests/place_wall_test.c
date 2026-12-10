#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_place_wall.h"
#include "terraria/worldgen_sim.h"

enum {
    W = 12,
    H = 12,
    SEED = 12345,
    TR_WALL_DIRT = 2,
    TR_WALL_MUD_UNSAFE = 15,
    TR_WALL_JUNGLE_UNSAFE = 64,
    TR_WALL_MARBLE_UNSAFE = 178,
    TR_WALL_GRANITE_UNSAFE = 180,
    SITE_WF_FRAME_NUMBER = 5710
};

static const int16_t k_lookup[20][4][2] = {
    {{9, 3}, {10, 3}, {11, 3}, {6, 6}},
    {{6, 3}, {7, 3}, {8, 3}, {4, 6}},
    {{12, 0}, {12, 1}, {12, 2}, {12, 5}},
    {{1, 4}, {3, 4}, {5, 4}, {3, 6}},
    {{9, 0}, {9, 1}, {9, 2}, {9, 5}},
    {{0, 4}, {2, 4}, {4, 4}, {2, 6}},
    {{6, 4}, {7, 4}, {8, 4}, {5, 6}},
    {{1, 2}, {2, 2}, {3, 2}, {3, 5}},
    {{6, 0}, {7, 0}, {8, 0}, {6, 5}},
    {{5, 0}, {5, 1}, {5, 2}, {5, 5}},
    {{1, 3}, {3, 3}, {5, 3}, {1, 6}},
    {{4, 0}, {4, 1}, {4, 2}, {4, 5}},
    {{0, 3}, {2, 3}, {4, 3}, {0, 6}},
    {{0, 0}, {0, 1}, {0, 2}, {0, 5}},
    {{1, 0}, {2, 0}, {3, 0}, {1, 5}},
    {{1, 1}, {2, 1}, {3, 1}, {2, 5}},
    {{6, 1}, {7, 1}, {8, 1}, {7, 5}},
    {{6, 2}, {7, 2}, {8, 2}, {8, 5}},
    {{10, 0}, {10, 1}, {10, 2}, {10, 5}},
    {{11, 0}, {11, 1}, {11, 2}, {11, 5}}
};

static const int k_center[3][3] = {
    {2, 0, 0},
    {0, 1, 4},
    {0, 3, 0}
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static uint32_t wfn(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits >> 15) & 3u;
}

static uint32_t wfx(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits >> 17) & 0xfu;
}

static uint32_t wfy(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits >> 21) & 7u;
}

static uint32_t wall_color(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits >> 8) & 0x1fu;
}

static void set_wfn(tr_world_t *w, int32_t x, int32_t y, uint32_t n)
{
    uint32_t *bits = &w->state[tid(w, x, y)].bits;
    *bits &= ~UINT32_C(0x00018000);
    *bits |= (n & 3u) << 15;
}

static void set_wall_color(tr_world_t *w, int32_t x, int32_t y, uint32_t c)
{
    uint32_t *bits = &w->state[tid(w, x, y)].bits;
    *bits &= ~UINT32_C(0x00001f00);
    *bits |= (c & 0x1fu) << 8;
}

static void rec_at(const tr_world_t *w, int32_t x, int32_t y,
                   uint8_t out[TR_TILE_RECORD_BYTES])
{
    tr_tile_encode(w, tid(w, x, y), out);
}

static int rec_eq(const uint8_t a[TR_TILE_RECORD_BYTES],
                  const uint8_t b[TR_TILE_RECORD_BYTES])
{
    return memcmp(a, b, (size_t)TR_TILE_RECORD_BYTES) == 0;
}

enum { WORLD_REC_BYTES = W * H * TR_TILE_RECORD_BYTES };

static void rec_world(const tr_world_t *w, uint8_t out[WORLD_REC_BYTES])
{
    int32_t x;
    int32_t y;
    size_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            rec_at(w, x, y, out + n);
            n += (size_t)TR_TILE_RECORD_BYTES;
        }
    }
}

static int style_for(int32_t i, int32_t j, int mask)
{
    if (mask == 15)
        return 15 + k_center[i % 3][j % 3];
    return mask;
}

static void expect_frames(const tr_world_t *w, int32_t x, int32_t y, int style,
                          int32_t fn, const char *name)
{
    char buf[128];

    snprintf(buf, sizeof(buf), "%s wfn", name);
    check_i32((int32_t)wfn(w, x, y), fn, buf);
    snprintf(buf, sizeof(buf), "%s wfx", name);
    check_i32((int32_t)wfx(w, x, y), (int32_t)k_lookup[style][fn][0], buf);
    snprintf(buf, sizeof(buf), "%s wfy", name);
    check_i32((int32_t)wfy(w, x, y), (int32_t)k_lookup[style][fn][1], buf);
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t seed)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    if (tr_world_alloc(w, W, H) != 0)
        return -1;
    sim->world = w;
    sim->identity.dedicated_server = true;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    return 0;
}

static void teardown(tr_world_t *w)
{
    tr_world_free(w);
}

static void copy_world(tr_world_t *dst, const tr_world_t *src)
{
    int32_t x;
    int32_t y;
    uint8_t rec[TR_TILE_RECORD_BYTES];

    for (x = 0; x < src->width; x++) {
        for (y = 0; y < src->height; y++) {
            rec_at(src, x, y, rec);
            tr_tile_decode(dst, tid(dst, x, y), rec);
        }
    }
}

typedef struct {
    uint8_t tiles[WORLD_REC_BYTES];
    uint64_t gen_draw;
    uint64_t main_draw;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
} snap_t;

static void snap_state(const tr_worldgen_sim_t *sim, const tr_world_t *w,
                       snap_t *s)
{
    rec_world(w, s->tiles);
    s->gen_draw = sim->gen_rand.draw_count;
    s->main_draw = sim->main_rand.draw_count;
    s->gen_state = tr_rng_state_digest(&sim->gen_rand);
    s->main_state = tr_rng_state_digest(&sim->main_rand);
    s->gen_digest = sim->gen_rand.digest;
    s->main_digest = sim->main_rand.digest;
}

static void expect_frozen(const tr_worldgen_sim_t *sim, const tr_world_t *w,
                          const snap_t *before, int rc, int want,
                          const char *name)
{
    snap_t after;
    char buf[128];

    snprintf(buf, sizeof(buf), "%s rc", name);
    check_i32(rc, want, buf);
    snap_state(sim, w, &after);
    snprintf(buf, sizeof(buf), "%s tiles", name);
    check(memcmp(before->tiles, after.tiles, (size_t)WORLD_REC_BYTES) == 0, buf);
    snprintf(buf, sizeof(buf), "%s gen draw", name);
    check_u64(after.gen_draw, before->gen_draw, buf);
    snprintf(buf, sizeof(buf), "%s main draw", name);
    check_u64(after.main_draw, before->main_draw, buf);
    snprintf(buf, sizeof(buf), "%s gen state", name);
    check_u64(after.gen_state, before->gen_state, buf);
    snprintf(buf, sizeof(buf), "%s main state", name);
    check_u64(after.main_state, before->main_state, buf);
    snprintf(buf, sizeof(buf), "%s gen digest", name);
    check_u64(after.gen_digest, before->gen_digest, buf);
    snprintf(buf, sizeof(buf), "%s main digest", name);
    check_u64(after.main_digest, before->main_digest, buf);
}

static void expect_err(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t i,
                       int32_t j, int32_t type, bool mute, int want,
                       const char *name)
{
    snap_t before;
    int rc;

    snap_state(sim, w, &before);
    rc = tr_worldgen_place_wall(sim, i, j, type, mute);
    expect_frozen(sim, w, &before, rc, want, name);
}

static void apply_mask(tr_world_t *w, int32_t i, int32_t j, int mask,
                       uint16_t nwall)
{
    w->wall_type[tid(w, i, j - 1)] = (mask & 1) ? nwall : (uint16_t)0;
    w->wall_type[tid(w, i - 1, j)] = (mask & 2) ? nwall : (uint16_t)0;
    w->wall_type[tid(w, i + 1, j)] = (mask & 4) ? nwall : (uint16_t)0;
    w->wall_type[tid(w, i, j + 1)] = (mask & 8) ? nwall : (uint16_t)0;
}

static int32_t expect_next03(int32_t seed, uint64_t skip)
{
    tr_rng_stream_t expect;
    uint64_t n;

    tr_rng_stream_init(&expect, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&expect, seed);
    for (n = 0; n < skip; n++)
        (void)tr_rng_next_range(&expect, 0, 3, 0);
    return tr_rng_next_range(&expect, 0, 3, 0);
}

static void test_invalid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_world_t empty;
    snap_t before;
    uint16_t *saved_tile;
    uint16_t *saved_wall;
    tr_liquid_t *saved_liquid;
    uint8_t *saved_vis;
    tr_tile_state_t *saved_state;
    int rc;

    check_i32(tr_worldgen_place_wall(NULL, 5, 5, TR_WALL_MUD_UNSAFE, true),
              TR_WG_ERR_INVAL, "null sim");

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true),
              TR_WG_ERR_INVAL, "null world");

    check(setup(&sim, &w, SEED) == 0, "invalid setup");
    snap_state(&sim, &w, &before);

    saved_tile = w.tile_type;
    w.tile_type = NULL;
    rc = tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true);
    w.tile_type = saved_tile;
    expect_frozen(&sim, &w, &before, rc, TR_WG_ERR_INVAL, "null tile_type");

    saved_wall = w.wall_type;
    w.wall_type = NULL;
    rc = tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true);
    w.wall_type = saved_wall;
    expect_frozen(&sim, &w, &before, rc, TR_WG_ERR_INVAL, "null wall_type");

    saved_liquid = w.liquid;
    w.liquid = NULL;
    rc = tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true);
    w.liquid = saved_liquid;
    expect_frozen(&sim, &w, &before, rc, TR_WG_ERR_INVAL, "null liquid");

    saved_vis = w.visibility;
    w.visibility = NULL;
    rc = tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true);
    w.visibility = saved_vis;
    expect_frozen(&sim, &w, &before, rc, TR_WG_ERR_INVAL, "null visibility");

    saved_state = w.state;
    w.state = NULL;
    rc = tr_worldgen_place_wall(&sim, 5, 5, TR_WALL_MUD_UNSAFE, true);
    w.state = saved_state;
    expect_frozen(&sim, &w, &before, rc, TR_WG_ERR_INVAL, "null state");

    expect_err(&sim, &w, 5, 5, -1, true, TR_WG_ERR_INVAL, "type -1");
    expect_err(&sim, &w, 5, 5, TR_WALL_ID_COUNT, true, TR_WG_ERR_INVAL,
               "type == Count");
    expect_err(&sim, &w, 5, 5, 400, true, TR_WG_ERR_INVAL, "type 400");
    expect_err(&sim, &w, 5, 5, 65535, true, TR_WG_ERR_INVAL, "type 65535");
    teardown(&w);

    memset(&sim, 0, sizeof(sim));
    memset(&empty, 0, sizeof(empty));
    check(tr_world_alloc(&empty, 1, 8) == 0, "width 1 alloc");
    sim.world = &empty;
    sim.identity.dedicated_server = true;
    tr_rng_stream_init(&sim.gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim.main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    tr_rng_stream_seed(&sim.main_rand, SEED);
    check_i32(tr_worldgen_place_wall(&sim, 0, 1, TR_WALL_MUD_UNSAFE, true),
              TR_WG_ERR_INVAL, "width 1");
    check_u64(sim.gen_rand.draw_count, 0, "width 1 no gen rng");
    check_u64(sim.main_rand.draw_count, 0, "width 1 no main rng");
    tr_world_free(&empty);
}

static void test_border(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    static const int32_t xs[] = {0, 1, W - 2, W - 1, 5, 5, 5, 5};
    static const int32_t ys[] = {5, 5, 5, 5, 0, 1, H - 2, H - 1};
    static const char *names[] = {
        "x=0", "x=1", "x=width-2", "x=width-1",
        "y=0", "y=1", "y=height-2", "y=height-1"
    };
    size_t n;

    check(setup(&sim, &w, SEED) == 0, "border setup");
    set_wall_color(&w, 1, 5, 9);
    w.visibility[tid(&w, 1, 5)] = TR_VIS_WALL_FULLBRIGHT;
    for (n = 0; n < sizeof(xs) / sizeof(xs[0]); n++)
        expect_err(&sim, &w, xs[n], ys[n], TR_WALL_MUD_UNSAFE, true, TR_WG_OK,
                   names[n]);
    check_i32((int32_t)w.wall_type[tid(&w, 1, 5)], 0, "border keeps empty");
    check_i32((int32_t)wall_color(&w, 1, 5), 9, "border keeps paint");
    teardown(&w);
}

static void test_out_of_world(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w, SEED) == 0, "oob setup");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++)
            w.wall_type[tid(&w, x, y)] = (uint16_t)TR_WALL_DIRT;
    }
    expect_err(&sim, &w, -1, 5, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "x=-1");
    expect_err(&sim, &w, 5, -1, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "y=-1");
    expect_err(&sim, &w, -1, -1, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "x=-1 y=-1");
    expect_err(&sim, &w, W, 5, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "x==width");
    expect_err(&sim, &w, 5, H, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "y==height");
    expect_err(&sim, &w, W, H, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "x==width y==height");
    expect_err(&sim, &w, W + 3, 5, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "x>width");
    expect_err(&sim, &w, 5, H + 3, TR_WALL_MUD_UNSAFE, true, TR_WG_ERR_RANGE,
               "y>height");
    teardown(&w);
}

static void test_mixed_oob_invalid_type(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;
    static const int32_t bad_types[] = {
        -1, TR_WALL_ID_COUNT, 400, 65535
    };
    static const int32_t xs[] = {-1, 5, -1, W, 5, W, W + 3, 5};
    static const int32_t ys[] = {5, -1, -1, 5, H, H, 5, H + 3};
    static const char *names[] = {
        "oob x=-1 type=-1",
        "oob y=-1 type=Count",
        "oob x=-1 y=-1 type=400",
        "oob x==width type=65535",
        "oob y==height type=-1",
        "oob x==width y==height type=Count",
        "oob x>width type=400",
        "oob y>height type=65535"
    };
    size_t n;

    check(setup(&sim, &w, SEED) == 0, "mixed oob setup");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++) {
            w.wall_type[tid(&w, x, y)] = (uint16_t)TR_WALL_DIRT;
            set_wall_color(&w, x, y, 9);
            w.visibility[tid(&w, x, y)] = TR_VIS_WALL_FULLBRIGHT;
        }
    }
    (void)tr_rng_next_range(&sim.gen_rand, 0, 3, 0);
    (void)tr_rng_next_range(&sim.main_rand, 0, 3, 0);
    for (n = 0; n < sizeof(xs) / sizeof(xs[0]); n++)
        expect_err(&sim, &w, xs[n], ys[n], bad_types[n % 4], true,
                   TR_WG_ERR_RANGE, names[n]);
    teardown(&w);
}

static void test_mixed_border_invalid_type(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;
    static const int32_t bad_types[] = {
        -1, TR_WALL_ID_COUNT, 400, 65535
    };
    static const int32_t xs[] = {0, 1, W - 2, W - 1, 5, 5, 5, 5};
    static const int32_t ys[] = {5, 5, 5, 5, 0, 1, H - 2, H - 1};
    static const char *names[] = {
        "border x=0 type=-1",
        "border x=1 type=Count",
        "border x=width-2 type=400",
        "border x=width-1 type=65535",
        "border y=0 type=-1",
        "border y=1 type=Count",
        "border y=height-2 type=400",
        "border y=height-1 type=65535"
    };
    size_t n;

    check(setup(&sim, &w, SEED) == 0, "mixed border setup");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++) {
            w.wall_type[tid(&w, x, y)] = (uint16_t)TR_WALL_DIRT;
            set_wall_color(&w, x, y, 9);
            w.visibility[tid(&w, x, y)] = TR_VIS_WALL_FULLBRIGHT;
        }
    }
    (void)tr_rng_next_range(&sim.gen_rand, 0, 3, 0);
    (void)tr_rng_next_range(&sim.main_rand, 0, 3, 0);
    for (n = 0; n < sizeof(xs) / sizeof(xs[0]); n++)
        expect_err(&sim, &w, xs[n], ys[n], bad_types[n % 4], true, TR_WG_OK,
                   names[n]);
    check_i32((int32_t)w.wall_type[tid(&w, 1, 5)], TR_WALL_DIRT,
              "mixed border keeps wall");
    check_i32((int32_t)wall_color(&w, 1, 5), 9, "mixed border keeps paint");
    teardown(&w);
}

static void test_occupied(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[TR_TILE_RECORD_BYTES];
    uint8_t after[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, SEED) == 0, "occupied setup");
    w.wall_type[tid(&w, 5, 5)] = (uint16_t)TR_WALL_DIRT;
    set_wfn(&w, 5, 5, 2);
    set_wall_color(&w, 5, 5, 4);
    rec_at(&w, 5, 5, before);
    expect_err(&sim, &w, 5, 5, TR_WALL_MUD_UNSAFE, true, TR_WG_OK, "occupied");
    rec_at(&w, 5, 5, after);
    check(rec_eq(before, after), "occupied tile");
    check_i32((int32_t)w.wall_type[tid(&w, 5, 5)], TR_WALL_DIRT,
              "occupied keeps wall");
    teardown(&w);
}

static void check_outside_3x3(const tr_world_t *before, const tr_world_t *after,
                              int32_t i, int32_t j, const char *name)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < before->width; x++) {
        for (y = 0; y < before->height; y++) {
            uint8_t a[TR_TILE_RECORD_BYTES];
            uint8_t b[TR_TILE_RECORD_BYTES];
            char buf[128];

            if (x >= i - 1 && x <= i + 1 && y >= j - 1 && y <= j + 1)
                continue;
            rec_at(before, x, y, a);
            rec_at(after, x, y, b);
            snprintf(buf, sizeof(buf), "%s outside (%d,%d)", name, (int)x,
                     (int)y);
            check(rec_eq(a, b), buf);
        }
    }
}

static void check_clone_3x3(tr_worldgen_sim_t *sim, tr_world_t *w,
                            tr_worldgen_sim_t *clone_sim, tr_world_t *clone,
                            int32_t i, int32_t j, int32_t type, bool mute,
                            const char *name)
{
    int32_t x;
    int32_t y;
    uint64_t main0;
    int rc;
    int crc;

    copy_world(clone, w);
    clone_sim->world = clone;
    clone_sim->identity.dedicated_server = sim->identity.dedicated_server;
    clone_sim->gen_rand = sim->gen_rand;
    clone_sim->main_rand = sim->main_rand;

    main0 = sim->main_rand.draw_count;
    clone->wall_type[tid(clone, i, j)] = (uint16_t)type;
    crc = tr_worldgen_square_wall_frame(clone_sim, i, j, true);
    rc = tr_worldgen_place_wall(sim, i, j, type, mute);
    check_i32(rc, TR_WG_OK, name);
    check_i32(crc, TR_WG_OK, name);
    for (x = i - 1; x <= i + 1; x++) {
        for (y = j - 1; y <= j + 1; y++) {
            uint8_t a[TR_TILE_RECORD_BYTES];
            uint8_t b[TR_TILE_RECORD_BYTES];
            char buf[128];

            rec_at(w, x, y, a);
            rec_at(clone, x, y, b);
            snprintf(buf, sizeof(buf), "%s 3x3 (%d,%d)", name, (int)x, (int)y);
            check(rec_eq(a, b), buf);
        }
    }
    check_u64(sim->gen_rand.draw_count, clone_sim->gen_rand.draw_count,
              "clone gen draw");
    check_u64(sim->main_rand.draw_count, main0, "place main unused");
    check(tr_rng_state_equal(&sim->gen_rand, &clone_sim->gen_rand),
          "clone gen state");
}

static void test_success_walls(void)
{
    static const int32_t walls[] = {
        TR_WALL_MUD_UNSAFE, TR_WALL_JUNGLE_UNSAFE, TR_WALL_MARBLE_UNSAFE,
        TR_WALL_GRANITE_UNSAFE
    };
    static const char *names[] = {"wall 15", "wall 64", "wall 178", "wall 180"};
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_worldgen_sim_t clone_sim;
    tr_world_t clone;
    tr_world_t before_w;
    size_t n;
    int32_t i = 5;
    int32_t j = 5;

    check(setup(&sim, &w, SEED) == 0, "success setup");
    check(setup(&clone_sim, &clone, SEED) == 0, "success clone");
    memset(&before_w, 0, sizeof(before_w));
    check(tr_world_alloc(&before_w, W, H) == 0, "success before alloc");

    for (n = 0; n < sizeof(walls) / sizeof(walls[0]); n++) {
        tr_rng_call_t calls[4];
        int32_t fn;
        uint64_t gen0;
        char buf[64];

        tr_world_clear(&w);
        set_wall_color(&w, i - 1, j - 1, 7);
        w.visibility[tid(&w, i - 1, j - 1)] =
            (uint8_t)(TR_VIS_WALL_FULLBRIGHT | TR_VIS_WALL_INVISIBLE);
        set_wall_color(&w, 0, 0, 11);
        copy_world(&before_w, &w);
        tr_rng_stream_init(&sim.gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
        tr_rng_stream_init(&sim.main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
        check(tr_rng_stream_set_verify(&sim.gen_rand, calls, 4) == 0,
              "verify buf");
        tr_rng_stream_seed(&sim.gen_rand, SEED);
        tr_rng_stream_seed(&sim.main_rand, SEED);
        gen0 = sim.gen_rand.draw_count;
        fn = expect_next03(SEED, 0);
        snprintf(buf, sizeof(buf), "%s isolated", names[n]);
        check_clone_3x3(&sim, &w, &clone_sim, &clone, i, j, walls[n], true, buf);
        check_i32((int32_t)w.wall_type[tid(&w, i, j)], walls[n], names[n]);
        expect_frames(&w, i, j, 0, fn, names[n]);
        check_i32((int32_t)wall_color(&w, i - 1, j - 1), 0,
                  "diag paint cleared");
        check_i32((int32_t)(w.visibility[tid(&w, i - 1, j - 1)]
                            & (TR_VIS_WALL_FULLBRIGHT | TR_VIS_WALL_INVISIBLE)),
                  0, "diag coating cleared");
        check_i32((int32_t)wall_color(&w, 0, 0), 11, "outside paint kept");
        check_outside_3x3(&before_w, &w, i, j, names[n]);
        check_u64(sim.gen_rand.draw_count, gen0 + 1, "one Next(0,3)");
        check_u64(sim.gen_rand.call_count, 1, "one recorded draw");
        check_i32((int32_t)calls[0].site, SITE_WF_FRAME_NUMBER, "site");
        check_i32((int32_t)calls[0].op, TR_RNG_OP_NEXT_RANGE, "op");
        check_i32(calls[0].arg0, 0, "min");
        check_i32(calls[0].arg1, 3, "max");
        check_i32(calls[0].result_i32, fn, "result");
        check_i32((int32_t)calls[0].stream_id, TR_RNG_STREAM_GEN, "stream");
        check_u64(sim.main_rand.draw_count, 0, "main unused");
        check_u64(sim.main_rand.call_count, 0, "main no calls");
    }
    teardown(&w);
    teardown(&clone);
    tr_world_free(&before_w);
}

static void test_mask_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_worldgen_sim_t clone_sim;
    tr_world_t clone;
    int mask;
    int32_t i = 5;
    int32_t j = 5;

    check(setup(&sim, &w, SEED) == 0, "mask setup");
    check(setup(&clone_sim, &clone, SEED) == 0, "mask clone");
    for (mask = 0; mask < 16; mask++) {
        char name[64];
        int32_t fn;
        int style;

        tr_world_clear(&w);
        apply_mask(&w, i, j, mask, (uint16_t)TR_WALL_DIRT);
        set_wfn(&w, i, j - 1, 1);
        set_wfn(&w, i - 1, j, 2);
        set_wfn(&w, i + 1, j, 3);
        set_wfn(&w, i, j + 1, 0);
        tr_rng_stream_init(&sim.gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
        tr_rng_stream_init(&sim.main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
        tr_rng_stream_seed(&sim.gen_rand, SEED);
        tr_rng_stream_seed(&sim.main_rand, SEED);
        fn = expect_next03(SEED, 0);
        snprintf(name, sizeof(name), "mask %d", mask);
        check_clone_3x3(&sim, &w, &clone_sim, &clone, i, j, TR_WALL_MUD_UNSAFE,
                        true, name);
        style = style_for(i, j, mask);
        expect_frames(&w, i, j, style, fn, name);
        check_u64(sim.gen_rand.draw_count, 1, "mask one draw");
        check_u64(sim.main_rand.draw_count, 0, "mask no main");
    }
    teardown(&w);
    teardown(&clone);
}

static void test_mute_and_client(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_worldgen_sim_t client;
    tr_world_t wc;
    int32_t x;
    int32_t y;

    check(setup(&a, &wa, SEED) == 0, "mute a");
    check(setup(&b, &wb, SEED) == 0, "mute b");
    check_i32(tr_worldgen_place_wall(&a, 5, 5, TR_WALL_JUNGLE_UNSAFE, true),
              TR_WG_OK, "mute true");
    check_i32(tr_worldgen_place_wall(&b, 5, 5, TR_WALL_JUNGLE_UNSAFE, false),
              TR_WG_OK, "dedicated mute false");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++) {
            uint8_t ra[TR_TILE_RECORD_BYTES];
            uint8_t rb[TR_TILE_RECORD_BYTES];

            rec_at(&wa, x, y, ra);
            rec_at(&wb, x, y, rb);
            if (!rec_eq(ra, rb)) {
                fprintf(stderr, "FAIL mute tiles (%d,%d)\n", (int)x, (int)y);
                g_fails++;
            }
        }
    }
    check(tr_rng_state_equal(&a.gen_rand, &b.gen_rand), "mute gen state");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "mute gen draw");
    check_u64(a.main_rand.draw_count, 0, "mute a main");
    check_u64(b.main_rand.draw_count, 0, "mute b main");
    teardown(&wa);
    teardown(&wb);

    check(setup(&client, &wc, SEED) == 0, "client setup");
    client.identity.dedicated_server = false;
    expect_err(&client, &wc, 5, 5, TR_WALL_MUD_UNSAFE, false, TR_WG_ERR_INVAL,
               "client mute false");
    check_i32((int32_t)wc.wall_type[tid(&wc, 5, 5)], 0, "client no write");
    check_i32(tr_worldgen_place_wall(&client, 5, 5, TR_WALL_MUD_UNSAFE, true),
              TR_WG_OK, "client mute true");
    check_i32((int32_t)wc.wall_type[tid(&wc, 5, 5)], TR_WALL_MUD_UNSAFE,
              "client mute true wrote");
    teardown(&wc);
}

static void test_deterministic(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    int32_t x;
    int32_t y;
    int32_t n;

    check(setup(&a, &wa, SEED) == 0, "det a");
    check(setup(&b, &wb, SEED) == 0, "det b");
    for (n = 0; n < 2; n++) {
        tr_worldgen_sim_t *sim = (n == 0) ? &a : &b;
        tr_world_t *w = (n == 0) ? &wa : &wb;

        apply_mask(w, 5, 5, 15, (uint16_t)TR_WALL_DIRT);
        check_i32(tr_worldgen_place_wall(sim, 5, 5, TR_WALL_MUD_UNSAFE, true),
                  TR_WG_OK, "det 15");
        check_i32(tr_worldgen_place_wall(sim, 6, 6, TR_WALL_JUNGLE_UNSAFE, true),
                  TR_WG_OK, "det 64");
        check_i32(tr_worldgen_place_wall(sim, 7, 7, TR_WALL_MARBLE_UNSAFE, false),
                  TR_WG_OK, "det 178");
        check_i32(tr_worldgen_place_wall(sim, 8, 8, TR_WALL_GRANITE_UNSAFE, true),
                  TR_WG_OK, "det 180");
        check_i32(tr_worldgen_place_wall(sim, 5, 5, TR_WALL_MUD_UNSAFE, true),
                  TR_WG_OK, "det occupied repeat");
    }
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++) {
            uint8_t ra[TR_TILE_RECORD_BYTES];
            uint8_t rb[TR_TILE_RECORD_BYTES];

            rec_at(&wa, x, y, ra);
            rec_at(&wb, x, y, rb);
            if (!rec_eq(ra, rb)) {
                fprintf(stderr, "FAIL det tile (%d,%d)\n", (int)x, (int)y);
                g_fails++;
            }
        }
    }
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "det draw count");
    check(tr_rng_state_equal(&a.gen_rand, &b.gen_rand), "det gen state");
    check(tr_rng_state_equal(&a.main_rand, &b.main_rand), "det main state");
    check_u64(a.main_rand.draw_count, 0, "det main unused");
    teardown(&wa);
    teardown(&wb);
}

int main(void)
{
    test_invalid();
    test_border();
    test_out_of_world();
    test_mixed_oob_invalid_type();
    test_mixed_border_invalid_type();
    test_occupied();
    test_success_walls();
    test_mask_frames();
    test_mute_and_client();
    test_deterministic();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL place_wall %d checks\n", g_fails);
        return 1;
    }
    printf("PASS place_wall\n");
    return 0;
}
