#include <stdint.h>
#include <stdio.h>

#include "terraria/worldgen_tile_rules.h"

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static int in_list(int32_t type, const int32_t *ids, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (ids[i] == type)
            return 1;
    }
    return 0;
}

static void test_tile_id_count(void)
{
    check(TR_TILE_ID_COUNT == 693, "TileID.Count 693");
}

static void test_stone_oracle_snapshot(void)
{
    static const int32_t k_stone[] = {63, 64, 65, 66, 67, 68, 130, 131, 566};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = in_list(t, k_stone, 9);
        if (tr_tile_is_stone(t) != want) {
            fprintf(stderr, "FAIL stone type=%d got=%d want=%d\n", (int)t,
                    tr_tile_is_stone(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_is_stone(-1), "stone -1 false");
    check(!tr_tile_is_stone(TR_TILE_ID_COUNT), "stone Count false");
    check(!tr_tile_is_stone(1000), "stone 1000 false");
    check(tr_tile_is_stone(63) && tr_tile_is_stone(566), "stone ends set");
    check(!tr_tile_is_stone(1) && !tr_tile_is_stone(0) && !tr_tile_is_stone(53),
          "dirt stone sand not tileStone");
}

static void test_ore_oracle_snapshot(void)
{
    static const int32_t k_ore[] = {7,  166, 6,   167, 9,   168, 8,
                                    169, 22,  204, 37,  58,  107, 221,
                                    108, 222, 111, 223, 211};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = in_list(t, k_ore, 19);
        if (tr_tile_is_ore(t) != want) {
            fprintf(stderr, "FAIL ore type=%d got=%d want=%d\n", (int)t,
                    tr_tile_is_ore(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_is_ore(-1), "ore -1 false");
    check(!tr_tile_is_ore(TR_TILE_ID_COUNT), "ore Count false");
    check(!tr_tile_is_ore(0) && !tr_tile_is_ore(1) && !tr_tile_is_ore(53),
          "dirt stone sand not ore");
    check(tr_tile_is_ore(211) && !tr_tile_is_ore(56), "chlorophyte in, not 56");
}

static void test_can_clear_oracle_snapshot(void)
{
    static const int32_t k_blocked[] = {396, 400, 401, 397, 398, 399,
                                        404, 368, 367, 226, 237};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = !in_list(t, k_blocked, 11);
        if (tr_tile_can_be_cleared_during_generation(t) != want) {
            fprintf(stderr, "FAIL can_clear type=%d got=%d want=%d\n", (int)t,
                    tr_tile_can_be_cleared_during_generation(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_can_be_cleared_during_generation(-1), "can_clear -1 false");
    check(!tr_tile_can_be_cleared_during_generation(TR_TILE_ID_COUNT),
          "can_clear Count false");
    check(tr_tile_can_be_cleared_during_generation(0), "dirt can clear");
    check(tr_tile_can_be_cleared_during_generation(1), "stone can clear");
    check(tr_tile_can_be_cleared_during_generation(53), "sand can clear");
    check(!tr_tile_can_be_cleared_during_generation(396), "sandstone blocked");
}

int main(void)
{
    test_tile_id_count();
    test_stone_oracle_snapshot();
    test_ore_oracle_snapshot();
    test_can_clear_oracle_snapshot();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_tile_rules %d checks\n", g_fails);
        return 1;
    }
    printf("PASS worldgen_tile_rules\n");
    return 0;
}
