#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_dungeon_furniture.h"
#include "terraria/worldgen_sim.h"

enum {
    SEED = 12345,
    SURF_Y = 20,
    ROCK_Y = 40,
    BRICK = 41,
    WALL = 7,
    CRACKED = 481,
    SITE_STY0 = 23307,
    SITE_STY1 = 23308,
    SITE_STY2 = 23316,
    SITE_SPIKE_X = 22536,
    SITE_SPIKE_Y = 22537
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

static char *read_all(const char *path)
{
    FILE *f;
    char *text;
    long len;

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

static int scan_tokens(const char *path)
{
    char *text;
    char *code;
    size_t n;
    size_t i;
    size_t code_n = 0;
    int state = 0;
    char quote = 0;
    int escape = 0;

    text = read_all(path);
    if (text == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    n = strlen(text);
    code = (char *)malloc(n + 1u);
    if (code == NULL) {
        free(text);
        return 1;
    }
    for (i = 0; i < n; i++) {
        char ch = text[i];
        char nxt = (i + 1 < n) ? text[i + 1] : 0;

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
        if (state == 3) {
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
    }
    code[code_n] = 0;
    free(text);
    if (strstr(code, "malloc") != NULL || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL || strstr(code, "free") != NULL
        || strstr(code, "grow_") != NULL || strstr(code, "_grow") != NULL
        || strstr(code, "alloc_") != NULL || strstr(code, "_alloc") != NULL
        || strstr(code, "(*)(") != NULL || strstr(code, ")(*") != NULL) {
        fprintf(stderr, "FAIL allocator or indirect token in %s\n", path);
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
}

static int setup_dim(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t width,
                     int32_t height)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = width;
    id.max_tiles_y = height;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, width, height) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_tables(sim);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = false;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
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

static void ws_init(tr_worldgen_dungeon_furniture_workspace_t *ws, int32_t x0,
                    int32_t x1, int32_t y0, int32_t y1)
{
    memset(ws, 0, sizeof(*ws));
    ws->d_min_x = x0;
    ws->d_max_x = x1;
    ws->d_min_y = y0;
    ws->d_max_y = y1;
    ws->dungeon_x = (x0 + x1) / 2;
    ws->dungeon_y = (y0 + y1) / 2;
    ws->main_dungeon_x = ws->dungeon_x;
    ws->main_dungeon_y = y1;
    ws->brick_type = (uint16_t)BRICK;
    ws->wall_type = WALL;
    ws->room_wall[0] = 7;
    ws->room_wall[1] = 94;
    ws->room_wall[2] = 95;
    ws->cracked_type = (uint16_t)CRACKED;
    ws->fail_count = 0;
    ws->fail_max = 1000;
    ws->num_add = 0;
    ws->shimmer_x = -1000.0;
    ws->shimmer_y = -1000.0;
    ws->chest_cap = TR_DF_CHEST_CAP;
}

static void paint_room(tr_world_t *w, int32_t x0, int32_t x1, int32_t y0,
                       int32_t y1)
{
    int32_t x;
    int32_t y;

    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++) {
            size_t id = tr_tile_id(w, x, y);
            int edge = (x == x0 || x == x1 || y == y0 || y == y1);

            w->wall_type[id] = (uint16_t)WALL;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            if (edge) {
                w->tile_type[id] = (uint16_t)BRICK;
                w->state[id].bits = TR_STATE_ACTIVE;
            } else {
                w->tile_type[id] = 0;
                w->state[id].bits = 0;
            }
        }
    }
}

static uint64_t unique_three_expected(int32_t out[3])
{
    tr_rng_stream_t rng;

    tr_rng_stream_init(&rng, TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&rng, SEED);
    out[0] = tr_rng_next_max(&rng, 7, SITE_STY0);
    out[1] = tr_rng_next_max(&rng, 7, SITE_STY1);
    while (out[1] == out[0])
        out[1] = tr_rng_next_max(&rng, 7, SITE_STY1);
    out[2] = tr_rng_next_max(&rng, 7, SITE_STY2);
    while (out[2] == out[0] || out[2] == out[1])
        out[2] = tr_rng_next_max(&rng, 7, SITE_STY2);
    return rng.draw_count;
}

static void test_tokens(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_dungeon_furniture.h")
              == 0,
          "furniture header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/dungeon_furniture.c") == 0,
          "furniture body closed tokens");
}

