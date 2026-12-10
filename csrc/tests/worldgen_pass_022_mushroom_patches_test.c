#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_022_mushroom_patches.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SMALL_W = 700,
    SMALL_H = 500,
    TWO_W = 1400,
    TWO_H = 500,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345,
    SITE_P22_X = 2200,
    SITE_P22_X_WIDE = 2201,
    SITE_P22_Y = 2202,
    SITE_P22_PATCH_X = 2203,
    SITE_P22_PATCH_Y = 2204,
    SITE_P22_CLEAN_CHANCE = 2205,
    SITE_P22_CLEAN_X = 2206,
    SITE_P22_CLEAN_Y = 2207,
    SITE_SP_NUM = 2250,
    CALL_CAP = 262144,
    BIOME_CAP = 50,
    CX = 100,
    CY = 80,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_TILE_THIN_ICE = 162,
    TR_TILE_JUNGLE_GRASS = 60,
    TR_TILE_GRANITE = 368,
    TR_TILE_MARBLE = 367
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill_all(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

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
    code[code_n] = 0;
    free(text);
    if (strstr(code, "stdlib.h") != NULL
        || strstr(code, "malloc") != NULL
        || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL
        || strstr(code, "free") != NULL
        || strstr(code, "grow_") != NULL
        || strstr(code, "_grow") != NULL
        || strstr(code, "alloc_") != NULL
        || strstr(code, "_alloc") != NULL
        || strstr(code, "(*)(") != NULL
        || strstr(code, ")(*") != NULL) {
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

static void poison_mushrooms(tr_worldgen_sim_t *sim, int32_t count)
{
    int32_t i;

    sim->num_mushroom_biomes = count;
    for (i = 0; i < BIOME_CAP; i++) {
        sim->mushroom_biome_x[i] = -1;
        sim->mushroom_biome_y[i] = -1;
    }
}

static void fill_cap_far(tr_worldgen_sim_t *sim)
{
    int32_t i;

    sim->num_mushroom_biomes = BIOME_CAP;
    for (i = 0; i < BIOME_CAP; i++) {
        sim->mushroom_biome_x[i] = -100000;
        sim->mushroom_biome_y[i] = -100000;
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
    sim->liquid.cur_max_liquid = sim->liquid.max_liquid;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    poison_mushrooms(sim, 0);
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

static void test_allocators(void)
{
    char *body;

    check(scan_tokens("hellstone/include/terraria/worldgen_pass_022_mushroom_patches.h")
              == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/pass_022_mushroom_patches.c") == 0,
          "body closed tokens");
    body = read_all("hellstone/src/worldgen/pass_022_mushroom_patches.c");
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "/ 700.0") != NULL, "maxTilesX/700.0");
        check(strstr(body, "grass_spread = 0") != NULL, "grassSpread reset");
        check(strstr(body, "147") != NULL && strstr(body, "161") != NULL
                  && strstr(body, "162") != NULL && strstr(body, "60") != NULL
                  && strstr(body, "368") != NULL && strstr(body, "367") != NULL,
              "six blocked types");
        free(body);
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check_i32(tr_worldgen_pass_022_mushroom_patches(NULL), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_INVAL,
              "zero sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "inval setup");
    fill_all(&world, 1, 1);
    poison_mushrooms(&sim, 7);
    sim.identity.max_tiles_x = 0;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_INVAL,
              "max_x 0");
    check_i32(sim.num_mushroom_biomes, 7, "inval leaves count");
    teardown(&sim, &world);
}

static void test_rejection(void)
{
    bool *flags[8];
    int i;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;
    uint64_t main0;
    char hash0[17];
    char hash1[17];

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    poison_mushrooms(&sim, 7);
    flags[0] = &sim.identity.remix;
    flags[1] = &sim.identity.drunk;
    flags[2] = &sim.identity.dont_starve;
    flags[3] = &sim.identity.tenth_anniversary;
    flags[4] = &sim.identity.not_the_bees;
    flags[5] = &sim.identity.for_the_worthy;
    flags[6] = &sim.identity.no_traps;
    flags[7] = &sim.identity.zenith;
    tr_world_hash(&world, hash0);
    gen0 = sim.gen_rand.draw_count;
    main0 = sim.main_rand.draw_count;
    for (i = 0; i < 8; i++) {
        if (flags[i] == &sim.identity.tenth_anniversary
            || flags[i] == &sim.identity.for_the_worthy
            || flags[i] == &sim.identity.drunk)
            continue;
        *flags[i] = true;
        check_i32(tr_worldgen_pass_022_mushroom_patches(&sim),
                  TR_WG_ERR_UNIMPLEMENTED, "secret reject");
        check(sim.gen_rand.draw_count == gen0, "secret no gen RNG");
        check(sim.main_rand.draw_count == main0, "secret no main RNG");
        check_i32(sim.num_mushroom_biomes, 7, "secret does not reset count");
        tr_world_hash(&world, hash1);
        check(memcmp(hash0, hash1, 17) == 0, "secret does not mutate tiles");
        *flags[i] = false;
    }
    teardown(&sim, &world);
}

static void test_capacity(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;
    char hash0[17];
    char hash1[17];
    int32_t i;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "cap neg setup");
    fill_all(&world, 1, 1);
    poison_mushrooms(&sim, -1);
    tr_world_hash(&world, hash0);
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_OVERFLOW,
              "negative count");
    check(sim.gen_rand.draw_count == gen0, "neg count no RNG");
    tr_world_hash(&world, hash1);
    check(memcmp(hash0, hash1, 17) == 0, "neg count no mutation");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "cap 51 setup");
    fill_all(&world, 1, 1);
    poison_mushrooms(&sim, 51);
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_OVERFLOW,
              "count 51");
    check(sim.gen_rand.draw_count == gen0, "count 51 no RNG");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "cap 50 setup");
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "cap 50 verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "cap 50 pass");
    check_i32(sim.num_mushroom_biomes, BIOME_CAP, "cap 50 count stays");
    for (i = 0; i < BIOME_CAP; i++) {
        check_i32(sim.mushroom_biome_x[i], -100000, "cap 50 X unwritten");
        check_i32(sim.mushroom_biome_y[i], -100000, "cap 50 Y unwritten");
    }
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_P22_X), 1,
              "cap 50 one X Next");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_SP_NUM), 0,
              "cap 50 no ShroomPatch");
    check_u64(sim.main_rand.draw_count, 0, "cap 50 Main unused");
    teardown(&sim, &world);
}

