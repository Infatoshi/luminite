#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_098_settle_liquids_again.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_underworld_helpers.h"

#define B098 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b098"
#define B099 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b099"
#define SIDECAR_098 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p098.json"

enum {
    SMALL_W = 80,
    SMALL_H = 150,
    TR_TILE_OBSIDIAN = 56
};

static int g_fails;
static int g_exact_parity;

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

static const char *pick_path(const char *from_root, const char *from_hellstone)
{
    FILE *f;

    f = fopen(from_root, "rb");
    if (f != NULL) {
        fclose(f);
        return from_root;
    }
    return from_hellstone;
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

static void test_allocators(void)
{
    const char *h_pass;
    const char *c_pass;

    h_pass = pick_path(
        "hellstone/include/terraria/worldgen_pass_098_settle_liquids_again.h",
        "include/terraria/worldgen_pass_098_settle_liquids_again.h");
    c_pass = pick_path("hellstone/src/worldgen/pass_098_settle_liquids_again.c",
                       "src/worldgen/pass_098_settle_liquids_again.c");
    check(scan_tokens(h_pass) == 0, "header closed tokens");
    check(scan_tokens(c_pass) == 0, "body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;

    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_098_settle_liquids_again(NULL), TR_WG_ERR_INVAL,
              "null sim");
    check_i32(tr_worldgen_pass_098_settle_liquids_again(&sim), TR_WG_ERR_INVAL,
              "zero sim");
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
    id.effective_seed = 12345;
    id.worldfile_seed = 12345;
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
    sim->main_rock_layer = 80.0;
    sim->gen_world_surface = 20.0;
    sim->gen_rock_layer = 80.0;
    tr_rng_stream_seed(&sim->gen_rand, 12345);
    tr_rng_stream_seed(&sim->main_rand, 12345);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_098_settle_liquids_again(&sim),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_098_settle_liquids_again(&sim),
              TR_WG_ERR_UNIMPLEMENTED, "notTheBees");
    sim.identity.not_the_bees = false;
    teardown(&sim, &world);
}

static void test_liquid_merge_frames_hanging_moss(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;
    uint64_t calls0;
    int32_t x = 20;
    int32_t y = 20;

    /* Liquid.cs 1022 PlaceTile + SquareTileFrame of obsidian visits
     * neighboring moss 184. WorldGen.TileFrame 60472 draws Next(3). */
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "moss merge setup");
    sim.tile_solid[TR_TILE_OBSIDIAN] = 1;
    id = tr_tile_id(&world, x, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = 0;
    id = tr_tile_id(&world, x - 1, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    id = tr_tile_id(&world, x + 1, y - 1);
    world.tile_type[id] = 184;
    world.state[id].bits = TR_STATE_ACTIVE;
    world.state[id].frame_x = 0;
    world.state[id].frame_y = 0;
    id = tr_tile_id(&world, x + 1, y - 2);
    world.tile_type[id] = 179;
    world.state[id].bits = TR_STATE_ACTIVE;
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_underworld_liquid_check(&sim, x, y, 0), TR_WG_OK,
              "liquid merge next to moss");
    check(sim.gen_rand.draw_count > calls0, "moss merge draws");
    id = tr_tile_id(&world, x + 1, y - 1);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "hanging moss kept");
    id = tr_tile_id(&world, x, y);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "obsidian placed");
    check_i32((int32_t)world.tile_type[id], TR_TILE_OBSIDIAN, "merge type 56");
    teardown(&sim, &world);
}

static void test_good_world_obsidian(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "ftw setup");
    sim.tile_solid[TR_TILE_OBSIDIAN] = 0;
    sim.identity.for_the_worthy = true;
    rc = tr_worldgen_pass_098_settle_liquids_again(&sim);
    check_i32(rc, TR_WG_OK, "ftw settle");
    check(sim.tile_solid[TR_TILE_OBSIDIAN] != 0, "ftw tileSolid[56]");
    teardown(&sim, &world);
}

static void test_liquid_merge_keeps_plant_61_bloom(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;
    int32_t x = 20;
    int32_t y = 20;

    /* Liquid.cs 1022 PlaceTile + SquareTileFrame of obsidian visits a
     * neighboring type-61 plant. WorldGen.cs 59687 PlantCheck on 61-over-60
     * must keep bloom frameX 144. */
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "plant 61 merge setup");
    sim.tile_solid[TR_TILE_OBSIDIAN] = 1;
    id = tr_tile_id(&world, x, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = 0;
    id = tr_tile_id(&world, x - 1, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    id = tr_tile_id(&world, x + 1, y - 1);
    world.tile_type[id] = 61;
    world.state[id].bits = TR_STATE_ACTIVE;
    world.state[id].frame_x = 144;
    world.state[id].frame_y = 0;
    id = tr_tile_id(&world, x + 1, y);
    world.tile_type[id] = 60;
    world.state[id].bits = TR_STATE_ACTIVE;
    check_i32(tr_worldgen_underworld_liquid_check(&sim, x, y, 0), TR_WG_OK,
              "liquid merge next to plant 61");
    id = tr_tile_id(&world, x + 1, y - 1);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "plant 61 kept");
    check_i32((int32_t)world.tile_type[id], 61, "plant 61 type");
    check_i32((int32_t)world.state[id].frame_x, 144, "plant 61 bloom frame_x");
    id = tr_tile_id(&world, x, y);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "obsidian placed");
    check_i32((int32_t)world.tile_type[id], TR_TILE_OBSIDIAN, "merge type 56");
    teardown(&sim, &world);
}

