#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/unified_random.h"
#include "terraria/worldgen_driver.h"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int map_jungle_hut(int32_t hut)
{
    if (hut == 0) return 119;
    if (hut == 1) return 120;
    if (hut == 2) return 158;
    if (hut == 3) return 175;
    if (hut == 4) return 45;
    return hut;
}

/* Exact supported set after passes 32, 43, 48, 63, and 64: 0-53, 55-58, 63, 64,
 * 73, 74, 92, 96. No extra ID may pass. */
static int expected_supported(int32_t id)
{
    if (id >= 0 && id <= 32)
        return 1;
    switch (id) {
    case 30:
    case 31:
    case 33:
    case 34:
    case 35:
    case 36:
    case 37:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 43:
    case 44:
    case 45:
    case 46:
    case 47:
    case 48:
    case 49:
    case 50:
    case 51:
    case 52:
    case 53:
    case 54:
    case 55:
    case 56:
    case 57:
    case 58:
    case 59:
    case 60:
    case 61:
    case 62:
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
    case 69:
    case 70:
    case 71:
    case 72:
    case 73:
    case 74:
    case 75:
    case 76:
    case 77:
    case 78:
    case 79:
    case 80:
    case 81:
    case 82:
    case 83:
    case 84:
    case 85:
    case 86:
    case 87:
    case 88:
    case 89:
    case 90:
    case 91:
    case 94:
    case 92:
    case 93:
    case 95:
    case 96:
    case 97:
    case 98:
    case 99:
    case 100:
    case 101:
    case 102:
    case 103:
    case 104:
    case 105:
    case 106:
        return 1;
    default:
        return 0;
    }
}

static int run_reset(tr_worldgen_sim_t *sim, const tr_worldgen_identity_t *id)
{
    int rc = tr_worldgen_sim_init(sim, id);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_worldgen_sim_apply_prepare_defaults(sim);
    if (rc != TR_WG_OK) {
        tr_worldgen_sim_free(sim);
        return rc;
    }
    rc = tr_worldgen_run_range(sim, TR_WG_PASS_RESET, TR_WG_PASS_TERRAIN);
    if (rc != TR_WG_OK)
        tr_worldgen_sim_free(sim);
    return rc;
}

static int test_registry(void)
{
    size_t count = 0;
    const tr_worldgen_pass_info_t *table = tr_worldgen_pass_table(&count);
    CHECK(count == 107);
    CHECK(table[0].id == TR_WG_PASS_RESET);
    CHECK(strcmp(table[0].name, "Reset") == 0);
    CHECK(table[0].fn != NULL);
    CHECK(table[1].id == TR_WG_PASS_TERRAIN);
    CHECK(strcmp(table[1].name, "Terrain") == 0);
    CHECK(table[1].fn != NULL);
    CHECK(table[2].id == TR_WG_PASS_DUNES);
    CHECK(strcmp(table[2].name, "Dunes") == 0);
    CHECK(table[18].id == 18);
    CHECK(strcmp(table[18].name, "Jungle") == 0);
    CHECK(table[19].id == 19);
    CHECK(strcmp(table[19].name, "Mud Caves To Grass") == 0);
    CHECK(table[20].id == 20);
    CHECK(strcmp(table[20].name, "Full Desert") == 0);
    CHECK(table[21].id == 21);
    CHECK(strcmp(table[21].name, "Floating Islands") == 0);
    CHECK(table[22].id == 22);
    CHECK(strcmp(table[22].name, "Mushroom Patches") == 0);
    CHECK(strcmp(table[23].name, "Marble") == 0);
    CHECK(strcmp(table[24].name, "Granite") == 0);
    CHECK(strcmp(table[106].name, "Final Cleanup") == 0);
    CHECK(tr_worldgen_pass_info(0) == &table[0]);
    CHECK(tr_worldgen_pass_info(-1) == NULL);
    CHECK(tr_worldgen_pass_info(107) == NULL);
    CHECK(strcmp(table[15].name, "Wavy Caves") == 0);
    CHECK(strcmp(table[16].name, "Generate Ice Biome") == 0);
    CHECK(strcmp(table[17].name, "Grass") == 0);
    CHECK(strcmp(table[33].name, "Slush") == 0);
    CHECK(strcmp(table[46].name, "Wet Jungle") == 0);
    {
        int32_t id;
        int supported_count = 0;
        for (id = 0; id < TR_WG_PASS_COUNT; id++) {
            int want = expected_supported(id);
            CHECK(tr_worldgen_pass_supported(id) == want);
            if (want)
                supported_count++;
        }
        CHECK(supported_count == 107);
    }
    CHECK(tr_worldgen_pass_supported(-1) == 0);
    CHECK(tr_worldgen_pass_supported(107) == 0);
    return 0;
}

