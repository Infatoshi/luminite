#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_080_grass_wall.h"
#include "terraria/worldgen_sim.h"

#define B080 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b080"
#define B081 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b081"

enum {
    SMALL_W = 100,
    SMALL_H = 100,
    SURF_Y = 30,
    ROCK_Y = 50,
    SEED = 12345,
    SIDECAR_DRAWS = 1220181
};

static int g_fails;
static int g_exact_parity;
static tr_worldgen_grass_wall_workspace_t g_ws;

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

static const char *first_existing(const char *a, const char *b)
{
    FILE *f;

    f = fopen(a, "rb");
    if (f != NULL) {
        fclose(f);
        return a;
    }
    return b;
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

static int setup_dim(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t w,
                     int32_t h)
{
    tr_worldgen_identity_t id;
    int rc;

    memset(&g_ws, 0, sizeof(g_ws));
    tr_worldgen_identity_default(&id);
    id.max_tiles_x = w;
    id.max_tiles_y = h;
    id.effective_seed = SEED;
    rc = tr_worldgen_sim_init(sim, &id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_world_alloc(world, w, h);
    if (rc != 0) {
        tr_worldgen_sim_free(sim);
        return rc;
    }
    sim->world = world;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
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

static void fill_all(tr_world_t *w, uint16_t tile_type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = tile_type;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].bits = active ? TR_STATE_ACTIVE : 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
    }
}

static void test_allocators(void)
{
    const char *h_pass;
    const char *c_pass;

    h_pass = first_existing("include/terraria/worldgen_pass_080_grass_wall.h",
                            "hellstone/include/terraria/worldgen_pass_080_grass_wall.h");
    c_pass = first_existing("src/worldgen/pass_080_grass_wall.c",
                            "hellstone/src/worldgen/pass_080_grass_wall.c");
    check(scan_tokens(h_pass) == 0, "pass header allocators");
    check(scan_tokens(c_pass) == 0, "pass c allocators");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    check_i32(tr_worldgen_pass_080_grass_wall(NULL, &g_ws), TR_WG_ERR_INVAL,
              "null sim");
    check_i32(tr_worldgen_pass_080_grass_wall(&sim, NULL), TR_WG_ERR_INVAL,
              "null ws");
    check_i32(tr_worldgen_count_dirt_tiles(NULL, &g_ws, 10, 10), -1,
              "count null sim");
    check_i32(tr_worldgen_count_dirt_tiles(&sim, NULL, 10, 10), -1,
              "count null ws");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 0, 0);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_080_grass_wall(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_080_grass_wall(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "dont_starve");
    sim.identity.dont_starve = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_080_grass_wall(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    teardown(&sim, &world);
}

static void test_count_dirt_tiles(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t count;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "count setup");
    fill_all(&world, 0, 0);

    /* Set up an isolated pocket of dirt wall (wall = 2) with no solid tiles */
    sim.max_tile_count = 3500;
    world.wall_type[tr_tile_id(&world, 10, 10)] = TR_P80_WALL_DIRT;
    world.wall_type[tr_tile_id(&world, 10, 11)] = TR_P80_WALL_DIRT;
    world.wall_type[tr_tile_id(&world, 11, 10)] = TR_P80_WALL_DIRT;

    count = tr_worldgen_count_dirt_tiles(&sim, &g_ws, 10, 10);
    check_i32(count, 3, "count 3 tiles");
    check_i32(sim.counted_tiles.count, 3, "counted_tiles count 3");

    /* Border tile out of bounds sets maxTileCount */
    count = tr_worldgen_count_dirt_tiles(&sim, &g_ws, 1, 10);
    check_i32(count, 3500, "border tile maxTileCount");

    teardown(&sim, &world);
}

static void test_cites(void)
{
    char *body;

    body = read_all(first_existing("src/worldgen/pass_080_grass_wall.c",
                                   "hellstone/src/worldgen/pass_080_grass_wall.c"));
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "12021") != NULL, "cites pass lambda");
        check(strstr(body, "5021") != NULL, "cites countDirtTiles");
        check(strstr(body, "5030") != NULL || strstr(body, "5032") != NULL, "cites nextDirtCount");
        check(strstr(body, "tr_worldgen_count_dirt_tiles") != NULL, "calls count_dirt_tiles");
        check(strstr(body, "tr_worldgen_spread_wall2") != NULL, "calls spread_wall2");
        check(strstr(body, "tr_worldgen_spread_grass") != NULL, "calls spread_grass");
        free(body);
    }
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int copy_first_line(FILE *src, char *buf, size_t cap)
{
    if (src == NULL || buf == NULL || cap == 0)
        return -1;
    rewind(src);
    if (fgets(buf, (int)cap, src) == NULL) {
        buf[0] = '\0';
        return 0;
    }
    rewind(src);
    return 0;
}

static void replay_diag(FILE *src, FILE *dst)
{
    char line[512];

    if (src == NULL || dst == NULL)
        return;
    rewind(src);
    while (fgets(line, (int)sizeof(line), src) != NULL)
        fputs(line, dst);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    char diag[512];

    *gen_draws = 0;
    *gen_state = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B080);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b080 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 80;
    rc = tr_worldgen_pass_080_grass_wall(&sim, &g_ws);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    *gen_draws = sim.gen_rand.draw_count;
    *gen_state = tr_rng_state_digest(&sim.gen_rand);
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL exact rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_draws != (uint64_t)SIDECAR_DRAWS) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=%d\n",
                (unsigned long long)*gen_draws, SIDECAR_DRAWS);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_state != 0x7c9b147cd006cab2ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=7c9b147cd006cab2\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "exact_parity=0 main draws=%llu\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B081, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        (void)copy_first_line(diagf, diag, sizeof(diag));
        replay_diag(diagf, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr,
                "exact_parity=0 match_rc=%d first=%s gen_draws=%llu "
                "gen_state=%016llx\n",
                rc, diag[0] != '\0' ? diag : "(empty)",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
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
    rc = tr_worldgen_load_boundary(&sim, B080);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b080 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 80, 81);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B081, diagf != NULL ? diagf : stderr);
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
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;
    int driver_ok;

    test_allocators();
    test_inval();
    test_secret();
    test_count_dirt_tiles();
    test_cites();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit grass wall pass 80\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    if (!exact)
        return 1;
    driver_ok = run_exact_driver();
    printf("driver_exact=%d\n", driver_ok);
    return driver_ok ? 0 : 1;
}