static void test_liquid_merge_frames_hanging_moss(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;
    uint64_t calls0;
    int32_t x = 20;
    int32_t y = 20;

    /* Liquid.cs 1022 PlaceTile + SquareTileFrame of obsidian visits
     * neighboring moss 184. WorldGen.TileFrame 60472 draws Next(3). */
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "moss merge setup");
    sim.tile_solid[TR_TILE_OBSIDIAN] = 1;
    id = tr_tile_id(&world, x, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = 0;
    id = tr_tile_id(&world, x - 1, y);
    world.liquid[id].amount = 40;
    world.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    id = tr_tile_id(&world, x + 1, y - 1);
    world.tile_type[id] = 184;
    world.state[id].bits = TR_STATE_ACTIVE;
    world.state[id].frame_x = 0;
    world.state[id].frame_y = 0;
    id = tr_tile_id(&world, x + 1, y - 2);
    world.tile_type[id] = 179;
    world.state[id].bits = TR_STATE_ACTIVE;
    calls0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_underworld_liquid_check(&sim, x, y, 0), TR_WG_OK,
              "liquid merge next to moss");
    check(sim.gen_rand.draw_count > calls0, "moss merge draws");
    id = tr_tile_id(&world, x + 1, y - 1);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "hanging moss kept");
    id = tr_tile_id(&world, x, y);
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "obsidian placed");
    check_i32((int32_t)world.tile_type[id], TR_TILE_OBSIDIAN, "merge type 56");
    teardown(&sim, &world);
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    if (sim->verify) {
        (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls,
                                       TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls,
                                       TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int parse_hex64(const char *text, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    for (i = 0; i < 16; i++) {
        char ch = text[i];
        uint64_t d;

        if (ch >= '0' && ch <= '9')
            d = (uint64_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f')
            d = (uint64_t)(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F')
            d = (uint64_t)(ch - 'A' + 10);
        else
            return -1;
        v = (v << 4) | d;
    }
    *out = v;
    return 0;
}

static int sidecar_gen_state(const char *path, uint64_t *draws, uint64_t *state)
{
    char *json;
    const char *gen;
    const char *p;
    char *end;
    unsigned long long v;

    json = read_all(path);
    if (json == NULL)
        return -1;
    gen = strstr(json, "\"gen\":");
    if (gen == NULL) {
        free(json);
        return -1;
    }
    p = strstr(gen, "\"draws\":");
    if (p == NULL) {
        free(json);
        return -1;
    }
    p += 8;
    v = strtoull(p, &end, 10);
    if (end == p) {
        free(json);
        return -1;
    }
    *draws = (uint64_t)v;
    p = strstr(gen, "\"state\":\"");
    if (p == NULL) {
        free(json);
        return -1;
    }
    p += 9;
    if (parse_hex64(p, state) != 0) {
        free(json);
        return -1;
    }
    free(json);
    return 0;
}

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    uint64_t want_draws;
    uint64_t want_state;
    uint64_t got_state;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B098);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b098 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 98;

    rc = tr_worldgen_pass_098_settle_liquids_again(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B099, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d gen_draws=%llu "
                        "gen_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    if (sidecar_gen_state(SIDECAR_098, &want_draws, &want_state) != 0) {
        fprintf(stderr, "FAIL exact sidecar load\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    got_state = tr_rng_state_digest(&sim.gen_rand);
    if (sim.gen_rand.draw_count != want_draws || got_state != want_state
        || sim.main_rand.draw_count != 0) {
        fprintf(stderr, "FAIL exact sidecar gen_draws=%llu want=%llu "
                        "gen_state=%016llx want=%016llx main_draws=%llu\n",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)want_draws,
                (unsigned long long)got_state,
                (unsigned long long)want_state,
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)got_state);
    tr_worldgen_sim_free(&sim);
    return 1;
}

static int run_exact_driver(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B098);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b098 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 98, 99);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B099, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver match rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("driver_exact=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    int driver_ok;

    test_allocators();
    test_inval();
    test_secret();
    test_good_world_obsidian();
    test_liquid_merge_keeps_plant_61_bloom();
    test_liquid_merge_frames_hanging_moss();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit settle liquids again pass 98\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    if (!g_exact_parity)
        return 1;
    driver_ok = run_exact_driver();
    printf("driver_exact=%d\n", driver_ok);
    return driver_ok ? 0 : 1;
}
