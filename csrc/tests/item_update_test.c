/* Focused helpers for Item.UpdateItem. Does not prove parity.
 * Gate: make -C hellstone tick-accept-item-update
 */

#include "terraria/item/item.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"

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

static void fill_from_defaults(tr_tick_item_t *it, uint32_t id)
{
    memset(it, 0, sizeof(*it));
    it->type = tr_item_defaults_type(id);
    it->create_tile = tr_item_defaults_create_tile(id);
    it->create_wall = tr_item_defaults_create_wall(id);
    it->ammo = tr_item_defaults_ammo(id);
    it->not_ammo = tr_item_defaults_not_ammo(id) ? 1u : 0u;
    it->consumable = tr_item_defaults_consumable(id) ? 1u : 0u;
    it->dye = tr_item_defaults_dye(id);
    it->paint = (uint8_t)(tr_item_defaults_paint(id) & 0xff);
    it->paint_coating = (uint8_t)(tr_item_defaults_paint_coating(id) & 0xff);
    it->material = tr_item_defaults_material(id) ? 1u : 0u;
    it->max_stack = tr_item_defaults_max_stack(id);
    it->stack = 1;
    it->rare = tr_item_defaults_rare(id);
    it->width = tr_item_defaults_width(id);
    it->height = tr_item_defaults_height(id);
}

int main(void)
{
    tr_tick_item_t dirt;
    tr_tick_item_t gel;
    tr_tick_item_t coin;
    tr_tick_item_t sword;

    check(tr_item_is_a_coin(71), "copper coin");
    check(tr_item_is_a_coin(72), "silver coin");
    check(tr_item_is_a_coin(73), "gold coin");
    check(tr_item_is_a_coin(74), "platinum coin");
    check(!tr_item_is_a_coin(2), "dirt is not coin");
    check(!tr_item_is_a_coin(23), "gel is not coin");
    check(!tr_item_is_a_coin(24), "sword is not coin");

    fill_from_defaults(&dirt, 2u);
    fill_from_defaults(&gel, 23u);
    fill_from_defaults(&coin, 71u);
    fill_from_defaults(&sword, 24u);

    check(tr_item_can_combine_stack_in_world(&dirt), "dirt combines");
    check(tr_item_can_combine_stack_in_world(&gel), "gel combines");
    check(tr_item_can_combine_stack_in_world(&coin), "coin CanCombine true");
    check_i32(sword.max_stack, 1, "sword max stack");
    check(tr_item_defaults_rare(2u) == 0, "dirt rare 0");
    check(tr_item_defaults_rare(23u) == 0, "gel rare 0");
    check(tr_item_defaults_rare(71u) == 0, "coin rare 0");
    check(!tr_item_sets_is_lava_immune_regardless_of_rarity(2), "dirt burns");
    check(!tr_item_sets_is_lava_immune_regardless_of_rarity(23), "gel burns");
    check(!tr_item_sets_item_no_gravity(2), "dirt has gravity");
    check(tr_item_sets_item_no_gravity(3456), "solar fragment no gravity");
    check(tr_item_is_a_coin(72), "silver coin");
    check(tr_item_sets_shimmer_transform_to_item(12) > 0, "copper ore shimmers");
    check(!tr_item_sets_nebula_pickup(2), "dirt not nebula");
    check_i32(tr_item_sets_item_spawn_decay_speed(2), 1, "dirt decay 1");

    if (g_fails) {
        fprintf(stderr, "FAIL item_update_test %d\n", g_fails);
        return 1;
    }
    printf("PASS item_update_test\n");
    return 0;
}
