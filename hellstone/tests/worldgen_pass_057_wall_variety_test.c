#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_057_wall_variety.h"
#include "terraria/worldgen_sim.h"
#include "worldgen_accept.h"

#define B057 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b057"
#define B058 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b058"
#define P057 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p057.json"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    SURF_Y = 5,
    ROCK_Y = 80,
    LAVA_Y = 150,
    SEED = 12345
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
    sim->lava_line = LAVA_Y;
    sim->shimmer_position.x = 10000.0;
    sim->shimmer_position.y = 10000.0;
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
              "hellstone/include/terraria/worldgen_pass_057_wall_variety.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_057_wall_variety.c") == 0,
          "body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_057_wall_variety.c");
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "10072") != NULL, "cites pass lambda");
        check(strstr(body, "15637") != NULL, "cites RandomWorldPoint");
        check(strstr(body, "ShapeFloodFill") != NULL, "cites ShapeFloodFill");
        check(strstr(body, "tr_worldgen_square_wall_frame") != NULL,
              "uses SquareWallFrame");
        check(strstr(body, "tr_worldgen_place_wall") == NULL,
              "does not call WorldGen.PlaceWall");
        check(strstr(body, "tr_shape_data_add") != NULL, "uses ShapeData add");
        check(strstr(body, "shimmer_position") != NULL, "reads shimmerPosition");
        check(strstr(body, "INTEGRATE") != NULL, "marks missing gen helpers");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_wall_variety_workspace_t *ws;

    check_i32(tr_worldgen_pass_057_wall_variety(NULL, NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, NULL), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    ws = (tr_worldgen_wall_variety_workspace_t *)calloc(1, sizeof(*ws));
    check(ws != NULL, "inval ws");
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, ws), TR_WG_ERR_INVAL,
              "max_x 0");
    free(ws);
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_wall_variety_workspace_t *ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    ws = (tr_worldgen_wall_variety_workspace_t *)calloc(1, sizeof(*ws));
    check(ws != NULL, "secret ws");
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, ws),
              TR_WG_ERR_UNIMPLEMENTED, "not the bees");
    free(ws);
    teardown(&sim, &world);
}

static void test_count_tiny(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_wall_variety_workspace_t *ws;
    char before[17];
    char after[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "tiny setup");
    fill_all(&world, 1, 1);
    ws = (tr_worldgen_wall_variety_workspace_t *)calloc(1, sizeof(*ws));
    check(ws != NULL, "tiny ws");
    tr_world_hash(&world, before);
    check_i32(tr_worldgen_pass_057_wall_variety(&sim, ws), TR_WG_OK, "tiny pass");
    tr_world_hash(&world, after);
    check(memcmp(before, after, 16) == 0, "zero-count world no wall writes");
    check_u64(sim.main_rand.draw_count, 0, "tiny unused Main.rand");
    check_u64(sim.gen_rand.draw_count, 0, "tiny zero-count no draws");
    free(ws);
    teardown(&sim, &world);
}

static void test_entry(void)
{
    check_i32(tr_worldgen_pass_057_wall_variety_entry(NULL), TR_WG_ERR_INVAL,
              "entry null");
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_wall_variety_workspace_t *ws;
    tr_rng_block_t *gen_blocks;
    tr_rng_block_t *main_blocks;
    tr_wg_accept_sidecar_t *side;
    int rc;
    FILE *diagf;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B057);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b057 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    sim.verify = false;
    (void)tr_rng_stream_set_verify(&sim.gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim.main_rand, NULL, 0);
    gen_blocks = (tr_rng_block_t *)calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                          sizeof(*gen_blocks));
    main_blocks = (tr_rng_block_t *)calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                           sizeof(*main_blocks));
    if (gen_blocks == NULL || main_blocks == NULL) {
        fprintf(stderr, "FAIL exact blocks alloc\n");
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks,
                                 (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                 (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
            != 0
        || tr_rng_stream_set_blocks(&sim.main_rand, main_blocks,
                                    (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                    (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
               != 0) {
        fprintf(stderr, "FAIL exact set_blocks\n");
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 57;
    ws = (tr_worldgen_wall_variety_workspace_t *)calloc(1, sizeof(*ws));
    if (ws == NULL) {
        fprintf(stderr, "FAIL exact workspace\n");
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_pass_057_wall_variety(&sim, ws);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow
        || sim.gen_rand.block_overflow || sim.main_rand.block_overflow) {
        fprintf(stderr, "FAIL exact rng overflow\n");
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    side = (tr_wg_accept_sidecar_t *)calloc(1, sizeof(*side));
    if (side == NULL) {
        fprintf(stderr, "FAIL exact sidecar alloc\n");
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_wg_accept_parse_sidecar(P057, side, stderr);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL exact parse sidecar rc=%d\n", rc);
        free(side);
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_wg_accept_compare_sidecar(side, &sim.gen_rand, &sim.main_rand, 57,
                                      stderr);
    if (rc != TR_WG_ACCEPT_OK) {
        fprintf(stderr, "FAIL exact sidecar rc=%d gen_draws=%llu "
                        "gen_state=%016llx\n",
                rc, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        free(side);
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B058, diagf != NULL ? diagf : stderr);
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
        free(side);
        free(ws);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
    printf("oracle_rng_transcript_comparison=PASS\n");
    printf("oracle_rng_draw_count_comparison=PASS\n");
    free(side);
    free(ws);
    free(gen_blocks);
    free(main_blocks);
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    test_count_tiny();
    test_entry();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit wall variety pass 57\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}
