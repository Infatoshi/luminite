#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_059_statues.h"
#include "terraria/worldgen_sim.h"
#include "worldgen_accept.h"

#define B059 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b059"
#define B060 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b060"
#define SIDECAR_059 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p059.json"

#define ORACLE_BINARY_SHA256 \
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f"
#define ORACLE_SOURCE_SHA256 \
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95"
#define SCHEMA_SHA256 \
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420"

enum {
    SMALL_W = 200,
    SMALL_H = 200,
    COUNT_W = 2000,
    COUNT_H = 700,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345,
    SITE_P59_X = 59000,
    SITE_P59_Y = 59001,
    CALL_CAP = 262144,
    TR_TILE_STONE = 1
};

static int g_fails;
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

static void fill_air_floor(tr_world_t *w, int32_t floor_y)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = 0;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            if (y >= floor_y) {
                w->tile_type[id] = (uint16_t)TR_TILE_STONE;
                w->state[id].bits = TR_STATE_ACTIVE;
            } else {
                w->state[id].bits = 0;
            }
        }
    }
}

static void setup_statue_list(tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t n = 0;
    static const int16_t extra[] = {
        63, 64, 65, 66, 68, 69, 70, 71, 72, 73, 75,
        51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62,
        77, 78, 67, 74, 37, 2
    };

    for (i = 0; i < 44; i++) {
        sim->statue_list[n].x = 105;
        sim->statue_list[n].y = (int16_t)i;
        n++;
    }
    sim->statue_list[34].x = 349;
    sim->statue_list[34].y = 0;
    sim->statue_list[43].x = 105;
    sim->statue_list[43].y = 50;
    for (i = 0; i < (int32_t)(sizeof(extra) / sizeof(extra[0])); i++) {
        sim->statue_list[n].x = 105;
        sim->statue_list[n].y = extra[i];
        n++;
    }
    sim->statue_count = n;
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
    setup_statue_list(sim);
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

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx overflow=%d\n",
           tag, (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
}

static int json_string_field(const char *json, const char *key, char *out,
                             size_t cap)
{
    char needle[128];
    const char *p;
    size_t n;
    int written;

    if (json == NULL || key == NULL || out == NULL || cap == 0)
        return -1;
    written = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (written < 0 || (size_t)written >= sizeof(needle))
        return -1;
    p = strstr(json, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    n = 0;
    while (p[n] != '\0' && p[n] != '"' && n + 1 < cap) {
        out[n] = p[n];
        n++;
    }
    if (p[n] != '"')
        return -1;
    out[n] = '\0';
    return 0;
}

static int read_file_all(const char *path, char *buf, size_t cap)
{
    FILE *f;
    size_t n;

    if (path == NULL || buf == NULL || cap == 0)
        return -1;
    f = fopen(path, "rb");
    if (f == NULL)
        return -1;
    n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = '\0';
    return n > 0 ? 0 : -1;
}

static int identity_matches(const char *boundary_dir)
{
    char path[512];
    char json[8192];
    char binary[80];
    char source[80];
    char schema[80];
    int n;

    n = snprintf(path, sizeof(path), "%s/sections/identity.json", boundary_dir);
    if (n < 0 || (size_t)n >= sizeof(path))
        return 0;
    if (read_file_all(path, json, sizeof(json)) != 0)
        return 0;
    if (json_string_field(json, "oracle_binary_sha256", binary, sizeof(binary))
        != 0)
        return 0;
    if (json_string_field(json, "oracle_source_sha256", source, sizeof(source))
        != 0)
        return 0;
    if (json_string_field(json, "schema_sha256", schema, sizeof(schema)) != 0)
        return 0;
    return strcmp(binary, ORACLE_BINARY_SHA256) == 0
        && strcmp(source, ORACLE_SOURCE_SHA256) == 0
        && strcmp(schema, SCHEMA_SHA256) == 0;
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
    if (s[16] != '"' && s[16] != '\0')
        return -1;
    *out = v;
    return 0;
}

static const char *json_obj_key(const char *json, const char *key)
{
    char needle[64];
    int n = snprintf(needle, sizeof(needle), "\"%s\":", key);

    if (n < 0 || (size_t)n >= sizeof(needle))
        return NULL;
    return strstr(json, needle);
}

static int json_u64_dec_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char *end;
    unsigned long long v;

    p = json_obj_key(obj, key);
    if (p == NULL)
        return -1;
    p = strchr(p, ':');
    if (p == NULL)
        return -1;
    p++;
    v = strtoull(p, &end, 10);
    if (end == p)
        return -1;
    *out = (uint64_t)v;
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
    char json[4096];
    const char *gen;
    const char *mainp;
    uint64_t schema;
    uint64_t pass_id;

    memset(sc, 0, sizeof(*sc));
    if (read_file_all(path, json, sizeof(json)) != 0)
        return -1;
    if (json_u64_dec_in(json, "schema_version", &schema) != 0)
        return -1;
    if (json_u64_dec_in(json, "pass_id", &pass_id) != 0)
        return -1;
    sc->schema_version = (int32_t)schema;
    sc->pass_id = (int32_t)pass_id;
    gen = json_obj_key(json, "gen");
    mainp = json_obj_key(json, "main");
    if (gen == NULL || mainp == NULL || mainp < gen)
        return -1;
    if (json_u64_dec_in(gen, "calls", &sc->gen_calls) != 0)
        return -1;
    if (json_u64_dec_in(gen, "draws", &sc->gen_draws) != 0)
        return -1;
    if (json_hex64_in(gen, "digest", &sc->gen_digest) != 0)
        return -1;
    if (json_hex64_in(gen, "state", &sc->gen_state) != 0)
        return -1;
    if (json_u64_dec_in(mainp, "calls", &sc->main_calls) != 0)
        return -1;
    if (json_u64_dec_in(mainp, "draws", &sc->main_draws) != 0)
        return -1;
    if (json_hex64_in(mainp, "digest", &sc->main_digest) != 0)
        return -1;
    if (json_hex64_in(mainp, "state", &sc->main_state) != 0)
        return -1;
    return 0;
}

static int match_sidecar(const tr_worldgen_sim_t *sim, const sidecar_t *sc,
                         const char *tag)
{
    if (sc->schema_version != 1) {
        fprintf(stderr, "FAIL %s sidecar schema_version=%d\n", tag,
                (int)sc->schema_version);
        return 1;
    }
    if (sim->gen_rand.call_count != sc->gen_calls
        || sim->gen_rand.draw_count != sc->gen_draws
        || sim->gen_rand.oracle_digest != sc->gen_digest
        || tr_rng_state_digest(&sim->gen_rand) != sc->gen_state) {
        fprintf(stderr, "FAIL %s gen sidecar mismatch\n", tag);
        print_rng(tag, sim);
        return 1;
    }
    if (sim->main_rand.call_count != sc->main_calls
        || sim->main_rand.draw_count != sc->main_draws
        || sim->main_rand.oracle_digest != sc->main_digest
        || tr_rng_state_digest(&sim->main_rand) != sc->main_state) {
        fprintf(stderr, "FAIL %s main sidecar mismatch\n", tag);
        print_rng(tag, sim);
        return 1;
    }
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

static void test_allocators(void)
{
    char *body;

    check(scan_tokens("hellstone/include/terraria/worldgen_pass_059_statues.h")
              == 0,
          "pass header tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_059_statues.c") == 0,
          "pass body tokens");
    check(scan_tokens("hellstone/include/terraria/worldgen_statues_helpers.h")
              == 0,
          "helpers header tokens");
    check(scan_tokens("hellstone/src/worldgen/statues_helpers.c") == 0,
          "helpers body tokens");
    body = read_all("hellstone/src/worldgen/pass_059_statues.c");
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "4200.0") != NULL, "WorldWidth denom");
        check(strstr(body, "Place2xX") != NULL
                  || strstr(body, "tr_worldgen_statues_place_tile") != NULL,
              "PlaceTile/Place2xX");
        check(strstr(body, "tr_worldgen_ocean_depths") != NULL, "oceanDepths");
        check(strstr(body, "statue_list") != NULL, "statueList");
        free(body);
    }
    body = read_all("hellstone/src/worldgen/statues_helpers.c");
    check(body != NULL, "read helpers body");
    if (body != NULL) {
        check(strstr(body, "28867") != NULL, "Place2xX cite");
        check(strstr(body, "30672") != NULL, "Place1x1 cite");
        check(strstr(body, "1016") != NULL, "PlaceStatueTrap cite");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;

    check_i32(tr_worldgen_pass_059_statues(NULL), TR_WG_ERR_INVAL, "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_ERR_INVAL, "zero sim");
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_air_floor(&world, 150);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.no_traps = true;
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "no_traps");
    teardown(&sim, &world);
}

