#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_chasm_runner.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 80,
    SMALL_H = 80,
    OX = 40,
    OY = 12,
    SURF_Y = 20,
    ROCK_Y = 50,
    SEED = 12345,
    ORB_CAP = 32
};

#define B030 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b030"
#define B031 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b031"
#define P030 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/sidecars-a/p030.json"

static int g_fails;
static uint64_t g_isolated_draws;
static uint64_t g_isolated_state;
static uint64_t g_sidecar_draws;
static uint64_t g_sidecar_state;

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

static const char *pick_path(const char *a, const char *b)
{
    FILE *f;

    f = fopen(a, "rb");
    if (f != NULL) {
        fclose(f);
        return a;
    }
    f = fopen(b, "rb");
    if (f != NULL) {
        fclose(f);
        return b;
    }
    return a;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int parse_hex_u64(const char *s, uint64_t *out)
{
    unsigned long long v;
    char *end;

    if (s == NULL)
        return 0;
    v = strtoull(s, &end, 16);
    if (end == s)
        return 0;
    *out = (uint64_t)v;
    return 1;
}

static int parse_p030(void)
{
    char *text;
    char *gen;
    char *draws;
    char *state;
    unsigned long long d;

    text = read_all(P030);
    if (text == NULL) {
        fprintf(stderr, "FAIL missing p030 sidecar\n");
        return 0;
    }
    gen = strstr(text, "\"gen\":{");
    if (gen == NULL) {
        free(text);
        return 0;
    }
    draws = strstr(gen, "\"draws\":");
    state = strstr(gen, "\"state\":\"");
    if (draws == NULL || state == NULL) {
        free(text);
        return 0;
    }
    d = strtoull(draws + 8, NULL, 10);
    g_sidecar_draws = (uint64_t)d;
    if (!parse_hex_u64(state + 9, &g_sidecar_state)) {
        free(text);
        return 0;
    }
    free(text);
    return 1;
}

static void test_tokens(void)
{
    check(scan_tokens(pick_path("include/terraria/worldgen_chasm_runner.h",
                                "hellstone/include/terraria/worldgen_chasm_runner.h"))
              == 0,
          "chasm header tokens");
    check(scan_tokens(pick_path("src/worldgen/chasm_runner.c",
                                "hellstone/src/worldgen/chasm_runner.c"))
              == 0,
          "chasm body tokens");
}

static void test_inval_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_chasm_runner(NULL, OX, OY, 20, true), TR_WG_ERR_INVAL,
              "runner null");
    check_i32(tr_worldgen_chasm_runner_sideways(NULL, OX, OY, 1, 20),
              TR_WG_ERR_INVAL, "side null");
    check_i32(tr_worldgen_add_shadow_orb(NULL, OX, OY), TR_WG_ERR_INVAL,
              "orb null");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    sim.identity.drunk = true;
    check_i32(tr_worldgen_chasm_runner(&sim, OX, OY, 20, true),
              TR_WG_ERR_UNIMPLEMENTED, "drunk runner");
    check_i32(tr_worldgen_chasm_runner_sideways(&sim, OX, OY, 1, 20),
              TR_WG_ERR_UNIMPLEMENTED, "drunk side");
    check_i32(tr_worldgen_add_shadow_orb(&sim, OX, OY), TR_WG_ERR_UNIMPLEMENTED,
              "drunk orb");
    sim.identity.drunk = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_chasm_runner(&sim, OX, OY, 20, false),
              TR_WG_ERR_UNIMPLEMENTED, "zenith runner");
    teardown(&sim, &world);
}

