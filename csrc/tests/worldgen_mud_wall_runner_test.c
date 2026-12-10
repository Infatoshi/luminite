#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_mud_wall_runner.h"

/*
 * Independent UnifiedRandom / C# conv.i4 literals. These are not filled
 * from tr_worldgen_mud_wall_runner, tr_rng_next_range, or tr_urand_next_range.
 *
 * seed 28:  Next(8,21)=12, Next(8,33)=8, Next(-10,11)=-3, 1
 * seed 4:   Next(8,21)=18, Next(8,33)=32, Next(-10,11)=1, -2
 * seed 12345: Next(8,21)=8, Next(8,33)=9, Next(-10,11)=6, 0
 * seed 35:  Next(8,21)=8, Next(8,33)=10, Next(-10,11)=-6, -10
 * seed 6:   Next(8,21)=19, Next(8,33)=22, Next(-10,11)=10, 7
 * seed 49:  Next(8,21)=12, Next(8,33)=12, Next(-10,11)=-10, -10
 */
enum {
    SITE_MWR_STRENGTH = 1850,
    SITE_MWR_STEPS = 1851,
    SITE_MWR_VEL_X = 1852,
    SITE_MWR_VEL_Y = 1853,
    SITE_MWR_CELL = 1854,
    SITE_MWR_ACCEL_X = 1855,
    SITE_MWR_ACCEL_Y = 1856,
    CALL_CAP = 8192,
    UNIT_W = 24,
    UNIT_H = 24
};

static const int32_t k_seed_steps8 = 28;
static const int32_t k_steps8 = 8;
static const int32_t k_str_steps8 = 12;
static const int32_t k_vx_steps8 = -3;
static const int32_t k_vy_steps8 = 1;
static const int32_t k_steps8_cell0 = 7;
static const int32_t k_steps8_first_cells = 144;
static const int32_t k_steps8_last_cells = 2;
static const int32_t k_steps8_cells = 458;
static const int32_t k_steps8_calls = 478;
static const int32_t k_steps8_ax0 = -7;
static const int32_t k_steps8_ay0 = 9;

static const int32_t k_seed_steps32 = 4;
static const int32_t k_steps32 = 32;
static const int32_t k_str_steps32 = 18;
static const int32_t k_vx_steps32 = 1;
static const int32_t k_vy_steps32 = -2;
static const int32_t k_steps32_cells = 3581;
static const int32_t k_steps32_calls = 3649;

static const int32_t k_seed_pos = 12345;
static const int32_t k_str_pos = 8;
static const int32_t k_steps_pos = 9;
static const int32_t k_vx_pos = 6;
static const int32_t k_vy_pos = 0;
static const int32_t k_pos_cell0[8] = { 6, 7, -7, 5, -5, 0, -6, -2 };
static const int32_t k_pos_ax0 = 6;
static const int32_t k_pos_ay0 = -3;
static const int32_t k_pos_first_cells = 64;
static const int32_t k_pos_cells = 232;
static const int32_t k_pos_calls = 254;
static const int32_t k_pos_cleared_n = 16;
static const int32_t k_pos_cleared[][2] = {
    { 7, 11 }, { 8, 11 }, { 8, 12 }, { 9, 11 }, { 9, 12 }, { 9, 13 },
    { 10, 11 }, { 10, 12 }, { 10, 13 }, { 11, 11 }, { 11, 12 }, { 11, 13 },
    { 12, 11 }, { 12, 12 }, { 13, 11 }, { 14, 11 }
};

static const int32_t k_seed_neg = 35;
static const int32_t k_str_neg = 8;
static const int32_t k_steps_neg = 10;
static const int32_t k_vx_neg = -6;
static const int32_t k_vy_neg = -10;
static const int32_t k_neg_calls = 291;
static const int32_t k_neg_outside[][2] = {
    { 3, 2 }, { 3, 3 }, { 4, 3 }, { 5, 3 }
};

static const int32_t k_seed_clamp_pos = 6;
static const int32_t k_vx_clamp_pos = 10;
static const int32_t k_vy_clamp_pos = 7;
static const int32_t k_str_clamp_pos = 19;
static const int32_t k_steps_clamp_pos = 22;
static const int32_t k_clamp_pos_first_cells = 361;
static const int32_t k_clamp_pos_ax0 = 6;
static const int32_t k_clamp_pos_ay0 = 6;