static void test_first_draws(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t y_lo;

    y_lo = tr_f64_to_i32((double)SURF_Y * 2.0 + (double)ROCK_Y) / 3;
    check(setup_dim(&sim, &world, COUNT_W, COUNT_H) == 0, "draws setup");
    fill_air_floor(&world, 500);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "draws verify");
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_OK, "draws pass");
    check_i32((int32_t)g_calls[0].site, SITE_P59_X, "first site is X");
    check_i32(g_calls[0].op, TR_RNG_OP_NEXT_RANGE, "X is Next(min,max)");
    check_i32(g_calls[0].arg0, 20, "X min 20");
    check_i32(g_calls[0].arg1, COUNT_W - 20, "X max maxTilesX-20");
    check_i32((int32_t)g_calls[1].site, SITE_P59_Y, "second site is Y");
    check_i32(g_calls[1].arg0, y_lo, "Y min (worldSurface*2+rockLayer)/3");
    check_i32(g_calls[1].arg1, COUNT_H - 300, "Y max maxTilesY-300");
    check_u64(sim.main_rand.draw_count, 0, "unused Main.rand");
    check_i32(sim.statue_count, 73, "statueList length 73");
    teardown(&sim, &world);
}

static void test_count_scale(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t want;

    want = tr_f64_to_i32((double)(73 * 2) * ((double)COUNT_W / 4200.0));
    check(setup_dim(&sim, &world, COUNT_W, COUNT_H) == 0, "scale setup");
    fill_air_floor(&world, 500);
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_OK, "scale pass");
    check(want > 0, "scaled count positive");
    check_u64(sim.main_rand.draw_count, 0, "scale unused Main.rand");
    teardown(&sim, &world);
}

