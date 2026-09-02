#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_053_shell_piles.h"
#include "terraria/worldgen_sim.h"

#define B053 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b053"
#define B054 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b054"
#define SIDECAR_053 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p053.json"

enum {
    SMALL_W = 120,
    SMALL_H = 40,
    SURF_Y = 20,
    ROCK_Y = 28,
    SEED = 12345,
    LEFT_X = 40,
    RIGHT_X = 80,
    SAND_Y = 18,
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1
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

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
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

static int bind_local_driver(void)
{
    tr_worldgen_pass_info_t *row;

    row = (tr_worldgen_pass_info_t *)tr_worldgen_pass_info(53);
    if (row == NULL)
        return -1;
    row->fn = tr_worldgen_pass_053_shell_piles;
    return 0;
}

static void test_allocators(void)
{
    const char *h_pass;
    const char *c_pass;
    char *body;

    h_pass = pick_path(
        "hellstone/include/terraria/worldgen_pass_053_shell_piles.h",
        "include/terraria/worldgen_pass_053_shell_piles.h");
    c_pass = pick_path("hellstone/src/worldgen/pass_053_shell_piles.c",
                       "src/worldgen/pass_053_shell_piles.c");
    check(scan_tokens(h_pass) == 0, "header closed tokens");
    check(scan_tokens(c_pass) == 0, "body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "WorldGen.cs 9778") != NULL, "cites pass lambda");
        check(strstr(body, "WorldGen.cs 5606") != NULL, "cites ShellPile");
        check(strstr(body, "tr_worldgen_solid_tile") != NULL, "uses SolidTile");
        check(strstr(body, "shell_start_x_left") != NULL, "writes GenVars left");
        check(strstr(body, "shellStartXLeft") != NULL
                  || strstr(body, "shell_start_x_left = cs_add") != NULL,
              "preserves right-branch XLeft write");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed;

    check_i32(tr_worldgen_pass_053_shell_piles(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check_i32(tr_worldgen_shell_pile(NULL, 0, 0, &placed), TR_WG_ERR_INVAL,
              "pile null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_INVAL,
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
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "dont_starve");
    sim.identity.dont_starve = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "not_the_bees");
    sim.identity.not_the_bees = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "zenith");
    teardown(&sim, &world);
}

static void test_shell_pile_rejects(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "reject setup");
    fill_all(&world, 0, 0);
    set_tile(&world, 40, 15, (uint16_t)TR_TILE_STONE, 1);
    placed = 1;
    check_i32(tr_worldgen_shell_pile(&sim, 40, 5, &placed), TR_WG_OK,
              "stone pile rc");
    check_i32(placed, 0, "stone is not sand");
    check_u64(sim.gen_rand.draw_count, 0, "reject stone consumes no gen");

    fill_all(&world, 0, 0);
    set_tile(&world, 40, 15, (uint16_t)TR_TILE_SAND_P53, 1);
    world.wall_type[tr_tile_id(&world, 40, 15)] = 1;
    placed = 1;
    check_i32(tr_worldgen_shell_pile(&sim, 40, 5, &placed), TR_WG_OK,
              "wall pile rc");
    check_i32(placed, 0, "walled sand rejected");
    check_u64(sim.gen_rand.draw_count, 0, "reject wall consumes no gen");

    fill_all(&world, 0, 0);
    placed = 1;
    check_i32(tr_worldgen_shell_pile(&sim, 40, 5, &placed), TR_WG_OK,
              "air pile rc");
    check_i32(placed, 0, "no solid before worldSurface");
    teardown(&sim, &world);
}

static void test_shell_pile_places(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed;
    int32_t y;
    int saw_shell;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "place setup");
    fill_all(&world, 0, 0);
    set_tile(&world, 40, 15, (uint16_t)TR_TILE_SAND_P53, 1);
    placed = 0;
    check_i32(tr_worldgen_shell_pile(&sim, 40, 5, &placed), TR_WG_OK,
              "place pile rc");
    check_i32(placed, 1, "sand pile placed");
    check(sim.gen_rand.draw_count > 0, "place consumes genRand");
    saw_shell = 0;
    for (y = 0; y < world.height; y++) {
        if (active_at(&world, 40, y)
            && type_at(&world, 40, y) == (uint16_t)TR_TILE_SHELL_PILE)
            saw_shell = 1;
    }
    check(saw_shell, "wrote tile 495");
    teardown(&sim, &world);
}

