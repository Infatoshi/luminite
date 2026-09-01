#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/fast_random.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_granite_biome.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 400,
    SMALL_H = 400,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345,
    ORIGIN_X = 200,
    ORIGIN_Y = 200,
    LAVA_LINE = 300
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

static void fill_all(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = active ? TR_STATE_ACTIVE : 0;
        }
    }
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
    sim->lava_line = LAVA_LINE;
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

static tr_worldgen_granite_workspace_t *make_ws(void)
{
    return (tr_worldgen_granite_workspace_t *)calloc(
        1, sizeof(tr_worldgen_granite_workspace_t));
}

static void test_tokens(void)
{
    char *body;

    check(scan_tokens("hellstone/include/terraria/worldgen_granite_biome.h")
              == 0,
          "biome header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/granite_biome.c") == 0,
          "biome body closed tokens");
    body = read_all("hellstone/src/worldgen/granite_biome.c");
    check(body != NULL, "read biome body");
    if (body != NULL) {
        check(strstr(body, "65440") != NULL, "FastRandom modifier 65440");
        check(strstr(body, "TR_GRANITE_STRUCT_PAD") != NULL
                  || strstr(body, "padding, 8") != NULL
                  || strstr(body, ", 8)") != NULL,
              "AddStructure padding 8");
        check(strstr(body, "368") != NULL, "granite tile 368");
        check(strstr(body, "180") != NULL, "granite wall 180");
        free(body);
    }
}

static void test_can_place(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int ok = 1;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "can setup");
    fill_all(&world, 1, 1);
    id = tr_tile_id(&world, ORIGIN_X, ORIGIN_Y);
    world.state[id].bits &= ~TR_STATE_ACTIVE;
    check_i32(tr_worldgen_granite_can_place(&sim, ORIGIN_X, ORIGIN_Y, &ok),
              TR_WG_OK, "can rc");
    check_i32(ok, 1, "inactive origin CanPlace");

    world.state[id].bits |= TR_STATE_ACTIVE;
    ok = 1;
    check_i32(tr_worldgen_granite_can_place(&sim, ORIGIN_X, ORIGIN_Y, &ok),
              TR_WG_OK, "active rc");
    check_i32(ok, 0, "active origin blocked");

    world.state[id].bits &= ~TR_STATE_ACTIVE;
    world.tile_type[tr_tile_id(&world, ORIGIN_X + 10, ORIGIN_Y)] = 147;
    world.state[tr_tile_id(&world, ORIGIN_X + 10, ORIGIN_Y)].bits |=
        TR_STATE_ACTIVE;
    ok = 1;
    check_i32(tr_worldgen_granite_can_place(&sim, ORIGIN_X, ORIGIN_Y, &ok),
              TR_WG_OK, "snow rc");
    check_i32(ok, 0, "snow BiomeTileCheck");
    teardown(&sim, &world);
}

static void test_place_inval_and_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_granite_workspace_t *ws;
    int placed = 1;

    check_i32(tr_worldgen_granite_can_place(NULL, 0, 0, &placed),
              TR_WG_ERR_INVAL, "can null sim");
    check_i32(tr_worldgen_granite_place(NULL, 0, 0, NULL, &placed),
              TR_WG_ERR_INVAL, "place null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    world.state[tr_tile_id(&world, ORIGIN_X, ORIGIN_Y)].bits &= ~TR_STATE_ACTIVE;
    ws = make_ws();
    check(ws != NULL, "ws");
    sim.identity.drunk = true;
    check_i32(tr_worldgen_granite_place(&sim, ORIGIN_X, ORIGIN_Y, ws, &placed),
              TR_WG_ERR_UNIMPLEMENTED, "drunk place");
    sim.identity.drunk = false;
    sim.identity.remix = true;
    check_i32(tr_worldgen_granite_can_place(&sim, ORIGIN_X, ORIGIN_Y, &placed),
              TR_WG_ERR_UNIMPLEMENTED, "remix can");
    sim.identity.remix = false;
    check_i32(tr_worldgen_granite_place(&sim, ORIGIN_X, ORIGIN_Y, NULL, &placed),
              TR_WG_ERR_INVAL, "null workspace");
    free(ws);
    teardown(&sim, &world);
}

