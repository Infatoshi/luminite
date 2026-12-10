#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert.h"
#include "terraria/worldgen_desert_work.h"
#include "terraria/worldgen_sim.h"

enum {
    SITE_DD_BLOCK_ROWS = 2010,
    SITE_DD_ORIGIN_Y = 2011,
    SITE_SM_JITTER_A = 2012,
    SITE_SM_JITTER_B = 2013,
    SEED = 12345
};

#ifndef TR_STATE_HALF_BLOCK
#define TR_STATE_HALF_BLOCK UINT32_C(0x01000000)
#define TR_STATE_SLOPE_SHIFT 25
#define TR_STATE_SLOPE_MASK  UINT32_C(0x0e000000)
#endif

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

static void check_f64(double got, double want, const char *name)
{
    if (memcmp(&got, &want, sizeof(double)) != 0) {
        fprintf(stderr, "FAIL %s got=%a want=%a\n", name, got, want);
        g_fails++;
    }
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void place_type(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits |= TR_STATE_ACTIVE;
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int32_t slope_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (int32_t)((w->state[tid(w, x, y)].bits & TR_STATE_SLOPE_MASK)
                     >> TR_STATE_SLOPE_SHIFT);
}

static int half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t i32_min(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int32_t i32_max(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

static int32_t clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static double clamp_f64(double value, double min_v, double max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t w, int32_t h)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = w;
    id.max_tiles_y = h;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, w, h) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    sim->generating_world = 1;
    sim->gen = 1;
    sim->no_tile_actions = 1;
    sim->main_world_surface = 400.0;
    sim->skip_desert_tile_check = 0;
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    tr_worldgen_sim_free(sim);
}

static void fill_ground(tr_world_t *w, int32_t y0, uint16_t type)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = y0; y < w->height; y++)
            place_type(w, x, y, type);
    }
}

