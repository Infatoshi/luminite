#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_driver.h"
#include "terraria/worldgen_pass_034_mountain_caves.h"
#include "terraria/worldgen_sim.h"

#define B034 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b034"
#define B035 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b035"
#define SIDECAR_034 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p034.json"

enum {
    SMALL_W = 32,
    SMALL_H = 24,
    UNIT_W = 80,
    UNIT_H = 60,
    SURF_Y = 8,
    ROCK_Y = 20,
    SEED = 12345,
    SITE_P34_OPEN_SIZE = 3400,
    SITE_P34_OPEN_DIR = 3401,
    SITE_P34_OPEN_KEEP = 3402,
    SITE_P34_OPEN_STR = 3403,
    SITE_P34_PASS_STEPS = 3413,
    SITE_P34_CAV_SIZE = 3406,
    CALL_CAP = 262144,
    TR_TILE_SAND = 53,
    TR_TILE_STONE = 1,
    TR_WALL_DIRT = 2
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

static const char *pick_path(const char *a, const char *b)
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

static void fill_all(tr_world_t *w, uint16_t type, uint16_t wall, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            w->wall_type[id] = wall;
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
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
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

static int json_obj_key(const char *json, const char *key, const char **out)
{
    char needle[64];
    int n;

    n = snprintf(needle, sizeof(needle), "\"%s\":", key);
    if (n < 0 || (size_t)n >= sizeof(needle))
        return -1;
    *out = strstr(json, needle);
    return (*out == NULL) ? -1 : 0;
}

static int json_u64_dec_in(const char *obj, const char *key, uint64_t *out)
{
    const char *p;
    char *end;
    unsigned long long v;

    if (json_obj_key(obj, key, &p) != 0)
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
    if (sc->schema_version != 1 || sc->pass_id != 34) {
        fprintf(stderr, "FAIL %s sidecar header schema=%d pass=%d\n", tag,
                (int)sc->schema_version, (int)sc->pass_id);
        return 1;
    }
    if (sim->gen_rand.call_count != sc->gen_calls
        || sim->gen_rand.draw_count != sc->gen_draws
        || sim->gen_rand.oracle_digest != sc->gen_digest
        || tr_rng_state_digest(&sim->gen_rand) != sc->gen_state) {
        fprintf(stderr,
                "FAIL %s gen sidecar mismatch draws=%llu want=%llu "
                "state=%016llx want=%016llx digest=%016llx want=%016llx\n",
                tag, (unsigned long long)sim->gen_rand.draw_count,
                (unsigned long long)sc->gen_draws,
                (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
                (unsigned long long)sc->gen_state,
                (unsigned long long)sim->gen_rand.oracle_digest,
                (unsigned long long)sc->gen_digest);
        return 1;
    }
    if (sim->main_rand.call_count != sc->main_calls
        || sim->main_rand.draw_count != sc->main_draws
        || sim->main_rand.oracle_digest != sc->main_digest
        || tr_rng_state_digest(&sim->main_rand) != sc->main_state) {
        fprintf(stderr, "FAIL %s main sidecar mismatch\n", tag);
        return 1;
    }
    return 0;
}

static int bind_local_driver(void)
{
    tr_worldgen_pass_info_t *row;

    row = (tr_worldgen_pass_info_t *)tr_worldgen_pass_info(34);
    if (row == NULL)
        return -1;
    row->fn = tr_worldgen_pass_034_mountain_caves;
    return 0;
}

static void test_allocators(void)
{
    const char *h_pass;
    const char *c_pass;
    const char *h_cav;
    const char *c_cav;
    char *body;

    h_pass = pick_path("hellstone/include/terraria/worldgen_pass_034_mountain_caves.h",
                       "include/terraria/worldgen_pass_034_mountain_caves.h");
    c_pass = pick_path("hellstone/src/worldgen/pass_034_mountain_caves.c",
                       "src/worldgen/pass_034_mountain_caves.c");
    h_cav = pick_path("hellstone/include/terraria/worldgen_cavinator.h",
                      "include/terraria/worldgen_cavinator.h");
    c_cav = pick_path("hellstone/src/worldgen/cavinator.c",
                      "src/worldgen/cavinator.c");
    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    check(scan_tokens(h_cav) == 0, "cavinator header closed tokens");
    check(scan_tokens(c_cav) == 0, "cavinator body closed tokens");
    body = read_all(c_pass);
    check(body != NULL, "read pass body");
    if (body != NULL) {
        check(strstr(body, "CaveOpenater") != NULL
                  || strstr(body, "cave_openater") != NULL,
              "CaveOpenater call");
        check(strstr(body, "Cavinator") != NULL
                  || strstr(body, "cavinator") != NULL,
              "Cavinator call");
        check(strstr(body, "num_mcaves") != NULL, "numMCaves loop");
        check(strstr(body, "40") != NULL && strstr(body, "50") != NULL,
              "Next(40, 50)");
        free(body);
    }
    body = read_all(c_cav);
    check(body != NULL, "read cavinator body");
    if (body != NULL) {
        check(strstr(body, "0.4") != NULL, "ellipse 0.4");
        check(strstr(body, "TR_TILE_SAND") != NULL || strstr(body, "53") != NULL,
              "sand skip");
        check(strstr(body, "main_rock_layer") != NULL, "Main.rockLayer");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_034_mountain_caves(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check_i32(tr_worldgen_cavinator(NULL, 0, 0, 1), TR_WG_ERR_INVAL,
              "null cavinator");
    check_i32(tr_worldgen_cave_openater(NULL, 0, 0), TR_WG_ERR_INVAL,
              "null openater");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 0, 1);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_INVAL,
              "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 0, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.dont_starve = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "dont_starve");
    sim.identity.dont_starve = false;
    sim.identity.tenth_anniversary = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "tenth_anniversary");
    sim.identity.tenth_anniversary = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "not_the_bees");
    sim.identity.not_the_bees = false;
    sim.identity.for_the_worthy = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "for_the_worthy");
    sim.identity.for_the_worthy = false;
    sim.identity.no_traps = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "no_traps");
    sim.identity.no_traps = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_ERR_UNIMPLEMENTED,
              "zenith");
    teardown(&sim, &world);
}

