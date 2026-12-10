#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert.h"
#include "terraria/worldgen_pass_020_full_desert.h"
#include "terraria/worldgen_sim.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

enum {
    WORLD_W = 1050,
    WORLD_H = 400,
    SEED = 12345,
    SURF_Y = 60,
    TR_P20_TILE_ROLLING_CACTUS = 484,
    TR_TILE_STONE = 1,
    SITE_P20_X_FIRST = 2250,
    SITE_P20_X_RETRY = 2251,
    SITE_P20_SPREAD = 2252,
    SITE_DD_BLOCK_ROWS = 2010,
    CALL_CAP = 65536
};

static tr_rng_call_t g_calls[CALL_CAP];

static int scan_tokens(const char *path)
{
    FILE *f;
    char *text;
    char *code;
    long n;
    size_t i;
    int state = 0;
    char quote = 0;
    int escape = 0;
    size_t code_n = 0;

    f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 1;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    text = (char *)malloc((size_t)n + 1u);
    code = (char *)malloc((size_t)n + 1u);
    if (text == NULL || code == NULL) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    fclose(f);
    text[n] = 0;
    for (i = 0; i < (size_t)n; i++) {
        char ch = text[i];
        char nxt = (i + 1 < (size_t)n) ? text[i + 1] : 0;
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
        || strstr(code, "free") != NULL) {
        fprintf(stderr, "FAIL allocator token in %s\n", path);
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void fill_solid_table(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
}

static void fill_ground_split(tr_world_t *w, int32_t y0, int32_t mid,
                              uint16_t left, uint16_t right)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        uint16_t type = (x < mid) ? left : right;

        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if (y >= y0) {
                w->tile_type[id] = type;
                w->state[id].bits = TR_STATE_ACTIVE;
            } else {
                w->tile_type[id] = 0;
                w->state[id].bits = 0;
            }
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
        }
    }
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, WORLD_W, WORLD_H) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_solid_table(sim);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->dungeon_side = 1;
    sim->skip_desert_tile_check = false;
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = true;
    sim->main_world_surface = 80.0;
    sim->main_rock_layer = 160.0;
    sim->gen_world_surface_high = 50.0;
    sim->tile_solid[TR_P20_TILE_ROLLING_CACTUS] = 1;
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

static const tr_rng_call_t *nth_site(const tr_rng_stream_t *s, uint32_t site,
                                     uint32_t which)
{
    uint32_t n = 0;
    uint64_t i;
    uint64_t lim;

    if (s->calls == NULL)
        return NULL;
    lim = s->call_count;
    if (lim > s->call_cap)
        lim = s->call_cap;
    for (i = 0; i < lim; i++) {
        if (s->calls[i].site == site) {
            if (n == which)
                return &s->calls[i];
            n++;
        }
    }
    return NULL;
}

static int32_t expected_first_x(int32_t dungeon_side)
{
    tr_rng_stream_t twin;
    int32_t num960 = WORLD_W / 2;
    int32_t num961;
    int32_t draw;

    tr_rng_stream_init(&twin, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_seed(&twin, SEED);
    draw = tr_rng_next_max(&twin, num960, SITE_P20_X_FIRST);
    num961 = draw / 8;
    num961 += num960 / 8;
    return num960 + num961 * -dungeon_side;
}

static int32_t hive_width(void)
{
    int32_t cols = tr_f64_to_i32(80.0 * ((double)WORLD_W / 4200.0));

    return 4 * cols;
}

static int test_allocators(void)
{
    CHECK(scan_tokens("hellstone/include/terraria/worldgen_pass_020_full_desert.h") == 0);
    CHECK(scan_tokens("hellstone/src/worldgen/pass_020_full_desert.c") == 0);
    return 0;
}

static int test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;

    CHECK(tr_worldgen_pass_020_full_desert(NULL) == TR_WG_ERR_INVAL);
    memset(&sim, 0, sizeof(sim));
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_ERR_INVAL);
    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, WORLD_W, TR_TILE_STONE, TR_TILE_STONE);
    sim.identity.max_tiles_x = 0;
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_ERR_INVAL);
    CHECK(sim.tile_solid[TR_P20_TILE_ROLLING_CACTUS] == 1);
    CHECK(sim.skip_desert_tile_check == false);
    CHECK(sim.structure_count == 0);
    teardown(&sim, &world);
    return 0;
}

