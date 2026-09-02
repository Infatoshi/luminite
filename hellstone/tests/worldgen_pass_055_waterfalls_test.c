#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_055_waterfalls.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B055 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b055"
#define B056 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b056"
#define SIDECAR_055 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p055.json"

enum {
    SMALL_W = 64,
    SMALL_H = 64,
    SURF_Y = 24,
    ROCK_Y = 40,
    SEED = 12345,
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_SPIKE = 48,
    TR_TILE_OBSIDIAN_BRICK = 75,
    TR_TILE_LIVING_WOOD = 191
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

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active)
{
    size_t id = tr_tile_id(w, x, y);

    w->tile_type[id] = type;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits = active ? TR_STATE_ACTIVE : 0;
}

static int half_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_HALF_BLOCK) != 0;
}

static void set_half(tr_world_t *w, int32_t x, int32_t y, int on)
{
    size_t id = tr_tile_id(w, x, y);

    if (on)
        w->state[id].bits |= TR_STATE_HALF_BLOCK;
    else
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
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

static void test_allocators(void)
{
    char *body;

    check(scan_tokens(
              "hellstone/include/terraria/worldgen_pass_055_waterfalls.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_055_waterfalls.c") == 0,
          "body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_055_waterfalls.c");
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "10012") != NULL, "cites pass lambda");
        check(strstr(body, "51917") != NULL, "cites SolidTile");
        check(strstr(body, "59835") != NULL, "cites PoundTile");
        check(strstr(body, "59749") != NULL, "cites CanPoundTile");
        check(strstr(body, "tr_worldgen_solid_tile") != NULL,
              "uses SolidTile owner");
        check(strstr(body, "tr_worldgen_can_pound_tile") != NULL,
              "uses CanPoundTile owner");
        check(strstr(body, "INTEGRATE") != NULL, "marks PoundTile stand-in");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_055_waterfalls(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_ERR_INVAL,
              "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "dont_starve");
    teardown(&sim, &world);
}

static void place_first_loop_site(tr_world_t *w, int32_t x, int32_t y,
                                  uint16_t type)
{
    set_tile(w, x, y, type, 1);
    set_tile(w, x, y + 1, (uint16_t)TR_TILE_STONE, 1);
    set_tile(w, x - 1, y, 0, 0);
    set_tile(w, x + 1, y, 0, 0);
    w->liquid[tr_tile_id(w, x - 1, y)].amount = 255;
}

static void test_first_loop_pound(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t draws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "first setup");
    fill_all(&world, 0, 0);
    place_first_loop_site(&world, 30, 30, (uint16_t)TR_TILE_STONE);
    sim.tile_solid[TR_TILE_LIVING_WOOD] = 1;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_OK, "first pass");
    check(half_at(&world, 30, 30), "first loop PoundTile sets half");
    check(!half_at(&world, 30, 31), "below not pounded");
    check_i32((int32_t)sim.tile_solid[TR_TILE_LIVING_WOOD], 1,
              "tileSolid[191] restored");
    draws = sim.gen_rand.draw_count;
    check(draws >= 2, "first loop draws Next(8,20) twice");
    check_u64(sim.main_rand.draw_count, 0, "first loop Main unused");
    teardown(&sim, &world);
}

static void test_first_loop_skip_active_neighbor(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "skip setup");
    fill_all(&world, 0, 0);
    set_tile(&world, 30, 30, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 30, 31, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 29, 30, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 31, 30, 0, 0);
    world.liquid[tr_tile_id(&world, 31, 30)].amount = 255;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_OK, "skip pass");
    check(!half_at(&world, 30, 30), "active left skips first loop");
    check_u64(sim.gen_rand.draw_count, 0, "skip consumes no genRand");
    teardown(&sim, &world);
}

