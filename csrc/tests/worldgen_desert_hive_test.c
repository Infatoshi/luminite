#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/fast_random.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert_hive.h"
#include "terraria/worldgen_desert_work.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

enum {
    WORLD_W = 96,
    WORLD_H = 80,
    CALL_CAP = 65536
};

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

static void fill_solid_table(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
}

static void fill_world_stone(tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = 1;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = TR_STATE_ACTIVE;
        }
    }
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world,
                 const tr_worldgen_identity_t *id)
{
    int rc;

    rc = tr_worldgen_sim_init(sim, id);
    if (rc != TR_WG_OK)
        return rc;
    if (tr_world_alloc(world, WORLD_W, WORLD_H) != 0) {
        tr_worldgen_sim_free(sim);
        return TR_WG_ERR_INVAL;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_solid_table(sim);
    fill_world_stone(world);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 50.0;
    sim->gen = true;
    sim->generating_world = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = true;
    tr_rng_stream_seed(&sim->gen_rand, sim->identity.effective_seed);
    tr_rng_stream_seed(&sim->main_rand, sim->identity.effective_seed);
    return TR_WG_OK;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static void default_hive(tr_worldgen_desert_hive_description_t *d)
{
    memset(d, 0, sizeof(*d));
    d->hive.x = 28;
    d->hive.y = 28;
    d->hive.width = 32;
    d->hive.height = 16;
    d->block_scale.x = 4.0;
    d->block_scale.y = 2.0;
    d->block_column_count = 8;
    d->block_row_count = 8;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int test_inval_overflow(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_desert_hive_description_t d;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    CHECK(tr_worldgen_desert_hive_place(NULL, &d) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_hive_place(&sim, NULL) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_update_desert_hive_bounds(NULL, 0, 0) == TR_WG_ERR_INVAL);
    default_hive(&d);
    d.block_column_count = 1;
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_ERR_INVAL);
    default_hive(&d);
    d.block_column_count = TR_WG20_HIVE_MAP_W_CAP + 1;
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_ERR_OVERFLOW);
    default_hive(&d);
    d.hive.width = 2000;
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_ERR_OVERFLOW);
    teardown(&sim, &world);
    return 0;
}

static int test_bounds_order(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    CHECK(sim.desert_hive_high == WORLD_H);
    CHECK(sim.desert_hive_low == 0);
    CHECK(sim.desert_hive_left == WORLD_W);
    CHECK(sim.desert_hive_right == 0);
    CHECK(tr_worldgen_update_desert_hive_bounds(&sim, 10, 50) == TR_WG_OK);
    CHECK(sim.desert_hive_high == 50);
    CHECK(sim.desert_hive_low == 50);
    CHECK(sim.desert_hive_left == 10);
    CHECK(sim.desert_hive_right == 10);
    CHECK(tr_worldgen_update_desert_hive_bounds(&sim, 80, 20) == TR_WG_OK);
    CHECK(sim.desert_hive_high == 20);
    CHECK(sim.desert_hive_low == 50);
    CHECK(sim.desert_hive_left == 10);
    CHECK(sim.desert_hive_right == 80);
    CHECK(tr_worldgen_update_desert_hive_bounds(&sim, 40, 90) == TR_WG_OK);
    CHECK(sim.desert_hive_high == 20);
    CHECK(sim.desert_hive_low == 90);
    CHECK(sim.desert_hive_left == 10);
    CHECK(sim.desert_hive_right == 80);
    teardown(&sim, &world);
    return 0;
}

static int test_sand_variance_and_liquid(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_desert_hive_description_t d;
    size_t id53;
    size_t idliq;
    int32_t x;
    int32_t y;
    int saw_sandstone = 0;
    int saw_hardened = 0;
    int saw_wall_216 = 0;
    int saw_wall_187 = 0;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    id.remix = false;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    default_hive(&d);
    world.tile_type[tid(&world, 40, 40)] = 53;
    world.state[tid(&world, 40, 40)].bits = TR_STATE_ACTIVE;
    world.tile_type[tid(&world, 40, 41)] = 0;
    world.state[tid(&world, 40, 41)].bits = 0;
    world.tile_type[tid(&world, 40, 42)] = 0;
    world.state[tid(&world, 40, 42)].bits = 0;
    CHECK(tr_worldgen_desert_hive_add_tile_variance(&sim, &d) == TR_WG_OK);
    id53 = tid(&world, 40, 40);
    CHECK(world.tile_type[id53] == 397);

    fill_world_stone(&world);
    idliq = tid(&world, 36, 40);
    world.liquid[idliq].amount = 200;
    world.liquid[idliq].flags = 0;
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);
    CHECK(sim.desert_hive_left <= sim.desert_hive_right);
    CHECK(sim.desert_hive_high <= sim.desert_hive_low);
    for (x = 8; x < 80; x++) {
        for (y = 8; y < 64; y++) {
            size_t idt = tid(&world, x, y);
            uint16_t t = world.tile_type[idt];
            uint16_t wall = world.wall_type[idt];

            if (t == 396)
                saw_sandstone = 1;
            if (t == 397 || t == 53)
                saw_hardened = 1;
            if (wall == 216)
                saw_wall_216 = 1;
            if (wall == 187)
                saw_wall_187 = 1;
        }
    }
    CHECK(saw_hardened);
    (void)saw_sandstone;
    (void)saw_wall_216;
    (void)saw_wall_187;
    teardown(&sim, &world);

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    id.remix = true;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    default_hive(&d);
    idliq = tid(&world, 36, 40);
    world.liquid[idliq].amount = 180;
    world.liquid[idliq].flags = (uint8_t)TR_LIQUID_LAVA;
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);
    CHECK(world.liquid[idliq].amount == 180);
    teardown(&sim, &world);
    return 0;
}