static int scan_tokens(const char *path)
{
    FILE *f;
    char *text;
    char *code;
    long n;
    size_t i;
    size_t code_n = 0;
    int state = 0;
    char quote = 0;
    int escape = 0;

    f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 1;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    text = (char *)malloc((size_t)n + 1u);
    code = (char *)malloc((size_t)n + 1u);
    if (text == NULL || code == NULL) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    fclose(f);
    text[n] = 0;
    for (i = 0; i < (size_t)n; i++) {
        char ch = text[i];
        char nxt = (i + 1 < (size_t)n) ? text[i + 1] : 0;
        if (state == 0) {
            if (ch == '/' && nxt == '/') {
                state = 1;
                i++;
                continue;
            }
            if (ch == '/' && nxt == '*') {
                state = 2;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                state = 3;
                quote = ch;
                continue;
            }
            code[code_n++] = ch;
            continue;
        }
        if (state == 1) {
            if (ch == '\n')
                state = 0;
            continue;
        }
        if (state == 2) {
            if (ch == '*' && nxt == '/') {
                state = 0;
                i++;
            }
            continue;
        }
        if (escape) {
            escape = 0;
            continue;
        }
        if (ch == '\\') {
            escape = 1;
            continue;
        }
        if (ch == quote)
            state = 0;
    }
    code[code_n] = 0;
    free(text);
    if (strstr(code, "stdlib.h") != NULL
        || strstr(code, "malloc") != NULL
        || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL
        || strstr(code, "free") != NULL) {
        fprintf(stderr, "FAIL allocator token in %s\n", path);
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static void test_closed_callgraph(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_desert.h") == 0,
          "header allocator-free");
    check(scan_tokens("hellstone/src/worldgen/desert_description.c") == 0,
          "description allocator-free");
    check(scan_tokens("hellstone/src/worldgen/desert_surface_map.c") == 0,
          "surface allocator-free");
    check(scan_tokens("hellstone/src/worldgen/desert_sand_mound.c") == 0,
          "mound allocator-free");
}

static void test_from_area_cloud_and_loops(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_desert_surface_map_t map;
    int16_t h = 0;
    int32_t scan;
    int32_t x;

    check(setup(&sim, &w, 80, 120) == 0, "fromarea setup");
    scan = w.height / 2;
    fill_ground(&w, 60, 0);
    /* Clouds reset the first-hit flag. */
    place_type(&w, 10, 55, (uint16_t)TR_DESERT_TILE_CLOUDS);
    place_type(&w, 11, 55, (uint16_t)TR_DESERT_TILE_RAIN_CLOUD);
    place_type(&w, 12, 55, (uint16_t)TR_DESERT_TILE_SNOW_CLOUD);
    place_type(&w, 13, 55, 0);
    place_type(&w, 13, 57, (uint16_t)TR_DESERT_TILE_CLOUDS);
    {
        int32_t y;

        for (y = 60; y < 70; y++)
            w.state[tid(&w, 13, y)].bits &= ~TR_STATE_ACTIVE;
    }
    place_type(&w, 13, 70, 1);
    /* Half-open scan includes 50+scan-1. Inactive clouds do not reset. */
    {
        int32_t y;

        for (y = 50; y < 50 + scan; y++)
            w.state[tid(&w, 14, y)].bits &= ~TR_STATE_ACTIVE;
        place_type(&w, 14, 50 + scan - 1, 1);
        w.tile_type[tid(&w, 14, 55)] = (uint16_t)TR_DESERT_TILE_CLOUDS;
    }

    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 10, 5, &map),
              TR_WG_OK, "fromarea rc");
    check_i32(map.x, 10, "fromarea x");
    check_i32(map.width, 5, "fromarea width");
    check(tr_worldgen_desert_surface_at(&sim, 10, &h) == TR_WG_OK && h == 60,
          "cloud 189 then dirt 60");
    check(tr_worldgen_desert_surface_at(&sim, 11, &h) == TR_WG_OK && h == 60,
          "cloud 196 then dirt 60");
    check(tr_worldgen_desert_surface_at(&sim, 12, &h) == TR_WG_OK && h == 60,
          "cloud 460 then dirt 60");
    check(tr_worldgen_desert_surface_at(&sim, 13, &h) == TR_WG_OK && h == 70,
          "cloud reset then later dirt");
    check(tr_worldgen_desert_surface_at(&sim, 14, &h) == TR_WG_OK
          && h == (int16_t)(50 + scan - 1),
          "half-open scan includes 50+scan-1");
    check(tr_worldgen_desert_surface_at(&sim, 9, &h) == TR_WG_ERR_RANGE,
          "x start-1 out");
    check(tr_worldgen_desert_surface_at(&sim, 15, &h) == TR_WG_ERR_RANGE,
          "x start+width out");

    {
        int32_t last = 50 + scan - 1;
        int32_t sum = 60 + 60 + 60 + 70 + last;
        int32_t mx = last;
        int32_t mn = 60;

        check_i32(map.bottom, mx, "bottom unclipped");
        check_i32(map.top, mn, "top min");
        check_f64(map.average, (double)sum / 5.0, "average");
    }

    sim.main_world_surface = 65.0;
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 10, 5, &map),
              TR_WG_OK, "clip fromarea");
    /* max last=109 > 65-10, Bottom = (int)65 - 10 = 55. Average stays unclipped. */
    check_i32(map.bottom, 55, "bottom clipped by worldSurface cast");
    check_i32(map.top, 60, "top not clipped");
    check_f64(map.average, (double)(60 + 60 + 60 + 70 + (50 + scan - 1)) / 5.0,
              "average ignores clip");

    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, -1, 4, &map),
              TR_WG_ERR_RANGE, "fromarea x < 0");
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 78, 4, &map),
              TR_WG_ERR_RANGE, "fromarea past width");
    x = sim.desert_surface_len;
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 0,
                                                       TR_WG20_SURFACE_HEIGHT_CAP + 1,
                                                       &map),
              TR_WG_ERR_OVERFLOW, "fromarea cap overflow");
    check_i32(sim.desert_surface_len, x, "overflow does not mutate len");
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 0, 0, &map),
              TR_WG_ERR_INVAL, "width 0");
    teardown(&sim, &w);
}

