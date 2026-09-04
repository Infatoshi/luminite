#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_check_3x2.h"
#include "terraria/worldgen_pass_076_place_fallen_log.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

#define B076 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b076"
#define B077 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b077"

enum {
    SMALL_W = 100,
    SMALL_H = 100,
    SURF_Y = 30,
    ROCK_Y = 50,
    SEED = 12345,
    TR_TILE_GRASS = 2,
    TR_TILE_STONE = 1,
    TR_TILE_FALLEN_LOG = 488,
    SIDECAR_DRAWS = 94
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
        || strstr(code, "mmap") != NULL || strstr(code, "free") != NULL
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
    sim->gen_world_surface_high = (double)SURF_Y;
    sim->gen_world_surface_low = (double)SURF_Y;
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

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int16_t frame_x_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tr_tile_id(w, x, y)].frame_x;
}

static int16_t frame_y_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tr_tile_id(w, x, y)].frame_y;
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void test_allocators(void)
{
    const char *h_pass = first_existing(
        "include/terraria/worldgen_pass_076_place_fallen_log.h",
        "hellstone/include/terraria/worldgen_pass_076_place_fallen_log.h");
    const char *c_pass = first_existing(
        "src/worldgen/pass_076_place_fallen_log.c",
        "hellstone/src/worldgen/pass_076_place_fallen_log.c");

    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_076_place_fallen_log(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_INVAL, "zero sim");
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.world = NULL;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_INVAL, "null world");
        sim.world = &world;
        sim.identity.max_tiles_x = 0;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_INVAL, "zero max_tiles_x");
        sim.identity.max_tiles_x = SMALL_W;
        sim.identity.max_tiles_y = 0;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_INVAL, "zero max_tiles_y");
        teardown(&sim, &world);
    }
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0) {
        sim.identity.remix = 1;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_UNIMPLEMENTED, "remix closed");
        sim.identity.remix = 0;
        sim.identity.for_the_worthy = 1;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_UNIMPLEMENTED, "worthy closed");
        sim.identity.for_the_worthy = 0;
        sim.identity.drunk = 1;
        check_i32(tr_worldgen_pass_076_place_fallen_log(&sim), TR_WG_ERR_UNIMPLEMENTED, "drunk closed");
        teardown(&sim, &world);
    }
}