static void test_scan_updates_left(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t i;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "scan setup");
    fill_all(&world, 0, 0);
    sim.shell_start_x_left = LEFT_X;
    sim.shell_start_y_left = SAND_Y;
    sim.shell_start_x_right = RIGHT_X;
    sim.shell_start_y_right = SAND_Y;
    for (i = 0; i < SMALL_W; i++)
        set_tile(&world, i, SAND_Y, (uint16_t)TR_TILE_SAND_P53, 1);
    set_tile(&world, LEFT_X - 1, SAND_Y, 0, 0);
    world.liquid[tr_tile_id(&world, LEFT_X - 1, SAND_Y)].amount = 200;
    set_tile(&world, LEFT_X, SAND_Y - 1, 0, 0);
    check_i32(tr_worldgen_pass_053_shell_piles(&sim), TR_WG_OK, "scan pass");
    check(sim.shell_start_y_left <= 18, "left Y dropped by 50 after scan");
    check_u64(sim.main_rand.draw_count, 0, "scan unused main");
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
    int32_t i;

    check(setup_dim(&a, &wa, SMALL_W, SMALL_H) == 0, "repeat a");
    check(setup_dim(&b, &wb, SMALL_W, SMALL_H) == 0, "repeat b");
    fill_all(&wa, 0, 0);
    fill_all(&wb, 0, 0);
    a.shell_start_x_left = LEFT_X;
    a.shell_start_y_left = SAND_Y;
    a.shell_start_x_right = RIGHT_X;
    a.shell_start_y_right = SAND_Y;
    b.shell_start_x_left = LEFT_X;
    b.shell_start_y_left = SAND_Y;
    b.shell_start_x_right = RIGHT_X;
    b.shell_start_y_right = SAND_Y;
    for (i = 0; i < SMALL_W; i++) {
        set_tile(&wa, i, SAND_Y, (uint16_t)TR_TILE_SAND_P53, 1);
        set_tile(&wb, i, SAND_Y, (uint16_t)TR_TILE_SAND_P53, 1);
    }
    check_i32(tr_worldgen_pass_053_shell_piles(&a), TR_WG_OK, "repeat a run");
    check_i32(tr_worldgen_pass_053_shell_piles(&b), TR_WG_OK, "repeat b run");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat draws");
    check_i32(a.shell_start_x_left, b.shell_start_x_left, "repeat x left");
    check_i32(a.shell_start_y_left, b.shell_start_y_left, "repeat y left");
    check_i32(a.shell_start_x_right, b.shell_start_x_right, "repeat x right");
    check_i32(a.shell_start_y_right, b.shell_start_y_right, "repeat y right");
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
    rc = tr_worldgen_load_boundary(&sim, B053);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b053 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (bind_local_driver() != 0) {
        fprintf(stderr, "FAIL exact bind driver\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    rc = tr_worldgen_run_range(&sim, 53, 54);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B054, diagf != NULL ? diagf : stderr);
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
    if (sidecar_gen_state(SIDECAR_053, &want_draws, &want_state, &want_digest)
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
    int exact;

    test_allocators();
    test_inval();
    test_secret();
    test_shell_pile_rejects();
    test_shell_pile_places();
    test_scan_updates_left();
    test_repeat();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit shell piles pass 53\n");
    exact = run_exact();
    g_exact_parity = exact;
    printf("exact_parity=%d\n", exact);
    return exact ? 0 : 1;
}