static const int32_t k_seed_clamp_neg = 49;
static const int32_t k_vx_clamp_neg = -10;
static const int32_t k_vy_clamp_neg = -10;
static const int32_t k_str_clamp_neg = 12;
static const int32_t k_steps_clamp_neg = 12;
static const int32_t k_clamp_neg_first_cells = 144;
static const int32_t k_clamp_neg_ax0 = -6;
static const int32_t k_clamp_neg_ay0 = 10;

static const int32_t k_range_writes = 51;
static const int32_t k_range_cells = 100;
static const int32_t k_range_calls = 104;
static const int32_t k_range_fail_k = 8;
static const int32_t k_range_fail_l = 7;

static const uint16_t k_fill_wall = 15;

static tr_rng_call_t g_calls[CALL_CAP];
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

static void check_u16(uint16_t got, uint16_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%u want=%u\n", name, (unsigned)got,
                (unsigned)want);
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

static uint16_t wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tid(w, x, y)];
}

static void paint(tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);
            w->tile_type[id] = (uint16_t)(10u + (uint16_t)x);
            w->wall_type[id] = wall;
            w->liquid[id].amount = (uint8_t)(20 + x);
            w->liquid[id].flags = (uint8_t)(3u | TR_LIQUID_SKIP);
            w->visibility[id] = (uint8_t)(TR_VIS_TILE_FULLBRIGHT
                                          | (uint8_t)(x & 3));
            w->state[id].frame_x = (int16_t)(x + 1);
            w->state[id].frame_y = (int16_t)(y + 2);
            w->state[id].bits = TR_STATE_ACTIVE | ((uint32_t)y << 3);
        }
    }
}

static int nonwall_kept(const tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);
            if (w->tile_type[id] != (uint16_t)(10u + (uint16_t)x))
                return 0;
            if (w->liquid[id].amount != (uint8_t)(20 + x))
                return 0;
            if (w->liquid[id].flags != (uint8_t)(3u | TR_LIQUID_SKIP))
                return 0;
            if (w->visibility[id]
                != (uint8_t)(TR_VIS_TILE_FULLBRIGHT | (uint8_t)(x & 3)))
                return 0;
            if (w->state[id].frame_x != (int16_t)(x + 1))
                return 0;
            if (w->state[id].frame_y != (int16_t)(y + 2))
                return 0;
            if (w->state[id].bits != (TR_STATE_ACTIVE | ((uint32_t)y << 3)))
                return 0;
        }
    }
    return 1;
}

static int32_t count_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->wall_type[tid(w, x, y)] == wall)
                n++;
        }
    }
    return n;
}

static void setup(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                  int32_t height, int32_t seed, int32_t id_x, int32_t id_y,
                  double surface)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = id_x;
    sim->identity.max_tiles_y = id_y;
    sim->identity.dedicated_server = 1;
    sim->main_world_surface = surface;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, g_calls, (size_t)CALL_CAP);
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

static const tr_rng_call_t *call_at(const tr_rng_stream_t *s, uint64_t i)
{
    if (s->calls == NULL || i >= s->call_count || i >= s->call_cap)
        return NULL;
    return &s->calls[i];
}

static void expect_range_call(const tr_rng_call_t *c, uint32_t site,
                              int32_t lo, int32_t hi, int32_t result,
                              const char *name)
{
    check(c != NULL, name);
    if (c == NULL)
        return;
    check_i32((int32_t)c->site, (int32_t)site, name);
    check_i32((int32_t)c->op, (int32_t)TR_RNG_OP_NEXT_RANGE, name);
    check_i32((int32_t)c->stream_id, (int32_t)TR_RNG_STREAM_GEN, name);
    check_i32(c->arg0, lo, name);
    check_i32(c->arg1, hi, name);
    check_i32(c->result_i32, result, name);
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint16_t *saved;

    check_i32(tr_worldgen_mud_wall_runner(NULL, 10, 10), TR_WG_ERR_INVAL,
              "null sim");

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_ERR_INVAL,
              "null world");

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    saved = w.wall_type;
    w.wall_type = NULL;
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_ERR_INVAL,
              "null wall_type");
    check_u64(sim.gen_rand.call_count, 0, "null wall draws none");
    w.wall_type = saved;
    tr_world_free(&w);

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    w.width = 0;
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_ERR_INVAL,
              "width 0");
    w.width = UNIT_W;
    tr_world_free(&w);

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, 0, UNIT_H, 10.0);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_ERR_INVAL,
              "identity max_x 0");
    check_u64(sim.gen_rand.call_count, 0, "identity 0 draws none");
    tr_world_free(&w);
}