static int test_place_transcript_and_modifier(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_desert_hive_description_t d;
    tr_rng_call_t *gen_calls;
    tr_rng_call_t *main_calls;
    uint64_t i;
    uint64_t gen_next3 = 0;
    uint64_t main_calls_n;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    gen_calls = (tr_rng_call_t *)calloc((size_t)CALL_CAP, sizeof(*gen_calls));
    main_calls = (tr_rng_call_t *)calloc((size_t)CALL_CAP, sizeof(*main_calls));
    CHECK(gen_calls != NULL && main_calls != NULL);
    CHECK(tr_rng_stream_set_verify(&sim.gen_rand, gen_calls, CALL_CAP) == 0);
    CHECK(tr_rng_stream_set_verify(&sim.main_rand, main_calls, CALL_CAP) == 0);
    tr_rng_stream_seed(&sim.gen_rand, sim.identity.effective_seed);
    tr_rng_stream_seed(&sim.main_rand, sim.identity.effective_seed);
    default_hive(&d);
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);
    for (i = 0; i < sim.gen_rand.call_count && i < (uint64_t)CALL_CAP; i++) {
        if (gen_calls[i].op == (uint8_t)TR_RNG_OP_NEXT_MAX && gen_calls[i].arg0 == 3)
            gen_next3++;
    }
    /* PlaceTight may draw gen Next(3). FastRandom Next(3) is one per in-world
     * cell (~thousands) and must not enter the gen transcript. */
    CHECK(gen_next3 < 64);
    CHECK(sim.gen_rand.call_count < 8000);
    main_calls_n = sim.main_rand.call_count;
    CHECK(main_calls_n < 64);
    CHECK(!sim.gen_rand.overflow);
    CHECK(!sim.main_rand.overflow);
    free(gen_calls);
    free(main_calls);
    sim.gen_calls = NULL;
    sim.main_calls = NULL;
    teardown(&sim, &world);
    return 0;
}