static void test_tile_bounds(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "bounds setup");
    fill_all(&world, 1, 1);
    gen0 = sim.gen_rand.draw_count;
    sim.identity.max_tiles_x = SMALL_W + 50;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_RANGE,
              "identity wider than world");
    check(sim.gen_rand.draw_count == gen0, "wide identity no RNG");
    teardown(&sim, &world);
}

static void test_invalid_next_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, 320) == 0, "next-range setup");
    fill_all(&world, 1, 1);
    sim.main_rock_layer = 200.0;
    gen0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_RANGE,
              "Y Next min > max");
    check(sim.gen_rand.draw_count == gen0, "invalid Next no RNG");
    teardown(&sim, &world);
}

static void test_surface_nan(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint64_t gen0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "surface nan setup");
    fill_all(&world, 1, 1);
    gen0 = sim.gen_rand.draw_count;
    sim.main_world_surface = NAN;
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_ERR_RANGE,
              "NaN worldSurface");
    check(sim.gen_rand.draw_count == gen0, "NaN surface no RNG");
    teardown(&sim, &world);
}

static void test_retry(void)
{
    static const int32_t blocked[6] = {
        TR_TILE_SNOW, TR_TILE_ICE, TR_TILE_THIN_ICE, TR_TILE_JUNGLE_GRASS,
        TR_TILE_GRANITE, TR_TILE_MARBLE
    };
    int b;
    int32_t attempts;
    int32_t wide;

    attempts = SMALL_W / 2 + 1;
    wide = attempts - (SMALL_W / 4 + 1);
    for (b = 0; b < 6; b++) {
        tr_worldgen_sim_t sim;
        tr_world_t world;
        uint32_t xs;
        uint32_t xw;
        uint32_t ys;

        check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "retry setup");
        fill_all(&world, (uint16_t)blocked[b], 1);
        check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
              "retry verify");
        check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
                  "retry pass");
        check_i32(sim.num_mushroom_biomes, 0, "retry places none");
        check_i32(sim.mushroom_biome_x[0], -1, "retry leaves X poison");
        check_i32(sim.mushroom_biome_y[0], -1, "retry leaves Y poison");
        xs = count_site(&sim.gen_rand, (uint32_t)SITE_P22_X);
        xw = count_site(&sim.gen_rand, (uint32_t)SITE_P22_X_WIDE);
        ys = count_site(&sim.gen_rand, (uint32_t)SITE_P22_Y);
        check_i32((int32_t)xs, attempts, "retry X every attempt");
        check_i32((int32_t)xw, wide, "retry wide X after maxTilesX/4");
        check_i32((int32_t)ys, attempts, "retry Y every attempt");
        check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_SP_NUM), 0,
                  "retry no ShroomPatch");
        check_u64(sim.main_rand.draw_count, 0, "retry unused Main.rand");
        teardown(&sim, &world);
    }
}