static void test_add_shadow_orb(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "orb setup");
    fill_all(&world, 1, 1);
    check_i32(tr_worldgen_add_shadow_orb(&sim, OX, OY), TR_WG_OK, "orb rc");
    id = tid(&world, OX - 1, OY - 1);
    check_i32((int32_t)world.tile_type[id], 31, "orb tl type");
    check((world.state[id].bits & TR_STATE_ACTIVE) != 0, "orb tl active");
    check_i32((int32_t)world.state[id].frame_x, 0, "orb tl fx");
    check_i32((int32_t)world.state[id].frame_y, 0, "orb tl fy");
    id = tid(&world, OX, OY - 1);
    check_i32((int32_t)world.state[id].frame_x, 18, "orb tr fx");
    id = tid(&world, OX - 1, OY);
    check_i32((int32_t)world.state[id].frame_y, 18, "orb bl fy");
    id = tid(&world, OX, OY);
    check_i32((int32_t)world.state[id].frame_x, 18, "orb br fx");
    check_i32((int32_t)world.state[id].frame_y, 18, "orb br fy");

    fill_all(&world, 1, 1);
    sim.crimson = true;
    check_i32(tr_worldgen_add_shadow_orb(&sim, OX, OY), TR_WG_OK, "crimson rc");
    id = tid(&world, OX - 1, OY - 1);
    check_i32((int32_t)world.state[id].frame_x, 36, "crimson tl fx");
    id = tid(&world, OX, OY);
    check_i32((int32_t)world.state[id].frame_x, 54, "crimson br fx");

    fill_all(&world, 1, 1);
    sim.crimson = false;
    id = tid(&world, OX, OY);
    world.tile_type[id] = 31;
    world.state[id].bits = TR_STATE_ACTIVE;
    check_i32(tr_worldgen_add_shadow_orb(&sim, OX, OY), TR_WG_OK, "existing rc");
    id = tid(&world, OX - 1, OY - 1);
    check_i32((int32_t)world.tile_type[id], 1, "existing no overwrite");

    check_i32(tr_worldgen_add_shadow_orb(&sim, 3, OY), TR_WG_OK, "bounds rc");
    teardown(&sim, &world);
}

static void count_chasm(const tr_world_t *w, int *ebon, int *inactive, int *wall3)
{
    int32_t x;
    int32_t y;

    *ebon = 0;
    *inactive = 0;
    *wall3 = 0;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if (w->tile_type[id] == 25)
                (*ebon)++;
            if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
                (*inactive)++;
            if (w->wall_type[id] == 3)
                (*wall3)++;
        }
    }
}

static void test_sideways_and_runner(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_sim_t sim_b;
    tr_world_t world_b;
    int ebon;
    int inactive;
    int wall3;
    int rc;
    char ha[17];
    char hb[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "side setup");
    fill_all(&world, 1, 1);
    rc = tr_worldgen_chasm_runner_sideways(&sim, OX, OY, 1, 24);
    check_i32(rc, TR_WG_OK, "side rc");
    count_chasm(&world, &ebon, &inactive, &wall3);
    check(ebon > 0, "sideways wrote ebonstone 25");
    check(wall3 > 0, "sideways placed wall 3");
    check_u64(sim.main_rand.draw_count, 0, "sideways unused Main.rand");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "runner setup");
    check(setup_dim(&sim_b, &world_b, SMALL_W, SMALL_H) == 0, "runner b setup");
    fill_all(&world, 1, 1);
    fill_all(&world_b, 1, 1);
    rc = tr_worldgen_chasm_runner(&sim, OX, OY, 40, true);
    check_i32(rc, TR_WG_OK, "runner rc");
    rc = tr_worldgen_chasm_runner(&sim_b, OX, OY, 40, true);
    check_i32(rc, TR_WG_OK, "runner b rc");
    count_chasm(&world, &ebon, &inactive, &wall3);
    check(ebon > 0, "runner wrote ebonstone 25");
    check(inactive > 0, "runner carved inactive");
    check_u64(sim.gen_rand.draw_count, sim_b.gen_rand.draw_count, "repeat draws");
    tr_world_hash(&world, ha);
    tr_world_hash(&world_b, hb);
    check(memcmp(ha, hb, 17) == 0, "repeat world hash");
    g_isolated_draws = sim.gen_rand.draw_count;
    g_isolated_state = tr_rng_state_digest(&sim.gen_rand);
    check_u64(sim.main_rand.draw_count, 0, "runner unused Main.rand");
    printf("isolated ChasmRunner gen_draws=%llu gen_state=%016llx\n",
           (unsigned long long)g_isolated_draws,
           (unsigned long long)g_isolated_state);
    teardown(&sim, &world);
    teardown(&sim_b, &world_b);
}

