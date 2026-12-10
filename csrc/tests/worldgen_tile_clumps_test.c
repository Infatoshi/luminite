#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/world.h"
#include "terraria/worldgen_tile_clumps.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    W = 32,
    H = 32,
    SOLID_LEN = 699,
    TR_TILE_STONE = 1
};

static uint8_t g_solid[SOLID_LEN];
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type,
                     int active)
{
    size_t id;

    id = tid(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int active_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tid(w, x, y)];
}

static int setup(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    memset(sim, 0, sizeof(*sim));
    if (tr_world_alloc(w, W, H) != 0)
        return -1;
    sim->world = w;
    sim->identity.max_tiles_x = W;
    sim->identity.max_tiles_y = H;
    memset(g_solid, 0, sizeof(g_solid));
    g_solid[0] = 1;
    g_solid[1] = 1;
    g_solid[59] = 1;
    g_solid[60] = 1;
    g_solid[396] = 1;
    sim->tile_solid = g_solid;
    sim->tile_solid_len = SOLID_LEN;
    return 0;
}

static void test_null_and_reset(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check_i32(tr_worldgen_tile_counter(NULL, 10, 10), TR_WG_ERR_INVAL,
              "tileCounter null");
    check_i32(tr_worldgen_tile_counter_next(NULL, 10, 10), TR_WG_ERR_INVAL,
              "next null");
    check_i32(tr_worldgen_tile_counter_kill(NULL), TR_WG_ERR_INVAL, "kill null");
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(NULL, 10),
              TR_WG_ERR_INVAL, "scan null");
    check(setup(&sim, &w) == 0, "reset setup");
    sim.tile_counter_num = 7;
    sim.tile_counter_x[0] = 99;
    sim.tile_counter_y[0] = 88;
    check_i32(tr_worldgen_tile_counter(&sim, 4, 10), 0, "x<5 empty");
    check_i32(sim.tile_counter_num, 0, "reset num to 0");
    check_i32(sim.tile_counter_x[0], 99, "array slots stay");
    check_i32(tr_worldgen_tile_counter_kill(&sim), TR_WG_OK, "kill num 0");
    tr_world_free(&w);
}

static void test_bounds_skip_before_tile(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "bounds setup");
    sim.identity.max_tiles_x = 12;
    sim.identity.max_tiles_y = 12;
    /* x=4 < 5 returns before Main.tile. x=8 > 12-5=7 returns. */
    check_i32(tr_worldgen_tile_counter_next(&sim, 4, 6), TR_WG_OK, "x 4");
    check_i32(tr_worldgen_tile_counter_next(&sim, 8, 6), TR_WG_OK, "x 8");
    check_i32(tr_worldgen_tile_counter_next(&sim, 6, 4), TR_WG_OK, "y 4");
    check_i32(tr_worldgen_tile_counter_next(&sim, 6, 8), TR_WG_OK, "y 8");
    set_tile(&w, 5, 6, TR_TILE_STONE, 1);
    set_tile(&w, 7, 6, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter(&sim, 5, 6), 1, "x==5 included");
    check_i32(sim.tile_counter_x[0], 5, "stored x 5");
    check_i32(tr_worldgen_tile_counter(&sim, 7, 6), 1, "x==max-5 included");
    tr_world_free(&w);
}

static void test_full_cap_skips_oob(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "cap skip setup");
    sim.tile_counter_num = TR_WG_TILE_COUNTER_CAP;
    check_i32(tr_worldgen_tile_counter_next(&sim, 1000, 1000), TR_WG_OK,
              "full cap no tile access");
    check_i32(sim.tile_counter_num, TR_WG_TILE_COUNTER_CAP, "cap unchanged");
    tr_world_free(&w);
}

