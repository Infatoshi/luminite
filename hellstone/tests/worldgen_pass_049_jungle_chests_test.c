#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/checkpoint.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_049_jungle_chests.h"
#include "terraria/worldgen_sim.h"

#define B049 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b049"
#define B050 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b050"
#define SIDECAR_049 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p049.json"

#define ORACLE_BINARY_SHA256 \
    "7ff0699214352a3ab93ecbe34e425e579fd0b227ea96e70eb838e2ca57f2d35f"
#define ORACLE_SOURCE_SHA256 \
    "881525c8ef3cbd8804fd3a3d32f522d7f3e57a92f1dc41c89d41e5e7b54dbd95"
#define SCHEMA_SHA256 \
    "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420"

enum {
    SMALL_W = 200,
    SMALL_H = 200,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345
};

static int g_fails;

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
    sim->dungeon_side = 1;
    sim->jungle_hut = 119;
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

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    sim->verify = false;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim->main_rand, NULL, 0);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static int read_file_all(const char *path, char *buf, size_t cap)
{
    FILE *f;
    size_t n;

    f = fopen(path, "rb");
    if (f == NULL)
        return -1;
    n = fread(buf, 1, cap - 1u, f);
    fclose(f);
    buf[n] = 0;
    return 0;
}

static int json_string_field(const char *json, const char *key, char *out,
                             size_t cap)
{
    char needle[128];
    const char *p;
    size_t n;
    int written;

    written = snprintf(needle, sizeof(needle), "\"%s\":\"", key);
    if (written < 0 || (size_t)written >= sizeof(needle))
        return -1;
    p = strstr(json, needle);
    if (p == NULL)
        return -1;
    p += strlen(needle);
    n = 0;
    while (p[n] != '\0' && p[n] != '"' && n + 1u < cap) {
        out[n] = p[n];
        n++;
    }
    if (p[n] != '"')
        return -1;
    out[n] = 0;
    return 0;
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

static int parse_hex64(const char *p, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    for (i = 0; i < 16; i++) {
        char c = p[i];
        uint64_t nibble;

        if (c >= '0' && c <= '9')
            nibble = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nibble = (uint64_t)(c - 'a' + 10);
        else
            return -1;
        v = (v << 4) | nibble;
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
        fprintf(stderr,
                "  want draws=%llu digest=%016llx state=%016llx calls=%llu\n",
                (unsigned long long)sc->gen_draws,
                (unsigned long long)sc->gen_digest,
                (unsigned long long)sc->gen_state,
                (unsigned long long)sc->gen_calls);
        fprintf(stderr, "  got  draws=%llu digest=%016llx state=%016llx "
                        "calls=%llu oracle=%016llx\n",
                (unsigned long long)sim->gen_rand.draw_count,
                (unsigned long long)sim->gen_rand.digest,
                (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
                (unsigned long long)sim->gen_rand.call_count,
                (unsigned long long)sim->gen_rand.oracle_digest);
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

/* Stand-in for the missing GenVars.JChestX/Y sim bind: copy workspace
 * arrays into the loaded checkpoint so the invariant matcher compares
 * native writes against b050. Integrator must bind the arrays. */
static int patch_jchest_baseline(tr_worldgen_sim_t *sim,
                                 const tr_worldgen_jungle_chests_workspace_t *ws)
{
    tr_ck_section_t *sec;
    int32_t i;
    int found_x = 0;
    int found_y = 0;

    if (sim == NULL || ws == NULL || !sim->has_checkpoint)
        return -1;
    sec = &sim->checkpoint.bin_section[1];
    for (i = 0; i < sec->field_count; i++) {
        tr_ck_field_t *f = &sec->fields[i];
        int32_t k;

        if (f->value.kind != TR_CK_KIND_ARRAY)
            continue;
        if (f->value.n != TR_WG_JCHEST_CAP || f->value.u.seq.items == NULL)
            continue;
        if (strcmp(f->name, "GenVars.JChestX") == 0) {
            for (k = 0; k < f->value.n; k++) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_I32)
                    return -1;
                f->value.u.seq.items[k].u.i32 = ws->j_chest_x[k];
            }
            found_x = 1;
        }
        if (strcmp(f->name, "GenVars.JChestY") == 0) {
            for (k = 0; k < f->value.n; k++) {
                if (f->value.u.seq.items[k].kind != TR_CK_KIND_I32)
                    return -1;
                f->value.u.seq.items[k].u.i32 = ws->j_chest_y[k];
            }
            found_y = 1;
        }
    }
    if (!found_x || !found_y)
        return -1;
    return 0;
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

    check(scan_tokens(
              "hellstone/include/terraria/worldgen_pass_049_jungle_chests.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_049_jungle_chests.c") == 0,
          "body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_049_jungle_chests.c");
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "9557") != NULL, "cites pass lambda");
        check(strstr(body, "25904") != NULL, "cites AddBuriedChest");
        check(strstr(body, "tile_solid[TR_P49_TILE_TRAP]") != NULL
                  || strstr(body, "tileSolid[137]") != NULL,
              "writes tileSolid 137");
        check(strstr(body, "tr_worldgen_add_protected_structure") != NULL,
              "uses AddProtectedStructure");
        check(strstr(body, "INTEGRATE") != NULL, "marks stand-ins");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_jungle_chests_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    check_i32(tr_worldgen_pass_049_jungle_chests(NULL, &ws), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, &ws), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, NULL), TR_WG_ERR_INVAL,
              "null workspace");
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, &ws), TR_WG_ERR_INVAL,
              "max_x 0");
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_jungle_chests_workspace_t ws;

    memset(&ws, 0, sizeof(ws));
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_049_jungle_chests(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "not_the_bees");
    teardown(&sim, &world);
}

