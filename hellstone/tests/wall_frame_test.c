#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

enum {
    W = 12,
    H = 12,
    SEED = 12345,
    TR_WALL_STONE = 1,
    TR_WALL_DIRT = 2,
    TR_WALL_PEARLSTONE_BRICK = 21,
    TR_WALL_PHLEBAS = 146,
    TR_WALL_LAZURE = 185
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

static const int k_phlebas[4][3] = {
    {2, 4, 2},
    {1, 3, 1},
    {2, 2, 4},
    {1, 1, 3}
};

static const int k_lazure[2][2] = {
    {1, 3},
    {2, 4}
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

static void place_wall(tr_world_t *w, int32_t x, int32_t y, uint16_t wall)
{
    w->wall_type[tid(w, x, y)] = wall;
}

static void test_invalid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_world_t empty;
    uint16_t *saved;

    check_i32(tr_worldgen_wall_frame(NULL, 4, 4, true), TR_WG_ERR_INVAL,
              "null sim wall_frame");
    check_i32(tr_worldgen_square_wall_frame(NULL, 4, 4, true), TR_WG_ERR_INVAL,
              "null sim square");
    check(!tr_worldgen_skip_framing_because_of_gen(NULL), "null skip is false");

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_ERR_INVAL,
              "null world");

    check(setup(&sim, &w, SEED) == 0, "invalid setup");
    saved = w.tile_type;
    sim.world->tile_type = NULL;
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_ERR_INVAL,
              "null tile_type");
    w.tile_type = saved;
    teardown(&w);

    check(setup(&sim, &w, SEED) == 0, "invalid setup 2");
    check_i32(tr_worldgen_square_wall_frame(&sim, -1, 4, true), TR_WG_ERR_RANGE,
              "square x < 0");
    check_i32(tr_worldgen_square_wall_frame(&sim, 4, -1, true), TR_WG_ERR_RANGE,
              "square y < 0");
    check_i32(tr_worldgen_square_wall_frame(&sim, W, 4, true), TR_WG_ERR_RANGE,
              "square x == width");
    check_i32(tr_worldgen_square_wall_frame(&sim, 4, H, true), TR_WG_ERR_RANGE,
              "square y == height");
    check_u64(sim.gen_rand.draw_count, 0, "invalid coords no rng");
    teardown(&w);

    memset(&sim, 0, sizeof(sim));
    memset(&empty, 0, sizeof(empty));
    check(tr_world_alloc(&empty, 1, 8) == 0, "width 1 alloc");
    sim.world = &empty;
    check_i32(tr_worldgen_wall_frame(&sim, 0, 1, true), TR_WG_ERR_INVAL,
              "width 1");
    tr_world_free(&empty);
}

static void test_skip_framing(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[TR_TILE_RECORD_BYTES];
    uint8_t after[TR_TILE_RECORD_BYTES];

    check(setup(&sim, &w, SEED) == 0, "skip setup");
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    rec_at(&w, 4, 4, before);

    sim.generating_world = true;
    sim.skip_framing_during_gen = true;
    check(tr_worldgen_skip_framing_because_of_gen(&sim), "skip while generating");
    check_i32(tr_worldgen_square_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "skip square rc");
    rec_at(&w, 4, 4, after);
    check(rec_eq(before, after), "skip leaves tiles");
    check_u64(sim.gen_rand.draw_count, 0, "skip no gen rng");
    check_u64(sim.main_rand.draw_count, 0, "skip no main rng");

    sim.generating_world = false;
    sim.skip_framing_during_gen = true;
    check(!tr_worldgen_skip_framing_because_of_gen(&sim),
          "skip ignored when not generating");
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "frame when not generating");
    rec_at(&w, 4, 4, after);
    check(!rec_eq(before, after), "frames when generating_world is false");
    check(sim.gen_rand.draw_count > 0, "reset draws gen rng");
    check_u64(sim.main_rand.draw_count, 0, "main rng stays 0");

    teardown(&w);

    check(setup(&sim, &w, SEED) == 0, "skip setup 2");
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    rec_at(&w, 4, 4, before);
    sim.generating_world = true;
    sim.skip_framing_during_gen = false;
    check(!tr_worldgen_skip_framing_because_of_gen(&sim),
          "generating without skipFramingDuringGen");
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "pass 57 frames");
    rec_at(&w, 4, 4, after);
    check(!rec_eq(before, after), "pass 57 mutated frames");
    teardown(&w);
}

