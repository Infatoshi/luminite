#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/wall_frame.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_desert.h"
#include "terraria/worldgen_desert_entrances.h"
#include "terraria/worldgen_desert_work.h"
#include "terraria/worldgen_sim.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

enum {
    WORLD_W = 200,
    WORLD_H = 160,
    BIOME_W = 1050,
    BIOME_H = 300,
    SEED = 12345,
    SURF_Y = 58
};

#ifndef TR_STATE_ACTIVE
#define TR_STATE_ACTIVE UINT32_C(0x00000001)
#endif

static int scan_tokens(const char *path)
{
    FILE *f;
    char *text;
    char *code;
    long n;
    size_t i;
    int state = 0;
    char quote = 0;
    int escape = 0;
    size_t code_n = 0;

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
    if (path[0] != 0 && strstr(path, "desert_biome.c") != NULL) {
        if (strstr(code, "0.3333") != NULL) {
            fprintf(stderr, "FAIL field-default ChanceOfEntrance in %s\n", path);
            free(code);
            return 1;
        }
        if (strstr(code, "0.5") == NULL) {
            fprintf(stderr, "FAIL ChanceOfEntrance 0.5 missing in %s\n", path);
            free(code);
            return 1;
        }
    }
    free(code);
    return 0;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void fill_solid_table(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
}

static void fill_ground(tr_world_t *w, int32_t y0, uint16_t type)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if (y >= y0) {
                w->tile_type[id] = type;
                w->state[id].bits = TR_STATE_ACTIVE;
            } else {
                w->tile_type[id] = 0;
                w->state[id].bits = 0;
            }
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
    }
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t w, int32_t h)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = w;
    id.max_tiles_y = h;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    id.tenth_anniversary = false;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, w, h) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_solid_table(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = true;
    sim->skip_desert_tile_check = true;
    sim->main_world_surface = 80.0;
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static int fill_surface(tr_worldgen_sim_t *sim, tr_desert_description_t *d,
                        int32_t x, int32_t width, int16_t height)
{
    int32_t i;
    int rc;

    rc = tr_worldgen_desert_surface_begin(sim, x, width);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; i < width; i++) {
        rc = tr_worldgen_desert_surface_put(sim, x + i, height);
        if (rc != TR_WG_OK)
            return rc;
    }
    d->surface.x = x;
    d->surface.width = width;
    d->surface.top = (int32_t)height;
    d->surface.bottom = (int32_t)height;
    d->surface.average = (double)height;
    return TR_WG_OK;
}

static void default_desc(tr_desert_description_t *d)
{
    memset(d, 0, sizeof(*d));
    d->combined_area.x = 60;
    d->combined_area.y = 55;
    d->combined_area.width = 80;
    d->combined_area.height = 65;
    d->desert = d->combined_area;
    d->desert.height = 50;
    d->hive.x = 60;
    d->hive.y = 80;
    d->hive.width = 80;
    d->hive.height = 40;
    d->block_scale.x = 4.0;
    d->block_scale.y = 2.0;
    d->block_column_count = 8;
    d->block_row_count = 8;
    d->is_valid = 1;
}

static int prep_desc(tr_worldgen_sim_t *sim, tr_world_t *world,
                     tr_desert_description_t *d)
{
    default_desc(d);
    fill_ground(world, SURF_Y, 1);
    return fill_surface(sim, d, 55, 90, (int16_t)SURF_Y);
}

static int test_chance_and_allocators(void)
{
    CHECK(TR_DESERT_CHANCE_OF_ENTRANCE == 0.5);
    CHECK(scan_tokens("hellstone/include/terraria/worldgen_desert_entrances.h") == 0);
    CHECK(scan_tokens("hellstone/src/worldgen/desert_entrances.c") == 0);
    CHECK(scan_tokens("hellstone/src/worldgen/desert_biome.c") == 0);
    return 0;
}

static int test_export_and_structure(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_desert_description_t d;
    tr_rect_i32_t area;

    CHECK(setup(&sim, &world, WORLD_W, WORLD_H) == 0);
    CHECK(prep_desc(&sim, &world, &d) == TR_WG_OK);
    CHECK(tr_worldgen_desert_export_description_to_engine(&sim, &d) == TR_WG_OK);
    CHECK(sim.underground_desert_location.x == 50);
    CHECK(sim.underground_desert_location.y == 45);
    CHECK(sim.underground_desert_location.width == 100);
    CHECK(sim.underground_desert_location.height == 85);
    CHECK(sim.underground_desert_hive_location.x == 60);
    CHECK(sim.underground_desert_hive_location.y == 80);
    CHECK(sim.underground_desert_hive_location.width == 80);
    CHECK(sim.underground_desert_hive_location.height == 40);

    area.x = d.combined_area.x;
    area.y = 50;
    area.width = d.combined_area.width;
    area.height = (d.combined_area.y + d.combined_area.height) - 20;
    CHECK(sim.structure_count == 0);
    CHECK(tr_worldgen_desert_add_structure(&sim, area, 10) == TR_WG_OK);
    CHECK(sim.structure_count == 1);
    CHECK(sim.structures[0].x == 50);
    CHECK(sim.structures[0].y == 40);
    CHECK(sim.structures[0].width == 100);
    CHECK(sim.structures[0].height == 120);
    CHECK(tr_worldgen_desert_add_structure(&sim, area, 10) == TR_WG_OK);
    CHECK(sim.structure_count == 2);
    CHECK(sim.structures[1].x == sim.structures[0].x);
    teardown(&sim, &world);
    return 0;
}

