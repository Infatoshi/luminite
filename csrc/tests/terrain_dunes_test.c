#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/unified_random.h"
#include "terraria/world.h"
#include "terraria/worldgen_dunes.h"
#include "terraria/worldgen_passes.h"
#include "terraria/worldgen_terrain.h"

static void seed_stream(tr_rng_stream_t *s, int32_t seed)
{
    tr_rng_stream_init(s, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(s, seed);
}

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

static void check_u32(uint32_t got, uint32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%u want=%u\n", name, (unsigned)got, (unsigned)want);
        g_fails++;
    }
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint32_t tile_slope(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT;
}

static int tile_half(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static void set_solid(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    tr_tile_reset_to_type(w, tr_tile_id(w, x, y), type);
}

static void test_world_gen_range(void)
{
    check_i32(tr_dunes_scale_value(1, TR_WG_SCALE_NONE, 6400, 1800), 1, "scale none");
    check_i32(tr_dunes_scale_value(1, TR_WG_SCALE_WORLD_WIDTH, 4200, 1200), 1,
              "width 4200 v1");
    check_i32(tr_dunes_scale_value(2, TR_WG_SCALE_WORLD_WIDTH, 4200, 1200), 2,
              "width 4200 v2");
    check_i32(tr_dunes_scale_value(1, TR_WG_SCALE_WORLD_WIDTH, 6400, 1800), 1,
              "width 6400 v1");
    check_i32(tr_dunes_scale_value(2, TR_WG_SCALE_WORLD_WIDTH, 6400, 1800), 3,
              "width 6400 v2");
    check_i32(tr_dunes_scale_value(1, TR_WG_SCALE_WORLD_WIDTH, 8400, 2400), 2,
              "width 8400 v1");
    check_i32(tr_dunes_scale_value(2, TR_WG_SCALE_WORLD_WIDTH, 8400, 2400), 4,
              "width 8400 v2");
    check_i32(tr_dunes_scale_value(4, TR_WG_SCALE_WORLD_AREA, 4200, 1200), 4,
              "area small v4");
    check_i32(tr_dunes_scale_value(4, TR_WG_SCALE_WORLD_AREA, 6400, 1800), 9,
              "area medium v4");
}

static void test_lerp_to_point(void)
{
    tr_point_i32_t p = tr_dunes_vector2d_lerp_to_point(0.0, 0.0, 10.0, 5.0, 0.5);
    check_i32(p.x, 5, "lerp mid x");
    check_i32(p.y, 2, "lerp mid y trunc toward 0");
    p = tr_dunes_vector2d_lerp_to_point(0.0, 0.0, 10.0, 5.0, 0.0);
    check_i32(p.x, 0, "lerp t0 x");
    check_i32(p.y, 0, "lerp t0 y");
    p = tr_dunes_vector2d_lerp_to_point(0.0, 0.0, 10.0, 5.0, 1.0);
    check_i32(p.x, 10, "lerp t1 x");
    check_i32(p.y, 5, "lerp t1 y");
    p = tr_dunes_vector2d_lerp_to_point(-2.9, 2.9, -2.9, 2.9, 0.25);
    check_i32(p.x, -2, "lerp neg trunc x");
    check_i32(p.y, 2, "lerp pos trunc y");
    p = tr_dunes_vector2d_lerp_to_point(1.0, 1.0, 2.0, 2.0, 0.999999999999);
    check_i32(p.x, 1, "lerp just below 2 x");
    check_i32(p.y, 1, "lerp just below 2 y");
}

static void test_fill_and_retarget_column(void)
{
    tr_world_t w;
    int32_t y;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 4, 12) == 0, "alloc fill world");
    tr_terrain_fill_column(&w, 1, 3.7, 6.2);
    for (y = 0; y < 3; y++) {
        check(!tile_active(&w, 1, y), "air below surface exclusive");
        check_i32(w.state[tr_tile_id(&w, 1, y)].frame_x, -1, "air frame x");
    }
    /* y=3 is in both loops: deactivated, then filled as dirt. */
    check(tile_active(&w, 1, 3), "overlap y is dirt");
    check_i32((int32_t)w.tile_type[tr_tile_id(&w, 1, 3)], TR_TILE_DIRT, "overlap dirt");
    check(tile_active(&w, 1, 6), "y 6 dirt because 6 < 6.2");
    check_i32((int32_t)w.tile_type[tr_tile_id(&w, 1, 6)], TR_TILE_DIRT, "y6 dirt");
    check(tile_active(&w, 1, 7), "y 7 stone");
    check_i32((int32_t)w.tile_type[tr_tile_id(&w, 1, 7)], TR_TILE_STONE, "y7 stone");
    check_i32(w.state[tr_tile_id(&w, 1, 7)].frame_y, -1, "stone frame y");
    check(!tile_active(&w, 0, 5), "other columns stay empty");

    tr_terrain_retarget_column(&w, 1, 5.0);
    check(!tile_active(&w, 1, 4), "retarget air above 5");
    check(tile_active(&w, 1, 5), "retarget dirt at 5");
    check_i32((int32_t)w.tile_type[tr_tile_id(&w, 1, 5)], TR_TILE_DIRT, "retarget dirt type");
    check_i32((int32_t)w.tile_type[tr_tile_id(&w, 1, 7)], TR_TILE_STONE, "stone kept");
    tr_world_free(&w);
}