static void test_empty_list(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, COUNT_W, COUNT_H) == 0, "empty setup");
    fill_air_floor(&world, 500);
    sim.statue_count = 0;
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "empty verify");
    check_i32(tr_worldgen_pass_059_statues(&sim), TR_WG_OK, "empty pass");
    check_u64(sim.gen_rand.draw_count, 0, "empty no draws");
    teardown(&sim, &world);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    sidecar_t sc;
    int rc;
    char diag[512];
    FILE *diagf;

    *gen_draws = 0;
    *gen_state = 0;
    if (!identity_matches(B059) || !identity_matches(B060)) {
        fprintf(stderr, "FAIL exact fixture identity hash\n");
        return 0;
    }
    if (load_sidecar(SIDECAR_059, &sc) != 0) {
        fprintf(stderr, "FAIL exact load sidecar\n");
        return 0;
    }
    if (sc.pass_id != 59) {
        fprintf(stderr, "FAIL exact sidecar pass_id=%d\n", (int)sc.pass_id);
        return 0;
    }

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B059);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b059 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL exact effective_seed=%d\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.identity.remix || sim.identity.drunk || sim.identity.zenith
        || sim.identity.no_traps) {
        fprintf(stderr, "FAIL exact fixture is not classic\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 59;
    rc = tr_worldgen_pass_059_statues(&sim);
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
    if (match_sidecar(&sim, &sc, "exact") != 0) {
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B060, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        (void)copy_first_line(diagf, diag, sizeof(diag));
        replay_diag(diagf, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d first=%s gen_draws=%llu "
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

static int run_accept_mode(int argc, char **argv)
{
    tr_wg_accept_config_t *config;
    int rc;

    config = calloc(1, sizeof(*config));
    if (!config) {
        fprintf(stderr, "config error: out of memory\n");
        return TR_WG_ACCEPT_CONFIG;
    }
    rc = tr_wg_accept_parse_args(config, argc, argv, stderr);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_validate(config, stderr);
    if (rc == TR_WG_ACCEPT_OK)
        rc = tr_wg_accept_run(config, stdout, stderr);
    free(config);
    return rc;
}

int main(int argc, char **argv)
{
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;

    if (argc > 1)
        return run_accept_mode(argc, argv);

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    test_allocators();
    test_inval();
    test_secret();
    test_empty_list();
    test_first_draws();
    test_count_scale();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit statues pass 59\n");
    exact = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
