#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_058_life_crystals.h"
#include "terraria/worldgen_sim.h"

#define B058 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b058"
#define B059 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b059"

enum {
    SMALL_W = 80,
    SMALL_H = 40,
    SURF_Y = 12,
    ROCK_Y = 20,
    SEED = 12345,
    TR_TILE_STONE = 1,
    TR_TILE_HIVE = 225,
    SITE_P58_Y = 58000,
    SITE_P58_X = 58001,
    CALL_CAP = 262144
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

static void clear_column_above(tr_world_t *w, int32_t x, int32_t y_solid)
{
    int32_t y;

    for (y = 0; y < y_solid; y++) {
        size_t id = tr_tile_id(w, x, y);

        w->tile_type[id] = 0;
        w->state[id].bits = 0;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 0;
        w->liquid[id].amount = 0;
        w->liquid[id].flags = 0;
        w->wall_type[id] = 0;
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
    const char *h_pass;
    const char *h_help;
    const char *c_pass;
    const char *c_help;

    h_pass = first_existing(
        "include/terraria/worldgen_pass_058_life_crystals.h",
        "hellstone/include/terraria/worldgen_pass_058_life_crystals.h");
    h_help = first_existing(
        "include/terraria/worldgen_life_crystals_helpers.h",
        "hellstone/include/terraria/worldgen_life_crystals_helpers.h");
    c_pass = first_existing("src/worldgen/pass_058_life_crystals.c",
                            "hellstone/src/worldgen/pass_058_life_crystals.c");
    c_help = first_existing("src/worldgen/life_crystals_helpers.c",
                            "hellstone/src/worldgen/life_crystals_helpers.c");
    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(h_help) == 0, "helper header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    check(scan_tokens(c_help) == 0, "helper body closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed = 1;

    check_i32(tr_worldgen_pass_058_life_crystals(NULL), TR_WG_ERR_INVAL,
              "null sim");
    check_i32(tr_worldgen_add_life_crystal(NULL, 10, 10, &placed),
              TR_WG_ERR_INVAL, "helper null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_INVAL,
              "max_x 0");
    check_i32(tr_worldgen_add_life_crystal(&sim, 10, 10, NULL), TR_WG_ERR_INVAL,
              "helper null placed");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed = 1;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    check_i32(tr_worldgen_add_life_crystal(&sim, 10, 10, &placed),
              TR_WG_ERR_UNIMPLEMENTED, "helper remix");
    sim.identity.remix = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "worthy");
    sim.identity.for_the_worthy = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "bees");
    sim.identity.not_the_bees = false;
    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "tenth");
    teardown(&sim, &world);
}

static void test_place_and_rejects(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed = 0;
    int32_t i = 20;
    int32_t k = 10;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "place setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    clear_column_above(&world, i, k);
    clear_column_above(&world, i - 1, k);
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "place rc");
    check_i32(placed, 1, "placed");
    check_i32((int32_t)type_at(&world, i - 1, k - 2), TR_TILE_LIFE_CRYSTAL,
              "tl type");
    check_i32((int32_t)type_at(&world, i, k - 2), TR_TILE_LIFE_CRYSTAL,
              "tr type");
    check_i32((int32_t)type_at(&world, i - 1, k - 1), TR_TILE_LIFE_CRYSTAL,
              "bl type");
    check_i32((int32_t)type_at(&world, i, k - 1), TR_TILE_LIFE_CRYSTAL,
              "br type");
    check_i32((int32_t)frame_x_at(&world, i - 1, k - 2), 0, "tl fx");
    check_i32((int32_t)frame_x_at(&world, i, k - 2), 18, "tr fx");
    check_i32((int32_t)frame_y_at(&world, i - 1, k - 1), 18, "bl fy");
    check_i32((int32_t)frame_y_at(&world, i, k - 1), 18, "br fy");
    check(active_at(&world, i, k - 2), "tr active");

    placed = 1;
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "occupied rc");
    check_i32(placed, 0, "occupied reject");

    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    clear_column_above(&world, i, k);
    clear_column_above(&world, i - 1, k);
    id = tr_tile_id(&world, i, k - 2);
    world.liquid[id].flags = (uint8_t)TR_LIQUID_LAVA;
    placed = 1;
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "lava rc");
    check_i32(placed, 0, "lava reject");

    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    clear_column_above(&world, i, k);
    clear_column_above(&world, i - 1, k);
    id = tr_tile_id(&world, i, k - 2);
    world.liquid[id].flags = (uint8_t)TR_LIQUID_SHIMMER;
    placed = 1;
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "shimmer rc");
    check_i32(placed, 0, "shimmer reject");

    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    clear_column_above(&world, i, k);
    clear_column_above(&world, i - 1, k);
    world.wall_type[tr_tile_id(&world, i, k - 1)] = 7;
    placed = 1;
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "dungeon wall rc");
    check_i32(placed, 0, "dungeon wall reject");

    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    clear_column_above(&world, i, k);
    clear_column_above(&world, i - 1, k);
    id = tr_tile_id(&world, i - 1, k);
    world.state[id].bits |= TR_STATE_HALF_BLOCK;
    placed = 0;
    check_i32(tr_worldgen_add_life_crystal(&sim, i, 0, &placed), TR_WG_OK,
              "half rc");
    check_i32(placed, 1, "half placed");
    check((world.state[id].bits & TR_STATE_HALF_BLOCK) == 0, "half cleared");
    teardown(&sim, &world);
}

static void test_hive_flag_zero_count(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "hive setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 1);
    if (sim.tile_solid != NULL && sim.tile_solid_len > TR_TILE_HIVE)
        sim.tile_solid[TR_TILE_HIVE] = 1;
    check_i32(tr_worldgen_pass_058_life_crystals(&sim), TR_WG_OK, "zero count");
    check_u64(sim.gen_rand.draw_count, 0, "zero count no draws");
    if (sim.tile_solid != NULL && sim.tile_solid_len > TR_TILE_HIVE)
        check_i32((int32_t)sim.tile_solid[TR_TILE_HIVE], 0, "hive not solid");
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
    rc = tr_worldgen_load_boundary(&sim, B058);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b058 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 58;
    if (sim.verify) {
        (void)tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP);
    }
    rc = tr_worldgen_pass_058_life_crystals(&sim);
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
    if (*gen_draws != 1372ull) {
        fprintf(stderr, "exact_parity=0 sidecar draws got=%llu want=1372\n",
                (unsigned long long)*gen_draws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (*gen_state != 0x22ae48d92dd2c4c0ull) {
        fprintf(stderr,
                "exact_parity=0 sidecar state got=%016llx want=22ae48d92dd2c4c0\n",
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
    rc = tr_worldgen_match_boundary(&sim, B059, diagf != NULL ? diagf : stderr);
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

int main(void)
{
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;

    test_allocators();
    test_inval();
    test_secret();
    test_place_and_rejects();
    test_hive_flag_zero_count();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit life crystals pass 58\n");
    exact = run_exact(&gen_draws, &gen_state);
    g_exact_parity = exact;
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