static void test_surface_offset_draws(void)
{
    tr_rng_stream_t a;
    tr_unified_random_t b;
    double got;
    double n;
    seed_stream(&a, 12345);
    tr_urand_init(&b, 12345);
    n = 0.0;
    while (tr_urand_next_range(&b, 0, 7) == 0) {
        n += (double)tr_urand_next_range(&b, -1, 2);
    }
    got = tr_terrain_surface_offset(&a, TR_TERRAIN_PLATEAU, 0);
    check(got == n, "plateau offset matches draw sequence");

    seed_stream(&a, 99);
    tr_urand_init(&b, 99);
    got = tr_terrain_surface_offset(&a, TR_TERRAIN_MOUNTAIN, TR_WG_FLAG_DRUNK);
    n = 0.0;
    if (tr_urand_next_max(&b, 2) == 0) {
        while (tr_urand_next_range(&b, 0, 3) != 0) {
            n -= 1.0;
        }
        while (tr_urand_next_range(&b, 0, 6) == 0) {
            n += 1.0;
        }
    } else {
        while (tr_urand_next_range(&b, 0, 2) == 0) {
            n -= 1.0;
        }
        while (tr_urand_next_range(&b, 0, 6) == 0) {
            n += 1.0;
        }
    }
    check(got == n, "drunk mountain offset matches flagged draw sequence");
}

static void test_surface_map(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    tr_dunes_surface_map_t map;
    int32_t x;
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    check(tr_world_alloc(&w, 40, 80) == 0, "alloc surface world");
    for (x = 0; x < 40; x++) {
        int32_t y;
        for (y = 50; y < 80; y++) {
            set_solid(&w, x, y, (uint16_t)TR_TILE_DIRT);
        }
    }
    set_solid(&w, 5, 50, (uint16_t)TR_TILE_CLOUDS);
    ctx.world = &w;
    ctx.main_world_surface = 70.0;
    check(tr_dunes_surface_map_from_area(&map, &ctx, 4, 8) == 0, "surface map");
    check_i32(map.x, 4, "surface map x");
    check_i32(map.width, 8, "surface map width");
    check_i32((int32_t)tr_dunes_surface_at(&map, 4), 50, "col 4 surface");
    check_i32((int32_t)tr_dunes_surface_at(&map, 5), 51, "cloud tile is not surface");
    check_i32((int32_t)tr_dunes_surface_at(&map, 6), 50, "col 6 surface");
    tr_world_free(&w);
}

