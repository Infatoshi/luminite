#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/checkpoint.h"
#include "terraria/worldgen_pass_032_dungeon.h"
#include "terraria/worldgen_sim.h"

#define B032 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b032"
#define B033 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b033"
#define SIDECAR_032 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p032.json"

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
    SEED = 12345,
    CALL_CAP = 4096,
    SIDECAR_BLOCK_CAP = 256,
    RNG_BLOCK_CAP = 256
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
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = false;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
    sim->dungeon_location = width / 2;
    fill_tables(sim);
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

static tr_worldgen_dungeon_workspace_t *make_ws(void)
{
    return (tr_worldgen_dungeon_workspace_t *)calloc(
        1, sizeof(tr_worldgen_dungeon_workspace_t));
}

static tr_worldgen_pass_032_workspace_t *make_pass_ws(void)
{
    return (tr_worldgen_pass_032_workspace_t *)calloc(
        1, sizeof(tr_worldgen_pass_032_workspace_t));
}

static void dump_ck_value(const tr_ck_value_t *v, int depth)
{
    int32_t i;

    if (v == NULL)
        return;
    if (v->kind == TR_CK_KIND_I32) {
        printf("%d", (int)v->u.i32);
        return;
    }
    if (v->kind == TR_CK_KIND_ARRAY || v->kind == TR_CK_KIND_LIST) {
        if (v->n > 16 && depth == 0) {
            printf("kind=%u n=%d", (unsigned)v->kind, (int)v->n);
            return;
        }
        printf("[");
        for (i = 0; i < v->n && i < 16; i++) {
            if (i)
                printf(",");
            dump_ck_value(&v->u.seq.items[i], depth + 1);
        }
        if (v->n > 16)
            printf(",...");
        printf("]");
        return;
    }
    printf("kind=%u n=%d", (unsigned)v->kind, (int)v->n);
}

static void dump_ck_field(const tr_checkpoint_t *ck, int section, const char *name)
{
    const tr_ck_section_t *sec;
    int32_t i;

    if (ck == NULL || section < 0 || section >= TR_CK_BIN_SECTION_COUNT)
        return;
    sec = &ck->bin_section[section];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name != NULL
            && strcmp(sec->fields[i].name, name) == 0) {
            printf("%s s%d=", name, section);
            dump_ck_value(&sec->fields[i].value, 0);
            printf("\n");
            return;
        }
    }
    printf("%s s%d missing\n", name, section);
}