static int test_cleanup_wall_then_tile_frame(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_sim_t sim_b;
    tr_world_t world_b;
    tr_rect_i32_t hive;
    int32_t i;
    int32_t j;
    int32_t i0;
    int32_t i1;
    int32_t j0;
    int32_t j1;

    CHECK(setup(&sim, &world, 48, 48) == 0);
    CHECK(setup(&sim_b, &world_b, 48, 48) == 0);
    sim.skip_framing_during_gen = false;
    sim_b.skip_framing_during_gen = false;
    fill_ground(&world, 8, 1);
    fill_ground(&world_b, 8, 1);
    for (i = 8; i < 16; i++) {
        for (j = 8; j < 16; j++) {
            world.wall_type[tid(&world, i, j)] = (uint16_t)TR_DESERT_WALL_SANDSTONE;
            world_b.wall_type[tid(&world_b, i, j)] = (uint16_t)TR_DESERT_WALL_SANDSTONE;
        }
    }
    hive.x = 10;
    hive.y = 10;
    hive.width = 4;
    hive.height = 4;
    CHECK(tr_worldgen_desert_cleanup_area(&sim, hive) == TR_WG_OK);

    i0 = -20 + hive.x;
    i1 = (hive.x + hive.width) + 20;
    j0 = -20 + hive.y;
    j1 = (hive.y + hive.height) + 20;
    for (i = i0; i < i1; i++) {
        for (j = j0; j < j1; j++) {
            if (i > 0 && i < 48 - 1 && j > 0 && j < 48 - 1) {
                CHECK(tr_worldgen_square_wall_frame(&sim_b, i, j, true) == TR_WG_OK);
                CHECK(tr_world_utils_tile_frame(&sim_b, i, j, 1) == TR_WG_OK);
            }
        }
    }
    for (i = 0; i < 48; i++) {
        for (j = 0; j < 48; j++) {
            size_t a = tid(&world, i, j);
            size_t b = tid(&world_b, i, j);

            CHECK(world.wall_type[a] == world_b.wall_type[b]);
            CHECK(world.state[a].bits == world_b.state[b].bits);
            CHECK(world.state[a].frame_x == world_b.state[b].frame_x);
            CHECK(world.state[a].frame_y == world_b.state[b].frame_y);
        }
    }
    CHECK(sim.gen_rand.draw_count == sim_b.gen_rand.draw_count);
    CHECK(sim.gen_rand.draw_count > 0);
    teardown(&sim_b, &world_b);
    teardown(&sim, &world);
    return 0;
}

static int count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tid(w, x, y)] == type)
                n++;
        }
    }
    return n;
}

static int count_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->wall_type[tid(w, x, y)] == wall)
                n++;
        }
    }
    return n;
}

static int count_inactive(const tr_world_t *w)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if ((w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) == 0)
                n++;
        }
    }
    return n;
}

static int test_force_four_entrances(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_desert_description_t d;
    int saw[4];
    int kind;

    memset(saw, 0, sizeof(saw));
    for (kind = 0; kind < 4; kind++) {
        int inactive;
        int sand;
        int hard;
        int wall;

        CHECK(setup(&sim, &world, WORLD_W, WORLD_H) == 0);
        CHECK(prep_desc(&sim, &world, &d) == TR_WG_OK);
        CHECK(tr_worldgen_desert_entrance_place(&sim, &d, kind) == TR_WG_OK);
        inactive = count_inactive(&world);
        sand = count_type(&world, 53);
        hard = count_type(&world, 397);
        wall = count_wall(&world, 187);
        if (kind == TR_DESERT_ENTRANCE_PIT) {
            CHECK(inactive > 0);
            CHECK(hard > 0);
            CHECK(wall > 0);
        } else {
            CHECK(sand > 0 || hard > 0 || wall > 0 || inactive > SURF_Y * WORLD_W);
            CHECK(wall > 0);
        }
        saw[kind] = 1;
        teardown(&sim, &world);
    }
    CHECK(saw[0] && saw[1] && saw[2] && saw[3]);
    return 0;
}

