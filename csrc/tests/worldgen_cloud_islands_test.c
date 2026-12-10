#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_cloud_islands.h"
#include "terraria/worldgen_sim.h"
#include "terraria/worldgen_tile_core.h"

enum {
    W = 420,
    H = 220,
    CX = 210,
    CY = 110,
    SEED = 12345,
    TEST_LIQUID_CAP = 8192
};

#define TR_STATE_WALL_FRAME_NUMBER_MASK UINT32_C(0x00018000)
#define TR_STATE_WALL_FRAME_X_MASK      UINT32_C(0x001e0000)
#define TR_STATE_WALL_FRAME_Y_MASK      UINT32_C(0x00e00000)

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

typedef struct {
    tr_worldgen_liquid_t liquids[TEST_LIQUID_CAP];
    tr_worldgen_liquid_buffer_t liquid_buffer[TEST_LIQUID_CAP];
    uint8_t tile_solid[TR_WG_TILE_SOLID_MAX];
    uint8_t tile_solid_top[TR_WG_TILE_SOLID_MAX];
} test_store_t;

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void place(tr_world_t *w, int32_t x, int32_t y, uint16_t type)
{
    size_t id = tid(w, x, y);

    w->tile_type[id] = type;
    w->state[id].bits = TR_STATE_ACTIVE;
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *world, test_store_t *store)
{
    int32_t i;

    memset(sim, 0, sizeof(*sim));
    memset(world, 0, sizeof(*world));
    memset(store, 0, sizeof(*store));
    if (tr_world_alloc(world, W, H) != 0)
        return -1;
    sim->world = world;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    sim->identity.effective_seed = SEED;
    sim->identity.worldfile_seed = SEED;
    sim->identity.dedicated_server = true;
    sim->gen = true;
    sim->generating_world = true;
    sim->no_tile_actions = true;
    sim->liquid.max_liquid = TEST_LIQUID_CAP;
    sim->liquid.cur_max_liquid = TEST_LIQUID_CAP;
    sim->liquid_cap = TEST_LIQUID_CAP;
    sim->liquid_buffer_cap = TEST_LIQUID_CAP;
    sim->liquids = store->liquids;
    sim->liquid_buffer = store->liquid_buffer;
    sim->tile_solid_len = TR_TILE_ID_COUNT_QUERY;
    sim->tile_solid_top_len = TR_TILE_ID_COUNT_QUERY;
    sim->tile_solid = store->tile_solid;
    sim->tile_solid_top = store->tile_solid_top;
    for (i = 0; i < TR_TILE_ID_COUNT_QUERY; i++) {
        store->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
        store->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
    }
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_world_t *world)
{
    tr_world_free(world);
}

static uint32_t wall_frame_bits(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->state[tid(w, x, y)].bits
        & (TR_STATE_WALL_FRAME_NUMBER_MASK | TR_STATE_WALL_FRAME_X_MASK
           | TR_STATE_WALL_FRAME_Y_MASK);
}

static int count_active_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
                && w->tile_type[id] == type)
                n++;
        }
    }
    return n;
}

static int count_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->wall_type[tid(w, x, y)] == wall)
                n++;
        }
    }
    return n;
}

static int count_framed_wall(const tr_world_t *w, uint16_t wall)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tid(w, x, y);

            if (w->wall_type[id] == wall && wall_frame_bits(w, x, y) != 0)
                n++;
        }
    }
    return n;
}

static int count_full_water(const tr_world_t *w)
{
    int32_t x;
    int32_t y;
    int n = 0;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->liquid[tid(w, x, y)].amount == (uint8_t)255)
                n++;
        }
    }
    return n;
}

static void snapshot_world(const tr_world_t *w, char hash[17])
{
    tr_world_hash(w, hash);
}

static void test_inval(void)
{
    check_i32(tr_worldgen_will_water_placed_here_stay_put(NULL, 1, 1),
              TR_WG_ERR_INVAL, "null water-stay");
    check_i32(tr_worldgen_cloud_island(NULL, CX, CY), TR_WG_ERR_INVAL,
              "null island");
    check_i32(tr_worldgen_cloud_lake(NULL, CX, CY), TR_WG_ERR_INVAL,
              "null lake");
}