static void test_desert(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t attempts;

    attempts = SMALL_W / 2 + 1;
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "desert setup");
    fill_all(&world, 1, 1);
    sim.underground_desert_location.x = 0;
    sim.underground_desert_location.y = 0;
    sim.underground_desert_location.width = SMALL_W;
    sim.underground_desert_location.height = SMALL_H;
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "desert verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "desert pass");
    check_i32(sim.num_mushroom_biomes, 0, "desert places none");
    check_i32((int32_t)count_site(&sim.gen_rand, (uint32_t)SITE_P22_X),
              attempts, "desert retries to maxTilesX/2");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_SP_NUM), 0,
              "desert no ShroomPatch");
    check_u64(sim.main_rand.draw_count, 0, "desert unused Main.rand");
    teardown(&sim, &world);
}

static void test_spacing(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t attempts;

    attempts = SMALL_W / 2 + 1;
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "spacing setup");
    fill_all(&world, 1, 1);
    sim.num_mushroom_biomes = 1;
    sim.mushroom_biome_x[0] = 350;
    sim.mushroom_biome_y[0] = 160;
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "spacing verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "spacing pass");
    check_i32(sim.num_mushroom_biomes, 1, "spacing keeps one biome");
    check_i32(sim.mushroom_biome_x[0], 350, "spacing leaves X");
    check_i32(sim.mushroom_biome_y[0], 160, "spacing leaves Y");
    check_i32(sim.mushroom_biome_x[1], -1, "spacing does not write slot 1");
    check_i32((int32_t)count_site(&sim.gen_rand, (uint32_t)SITE_P22_X),
              attempts, "spacing retries below 500");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_SP_NUM), 0,
              "spacing no ShroomPatch");
    check_u64(sim.main_rand.draw_count, 0, "spacing unused Main.rand");
    teardown(&sim, &world);
}