static void test_living_wood_not_solid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "wood setup");
    fill_all(&world, 0, 0);
    place_first_loop_site(&world, 30, 30, (uint16_t)TR_TILE_LIVING_WOOD);
    sim.tile_solid[TR_TILE_LIVING_WOOD] = 1;
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_OK, "wood pass");
    check(!half_at(&world, 30, 30), "living wood skipped while non-solid");
    check_u64(sim.gen_rand.draw_count, 0, "living wood consumes no genRand");
    check_i32((int32_t)sim.tile_solid[TR_TILE_LIVING_WOOD], 1,
              "living wood solid restored");
    teardown(&sim, &world);
}

static void test_second_loop_pound(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "second setup");
    fill_all(&world, 0, 0);
    set_tile(&world, 30, 30, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 30, 31, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 29, 30, (uint16_t)TR_TILE_STONE, 1);
    set_half(&world, 29, 30, 1);
    set_tile(&world, 28, 30, 0, 0);
    world.liquid[tr_tile_id(&world, 28, 30)].amount = 200;
    set_tile(&world, 31, 30, 0, 0);
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_OK, "second pass");
    check(half_at(&world, 30, 30), "second loop PoundTile sets half");
    check_u64(sim.gen_rand.draw_count, 0, "second loop has no genRand");
    teardown(&sim, &world);
}

static void test_spike_skipped(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "spike setup");
    fill_all(&world, 0, 0);
    set_tile(&world, 30, 30, (uint16_t)TR_TILE_SPIKE, 1);
    set_tile(&world, 30, 31, (uint16_t)TR_TILE_STONE, 1);
    set_tile(&world, 29, 30, (uint16_t)TR_TILE_STONE, 1);
    set_half(&world, 29, 30, 1);
    set_tile(&world, 28, 30, 0, 0);
    world.liquid[tr_tile_id(&world, 28, 30)].amount = 200;
    set_tile(&world, 31, 30, 0, 0);
    check_i32(tr_worldgen_pass_055_waterfalls(&sim), TR_WG_OK, "spike pass");
    check(!half_at(&world, 30, 30), "type 48 skips second loop");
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

static int parse_hex64(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    if (s == NULL || out == NULL)
        return -1;
    for (i = 0; i < 16; i++) {
        unsigned char c = (unsigned char)s[i];
        uint64_t nib;

        if (c >= '0' && c <= '9')
            nib = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nib = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nib = (uint64_t)(c - 'A' + 10);
        else
            return -1;
        v = (v << 4) | nib;
    }
    *out = v;
    return 0;
}

static int sidecar_gen_state(const char *path, uint64_t *draws, uint64_t *state,
                             uint64_t *digest)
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
    p = strstr(gen, "\"digest\":\"");
    if (p == NULL) {
        free(json);
        return -1;
    }
    p += 10;
    if (parse_hex64(p, digest) != 0) {
        free(json);
        return -1;
    }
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
    uint64_t want_digest;
    uint64_t got_state;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B055);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b055 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 55;
    rc = tr_worldgen_pass_055_waterfalls(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B056, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr,
                "exact_parity=0 match_rc=%d gen_draws=%llu gen_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sidecar_gen_state(SIDECAR_055, &want_draws, &want_state, &want_digest)
        != 0) {
        fprintf(stderr, "FAIL exact sidecar load\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    got_state = tr_rng_state_digest(&sim.gen_rand);
    if (sim.gen_rand.draw_count != want_draws || got_state != want_state
        || sim.gen_rand.oracle_digest != want_digest
        || sim.main_rand.draw_count != 0) {
        fprintf(stderr,
                "FAIL exact sidecar gen_draws=%llu want=%llu "
                "gen_state=%016llx want=%016llx oracle_digest=%016llx "
                "want=%016llx main_draws=%llu\n",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)want_draws,
                (unsigned long long)got_state,
                (unsigned long long)want_state,
                (unsigned long long)sim.gen_rand.oracle_digest,
                (unsigned long long)want_digest,
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx "
           "oracle_digest=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)got_state,
           (unsigned long long)sim.gen_rand.oracle_digest);
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    test_first_loop_pound();
    test_first_loop_skip_active_neighbor();
    test_living_wood_not_solid();
    test_second_loop_pound();
    test_spike_skipped();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit waterfalls pass 55\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}