static void test_allocators(void)
{
    check(scan_tokens("hellstone/include/terraria/worldgen_pass_032_dungeon.h")
              == 0,
          "pass header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_032_dungeon.c") == 0,
          "pass_032_dungeon.c closed tokens");
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_workspace_t *ws;

    check_i32(tr_worldgen_pass_032_dungeon(NULL, NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_032_dungeon(&sim, NULL), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    check_i32(tr_worldgen_pass_032_dungeon(&sim, NULL), TR_WG_ERR_INVAL,
              "null workspace");
    ws = make_ws();
    check(ws != NULL, "inval workspace");
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_032_dungeon(&sim, ws), TR_WG_ERR_INVAL,
              "max_x 0");
    free(ws);
    teardown(&sim, &world);
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_dungeon_workspace_t *ws;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    ws = make_ws();
    check(ws != NULL, "secret workspace");
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_032_dungeon(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "remix");
    sim.identity.remix = false;
    sim.identity.drunk = true;
    check_i32(tr_worldgen_pass_032_dungeon(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk");
    sim.identity.drunk = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_pass_032_dungeon(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "zenith");
    free(ws);
    teardown(&sim, &world);
}

static const char *skip_ws(const char *s)
{
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t')
        s++;
    return s;
}

static int parse_u64(const char *s, const char **end, uint64_t *out)
{
    uint64_t v = 0;
    int any = 0;

    s = skip_ws(s);
    while (*s >= '0' && *s <= '9') {
        v = v * 10u + (uint64_t)(*s - '0');
        s++;
        any = 1;
    }
    if (!any)
        return 0;
    *out = v;
    if (end != NULL)
        *end = s;
    return 1;
}

static int parse_hex16(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;

    s = skip_ws(s);
    if (*s == '"')
        s++;
    for (i = 0; i < 16; i++) {
        char c = s[i];
        uint64_t nibble;

        if (c >= '0' && c <= '9')
            nibble = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            nibble = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            nibble = (uint64_t)(c - 'A' + 10);
        else
            return 0;
        v = (v << 4) | nibble;
    }
    *out = v;
    return 1;
}

static const char *find_key(const char *s, const char *key)
{
    char pat[64];
    int n;

    n = snprintf(pat, sizeof(pat), "\"%s\"", key);
    if (n < 0 || n >= (int)sizeof(pat))
        return NULL;
    s = strstr(s, pat);
    if (s == NULL)
        return NULL;
    s += (size_t)n;
    s = skip_ws(s);
    if (*s != ':')
        return NULL;
    return skip_ws(s + 1);
}

typedef struct {
    int schema_version;
    int32_t pass_id;
    uint64_t block_calls;
    uint64_t gen_calls;
    uint64_t gen_draws;
    uint64_t gen_digest;
    uint64_t gen_state;
    size_t gen_block_n;
    uint64_t gen_block_calls[SIDECAR_BLOCK_CAP];
    uint64_t gen_block_digest[SIDECAR_BLOCK_CAP];
} sidecar_t;

static int parse_blocks(const char *s, uint64_t *calls, uint64_t *digests,
                        size_t cap, size_t *n_out)
{
    size_t n = 0;

    s = skip_ws(s);
    if (*s != '[')
        return 0;
    s++;
    s = skip_ws(s);
    if (*s == ']') {
        *n_out = 0;
        return 1;
    }
    while (*s != '\0') {
        const char *p;
        uint64_t c = 0;
        uint64_t d = 0;

        s = skip_ws(s);
        if (*s != '{')
            return 0;
        p = find_key(s, "calls");
        if (p == NULL || !parse_u64(p, &p, &c))
            return 0;
        p = find_key(s, "digest");
        if (p == NULL || !parse_hex16(p, &d))
            return 0;
        if (n >= cap)
            return 0;
        calls[n] = c;
        digests[n] = d;
        n++;
        s = strchr(s, '}');
        if (s == NULL)
            return 0;
        s++;
        s = skip_ws(s);
        if (*s == ',') {
            s++;
            continue;
        }
        if (*s == ']') {
            *n_out = n;
            return 1;
        }
        return 0;
    }
    return 0;
}

static int load_sidecar(const char *path, sidecar_t *out)
{
    char *buf;
    const char *s;
    const char *gen;
    const char *p;
    uint64_t u = 0;

    memset(out, 0, sizeof(*out));
    buf = read_all(path);
    if (buf == NULL)
        return 0;
    s = buf;
    p = find_key(s, "schema_version");
    if (p == NULL || !parse_u64(p, &p, &u) || u != 1u) {
        free(buf);
        return 0;
    }
    out->schema_version = 1;
    p = find_key(s, "pass_id");
    if (p == NULL || !parse_u64(p, &p, &u)) {
        free(buf);
        return 0;
    }
    out->pass_id = (int32_t)u;
    p = find_key(s, "block_calls");
    if (p == NULL || !parse_u64(p, &p, &out->block_calls)) {
        free(buf);
        return 0;
    }
    gen = find_key(s, "gen");
    if (gen == NULL) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "calls");
    if (p == NULL || !parse_u64(p, &p, &out->gen_calls)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "draws");
    if (p == NULL || !parse_u64(p, &p, &out->gen_draws)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "digest");
    if (p == NULL || !parse_hex16(p, &out->gen_digest)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "state");
    if (p == NULL || !parse_hex16(p, &out->gen_state)) {
        free(buf);
        return 0;
    }
    p = find_key(gen, "blocks");
    if (p == NULL
        || !parse_blocks(p, out->gen_block_calls, out->gen_block_digest,
                         SIDECAR_BLOCK_CAP, &out->gen_block_n)) {
        free(buf);
        return 0;
    }
    free(buf);
    return 1;
}

static int json_string_field(const char *json, const char *key, char *out,
                             size_t cap)
{
    const char *p;
    size_t n = 0;

    p = find_key(json, key);
    if (p == NULL || *p != '"')
        return -1;
    p++;
    while (*p != '\0' && *p != '"' && n + 1 < cap)
        out[n++] = *p++;
    if (*p != '"')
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
    FILE *f;
    size_t n;
    int wr;

    wr = snprintf(path, sizeof(path), "%s/sections/identity.json", boundary_dir);
    if (wr < 0 || (size_t)wr >= sizeof(path))
        return 0;
    f = fopen(path, "rb");
    if (f == NULL)
        return 0;
    n = fread(json, 1, sizeof(json) - 1, f);
    fclose(f);
    json[n] = 0;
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

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;

    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static uint64_t prefix_calls(const tr_rng_stream_t *s, const sidecar_t *sc,
                             size_t *first_bad)
{
    size_t i;
    uint64_t matched = 0;

    *first_bad = 0;
    for (i = 0; i < s->block_count && i < sc->gen_block_n; i++) {
        if (s->blocks[i].calls != sc->gen_block_calls[i]
            || s->blocks[i].digest != sc->gen_block_digest[i]) {
            *first_bad = matched;
            return matched;
        }
        matched += s->blocks[i].calls;
    }
    if (s->current_block_calls != 0 && s->block_count < sc->gen_block_n) {
        if (s->current_block_calls == sc->gen_block_calls[s->block_count]
            && s->block_digest == sc->gen_block_digest[s->block_count])
            matched += s->current_block_calls;
        else
            *first_bad = matched;
    }
    return matched;
}

static int occupied_chests(const tr_worldgen_buried_chest_workspace_t *ws)
{
    int32_t i;
    int n = 0;

    if (ws == NULL)
        return 0;
    for (i = 0; i < TR_WG_CHEST_CAP; i++) {
        if (ws->chests[i].occupied)
            n++;
    }
    return n;
}

static int run_exact(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    sidecar_t sc;
    tr_rng_block_t gen_blocks[RNG_BLOCK_CAP];
    tr_rng_block_t main_blocks[RNG_BLOCK_CAP];
    tr_worldgen_pass_032_workspace_t *ws;
    uint64_t prefix;
    size_t first_bad = 0;
    int rc;
    FILE *diagf;

    if (!identity_matches(B032) || !identity_matches(B033)) {
        fprintf(stderr, "FAIL identity hash\n");
        return 0;
    }
    if (!load_sidecar(SIDECAR_032, &sc) || sc.pass_id != 32) {
        fprintf(stderr, "FAIL sidecar\n");
        return 0;
    }
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B032);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b032 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    ws = make_pass_ws();
    if (ws == NULL) {
        fprintf(stderr, "FAIL workspace\n");
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    memset(gen_blocks, 0, sizeof(gen_blocks));
    memset(main_blocks, 0, sizeof(main_blocks));
    seed_pass_streams(&sim);
    (void)tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks, RNG_BLOCK_CAP,
                                   sc.block_calls);
    (void)tr_rng_stream_set_blocks(&sim.main_rand, main_blocks, RNG_BLOCK_CAP,
                                   sc.block_calls);
    sim.last_pass_id = 32;
    if (sim.has_checkpoint) {
        dump_ck_field(&sim.checkpoint, 0, "WorldGen.trapDiag");
        dump_ck_field(&sim.checkpoint, 3, "Main.chest");
        dump_ck_field(&sim.checkpoint, 3, "Main.npc");
    }
    rc = tr_worldgen_pass_032_dungeon_run(&sim, ws);
    prefix = prefix_calls(&sim.gen_rand, &sc, &first_bad);
    printf("b032_run rc=%d gen_draws=%llu gen_state=%016llx prefix=%llu "
           "first_div=%llu sidecar_draws=%llu chests=%d rooms=%d "
           "trap_diag=%d,%d old_man=%d\n",
           rc, (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand),
           (unsigned long long)prefix, (unsigned long long)first_bad,
           (unsigned long long)sc.gen_draws, occupied_chests(sim.chests),
           (int)sim.num_d_rooms, (int)ws->furniture.trap_diag[0],
           (int)ws->furniture.trap_diag[1], ws->furniture.old_man.placed);
    if (sim.chests != NULL) {
        int32_t ci;
        for (ci = 0; ci < TR_WG_CHEST_CAP; ci++) {
            if (!sim.chests->chests[ci].occupied)
                continue;
            printf("chest[%d] x=%d y=%d item0=%d/%d\n", (int)ci,
                   (int)sim.chests->chests[ci].x,
                   (int)sim.chests->chests[ci].y,
                   (int)sim.chests->chests[ci].item[0].type,
                   (int)sim.chests->chests[ci].item[0].stack);
        }
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL pass rc=%d\n", rc);
        free(ws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow
        || sim.gen_rand.block_overflow) {
        fprintf(stderr, "FAIL rng overflow\n");
        free(ws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    if (sim.gen_rand.draw_count != sc.gen_draws
        || tr_rng_state_digest(&sim.gen_rand) != sc.gen_state
        || prefix != sc.gen_draws) {
        fprintf(stderr, "FAIL sidecar gen_draws=%llu want=%llu prefix=%llu "
                        "first_div=%llu state=%016llx want_state=%016llx\n",
                (unsigned long long)sim.gen_rand.draw_count,
                (unsigned long long)sc.gen_draws, (unsigned long long)prefix,
                (unsigned long long)first_bad,
                (unsigned long long)tr_rng_state_digest(&sim.gen_rand),
                (unsigned long long)sc.gen_state);
        free(ws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    diagf = tmpfile();
    rc = tr_worldgen_match_boundary(&sim, B033, diagf != NULL ? diagf : stderr);
    if (diagf != NULL) {
        char line[512];

        rewind(diagf);
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
        fclose(diagf);
    }
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL match b033 rc=%d\n", rc);
        free(ws);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    printf("exact_parity=1 gen_draws=%llu gen_state=%016llx chests=%d\n",
           (unsigned long long)sim.gen_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim.gen_rand),
           occupied_chests(sim.chests));
    free(ws);
    tr_worldgen_sim_free(&sim);
    return 1;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    test_allocators();
    test_inval();
    test_secret();
    (void)g_calls;
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit dungeon pass 32\n");
    g_exact_parity = run_exact();
    printf("exact_parity=%d\n", g_exact_parity);
    return g_exact_parity ? 0 : 1;
}