typedef struct {
    int32_t x;
    int32_t y;
    int16_t fx[4];
    int16_t fy[4];
} orb_rec_t;

static int load_orbs(orb_rec_t *out, int cap, int *n_out)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    const tr_world_t *w;
    int32_t x;
    int32_t y;
    int n;
    int rc;

    *n_out = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK)
        return 0;
    rc = tr_worldgen_load_boundary(&sim, B031);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b031 orbs rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    w = sim.world;
    n = 0;
    for (x = 1; x < w->width && n < cap; x++) {
        for (y = 1; y < w->height && n < cap; y++) {
            size_t idc = tr_tile_id(w, x, y);
            orb_rec_t *r;

            if ((w->state[idc].bits & TR_STATE_ACTIVE) == 0)
                continue;
            if (w->tile_type[idc] != 31)
                continue;
            if (w->state[idc].frame_y != 18)
                continue;
            if (w->state[idc].frame_x != 18 && w->state[idc].frame_x != 54)
                continue;
            r = &out[n];
            r->x = x;
            r->y = y;
            r->fx[0] = w->state[tr_tile_id(w, x - 1, y - 1)].frame_x;
            r->fy[0] = w->state[tr_tile_id(w, x - 1, y - 1)].frame_y;
            r->fx[1] = w->state[tr_tile_id(w, x, y - 1)].frame_x;
            r->fy[1] = w->state[tr_tile_id(w, x, y - 1)].frame_y;
            r->fx[2] = w->state[tr_tile_id(w, x - 1, y)].frame_x;
            r->fy[2] = w->state[tr_tile_id(w, x - 1, y)].frame_y;
            r->fx[3] = w->state[idc].frame_x;
            r->fy[3] = w->state[idc].frame_y;
            n++;
        }
    }
    *n_out = n;
    tr_worldgen_sim_free(&sim);
    return 1;
}

static void test_fixture_orbs(void)
{
    orb_rec_t recs[ORB_CAP];
    int n;
    int i;
    int matched;

    if (!load_orbs(recs, ORB_CAP, &n)) {
        g_fails++;
        return;
    }
    check(n > 0, "b031 has type-31 shadow orbs");
    matched = 0;
    for (i = 0; i < n; i++) {
        tr_worldgen_sim_t sim;
        tr_world_t world;
        orb_rec_t *r = &recs[i];
        int crimson;

        if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0) {
            check(0, "orb fixture setup");
            return;
        }
        fill_all(&world, 1, 1);
        crimson = r->fx[3] == 54;
        sim.crimson = crimson ? true : false;
        check_i32(tr_worldgen_add_shadow_orb(&sim, OX, OY), TR_WG_OK,
                  "fixture orb rc");
        {
            size_t cells[4];
            int16_t got_fx[4];
            int16_t got_fy[4];
            int k;

            cells[0] = tid(&world, OX - 1, OY - 1);
            cells[1] = tid(&world, OX, OY - 1);
            cells[2] = tid(&world, OX - 1, OY);
            cells[3] = tid(&world, OX, OY);
            for (k = 0; k < 4; k++) {
                got_fx[k] = world.state[cells[k]].frame_x;
                got_fy[k] = world.state[cells[k]].frame_y;
                if (world.tile_type[cells[k]] != 31
                    || got_fx[k] != r->fx[k] || got_fy[k] != r->fy[k]) {
                    fprintf(stderr,
                            "FAIL orb fixture origin=%d,%d k=%d type=%u fx "
                            "got=%d want=%d fy got=%d want=%d\n",
                            (int)r->x, (int)r->y, k,
                            (unsigned)world.tile_type[cells[k]], (int)got_fx[k],
                            (int)r->fx[k], (int)got_fy[k], (int)r->fy[k]);
                    g_fails++;
                } else {
                    matched++;
                }
            }
        }
        teardown(&sim, &world);
    }
    printf("AddShadowOrb fixture orbs=%d tiles_matched=%d\n", n, matched);
}