static int test_pre_mutation_secret_flags(void)
{
    static const int flags[] = {
        0, 1, 2, 3, 4, 5, 6, 7
    };
    int i;

    for (i = 0; i < 8; i++) {
        if (flags[i] == 5)
            continue;
        tr_worldgen_sim_t sim;
        tr_world_t world;
        uint64_t gen0;
        int rc;

        if (flags[i] == 3 || flags[i] == 1)
            continue;
        CHECK(setup(&sim, &world) == 0);
        fill_ground_split(&world, SURF_Y, WORLD_W, TR_TILE_STONE, TR_TILE_STONE);
        switch (flags[i]) {
        case 0: sim.identity.remix = true; break;
        case 1: sim.identity.drunk = true; break;
        case 2: sim.identity.dont_starve = true; break;
        case 3: sim.identity.tenth_anniversary = true; break;
        case 4: sim.identity.not_the_bees = true; break;
        case 5: sim.identity.for_the_worthy = true; break;
        case 6: sim.identity.no_traps = true; break;
        default: sim.identity.zenith = true; break;
        }
        gen0 = sim.gen_rand.call_count;
        rc = tr_worldgen_pass_020_full_desert(&sim);
        CHECK(rc == TR_WG_ERR_UNIMPLEMENTED);
        CHECK(sim.tile_solid[TR_P20_TILE_ROLLING_CACTUS] == 1);
        CHECK(sim.skip_desert_tile_check == false);
        CHECK(sim.structure_count == 0);
        CHECK(sim.gen_rand.call_count == gen0);
        CHECK(world.tile_type[tid(&world, 10, SURF_Y)] == (uint16_t)TR_TILE_STONE);
        teardown(&sim, &world);
    }
    return 0;
}

static int test_tile_solid_short_and_null(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint8_t *saved;
    int32_t saved_len;

    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, WORLD_W, TR_TILE_STONE, TR_TILE_STONE);
    saved = sim.tile_solid;
    saved_len = sim.tile_solid_len;
    sim.tile_solid = NULL;
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_ERR_INVAL);
    CHECK(sim.skip_desert_tile_check == false);
    CHECK(sim.structure_count == 0);
    sim.tile_solid = saved;
    sim.tile_solid_len = TR_P20_TILE_ROLLING_CACTUS;
    saved[TR_P20_TILE_ROLLING_CACTUS] = 1;
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_ERR_RANGE);
    CHECK(saved[TR_P20_TILE_ROLLING_CACTUS] == 1);
    CHECK(sim.skip_desert_tile_check == false);
    CHECK(sim.structure_count == 0);
    sim.tile_solid_len = saved_len;
    teardown(&sim, &world);
    return 0;
}

static int test_first_x_and_tile_solid(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    const tr_rng_call_t *c;
    int32_t want_x;
    int32_t num4;
    int32_t loc_x;

    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, WORLD_W, TR_TILE_STONE, TR_TILE_STONE);
    CHECK(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0);
    want_x = expected_first_x(1);
    num4 = hive_width();
    loc_x = (want_x - num4 / 2) - 10;
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_OK);
    CHECK(sim.tile_solid[TR_P20_TILE_ROLLING_CACTUS] == 0);
    CHECK(sim.skip_desert_tile_check == false);
    CHECK(sim.dungeon_side == 1);
    CHECK(sim.structure_count == 1);
    CHECK(sim.underground_desert_location.width > 0);
    CHECK(sim.underground_desert_location.x == loc_x);
    CHECK(count_site(&sim.gen_rand, SITE_P20_X_FIRST) == 1);
    CHECK(count_site(&sim.gen_rand, SITE_P20_X_RETRY) == 0);
    CHECK(count_site(&sim.gen_rand, SITE_P20_SPREAD) == 0);
    c = nth_site(&sim.gen_rand, SITE_P20_X_FIRST, 0);
    CHECK(c != NULL);
    CHECK(c->op == (uint8_t)TR_RNG_OP_NEXT_MAX);
    CHECK(c->arg0 == WORLD_W / 2);
    CHECK(sim.gen_rand.calls[0].site == (uint32_t)SITE_P20_X_FIRST);
    CHECK(sim.gen_rand.calls[1].site == (uint32_t)SITE_DD_BLOCK_ROWS);
    teardown(&sim, &world);
    return 0;
}