static void test_smooth_slope_cases(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    check(tr_world_alloc(&w, 5, 5) == 0, "alloc slope world");
    ctx.world = &w;

    set_solid(&w, 2, 2, (uint16_t)TR_TILE_SAND);
    set_solid(&w, 2, 3, (uint16_t)TR_TILE_SAND);
    tr_dunes_smooth_slope(&ctx, 2, 2, 0);
    check(tile_half(&w, 2, 2), "case 4 half brick");
    check_u32(tile_slope(&w, 2, 2), 0, "case 4 slope 0");

    tr_world_clear(&w);
    set_solid(&w, 2, 2, (uint16_t)TR_TILE_SAND);
    set_solid(&w, 2, 3, (uint16_t)TR_TILE_SAND);
    set_solid(&w, 3, 2, (uint16_t)TR_TILE_SAND);
    tr_dunes_smooth_slope(&ctx, 2, 2, 0);
    check(!tile_half(&w, 2, 2), "case 5 not half");
    check_u32(tile_slope(&w, 2, 2), 2, "case 5 slope 2");
    tr_world_free(&w);
}

static void test_place_curved_line(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    tr_dunes_surface_map_t map;
    tr_point_i32_t start;
    tr_point_i32_t end;
    tr_point_i32_t anchor;
    tr_rect_i32_t area;
    int32_t sand = 0;
    int32_t x;
    int32_t y;
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    memset(&map, 0, sizeof(map));
    check(tr_world_alloc(&w, 60, 80) == 0, "alloc curve world");
    for (x = 0; x < 60; x++) {
        for (y = 40; y < 80; y++) {
            set_solid(&w, x, y, (uint16_t)TR_TILE_DIRT);
        }
    }
    ctx.world = &w;
    ctx.main_world_surface = 50.0;
    check(tr_dunes_surface_map_from_area(&map, &ctx, 5, 50) == 0, "curve surface");
    start.x = 20;
    start.y = 40;
    end.x = 40;
    end.y = 40;
    anchor.x = 0;
    anchor.y = -8;
    area.x = 15;
    area.y = 20;
    area.width = 30;
    area.height = 40;
    tr_dunes_place_curved_line(&ctx, start, end, anchor, &map, area);
    for (x = 0; x < 60; x++) {
        for (y = 0; y < 80; y++) {
            if (w.tile_type[tr_tile_id(&w, x, y)] == (uint16_t)TR_TILE_SAND
                && tile_active(&w, x, y)) {
                sand++;
            }
        }
    }
    check(sand > 0, "curved line writes sand");
    check(w.tile_type[tr_tile_id(&w, 30, 40)] == (uint16_t)TR_TILE_SAND
          || w.tile_type[tr_tile_id(&w, 20, 40)] == (uint16_t)TR_TILE_SAND,
          "sand lands on the curve");
    tr_world_free(&w);
}

typedef struct {
    tr_rect_i32_t rects[8];
    int32_t count;
} structure_log_t;

static void log_add_structure(tr_structure_sink_t *sink, tr_rect_i32_t area, int32_t padding)
{
    structure_log_t *log = (structure_log_t *)sink->user;
    area.x -= padding;
    area.y -= padding;
    area.width += padding * 2;
    area.height += padding * 2;
    if (log->count < 8) {
        log->rects[log->count++] = area;
    }
}

static void fill_flat_surface(tr_world_t *w, int32_t surface_y)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (y < surface_y) {
                w->state[tr_tile_id(w, x, y)].bits &= ~TR_STATE_ACTIVE;
                w->state[tr_tile_id(w, x, y)].frame_x = -1;
                w->state[tr_tile_id(w, x, y)].frame_y = -1;
            } else {
                tr_tile_reset_to_type(w, tr_tile_id(w, x, y),
                                      (y < surface_y + 20) ? (uint16_t)TR_TILE_DIRT
                                                           : (uint16_t)TR_TILE_STONE);
                w->state[tr_tile_id(w, x, y)].frame_x = -1;
                w->state[tr_tile_id(w, x, y)].frame_y = -1;
            }
        }
    }
}