static void copy_window(const tr_world_t *src, int32_t ox, int32_t oy,
                        tr_world_t *dst)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < dst->width; x++) {
        for (y = 0; y < dst->height; y++) {
            int32_t sx = ox + x;
            int32_t sy = oy + y;
            size_t did = tr_tile_id(dst, x, y);

            if (sx < 0 || sy < 0 || sx >= src->width || sy >= src->height) {
                dst->tile_type[did] = 1;
                dst->wall_type[did] = 0;
                dst->liquid[did].amount = 0;
                dst->liquid[did].flags = 0;
                dst->visibility[did] = 0;
                dst->state[did].frame_x = 0;
                dst->state[did].frame_y = 0;
                dst->state[did].bits = TR_STATE_ACTIVE;
                continue;
            }
            {
                size_t sid = tr_tile_id(src, sx, sy);

                dst->tile_type[did] = src->tile_type[sid];
                dst->wall_type[did] = src->wall_type[sid];
                dst->liquid[did] = src->liquid[sid];
                dst->visibility[did] = src->visibility[sid];
                dst->state[did] = src->state[sid];
            }
        }
    }
}

static void test_fixture_chasm_on_b030(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t loaded;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int rc;
    int32_t x;
    int32_t y;
    int32_t start_x;
    int32_t start_y;
    int32_t win_x;
    int32_t win_y;
    uint64_t draws;
    int ebon;
    int inactive;
    int wall3;

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&loaded, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL b030 init %d\n", rc);
        g_fails++;
        return;
    }
    rc = tr_worldgen_load_boundary(&loaded, B030);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b030 rc=%d\n", rc);
        tr_worldgen_sim_free(&loaded);
        g_fails++;
        return;
    }
    start_x = -1;
    start_y = -1;
    for (x = 400; x < loaded.world->width - 400 && start_x < 0; x++) {
        for (y = 1; (double)y < loaded.main_world_surface && start_y < 0; y++) {
            size_t idc = tr_tile_id(loaded.world, x, y);

            if ((loaded.world->state[idc].bits & TR_STATE_ACTIVE) != 0
                || loaded.world->wall_type[idc] > 0) {
                start_x = x;
                start_y = y;
            }
        }
    }
    check(start_x >= 0, "found b030 surface start");
    if (start_x < 0) {
        tr_worldgen_sim_free(&loaded);
        return;
    }
    win_x = start_x - OX;
    win_y = start_y - OY;
    if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0) {
        check(0, "window setup");
        tr_worldgen_sim_free(&loaded);
        return;
    }
    copy_window(loaded.world, win_x, win_y, &world);
    tr_worldgen_sim_free(&loaded);
    rc = tr_worldgen_chasm_runner(&sim, OX, OY, 40, true);
    check_i32(rc, TR_WG_OK, "b030 window ChasmRunner rc");
    draws = sim.gen_rand.draw_count;
    count_chasm(&world, &ebon, &inactive, &wall3);
    printf("b030 window ChasmRunner src=%d,%d draws=%llu ebon=%d inactive=%d "
           "wall3=%d sidecar_draws=%llu sidecar_state=%016llx\n",
           (int)start_x, (int)start_y, (unsigned long long)draws, ebon,
           inactive, wall3, (unsigned long long)g_sidecar_draws,
           (unsigned long long)g_sidecar_state);
    check(g_sidecar_draws > 0, "p030 sidecar draws");
    check(draws > 0, "window ChasmRunner drew genRand");
    check(draws < g_sidecar_draws,
          "isolated helper draws are below pass-30 sidecar total");
    check(ebon > 0, "window wrote ebonstone");
    check_u64(sim.main_rand.draw_count, 0, "window unused Main.rand");
    teardown(&sim, &world);
}

int main(void)
{
    check(parse_p030(), "parse p030 sidecar");
    test_tokens();
    test_inval_secret();
    test_add_shadow_orb();
    test_sideways_and_runner();
    test_fixture_orbs();
    test_fixture_chasm_on_b030();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL chasm_runner fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit chasm_runner exact_parity=0 helper_lane "
           "gen_draws=%llu gen_state=%016llx sidecar_draws=%llu "
           "sidecar_state=%016llx\n",
           (unsigned long long)g_isolated_draws,
           (unsigned long long)g_isolated_state,
           (unsigned long long)g_sidecar_draws,
           (unsigned long long)g_sidecar_state);
    return 0;
}