static int test_pit_smoother_and_radius(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_desert_description_t d;
    int32_t hole;
    int32_t cx;
    int32_t i;
    int32_t j;
    int saw_clear = 0;
    int saw_397 = 0;
    int saw_wall = 0;

    CHECK(setup(&sim, &world, WORLD_W, WORLD_H) == 0);
    CHECK(prep_desc(&sim, &world, &d) == TR_WG_OK);
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    hole = tr_rng_next_range(&sim.gen_rand, 6, 9, 2230);
    CHECK(hole >= 6 && hole < 9);
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    CHECK(tr_worldgen_desert_pit_entrance_place(&sim, &d) == TR_WG_OK);
    cx = 60 + 80 / 2;
    for (i = -hole - 3; i < hole + 3; i++) {
        int32_t col = i + cx;

        for (j = SURF_Y; j <= 80 + 10; j++) {
            size_t id = tid(&world, col, j);
            double value = (double)(j - SURF_Y) / (double)(80 - 55);
            int32_t num;

            if (value > 1.0)
                value = 1.0;
            if (value < 0.0)
                value = 0.0;
            if (value < 0.6)
                num = hole;
            else {
                double delta = (value - 0.6) / 0.4;
                double step;

                if (delta > 1.0)
                    delta = 1.0;
                if (delta < 0.0)
                    delta = 0.0;
                step = 1.0 - cos(delta * 3.1415927410125732) * 0.5 - 0.5;
                num = (int32_t)(((1.0 - step) * 0.5 + 0.5) * (double)hole);
            }
            if (i < 0 ? -i < num : i < num) {
                CHECK((world.state[id].bits & TR_STATE_ACTIVE) == 0);
                saw_clear = 1;
            }
            if (world.tile_type[id] == 397)
                saw_397 = 1;
            if (world.wall_type[id] == 187)
                saw_wall = 1;
        }
    }
    CHECK(saw_clear);
    CHECK(saw_397);
    CHECK(saw_wall);
    teardown(&sim, &world);
    return 0;
}

static int test_invalid_and_tenth(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t draws_tenth;
    uint64_t draws_std;
    int placed;

    CHECK(setup(&sim, &world, BIOME_W, BIOME_H) == 0);
    fill_ground(&world, 60, 59);
    sim.skip_desert_tile_check = false;
    placed = tr_worldgen_desert_biome_place(&sim, 525, 80);
    CHECK(placed == 0);
    CHECK(sim.structure_count == 0);
    teardown(&sim, &world);

    CHECK(setup(&sim, &world, BIOME_W, BIOME_H) == 0);
    fill_ground(&world, 60, 1);
    sim.identity.tenth_anniversary = true;
    sim.skip_desert_tile_check = true;
    placed = tr_worldgen_desert_biome_place(&sim, 525, 80);
    CHECK(placed == 1);
    CHECK(sim.structure_count == 1);
    CHECK(sim.underground_desert_location.width > 0);
    draws_tenth = sim.gen_rand.draw_count;
    {
        tr_rect_i32_t st = sim.structures[0];

        CHECK(st.y == 40);
        CHECK(st.x == sim.underground_desert_location.x);
    }
    teardown(&sim, &world);

    CHECK(setup(&sim, &world, BIOME_W, BIOME_H) == 0);
    fill_ground(&world, 60, 1);
    sim.identity.tenth_anniversary = false;
    sim.skip_desert_tile_check = true;
    placed = tr_worldgen_desert_biome_place(&sim, 525, 80);
    CHECK(placed == 1);
    CHECK(sim.structure_count == 1);
    draws_std = sim.gen_rand.draw_count;
    CHECK(draws_std > draws_tenth);
    teardown(&sim, &world);
    return 0;
}

static int test_named_place_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_desert_description_t d;

    memset(&d, 0, sizeof(d));
    CHECK(setup(&sim, &world, WORLD_W, WORLD_H) == 0);
    CHECK(tr_worldgen_desert_chambers_entrance_place(NULL, &d) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_anthill_entrance_place(&sim, NULL) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_larva_hole_entrance_place(&sim, &d) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_pit_entrance_place(&sim, &d) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_entrance_place(&sim, &d, 4) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_biome_place(NULL, 0, 0) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_export_description_to_engine(&sim, &d) == TR_WG_ERR_INVAL);
    teardown(&sim, &world);
    return 0;
}

int main(void)
{
    if (test_chance_and_allocators() != 0)
        return 1;
    if (test_export_and_structure() != 0)
        return 1;
    if (test_cleanup_wall_then_tile_frame() != 0)
        return 1;
    if (test_force_four_entrances() != 0)
        return 1;
    if (test_pit_smoother_and_radius() != 0)
        return 1;
    if (test_named_place_inval() != 0)
        return 1;
    if (test_invalid_and_tenth() != 0)
        return 1;
    printf("PASS worldgen_desert_biome entrances cleanup structure chance\n");
    return 0;
}
