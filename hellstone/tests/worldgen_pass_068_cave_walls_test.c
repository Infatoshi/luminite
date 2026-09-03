#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_068_cave_walls.h"
#include "terraria/worldgen_sim.h"

#define B068 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b068"
#define B069 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b069"

enum {
    SMALL_W = 80,
    SMALL_H = 40,
    SURF_Y = 12,
    ROCK_Y = 20,
    SEED = 12345,
    TR_TILE_STONE = 1,
    CALL_CAP = 262144
};

static int g_fails;
static int g_exact_parity;
static tr_worldgen_cave_walls_workspace_t g_ws;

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
    sim->lava_line = height - 5;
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
    const char *h_pass;
    const char *c_pass;

    h_pass = first_existing("include/terraria/worldgen_pass_068_cave_walls.h",
                            "hellstone/include/terraria/worldgen_pass_068_cave_walls.h");
    c_pass = first_existing("src/worldgen/pass_068_cave_walls.c",
                            "hellstone/src/worldgen/pass_068_cave_walls.c");
    check(scan_tokens(h_pass) == 0, "pass header allocators");
    check(scan_tokens(c_pass) == 0, "pass c allocators");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_068_cave_walls(NULL, &g_ws), TR_WG_ERR_INVAL,
              "null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, NULL), TR_WG_ERR_INVAL,
              "null ws");
    sim.world = NULL;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws), TR_WG_ERR_INVAL,
              "null world");
    sim.world = &world;
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws), TR_WG_ERR_INVAL,
              "zero x");
    sim.identity.max_tiles_x = SMALL_W;
    sim.identity.max_tiles_y = 0;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws), TR_WG_ERR_INVAL,
              "zero y");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "dont_starve");
    sim.identity.dont_starve = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "worthy");
    sim.identity.for_the_worthy = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_068_cave_walls(&sim, &g_ws),
              TR_WG_ERR_UNIMPLEMENTED, "bees");
    teardown(&sim, &world);
}

static void test_spread_wall(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x;
    int32_t y;
    int rc;

    check(setup_dim(&sim, &world, 40, 40) == 0, "spread setup");
    /* Fill with solid active stone tiles */
    fill_all(&world, TR_TILE_STONE, 1);

    /* Carve a 5x5 air pocket at (10..14, 10..14) */
    for (x = 10; x <= 14; x++) {
        for (y = 10; y <= 14; y++) {
            size_t id = tr_tile_id(&world, x, y);
            world.state[id].bits = 0; /* inactive/air */
        }
    }

    rc = tr_worldgen_spread_wall(&sim, &g_ws, 12, 12, 59);
    check_i32(rc, TR_WG_OK, "spread_wall ok");

    /* Air cavity must have wall 59 */
    for (x = 10; x <= 14; x++) {
        for (y = 10; y <= 14; y++) {
            size_t id = tr_tile_id(&world, x, y);
            check(world.wall_type[id] == 59, "air tile got wall 59");
        }
    }

    /* Perimeter solid stone tiles with wall 0 must also have wall 59 */
    for (x = 10; x <= 14; x++) {
        check(world.wall_type[tr_tile_id(&world, x, 9)] == 59, "top border wall");
        check(world.wall_type[tr_tile_id(&world, x, 15)] == 59, "bottom border wall");
    }
    for (y = 10; y <= 14; y++) {
        check(world.wall_type[tr_tile_id(&world, 9, y)] == 59, "left border wall");
        check(world.wall_type[tr_tile_id(&world, 15, y)] == 59, "right border wall");
    }

    /* Outside perimeter tiles remain wall 0 */
    check(world.wall_type[tr_tile_id(&world, 8, 8)] == 0, "outside wall 0");

    teardown(&sim, &world);
}

static void test_spread_wall2(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x;
    int32_t y;
    int rc;

    check(setup_dim(&sim, &world, 40, 40) == 0, "spread2 setup");
    fill_all(&world, TR_TILE_STONE, 1);

    /* Carve a 5x5 air pocket with wall 64 */
    for (x = 10; x <= 14; x++) {
        for (y = 10; y <= 14; y++) {
            size_t id = tr_tile_id(&world, x, y);
            world.state[id].bits = 0;
            world.wall_type[id] = 64;
        }
    }

    /* Wall 4 is in CannotBeReplacedByWallSpread; set (11, 11) to wall 4 */
    world.wall_type[tr_tile_id(&world, 11, 11)] = 4;

    rc = tr_worldgen_spread_wall2(&sim, &g_ws, 12, 12, 15);
    check_i32(rc, TR_WG_OK, "spread_wall2 ok");

    /* (11, 11) should stay wall 4 */
    check(world.wall_type[tr_tile_id(&world, 11, 11)] == 4, "protected wall 4 kept");

    /* (12, 12) should become wall 15 */
    check(world.wall_type[tr_tile_id(&world, 12, 12)] == 15, "spread to 15");

    teardown(&sim, &world);
}

static void test_cites(void)
{
    char *body;

    body = read_all(first_existing("src/worldgen/pass_068_cave_walls.c",
                                   "hellstone/src/worldgen/pass_068_cave_walls.c"));
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "10740") != NULL, "cites pass lambda");
        check(strstr(body, "92") != NULL, "cites Spread.Wall");
        check(strstr(body, "142") != NULL, "cites Spread.Wall2");
        check(strstr(body, "4943") != NULL, "cites countTiles");
        check(strstr(body, "tr_worldgen_count_tiles") != NULL, "calls countTiles");
        check(strstr(body, "tr_worldgen_spread_wall") != NULL, "calls spread_wall");
        check(strstr(body, "tr_worldgen_spread_wall2") != NULL, "calls spread_wall2");
        free(body);
    }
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
    char diag[256];

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B068);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b068 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.verify) {
        (void)tr_rng_stream_set_verify(&sim.gen_rand, sim.gen_calls,
                                       TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim.main_rand, sim.main_calls,
                                       TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim.gen_rand, sim.identity.effective_seed);
    tr_rng_stream_seed(&sim.main_rand, sim.identity.effective_seed);
    sim.last_pass_id = 68;

    rc = tr_worldgen_pass_068_cave_walls(&sim, &g_ws);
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
    if (*gen_draws != 64270ull) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=64270\n",
                (unsigned long long)*gen_draws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_state != 0x1e35349ab43b31f6ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=1e35349ab43b31f6\n",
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
    rc = tr_worldgen_match_boundary(&sim, B069, diagf != NULL ? diagf : stderr);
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
    rc = tr_worldgen_load_boundary(&sim, B068);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver load b068 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 68, 69);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL driver run_range rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B069, diagf != NULL ? diagf : stderr);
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
    test_spread_wall();
    test_spread_wall2();
    test_cites();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit cave walls pass 68\n");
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