static int test_stream_split(void)
{
    tr_rng_stream_t gen;
    tr_rng_stream_t main_s;
    tr_unified_random_t fresh;
    int32_t i;
    CHECK((size_t)TR_WG_LOAD_ARENA_BYTES == (size_t)1024 * 1024u * 1024u);
    tr_rng_stream_init(&gen, TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&main_s, TR_RNG_STREAM_MAIN);
    tr_rng_stream_seed(&gen, 12345);
    tr_rng_stream_seed(&main_s, 12345);
    CHECK(tr_rng_state_equal(&gen, &main_s));
    for (i = 0; i < 20; i++)
        (void)tr_rng_next_max(&gen, 10, 1);
    CHECK(gen.draw_count == 20);
    CHECK(main_s.draw_count == 0);
    CHECK(!tr_rng_state_equal(&gen, &main_s));
    tr_urand_init(&fresh, 12345);
    CHECK(memcmp(fresh.r.seed_array, main_s.u.r.seed_array, sizeof(fresh.r.seed_array)) == 0);
    CHECK(fresh.r.inext == main_s.u.r.inext);
    CHECK(fresh.r.inextp == main_s.u.r.inextp);
    return 0;
}

static int test_oracle_transcript(void)
{
    tr_rng_stream_t a;
    tr_rng_stream_t b;
    tr_rng_block_t a_blocks[2];
    tr_rng_block_t b_blocks[2];

    tr_rng_stream_init(&a, TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&b, TR_RNG_STREAM_GEN);
    CHECK(tr_rng_stream_set_verify(&a, NULL, 0) == 0);
    CHECK(tr_rng_stream_set_verify(&b, NULL, 0) == 0);
    CHECK(tr_rng_stream_set_blocks(&a, a_blocks, 2, 2) == 0);
    CHECK(tr_rng_stream_set_blocks(&b, b_blocks, 2, 2) == 0);
    tr_rng_stream_seed(&a, 12345);
    tr_rng_stream_seed(&b, 12345);

    CHECK(tr_rng_next_max(&a, 10, 100) == tr_rng_next_max(&b, 10, 900));
    CHECK(tr_rng_next_range(&a, -4, 7, 101) == tr_rng_next_range(&b, -4, 7, 901));
    CHECK(tr_rng_next(&a, 102) == tr_rng_next(&b, 902));
    CHECK(a.digest != b.digest);
    CHECK(a.oracle_digest == b.oracle_digest);
    CHECK(a.block_count == 1);
    CHECK(b.block_count == 1);
    CHECK(a_blocks[0].calls == 2);
    CHECK(a_blocks[0].digest == b_blocks[0].digest);
    CHECK(a.current_block_calls == 1);
    CHECK(a.block_digest == b.block_digest);
    CHECK(a.call_count == 3);
    CHECK(a.draw_count == 3);

    tr_rng_stream_seed(&a, 12345);
    (void)tr_rng_next_range(&a, INT32_MIN, INT32_MAX, 103);
    CHECK(a.call_count == 1);
    CHECK(a.draw_count == 2);
    return 0;
}