static void test_order_and_surface(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rng_call_t *c;
    uint64_t i;
    int32_t n;
    uint64_t main_state;

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    paint(&w, k_fill_wall);
    main_state = tr_rng_state_digest(&sim.main_rand);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_OK, "pos rc");
    check(sim.gen_rand.overflow == 0, "pos overflow");
    check_u64(sim.main_rand.draw_count, 0, "main unused");
    check_u64(tr_rng_state_digest(&sim.main_rand), main_state, "main frozen");
    check_u64(sim.gen_rand.call_count, (uint64_t)k_pos_calls, "pos calls");
    check_u64(sim.gen_rand.draw_count, (uint64_t)k_pos_calls, "pos draws");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_pos, "init strength");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps_pos, "init steps");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_pos, "init vel x");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_pos, "init vel y");
    for (i = 0; i < 8; i++) {
        expect_range_call(call_at(&sim.gen_rand, 4 + i), SITE_MWR_CELL, -10, 11,
                          k_pos_cell0[i], "first cell rng");
    }
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_CELL), k_pos_cells,
              "pos cell count");
    c = call_at(&sim.gen_rand, (uint64_t)(4 + k_pos_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_X, -10, 11, k_pos_ax0, "first accel x");
    c = call_at(&sim.gen_rand, (uint64_t)(5 + k_pos_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_Y, -10, 11, k_pos_ay0, "first accel y");
    check_u16(wall_at(&w, 10, 10), k_fill_wall, "y==surface retain");
    check_u16(wall_at(&w, 10, 9), k_fill_wall, "y<surface retain");
    check_u16(wall_at(&w, 10, 11), 0, "y>surface clear");
    check_u16(wall_at(&w, 14, 11), 0, "positive x move clear");
    check_u16(wall_at(&w, 0, 0), k_fill_wall, "far retain");
    check_u16(wall_at(&w, 23, 23), k_fill_wall, "corner retain");
    check_i32(count_wall(&w, 0), k_pos_cleared_n, "pos unique clears");
    for (n = 0; n < k_pos_cleared_n; n++) {
        check_u16(wall_at(&w, k_pos_cleared[n][0], k_pos_cleared[n][1]), 0,
                  "pos cleared list");
    }
    check(nonwall_kept(&w), "wall-only mutation");
    tr_world_free(&w);
}

static void test_negative_move(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t n;

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_neg, UNIT_W, UNIT_H, -1.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_OK, "neg rc");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_neg, "neg strength");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps_neg, "neg steps");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_neg, "neg vel x");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_neg, "neg vel y");
    check_u64(sim.gen_rand.call_count, (uint64_t)k_neg_calls, "neg calls");
    for (n = 0; n < 4; n++) {
        check_u16(wall_at(&w, k_neg_outside[n][0], k_neg_outside[n][1]), 0,
                  "negative move clear");
    }
    check_u16(wall_at(&w, 23, 23), k_fill_wall, "neg far retain");
    check_u64(sim.main_rand.draw_count, 0, "neg main unused");
    tr_world_free(&w);
}