static void test_border(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[TR_TILE_RECORD_BYTES];
    uint8_t after[TR_TILE_RECORD_BYTES];
    int32_t x;
    int32_t y;

    check(setup(&sim, &w, SEED) == 0, "border setup");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++)
            place_wall(&w, x, y, (uint16_t)TR_WALL_STONE);
    }
    rec_at(&w, 0, 5, before);
    check_i32(tr_worldgen_wall_frame(&sim, 0, 5, true), TR_WG_OK,
              "wall_frame x=0");
    rec_at(&w, 0, 5, after);
    check(rec_eq(before, after), "x=0 no mutation");
    rec_at(&w, 5, 0, before);
    check_i32(tr_worldgen_wall_frame(&sim, 5, 0, true), TR_WG_OK,
              "wall_frame y=0");
    rec_at(&w, 5, 0, after);
    check(rec_eq(before, after), "y=0 no mutation");
    rec_at(&w, W - 1, 5, before);
    check_i32(tr_worldgen_wall_frame(&sim, W - 1, 5, true), TR_WG_OK,
              "wall_frame x=max-1");
    rec_at(&w, W - 1, 5, after);
    check(rec_eq(before, after), "x=max-1 no mutation");
    rec_at(&w, 5, H - 1, before);
    check_i32(tr_worldgen_wall_frame(&sim, 5, H - 1, true), TR_WG_OK,
              "wall_frame y=max-1");
    rec_at(&w, 5, H - 1, after);
    check(rec_eq(before, after), "y=max-1 no mutation");
    check_u64(sim.gen_rand.draw_count, 0, "border no rng");

    check_i32(tr_worldgen_square_wall_frame(&sim, 0, 0, true), TR_WG_OK,
              "square at origin");
    check_u64(sim.gen_rand.draw_count, 0, "square origin no rng");
    teardown(&w);
}

static void expect_oob_frozen(tr_worldgen_sim_t *sim, const tr_world_t *w,
                              const uint8_t before[WORLD_REC_BYTES],
                              uint64_t gen_draw, uint64_t main_draw,
                              uint64_t gen_state, uint64_t main_state,
                              uint64_t gen_digest, uint64_t main_digest,
                              int32_t i, int32_t j, const char *name)
{
    uint8_t after[WORLD_REC_BYTES];
    char buf[128];

    snprintf(buf, sizeof(buf), "%s rc", name);
    check_i32(tr_worldgen_wall_frame(sim, i, j, true), TR_WG_ERR_RANGE, buf);
    rec_world(w, after);
    snprintf(buf, sizeof(buf), "%s tiles", name);
    check(memcmp(before, after, (size_t)WORLD_REC_BYTES) == 0, buf);
    snprintf(buf, sizeof(buf), "%s gen draw", name);
    check_u64(sim->gen_rand.draw_count, gen_draw, buf);
    snprintf(buf, sizeof(buf), "%s main draw", name);
    check_u64(sim->main_rand.draw_count, main_draw, buf);
    snprintf(buf, sizeof(buf), "%s gen state", name);
    check_u64(tr_rng_state_digest(&sim->gen_rand), gen_state, buf);
    snprintf(buf, sizeof(buf), "%s main state", name);
    check_u64(tr_rng_state_digest(&sim->main_rand), main_state, buf);
    snprintf(buf, sizeof(buf), "%s gen digest", name);
    check_u64(sim->gen_rand.digest, gen_digest, buf);
    snprintf(buf, sizeof(buf), "%s main digest", name);
    check_u64(sim->main_rand.digest, main_digest, buf);
}