static void test_predicates(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "pred setup");
    set_tile(&w, 15, 15, TR_TILE_STONE, 0);
    check_i32(tr_worldgen_tile_counter(&sim, 15, 15), 0, "inactive");
    set_tile(&w, 15, 15, 2, 1);
    g_solid[2] = 0;
    check_i32(tr_worldgen_tile_counter(&sim, 15, 15), 0, "not solid");
    set_tile(&w, 15, 15, 396, 1);
    check(!tr_tile_can_be_cleared_during_generation(396), "396 not clearable");
    check_i32(tr_worldgen_tile_counter(&sim, 15, 15), 0, "not clearable");
    set_tile(&w, 15, 15, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter(&sim, 15, 15), 1, "stone match");
    tr_world_free(&w);
}

static void test_visit_order_2x2(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "order setup");
    set_tile(&w, 10, 12, TR_TILE_STONE, 1);
    set_tile(&w, 11, 12, TR_TILE_STONE, 1);
    set_tile(&w, 10, 13, TR_TILE_STONE, 1);
    set_tile(&w, 11, 13, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter(&sim, 10, 12), 4, "2x2 count");
    check_i32(sim.tile_counter_x[0], 10, "0 x");
    check_i32(sim.tile_counter_y[0], 12, "0 y");
    check_i32(sim.tile_counter_x[1], 11, "1 right");
    check_i32(sim.tile_counter_y[1], 12, "1 y");
    check_i32(sim.tile_counter_x[2], 11, "2 down from right");
    check_i32(sim.tile_counter_y[2], 13, "2 y");
    check_i32(sim.tile_counter_x[3], 10, "3 left from down-right");
    check_i32(sim.tile_counter_y[3], 13, "3 y");
    tr_world_free(&w);
}

static void test_cap_twenty_then_neighbors(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t i;

    check(setup(&sim, &w) == 0, "twenty setup");
    for (i = 0; i < 20; i++)
        set_tile(&w, 10, 6 + i, TR_TILE_STONE, 1);
    set_tile(&w, 10, 26, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter(&sim, 10, 6), 20, "stops at 20");
    check_i32(sim.tile_counter_y[19], 25, "20th is y 25");
    check(active_at(&w, 10, 26), "21st not visited");
    tr_world_free(&w);
}

static void test_kill_and_partial(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    uint16_t saved;

    check(setup(&sim, &w) == 0, "kill setup");
    set_tile(&w, 12, 12, TR_TILE_STONE, 1);
    set_tile(&w, 13, 12, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter(&sim, 12, 12), 2, "kill count 2");
    saved = type_at(&w, 12, 12);
    check_i32(tr_worldgen_tile_counter_kill(&sim), TR_WG_OK, "kill ok");
    check(!active_at(&w, 12, 12), "killed 12");
    check(!active_at(&w, 13, 12), "killed 13");
    check(type_at(&w, 12, 12) == saved, "type kept");
    check_i32(sim.tile_counter_num, 2, "num stays after kill");

    sim.tile_counter_num = 2;
    sim.tile_counter_x[0] = 14;
    sim.tile_counter_y[0] = 14;
    sim.tile_counter_x[1] = 100;
    sim.tile_counter_y[1] = 14;
    set_tile(&w, 14, 14, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter_kill(&sim), TR_WG_ERR_RANGE,
              "kill OOB RANGE");
    check(!active_at(&w, 14, 14), "partial first write");

    sim.tile_counter_num = 21;
    {
        int32_t k;
        for (k = 0; k < TR_WG_TILE_COUNTER_CAP; k++) {
            sim.tile_counter_x[k] = 16;
            sim.tile_counter_y[k] = 10 + k % 10;
        }
    }
    set_tile(&w, 16, 10, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_tile_counter_kill(&sim), TR_WG_ERR_OVERFLOW,
              "num>cap overflow");
    check(!active_at(&w, 16, 10), "overflow after cap writes");
    tr_world_free(&w);
}

static void test_scan_half_open_and_no_flush(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "scan setup");
    set_tile(&w, 15, 9, TR_TILE_STONE, 1);
    set_tile(&w, 15, 12, TR_TILE_STONE, 1);
    set_tile(&w, 15, 13, 0, 0);
    set_tile(&w, 15, 21, TR_TILE_STONE, 1);
    set_tile(&w, 15, 22, TR_TILE_STONE, 1);
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 15),
              TR_WG_OK, "scan ok");
    check(active_at(&w, 15, 9), "y 9 outside scan and disconnected");
    check(!active_at(&w, 15, 12), "y 12 scanned and killed");
    check(active_at(&w, 15, 21), "last scanned run not flushed");
    check(active_at(&w, 15, 22), "y 22 not scanned");
    check_i32(sim.small_consecutives_found, 1, "one flushed run");
    check_i32(sim.small_consecutives_eliminated, 1, "one elim");
    tr_world_free(&w);
}