static void test_water_stay(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    uint64_t draws0;
    size_t id;

    check(setup(&sim, &w, &store) == 0, "water-stay setup");
    check(tr_worldgen_tbl_solid(TR_TILE_CORE_CLOUD) != 0, "cloud is solid");
    check(tr_worldgen_tbl_solid_top(TR_TILE_CORE_CLOUD) == 0,
          "cloud is not solid-top");
    place(&w, 10, 11, (uint16_t)TR_TILE_CORE_CLOUD);
    place(&w, 9, 10, (uint16_t)TR_TILE_CORE_CLOUD);
    place(&w, 11, 10, (uint16_t)TR_TILE_CORE_CLOUD);
    draws0 = sim.gen_rand.draw_count;
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 1,
              "sealed well stays");
    check(sim.gen_rand.draw_count == draws0, "water-stay draws no RNG");

    w.state[tid(&w, 10, 11)].bits &= ~TR_STATE_ACTIVE;
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 0,
              "open below drains");
    w.liquid[tid(&w, 10, 11)].amount = (uint8_t)255;
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 1,
              "full liquid below stays");

    w.state[tid(&w, 10, 11)].bits |= TR_STATE_ACTIVE;
    w.liquid[tid(&w, 10, 11)].amount = 0;
    if (tr_worldgen_tbl_solid_top(19) && tr_worldgen_tbl_solid(19)) {
        place(&w, 10, 11, 19);
        check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 0,
                  "solid-top below drains");
        place(&w, 10, 11, (uint16_t)TR_TILE_CORE_CLOUD);
    }

    id = tid(&w, 9, 10);
    w.state[id].bits &= ~TR_STATE_ACTIVE;
    w.tile_type[id] = 800;
    w.liquid[id].amount = 0;
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 0,
              "inactive OOR type does not index solid");
    w.liquid[id].amount = (uint8_t)255;
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, 10), 1,
              "inactive OOR type full liquid stays");

    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 0, 10),
              TR_WG_ERR_RANGE, "x-1 OOB");
    check_i32(tr_worldgen_will_water_placed_here_stay_put(&sim, 10, H - 1),
              TR_WG_ERR_RANGE, "y+1 OOB");
    teardown(&w);
}

static void test_secret_reject(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    char hash0[17];
    char hash1[17];
    uint64_t gen0;
    uint64_t main0;
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t rec2[TR_TILE_RECORD_BYTES];
    int i;
    bool *flags[8];

    check(setup(&sim, &w, &store) == 0, "secret setup");
    place(&w, CX, CY, 1);
    tr_tile_encode(&w, tid(&w, CX, CY), rec);
    snapshot_world(&w, hash0);
    gen0 = sim.gen_rand.draw_count;
    main0 = sim.main_rand.draw_count;
    flags[0] = &sim.identity.remix;
    flags[1] = &sim.identity.drunk;
    flags[2] = &sim.identity.dont_starve;
    flags[3] = &sim.identity.tenth_anniversary;
    flags[4] = &sim.identity.not_the_bees;
    flags[5] = &sim.identity.for_the_worthy;
    flags[6] = &sim.identity.no_traps;
    flags[7] = &sim.identity.zenith;
    for (i = 0; i < 8; i++) {
        if (flags[i] == &sim.identity.tenth_anniversary
            || flags[i] == &sim.identity.for_the_worthy
            || flags[i] == &sim.identity.drunk)
            continue;
        *flags[i] = true;
        check_i32(tr_worldgen_cloud_island(&sim, CX, CY),
                  TR_WG_ERR_UNIMPLEMENTED, "secret island reject");
        check_i32(tr_worldgen_cloud_lake(&sim, CX, CY),
                  TR_WG_ERR_UNIMPLEMENTED, "secret lake reject");
        check(sim.gen_rand.draw_count == gen0, "secret draws no gen RNG");
        check(sim.main_rand.draw_count == main0, "secret draws no main RNG");
        snapshot_world(&w, hash1);
        check(memcmp(hash0, hash1, 17) == 0, "secret does not mutate world");
        tr_tile_encode(&w, tid(&w, CX, CY), rec2);
        check(memcmp(rec, rec2, (size_t)TR_TILE_RECORD_BYTES) == 0,
              "secret sentinel tile unchanged");
        *flags[i] = false;
    }
    teardown(&w);
}

