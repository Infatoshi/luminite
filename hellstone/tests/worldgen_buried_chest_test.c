#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 80,
    SMALL_H = 400,
    SURF_Y = 20,
    ROCK_Y = 40,
    SEED = 12345,
    CX = 21,
    FLOOR_Y = 50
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
    sim->skip_framing_during_gen = true;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
    sim->lava_line = 70;
    sim->copper_bar = 20;
    sim->iron_bar = 22;
    sim->silver_bar = 21;
    sim->gold_bar = 19;
    sim->hell_chest_item_count = 5;
    sim->hell_chest_item[0] = 274;
    sim->hell_chest_item[1] = 220;
    sim->hell_chest_item[2] = 1123;
    sim->hell_chest_item[3] = 218;
    sim->hell_chest_item[4] = 3019;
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

static tr_worldgen_buried_chest_workspace_t *make_ws(void)
{
    return (tr_worldgen_buried_chest_workspace_t *)calloc(
        1, sizeof(tr_worldgen_buried_chest_workspace_t));
}

static void fill_air(tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = 0;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = 0;
        }
    }
}

static void set_solid(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
}

static void floor_strip(tr_world_t *w, int32_t y)
{
    int32_t x;

    for (x = 0; x < w->width; x++)
        set_solid(w, x, y, 1);
}

static int scan_helper_tokens(void)
{
    if (scan_tokens("include/terraria/worldgen_buried_chest.h") == 0
        && scan_tokens("src/worldgen/buried_chest.c") == 0)
        return 0;
    if (scan_tokens("hellstone/include/terraria/worldgen_buried_chest.h") == 0
        && scan_tokens("hellstone/src/worldgen/buried_chest.c") == 0)
        return 0;
    return 1;
}

static void test_tokens(void)
{
    check(scan_helper_tokens() == 0, "helper closed tokens");
}

static void test_inval_and_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int placed = 1;
    int32_t idx = 0;

    check_i32(tr_worldgen_place_chest(NULL, NULL, 0, 0, 21, 0, 0, &idx),
              TR_WG_ERR_INVAL, "place null sim");
    check_i32(tr_worldgen_add_buried_chest(NULL, NULL, 0, 0, 0, 0, -1, 0, 0,
                                           &placed),
              TR_WG_ERR_INVAL, "add null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    ws = make_ws();
    check(ws != NULL, "secret ws");
    sim.identity.drunk = true;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_ERR_UNIMPLEMENTED, "drunk add");
    sim.identity.drunk = false;
    sim.identity.remix = true;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_ERR_UNIMPLEMENTED, "remix add");
    sim.identity.remix = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_ERR_UNIMPLEMENTED, "ftw add");
    sim.identity.for_the_worthy = false;
    sim.identity.no_traps = true;
    check_i32(tr_worldgen_dungeon_special_chest_count(&sim, &idx),
              TR_WG_ERR_UNIMPLEMENTED, "no traps special count");
    sim.identity.no_traps = false;
    check_i32(tr_worldgen_place_chest(&sim, ws, CX, FLOOR_Y - 1, 99, 0, 0,
                                      &idx),
              TR_WG_ERR_UNIMPLEMENTED, "unknown chest tile");
    free(ws);
    teardown(&sim, &world);
}

static void test_find_create_slots(void)
{
    tr_worldgen_buried_chest_workspace_t *ws;
    int32_t a = 0;
    int32_t b = 0;
    int32_t c = 0;

    ws = make_ws();
    check(ws != NULL, "slot ws");
    check_i32(tr_worldgen_find_empty_chest(ws, 3, 4, &a), TR_WG_OK, "find rc");
    check_i32(a, 0, "first empty is 0");
    check_i32(tr_worldgen_create_chest(ws, 3, 4, -1, &a), TR_WG_OK, "create 0");
    check_i32(a, 0, "created 0");
    check_i32(ws->chests[0].x, 3, "chest x");
    check_i32(ws->chests[0].y, 4, "chest y");
    check_i32((int32_t)ws->chests[0].occupied, 1, "occupied");
    check_i32(tr_worldgen_find_empty_chest(ws, 3, 4, &b), TR_WG_OK,
              "dup find rc");
    check_i32(b, -1, "same coord is full");
    check_i32(tr_worldgen_create_chest(ws, 8, 9, -1, &c), TR_WG_OK, "create 1");
    check_i32(c, 1, "second slot");
    check_i32(tr_worldgen_create_chest(ws, 1, 1, 5, &a), TR_WG_OK, "explicit id");
    check_i32(a, 5, "id 5");
    check_i32(ws->chests[5].x, 1, "id5 x");
    free(ws);
}