static void test_out_of_world(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint8_t before[WORLD_REC_BYTES];
    uint8_t after[WORLD_REC_BYTES];
    uint64_t gen_draw;
    uint64_t main_draw;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w, SEED) == 0, "oob setup");
    for (x = 0; x < W; x++) {
        for (y = 0; y < H; y++)
            place_wall(&w, x, y, (uint16_t)TR_WALL_STONE);
    }
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "oob interior prelude");
    check(sim.gen_rand.draw_count > 0, "oob prelude drew");

    rec_world(&w, before);
    gen_draw = sim.gen_rand.draw_count;
    main_draw = sim.main_rand.draw_count;
    gen_state = tr_rng_state_digest(&sim.gen_rand);
    main_state = tr_rng_state_digest(&sim.main_rand);
    gen_digest = sim.gen_rand.digest;
    main_digest = sim.main_rand.digest;

    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, -1, 5, "x=-1");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, 5, -1, "y=-1");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, -1, -1, "x=-1 y=-1");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, W, 5, "x==width");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, 5, H, "y==height");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, W, H,
                      "x==width y==height");

    sim.generating_world = true;
    sim.skip_framing_during_gen = true;
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, -1, -1,
                      "skip x=-1 y=-1");
    expect_oob_frozen(&sim, &w, before, gen_draw, main_draw, gen_state,
                      main_state, gen_digest, main_digest, W, H,
                      "skip x==width y==height");
    rec_world(&w, after);
    check(memcmp(before, after, (size_t)WORLD_REC_BYTES) == 0,
          "oob suite tiles frozen");
    teardown(&w);
}

static void test_zero_wall_cleanup(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t id;

    check(setup(&sim, &w, SEED) == 0, "zero setup");
    id = tid(&w, 4, 4);
    w.wall_type[id] = 0;
    set_wall_color(&w, 4, 4, 12);
    set_wfn(&w, 4, 4, 2);
    w.state[id].bits |= UINT32_C(0x001e0000);
    w.state[id].bits |= UINT32_C(0x00e00000);
    w.visibility[id] = (uint8_t)(TR_VIS_WALL_INVISIBLE | TR_VIS_WALL_FULLBRIGHT
                                 | TR_VIS_TILE_INVISIBLE | TR_VIS_RESERVED_MASK);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK, "zero wall rc");
    check_i32((int32_t)wall_color(&w, 4, 4), 0, "zero wall color");
    check((w.visibility[id] & TR_VIS_WALL_INVISIBLE) == 0, "clears invisible wall");
    check((w.visibility[id] & TR_VIS_WALL_FULLBRIGHT) == 0, "clears fullbright wall");
    check((w.visibility[id] & TR_VIS_TILE_INVISIBLE) != 0, "keeps tile invisible");
    check((w.visibility[id] & TR_VIS_RESERVED_MASK) == TR_VIS_RESERVED_MASK,
          "keeps reserved vis");
    check_i32((int32_t)wfn(&w, 4, 4), 2, "zero wall keeps frame number");
    check_u64(sim.gen_rand.draw_count, 0, "zero wall no rng");

    w.wall_type[id] = 400;
    set_wall_color(&w, 4, 4, 7);
    w.visibility[id] = TR_VIS_WALL_INVISIBLE;
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "wall >= Count");
    check_i32((int32_t)w.wall_type[id], 0, "clamps wall to 0");
    check_i32((int32_t)wall_color(&w, 4, 4), 0, "high wall clears color");
    check_u64(sim.gen_rand.draw_count, 0, "high wall no rng");
    teardown(&w);
}

static void apply_mask(tr_world_t *w, int32_t i, int32_t j, int mask,
                       uint16_t nwall)
{
    place_wall(w, i, j, (uint16_t)TR_WALL_STONE);
    place_wall(w, i, j - 1, (mask & 1) ? nwall : (uint16_t)0);
    place_wall(w, i - 1, j, (mask & 2) ? nwall : (uint16_t)0);
    place_wall(w, i + 1, j, (mask & 4) ? nwall : (uint16_t)0);
    place_wall(w, i, j + 1, (mask & 8) ? nwall : (uint16_t)0);
}