static void test_spread(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x;
    int32_t y;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "spread setup");
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    set_tile(&world, CX, CY, (uint16_t)TR_TILE_CORE_MUD, 1);
    set_tile(&world, CX, CY + 1, 1, 0);
    set_tile(&world, CX + 2, CY, (uint16_t)TR_TILE_CORE_MUD, 1);
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "spread pass");
    check_i32((int32_t)ttype(&world, CX, CY), TR_TILE_CORE_MUSHROOM_GRASS,
              "exposed mud becomes 70");
    check_i32((int32_t)ttype(&world, CX + 2, CY), TR_TILE_CORE_MUD,
              "repeat false keeps buried neighbor mud");
    check_u64(sim.main_rand.draw_count, 0, "spread unused Main.rand");
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "buried setup");
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    for (x = CX - 1; x <= CX + 1; x++) {
        for (y = CY - 1; y <= CY + 1; y++)
            set_tile(&world, x, y, (uint16_t)TR_TILE_CORE_MUD, 1);
    }
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "buried pass");
    check_i32((int32_t)ttype(&world, CX, CY), TR_TILE_CORE_MUD,
              "buried mud stays mud");
    teardown(&sim, &world);
}

static void test_kill(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "kill setup");
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    {
        int32_t ox;
        int32_t oy;

        for (ox = -2; ox <= 2; ox++) {
            for (oy = -2; oy <= 2; oy++)
                set_tile(&world, CX + ox, CY + oy, 1, 0);
        }
    }
    set_tile(&world, CX, CY, (uint16_t)TR_TILE_CORE_MUSHROOM_GRASS, 1);
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK, "kill pass");
    check(!is_active(&world, CX, CY), "1-wide 70 pillar killed");
    check_i32((int32_t)ttype(&world, CX, CY), 0, "killed type 0");
    check_u64(sim.main_rand.draw_count, 0, "kill unused Main.rand");
    teardown(&sim, &world);
}

static void test_place(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "place setup");
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    set_tile(&world, CX, CY, (uint16_t)TR_TILE_CORE_MUSHROOM_GRASS, 1);
    set_tile(&world, CX - 1, CY, 1, 1);
    set_tile(&world, CX + 1, CY, 1, 0);
    set_tile(&world, CX + 2, CY, 1, 1);
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "place pass");
    check(is_active(&world, CX + 1, CY), "gap placed");
    check_i32((int32_t)ttype(&world, CX + 1, CY), TR_TILE_CORE_MUD,
              "PlaceTile type 59");
    check_u64(sim.main_rand.draw_count, 0, "place unused Main.rand");
    teardown(&sim, &world);
}

static void test_cleanup_coordinate(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t chance;
    int32_t ox;
    int32_t oy;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "coord setup");
    sim.main_world_surface = 80.0;
    fill_all(&world, 1, 1);
    fill_cap_far(&sim);
    set_tile(&world, CX, CY, (uint16_t)TR_TILE_CORE_MUSHROOM_GRASS, 1);
    set_tile(&world, CX - 1, CY, 1, 1);
    set_tile(&world, CX + 1, CY, 1, 1);
    set_tile(&world, CX, CY + 1, 1, 0);
    set_tile(&world, CX, CY + 2, 1, 1);
    set_tile(&world, CX - 1, CY + 1, 1, 0);
    set_tile(&world, CX + 1, CY + 1, 1, 0);
    set_tile(&world, CX - 2, CY + 1, 1, 0);
    set_tile(&world, CX + 2, CY + 1, 1, 0);
    set_tile(&world, CX - 1, CY + 2, 1, 0);
    set_tile(&world, CX + 1, CY + 2, 1, 0);
    set_tile(&world, CX, CY - 1, (uint16_t)TR_TILE_CORE_MUSHROOM_GRASS, 1);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "coord verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "coord pass");
    check(is_active(&world, CX, CY + 1), "vertical gap PlaceTile");
    check_i32((int32_t)ttype(&world, CX, CY + 1), TR_TILE_CORE_MUD,
              "vertical gap is 59");
    check_i32((int32_t)ttype(&world, CX, CY), TR_TILE_CORE_MUSHROOM_GRASS,
              "center 70 not rewritten with num945");
    chance = 1;
    ox = 0;
    oy = 0;
    if (sim.gen_rand.call_count >= 3) {
        uint64_t i;

        for (i = 0; i < sim.gen_rand.call_count && i < CALL_CAP; i++) {
            if (g_calls[i].site == (uint32_t)SITE_P22_CLEAN_CHANCE) {
                chance = g_calls[i].result_i32;
                if (chance == 0 && i + 2 < sim.gen_rand.call_count) {
                    ox = g_calls[i + 1].result_i32;
                    oy = g_calls[i + 2].result_i32;
                }
                break;
            }
        }
    }
    if (chance != 0 || ox != 0 || oy != -1)
        check_i32((int32_t)ttype(&world, CX, CY - 1), TR_TILE_CORE_MUD,
                  "rewrite uses num943-1 not num945-1");
    check_u64(sim.main_rand.draw_count, 0, "coord unused Main.rand");
    teardown(&sim, &world);
}