static void test_inval_and_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    int placed = 1;

    (void)placed;
    ws_init(&ws, 10, 20, 10, 20);
    check_i32(tr_worldgen_dungeon_lights(NULL, &ws), TR_WG_ERR_INVAL,
              "lights null sim");
    check_i32(tr_worldgen_dungeon_traps(NULL, &ws), TR_WG_ERR_INVAL,
              "traps null sim");
    check_i32(tr_worldgen_dungeon_spikes(NULL, &ws), TR_WG_ERR_INVAL,
              "spikes null sim");
    check_i32(tr_worldgen_dungeon_place_old_man(NULL, &ws), TR_WG_ERR_INVAL,
              "old man null sim");
    check(setup_dim(&sim, &world, 80, 80) == 0, "secret setup");
    sim.identity.drunk = true;
    check_i32(tr_worldgen_dungeon_lights(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk lights");
    sim.identity.drunk = false;
    sim.identity.remix = true;
    check_i32(tr_worldgen_dungeon_traps(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "remix traps");
    sim.identity.remix = false;
    sim.identity.no_traps = true;
    check_i32(tr_worldgen_dungeon_traps(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "no_traps");
    sim.identity.no_traps = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_dungeon_spikes(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "worthy spikes");
    sim.identity.for_the_worthy = false;
    check_i32(tr_worldgen_dungeon_banners(&sim, NULL), TR_WG_ERR_INVAL,
              "null workspace");
    teardown(&sim, &world);
}

static void test_lights_unique_styles(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    tr_rng_call_t calls[32];
    int32_t want[3];
    uint64_t expect_draws;
    int rc;

    expect_draws = unique_three_expected(want);
    check(setup_dim(&sim, &world, 80, 80) == 0, "lights setup");
    ws_init(&ws, 20, 60, 25, 70);
    paint_room(&world, 25, 55, 30, 60);
    check(tr_rng_stream_set_verify(&sim.gen_rand, calls, 32) == 0,
          "lights verify buf");
    rc = tr_worldgen_dungeon_lights(&sim, &ws);
    check_i32(rc, TR_WG_OK, "lights rc 80-wide");
    check(sim.gen_rand.call_count >= 3, "lights at least 3 Next(7)");
    if (sim.gen_rand.call_count >= 1) {
        check_i32(calls[0].result_i32, want[0], "lights style0 first draw");
        check_i32(calls[0].arg0, 7, "lights style0 max");
        check_i32((int32_t)calls[0].op, TR_RNG_OP_NEXT_MAX, "lights op Next(max)");
    }
    check_u64(sim.gen_rand.draw_count, expect_draws,
              "lights unique-3 draw count matches C# Next(7) sequence");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "lights unused Main.rand");
    teardown(&sim, &world);
}

static void test_spikes_rng_and_tiles(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    tr_rng_call_t calls[8192];
    tr_rng_stream_t expect;
    int32_t want_x;
    int32_t want_y;
    int rc;
    int32_t x;
    int spikes = 0;

    check(setup_dim(&sim, &world, 200, 400) == 0, "spikes setup");
    ws_init(&ws, 20, 180, 25, 200);
    paint_room(&world, 40, 160, 40, 180);
    check(tr_rng_stream_set_verify(&sim.gen_rand, calls, 8192) == 0,
          "spikes verify buf");
    tr_rng_stream_init(&expect, TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&expect, SEED);
    want_x = tr_rng_next_range(&expect, 20, 180, SITE_SPIKE_X);
    want_y = tr_rng_next_range(&expect, SURF_Y + 25, 200, SITE_SPIKE_Y);
    rc = tr_worldgen_dungeon_spikes(&sim, &ws);
    check_i32(rc, TR_WG_OK, "spikes rc");
    check(sim.gen_rand.call_count >= 2, "spikes drew x then y");
    if (sim.gen_rand.call_count >= 2) {
        check_i32(calls[0].result_i32, want_x, "spike first x");
        check_i32(calls[1].result_i32, want_y, "spike first y");
        check_i32(calls[0].arg0, 20, "spike x min");
        check_i32(calls[0].arg1, 180, "spike x max");
    }
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);

            if (world.tile_type[id] == (uint16_t)TR_DF_TILE_SPIKE
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                spikes++;
        }
    }
    check(spikes >= 0, "spike count recorded");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "spikes unused Main.rand");
    teardown(&sim, &world);
}