static int test_retry_draw_order(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    const tr_rng_call_t *first;
    const tr_rng_call_t *retry;
    const tr_rng_call_t *spread;
    int32_t want_x;
    int32_t num4;
    int32_t x;
    int32_t y;
    uint32_t i;
    int saw_first_then_retry = 0;

    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, WORLD_W, TR_TILE_STONE, TR_TILE_STONE);
    want_x = expected_first_x(1);
    num4 = hive_width();
    for (x = want_x - num4 / 2; x < want_x - num4 / 2 + num4; x++) {
        if (x < 0 || x >= WORLD_W)
            continue;
        for (y = SURF_Y; y < WORLD_H; y++)
            world.tile_type[tid(&world, x, y)] = (uint16_t)TR_DESERT_TILE_MUD;
    }
    CHECK(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0);
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_OK);
    CHECK(count_site(&sim.gen_rand, SITE_P20_SPREAD) >= 1);
    first = nth_site(&sim.gen_rand, SITE_P20_X_FIRST, 0);
    retry = nth_site(&sim.gen_rand, SITE_P20_X_RETRY, 0);
    spread = nth_site(&sim.gen_rand, SITE_P20_SPREAD, 0);
    CHECK(first != NULL && retry != NULL && spread != NULL);
    CHECK(first->arg0 == WORLD_W / 2);
    CHECK(retry->op == (uint8_t)TR_RNG_OP_NEXT_MAX);
    CHECK(retry->arg0 == WORLD_W / 2);
    CHECK(spread->op == (uint8_t)TR_RNG_OP_NEXT_MAX);
    CHECK(spread->arg0 == 0);
    CHECK(retry > first);
    CHECK(spread > retry);
    for (i = 0; i + 2u < sim.gen_rand.call_count && i + 2u < CALL_CAP; i++) {
        if (g_calls[i].site == (uint32_t)SITE_P20_X_FIRST
            && g_calls[i + 1].site == (uint32_t)SITE_DD_BLOCK_ROWS
            && g_calls[i + 2].site == (uint32_t)SITE_P20_X_RETRY) {
            saw_first_then_retry = 1;
            break;
        }
    }
    CHECK(saw_first_then_retry);
    teardown(&sim, &world);
    return 0;
}

static int test_side_flip_and_num962_reset(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    const tr_rng_call_t *spread_hi;
    const tr_rng_call_t *spread_reset;
    uint32_t retries;
    uint32_t spreads;
    uint32_t i;
    int saw_div = 0;
    int32_t mid = WORLD_W / 2;
    int32_t threshold = WORLD_W / 4;

    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, mid, TR_DESERT_TILE_MUD, TR_TILE_STONE);
    CHECK(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0);
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_OK);
    CHECK(sim.dungeon_side == 1);
    CHECK(sim.skip_desert_tile_check == false);
    CHECK(sim.structure_count == 1);
    CHECK(sim.underground_desert_hive_location.x >= mid);
    retries = count_site(&sim.gen_rand, SITE_P20_X_RETRY);
    spreads = count_site(&sim.gen_rand, SITE_P20_SPREAD);
    CHECK(retries == (uint32_t)(threshold + 2));
    CHECK(spreads == retries);
    spread_hi = nth_site(&sim.gen_rand, SITE_P20_SPREAD,
                         (uint32_t)(threshold + 1) - 1u);
    CHECK(spread_hi != NULL);
    CHECK(spread_hi->arg0 == threshold / 12);
    spread_reset = nth_site(&sim.gen_rand, SITE_P20_SPREAD,
                            (uint32_t)(threshold + 1));
    CHECK(spread_reset != NULL);
    CHECK(spread_reset->arg0 == 0);
    CHECK(spread_reset > spread_hi);
    for (i = 0; i < spreads; i++) {
        const tr_rng_call_t *c = nth_site(&sim.gen_rand, SITE_P20_SPREAD, i);
        int32_t n962;

        CHECK(c != NULL);
        n962 = (int32_t)i;
        if (n962 > threshold)
            n962 = 0;
        CHECK(c->arg0 == n962 / 12);
        if (c->arg0 == 1)
            saw_div = 1;
    }
    CHECK(saw_div);
    teardown(&sim, &world);
    return 0;
}

static int test_skip_after_two_sides(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    uint32_t retries;
    int32_t threshold = WORLD_W / 4;

    CHECK(setup(&sim, &world) == 0);
    fill_ground_split(&world, SURF_Y, WORLD_W, TR_DESERT_TILE_MUD,
                      TR_DESERT_TILE_MUD);
    CHECK(tr_rng_stream_set_verify(&sim.gen_rand, g_calls, CALL_CAP) == 0);
    CHECK(tr_worldgen_pass_020_full_desert(&sim) == TR_WG_OK);
    CHECK(sim.tile_solid[TR_P20_TILE_ROLLING_CACTUS] == 0);
    CHECK(sim.skip_desert_tile_check == true);
    CHECK(sim.dungeon_side == 1);
    CHECK(sim.structure_count == 1);
    CHECK(sim.underground_desert_location.width > 0);
    CHECK(sim.underground_desert_hive_location.width > 0);
    retries = count_site(&sim.gen_rand, SITE_P20_X_RETRY);
    CHECK(retries == (uint32_t)(2 * (threshold + 1)));
    teardown(&sim, &world);
    return 0;
}

int main(void)
{
    if (test_allocators() != 0)
        return 1;
    if (test_inval() != 0)
        return 1;
    if (test_pre_mutation_secret_flags() != 0)
        return 1;
    if (test_tile_solid_short_and_null() != 0)
        return 1;
    if (test_first_x_and_tile_solid() != 0)
        return 1;
    if (test_retry_draw_order() != 0)
        return 1;
    if (test_side_flip_and_num962_reset() != 0)
        return 1;
    if (test_skip_after_two_sides() != 0)
        return 1;
    printf("PASS worldgen_pass_020_full_desert retry flip skip tileSolid reject\n");
    return 0;
}