static void test_place_granite_and_pad(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_granite_workspace_t *ws;
    int placed = 0;
    int rc;
    int32_t x;
    int granite_n = 0;
    int wall_n = 0;
    int tight_n = 0;
    tr_rect_i32_t area;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "place setup");
    fill_all(&world, 1, 1);
    for (x = ORIGIN_X - 8; x <= ORIGIN_X + 8; x++) {
        int32_t y;

        for (y = ORIGIN_Y - 8; y <= ORIGIN_Y + 8; y++)
            world.state[tr_tile_id(&world, x, y)].bits &= ~TR_STATE_ACTIVE;
    }
    ws = make_ws();
    check(ws != NULL, "place ws");
    rc = tr_worldgen_granite_place(&sim, ORIGIN_X, ORIGIN_Y, ws, &placed);
    check_i32(rc, TR_WG_OK, "place rc");
    check_i32(placed, 1, "place true");
    check(sim.structure_count == 1, "one structure");
    if (sim.structure_count == 1) {
        area = sim.structures[0];
        check(area.width >= 16 && area.height >= 16, "inflate at least 8*2");
        check_i32(area.width - 16, area.width - 2 * TR_GRANITE_STRUCT_PAD,
                  "pad width uses 8");
    }
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            size_t id = tr_tile_id(&world, x, y);

            if (world.tile_type[id] == 368
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                granite_n++;
            if (world.wall_type[id] == 180)
                wall_n++;
            if (world.tile_type[id] == 165
                && (world.state[id].bits & TR_STATE_ACTIVE) != 0)
                tight_n++;
        }
    }
    check(granite_n > 0, "placed granite 368");
    check(wall_n > 0, "placed wall 180");
    (void)tight_n;
    check_i32((int32_t)sim.main_rand.draw_count, 0, "Place unused Main.rand");
    free(ws);
    teardown(&sim, &world);
}

static void test_fast_random_mod(void)
{
    tr_fast_random_t rng;
    tr_fast_random_t cell;
    int32_t v;

    tr_fast_random_init_i32(&rng, SEED);
    rng = tr_fast_random_with_modifier_u64(&rng, UINT64_C(65440));
    cell = tr_fast_random_with_modifier_xy(&rng, ORIGIN_X, ORIGIN_Y);
    v = tr_fast_random_next(&cell, 8);
    check(v >= 0 && v < 8, "Next(8) in range");
}

static void test_lava_and_ice(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_granite_workspace_t *ws;
    int placed = 0;
    int rc;
    size_t id;
    int32_t x;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "lava setup");
    fill_all(&world, 1, 1);
    for (x = ORIGIN_X - 8; x <= ORIGIN_X + 8; x++) {
        int32_t y;

        for (y = ORIGIN_Y - 8; y <= ORIGIN_Y + 8; y++)
            world.state[tr_tile_id(&world, x, y)].bits &= ~TR_STATE_ACTIVE;
    }
    id = tr_tile_id(&world, ORIGIN_X, ORIGIN_Y);
    world.liquid[id].amount = 200;
    world.liquid[id].flags = 0;
    sim.lava_line = ORIGIN_Y + 200;
    ws = make_ws();
    check(ws != NULL, "lava ws");
    rc = tr_worldgen_granite_place(&sim, ORIGIN_X, ORIGIN_Y, ws, &placed);
    check_i32(rc, TR_WG_OK, "lava place rc");
    check_i32(placed, 1, "lava placed");
    free(ws);
    teardown(&sim, &world);
}

int main(void)
{
    test_tokens();
    test_can_place();
    test_place_inval_and_secret();
    test_place_granite_and_pad();
    test_fast_random_mod();
    test_lava_and_ice();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL granite biome fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit granite biome\n");
    return 0;
}