static void test_dunes_biome_place(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    tr_rng_stream_t rng;
    structure_log_t log;
    tr_structure_sink_t sink;
    tr_point_i32_t origin;
    int32_t sand = 0;
    int32_t x;
    int32_t y;
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    memset(&log, 0, sizeof(log));
    check(tr_world_alloc(&w, 400, 120) == 0, "alloc dunes world");
    fill_flat_surface(&w, 50);
    seed_stream(&rng, 12345);
    tr_wg_pass_ctx_set_vanilla_pilot_config(&ctx);
    ctx.world = &w;
    ctx.gen_rand = &rng;
    ctx.main_world_surface = 75.0;
    sink.add_structure = log_add_structure;
    sink.user = &log;
    ctx.structures = &sink;
    origin.x = 200;
    origin.y = 50;
    check(tr_dunes_biome_place(&ctx, origin) == 0, "place dunes biome");
    for (x = 0; x < w.width; x++) {
        for (y = 0; y < w.height; y++) {
            if (w.tile_type[tr_tile_id(&w, x, y)] == (uint16_t)TR_TILE_SAND
                && tile_active(&w, x, y)) {
                sand++;
            }
        }
    }
    check(sand > 100, "dune place writes many sand tiles");
    check_i32(log.count, 2, "two AddStructure calls");
    check(log.rects[0].width >= 150 + 40, "first dune inflated by 20");
    check(log.rects[1].width >= 150 + 40, "second dune inflated by 20");
    tr_world_free(&w);
}

static int worlds_equal(const tr_world_t *a, const tr_world_t *b)
{
    int32_t x;
    int32_t y;
    if (a->width != b->width || a->height != b->height) {
        return 0;
    }
    for (x = 0; x < a->width; x++) {
        for (y = 0; y < a->height; y++) {
            uint8_t ra[TR_TILE_RECORD_BYTES];
            uint8_t rb[TR_TILE_RECORD_BYTES];
            tr_tile_encode(a, tr_tile_id(a, x, y), ra);
            tr_tile_encode(b, tr_tile_id(b, x, y), rb);
            if (memcmp(ra, rb, (size_t)TR_TILE_RECORD_BYTES) != 0) {
                return 0;
            }
        }
    }
    return 1;
}

static void test_terrain_pass_deterministic(void)
{
    tr_world_t a;
    tr_world_t b;
    tr_wg_pass_ctx_t ca;
    tr_wg_pass_ctx_t cb;
    tr_rng_stream_t ra;
    tr_rng_stream_t rb;
    int32_t x;
    int32_t dirt = 0;
    int32_t stone = 0;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    memset(&ca, 0, sizeof(ca));
    memset(&cb, 0, sizeof(cb));
    check(tr_world_alloc(&a, 220, 80) == 0, "alloc terrain a");
    check(tr_world_alloc(&b, 220, 80) == 0, "alloc terrain b");
    seed_stream(&ra, 12345);
    seed_stream(&rb, 12345);
    tr_wg_pass_ctx_set_vanilla_pilot_config(&ca);
    tr_wg_pass_ctx_set_vanilla_pilot_config(&cb);
    ca.world = &a;
    cb.world = &b;
    ca.gen_rand = &ra;
    cb.gen_rand = &rb;
    ca.left_beach_end = 30;
    cb.left_beach_end = 30;
    ca.right_beach_start = 190;
    cb.right_beach_start = 190;
    check(tr_worldgen_terrain(&ca) == 0, "terrain a");
    check(tr_worldgen_terrain(&cb) == 0, "terrain b");
    check(worlds_equal(&a, &b), "same seed same beaches same tiles");
    check(ca.main_world_surface == cb.main_world_surface, "main surface match");
    check(ca.gen_world_surface == cb.gen_world_surface, "last-column surface match");
    check(ca.water_line == cb.water_line && ca.lava_line == cb.lava_line, "lines match");
    check(ca.main_world_surface != ca.gen_world_surface
          || ca.main_rock_layer != ca.gen_rock_layer,
          "Main vs GenVars split is observable or last column equals quantized");
    for (x = 0; x < a.width; x++) {
        int32_t y;
        int seen_solid = 0;
        for (y = 0; y < a.height; y++) {
            size_t id = tr_tile_id(&a, x, y);
            if (tile_active(&a, x, y)) {
                seen_solid = 1;
                if (a.tile_type[id] == (uint16_t)TR_TILE_DIRT) {
                    dirt++;
                } else if (a.tile_type[id] == (uint16_t)TR_TILE_STONE) {
                    stone++;
                }
                check_i32(a.state[id].frame_x, -1, "filled frame x");
            } else {
                check(!seen_solid, "air does not sit under solid");
                check_i32(a.state[id].frame_x, -1, "air frame x");
            }
        }
        check(seen_solid, "each column has solid tiles");
    }
    check(dirt > 0 && stone > 0, "terrain writes dirt and stone");
    tr_world_free(&a);
    tr_world_free(&b);
}