static void test_island_and_lake(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    test_store_t store;
    char hash_a[17];
    char hash_b[17];
    uint64_t gen_draws;
    uint64_t main0;
    int clouds;
    int rain;
    int dirt;
    int walls;
    int framed;
    int water;
    int rc;

    check(setup(&sim, &w, &store) == 0, "island setup");
    main0 = sim.main_rand.draw_count;
    rc = tr_worldgen_cloud_island(&sim, CX, CY);
    check_i32(rc, TR_WG_OK, "cloud island");
    check(sim.main_rand.draw_count == main0, "island does not draw Main.rand");
    gen_draws = sim.gen_rand.draw_count;
    check(gen_draws > 0, "island draws gen RNG");
    clouds = count_active_type(&w, (uint16_t)TR_TILE_CORE_CLOUD);
    rain = count_active_type(&w, (uint16_t)TR_TILE_CORE_RAIN_CLOUD);
    dirt = count_active_type(&w, (uint16_t)TR_TILE_CORE_DIRT);
    walls = count_wall(&w, 73);
    framed = count_framed_wall(&w, 73);
    water = count_full_water(&w);
    check(clouds > 0, "island places cloud 189");
    check(rain >= 0, "island rain-cloud count");
    check(dirt > 0, "island converts some 189 to dirt 0");
    check(walls > 0, "island writes wall 73");
    check(framed > 0, "island SquareWallFrame enclosed walls");
    check(water >= 0, "island water count");
    snapshot_world(&w, hash_a);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "island repeat setup");
    check_i32(tr_worldgen_cloud_island(&sim, CX, CY), TR_WG_OK,
              "cloud island repeat");
    check(sim.gen_rand.draw_count == gen_draws, "island repeat RNG count");
    snapshot_world(&w, hash_b);
    check(memcmp(hash_a, hash_b, 17) == 0, "island repeat same tiles");
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "lake setup");
    main0 = sim.main_rand.draw_count;
    rc = tr_worldgen_cloud_lake(&sim, CX, CY);
    check_i32(rc, TR_WG_OK, "cloud lake");
    check(sim.main_rand.draw_count == main0, "lake does not draw Main.rand");
    check(sim.gen_rand.draw_count > 0, "lake draws gen RNG");
    clouds = count_active_type(&w, (uint16_t)TR_TILE_CORE_CLOUD);
    rain = count_active_type(&w, (uint16_t)TR_TILE_CORE_RAIN_CLOUD);
    dirt = count_active_type(&w, (uint16_t)TR_TILE_CORE_DIRT);
    walls = count_wall(&w, 73);
    framed = count_framed_wall(&w, 73);
    water = count_full_water(&w);
    check(clouds > 0, "lake places cloud 189");
    check(rain >= 0, "lake rain-cloud count");
    check_i32(dirt, 0, "lake does not convert 189 to active dirt");
    check(walls > 0, "lake writes wall 73");
    check_i32(framed, 0, "lake does not SquareWallFrame enclosed walls");
    check(water >= 0, "lake water count");
    snapshot_world(&w, hash_a);
    teardown(&w);

    check(setup(&sim, &w, &store) == 0, "lake repeat setup");
    check_i32(tr_worldgen_cloud_lake(&sim, CX, CY), TR_WG_OK,
              "cloud lake repeat");
    snapshot_world(&w, hash_b);
    check(memcmp(hash_a, hash_b, 17) == 0, "lake repeat same tiles");
    teardown(&w);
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

static void test_allocation_free(void)
{
    char *src;
    char *hdr;

    src = read_all("hellstone/src/worldgen/worldgen_cloud_islands.c");
    hdr = read_all("hellstone/include/terraria/worldgen_cloud_islands.h");
    check(src != NULL, "read cloud islands source");
    check(hdr != NULL, "read cloud islands header");
    if (src != NULL) {
        check(strstr(src, "malloc") == NULL, "src has no malloc");
        check(strstr(src, "calloc") == NULL, "src has no calloc");
        check(strstr(src, "realloc") == NULL, "src has no realloc");
        check(strstr(src, "aligned_alloc") == NULL, "src has no aligned_alloc");
        check(strstr(src, "posix_memalign") == NULL,
              "src has no posix_memalign");
        check(strstr(src, "free(") == NULL, "src has no free(");
        check(strstr(src, "mmap") == NULL, "src has no mmap");
        check(strstr(src, "(*)(") == NULL, "src has no function-pointer type");
        check(strstr(src, ")(*") == NULL, "src has no indirect call");
        free(src);
    }
    if (hdr != NULL) {
        check(strstr(hdr, "malloc") == NULL, "hdr has no malloc");
        free(hdr);
    }
}

int main(void)
{
    test_inval();
    test_water_stay();
    test_secret_reject();
    test_island_and_lake();
    test_allocation_free();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_cloud_islands_test %d checks\n",
                g_fails);
        return 1;
    }
    printf("PASS worldgen_cloud_islands_test\n");
    return 0;
}