static void test_place_chest_frames(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int32_t idx = -2;
    size_t id;
    int32_t x;
    int32_t y;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "place setup");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    ws = make_ws();
    check(ws != NULL, "place ws");
    x = 20;
    y = FLOOR_Y - 1;
    check_i32(tr_worldgen_place_chest(&sim, ws, x, y, 21, 0, 2, &idx),
              TR_WG_OK, "place rc");
    check_i32(idx, 0, "place slot 0");
    check_i32(ws->chests[0].x, x, "stored x is top-left x");
    check_i32(ws->chests[0].y, y - 1, "stored y is top-left y");
    id = tr_tile_id(&world, x, y - 1);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "tl active");
    check_i32((int32_t)world.tile_type[id], 21, "tl type 21");
    check_i32((int32_t)world.state[id].frame_x, 72, "tl frameX 36*2");
    check_i32((int32_t)world.state[id].frame_y, 0, "tl frameY 0");
    id = tr_tile_id(&world, x + 1, y - 1);
    check_i32((int32_t)world.state[id].frame_x, 90, "tr frameX 72+18");
    id = tr_tile_id(&world, x, y);
    check_i32((int32_t)world.state[id].frame_y, 18, "bl frameY 18");
    id = tr_tile_id(&world, x + 1, y);
    check_i32((int32_t)world.state[id].frame_x, 90, "br frameX");
    check_i32((int32_t)world.state[id].frame_y, 18, "br frameY");
    check_i32((int32_t)sim.gen_rand.draw_count, 0, "PlaceChest draws none");
    free(ws);
    teardown(&sim, &world);
}

static void test_place_blocked(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int32_t idx = 0;
    int near = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "block setup");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    ws = make_ws();
    check(ws != NULL, "block ws");
    set_solid(&world, 20, FLOOR_Y - 1, 1);
    check_i32(tr_worldgen_place_chest(&sim, ws, 20, FLOOR_Y - 1, 21, 0, 0,
                                      &idx),
              TR_WG_OK, "blocked rc");
    check_i32(idx, -1, "occupied cell fails");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    world.tile_type[tr_tile_id(&world, 20, FLOOR_Y)] = 138;
    world.state[tr_tile_id(&world, 20, FLOOR_Y)].bits = TR_STATE_ACTIVE;
    check_i32(tr_worldgen_place_chest(&sim, ws, 20, FLOOR_Y - 1, 21, 0, 0,
                                      &idx),
              TR_WG_OK, "boulder rc");
    check_i32(idx, -1, "boulder floor fails");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    check_i32(tr_worldgen_place_chest(&sim, ws, 20, FLOOR_Y - 1, 21, 0, 0,
                                      &idx),
              TR_WG_OK, "first ok");
    check(idx >= 0, "first placed");
    check_i32(tr_worldgen_near_other_chests(&sim, 20, FLOOR_Y - 2, &near),
              TR_WG_OK, "near rc");
    check_i32(near, 1, "near after place");
    check_i32(tr_worldgen_place_chest(&sim, ws, 22, FLOOR_Y - 1, 21, 1, 0,
                                      &idx),
              TR_WG_OK, "notNear rc");
    check_i32(idx, -1, "notNearOtherChests blocks");
    free(ws);
    teardown(&sim, &world);
}

