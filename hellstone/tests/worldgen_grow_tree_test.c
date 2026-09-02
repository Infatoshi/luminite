#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/checkpoint.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_sim.h"

#define B029 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b029"
#define B030 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b030"
#define B039 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b039"
#define B040 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b040"
/* b040 is the Shimmer after-boundary used as a read-only gem-tree fixture. */

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    GROUND_Y = 40,
    TREE_X = 21,
    SEED = 12345,
    CALL_CAP = 65536,
    ARENA_BYTES = 768 * 1024 * 1024,
    FRAME_X = 174,
    FRAME_Y = 1075
};

static int g_fails;
static int g_exact_parity;
static tr_rng_call_t g_calls[CALL_CAP];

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
        || strstr(code, "mmap") != NULL) {
        fprintf(stderr, "FAIL allocator token in %s\n", path);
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
            w->state[id].frame_x = (int16_t)-1;
            w->state[id].frame_y = (int16_t)-1;
            w->state[id].bits = 0;
        }
    }
}

static void set_solid(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
    w->state[id].frame_x = (int16_t)-1;
    w->state[id].frame_y = (int16_t)-1;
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
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 30.0;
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

static void plant_ash_row(tr_world_t *w)
{
    int32_t x;

    fill_air(w);
    for (x = TREE_X - 2; x <= TREE_X + 2; x++) {
        set_solid(w, x, GROUND_Y, (uint16_t)TR_WG_TILE_ASH_GRASS);
        set_solid(w, x, GROUND_Y + 1, (uint16_t)TR_WG_TILE_ASH);
        set_solid(w, x, GROUND_Y + 2, (uint16_t)TR_WG_TILE_OBSIDIAN);
    }
}

static void test_allocators(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_grow_tree.h") == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/grow_tree.c") == 0,
          "body closed tokens");
}

static void test_profiles_and_predicates(void)
{
    check_i32(tr_worldgen_grow_tree_profile_ash.tree_tile_type, 634, "ash type");
    check_i32(tr_worldgen_grow_tree_profile_ash.tree_height_min, 7, "ash min");
    check_i32(tr_worldgen_grow_tree_profile_ash.tree_height_max, 12, "ash max");
    check_i32(tr_worldgen_grow_tree_profile_ash.tree_top_padding_needed, 4,
              "ash pad");
    check_i32((int32_t)tr_worldgen_grow_tree_profile_ash.sapling_tile_type, 20,
              "ash sapling");
    check_i32(tr_worldgen_grow_tree_profile_gem_topaz.tree_tile_type, 583,
              "topaz");
    check_i32(tr_worldgen_grow_tree_profile_gem_amethyst.tree_tile_type, 584,
              "amethyst");
    check_i32(tr_worldgen_grow_tree_profile_gem_sapphire.tree_tile_type, 585,
              "sapphire");
    check_i32(tr_worldgen_grow_tree_profile_gem_emerald.tree_tile_type, 586,
              "emerald");
    check_i32(tr_worldgen_grow_tree_profile_gem_ruby.tree_tile_type, 587, "ruby");
    check_i32(tr_worldgen_grow_tree_profile_gem_diamond.tree_tile_type, 588,
              "diamond");
    check_i32(tr_worldgen_grow_tree_profile_gem_amber.tree_tile_type, 589,
              "amber");
    check_i32(tr_worldgen_ash_tree_ground_test(633), 1, "ash ground 633");
    check_i32(tr_worldgen_ash_tree_ground_test(57), 0, "ash ground 57");
    check_i32(tr_worldgen_ash_tree_ground_test(-1), 0, "ash ground neg");
    check_i32(tr_worldgen_default_tree_wall_test(0), 1, "wall 0 plants");
    check_i32(tr_worldgen_is_tile_type_fit_for_tree(633), 1, "fit 633");
    check_i32(tr_worldgen_is_tile_type_fit_for_tree(57), 0, "fit 57");
    check_i32(tr_worldgen_gem_tree_ground_test(1), 1, "gem stone");
}