static void test_neighbor_masks(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int mask;
    int32_t i = 4;
    int32_t j = 4;

    check(setup(&sim, &w, SEED) == 0, "mask setup");
    for (mask = 0; mask < 16; mask++) {
        char name[64];
        int style;
        int32_t fn;

        tr_world_clear(&w);
        apply_mask(&w, i, j, mask, (uint16_t)TR_WALL_DIRT);
        fn = 1;
        set_wfn(&w, i, j, (uint32_t)fn);
        check_i32(tr_worldgen_wall_frame(&sim, i, j, false), TR_WG_OK,
                  "mask wall_frame");
        style = style_for(i, j, mask);
        snprintf(name, sizeof(name), "mask %d", mask);
        expect_frames(&w, i, j, style, fn, name);
    }
    check_u64(sim.gen_rand.draw_count, 0, "reset false no rng");

    /* Diagonals do not set merge bits. */
    tr_world_clear(&w);
    place_wall(&w, i, j, (uint16_t)TR_WALL_STONE);
    place_wall(&w, i - 1, j - 1, (uint16_t)TR_WALL_DIRT);
    place_wall(&w, i + 1, j - 1, (uint16_t)TR_WALL_DIRT);
    place_wall(&w, i - 1, j + 1, (uint16_t)TR_WALL_DIRT);
    place_wall(&w, i + 1, j + 1, (uint16_t)TR_WALL_DIRT);
    set_wfn(&w, i, j, 0);
    check_i32(tr_worldgen_wall_frame(&sim, i, j, false), TR_WG_OK, "diag rc");
    expect_frames(&w, i, j, 0, 0, "diagonals ignored");
    teardown(&w);
}

static void test_center_lookup(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t i;
    int32_t j;

    check(setup(&sim, &w, SEED) == 0, "center setup");
    for (i = 1; i <= 3; i++) {
        for (j = 1; j <= 3; j++) {
            char name[64];
            int style;

            tr_world_clear(&w);
            apply_mask(&w, i, j, 15, (uint16_t)TR_WALL_DIRT);
            set_wfn(&w, i, j, 2);
            check_i32(tr_worldgen_wall_frame(&sim, i, j, false), TR_WG_OK,
                      "center rc");
            style = 15 + k_center[i % 3][j % 3];
            snprintf(name, sizeof(name), "center i=%d j=%d", (int)i, (int)j);
            expect_frames(&w, i, j, style, 2, name);
        }
    }
    teardown(&w);
}

static void test_reset_true_false(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_stream_t expect;
    int32_t want;
    uint32_t kept;

    check(setup(&sim, &w, SEED) == 0, "reset setup");
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    set_wfn(&w, 4, 4, 3);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK, "reset false");
    check_i32((int32_t)wfn(&w, 4, 4), 3, "keeps existing number");
    expect_frames(&w, 4, 4, 0, 3, "reset false isolated");
    check_u64(sim.gen_rand.draw_count, 0, "reset false no draw");

    tr_rng_stream_init(&expect, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&expect, SEED);
    want = tr_rng_next_range(&expect, 0, 3, 0);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK, "reset true");
    check_i32((int32_t)wfn(&w, 4, 4), want, "reset true Next(0,3)");
    expect_frames(&w, 4, 4, 0, want, "reset true isolated");
    check_u64(sim.gen_rand.draw_count, 1, "reset true one draw");
    check_u64(sim.main_rand.draw_count, 0, "reset true no main");
    kept = wfn(&w, 4, 4);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK,
              "second reset false");
    check_i32((int32_t)wfn(&w, 4, 4), (int32_t)kept, "second keeps rolled number");
    teardown(&w);
}

static void test_wall21_extra_rng(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t seed;
    int seen_force = 0;
    int seen_keep = 0;

    for (seed = 1; seed < 400 && (seen_force == 0 || seen_keep == 0); seed++) {
        tr_rng_stream_t expect;
        int32_t first;
        int32_t extra;
        int32_t want;

        if (setup(&sim, &w, seed) != 0) {
            check(0, "wall21 setup");
            return;
        }
        place_wall(&w, 4, 4, (uint16_t)TR_WALL_PEARLSTONE_BRICK);
        tr_rng_stream_init(&expect, (uint8_t)TR_RNG_STREAM_GEN);
        tr_rng_stream_seed(&expect, seed);
        first = tr_rng_next_range(&expect, 0, 3, 0);
        extra = tr_rng_next_max(&expect, 2, 0);
        want = (extra == 0) ? 2 : first;
        check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK, "wall21 rc");
        check_i32((int32_t)wfn(&w, 4, 4), want, "wall21 frame number");
        check_u64(sim.gen_rand.draw_count, 2, "wall21 two draws");
        expect_frames(&w, 4, 4, 0, want, "wall21 frames");
        if (extra == 0)
            seen_force = 1;
        else
            seen_keep = 1;
        teardown(&w);
    }
    check(seen_force, "wall21 Next(2)==0 forces 2");
    check(seen_keep, "wall21 Next(2)!=0 keeps first");
}