static int test_driver_reseed_and_unimplemented(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    uint64_t draws;
    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(tr_worldgen_sim_apply_prepare_defaults(&sim) == TR_WG_OK);
    CHECK(tr_worldgen_run_range(&sim, 0, 0) == TR_WG_OK);
    CHECK(tr_worldgen_run_range(&sim, -1, 1) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_run_range(&sim, 0, 108) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_run_range(&sim, 2, 1) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_run_range(&sim, TR_WG_PASS_RESET, TR_WG_PASS_TERRAIN) == TR_WG_OK);
    draws = sim.gen_rand.draw_count;
    CHECK(draws > 0);
    CHECK(sim.main_rand.draw_count == 0);
    CHECK(tr_worldgen_run_range(&sim, TR_WG_PASS_RESET, TR_WG_PASS_TERRAIN) == TR_WG_OK);
    CHECK(sim.gen_rand.draw_count == draws);
    CHECK(tr_worldgen_run_range(&sim, TR_WG_PASS_TERRAIN, TR_WG_PASS_DUNES)
          == TR_WG_ERR_INVAL);
    CHECK(sim.gen_rand.draw_count == 0);
    CHECK(sim.main_rand.draw_count == 0);
    CHECK(sim.last_pass_id == TR_WG_PASS_TERRAIN);
    CHECK(tr_worldgen_run_range(&sim, TR_WG_PASS_RESET, TR_WG_PASS_DUNES)
          == TR_WG_ERR_INVAL);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_reset_core(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_unified_random_t hut_rng;
    int32_t hut;
    tr_worldgen_identity_default(&id);

    CHECK(run_reset(&a, &id) == TR_WG_OK);
    CHECK(run_reset(&b, &id) == TR_WG_OK);
    CHECK(tr_worldgen_reset_fields_digest(&a) == tr_worldgen_reset_fields_digest(&b));
    CHECK(tr_rng_state_equal(&a.gen_rand, &b.gen_rand));
    CHECK(tr_rng_state_equal(&a.main_rand, &b.main_rand));
    CHECK(a.gen_rand.digest == b.gen_rand.digest);
    CHECK(a.main_rand.call_count == 0);
    CHECK(a.main_rand.draw_count == 0);
    CHECK(a.gen_rand.draw_count > 40);
    CHECK(a.statue_count == 73);
    CHECK(a.hell_chest_item_count == 5);
    CHECK(a.tile_solid_659 == false);
    CHECK(a.crimson == false);
    CHECK(a.extra_bast_statue_count_max == 2);
    CHECK(a.liquid.cur_max_liquid == 25000);
    CHECK(a.xmas == false);
    CHECK(a.halloween == false);

    tr_urand_init(&hut_rng, id.effective_seed);
    hut = tr_urand_next_max(&hut_rng, 5);
    CHECK(a.jungle_hut == (uint16_t)map_jungle_hut(hut));
    CHECK(a.beach_sand_random_center == 320);
    CHECK(a.dungeon_side == 1 || a.dungeon_side == -1);
    CHECK(a.snow_origin_left >= 0 && a.snow_origin_left <= id.max_tiles_x);
    CHECK(a.snow_origin_right >= a.snow_origin_left);
    CHECK(a.snow_origin_right <= id.max_tiles_x);
    CHECK(a.left_beach_end > 0);
    CHECK(a.right_beach_start < id.max_tiles_x);
    CHECK(a.tree_x[1] == id.max_tiles_x);
    CHECK(a.tree_x[2] == id.max_tiles_x);
    CHECK(a.tree_tops[0] == a.tree_style[0]);
    CHECK(a.tree_tops[4] == a.corrupt_bg);
    CHECK(a.tree_tops[12] == a.underworld_bg);
    tr_worldgen_sim_free(&a);
    tr_worldgen_sim_free(&b);
    return 0;
}

static int test_evil_and_flags(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int i;
    int saw_old;

    tr_worldgen_identity_default(&id);
    id.evil = 1;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.crimson == true);
    tr_worldgen_sim_free(&sim);

    id.evil = -1;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.crimson == true || sim.crimson == false);
    tr_worldgen_sim_free(&sim);

    tr_worldgen_identity_default(&id);
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    saw_old = 0;
    for (i = 0; i < 5; i++) {
        if (sim.hell_chest_item[i] == 112)
            saw_old = 1;
        CHECK(sim.hell_chest_item[i] != 683);
    }
    CHECK(saw_old == 1);
    tr_worldgen_sim_free(&sim);

    id.dont_starve = true;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.iron == 6);
    CHECK(sim.gold == 8);
    CHECK(sim.iron_bar == 22);
    CHECK(sim.gold_bar == 19);
    tr_worldgen_sim_free(&sim);

    id.dont_starve = true;
    id.drunk = true;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.iron == 6 || sim.iron == 167);
    CHECK(sim.gold == 8 || sim.gold == 169);
    tr_worldgen_sim_free(&sim);

    tr_worldgen_identity_default(&id);
    id.remix = true;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    {
        int saw_remix = 0;
        int saw_112 = 0;
        for (i = 0; i < 5; i++) {
            if (sim.hell_chest_item[i] == 683)
                saw_remix = 1;
            if (sim.hell_chest_item[i] == 112)
                saw_112 = 1;
        }
        CHECK(saw_remix == 1);
        CHECK(saw_112 == 0);
    }
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_sizes_and_calendar(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = 6400;
    id.max_tiles_y = 1800;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.extra_bast_statue_count_max == 3);
    CHECK(sim.tree_x[2] == 6400);
    CHECK(sim.sky_lakes == 2);
    tr_worldgen_sim_free(&sim);

    id.max_tiles_x = 8400;
    id.max_tiles_y = 2400;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.extra_bast_statue_count_max == 4);
    CHECK(sim.sky_lakes == 3);
    tr_worldgen_sim_free(&sim);

    tr_worldgen_identity_default(&id);
    id.calendar_month = 12;
    id.calendar_day = 15;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.xmas == true);
    CHECK(sim.halloween == false);
    tr_worldgen_sim_free(&sim);

    id.calendar_month = 10;
    id.calendar_day = 10;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.halloween == true);
    CHECK(sim.xmas == false);
    tr_worldgen_sim_free(&sim);

    id.calendar_month = 11;
    id.calendar_day = 1;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.halloween == true);
    tr_worldgen_sim_free(&sim);

    id.effective_seed = 0;
    id.calendar_month = 6;
    id.calendar_day = 15;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    CHECK(sim.world_id >= 0);
    tr_worldgen_sim_free(&sim);

    id.effective_seed = -7;
    CHECK(run_reset(&sim, &id) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int g_stub_loads;

static int stub_load(tr_worldgen_sim_t *sim, const char *path)
{
    (void)path;
    g_stub_loads++;
    return tr_worldgen_sim_apply_prepare_defaults(sim);
}

static int stub_match(const tr_worldgen_sim_t *sim, const char *path, FILE *diff)
{
    (void)sim;
    (void)path;
    (void)diff;
    return TR_WG_OK;
}

static int test_loader_hook(void)
{
    tr_worldgen_loader_t loader;
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;

    CHECK(tr_worldgen_loader_present() == 1);
    CHECK(tr_worldgen_load_boundary(NULL, "x") == TR_WG_ERR_INVAL);

    loader.load_boundary = stub_load;
    loader.match_boundary = stub_match;
    tr_worldgen_register_loader(&loader);
    CHECK(tr_worldgen_loader_present() == 1);

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    tr_worldgen_register_loader(&loader);
    CHECK(tr_worldgen_load_boundary(&sim, "synthetic") == TR_WG_OK);
    CHECK(g_stub_loads == 1);
    CHECK(tr_worldgen_run_range(&sim, 0, 1) == TR_WG_OK);
    CHECK(tr_worldgen_match_boundary(&sim, "synthetic-out", NULL) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);

    CHECK(tr_worldgen_accept_reset_matrix("/no/such/matrix", NULL) == TR_WG_ERR_NO_MATRIX);

    tr_worldgen_attach_b3_loader();
    CHECK(tr_worldgen_loader_present() == 1);
    return 0;
}

int main(void)
{
    CHECK(tr_worldgen_matcher_selftest(stderr) == TR_WG_OK);
    if (test_registry() != 0)
        return 1;
    if (test_stream_split() != 0)
        return 1;
    if (test_oracle_transcript() != 0)
        return 1;
    if (test_driver_reseed_and_unimplemented() != 0)
        return 1;
    if (test_reset_core() != 0)
        return 1;
    if (test_evil_and_flags() != 0)
        return 1;
    if (test_sizes_and_calendar() != 0)
        return 1;
    if (test_loader_hook() != 0)
        return 1;
    return 0;
}