static void test_row_has_invalid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int invalid = 1;

    check(setup(&sim, &w, 80, 120) == 0, "invalid setup");
    fill_ground(&w, 60, 0);
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "clean row rc");
    check_i32(invalid, 0, "clean row");

    place_type(&w, 13, 60, (uint16_t)TR_DESERT_TILE_MUD);
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "mud last included");
    check_i32(invalid, 1, "mud 59");
    place_type(&w, 13, 60, 0);
    place_type(&w, 14, 60, (uint16_t)TR_DESERT_TILE_MUD);
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "half-open excludes start+width");
    check_i32(invalid, 0, "mud at exclusive end");

    place_type(&w, 10, 60, (uint16_t)TR_DESERT_TILE_JUNGLE_GRASS);
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "jungle");
    check_i32(invalid, 1, "grass 60");
    place_type(&w, 10, 60, (uint16_t)TR_DESERT_TILE_SNOW);
    check_i32(invalid, 1, "pre");
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "snow rc");
    check_i32(invalid, 1, "snow 147");
    place_type(&w, 10, 60, (uint16_t)TR_DESERT_TILE_ICE);
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "ice rc");
    check_i32(invalid, 1, "ice 161");
    w.state[tid(&w, 10, 60)].bits &= ~TR_STATE_ACTIVE;
    w.tile_type[tid(&w, 10, 60)] = (uint16_t)TR_DESERT_TILE_MUD;
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "inactive mud rc");
    check_i32(invalid, 1, "type 59 invalid even when inactive");

    sim.skip_desert_tile_check = 1;
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, 60, 4, &invalid),
              TR_WG_OK, "skip rc");
    check_i32(invalid, 0, "skipDesertTileCheck");
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, -1, 4, &invalid),
              TR_WG_OK, "skip ignores OOB");
    check_i32(invalid, 0, "skip OOB still false");
    sim.skip_desert_tile_check = 0;
    check_i32(tr_worldgen_desert_row_has_invalid_tiles(&sim, 10, -1, 4, &invalid),
              TR_WG_ERR_RANGE, "OOB y without skip");
    teardown(&sim, &w);
}

