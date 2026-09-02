#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_041_pyramids.h"
#include "terraria/worldgen_sim.h"

#define B041 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b041"
#define B042 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b042"
#define SIDECAR_041 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p041.json"

enum {
    SMALL_W = 800,
    SMALL_H = 200,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345,
    TR_TILE_SAND = 53
};

#ifdef PASS041_WRAP_ONLY

int __real_tr_worldgen_run_range(tr_worldgen_sim_t *sim, int32_t start,
                                 int32_t end);
int __real_tr_worldgen_pass_supported(int32_t id);

int __wrap_tr_worldgen_pass_supported(int32_t id)
{
    if (id == 41)
        return 1;
    return __real_tr_worldgen_pass_supported(id);
}

int __wrap_tr_worldgen_run_range(tr_worldgen_sim_t *sim, int32_t start,
                                 int32_t end)
{
    int32_t seed;

    if (start == 41 && end == 42) {
        if (sim == NULL)
            return TR_WG_ERR_INVAL;
        seed = sim->identity.effective_seed;
        if (sim->verify) {
            (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls,
                                           TR_WG_RNG_CALL_CAP);
            (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls,
                                           TR_WG_RNG_CALL_CAP);
        }
        tr_rng_stream_seed(&sim->gen_rand, seed);
        tr_rng_stream_seed(&sim->main_rand, seed);
        sim->last_pass_id = 41;
        return tr_worldgen_pass_041_pyramids(sim);
    }
    return __real_tr_worldgen_run_range(sim, start, end);
}

#else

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
        || strstr(code, "mmap") != NULL || strstr(code, "free") != NULL) {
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

static void fill_sand_surface(tr_world_t *w, int32_t surf)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = (y >= surf) ? (uint16_t)TR_TILE_SAND : (uint16_t)0;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = (y >= surf) ? TR_STATE_ACTIVE : 0;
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
    sim->dungeon_side = 1;
    sim->dungeon_x = width / 4;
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

    check(scan_tokens("hellstone/include/terraria/worldgen_pass_041_pyramids.h")
              == 0,
          "pass header closed tokens");
    check(scan_tokens("hellstone/include/terraria/worldgen_pyramid.h") == 0,
          "pyramid header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_041_pyramids.c") == 0,
          "pass body closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pyramid.c") == 0,
          "pyramid body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_041_pyramids.c");
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "9196") != NULL, "cites pass lambda");
        check(strstr(body, "tr_worldgen_pyramid") != NULL, "calls Pyramid");
        check(strstr(body, "num_pyr") != NULL, "reads GenVars.numPyr");
        check(strstr(body, "dungeon_side") != NULL, "reads dungeonSide");
        free(body);
    }
    body = read_all("hellstone/src/worldgen/pyramid.c");
    check(body != NULL, "read pyramid body");
    if (body != NULL) {
        check(strstr(body, "16127") != NULL, "cites Pyramid");
        check(strstr(body, "tr_worldgen_add_buried_chest") != NULL,
              "uses AddBuriedChest");
        check(strstr(body, "tr_worldgen_square_wall_frame") != NULL,
              "uses SquareWallFrame");
        check(strstr(body, "INTEGRATE") != NULL, "marks helper stand-ins");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed;

    check_i32(tr_worldgen_pass_041_pyramids(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_ERR_INVAL, "zero sim");
    check_i32(tr_worldgen_pyramid(NULL, 0, 0, &placed), TR_WG_ERR_INVAL,
              "null pyramid sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_sand_surface(&world, SURF_Y);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_ERR_INVAL, "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_sand_surface(&world, SURF_Y);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "tenth");
    teardown(&sim, &world);
}

static void test_empty_sites(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "empty setup");
    fill_sand_surface(&world, SURF_Y);
    sim.num_pyr = 0;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_OK, "zero sites");
    check_u64(sim.gen_rand.draw_count, 0, "zero sites no gen draws");
    check_u64(sim.main_rand.draw_count, 0, "zero sites no main draws");
    teardown(&sim, &world);
}

static void test_pyramid_reject_brick(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;
    int placed;
    uint64_t draws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "reject setup");
    fill_sand_surface(&world, SURF_Y);
    id = tr_tile_id(&world, 400, SURF_Y);
    world.tile_type[id] = (uint16_t)TR_TILE_SANDSTONE_BRICK;
    world.state[id].bits = TR_STATE_ACTIVE;
    draws = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_pyramid(&sim, 400, SURF_Y, &placed), TR_WG_OK,
              "brick reject rc");
    check_i32(placed, 0, "brick reject placed");
    check_u64(sim.gen_rand.draw_count, draws, "brick reject no rng");
    teardown(&sim, &world);
}

static void test_edge_skip(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "edge setup");
    fill_sand_surface(&world, SURF_Y);
    sim.num_pyr = 1;
    sim.pyr_len = 1;
    sim.pyr_x[0] = 10;
    sim.pyr_y[0] = 20;
    check_i32(tr_worldgen_pass_041_pyramids(&sim), TR_WG_OK, "near-origin skip");
    check_u64(sim.gen_rand.draw_count, 0, "edge skip no rng");
    teardown(&sim, &world);
}

static void test_repeat(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    char ha[17];
    char hb[17];

    check(setup_dim(&a, &wa, SMALL_W, SMALL_H) == 0, "repeat a");
    check(setup_dim(&b, &wb, SMALL_W, SMALL_H) == 0, "repeat b");
    fill_sand_surface(&wa, SURF_Y);
    fill_sand_surface(&wb, SURF_Y);
    a.num_pyr = 1;
    b.num_pyr = 1;
    a.pyr_len = 1;
    b.pyr_len = 1;
    a.pyr_x[0] = 400;
    b.pyr_x[0] = 400;
    a.pyr_y[0] = 20;
    b.pyr_y[0] = 20;
    check_i32(tr_worldgen_pass_041_pyramids(&a), TR_WG_OK, "repeat a");
    check_i32(tr_worldgen_pass_041_pyramids(&b), TR_WG_OK, "repeat b");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat gen draws");
    check_u64(a.main_rand.draw_count, 0, "repeat a Main unused");
    check_u64(b.main_rand.draw_count, 0, "repeat b Main unused");
    tr_world_hash(&wa, ha);
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 17) == 0, "repeat same world hash");
    teardown(&a, &wa);
    teardown(&b, &wb);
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
    rc = tr_worldgen_load_boundary(&sim, B041);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b041 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 41;
    rc = tr_worldgen_pass_041_pyramids(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B042, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d gen_draws=%llu "
                        "gen_state=%016llx num_pyr=%d\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand),
                (int)sim.num_pyr);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sidecar_gen_state(SIDECAR_041, &want_draws, &want_state) != 0) {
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

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    test_empty_sites();
    test_pyramid_reject_brick();
    test_edge_skip();
    test_repeat();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit pyramids pass 41\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}

#endif