static void test_zero_caves(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "zero setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 0, 1);
    sim.num_mcaves = 0;
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "zero verify");
    check_i32(tr_worldgen_pass_034_mountain_caves(&sim), TR_WG_OK, "zero pass");
    check_u64(sim.gen_rand.draw_count, 0, "zero caves draws none");
    check_u64(sim.main_rand.draw_count, 0, "zero unused Main.rand");
    teardown(&sim, &world);
}

static void test_first_draws(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;

    check(setup_dim(&sim, &world, UNIT_W, UNIT_H) == 0, "draws setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 0, 1);
    sim.num_mcaves = 1;
    sim.m_cave_x[0] = 20;
    sim.m_cave_y[0] = 10;
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "draws verify");
    rc = tr_worldgen_pass_034_mountain_caves(&sim);
    check(rc == TR_WG_OK, "draws pass");
    if (rc == TR_WG_OK) {
        check_i32((int32_t)g_calls[0].site, SITE_P34_OPEN_SIZE,
                  "first site is CaveOpenater size");
        check_i32(g_calls[0].op, TR_RNG_OP_NEXT_RANGE, "size is Next(min,max)");
        check_i32(g_calls[0].arg0, 7, "open size min 7");
        check_i32(g_calls[0].arg1, 12, "open size max 12");
        check_i32((int32_t)g_calls[1].site, SITE_P34_OPEN_DIR, "second is dir");
        check_i32(g_calls[1].op, TR_RNG_OP_NEXT_MAX, "dir is Next(max)");
        check_i32(g_calls[1].arg0, 2, "dir max 2");
        check_i32((int32_t)g_calls[2].site, SITE_P34_OPEN_KEEP, "third is keep");
        check(count_site(&sim.gen_rand, (uint32_t)SITE_P34_OPEN_STR) == 1,
              "wall 0 openater carves once");
        check(count_site(&sim.gen_rand, (uint32_t)SITE_P34_PASS_STEPS) == 1,
              "one Next(40, 50) after openater");
        check(count_site(&sim.gen_rand, (uint32_t)SITE_P34_CAV_SIZE) >= 1,
              "cavinator size draw");
        check_u64(sim.main_rand.draw_count, 0, "unused Main.rand");
    }
    teardown(&sim, &world);
}