static void test_steps_and_shrink(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rng_call_t *c;
    uint64_t i;

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_steps8, UNIT_W, UNIT_H, 5.5);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 10, 10), TR_WG_OK, "steps8 rc");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps8, "reachable min steps 8");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_steps8, "steps8 strength");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_steps8, "steps8 vel x");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_steps8, "steps8 vel y");
    expect_range_call(call_at(&sim.gen_rand, 4), SITE_MWR_CELL, -10, 11,
                      k_steps8_cell0, "steps8 first cell");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_CELL), k_steps8_cells,
              "steps8 cells");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_ACCEL_X), k_steps8,
              "steps8 accel x count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_ACCEL_Y), k_steps8,
              "steps8 accel y count");
    check_u64(sim.gen_rand.call_count, (uint64_t)k_steps8_calls, "steps8 calls");
    for (i = 0; i < (uint64_t)k_steps8_first_cells; i++) {
        c = call_at(&sim.gen_rand, 4 + i);
        check(c != NULL && c->site == (uint32_t)SITE_MWR_CELL,
              "steps8 first-step cells");
    }
    expect_range_call(call_at(&sim.gen_rand, (uint64_t)(4 + k_steps8_first_cells)),
                      SITE_MWR_ACCEL_X, -10, 11, k_steps8_ax0, "steps8 ax0");
    expect_range_call(call_at(&sim.gen_rand, (uint64_t)(5 + k_steps8_first_cells)),
                      SITE_MWR_ACCEL_Y, -10, 11, k_steps8_ay0, "steps8 ay0");
    c = call_at(&sim.gen_rand, (uint64_t)(k_steps8_calls - 4));
    check(c != NULL && c->site == (uint32_t)SITE_MWR_CELL, "last step cell 0");
    c = call_at(&sim.gen_rand, (uint64_t)(k_steps8_calls - 3));
    check(c != NULL && c->site == (uint32_t)SITE_MWR_CELL, "last step cell 1");
    c = call_at(&sim.gen_rand, (uint64_t)(k_steps8_calls - 2));
    check(c != NULL && c->site == (uint32_t)SITE_MWR_ACCEL_X, "last accel x");
    c = call_at(&sim.gen_rand, (uint64_t)(k_steps8_calls - 1));
    check(c != NULL && c->site == (uint32_t)SITE_MWR_ACCEL_Y, "last accel y");
    check(k_steps8_last_cells == 2, "last-step box is 2 cells");
    check(k_steps8_cells < k_steps8_first_cells * k_steps8,
          "strength shrink fewer cells");
    check_u16(wall_at(&w, 10, 5), k_fill_wall, "steps8 y<=surface retain");
    check_u16(wall_at(&w, 10, 6), 0, "steps8 y>surface clear");
    check_u16(wall_at(&w, 4, 9), 0, "steps8 first-box edge clear");
    check_u16(wall_at(&w, 0, 0), k_fill_wall, "steps8 origin retain");
    tr_world_free(&w);

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_steps32, UNIT_W, UNIT_H, 8.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 16, 16), TR_WG_OK, "steps32 rc");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps32, "reachable max steps 32");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_steps32, "steps32 strength");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_steps32, "steps32 vel x");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_steps32, "steps32 vel y");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_ACCEL_X), k_steps32,
              "steps32 accel x count");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_CELL), k_steps32_cells,
              "steps32 cells");
    check_u64(sim.gen_rand.call_count, (uint64_t)k_steps32_calls, "steps32 calls");
    check_u16(wall_at(&w, 23, 16), 0, "steps32 high x clamp write");
    check_u16(wall_at(&w, 0, 0), k_fill_wall, "steps32 origin retain");
    tr_world_free(&w);
}

static void test_velocity_clamps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    const tr_rng_call_t *c;

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_clamp_pos, UNIT_W, UNIT_H, 6.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 12, 12), TR_WG_OK,
              "clamp pos rc");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_clamp_pos, "clamp pos strength");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps_clamp_pos, "clamp pos steps");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_clamp_pos, "clamp pos vx=10");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_clamp_pos, "clamp pos vy=7");
    c = call_at(&sim.gen_rand, (uint64_t)(4 + k_clamp_pos_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_X, -10, 11, k_clamp_pos_ax0,
                      "clamp pos ax=6 exceeds +1");
    c = call_at(&sim.gen_rand, (uint64_t)(5 + k_clamp_pos_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_Y, -10, 11, k_clamp_pos_ay0,
                      "clamp pos ay");
    check_u16(wall_at(&w, 22, 23), 0, "clamp pos far +x write");
    check_u16(wall_at(&w, 0, 0), k_fill_wall, "clamp pos origin retain");
    tr_world_free(&w);

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_clamp_neg, UNIT_W, UNIT_H, 6.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 12, 12), TR_WG_OK,
              "clamp neg rc");
    expect_range_call(call_at(&sim.gen_rand, 2), SITE_MWR_VEL_X, -10, 11,
                      k_vx_clamp_neg, "clamp neg vx=-10");
    expect_range_call(call_at(&sim.gen_rand, 3), SITE_MWR_VEL_Y, -10, 11,
                      k_vy_clamp_neg, "clamp neg vy=-10");
    expect_range_call(call_at(&sim.gen_rand, 0), SITE_MWR_STRENGTH, 8, 21,
                      k_str_clamp_neg, "clamp neg strength");
    expect_range_call(call_at(&sim.gen_rand, 1), SITE_MWR_STEPS, 8, 33,
                      k_steps_clamp_neg, "clamp neg steps");
    c = call_at(&sim.gen_rand, (uint64_t)(4 + k_clamp_neg_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_X, -10, 11, k_clamp_neg_ax0,
                      "clamp neg ax=-6 exceeds -1");
    c = call_at(&sim.gen_rand, (uint64_t)(5 + k_clamp_neg_first_cells));
    expect_range_call(c, SITE_MWR_ACCEL_Y, -10, 11, k_clamp_neg_ay0,
                      "clamp neg ay");
    check_u16(wall_at(&w, 2, 7), 0, "clamp neg far -x write");
    check_u16(wall_at(&w, 23, 23), k_fill_wall, "clamp neg far retain");
    tr_world_free(&w);
}