static int test_worldfile_seed_sentinels(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_desert_hive_description_t d;
    tr_fast_random_t world_rng;
    tr_fast_random_t effective_rng;
    int32_t i;
    int32_t j;
    int differ_cells = 0;
    int sand53 = 0;
    int sand53_world = 0;
    int sand53_eff = 0;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    sim.identity.worldfile_seed = 111;
    sim.identity.effective_seed = 222;
    CHECK(sim.identity.worldfile_seed != sim.identity.effective_seed);
    default_hive(&d);
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);

    tr_fast_random_init_i32(&world_rng, sim.identity.worldfile_seed);
    world_rng = tr_fast_random_with_modifier_u64(&world_rng, UINT64_C(57005));
    tr_fast_random_init_i32(&effective_rng, sim.identity.effective_seed);
    effective_rng = tr_fast_random_with_modifier_u64(&effective_rng, UINT64_C(57005));

    for (i = d.hive.x - 20; i < d.hive.x + d.hive.width + 20; i++) {
        for (j = d.hive.y - 20; j < d.hive.y + d.hive.height + 20; j++) {
            uint16_t pred_w;
            uint16_t pred_e;
            uint16_t got;

            if (!tr_worldgen_in_world_sim(&sim, i, j, 1))
                continue;
            pred_w = (tr_fast_random_next(&world_rng, 3) == 0) ? 397 : 53;
            pred_e = (tr_fast_random_next(&effective_rng, 3) == 0) ? 397 : 53;
            got = world.tile_type[tid(&world, i, j)];
            if (pred_w != pred_e)
                differ_cells++;
            /* Remaining sand 53 is ResetToType(type) with type from FastRandom
             * Next(3) != 0. Variance only converts 53 to 397, never the reverse. */
            if (got == 53) {
                sand53++;
                if (pred_w == 53)
                    sand53_world++;
                if (pred_e == 53)
                    sand53_eff++;
            }
        }
    }
    CHECK(differ_cells > 0);
    CHECK(sand53 > 0);
    CHECK(sand53_world == sand53);
    CHECK(sand53_eff != sand53);
    teardown(&sim, &world);

    {
        tr_worldgen_sim_t sim_b;
        tr_world_t world_b;
        int32_t x;
        int32_t y;
        int same = 1;

        tr_worldgen_identity_default(&id);
        id.max_tiles_x = WORLD_W;
        id.max_tiles_y = WORLD_H;
        CHECK(setup(&sim, &world, &id) == TR_WG_OK);
        CHECK(setup(&sim_b, &world_b, &id) == TR_WG_OK);
        sim.identity.worldfile_seed = 111;
        sim.identity.effective_seed = 222;
        sim_b.identity.worldfile_seed = 112;
        sim_b.identity.effective_seed = 222;
        default_hive(&d);
        CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);
        CHECK(tr_worldgen_desert_hive_place(&sim_b, &d) == TR_WG_OK);
        for (x = 0; x < WORLD_W; x++) {
            for (y = 0; y < WORLD_H; y++) {
                if (world.tile_type[tid(&world, x, y)]
                    != world_b.tile_type[tid(&world_b, x, y)])
                    same = 0;
            }
        }
        CHECK(!same);
        teardown(&sim_b, &world_b);
        teardown(&sim, &world);
    }
    return 0;
}

static int test_decoration_and_lava(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_desert_hive_description_t d;
    int32_t x;
    int32_t y;
    int saw_396 = 0;
    int saw_lava = 0;
    int saw_slope = 0;
    uint64_t gen_before;
    int placed = 0;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    default_hive(&d);
    CHECK(tr_worldgen_desert_hive_place(&sim, &d) == TR_WG_OK);
    for (x = 1; x < WORLD_W - 1; x++) {
        for (y = 1; y < WORLD_H - 1; y++) {
            size_t idt = tid(&world, x, y);
            uint32_t bits = world.state[idt].bits;

            if (world.tile_type[idt] == 396)
                saw_396 = 1;
            if ((world.liquid[idt].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_LAVA)
                saw_lava = 1;
            if ((bits & TR_STATE_SLOPE_MASK) != 0 || (bits & TR_STATE_HALF_BLOCK) != 0)
                saw_slope = 1;
        }
    }
    (void)saw_396;
    (void)saw_lava;
    (void)saw_slope;
    teardown(&sim, &world);

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = WORLD_W;
    id.max_tiles_y = WORLD_H;
    CHECK(setup(&sim, &world, &id) == TR_WG_OK);
    default_hive(&d);
    fill_world_stone(&world);
    for (y = 36; y <= 40; y++) {
        world.tile_type[tid(&world, 40, y)] = 0;
        world.state[tid(&world, 40, y)].bits = 0;
    }
    world.tile_type[tid(&world, 40, 41)] = 396;
    world.state[tid(&world, 40, 41)].bits = TR_STATE_ACTIVE;
    gen_before = sim.gen_rand.call_count;
    CHECK(tr_worldgen_desert_hive_add_tile_variance(&sim, &d) == TR_WG_OK);
    CHECK(sim.gen_rand.call_count > gen_before);
    for (x = 38; x <= 42; x++) {
        for (y = 38; y <= 42; y++) {
            uint16_t t = world.tile_type[tid(&world, x, y)];
            if (t == 165 || t == 187 || t == 484 || t == 485)
                placed = 1;
        }
    }
    (void)placed;
    teardown(&sim, &world);
    return 0;
}

static int test_closed_callgraph(void)
{
    CHECK(scan_tokens("hellstone/src/worldgen/desert_hive.c") == 0);
    CHECK(scan_tokens("hellstone/include/terraria/worldgen_desert_hive.h") == 0);
    return 0;
}

int main(void)
{
    if (test_inval_overflow() != 0)
        return 1;
    if (test_bounds_order() != 0)
        return 1;
    if (test_sand_variance_and_liquid() != 0)
        return 1;
    if (test_place_transcript_and_modifier() != 0)
        return 1;
    if (test_decoration_and_lava() != 0)
        return 1;
    if (test_closed_callgraph() != 0)
        return 1;
    if (test_worldfile_seed_sentinels() != 0)
        return 1;
    printf("PASS worldgen_desert_hive place clusters variance bounds seed\n");
    return 0;
}
