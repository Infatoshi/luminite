#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_043_living_trees.h"
#include "terraria/worldgen_sim.h"

#define B043 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b043"
#define B044 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b044"
#define SIDECAR \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p043.json"

enum {
    SMALL_W = 200,
    SMALL_H = 200,
    SURF_Y = 50,
    ROCK_Y = 80,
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
        || strstr(code, "mmap") != NULL || strstr(code, "free(") != NULL) {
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

    check(scan_tokens("hellstone/include/terraria/worldgen_pass_043_living_trees.h")
              == 0,
          "pass header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_043_living_trees.c") == 0,
          "pass body closed tokens");
    check(scan_tokens("hellstone/include/terraria/worldgen_living_tree.h") == 0,
          "helper header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/living_tree.c") == 0,
          "helper body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_043_living_trees.c");
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "9241") != NULL, "cites pass lambda");
        check(strstr(body, "4200.0") != NULL, "WorldWidth denom");
        check(strstr(body, "TR_WORLDGEN_BEACH_DISTANCE") != NULL,
              "beachDistance");
        check(strstr(body, "tile_solid[TR_TILE_LEAF_BLOCK]") != NULL
                  || strstr(body, "tile_solid[192]") != NULL,
              "tileSolid[192]=false");
        free(body);
    }
    body = read_all("hellstone/src/worldgen/living_tree.c");
    check(body != NULL, "read helper body");
    if (body != NULL) {
        check(strstr(body, "16357") != NULL, "cites GrowLivingTree");
        check(strstr(body, "17390") != NULL, "cites GrowLivingTree_MakePassage");
        check(strstr(body, "17090") != NULL,
              "cites GrowLivingTree_HorizontalTunnel");
        check(strstr(body, "17563") != NULL, "cites GrowLivingTreePassageRoom");
        check(strstr(body, "tr_worldgen_add_buried_chest") != NULL,
              "uses buried chest workspace");
        check(strstr(body, "tr_worldgen_solid_tile") != NULL, "uses SolidTile");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_living_tree_workspace_t ws;

    check_i32(tr_worldgen_pass_043_living_trees(NULL, NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_043_living_trees(&sim, NULL), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    memset(&ws, 0, sizeof(ws));
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_043_living_trees(&sim, &ws), TR_WG_ERR_INVAL,
              "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_living_tree_workspace_t ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    memset(&ws, 0, sizeof(ws));
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_043_living_trees(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_043_living_trees(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    teardown(&sim, &world);
}

static int json_obj_key(const char *json, const char *key, const char **out)
{
    char needle[64];
    const char *p;
    int n;

    n = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    p = strstr(json, needle);
    if (p == NULL)
        return -1;
    *out = p + (size_t)n;
    return 0;
}

static int json_u64_dec_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char needle[64];
    int n;
    uint64_t v = 0;
    int seen = 0;

    n = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    p = strstr(obj, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    while (*p == ' ')
        p++;
    if (*p < '0' || *p > '9')
        return -1;
    while (*p >= '0' && *p <= '9') {
        v = v * 10u + (uint64_t)(*p - '0');
        p++;
        seen = 1;
    }
    if (!seen)
        return -1;
    *out = v;
    return 0;
}

static int parse_hex64(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    for (i = 0; i < 16; i++) {
        char c = s[i];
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

static int json_hex64_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char needle[64];
    int n;

    n = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    p = strstr(obj, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    return parse_hex64(p, out);
}

typedef struct {
    int32_t schema_version;
    int32_t pass_id;
    uint64_t gen_calls;
    uint64_t gen_draws;
    uint64_t gen_digest;
    uint64_t gen_state;
    uint64_t main_calls;
    uint64_t main_draws;
    uint64_t main_digest;
    uint64_t main_state;
} sidecar_t;

static int load_sidecar(const char *path, sidecar_t *sc)
{
    char *json;
    const char *gen;
    const char *mainp;
    uint64_t schema;
    uint64_t pass_id;
    int rc = -1;

    memset(sc, 0, sizeof(*sc));
    json = read_all(path);
    if (json == NULL)
        return -1;
    if (json_u64_dec_in(json, "schema_version", &schema) != 0)
        goto done;
    if (json_u64_dec_in(json, "pass_id", &pass_id) != 0)
        goto done;
    sc->schema_version = (int32_t)schema;
    sc->pass_id = (int32_t)pass_id;
    if (json_obj_key(json, "gen", &gen) != 0)
        goto done;
    if (json_obj_key(json, "main", &mainp) != 0)
        goto done;
    if (mainp < gen)
        goto done;
    if (json_u64_dec_in(gen, "calls", &sc->gen_calls) != 0)
        goto done;
    if (json_u64_dec_in(gen, "draws", &sc->gen_draws) != 0)
        goto done;
    if (json_hex64_in(gen, "digest", &sc->gen_digest) != 0)
        goto done;
    if (json_hex64_in(gen, "state", &sc->gen_state) != 0)
        goto done;
    if (json_u64_dec_in(mainp, "calls", &sc->main_calls) != 0)
        goto done;
    if (json_u64_dec_in(mainp, "draws", &sc->main_draws) != 0)
        goto done;
    if (json_hex64_in(mainp, "digest", &sc->main_digest) != 0)
        goto done;
    if (json_hex64_in(mainp, "state", &sc->main_state) != 0)
        goto done;
    rc = 0;
done:
    free(json);
    return rc;
}

static int match_sidecar(const tr_worldgen_sim_t *sim, const sidecar_t *sc,
                         const char *tag)
{
    if (sc->schema_version != 1 || sc->pass_id != 43) {
        fprintf(stderr, "FAIL %s sidecar header schema=%d pass=%d\n", tag,
                (int)sc->schema_version, (int)sc->pass_id);
        return 1;
    }
    if (sim->gen_rand.call_count != sc->gen_calls
        || sim->gen_rand.draw_count != sc->gen_draws
        || tr_rng_state_digest(&sim->gen_rand) != sc->gen_state) {
        fprintf(stderr,
                "FAIL %s gen sidecar mismatch draws=%llu want=%llu "
                "state=%016llx want=%016llx\n",
                tag, (unsigned long long)sim->gen_rand.draw_count,
                (unsigned long long)sc->gen_draws,
                (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
                (unsigned long long)sc->gen_state);
        return 1;
    }
    if (sim->main_rand.call_count != sc->main_calls
        || sim->main_rand.draw_count != sc->main_draws
        || tr_rng_state_digest(&sim->main_rand) != sc->main_state) {
        fprintf(stderr, "FAIL %s main sidecar mismatch\n", tag);
        return 1;
    }
    return 0;
}

static int pass_043_wrap(tr_worldgen_sim_t *sim)
{
    tr_worldgen_living_tree_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    return tr_worldgen_pass_043_living_trees(sim, &ws);
}

static int bind_local_driver(void)
{
    tr_worldgen_pass_info_t *row;

    row = (tr_worldgen_pass_info_t *)tr_worldgen_pass_info(43);
    if (row == NULL)
        return -1;
    row->fn = pass_043_wrap;
    return 0;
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

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_living_tree_workspace_t ws;
    sidecar_t sc;
    int rc;
    FILE *diagf;
    int sidecar_ok;

    *gen_draws = 0;
    *gen_state = 0;
    if (bind_local_driver() != 0) {
        fprintf(stderr, "FAIL exact bind driver\n");
        return 0;
    }
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B043);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b043 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 43;
    memset(&ws, 0, sizeof(ws));
    rc = tr_worldgen_pass_043_living_trees(&sim, &ws);
    *gen_draws = sim.gen_rand.draw_count;
    *gen_state = tr_rng_state_digest(&sim.gen_rand);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 pass_rc=%d gen_draws=%llu\n", rc,
                (unsigned long long)sim.gen_rand.draw_count);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    sidecar_ok = 0;
    if (load_sidecar(SIDECAR, &sc) == 0)
        sidecar_ok = match_sidecar(&sim, &sc, "p043") == 0;
    else
        fprintf(stderr, "FAIL load sidecar %s\n", SIDECAR);
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B044, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK || !sidecar_ok) {
        fprintf(stderr,
                "exact_parity=0 match_rc=%d sidecar_ok=%d gen_draws=%llu "
                "gen_state=%016llx\n",
                rc, sidecar_ok, (unsigned long long)sim.gen_rand.draw_count,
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

    test_allocators();
    test_inval();
    test_secret();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit living trees pass 43\n");
    g_exact_parity = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", g_exact_parity,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return g_exact_parity ? 0 : 1;
}