static void test_inval_and_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int grown = 2;

    check_i32(tr_worldgen_try_growing_tree_by_type(NULL, 634, 0, 0, &grown),
              TR_WG_ERR_INVAL, "null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    plant_ash_row(&world);
    sim.identity.remix = true;
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 634, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 634, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 5, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_ERR_UNIMPLEMENTED, "growtree type 5");
    grown = 2;
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 999, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_OK, "unknown type ok");
    check_i32(grown, 0, "unknown grown 0");
    teardown(&sim, &world);
}

static void test_empty_tile_check(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int ok = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "empty setup");
    fill_air(&world);
    check_i32(tr_worldgen_empty_tile_check(&sim, 10, 14, 10, 20, 20, &ok),
              TR_WG_OK, "empty call");
    check_i32(ok, 1, "empty air true");
    set_solid(&world, 12, 15, 1);
    check_i32(tr_worldgen_empty_tile_check(&sim, 10, 14, 10, 20, 20, &ok),
              TR_WG_OK, "blocked call");
    check_i32(ok, 0, "stone blocks ignore 20");
    check_i32(tr_worldgen_empty_tile_check(&sim, -1, 14, 10, 20, 20, &ok),
              TR_WG_OK, "neg x");
    check_i32(ok, 0, "neg x false");
    teardown(&sim, &world);
}

static int tile_is_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            if (tile_is_active(w, id) && w->tile_type[id] == type)
                n++;
        }
    }
    return n;
}

static void test_grow_ash_synthetic(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int grown = 0;
    int trees;
    int32_t y;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "ash setup");
    plant_ash_row(&world);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "ash verify");
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 634, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_OK, "ash grow rc");
    check_i32(grown, 1, "ash grown");
    trees = count_type(&world, (uint16_t)TR_WG_TILE_ASH_TREE);
    check(trees >= 7 && trees <= 40, "ash tree tiles in height range");
    check(sim.gen_rand.draw_count > 0, "ash draws");
    for (y = GROUND_Y - 12; y < GROUND_Y; y++) {
        id = tr_tile_id(&world, TREE_X, y);
        if ((world.state[id].bits & TR_STATE_ACTIVE) != 0
            && world.tile_type[id] == (uint16_t)TR_WG_TILE_ASH_TREE) {
            check(world.state[id].frame_x != (int16_t)-1, "trunk frame_x set");
            check(world.state[id].frame_y != (int16_t)-1, "trunk frame_y set");
        }
    }
    id = tr_tile_id(&world, TREE_X, GROUND_Y + 1);
    check(world.tile_type[id] == (uint16_t)TR_WG_TILE_ASH, "ash below remains");
    check(world.state[id].frame_x != (int16_t)-1, "ash 57 framed after range");
    id = tr_tile_id(&world, TREE_X, GROUND_Y + 2);
    check(world.tile_type[id] == (uint16_t)TR_WG_TILE_OBSIDIAN, "obsidian below");
    check(world.state[id].frame_x != (int16_t)-1, "obsidian 56 framed");
    teardown(&sim, &world);
}

static void test_grow_gem_synthetic(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int grown = 0;
    int32_t x;
    int trees;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "gem setup");
    fill_air(&world);
    for (x = TREE_X - 2; x <= TREE_X + 2; x++)
        set_solid(&world, x, GROUND_Y, 1);
    check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 583, TREE_X, GROUND_Y,
                                                   &grown),
              TR_WG_OK, "gem grow rc");
    check_i32(grown, 1, "gem grown");
    trees = count_type(&world, 583);
    check(trees >= 7, "topaz tiles");
    teardown(&sim, &world);
}