static int biomes_spaced(const tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t j;

    for (i = 0; i < sim->num_mushroom_biomes; i++) {
        for (j = 0; j < i; j++) {
            double dx;
            double dy;

            dx = (double)sim->mushroom_biome_x[i]
                - (double)sim->mushroom_biome_x[j];
            dy = (double)sim->mushroom_biome_y[i]
                - (double)sim->mushroom_biome_y[j];
            if (sqrt(dx * dx + dy * dy) < 500.0)
                return 0;
        }
    }
    return 1;
}

static void test_six_and_count_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int32_t x_lo;
    int32_t y_lo;
    int32_t y_hi;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "six setup");
    fill_all(&world, 1, 1);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "six verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK, "six pass");
    check_i32(sim.num_mushroom_biomes, 1, "700/700.0 places one");
    check(sim.mushroom_biome_x[0] >= 0, "X written");
    check(sim.mushroom_biome_y[0] >= 0, "Y written");
    check_i32(sim.mushroom_biome_x[1], -1, "slot 1 unwritten");
    check_i32(sim.mushroom_biome_y[1], -1, "slot 1 Y unwritten");
    x_lo = tr_f64_to_i32((double)SMALL_W * 0.2);
    y_lo = ROCK_Y + 50;
    y_hi = SMALL_H - 300;
    check(sim.mushroom_biome_x[0] >= x_lo, "X in Next range");
    check(sim.mushroom_biome_y[0] >= y_lo && sim.mushroom_biome_y[0] < y_hi,
          "Y in Next range");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_SP_NUM), 6,
              "six ShroomPatch calls");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_P22_PATCH_X),
              5, "five offset X");
    check_u64((uint64_t)count_site(&sim.gen_rand, (uint32_t)SITE_P22_PATCH_Y),
              5, "five offset Y");
    check_u64(sim.main_rand.draw_count, 0, "six unused Main.rand");
    teardown(&sim, &world);
}

static void test_two_from_700(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    check(setup_dim(&sim, &world, TWO_W, TWO_H) == 0, "two setup");
    fill_all(&world, 1, 1);
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK, "two pass");
    check_i32(sim.num_mushroom_biomes, 2, "1400/700.0 places two");
    check(biomes_spaced(&sim), "two biomes distance >= 500");
    check_i32(sim.mushroom_biome_x[2], -1, "slot 2 unwritten");
    check_u64(sim.main_rand.draw_count, 0, "two unused Main.rand");
    teardown(&sim, &world);
}