static void test_sand_skip(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;
    uint32_t bits_open;
    uint32_t bits_cav;

    check(setup_dim(&sim, &world, UNIT_W, UNIT_H) == 0, "sand setup");
    fill_all(&world, (uint16_t)TR_TILE_SAND, 0, 1);
    id = tr_tile_id(&world, 20, 10);
    check_i32(tr_worldgen_cave_openater(&sim, 20, 10), TR_WG_OK, "open sand");
    bits_open = world.state[id].bits;
    check((bits_open & TR_STATE_ACTIVE) == 0, "CaveOpenater clears sand");
    fill_all(&world, (uint16_t)TR_TILE_SAND, 0, 1);
    tr_rng_stream_seed(&sim.gen_rand, SEED);
    check_i32(tr_worldgen_cavinator(&sim, 20, 10, 0), TR_WG_OK, "cav sand");
    bits_cav = world.state[id].bits;
    check((bits_cav & TR_STATE_ACTIVE) != 0, "Cavinator keeps sand");
    teardown(&sim, &world);
}

static void test_openater_half(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t i;
    int saw_keep = 0;

    check(setup_dim(&sim, &world, UNIT_W, UNIT_H) == 0, "half setup");
    fill_all(&world, (uint16_t)TR_TILE_STONE, 0, 1);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "half verify");
    check_i32(tr_worldgen_cave_openater(&sim, 10, 8), TR_WG_OK, "open left");
    for (i = 0; i < sim.gen_rand.call_count && i < CALL_CAP; i++) {
        if (g_calls[i].site == (uint32_t)SITE_P34_OPEN_KEEP) {
            check_i32(g_calls[i].arg0, 10, "keep is Next(10)");
            saw_keep = 1;
            break;
        }
    }
    check(saw_keep, "saw keep draw");
    check_u64(sim.main_rand.draw_count, 0, "half unused Main.rand");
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

    check(setup_dim(&a, &wa, UNIT_W, UNIT_H) == 0, "repeat a");
    check(setup_dim(&b, &wb, UNIT_W, UNIT_H) == 0, "repeat b");
    fill_all(&wa, (uint16_t)TR_TILE_STONE, 0, 1);
    fill_all(&wb, (uint16_t)TR_TILE_STONE, 0, 1);
    a.num_mcaves = 1;
    b.num_mcaves = 1;
    a.m_cave_x[0] = 30;
    a.m_cave_y[0] = 12;
    b.m_cave_x[0] = 30;
    b.m_cave_y[0] = 12;
    check_i32(tr_worldgen_pass_034_mountain_caves(&a), TR_WG_OK, "repeat a run");
    check_i32(tr_worldgen_pass_034_mountain_caves(&b), TR_WG_OK, "repeat b run");
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat gen draws");
    check_u64(a.main_rand.draw_count, 0, "repeat a Main unused");
    check_u64(b.main_rand.draw_count, 0, "repeat b Main unused");
    tr_world_hash(&wa, ha);
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 17) == 0, "repeat same world hash");
    teardown(&a, &wa);
    teardown(&b, &wb);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    sidecar_t sc;
    int rc;
    FILE *diagf;
    int sidecar_ok = 0;

    *gen_draws = 0;
    *gen_state = 0;
    if (load_sidecar(SIDECAR_034, &sc) != 0) {
        fprintf(stderr, "FAIL exact sidecar load\n");
        return 0;
    }
    if (sc.pass_id != 34) {
        fprintf(stderr, "FAIL exact sidecar pass_id=%d\n", (int)sc.pass_id);
        return 0;
    }
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B034);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b034 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (bind_local_driver() != 0) {
        fprintf(stderr, "FAIL exact bind driver\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    rc = tr_worldgen_run_range(&sim, 34, 35);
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
    sidecar_ok = match_sidecar(&sim, &sc, "exact") == 0;
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B035, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "exact_parity=0 match_rc=%d sidecar_ok=%d gen_draws=%llu "
                        "gen_state=%016llx\n",
                rc, sidecar_ok, (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand));
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (!sidecar_ok) {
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
    test_zero_caves();
    test_first_draws();
    test_sand_skip();
    test_openater_half();
    test_repeat();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit mountain caves pass 34\n");
    g_exact_parity = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", g_exact_parity,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return g_exact_parity ? 0 : 1;
}