static void test_add_buried_search_and_loot(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int placed = 0;
    uint64_t draws_a;
    uint64_t draws_b;
    int32_t prefix_a;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "add setup");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
    ws = make_ws();
    check(ws != NULL, "add ws");
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_OK, "add muramasa rc");
    check_i32(placed, 1, "placed muramasa");
    check_i32(ws->chests[0].occupied, 1, "slot occupied");
    check_i32(ws->chests[0].x, CX - 1, "chest top-left x");
    check_i32(ws->chests[0].y, FLOOR_Y - 2, "chest top-left y");
    check_i32(ws->chests[0].item[0].type, 155, "contain Muramasa");
    check(ws->chests[0].item[0].stack >= 1, "stack at least 1");
    check(sim.gen_rand.draw_count > 0, "loot consumed genRand");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "Main.rand unused");
    prefix_a = ws->chests[0].item[0].prefix;
    draws_a = sim.gen_rand.draw_count;
    check(prefix_a >= 0 && prefix_a < 85, "prefix in vanilla range");

    tr_worldgen_buried_chest_workspace_clear(ws);
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
    sim.generated_shadow_key = false;
    sim.hell_chest = 0;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    placed = 0;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_OK, "replay rc");
    check_i32(placed, 1, "replay placed");
    check_i32(ws->chests[0].item[0].prefix, prefix_a, "prefix deterministic");
    draws_b = sim.gen_rand.draw_count;
    check(draws_a == draws_b, "draw count deterministic");

    tr_worldgen_buried_chest_workspace_clear(ws);
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
    sim.generated_shadow_key = false;
    sim.hell_chest = 0;
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    placed = 0;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 327, 0, 0, 0, 0,
                                           &placed),
              TR_WG_OK, "gold key rc");
    check_i32(placed, 1, "gold key placed");
    check_i32(ws->chests[0].item[0].type, 327, "contain gold key");
    check_i32(ws->chests[0].item[0].prefix, 0, "stackable no prefix");
    {
        int32_t seed;
        int muramasa_hit = 0;
        int gold_prefixed = 0;

        for (seed = 1; seed <= 32; seed++) {
            tr_worldgen_buried_chest_workspace_clear(ws);
            fill_air(&world);
            floor_strip(&world, FLOOR_Y);
            world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
            sim.generated_shadow_key = false;
            sim.hell_chest = 0;
            tr_rng_stream_seed(&sim.gen_rand, seed);
            placed = 0;
            check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2,
                                                   0, 0, &placed),
                      TR_WG_OK, "seed muramasa");
            if (placed && ws->chests[0].item[0].prefix != 0)
                muramasa_hit++;
            tr_worldgen_buried_chest_workspace_clear(ws);
            fill_air(&world);
            floor_strip(&world, FLOOR_Y);
            world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
            sim.generated_shadow_key = false;
            tr_rng_stream_seed(&sim.gen_rand, seed);
            placed = 0;
            check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 327, 0, 0,
                                                   0, 0, &placed),
                      TR_WG_OK, "seed gold key");
            if (placed && ws->chests[0].item[0].prefix != 0)
                gold_prefixed++;
        }
        check(muramasa_hit > 0, "Muramasa Prefix(-1) rolls a prefix");
        check_i32(gold_prefixed, 0, "Golden Key never rolls a prefix");
    }
    free(ws);
    teardown(&sim, &world);
}

static void test_shadow_key_and_point(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int placed = 0;
    int32_t s;
    int has_shadow = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "shadow setup");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    world.wall_type[tr_tile_id(&world, CX, FLOOR_Y)] = 7;
    ws = make_ws();
    check(ws != NULL, "shadow ws");
    check_i32(sim.generated_shadow_key ? 1 : 0, 0, "shadow start false");
    check_i32(tr_worldgen_add_buried_chest_point(&sim, ws, CX, 10, 155, 0, 2,
                                                 &placed),
              TR_WG_OK, "point overload");
    check_i32(placed, 1, "point placed");
    for (s = 0; s < TR_WG_CHEST_ITEMS; s++) {
        if (ws->chests[0].item[s].type == 329)
            has_shadow = 1;
    }
    check(has_shadow == 1, "first dungeon chest gets shadow key 329");
    check(sim.generated_shadow_key, "generatedShadowKey set");
    free(ws);
    teardown(&sim, &world);
}