static void test_sidecar_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    const tr_rng_call_t *first;
    uint64_t i;
    int saw_y = 0;
    int y_after_x = 1;
    int sp_after_y = 1;
    int patch_after_sp = 1;
    int saw_sp = 0;
    int32_t x_lo;
    int32_t x_hi;
    int32_t y_lo;
    int32_t y_hi;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "sidecar setup");
    fill_all(&world, 1, 1);
    check(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0,
          "sidecar verify");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&sim), TR_WG_OK,
              "sidecar pass");
    check(sim.gen_rand.call_count > 0, "sidecar recorded gen calls");
    check(sim.gen_rand.overflow == 0, "sidecar buffer held");
    first = &sim.gen_rand.calls[0];
    check(first->site == (uint32_t)SITE_P22_X, "first gen call is X Next");
    check(first->op == (uint8_t)TR_RNG_OP_NEXT_RANGE, "X is Next(min,max)");
    x_lo = tr_f64_to_i32((double)SMALL_W * 0.2);
    x_hi = tr_f64_to_i32((double)SMALL_W * 0.8);
    check_i32(first->arg0, x_lo, "X Next min is (int)(maxTilesX*0.2)");
    check_i32(first->arg1, x_hi, "X Next max is (int)(maxTilesX*0.8)");
    y_lo = ROCK_Y + 50;
    y_hi = SMALL_H - 300;
    for (i = 0; i < sim.gen_rand.call_count && i < CALL_CAP; i++) {
        uint32_t site = sim.gen_rand.calls[i].site;

        if (site == (uint32_t)SITE_P22_Y) {
            if (i == 0)
                y_after_x = 0;
            check_i32(sim.gen_rand.calls[i].arg0, y_lo, "Y Next min");
            check_i32(sim.gen_rand.calls[i].arg1, y_hi, "Y Next max");
            saw_y = 1;
        }
        if (site == (uint32_t)SITE_SP_NUM && !saw_y)
            sp_after_y = 0;
        if (site == (uint32_t)SITE_SP_NUM)
            saw_sp = 1;
        if (site == (uint32_t)SITE_P22_PATCH_X && !saw_sp)
            patch_after_sp = 0;
    }
    check(saw_y, "Y Next is on the gen sidecar");
    check(y_after_x, "Y Next is after at least one X Next");
    check(saw_sp, "ShroomPatch RNG is on the gen sidecar");
    check(sp_after_y, "ShroomPatch follows Y Next");
    check(patch_after_sp, "offset Next follows first ShroomPatch");
    check_i32(sim.mushroom_biome_x[0], first->result_i32,
              "written X matches first Next");
    check_u64(sim.main_rand.draw_count, 0, "Main sidecar stays zero-call");
    check_u64(sim.main_rand.call_count, 0, "Main sidecar records nothing");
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
    fill_all(&wa, 1, 1);
    fill_all(&wb, 1, 1);
    check_i32(tr_worldgen_pass_022_mushroom_patches(&a), TR_WG_OK, "repeat a run");
    check_i32(tr_worldgen_pass_022_mushroom_patches(&b), TR_WG_OK, "repeat b run");
    check_i32(a.num_mushroom_biomes, b.num_mushroom_biomes, "repeat count");
    for (i = 0; i < a.num_mushroom_biomes; i++) {
        check_i32(a.mushroom_biome_x[i], b.mushroom_biome_x[i], "repeat X");
        check_i32(a.mushroom_biome_y[i], b.mushroom_biome_y[i], "repeat Y");
    }
    check_u64(a.gen_rand.draw_count, b.gen_rand.draw_count, "repeat gen draws");
    check_u64(a.main_rand.draw_count, 0, "repeat a Main unused");
    check_u64(b.main_rand.draw_count, 0, "repeat b Main unused");
    tr_world_hash(&wa, ha);
    tr_world_hash(&wb, hb);
    check(memcmp(ha, hb, 17) == 0, "repeat same world hash");
    teardown(&a, &wa);
    teardown(&b, &wb);
}

int main(void)
{
    test_allocators();
    test_inval();
    test_rejection();
    test_capacity();
    test_tile_bounds();
    test_invalid_next_range();
    test_surface_nan();
    test_retry();
    test_desert();
    test_spacing();
    test_spread();
    test_kill();
    test_place();
    test_cleanup_coordinate();
    test_six_and_count_order();
    test_two_from_700();
    test_sidecar_order();
    test_repeat();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_pass_022_mushroom_patches_test %d checks\n",
                g_fails);
        return 1;
    }
    printf("PASS worldgen_pass_022_mushroom_patches_test retry desert spacing capacity spread kill place cleanup-coordinate sidecar-order repeat rejection\n");
    return 0;
}