static void test_edges(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, -1.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 0, 0), TR_WG_OK, "edge 0,0 rc");
    check_u16(wall_at(&w, 0, 0), 0, "edge 0,0 cleared");
    check_u16(wall_at(&w, 0, 3), 0, "edge y=3 cleared");
    check_u16(wall_at(&w, 3, 1), 0, "edge x=3 cleared");
    check_u16(wall_at(&w, 10, 10), k_fill_wall, "edge 0,0 far retain");
    check_u16(wall_at(&w, 23, 23), k_fill_wall, "edge 0,0 hi retain");
    tr_world_free(&w);

    setup(&sim, &w, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 23, 23), TR_WG_OK,
              "edge 23,23 rc");
    check_u16(wall_at(&w, 23, 23), 0, "edge 23,23 cleared");
    check_u16(wall_at(&w, 23, 19), 0, "edge high y cleared");
    check_u16(wall_at(&w, 0, 0), k_fill_wall, "edge hi origin retain");
    check_u16(wall_at(&w, 10, 10), k_fill_wall, "edge hi mid retain");
    tr_world_free(&w);
}

static void test_prior_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint64_t calls_at_err;

    setup(&sim, &w, 8, UNIT_H, k_seed_steps8, 100, UNIT_H, 5.5);
    paint(&w, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&sim, 6, 10), TR_WG_ERR_RANGE,
              "range after writes");
    calls_at_err = sim.gen_rand.call_count;
    check_u64(calls_at_err, (uint64_t)k_range_calls, "range preserves rng");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_CELL), k_range_cells,
              "range cell draws include failing cell");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MWR_ACCEL_X), 0,
              "range before first accel");
    check_i32(count_wall(&w, 0), k_range_writes, "prior wall writes");
    check_u16(wall_at(&w, 0, 10), 0, "range prior (0,10)");
    check_u16(wall_at(&w, 7, 15), 0, "range prior (7,15)");
    check_u16(wall_at(&w, 7, 6), 0, "range prior (7,6)");
    check_u16(wall_at(&w, 7, 23), k_fill_wall, "range y=23 retain");
    check(k_range_fail_k == 8 && k_range_fail_l == 7, "fail coord literals");
    check_u64(sim.main_rand.draw_count, 0, "range main unused");
    tr_world_free(&w);
}

static void test_repeat_and_alloc(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    int32_t x;
    int32_t y;
    uint8_t rec_a[TR_TILE_RECORD_BYTES];
    uint8_t rec_b[TR_TILE_RECORD_BYTES];

    setup(&a, &wa, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    setup(&b, &wb, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    paint(&wa, k_fill_wall);
    paint(&wb, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&a, 10, 10), TR_WG_OK, "repeat a");
    check_i32(tr_worldgen_mud_wall_runner(&b, 10, 10), TR_WG_OK, "repeat b");
    check_u64(tr_rng_state_digest(&a.gen_rand),
              tr_rng_state_digest(&b.gen_rand), "repeat gen state");
    check_u64(a.gen_rand.digest, b.gen_rand.digest, "repeat transcript");
    check_u64(a.gen_rand.call_count, b.gen_rand.call_count, "repeat calls");
    for (x = 0; x < UNIT_W; x++) {
        for (y = 0; y < UNIT_H; y++) {
            tr_tile_encode(&wa, tid(&wa, x, y), rec_a);
            tr_tile_encode(&wb, tid(&wb, x, y), rec_b);
            check(memcmp(rec_a, rec_b, (size_t)TR_TILE_RECORD_BYTES) == 0,
                  "repeat tiles");
        }
    }
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup(&a, &wa, UNIT_W, UNIT_H, k_seed_pos, UNIT_W, UNIT_H, 10.0);
    paint(&wa, k_fill_wall);
    check_i32(tr_worldgen_mud_wall_runner(&a, 10, 10), TR_WG_OK,
              "allocator freedom run");
    check_u64(a.gen_rand.call_count, (uint64_t)k_pos_calls, "alloc-free calls");
    tr_world_free(&wa);
}

int main(void)
{
    test_inval();
    test_order_and_surface();
    test_negative_move();
    test_steps_and_shrink();
    test_velocity_clamps();
    test_edges();
    test_prior_range();
    test_repeat_and_alloc();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL mud_wall_runner fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS mud_wall_runner focused\n");
    return 0;
}