static void test_create_from_placement(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_desert_description_t desc;
    tr_rng_stream_t twin;
    double scale;
    double nd;
    int32_t cols;
    int32_t rows;
    int32_t hive_w;
    uint64_t calls;
    int32_t origin = 80;
    int32_t hive_y_std;
    int32_t hive_h_std;
    int32_t desert_h_std;

    check(setup(&sim, &w, 420, 120) == 0, "create setup");
    fill_ground(&w, 60, 0);
    scale = (double)420 / 4200.0;
    cols = tr_f64_to_i32(80.0 * scale);
    hive_w = tr_f64_to_i32(4.0 * (double)cols);

    tr_rng_stream_init(&twin, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&twin, SEED);
    nd = tr_rng_next_double(&twin, SITE_DD_BLOCK_ROWS);
    rows = tr_f64_to_i32((nd * 0.5 + 1.5) * 170.0 * scale);

    check_i32(tr_worldgen_desert_description_create_from_placement(&sim, origin,
                                                                   999, &desc),
              TR_WG_OK, "create rc");
    check_i32(desc.is_valid, 1, "valid");
    check_i32(desc.block_column_count, cols, "BlockColumnCount (int)(80*num)");
    check_i32(desc.block_row_count, rows, "BlockRowCount NextDouble order");
    check_i32(desc.hive.width, hive_w, "hive width 4*cols");
    check_i32(desc.desert.width, hive_w, "desert width");
    check_f64(desc.block_scale.x, 4.0, "DefaultBlockScale.X");
    check_f64(desc.block_scale.y, 2.0, "DefaultBlockScale.Y");
    check_i32(desc.combined_area.x, origin - hive_w / 2, "origin.X -= num4/2");
    check_i32(desc.surface.width, hive_w + 10, "FromArea width num4+10");
    check_i32(desc.surface.x, desc.combined_area.x - 5, "FromArea start X-5");
    check_u64(sim.gen_rand.call_count, 2, "NextDouble then Next(40,60)");
    check_u64(sim.main_rand.call_count, 0, "no Main.rand");
    hive_y_std = desc.hive.y;
    hive_h_std = desc.hive.height;
    desert_h_std = desc.desert.height;

    {
        int32_t num6 = tr_f64_to_i32(desc.surface.average
                                     + (double)desc.surface.bottom) / 2;
        int32_t yoff = tr_rng_next_range(&twin, 40, 60, SITE_DD_ORIGIN_Y);
        int32_t num5 = tr_f64_to_i32(2.0 * (double)rows);

        check_i32(desc.combined_area.y, num6, "num6 average+bottom / 2");
        check_i32(desc.hive.y, num6 + yoff, "hive Y origin after Next(40,60)");
        check_i32(desc.hive.height, num5, "hive height num5");
        check_i32(desc.desert.y, num6, "desert Y num6");
        check_i32(desc.desert.height, (num6 + yoff) + num5 / 2 - num6,
                  "desert height origin.Y + num5/2 - num6");
    }

    /* Invalid tile retry: NextDouble consumed, Next(40,60) is not. */
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    place_type(&w, desc.combined_area.x, desc.surface.bottom,
               (uint16_t)TR_DESERT_TILE_SNOW);
    check_i32(tr_worldgen_desert_description_create_from_placement(&sim, origin,
                                                                   999, &desc),
              TR_WG_OK, "invalid create rc");
    check_i32(desc.is_valid, 0, "invalid tiles => Invalid");
    check_u64(sim.gen_rand.call_count, 1, "invalid does not draw Next(40,60)");
    check_i32(desc.block_column_count, 0, "Invalid leaves counts 0");

    sim.skip_desert_tile_check = 1;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_desert_description_create_from_placement(&sim, origin,
                                                                   999, &desc),
              TR_WG_OK, "skip create");
    check_i32(desc.is_valid, 1, "skipDesertTileCheck accepts snow");
    sim.skip_desert_tile_check = 0;
    place_type(&w, desc.combined_area.x, desc.surface.bottom, 0);

    /* Remix overwrites num3 after NextDouble. */
    sim.identity.remix = 1;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_desert_description_create_from_placement(&sim, origin,
                                                                   999, &desc),
              TR_WG_OK, "remix create");
    check_i32(desc.is_valid, 1, "remix valid");
    check_i32(desc.block_row_count, tr_f64_to_i32(340.0 * scale),
              "remix (int)(340*num)");
    check_u64(sim.gen_rand.call_count, 2, "remix still draws NextDouble");
    sim.identity.remix = 0;

    /* Celebration / tenth anniversary offset. Standard tests keep it false. */
    sim.identity.tenth_anniversary = 1;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    calls = 0;
    check_i32(tr_worldgen_desert_description_create_from_placement(&sim, origin,
                                                                   999, &desc),
              TR_WG_OK, "tenth create");
    calls = sim.gen_rand.call_count;
    check_i32(desc.is_valid, 1, "tenth valid");
    {
        int32_t num7 = tr_f64_to_i32(20.0 * scale);

        check_i32(desc.hive.y, hive_y_std + num7, "tenth hive Y + num7");
        check_i32(desc.hive.height, hive_h_std - num7, "tenth hive height - num7");
        check_i32(desc.desert.height, desert_h_std + num7,
                  "tenth desert height + num7");
        check_u64(calls, 2, "tenth draws no extra RNG");
    }
    sim.identity.tenth_anniversary = 0;

    check_i32(tr_worldgen_desert_description_create_from_placement(NULL, 0, 0,
                                                                   &desc),
              TR_WG_ERR_INVAL, "null sim create");
    teardown(&sim, &w);
}