static void test_dunes_pass_pyramids(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    tr_rng_stream_t rng;
    int32_t pyr_x[16];
    int32_t pyr_y[16];
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    check(tr_world_alloc(&w, 800, 120) == 0, "alloc dunes pass world");
    fill_flat_surface(&w, 50);
    seed_stream(&rng, 7);
    tr_wg_pass_ctx_set_vanilla_pilot_config(&ctx);
    ctx.world = &w;
    ctx.gen_rand = &rng;
    ctx.main_world_surface = 75.0;
    ctx.jungle_origin_x = 80;
    ctx.snow_origin_left = 700;
    ctx.snow_origin_right = 790;
    ctx.pyr_x = pyr_x;
    ctx.pyr_y = pyr_y;
    ctx.pyr_capacity = 16;
    ctx.num_pyr = 0;
    check(tr_worldgen_dunes(&ctx) == 0, "dunes pass");
    check(ctx.num_pyr >= 0, "pyramid count non-negative");
    if (ctx.num_pyr > 0) {
        check(pyr_x[0] >= 0 && pyr_x[0] < 800, "pyramid x in world");
        check(pyr_y[0] >= 20, "pyramid y is surface+20");
    }
    tr_world_free(&w);
}

static void test_random_world_point(void)
{
    tr_rng_stream_t rng;
    tr_point_i32_t p;
    seed_stream(&rng, 1);
    p = tr_dunes_random_world_point(&rng, 4200, 1200, 0, 500, 0, 500);
    check(p.x >= 500 && p.x < 3700, "point x in padded range");
    check(p.y >= 0 && p.y < 1200, "point y in world");
}

static void test_remix_consumes_extra_rock_draw(void)
{
    tr_world_t w;
    tr_wg_pass_ctx_t ctx;
    tr_rng_stream_t rng;
    memset(&w, 0, sizeof(w));
    memset(&ctx, 0, sizeof(ctx));
    check(tr_world_alloc(&w, 80, 40) == 0, "alloc remix world");
    seed_stream(&rng, 42);
    tr_wg_pass_ctx_set_vanilla_pilot_config(&ctx);
    ctx.world = &w;
    ctx.gen_rand = &rng;
    ctx.flags = TR_WG_FLAG_REMIX;
    ctx.left_beach_end = 10;
    ctx.right_beach_start = 70;
    check(tr_worldgen_terrain(&ctx) == 0, "remix terrain");
    check_i32(ctx.lava_line,
              tr_f64_to_i32(ctx.main_world_surface * 4.0 + ctx.gen_rock_layer) / 5,
              "remix lava uses last-column rock");
    tr_world_free(&w);
}

int main(void)
{
    test_world_gen_range();
    test_lerp_to_point();
    test_fill_and_retarget_column();
    test_surface_offset_draws();
    test_surface_map();
    test_smooth_slope_cases();
    test_place_curved_line();
    test_dunes_biome_place();
    test_terrain_pass_deterministic();
    test_dunes_pass_pyramids();
    test_random_world_point();
    test_remix_consumes_extra_rock_draw();
    if (g_fails) {
        fprintf(stderr, "%d failures\n", g_fails);
        return 1;
    }
    return 0;
}