static int run_exact(uint64_t *gen_draws, uint64_t *gen_state)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_jungle_chests_workspace_t ws;
    sidecar_t sc;
    int rc;
    char diag[512];
    FILE *diagf;

    *gen_draws = 0;
    *gen_state = 0;
    memset(&ws, 0, sizeof(ws));
    if (!identity_matches(B049) || !identity_matches(B050)) {
        fprintf(stderr, "FAIL exact fixture identity hash\n");
        return 0;
    }
    if (load_sidecar(SIDECAR_049, &sc) != 0) {
        fprintf(stderr, "FAIL exact load sidecar\n");
        return 0;
    }
    if (sc.pass_id != 49) {
        fprintf(stderr, "FAIL exact sidecar pass_id=%d\n", (int)sc.pass_id);
        return 0;
    }

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B049);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL exact load b049 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.identity.effective_seed != 12345) {
        fprintf(stderr, "FAIL exact effective_seed=%d\n",
                (int)sim.identity.effective_seed);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.identity.remix || sim.identity.drunk || sim.identity.zenith) {
        fprintf(stderr, "FAIL exact fixture is not classic\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    seed_pass_streams(&sim);
    sim.last_pass_id = 49;
    rc = tr_worldgen_pass_049_jungle_chests(&sim, &ws);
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
    if (sim.num_j_chests != 10) {
        fprintf(stderr, "FAIL exact num_j_chests=%d want=10\n",
                (int)sim.num_j_chests);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.tile_solid_len <= TR_P49_TILE_TRAP
        || sim.tile_solid[TR_P49_TILE_TRAP] != 0) {
        fprintf(stderr, "FAIL exact tileSolid[137] not cleared\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    if (patch_jchest_baseline(&sim, &ws) != 0) {
        fprintf(stderr, "FAIL exact JChest baseline patch\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B050, diagf != NULL ? diagf : stderr);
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

int main(void)
{
    uint64_t gen_draws = 0;
    uint64_t gen_state = 0;
    int exact;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    test_allocators();
    test_inval();
    test_secret();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit jungle chests pass 49\n");
    exact = run_exact(&gen_draws, &gen_state);
    printf("exact_parity=%d gen_draws=%llu gen_state=%016llx\n", exact,
           (unsigned long long)gen_draws, (unsigned long long)gen_state);
    return exact ? 0 : 1;
}