static void test_frame_ash_obsidian_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x;
    int32_t y;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "frame setup");
    fill_air(&world);
    for (x = 18; x <= 24; x++) {
        for (y = 38; y <= 44; y++)
            set_solid(&world, x, y, (uint16_t)TR_WG_TILE_ASH);
    }
    check_i32(tr_worldgen_tile_frame_obsidian_ash(&sim, 21, 41, 0), TR_WG_OK,
              "frame 57");
    id = tr_tile_id(&world, 21, 41);
    check_i32((int32_t)world.state[id].frame_x, 18, "interior ash frame_x");
    check_i32((int32_t)world.state[id].frame_y, 18, "interior ash frame_y");
    fill_air(&world);
    for (x = 18; x <= 24; x++) {
        for (y = 38; y <= 44; y++)
            set_solid(&world, x, y, (uint16_t)TR_WG_TILE_OBSIDIAN);
    }
    check_i32(tr_worldgen_tile_frame_obsidian_ash(&sim, 21, 41, 0), TR_WG_OK,
              "frame 56");
    id = tr_tile_id(&world, 21, 41);
    check(world.state[id].frame_x != (int16_t)-1, "obsidian frame not 65535");
    check_i32((int32_t)world.state[id].frame_x, 18, "interior obsidian frame_x");
    teardown(&sim, &world);
}

static void copy_tile(tr_world_t *dst, const tr_world_t *src, int32_t x,
                      int32_t y)
{
    size_t sid;
    size_t did;

    sid = tr_tile_id(src, x, y);
    did = tr_tile_id(dst, x, y);
    dst->tile_type[did] = src->tile_type[sid];
    dst->wall_type[did] = src->wall_type[sid];
    dst->liquid[did] = src->liquid[sid];
    dst->visibility[did] = src->visibility[sid];
    dst->state[did] = src->state[sid];
}

static int load_ck(const char *path, void *mem, tr_ck_arena_t *arena,
                   tr_checkpoint_t *ck)
{
    char err[256];
    int rc;

    memset(mem, 0, 1);
    tr_ck_arena_init(arena, mem, ARENA_BYTES);
    tr_checkpoint_init(ck);
    rc = tr_checkpoint_load(path, arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL checkpoint %s: %s (%s)\n", path,
                tr_ck_strerror(rc), err);
        return -1;
    }
    return 0;
}