static void test_run_length_twenty_not_counted(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t y;

    memset(&sim, 0, sizeof(sim));
    check(tr_world_alloc(&w, W, 48) == 0, "len20 alloc");
    sim.world = &w;
    sim.identity.max_tiles_x = W;
    sim.identity.max_tiles_y = 48;
    sim.tile_solid = g_solid;
    sim.tile_solid_len = SOLID_LEN;
    memset(g_solid, 0, sizeof(g_solid));
    g_solid[1] = 1;
    for (y = 10; y < 30; y++)
        set_tile(&w, 15, y, TR_TILE_STONE, 1);
    set_tile(&w, 15, 30, 0, 0);
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 15),
              TR_WG_OK, "len20 scan");
    check(active_at(&w, 15, 10), "len20 kept");
    check(active_at(&w, 15, 29), "len20 last kept");
    check_i32(sim.small_consecutives_found, 0, "len20 not found");
    tr_world_free(&w);
}

static void test_column_short_blob_large(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    int32_t x;
    int32_t y;

    check(setup(&sim, &w) == 0, "blob setup");
    for (x = 12; x < 18; x++) {
        for (y = 12; y < 18; y++)
            set_tile(&w, x, y, TR_TILE_STONE, 1);
    }
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 12),
              TR_WG_OK, "blob col");
    check_i32(sim.small_consecutives_found, 1, "short consecutive found");
    check_i32(sim.small_consecutives_eliminated, 0, "flood 20 not elim");
    check(active_at(&w, 12, 12), "blob kept");
    check_i32(sim.tile_counter_num, 20, "flood filled cap");
    tr_world_free(&w);
}

static void test_clearable_breaks_run(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "396 setup");
    set_tile(&w, 15, 14, TR_TILE_STONE, 1);
    set_tile(&w, 15, 15, 396, 1);
    set_tile(&w, 15, 16, TR_TILE_STONE, 1);
    set_tile(&w, 15, 17, 0, 0);
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 15),
              TR_WG_OK, "396 scan");
    check(!active_at(&w, 15, 14), "stone above 396 killed");
    check(active_at(&w, 15, 15), "396 kept");
    check(!active_at(&w, 15, 16), "stone below 396 killed");
    check_i32(sim.small_consecutives_found, 2, "two runs");
    tr_world_free(&w);
}

static void test_solid_oob_range(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "oob solid setup");
    set_tile(&w, 15, 12, TR_TILE_STONE, 1);
    set_tile(&w, 15, 13, 800, 1);
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 15),
              TR_WG_ERR_RANGE, "type 800 RANGE");
    check(active_at(&w, 15, 12), "partial: run not flushed");
    check_i32(sim.small_consecutives_found, 0, "throw before found++");
    tr_world_free(&w);
}

static void test_identity_vs_world(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;

    check(setup(&sim, &w) == 0, "id setup");
    sim.identity.max_tiles_y = 50;
    check_i32(tr_worldgen_scan_tile_column_and_remove_clumps(&sim, 15),
              TR_WG_ERR_RANGE, "identity y > world");
    tr_world_free(&w);
}

int main(void)
{
    test_null_and_reset();
    test_bounds_skip_before_tile();
    test_full_cap_skips_oob();
    test_predicates();
    test_visit_order_2x2();
    test_cap_twenty_then_neighbors();
    test_kill_and_partial();
    test_scan_half_open_and_no_flush();
    test_run_length_twenty_not_counted();
    test_column_short_blob_large();
    test_clearable_breaks_run();
    test_solid_oob_range();
    test_identity_vs_world();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_tile_clumps %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_tile_clumps\n");
    return 0;
}