static int replay_mound_column(tr_rng_stream_t *rng, const tr_rect_i32_t *desert,
                               const tr_rect_i32_t *hive, int32_t i,
                               int32_t *out_num4, int32_t *out_val, int *out_air)
{
    tr_rect_i32_t d = *desert;
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t k;
    int32_t i_end = cs_add(d.width, 5);

    d.height = i32_min(desert->height, hive->height / 2);
    for (k = -5; k < i_end; k++) {
        int32_t denom = cs_add(d.width, 10);
        double value;
        double num3;
        int32_t num4;
        int32_t desert_bottom;

        value = fabs((double)cs_add(k, 5) / (double)denom) * 2.0 - 1.0;
        value = clamp_f64(value, -1.0, 1.0);
        if (k % 3 == 0) {
            num = cs_add(num, tr_rng_next_range(rng, -1, 2, SITE_SM_JITTER_A));
            num = clamp_i32(num, -10, 10);
        }
        num2 = cs_add(num2, tr_rng_next_range(rng, -1, 2, SITE_SM_JITTER_B));
        num2 = clamp_i32(num2, -10, 10);
        if (k != i)
            continue;
        num3 = sqrt(1.0 - value * value * value * value);
        desert_bottom = cs_add(d.y, d.height);
        num4 = cs_add(cs_sub(desert_bottom,
                             tr_f64_to_i32(num3 * (double)d.height)),
                      num);
        *out_num4 = num4;
        *out_air = fabs(value) < 1.0;
        if (*out_air) {
            double num5 = (fabs(value) - 0.5) / (0.8 - 0.5);
            int32_t val;

            num5 = num5 * num5 * num5;
            val = cs_add(cs_add(10, tr_f64_to_i32((double)d.y - num5 * 20.0)),
                         num2);
            *out_val = i32_min(val, num4);
        } else {
            *out_val = 0;
        }
        return 0;
    }
    return -1;
}

