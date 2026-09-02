#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_pass_029_underworld.h"
#include "terraria/worldgen_sim.h"

#define B029 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b029"
#define B030 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b030"
#define P029 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p029.json"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 20,
    ROCK_Y = 40,
    SEED = 12345
};

static int g_fails;
static int g_exact_parity;
static uint64_t g_gen_draws;
static uint64_t g_gen_state;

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

static tr_worldgen_underworld_workspace_t *sim_ws(tr_worldgen_sim_t *sim)
{
    return sim->chests;
}

static void test_allocators(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_pass_029_underworld.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_029_underworld.c") == 0,
          "body closed tokens");
    check(scan_tokens(
              "hellstone/include/terraria/worldgen_underworld_helpers.h")
              == 0,
          "helpers header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/underworld_helpers.c") == 0,
          "helpers body closed tokens");
    {
        char *body;

        body = read_all("hellstone/src/worldgen/pass_029_underworld.c");
        check(body != NULL, "read pass body");
        if (body != NULL) {
            check(strstr(body, "8002") != NULL, "cites pass lambda");
            check(strstr(body, "18589") != NULL, "cites GrowTreeWithSettings");
            check(strstr(body, "tr_worldgen_underworld_try_ash_tree") != NULL,
                  "uses ash tree helper");
            free(body);
        }
        body = read_all("hellstone/src/worldgen/underworld_helpers.c");
        check(body != NULL, "read helpers body");
        if (body != NULL) {
            check(strstr(body, "tr_worldgen_try_growing_tree_by_type") != NULL,
                  "uses grow_tree owner");
            check(strstr(body, "tr_worldgen_create_chest") != NULL,
                  "uses CreateChest owner");
            check(strstr(body, "60252") != NULL || strstr(body, "61535") != NULL,
                  "cites TileFrame");
            free(body);
        }
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;

    check_i32(tr_worldgen_pass_029_underworld(NULL, NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_029_underworld(&sim, NULL), TR_WG_ERR_INVAL,
              "zero sim");
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_underworld_workspace_t *ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    ws = sim_ws(&sim);
    check(ws != NULL, "secret ws");
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_029_underworld(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_029_underworld(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_029_underworld(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "getGood");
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

enum { P029_BLOCK_CAP = 3200 };

static int parse_sidecar_gen(const char *path, uint64_t *draws, uint64_t *state,
                             uint64_t *block_digests, size_t *block_n)
{
    char *text;
    char *p;
    char *q;
    char *mainp;
    unsigned long long d = 0;
    unsigned long long s = 0;
    size_t n = 0;

    text = read_all(path);
    if (text == NULL)
        return 0;
    p = strstr(text, "\"gen\"");
    if (p == NULL) {
        free(text);
        return 0;
    }
    q = strstr(p, "\"draws\"");
    if (q == NULL || sscanf(q, "\"draws\":%llu", &d) != 1) {
        free(text);
        return 0;
    }
    q = strstr(p, "\"state\"");
    if (q == NULL || sscanf(q, "\"state\":\"%llx\"", &s) != 1) {
        free(text);
        return 0;
    }
    *draws = (uint64_t)d;
    *state = (uint64_t)s;
    mainp = strstr(p, "\"main\"");
    q = strstr(p, "\"blocks\"");
    if (q != NULL && (mainp == NULL || q < mainp)) {
        char *cur = q;

        while (n < P029_BLOCK_CAP) {
            unsigned long long dig = 0;
            char *ds;

            ds = strstr(cur, "\"digest\"");
            if (ds == NULL || (mainp != NULL && ds >= mainp))
                break;
            if (sscanf(ds, "\"digest\":\"%llx\"", &dig) != 1)
                break;
            block_digests[n++] = (uint64_t)dig;
            cur = ds + 8;
        }
    }
    *block_n = n;
    free(text);
    return 1;
}

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_underworld_workspace_t *ws;
    uint64_t want_draws = 0;
    uint64_t want_state = 0;
    static uint64_t want_blocks[P029_BLOCK_CAP];
    static tr_rng_block_t blocks[P029_BLOCK_CAP];
    size_t want_block_n = 0;
    size_t bi;
    int rc;
    FILE *diagf;

    if (!parse_sidecar_gen(P029, &want_draws, &want_state, want_blocks,
                           &want_block_n)) {
        fprintf(stderr, "FAIL sidecar parse %s\n", P029);
        return 0;
    }
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B029);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b029 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    fprintf(stderr,
            "loaded skip_framing=%d gen=%d generating_world=%d water_line=%d "
            "lava_line=%d tile_solid379=%d mud_wall=%d max=%d,%d seed=%d\n",
            sim.skip_framing_during_gen ? 1 : 0, sim.gen ? 1 : 0,
            sim.generating_world ? 1 : 0, (int)sim.water_line,
            (int)sim.lava_line,
            sim.tile_solid != NULL && sim.tile_solid_len > 379
                ? (int)sim.tile_solid[379]
                : -1,
            sim.mud_wall ? 1 : 0, (int)sim.identity.max_tiles_x,
            (int)sim.identity.max_tiles_y, (int)sim.identity.effective_seed);
    ws = sim.chests;
    if (ws == NULL) {
        fprintf(stderr, "FAIL exact workspace\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    memset(blocks, 0, sizeof(blocks));
    (void)tr_rng_stream_set_verify(&sim.gen_rand, NULL, 0);
    (void)tr_rng_stream_set_blocks(&sim.gen_rand, blocks, P029_BLOCK_CAP, 4096);
    seed_pass_streams(&sim);
    sim.last_pass_id = 29;
    rc = tr_worldgen_pass_029_underworld(&sim, ws);
    fprintf(stderr, "native blocks=%zu oracle_blocks=%zu\n",
            sim.gen_rand.block_count, want_block_n);
    for (bi = 0; bi < sim.gen_rand.block_count && bi < 8; bi++)
        fprintf(stderr, "native_block %zu digest=%016llx calls=%llu\n", bi,
                (unsigned long long)blocks[bi].digest,
                (unsigned long long)blocks[bi].calls);
    for (bi = 0; bi < sim.gen_rand.block_count && bi < want_block_n; bi++) {
        if (blocks[bi].digest != want_blocks[bi]) {
            fprintf(stderr,
                    "first_block_mismatch i=%zu native=%016llx oracle=%016llx "
                    "draw_lo=%llu\n",
                    bi, (unsigned long long)blocks[bi].digest,
                    (unsigned long long)want_blocks[bi],
                    (unsigned long long)bi * 4096ull);
            break;
        }
    }
    if (bi == sim.gen_rand.block_count || bi == want_block_n)
        fprintf(stderr, "block_prefix_match n=%zu\n", bi);
    g_gen_draws = sim.gen_rand.draw_count;
    g_gen_state = tr_rng_state_digest(&sim.gen_rand);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu "
                        "want_draws=%llu gen_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)want_draws,
                (unsigned long long)g_gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B030, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d gen_draws=%llu "
                        "want_draws=%llu gen_state=%016llx want_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)want_draws,
                (unsigned long long)g_gen_state,
                (unsigned long long)want_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.draw_count != want_draws
        || g_gen_state != want_state) {
        fprintf(stderr, "exact_parity=0 rng mismatch gen_draws=%llu "
                        "want_draws=%llu gen_state=%016llx want_state=%016llx\n",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)want_draws,
                (unsigned long long)g_gen_state,
                (unsigned long long)want_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)g_gen_state);
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit underworld pass 29\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", g_exact_parity,
           (unsigned long long)g_gen_draws, (unsigned long long)g_gen_state);
    return 0;
}