static void test_large_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t i;
    int32_t j;

    check(setup(&sim, &w, SEED) == 0, "large setup");
    for (i = 1; i <= 3; i++) {
        for (j = 1; j <= 4; j++) {
            char name[64];
            int32_t fn;
            int style;

            tr_world_clear(&w);
            place_wall(&w, i, j, (uint16_t)TR_WALL_PHLEBAS);
            set_wfn(&w, i, j, 0);
            check_i32(tr_worldgen_wall_frame(&sim, i, j, true), TR_WG_OK,
                      "phlebas rc");
            fn = (int32_t)k_phlebas[j % 4][i % 3] - 1;
            style = style_for(i, j, 0);
            snprintf(name, sizeof(name), "phlebas i=%d j=%d", (int)i, (int)j);
            expect_frames(&w, i, j, style, fn, name);
        }
    }
    for (i = 1; i <= 2; i++) {
        for (j = 1; j <= 2; j++) {
            char name[64];
            int32_t fn;

            tr_world_clear(&w);
            place_wall(&w, i, j, (uint16_t)TR_WALL_LAZURE);
            check_i32(tr_worldgen_wall_frame(&sim, i, j, true), TR_WG_OK,
                      "lazure rc");
            fn = (int32_t)k_lazure[i % 2][j % 2] - 1;
            snprintf(name, sizeof(name), "lazure i=%d j=%d", (int)i, (int)j);
            expect_frames(&w, i, j, 0, fn, name);
        }
    }
    check_u64(sim.gen_rand.draw_count, 0, "large frames skip rng");

    tr_world_clear(&w);
    apply_mask(&w, 4, 4, 15, (uint16_t)TR_WALL_DIRT);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_PHLEBAS);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "phlebas full neighbors");
    {
        int32_t fn = (int32_t)k_phlebas[4 % 4][4 % 3] - 1;
        int style = 15 + k_center[4 % 3][4 % 3];
        expect_frames(&w, 4, 4, style, fn, "phlebas + center");
    }
    teardown(&w);
}

static void test_invisible_and_glass(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    size_t nid;

    check(setup(&sim, &w, SEED) == 0, "invis setup");
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    place_wall(&w, 4, 3, (uint16_t)TR_WALL_DIRT);
    nid = tid(&w, 4, 3);
    w.visibility[nid] = TR_VIS_WALL_INVISIBLE;
    set_wfn(&w, 4, 4, 1);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK, "invis rc");
    expect_frames(&w, 4, 4, 0, 1, "invisible neighbor skipped");

    tr_world_clear(&w);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    w.tile_type[tid(&w, 4, 3)] = (uint16_t)TR_TILE_GLASS;
    w.state[tid(&w, 4, 3)].bits |= TR_STATE_ACTIVE;
    set_wfn(&w, 4, 4, 1);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK, "glass rc");
    expect_frames(&w, 4, 4, 1, 1, "glass WallsMergeWith");

    tr_world_clear(&w);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    w.tile_type[tid(&w, 4, 3)] = (uint16_t)TR_TILE_GLASS;
    set_wfn(&w, 4, 4, 1);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK,
              "inactive glass rc");
    expect_frames(&w, 4, 4, 0, 1, "inactive glass does not merge");

    tr_world_clear(&w);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    w.tile_type[tid(&w, 3, 4)] = 1;
    w.state[tid(&w, 3, 4)].bits |= TR_STATE_ACTIVE;
    set_wfn(&w, 4, 4, 0);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK, "stone tile");
    expect_frames(&w, 4, 4, 0, 0, "non-glass tile does not merge");

    tr_world_clear(&w);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    place_wall(&w, 3, 4, (uint16_t)TR_WALL_DIRT);
    w.visibility[tid(&w, 3, 4)] = TR_VIS_WALL_INVISIBLE;
    w.tile_type[tid(&w, 3, 4)] = (uint16_t)TR_TILE_GLASS;
    w.state[tid(&w, 3, 4)].bits |= TR_STATE_ACTIVE;
    set_wfn(&w, 4, 4, 2);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK,
              "invis glass wall");
    expect_frames(&w, 4, 4, 0, 2, "invisible wins over merge");
    teardown(&w);
}