static void test_place_log_unit(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    size_t id;
    int32_t x = 40;
    int32_t y = 30;

    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0)
        return;

    fill_all(&world, 0, 0);

    /* Flat grass floor at y=31 for columns 39..41 */
    id = tr_tile_id(&world, x - 1, y + 1);
    world.tile_type[id] = (uint16_t)TR_TILE_GRASS;
    world.state[id].bits = TR_STATE_ACTIVE;

    id = tr_tile_id(&world, x, y + 1);
    world.tile_type[id] = (uint16_t)TR_TILE_GRASS;
    world.state[id].bits = TR_STATE_ACTIVE;

    id = tr_tile_id(&world, x + 1, y + 1);
    world.tile_type[id] = (uint16_t)TR_TILE_GRASS;
    world.state[id].bits = TR_STATE_ACTIVE;

    /* Place tile 488 centered at (x, y) */
    rc = tr_worldgen_place_tile(&sim, x, y, (int32_t)TR_TILE_FALLEN_LOG, true, false, -1, 0);
    check_i32(rc, 1, "place fallen log on flat grass");

    /* Check 3x2 tile presence and framing:
     * Top row: y-1 = 29, frame_y = 0; Bottom row: y = 30, frame_y = 18.
     * Left col: x-1 = 39, fx = 0; Center col: x = 40, fx = 18; Right col: x+1 = 41, fx = 36. */
    check(active_at(&world, x - 1, y - 1), "tl active");
    check_i32((int32_t)type_at(&world, x - 1, y - 1), TR_TILE_FALLEN_LOG, "tl type");
    check_i32((int32_t)frame_x_at(&world, x - 1, y - 1), 0, "tl fx");
    check_i32((int32_t)frame_y_at(&world, x - 1, y - 1), 0, "tl fy");

    check(active_at(&world, x, y - 1), "tc active");
    check_i32((int32_t)type_at(&world, x, y - 1), TR_TILE_FALLEN_LOG, "tc type");
    check_i32((int32_t)frame_x_at(&world, x, y - 1), 18, "tc fx");
    check_i32((int32_t)frame_y_at(&world, x, y - 1), 0, "tc fy");

    check(active_at(&world, x + 1, y - 1), "tr active");
    check_i32((int32_t)type_at(&world, x + 1, y - 1), TR_TILE_FALLEN_LOG, "tr type");
    check_i32((int32_t)frame_x_at(&world, x + 1, y - 1), 36, "tr fx");
    check_i32((int32_t)frame_y_at(&world, x + 1, y - 1), 0, "tr fy");

    check(active_at(&world, x - 1, y), "bl active");
    check_i32((int32_t)type_at(&world, x - 1, y), TR_TILE_FALLEN_LOG, "bl type");
    check_i32((int32_t)frame_x_at(&world, x - 1, y), 0, "bl fx");
    check_i32((int32_t)frame_y_at(&world, x - 1, y), 18, "bl fy");

    check(active_at(&world, x, y), "bc active");
    check_i32((int32_t)type_at(&world, x, y), TR_TILE_FALLEN_LOG, "bc type");
    check_i32((int32_t)frame_x_at(&world, x, y), 18, "bc fx");
    check_i32((int32_t)frame_y_at(&world, x, y), 18, "bc fy");

    check(active_at(&world, x + 1, y), "br active");
    check_i32((int32_t)type_at(&world, x + 1, y), TR_TILE_FALLEN_LOG, "br type");
    check_i32((int32_t)frame_x_at(&world, x + 1, y), 36, "br fx");
    check_i32((int32_t)frame_y_at(&world, x + 1, y), 18, "br fy");

    /* Placing again where already active returns 0 (WorldGen.cs:43620) */
    rc = tr_worldgen_place_tile(&sim, x, y, (int32_t)TR_TILE_FALLEN_LOG, true, false, -1, 0);
    check_i32(rc, 0, "place log on occupied tile rejected");

    /* Check3x2 during worldgen repairs broken ground under log to type 2 (Grass) */
    id = tr_tile_id(&world, x - 1, y + 1);
    world.tile_type[id] = 0;
    world.state[id].bits = 0;
    rc = tr_worldgen_check_3x2(&sim, x, y, (int32_t)TR_TILE_FALLEN_LOG);
    check_i32(rc, 0, "check_3x2 repair rc");
    check(active_at(&world, x - 1, y + 1), "repaired ground active");
    check_i32((int32_t)type_at(&world, x - 1, y + 1), TR_TILE_GRASS, "repaired ground grass");

    teardown(&sim, &world);
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    sim->verify = false;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    FILE *diagf;
    char diag[256];

    *gen_draws = 0;
    *gen_state = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B076);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b076 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 76;
    rc = tr_worldgen_pass_076_place_fallen_log(&sim);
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
    if (*gen_state != 0x91614ec11839edc4ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=91614ec11839edc4\n",
                (unsigned long long)*gen_state);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.oracle_digest != 0xdf1d508f8d198177ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar digest got=%016llx want=df1d508f8d198177\n",
                (unsigned long long)sim.gen_rand.oracle_digest);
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
    rc = tr_worldgen_match_boundary(&sim, B077, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        rewind(diagf);
        if (fgets(diag, sizeof(diag), diagf) != NULL) {
            size_t len = strlen(diag);
            if (len > 0 && diag[len - 1] == '\n')
                diag[len - 1] = '\0';
        }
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

int main(void)
{
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;

    test_allocators();
    test_inval();
    test_secret();
    test_place_log_unit();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit fallen log pass 76\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