static int tile_active_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void test_b029_ash_neighborhood(void)
{
    void *mem;
    tr_ck_arena_t arena;
    tr_checkpoint_t ck29;
    tr_checkpoint_t ck30;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x;
    int32_t y;
    size_t id;
    int grown = 0;
    int found_ash = 0;
    int32_t ax = -1;
    int32_t ay = -1;
    int32_t gx = -1;
    int32_t gy = -1;
    int rc;

    mem = malloc(ARENA_BYTES);
    if (mem == NULL) {
        fprintf(stderr, "FAIL arena alloc\n");
        g_fails++;
        return;
    }
    if (load_ck(B029, mem, &arena, &ck29) != 0) {
        free(mem);
        g_fails++;
        return;
    }
    check(ck29.world.width > FRAME_X && ck29.world.height > FRAME_Y,
          "b029 dims");
    id = tr_tile_id(&ck29.world, FRAME_X, FRAME_Y);
    fprintf(stderr, "b029 174,1075 type=%u active=%d frame_x=%d frame_y=%d\n",
            (unsigned)ck29.world.tile_type[id],
            tile_active_bits(&ck29.world, FRAME_X, FRAME_Y),
            (int)ck29.world.state[id].frame_x,
            (int)ck29.world.state[id].frame_y);

    ax = FRAME_X;
    ay = FRAME_Y;
    gx = FRAME_X;
    gy = FRAME_Y;
    found_ash = 1;
    check(setup_dim(&sim, &world, ck29.world.width, ck29.world.height) == 0,
          "b029 sim");
    {
        int32_t x0 = ax - 8;
        int32_t y0 = ay - 16;
        int32_t x1 = ax + 8;
        int32_t y1 = ay + 8;

        fill_air(&world);
        if (x0 < 0)
            x0 = 0;
        if (y0 < 0)
            y0 = 0;
        if (x1 >= world.width)
            x1 = world.width - 1;
        if (y1 >= world.height)
            y1 = world.height - 1;
        for (x = x0; x <= x1; x++) {
            for (y = y0; y <= y1; y++)
                copy_tile(&world, &ck29.world, x, y);
        }
        for (x = ax - 3; x <= ax + 3; x++) {
            for (y = ay; y <= ay + 3; y++)
                set_solid(&world, x, y, (uint16_t)TR_WG_TILE_ASH);
        }
        rc = tr_worldgen_tile_frame_obsidian_ash(&sim, ax, ay + 2, 0);
        check_i32(rc, TR_WG_OK, "frame b029 neighborhood ash 57");
        id = tr_tile_id(&world, ax, ay + 2);
        check(world.state[id].frame_x != (int16_t)-1,
              "framed ash not 65535");
        check_i32((int32_t)world.state[id].frame_x, 18,
                  "interior ash frame_x 18");
        check_i32((int32_t)world.state[id].frame_y, 18,
                  "interior ash frame_y 18");
        fprintf(stderr, "framed b029 ash x=%d y=%d frame=%d,%d\n", (int)ax,
                (int)(ay + 2), (int)world.state[id].frame_x,
                (int)world.state[id].frame_y);
    }

    tr_checkpoint_release(&ck29);
    tr_ck_arena_reset(&arena);
    if (load_ck(B030, mem, &arena, &ck30) != 0) {
        teardown(&sim, &world);
        free(mem);
        g_fails++;
        return;
    }
    {
        size_t id30 = tr_tile_id(&ck30.world, FRAME_X, FRAME_Y);

        fprintf(stderr, "b030 174,1075 type=%u frame_x=%d frame_y=%d\n",
                (unsigned)ck30.world.tile_type[id30],
                (int)ck30.world.state[id30].frame_x,
                (int)ck30.world.state[id30].frame_y);
        check_i32((int32_t)ck30.world.state[id30].frame_x, 0,
                  "oracle 174,1075 frame_x is 0");
        if (ax >= 0) {
            size_t ida = tr_tile_id(&ck30.world, ax, ay);

            if (ck30.world.tile_type[ida] == (uint16_t)TR_WG_TILE_ASH
                && tile_active_bits(&ck30.world, ax, ay)) {
                size_t idw = tr_tile_id(&world, ax, ay);

                check_i32((int32_t)world.state[idw].frame_x,
                          (int32_t)ck30.world.state[ida].frame_x,
                          "oracle ash frame_x");
                check_i32((int32_t)world.state[idw].frame_y,
                          (int32_t)ck30.world.state[ida].frame_y,
                          "oracle ash frame_y");
            }
        }
    }

    tr_checkpoint_release(&ck30);
    tr_ck_arena_reset(&arena);
    if (load_ck(B029, mem, &arena, &ck29) != 0) {
        teardown(&sim, &world);
        free(mem);
        g_fails++;
        return;
    }
    if (found_ash) {
        int32_t x0 = gx - 6;
        int32_t y0 = gy - 20;
        int32_t x1 = gx + 6;
        int32_t y1 = gy + 4;
        int trees;

        fill_air(&world);
        if (x0 < 0)
            x0 = 0;
        if (y0 < 0)
            y0 = 0;
        if (x1 >= world.width)
            x1 = world.width - 1;
        if (y1 >= world.height)
            y1 = world.height - 1;
        for (x = x0; x <= x1; x++) {
            for (y = y0; y <= y1; y++)
                copy_tile(&world, &ck29.world, x, y);
        }
        for (x = gx - 2; x <= gx + 2; x++) {
            for (y = gy - 20; y < gy; y++) {
                size_t cid;

                if (x < 0 || y < 0 || x >= world.width || y >= world.height)
                    continue;
                cid = tr_tile_id(&world, x, y);
                world.tile_type[cid] = 0;
                world.wall_type[cid] = 0;
                world.liquid[cid].amount = 0;
                world.state[cid].bits = 0;
                world.state[cid].frame_x = (int16_t)-1;
                world.state[cid].frame_y = (int16_t)-1;
            }
        }
        set_solid(&world, gx - 1, gy, (uint16_t)TR_WG_TILE_ASH_GRASS);
        set_solid(&world, gx, gy, (uint16_t)TR_WG_TILE_ASH_GRASS);
        set_solid(&world, gx + 1, gy, (uint16_t)TR_WG_TILE_ASH_GRASS);
        set_solid(&world, gx, gy + 1, (uint16_t)TR_WG_TILE_ASH);
        tr_rng_stream_seed(&sim.gen_rand, SEED);
        grown = 0;
        check_i32(tr_worldgen_try_growing_tree_by_type(&sim, 634, gx, gy,
                                                       &grown),
                  TR_WG_OK, "grow on b029 neighborhood");
        check_i32(grown, 1, "b029 neighborhood grew");
        trees = 0;
        for (y = gy - 16; y < gy; y++) {
            if (y < 0)
                continue;
            id = tr_tile_id(&world, gx, y);
            if ((world.state[id].bits & TR_STATE_ACTIVE) != 0
                && world.tile_type[id] == (uint16_t)TR_WG_TILE_ASH_TREE) {
                trees++;
                check(world.state[id].frame_x != (int16_t)-1,
                      "b029 tree frame_x");
            }
        }
        check(trees >= 7, "b029 tree height tiles");
        fprintf(stderr, "b029 grow site x=%d y=%d trees=%d draws=%llu\n",
                (int)gx, (int)gy, trees,
                (unsigned long long)sim.gen_rand.draw_count);
    }
    tr_checkpoint_release(&ck29);
    teardown(&sim, &world);
    free(mem);
}