static void test_square_call_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t dx;
    int32_t dy;
    uint32_t before_fn[3][3];
    tr_rng_stream_t expect;
    int32_t want;

    check(setup(&sim, &w, SEED) == 0, "square setup");
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            int32_t x = 4 + dx;
            int32_t y = 4 + dy;
            uint32_t fn = ((uint32_t)(dx + 1) * 3u + (uint32_t)(dy + 1)) & 3u;
            place_wall(&w, x, y, (uint16_t)TR_WALL_STONE);
            set_wfn(&w, x, y, fn);
            before_fn[dx + 1][dy + 1] = fn;
        }
    }
    tr_rng_stream_init(&expect, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&expect, SEED);
    want = tr_rng_next_range(&expect, 0, 3, 0);
    check_i32(tr_worldgen_square_wall_frame(&sim, 4, 4, true), TR_WG_OK,
              "square rc");
    check_u64(sim.gen_rand.draw_count, 1, "only center reset draws");
    check_u64(sim.main_rand.draw_count, 0, "square no main rng");
    check_i32((int32_t)wfn(&w, 4, 4), want, "center rolled");
    for (dx = -1; dx <= 1; dx++) {
        for (dy = -1; dy <= 1; dy++) {
            int32_t x = 4 + dx;
            int32_t y = 4 + dy;
            if (dx == 0 && dy == 0)
                continue;
            check_i32((int32_t)wfn(&w, x, y),
                      (int32_t)before_fn[dx + 1][dy + 1],
                      "neighbor kept frame number");
        }
    }

    /* West high-id wall is zeroed before the center reads merge bits. */
    tr_world_clear(&w);
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    place_wall(&w, 3, 4, 400);
    set_wfn(&w, 4, 4, 1);
    check_i32(tr_worldgen_square_wall_frame(&sim, 4, 4, false), TR_WG_OK,
              "order high-wall square");
    check_i32((int32_t)w.wall_type[tid(&w, 3, 4)], 0, "west clamped first");
    expect_frames(&w, 4, 4, 0, 1, "center sees zeroed west");

    /* Framing only the center still merges a neighbor wall >= Count. */
    tr_world_clear(&w);
    place_wall(&w, 4, 4, (uint16_t)TR_WALL_STONE);
    place_wall(&w, 3, 4, 400);
    set_wfn(&w, 4, 4, 1);
    check_i32(tr_worldgen_wall_frame(&sim, 4, 4, false), TR_WG_OK,
              "center-only high neighbor");
    check_i32((int32_t)w.wall_type[tid(&w, 3, 4)], 400, "neighbor not clamped");
    expect_frames(&w, 4, 4, 2, 1, "wall>0 neighbor merges");
    teardown(&w);
}

static void test_deterministic(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    int32_t x;
    int32_t y;
    int32_t i;

    check(setup(&a, &wa, SEED) == 0, "det a");
    check(setup(&b, &wb, SEED) == 0, "det b");
    for (i = 0; i < 2; i++) {
        tr_worldgen_sim_t *sim = (i == 0) ? &a : &b;
        tr_world_t *w = (i == 0) ? &wa : &wb;
        apply_mask(w, 5, 5, 15, (uint16_t)TR_WALL_DIRT);
        place_wall(w, 6, 6, (uint16_t)TR_WALL_PEARLSTONE_BRICK);
        place_wall(w, 7, 7, (uint16_t)TR_WALL_PHLEBAS);
        check_i32(tr_worldgen_square_wall_frame(sim, 5, 5, true), TR_WG_OK,
                  "det square");
        check_i32(tr_worldgen_wall_frame(sim, 6, 6, true), TR_WG_OK, "det 21");
        check_i32(tr_worldgen_wall_frame(sim, 7, 7, true), TR_WG_OK, "det large");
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
    test_skip_framing();
    test_border();
    test_out_of_world();
    test_zero_wall_cleanup();
    test_neighbor_masks();
    test_center_lookup();
    test_reset_true_false();
    test_wall21_extra_rng();
    test_large_frames();
    test_invisible_and_glass();
    test_square_call_order();
    test_deterministic();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL wall_frame %d checks\n", g_fails);
        return 1;
    }
    printf("PASS wall_frame\n");
    return 0;
}