static void test_dungeon_tables(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_chest_spec_t spec;
    int32_t count = 0;
    int32_t num92;
    int32_t contain = 0;
    int32_t style = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "table setup");
    check_i32(tr_worldgen_dungeon_special_chest_count(&sim, &count), TR_WG_OK,
              "count rc");
    check_i32(count, 5, "standard special count 5");
    check_i32(tr_worldgen_dungeon_special_chest_spec(&sim, 0, &spec), TR_WG_OK,
              "spec0");
    check_i32((int32_t)spec.chest_tile_type, 21, "spec0 type");
    check_i32(spec.style, 23, "spec0 style Piranha Gun");
    check_i32(spec.contain, 1156, "spec0 1156");
    sim.crimson = false;
    check_i32(tr_worldgen_dungeon_special_chest_spec(&sim, 1, &spec), TR_WG_OK,
              "spec1 corrupt");
    check_i32(spec.style, 24, "corrupt style 24");
    check_i32(spec.contain, 1571, "corrupt 1571");
    sim.crimson = true;
    check_i32(tr_worldgen_dungeon_special_chest_spec(&sim, 1, &spec), TR_WG_OK,
              "spec1 crimson");
    check_i32(spec.style, 25, "crimson style 25");
    check_i32(spec.contain, 1569, "crimson 1569");
    check_i32(tr_worldgen_dungeon_special_chest_spec(&sim, 4, &spec), TR_WG_OK,
              "spec4");
    check_i32((int32_t)spec.chest_tile_type, 467, "desert tiger Containers2");
    check_i32(spec.style, 13, "style 13");
    check_i32(spec.contain, 4607, "4607");
    check_i32(tr_worldgen_dungeon_special_chest_spec(&sim, 5, &spec),
              TR_WG_ERR_RANGE, "index 5 closed");

    num92 = 1;
    check_i32(tr_worldgen_dungeon_room_chest_spec(&sim, &num92, 80.0, &contain,
                                                  &style),
              TR_WG_OK, "room skip 1");
    check_i32(num92, 2, "num92 advanced to 2");
    check_i32(contain, 155, "first unique Muramasa");
    check_i32(style, 2, "gold chest style 2");
    num92 = 4;
    check_i32(tr_worldgen_dungeon_room_chest_spec(&sim, &num92, 80.0, &contain,
                                                  &style),
              TR_WG_OK, "room 4");
    check_i32(contain, 157, "aqua scepter standard");
    num92 = 8;
    check_i32(tr_worldgen_dungeon_room_chest_spec(&sim, &num92, 80.0, &contain,
                                                  &style),
              TR_WG_OK, "room 8");
    check_i32(contain, 327, "golden key");
    check_i32(style, 0, "wooden style");
    num92 = 9;
    check_i32(tr_worldgen_dungeon_room_chest_spec(&sim, &num92, 80.0, &contain,
                                                  &style),
              TR_WG_OK, "room default");
    check_i32(contain, 164, "handgun default");
    check_i32(num92, 0, "num92 reset");
    num92 = 2;
    check_i32(tr_worldgen_dungeon_room_chest_spec(&sim, &num92, 10.0, &contain,
                                                  &style),
              TR_WG_OK, "surface room");
    check_i32(contain, 327, "surface forces gold key");
    check_i32(style, 0, "surface wooden");
    teardown(&sim, &world);
}

static void test_search_miss_and_shimmer(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_buried_chest_workspace_t *ws;
    int placed = 1;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "miss setup");
    fill_air(&world);
    ws = make_ws();
    check(ws != NULL, "miss ws");
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_OK, "no floor rc");
    check_i32(placed, 0, "no solid returns false");
    fill_air(&world);
    floor_strip(&world, FLOOR_Y);
    id = tr_tile_id(&world, CX, 12);
    world.liquid[id].flags = (uint8_t)TR_LIQUID_SHIMMER;
    placed = 1;
    check_i32(tr_worldgen_add_buried_chest(&sim, ws, CX, 10, 155, 0, 2, 0, 0,
                                           &placed),
              TR_WG_OK, "shimmer rc");
    check_i32(placed, 0, "shimmer aborts");
    free(ws);
    teardown(&sim, &world);
}

int main(void)
{
    test_tokens();
    test_inval_and_secret();
    test_find_create_slots();
    test_place_chest_frames();
    test_place_blocked();
    test_add_buried_search_and_loot();
    test_shadow_key_and_point();
    test_dungeon_tables();
    test_search_miss_and_shimmer();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL buried chest fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit buried chest\n");
    return 0;
}
