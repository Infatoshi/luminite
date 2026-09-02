#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_031_lakes.h"
#include "terraria/worldgen_sim.h"

#define B031 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b031"
#define B032 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b032"

enum {
    SMALL_W = 200,
    SMALL_H = 200,
    COUNT_W = 2000,
    COUNT_H = 700,
    SURF_Y = 120,
    ROCK_Y = 160,
    SEED = 12345,
    SITE_P31_COUNT = 3100,
    CALL_CAP = 262144,
    WANT_GEN_DRAWS = 500
};

static const uint64_t WANT_GEN_STATE = UINT64_C(0x2602fa87e3cb6331);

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

static const char *pick_path(const char *rooted, const char *local)
{
    FILE *f;

    f = fopen(rooted, "rb");
    if (f != NULL) {
        fclose(f);
        return rooted;
    }
    return local;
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
    sim->gen_world_surface_low = (double)SURF_Y;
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

static uint32_t count_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint32_t n = 0;
    uint64_t i;
    uint64_t lim;

    if (s->calls == NULL)
        return 0;
    lim = s->call_count;
    if (lim > s->call_cap)
        lim = s->call_cap;
    for (i = 0; i < lim; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static void test_allocators(void)
{
    const char *hdr;
    const char *body_path;
    char *body;

    hdr = pick_path("hellstone/include/terraria/worldgen_pass_031_lakes.h",
                    "include/terraria/worldgen_pass_031_lakes.h");
    body_path = pick_path("hellstone/src/worldgen/pass_031_lakes.c",
                          "src/worldgen/pass_031_lakes.c");
    check(scan_tokens(hdr) == 0, "header closed tokens");
    check(scan_tokens(body_path) == 0, "body closed tokens");
    body = read_all(body_path);
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "4200.0") != NULL, "WorldWidth denom");
        check(strstr(body, "0.45") != NULL && strstr(body, "0.55") != NULL,
              "center rejection");
        check(strstr(body, "SonOfLakinater") != NULL
                  || strstr(body, "son_of_lakinater") != NULL,
              "SonOfLakinater");
        check(strstr(body, "WillWaterPlacedHereStayPut") != NULL
                  || strstr(body, "will_water_placed_here_stay_put") != NULL,
              "WillWaterPlacedHereStayPut");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_lakes_workspace_t ws;

    check_i32(tr_worldgen_pass_031_lakes(NULL, NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    memset(&ws, 0, sizeof(ws));
    check_i32(tr_worldgen_pass_031_lakes(&sim, NULL), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_ERR_INVAL,
              "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_lakes_workspace_t ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    memset(&ws, 0, sizeof(ws));
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "tenth");
    sim.identity.tenth_anniversary = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "worthy");
    teardown(&sim, &world);
}

static void test_count_zero(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_lakes_workspace_t ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "zero setup");
    fill_all(&world, 1, 1);
    memset(&ws, 0, sizeof(ws));
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "zero verify");
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_OK, "zero pass");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_P31_COUNT), 1,
              "one Count draw");
    check_i32((int32_t)g_calls[0].site, SITE_P31_COUNT, "first site is Count");
    check_i32(g_calls[0].op, TR_RNG_OP_NEXT_RANGE, "Count is Next(min,max)");
    check_i32(g_calls[0].arg0, 0, "tiny WorldWidth ScaledMin 0");
    check_i32(g_calls[0].arg1, 0, "tiny WorldWidth ScaledMax 0");
    check_i32(g_calls[0].result_i32, 0, "Count is 0");
    check_u64(sim.main_rand.draw_count, 0, "zero unused Main.rand");
    check_i32(sim.num_lakes, 0, "no lakes");
    teardown(&sim, &world);
}

static void test_count_scale(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_lakes_workspace_t ws;
    int32_t scaled_min;
    int32_t scaled_max;

    scaled_min = tr_f64_to_i32((double)COUNT_W / 4200.0 * 3.0);
    scaled_max = tr_f64_to_i32((double)COUNT_W / 4200.0 * 6.0);
    check(setup_dim(&sim, &world, COUNT_W, COUNT_H) == 0, "scale setup");
    fill_all(&world, 1, 1);
    memset(&ws, 0, sizeof(ws));
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "scale verify");
    check_i32(tr_worldgen_pass_031_lakes(&sim, &ws), TR_WG_OK, "scale pass");
    check_i32((int32_t)g_calls[0].site, SITE_P31_COUNT, "scale first is Count");
    check_i32(g_calls[0].arg0, scaled_min, "WorldWidth ScaledMin");
    check_i32(g_calls[0].arg1, scaled_max, "WorldWidth ScaledMax");
    check(g_calls[0].result_i32 >= scaled_min
              && g_calls[0].result_i32 < scaled_max,
          "Count in range");
    check_u64(sim.main_rand.draw_count, 0, "scale unused Main.rand");
    teardown(&sim, &world);
}

static void test_repeat(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_worldgen_lakes_workspace_t wsa;
    tr_worldgen_lakes_workspace_t wsb;
    char ha[17];
    char hb[17];

    check(setup_dim(&a, &wa, COUNT_W, COUNT_H) == 0, "repeat a");
    check(setup_dim(&b, &wb, COUNT_W, COUNT_H) == 0, "repeat b");
    fill_all(&wa, 1, 1);
    fill_all(&wb, 1, 1);
    memset(&wsa, 0, sizeof(wsa));
    memset(&wsb, 0, sizeof(wsb));
    check_i32(tr_worldgen_pass_031_lakes(&a, &wsa), TR_WG_OK, "repeat a run");
    check_i32(tr_worldgen_pass_031_lakes(&b, &wsb), TR_WG_OK, "repeat b run");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat gen draws");
    check_u64(a.main_rand.draw_count, 0, "repeat a Main unused");
    check_u64(b.main_rand.draw_count, 0, "repeat b Main unused");
    check_i32(a.num_lakes, b.num_lakes, "repeat numLakes");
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

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    uint64_t gen_state;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B031);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b031 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 31;
    rc = tr_worldgen_pass_031_lakes(&sim, sim.lakes);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    gen_state = tr_rng_state_digest(&sim.gen_rand);
    printf("exact_run gen_draws=%llu gen_state=%016llx num_lakes=%d\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)gen_state, (int)sim.num_lakes);
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B032, diagf != NULL ? diagf : stderr);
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
                (unsigned long long)gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.draw_count != (uint64_t)WANT_GEN_DRAWS) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=%d\n",
                (unsigned long long)sim.gen_rand.draw_count, WANT_GEN_DRAWS);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (gen_state != WANT_GEN_STATE) {
        fprintf(stderr, "exact_parity=0 sidecar state got=%016llx want=%016llx\n",
                (unsigned long long)gen_state,
                (unsigned long long)WANT_GEN_STATE);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.main_rand.draw_count != 0) {
        fprintf(stderr, "exact_parity=0 main draws=%llu\n",
                (unsigned long long)sim.main_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)gen_state);
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    test_count_zero();
    test_count_scale();
    test_repeat();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit lakes pass 31\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}
