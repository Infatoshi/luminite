#include "terraria/player_helper.h"
#include "terraria/numeric.h"

#include <stdio.h>
#include <string.h>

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

static void check_f32(float got, float want, const char *name)
{
    uint32_t a;
    uint32_t b;
    memcpy(&a, &got, sizeof(a));
    memcpy(&b, &want, sizeof(b));
    if (a != b) {
        fprintf(stderr, "FAIL %s got=%08x want=%08x\n", name, a, b);
        g_fails++;
    }
}

static void test_grab_range(void)
{
    tr_player_grab_state_t p;
    memset(&p, 0, sizeof(p));
    check_i32(tr_player_get_item_grab_range(&p, 1), 42, "grab default");
    p.gold_ring = 1;
    check_i32(tr_player_get_item_grab_range(&p, 71), 42 + 350, "grab coin ring");
    check_i32(tr_player_get_item_grab_range(&p, 1), 42, "grab ring non-coin");
    p.gold_ring = 0;
    p.mana_magnet = 1;
    check_i32(tr_player_get_item_grab_range(&p, 184), 42 + 300, "grab star");
    check_i32(tr_player_get_item_grab_range(&p, 4143), 42 + 300, "grab 4143");
    p.mana_magnet = 0;
    p.life_magnet = 1;
    check_i32(tr_player_get_item_grab_range(&p, 58), 42 + 250, "grab heart");
    p.life_magnet = 0;
    p.treasure_magnet = 1;
    check_i32(tr_player_get_item_grab_range(&p, 1), 42 + 150, "grab treasure");
    p.treasure_magnet = 0;
    check_i32(tr_player_get_item_grab_range(&p, 3822), 42 + 50, "grab 3822");
    check_i32(tr_player_get_item_grab_range(&p, 3453), 42 + 100, "grab nebula");
    check(tr_player_helper_item_known(0) == 1, "id 0 known");
    check(tr_player_helper_item_known(5455) == 1, "id 5455 known");
    check(tr_player_helper_item_known(5456) == 0, "id 5456 unknown");
    check(tr_player_helper_item_known(-1) == 0, "id -1 unknown");
}

static void test_check_mana(void)
{
    int32_t cost;
    int32_t after;
    int ok;

    tr_player_check_mana_arith(200, 1.0f, 40, 1, &cost, &ok, &after);
    check_i32(cost, 40, "mana cost 1.0");
    check(ok == 1, "mana ok 200>=40");
    check_i32(after, 160, "mana after pay");

    tr_player_check_mana_arith(200, 0.8f, 40, 1, &cost, &ok, &after);
    check_i32(cost, tr_f32_to_i32(40.0f * 0.8f), "mana cost 0.8");
    check_i32(after, 200 - tr_f32_to_i32(40.0f * 0.8f), "mana after 0.8");

    tr_player_check_mana_arith(10, 1.0f, 40, 1, &cost, &ok, &after);
    check(ok == 0, "mana not enough");
    check_i32(after, 10, "mana unpaid when short");

    tr_player_check_mana_arith(200, 1.0f, 40, 0, &cost, &ok, &after);
    check(ok == 1, "mana ok no pay");
    check_i32(after, 200, "mana after no pay");
}

static void test_gravity(void)
{
    float v;
    v = tr_player_apply_gravity(9.9f, 0.4f, 10.0f);
    check_f32(v, 10.0f, "grav clamp");
    v = tr_player_apply_gravity(1.0f, 0.4f, 10.0f);
    check_f32(v, 1.4f, "grav add");
    v = tr_player_apply_gravity_dir(1.0f, 0.4f, 10.0f, 1.0f);
    check_f32(v, 1.4f, "grav dir +");
    v = tr_player_apply_gravity_dir(-9.9f, 0.4f, 10.0f, -1.0f);
    check_f32(v, -10.0f, "grav dir - clamp");
    v = tr_player_apply_gravity_dir(-1.0f, 0.4f, 10.0f, -1.0f);
    check_f32(v, -1.4f, "grav dir - add");
}

static void test_weapon_damage(void)
{
    check_i32(tr_player_get_weapon_damage(1), 5, "pickaxe dmg");
    check_i32(tr_player_get_weapon_damage(24), 7, "wood sword dmg");
    check_i32(tr_player_get_weapon_damage(58), 0, "heart dmg");
    check_i32(tr_player_get_weapon_damage(71), 25, "copper coin dmg");
    check_i32(tr_player_get_weapon_damage(0), 0, "empty dmg");
    check_i32(tr_player_get_weapon_damage(5456), 0, "unknown dmg");
}

int main(void)
{
    test_grab_range();
    test_check_mana();
    test_gravity();
    test_weapon_damage();
    if (g_fails != 0) {
        fprintf(stderr, "%d failures\n", g_fails);
        return 1;
    }
    printf("PASS player_helper_test\n");
    return 0;
}
