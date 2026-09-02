#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_oasis_helpers.h"
#include "terraria/worldgen_pass_052_oasis.h"
#include "terraria/worldgen_sim.h"

#define B052 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b052"
#define B053 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b053"
#define SIDECAR_052 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p052.json"

enum {
    SMALL_W = 16,
    SMALL_H = 24,
    SURF_Y = 150,
    ROCK_Y = 180,
    SEED = 12345,
    TR_TILE_SAND = 53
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

static int pass_052_entry(tr_worldgen_sim_t *sim)
{
    tr_worldgen_oasis_workspace_t ws;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_052_oasis(sim, &ws);
}

static void register_pass_052(void)
{
    size_t count = 0;
    tr_worldgen_pass_info_t *table;

    table = (tr_worldgen_pass_info_t *)tr_worldgen_pass_table(&count);
    if (table != NULL && count > 52)
        table[52].fn = pass_052_entry;
}

static void test_allocators(void)
{
    const char *h_pass;
    const char *h_help;
    const char *c_pass;
    const char *c_help;
    char *body;

    h_pass = pick_path("hellstone/include/terraria/worldgen_pass_052_oasis.h",
                       "include/terraria/worldgen_pass_052_oasis.h");
    h_help = pick_path("hellstone/include/terraria/worldgen_oasis_helpers.h",
                       "include/terraria/worldgen_oasis_helpers.h");
    c_pass = pick_path("hellstone/src/worldgen/pass_052_oasis.c",
                       "src/worldgen/pass_052_oasis.c");
    c_help = pick_path("hellstone/src/worldgen/oasis_helpers.c",
                       "src/worldgen/oasis_helpers.c");
    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(h_help) == 0, "helper header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    check(scan_tokens(c_help) == 0, "helper body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "9759") != NULL, "cites pass lambda");
        check(strstr(body, "tr_worldgen_place_oasis") != NULL,
              "calls PlaceOasis");
        check(strstr(body, "TR_WORLDGEN_BEACH_DISTANCE") != NULL,
              "uses beachDistance helper");
        check(strstr(body, "INTEGRATE") != NULL, "marks oasis array stand-in");
        check(strstr(body, "tr_f64_to_i32") != NULL, "casts Main.worldSurface");
        free(body);
    }
    body = read_all(c_help);
    check(body != NULL, "read helper body");
    if (body != NULL) {
        check(strstr(body, "5919") != NULL, "cites PlaceOasis");
        check(strstr(body, "Vector2D.cs 106") != NULL, "cites Distance");
        check(strstr(body, "Tile.TML.VanillaRemapping.cs 159") != NULL,
              "cites lava(false)");
        check(strstr(body, "tr_worldgen_tile_in_array") != NULL,
              "uses tile_in_array helper");
        check(strstr(body, "tr_worldgen_tile_solid") != NULL,
              "uses tileSolid helper");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;
    int placed;

    memset(&ws, 0, sizeof(ws));
    check_i32(tr_worldgen_pass_052_oasis(NULL, &ws), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    check_i32(tr_worldgen_pass_052_oasis(&sim, NULL), TR_WG_ERR_INVAL,
              "null workspace");
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_INVAL,
              "max_x 0");
    placed = 1;
    check_i32(tr_worldgen_place_oasis(NULL, &ws, 0, 0, &placed),
              TR_WG_ERR_INVAL, "place null sim");
    check_i32(placed, 0, "place null clears placed");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "not_the_bees");
    sim.identity.not_the_bees = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_UNIMPLEMENTED,
              "zenith");
    teardown(&sim, &world);
}

static void test_small_world_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    /* maxTilesX/2100 == 1 so the attempt loop always runs; Y is OOB. */
    check(setup_dim(&sim, &world, 2100, SMALL_H) == 0, "small setup");
    fill_all(&world, 0, 0);
    check_i32(tr_worldgen_pass_052_oasis(&sim, &ws), TR_WG_ERR_RANGE,
              "PlaceOasis Y OOB on short world");
    teardown(&sim, &world);
}

static void test_place_rejects_active(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_oasis_workspace_t ws;
    int placed;

    memset(&ws, 0, sizeof(ws));
    check(setup_dim(&sim, &world, 200, 200) == 0, "reject setup");
    fill_all(&world, (uint16_t)TR_TILE_SAND, 1);
    placed = 1;
    check_i32(tr_worldgen_place_oasis(&sim, &ws, 100, 50, &placed), TR_WG_OK,
              "active start");
    check_i32(placed, 0, "active start not placed");
    check_u64(sim.gen_rand.draw_count, 0, "active start unused gen");
    teardown(&sim, &world);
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

    register_pass_052();
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B052);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b052 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 52, 53);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B053, diagf != NULL ? diagf : stderr);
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
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sidecar_gen_state(SIDECAR_052, &want_draws, &want_state) != 0) {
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
                (unsigned long long)want_draws, (unsigned long long)got_state,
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
    test_small_world_range();
    test_place_rejects_active();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit oasis pass 52\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}