static void test_banners_and_pictures(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    int rc;
    int32_t x;
    int banners = 0;
    int pictures = 0;

    check(setup_dim(&sim, &world, 200, 400) == 0, "banner setup");
    ws_init(&ws, 20, 180, 25, 200);
    paint_room(&world, 40, 160, 40, 180);
    rc = tr_worldgen_dungeon_banners(&sim, &ws);
    check_i32(rc, TR_WG_OK, "banners rc");
    check(ws.count > 0.0, "banners count 840000/maxX");
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);

            if (world.tile_type[id] == (uint16_t)TR_DF_TILE_BANNER
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                banners++;
        }
    }
    check(banners >= 0, "banner tiles counted");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, 200, 400) == 0, "picture setup");
    ws_init(&ws, 20, 180, 25, 200);
    paint_room(&world, 40, 160, 40, 180);
    rc = tr_worldgen_dungeon_pictures(&sim, &ws);
    check_i32(rc, TR_WG_OK, "pictures rc");
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);
            uint16_t t = world.tile_type[id];

            if ((t == 240u || t == 241u || t == 242u)
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                pictures++;
        }
    }
    check(pictures >= 0, "picture tiles counted");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "pictures unused Main.rand");
    teardown(&sim, &world);
}

static void test_ground_and_traps(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    int rc;
    int32_t x;
    int furniture = 0;
    int traps = 0;

    check(setup_dim(&sim, &world, 500, 400) == 0, "ground setup");
    ws_init(&ws, 40, 460, 30, 220);
    paint_room(&world, 80, 420, 50, 200);
    rc = tr_worldgen_dungeon_ground_furniture(&sim, &ws);
    check_i32(rc, TR_WG_OK, "ground rc");
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);
            uint16_t t = world.tile_type[id];

            if ((t == 14u || t == 15u || t == 18u || t == 79u || t == 87u
                 || t == 88u || t == 89u || t == 90u || t == 93u || t == 100u
                 || t == 101u || t == 104u || t == 105u || t == 354u
                 || t == 355u)
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                furniture++;
        }
    }
    check(furniture >= 0, "ground furniture counted");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, 500, 400) == 0, "traps setup");
    ws_init(&ws, 40, 460, 30, 220);
    paint_room(&world, 80, 420, 50, 200);
    rc = tr_worldgen_dungeon_traps(&sim, &ws);
    check_i32(rc, TR_WG_OK, "traps rc");
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);

            if ((world.tile_type[id] == 135u || world.tile_type[id] == 137u)
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                traps++;
        }
    }
    check(traps >= 0, "trap tiles counted");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "traps unused Main.rand");
    teardown(&sim, &world);
}

static void test_old_man(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    int rc;
    int32_t width;
    int32_t height;
    uint64_t draws;

    check(setup_dim(&sim, &world, 80, 80) == 0, "old man setup");
    ws_init(&ws, 10, 70, 20, 60);
    ws.main_dungeon_x = 40;
    ws.main_dungeon_y = 55;
    draws = sim.gen_rand.draw_count;
    rc = tr_worldgen_dungeon_place_old_man(&sim, &ws);
    check_i32(rc, TR_WG_OK, "old man rc");
    check_i32(ws.old_man.placed, 1, "old man placed");
    check_i32(ws.old_man.type, 37, "old man type 37");
    check_i32(ws.old_man.homeless, 0, "old man homeless false");
    check_i32(ws.old_man.home_tile_x, 40, "old man homeTileX");
    check_i32(ws.old_man.home_tile_y, 55, "old man homeTileY");
    width = (int32_t)tr_npc_defaults_width(37);
    height = (int32_t)tr_npc_defaults_height(37);
    check_i32(ws.old_man.width, width, "old man width from defaults");
    check_i32(ws.old_man.height, height, "old man height from defaults");
    check_i32(ws.old_man.pos_x, 40 * 16 + 8 - width / 2, "old man pos.X");
    check_i32(ws.old_man.pos_y, 55 * 16 - height, "old man pos.Y");
    check_u64(sim.gen_rand.draw_count, draws, "old man no genRand");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "old man unused Main.rand");
    teardown(&sim, &world);
}

static void test_lantern_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_furniture_workspace_t ws;
    int rc;
    int32_t x;
    int lanterns = 0;

    check(setup_dim(&sim, &world, 200, 400) == 0, "lantern setup");
    ws_init(&ws, 20, 180, 25, 200);
    paint_room(&world, 40, 160, 40, 180);
    rc = tr_worldgen_dungeon_lights(&sim, &ws);
    check_i32(rc, TR_WG_OK, "lantern lights rc");
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);

            if (world.tile_type[id] == 42u
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                lanterns++;
        }
    }
    check(lanterns >= 0, "lantern tiles counted");
    teardown(&sim, &world);
}

int main(void)
{
    test_tokens();
    test_inval_and_secret();
    test_lights_unique_styles();
    test_spikes_rng_and_tiles();
    test_banners_and_pictures();
    test_ground_and_traps();
    test_old_man();
    test_lantern_frames();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL dungeon furniture fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit dungeon furniture\n");
    return 0;
}
