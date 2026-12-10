#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int cond, const char *name)
{
    if (!cond) {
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

static void check_f32(float got, float want, const char *name)
{
    uint32_t a;
    uint32_t b;

    memcpy(&a, &got, 4);
    memcpy(&b, &want, 4);
    if (a != b) {
        fprintf(stderr, "FAIL %s got=%g want=%g\n", name, (double)got, (double)want);
        g_fails++;
    }
}

static void fill_solid(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
}

static void test_tables(void)
{
    check_i32(tr_collision_tbl_platform(19), 1, "platform 19");
    check_i32(tr_collision_tbl_platform(0), 0, "dirt not platform");
    check_i32(tr_collision_tbl_platform(693), 0, "platform oob");
    check_i32(tr_collision_tbl_pressure_plate(135), -2, "plate 135");
    check_i32(tr_collision_tbl_pressure_plate(442), -4, "plate 442");
    check_i32(tr_collision_tbl_pressure_plate(428), -3, "plate 428");
    check_i32(tr_collision_tbl_pressure_plate(0), -1, "dirt not plate");
    check_i32(tr_collision_tbl_pressure_plate(-1), -1, "plate oob");
    check_i32(tr_worldgen_tbl_solid(0), 1, "dirt solid");
    check_i32(tr_worldgen_tbl_solid_top(19), 1, "platform solid top");
}

static void test_solid_and_tile(void)
{
    tr_world_t w;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t outv;
    int hit;

    check(tr_world_alloc(&w, 8, 8) == 0, "alloc");
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &w;
    ctx.max_tiles_x = 8;
    ctx.max_tiles_y = 8;
    fill_solid(&w, 2, 3, 0);
    pos.x = 32.0f;
    pos.y = 48.0f;
    hit = tr_collision_solid_collision(&ctx, pos, 16, 16);
    check_i32(hit, 1, "solid overlap");
    pos.x = 0.0f;
    pos.y = 0.0f;
    hit = tr_collision_solid_collision(&ctx, pos, 8, 8);
    check_i32(hit, 0, "solid empty");
    pos.x = 32.0f;
    pos.y = 32.0f;
    vel.x = 0.0f;
    vel.y = 8.0f;
    outv = tr_collision_tile_collision(&ctx, pos, vel, 16, 16, 0, 0, 1);
    check_f32(outv.x, 0.0f, "tile vx");
    check(ctx.down != 0, "tile down");
    check_i32(tr_collision_wet_collision(&ctx, pos, 16, 16), 0, "dry");
    check_i32(tr_collision_lava_collision(&ctx, pos, 16, 16), 0, "no lava");
    tr_world_free(&w);
}

static void test_wet_lava(void)
{
    tr_world_t w;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    size_t id;

    check(tr_world_alloc(&w, 8, 8) == 0, "alloc wet");
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &w;
    ctx.max_tiles_x = 8;
    ctx.max_tiles_y = 8;
    id = tr_tile_id(&w, 2, 2);
    w.liquid[id].amount = 255;
    w.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    pos.x = 32.0f;
    pos.y = 32.0f;
    check_i32(tr_collision_lava_collision(&ctx, pos, 16, 16), 1, "lava hit");
    check_i32(tr_collision_wet_collision(&ctx, pos, 16, 16), 1, "wet lava");
    check_i32(ctx.honey, 0, "lava not honey");
    w.liquid[id].flags = 2;
    check_i32(tr_collision_wet_collision(&ctx, pos, 16, 16), 1, "wet honey");
    check_i32(ctx.honey, 1, "honey flag");
    tr_world_free(&w);
}

static void test_clear_spot(void)
{
    tr_world_t w;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;

    check(tr_world_alloc(&w, 8, 8) == 0, "alloc clear");
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &w;
    ctx.max_tiles_x = 8;
    ctx.max_tiles_y = 8;
    pos.x = 16.0f;
    pos.y = 16.0f;
    check_i32(tr_collision_is_clear_spot_test(&ctx, pos, 1.0f, 8, 8, 0, 0, 1, 1, 0),
              1, "empty cardinals");
    tr_world_free(&w);
}

static void test_no_slope(void)
{
    tr_world_t w;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    tr_vec2_t vel;
    tr_vec2_t outv;
    size_t id;

    check(tr_world_alloc(&w, 8, 8) == 0, "alloc noslope");
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &w;
    ctx.max_tiles_x = 8;
    ctx.max_tiles_y = 8;
    fill_solid(&w, 2, 3, 0);
    pos.x = 32.0f;
    pos.y = 32.0f;
    vel.x = 0.0f;
    vel.y = 8.0f;
    outv = tr_collision_no_slope_collision(&ctx, pos, vel, 16, 16, 1, 1);
    check_f32(outv.x, 0.0f, "noslope vx");
    check_f32(outv.y, 0.0f, "noslope vy floor");
    check(ctx.down != 0, "noslope down");
    id = tr_tile_id(&w, 2, 3);
    w.state[id].bits |= TR_STATE_ACTUATED;
    outv = tr_collision_no_slope_collision(&ctx, pos, vel, 16, 16, 1, 1);
    check_f32(outv.y, 0.0f, "noslope actuated still collides");
    tr_world_free(&w);
}

int main(void)
{
    test_tables();
    test_solid_and_tile();
    test_wet_lava();
    test_clear_spot();
    test_no_slope();
    if (g_fails) {
        fprintf(stderr, "FAIL collision_tile_test %d\n", g_fails);
        return 1;
    }
    printf("PASS collision_tile_test\n");
    return 0;
}