static void test_b039_gem_ground(void)
{
    void *mem;
    tr_ck_arena_t arena;
    tr_checkpoint_t ck;
    int32_t x;
    int32_t y;
    int found = 0;

    mem = malloc(ARENA_BYTES);
    if (mem == NULL) {
        g_fails++;
        return;
    }
    if (load_ck(B039, mem, &arena, &ck) != 0) {
        free(mem);
        g_fails++;
        return;
    }
    for (x = 10; x < ck.world.width - 10 && !found; x++) {
        for (y = 10; y < ck.world.height - 10; y++) {
            size_t id = tr_tile_id(&ck.world, x, y);

            if (tr_worldgen_gem_tree_ground_test((int32_t)ck.world.tile_type[id])
                && (ck.world.state[id].bits & TR_STATE_ACTIVE) != 0)
                found = 1;
        }
    }
    check(found, "b039 has gem ground");
    tr_checkpoint_release(&ck);
    tr_ck_arena_reset(&arena);
    if (load_ck(B040, mem, &arena, &ck) != 0) {
        free(mem);
        g_fails++;
        return;
    }
    found = 0;
    for (x = 10; x < ck.world.width - 10 && !found; x++) {
        for (y = 10; y < ck.world.height - 10; y++) {
            size_t id = tr_tile_id(&ck.world, x, y);
            uint16_t t = ck.world.tile_type[id];

            if ((ck.world.state[id].bits & TR_STATE_ACTIVE) != 0 && t >= 583
                && t <= 589)
                found = 1;
        }
    }
    check(found, "b040 has gem tree tiles");
    tr_checkpoint_release(&ck);
    free(mem);
}

int main(void)
{
    test_allocators();
    test_profiles_and_predicates();
    test_inval_and_secret();
    test_empty_tile_check();
    test_frame_ash_obsidian_unit();
    test_grow_ash_synthetic();
    test_grow_gem_synthetic();
    test_b029_ash_neighborhood();
    test_b039_gem_ground();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen grow_tree %d\n", g_fails);
        return 1;
    }
    printf("PASS unit grow_tree helper; exact_parity=%d\n", g_exact_parity);
    return 0;
}