static void test_sand_mound(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_desert_description_t desc;
    tr_desert_surface_map_t map;
    tr_rng_stream_t twin;
    int32_t x;
    int32_t y;
    int32_t num4_edge = 0;
    int32_t num4_mid = 0;
    int32_t val_edge = 0;
    int32_t val_mid = 0;
    int air_edge = 1;
    int air_mid = 0;
    uint64_t jitter_only;
    uint64_t with_walls;
    int32_t sand_cells = 0;
    int32_t i;
    tr_rng_stream_t count_rng;

    check(setup(&sim, &w, 80, 120) == 0, "mound setup");
    fill_ground(&w, 62, 0);
    memset(&desc, 0, sizeof(desc));
    desc.is_valid = 1;
    desc.desert.x = 20;
    desc.desert.y = 60;
    desc.desert.width = 20;
    desc.desert.height = 20;
    desc.hive.x = 20;
    desc.hive.y = 70;
    desc.hive.width = 20;
    desc.hive.height = 40;
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 15, 30, &map),
              TR_WG_OK, "mound surface");
    desc.surface = map;

    place_type(&w, 15, 61, 1);
    w.wall_type[tid(&w, 15, 61)] = 2;
    place_type(&w, 20, 61, 1);
    w.wall_type[tid(&w, 20, 61)] = 2;
    w.state[tid(&w, 25, 75)].bits |= TR_STATE_HALF_BLOCK;
    w.state[tid(&w, 25, 75)].bits |= (3u << TR_STATE_SLOPE_SHIFT);
    w.liquid[tid(&w, 25, 75)].amount = 40;
    w.liquid[tid(&w, 25, 75)].flags = 1;

    tr_rng_stream_init(&twin, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&twin, SEED);
    check(replay_mound_column(&twin, &desc.desert, &desc.hive, -5,
                              &num4_edge, &val_edge, &air_edge) == 0,
          "replay edge");
    tr_rng_stream_seed(&twin, SEED);
    check(replay_mound_column(&twin, &desc.desert, &desc.hive, 0,
                              &num4_mid, &val_mid, &air_mid) == 0,
          "replay mid");
    check_i32(air_edge, 0, "|value|==1 skips air clear");
    check_i32(air_mid, 1, "interior |value|<1 air-clears");
    check_i32(num4_edge, cs_add(desc.desert.y, desc.desert.height),
              "edge mound y is desert.Bottom + 0");

    tr_rng_stream_init(&count_rng, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&count_rng, SEED);
    {
        tr_rect_i32_t d = desc.desert;
        tr_rect_i32_t d2 = desc.desert;
        int32_t num = 0;
        int32_t num2 = 0;
        int32_t i_end;

        d.height = i32_min(desc.desert.height, desc.hive.height / 2);
        d2.y = cs_add(d.y, d.height);
        d2.height = i32_max(0, cs_sub(cs_add(desc.desert.y, desc.desert.height),
                                      d2.y));
        i_end = cs_add(d.width, 5);
        for (i = -5; i < i_end; i++) {
            int32_t denom = cs_add(d.width, 10);
            double value;
            double num3;
            int32_t num4;
            int32_t height;
            int32_t desert_bottom;

            value = fabs((double)cs_add(i, 5) / (double)denom) * 2.0 - 1.0;
            value = clamp_f64(value, -1.0, 1.0);
            if (i % 3 == 0) {
                num = cs_add(num, tr_rng_next_range(&count_rng, -1, 2,
                                                    SITE_SM_JITTER_A));
                num = clamp_i32(num, -10, 10);
            }
            num2 = cs_add(num2, tr_rng_next_range(&count_rng, -1, 2,
                                                 SITE_SM_JITTER_B));
            num2 = clamp_i32(num2, -10, 10);
            num3 = sqrt(1.0 - value * value * value * value);
            desert_bottom = cs_add(d.y, d.height);
            num4 = cs_add(cs_sub(desert_bottom,
                                 tr_f64_to_i32(num3 * (double)d.height)),
                          num);
            height = cs_sub(cs_add(d2.y, d2.height), num4);
            if (height > 0)
                sand_cells += height;
        }
    }

    sim.skip_framing_during_gen = 1;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_desert_sand_mound_place(&sim, &desc), TR_WG_OK,
              "place skip-frame");
    jitter_only = sim.gen_rand.call_count;
    {
        int32_t expect = 0;
        int32_t i_end = desc.desert.width + 5;
        int32_t placed_skip = 0;

        for (i = -5; i < i_end; i++) {
            expect++;
            if (i % 3 == 0)
                expect++;
        }
        check_i32((int32_t)jitter_only, expect, "jitter RNG count i%3 then always");
        for (x = 0; x < w.width; x++) {
            for (y = 0; y < w.height; y++) {
                if (w.tile_type[tid(&w, x, y)] == (uint16_t)TR_DESERT_TILE_SAND)
                    placed_skip++;
            }
        }
        check_i32(placed_skip, sand_cells, "skip-frame sand matches jitter-only replay");
    }
    check(active_at(&w, 15, 61), "edge marker stays active");
    check_i32((int32_t)w.wall_type[tid(&w, 15, 61)], 2, "edge wall stays");
    if (air_mid && 61 < val_mid) {
        check(!active_at(&w, 20, 61), "interior air-clear active false");
        check_i32((int32_t)w.wall_type[tid(&w, 20, 61)], 0, "interior air-clear wall 0");
    }

    for (x = 0; x < w.width; x++) {
        for (y = 0; y < w.height; y++) {
            if (w.tile_type[tid(&w, x, y)] != (uint16_t)TR_DESERT_TILE_SAND)
                continue;
            if (!active_at(&w, x, y))
                continue;
            check_i32(slope_at(&w, x, y), 0, "sand slope 0");
            check(!half_at(&w, x, y), "sand half false");
            check_i32((int32_t)w.liquid[tid(&w, x, y)].amount, 0,
                      "standard clears liquid amount");
        }
    }

    /* Remix keeps liquid amount. Rebuild the marker column. */
    teardown(&sim, &w);
    check(setup(&sim, &w, 80, 120) == 0, "remix mound setup");
    fill_ground(&w, 62, 0);
    desc.surface = map;
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 15, 30, &map),
              TR_WG_OK, "remix surface");
    desc.surface = map;
    for (x = 15; x < 45; x++) {
        for (y = 50; y < 100; y++) {
            w.liquid[tid(&w, x, y)].amount = 77;
            w.liquid[tid(&w, x, y)].flags = 1;
        }
    }
    sim.identity.remix = 1;
    sim.skip_framing_during_gen = 1;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_desert_sand_mound_place(&sim, &desc), TR_WG_OK,
              "remix place");
    {
        int found = 0;

        for (x = 0; x < w.width; x++) {
            for (y = 0; y < w.height; y++) {
                if (w.tile_type[tid(&w, x, y)] != (uint16_t)TR_DESERT_TILE_SAND)
                    continue;
                if (!active_at(&w, x, y))
                    continue;
                found = 1;
                check_i32((int32_t)w.liquid[tid(&w, x, y)].amount, 77,
                          "remix keeps liquid");
                check_i32((int32_t)(w.liquid[tid(&w, x, y)].flags & 1u), 1,
                          "remix keeps liquid type bit");
            }
        }
        check(found, "remix placed sand");
    }
    sim.identity.remix = 0;

    /* SquareWallFrame RNG: skip-framing off, wall 1 on the sand band. */
    teardown(&sim, &w);
    check(setup(&sim, &w, 80, 120) == 0, "frame mound setup");
    fill_ground(&w, 62, 0);
    check_i32(tr_worldgen_desert_surface_map_from_area(&sim, 15, 30, &map),
              TR_WG_OK, "frame surface");
    desc.surface = map;
    for (x = 15; x < 45; x++) {
        for (y = 50; y < 100; y++)
            w.wall_type[tid(&w, x, y)] = 1;
    }
    sim.skip_framing_during_gen = 0;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_desert_sand_mound_place(&sim, &desc), TR_WG_OK,
              "place with walls");
    with_walls = sim.gen_rand.call_count;
    {
        int32_t placed = 0;

        for (x = 0; x < w.width; x++) {
            for (y = 0; y < w.height; y++) {
                if (w.tile_type[tid(&w, x, y)] == (uint16_t)TR_DESERT_TILE_SAND)
                    placed++;
            }
        }
        /* WallFrame reset draws are interleaved with later column jitter. */
        check_u64(with_walls, (uint64_t)jitter_only + (uint64_t)placed,
                  "SquareWallFrame reset RNG per sand cell after jitter");
    }
    check_u64(sim.main_rand.call_count, 0, "mound uses genRand only");

    {
        tr_desert_description_t bad = desc;

        bad.is_valid = 0;
        check_i32(tr_worldgen_desert_sand_mound_place(&sim, &bad),
                  TR_WG_ERR_INVAL, "invalid description");
        check_i32(tr_worldgen_desert_sand_mound_place(NULL, &desc),
                  TR_WG_ERR_INVAL, "null sim place");
    }
    teardown(&sim, &w);
}

int main(void)
{
    test_closed_callgraph();
    test_from_area_cloud_and_loops();
    test_row_has_invalid();
    test_create_from_placement();
    test_sand_mound();
    if (g_fails != 0) {
        fprintf(stderr, "%d FAIL worldgen_desert_surface\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_desert_surface cloud scan casts loops retry average mound liquid wallframe\n");
    return 0;
}
