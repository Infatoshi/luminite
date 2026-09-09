/* Player.UpdateDyes, UpdateItemDye, UpdateVisibleAccessories, and
 * ResetVisibleAccessories. Isolated type-B phases: player.UpdateDyes,
 * player.UpdateVisibleAccessories, player.ResetVisibleAccessories.
 * Oracle: Player.cs / Player.TML.cs. Dedicated-server netMode 0.
 *
 * Full Player.Update still aborts in UpdateBiomes (Player.cs:14188) before
 * ResetEffects/UpdateDyes (Player.cs:21283), so the player phase carries
 * these fields. Isolated steps write them.
 */

#include "terraria/player/player.h"

#include "terraria/tables/item_sets.h"

#include <stddef.h>

enum {
    TR_PLAYER_ARMOR = 20,
    TR_PLAYER_DYE = 10,
    TR_PLAYER_MISC_DYE = 5,
    TR_PLAYER_INVENTORY = 59,
    TR_ARMOR_BACK_COUNT = 37,
    TR_ARMOR_SHIELD_COUNT = 10,
    TR_ARMOR_FACE_COUNT = 22,
    TR_ARMOR_BALLOON_COUNT = 20,
    TR_ARMOR_SHOE_COUNT = 27,
    TR_ARMOR_LEGS_COUNT = 236
};

typedef struct {
    int32_t type;
    int32_t stack;
    int32_t dye;
    int32_t head_slot;
    int32_t body_slot;
    int32_t leg_slot;
    int32_t hand_on_slot;
    int32_t hand_off_slot;
    int32_t back_slot;
    int32_t front_slot;
    int32_t shoe_slot;
    int32_t waist_slot;
    int32_t shield_slot;
    int32_t neck_slot;
    int32_t face_slot;
    int32_t beard_slot;
    int32_t balloon_slot;
    int32_t wing_slot;
    int32_t string_color;
} tr_player_eq_item_t;

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static int master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode Main.cs:2645. */
    if (sim->world.override_for_master_mode)
        return 1;
    if (sim->world.get_good_world && expert_mode(sim))
        return 1;
    return 0;
}

static int item_is_air(const tr_player_eq_item_t *it)
{
    /* Item.IsAir Item.cs:875. */
    if (it->type > 0)
        return it->stack <= 0;
    return 1;
}

static int set_has(const int32_t *ids, int n, int32_t v)
{
    int i;
    for (i = 0; i < n; i++) {
        if (ids[i] == v)
            return 1;
    }
    return 0;
}

static int player_male(int32_t skin_variant)
{
    /* PlayerVariantID.Sets.Male PlayerVariantID.cs:15. */
    return skin_variant == 0 || skin_variant == 1 || skin_variant == 2
        || skin_variant == 3 || skin_variant == 8 || skin_variant == 10;
}

static int slot_unlocked(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int slot)
{
    /* Player.IsItemSlotUnlockedAndUsable Player.cs:10252. */
    switch (slot) {
    default:
        return 1;
    case 8:
    case 18: {
        int result = p->extra_accessory ? 1 : 0;
        if (!expert_mode(sim) && !sim->world.game_menu)
            result = 0;
        return result;
    }
    case 9:
    case 19: {
        int result = 1;
        if (!master_mode(sim) && !sim->world.game_menu)
            result = 0;
        return result;
    }
    }
}

static tr_player_eq_item_t armor_at(const tr_tick_player_t *p, int i)
{
    tr_player_eq_item_t it;
    it.type = p->armor_type[i];
    it.stack = p->armor_stack[i];
    it.dye = p->armor_dye[i];
    it.head_slot = p->armor_head_slot[i];
    it.body_slot = p->armor_body_slot[i];
    it.leg_slot = p->armor_leg_slot[i];
    it.hand_on_slot = p->armor_hand_on_slot[i];
    it.hand_off_slot = p->armor_hand_off_slot[i];
    it.back_slot = p->armor_back_slot[i];
    it.front_slot = p->armor_front_slot[i];
    it.shoe_slot = p->armor_shoe_slot[i];
    it.waist_slot = p->armor_waist_slot[i];
    it.shield_slot = p->armor_shield_slot[i];
    it.neck_slot = p->armor_neck_slot[i];
    it.face_slot = p->armor_face_slot[i];
    it.beard_slot = p->armor_beard_slot[i];
    it.balloon_slot = p->armor_balloon_slot[i];
    it.wing_slot = p->armor_wing_slot[i];
    it.string_color = p->armor_string_color[i];
    return it;
}

static int32_t dye_dye_at(const tr_tick_player_t *p, int i)
{
    return p->dye_dye[i];
}

static int32_t misc_dye_at(const tr_tick_player_t *p, int i)
{
    return p->misc_dyes_dye[i];
}

static int held_item_type(const tr_tick_player_t *p)
{
    int32_t sel = p->selected_item;
    if (sel < 0 || sel >= TR_PLAYER_INVENTORY)
        return 0;
    return p->inventory[sel].type;
}

static int update_item_dye(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           int is_not_in_vanity, int hidden,
                           const tr_player_eq_item_t *armor, int32_t dye)
{
    int skip_visual;
    int flag;

    /* Player.UpdateItemDye Player.cs:7963. */
    if (item_is_air(armor))
        return TR_TICK_OK;

    skip_visual = armor->wing_slot > 0 || armor->type == 934 || armor->type == 4341
        || armor->type == 5126 || armor->type == 4563 || armor->type == 1987;
    flag = is_not_in_vanity && hidden;

    if (armor->shield_slot > 0 && armor->shield_slot < TR_ARMOR_SHIELD_COUNT
        && (p->c_shield_fallback == -1 || !flag))
        p->c_shield_fallback = dye;

    /* ItemLoader.UpdateItemDye: no ModItem on these fixtures. Player.cs:7973. */

    if (!skip_visual && flag)
        return TR_TICK_OK;

    if (armor->hand_on_slot > 0)
        p->c_hand_on = dye;
    if (armor->hand_off_slot > 0)
        p->c_hand_off = dye;

    if (armor->back_slot > 0) {
        /* ArmorIDs.Back.Sets Player.cs:7985. ArmorIDs.cs:969/975. */
        static const int32_t backpack[] = {7, 8, 9, 10, 15, 16, 32, 33};
        static const int32_t tail[] = {18, 19, 21, 25, 26, 27, 28};
        if (armor->back_slot >= TR_ARMOR_BACK_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateItemDye backSlot %d ArmorIDs.Back.Count Player.cs:7985",
                                    (int)armor->back_slot);
        }
        if (set_has(backpack, 8, armor->back_slot))
            p->c_backpack = dye;
        else if (set_has(tail, 7, armor->back_slot))
            p->c_tail = dye;
        else
            p->c_back = dye;
    }

    if (armor->front_slot > 0)
        p->c_front = dye;

    if (armor->shoe_slot > 0) {
        if (armor->type == 4822 || armor->type == 4874)
            p->c_flame_waker = dye;
        else
            p->c_shoe = dye;
    }

    if (armor->waist_slot > 0)
        p->c_waist = dye;
    if (armor->shield_slot > 0)
        p->c_shield = dye;
    if (armor->neck_slot > 0)
        p->c_neck = dye;

    if (armor->face_slot > 0) {
        /* ArmorIDs.Face.Sets Player.cs:8013. ArmorIDs.cs:1263/1270. */
        static const int32_t face_head[] = {12, 10, 13, 11};
        static const int32_t face_flower[] = {1, 6, 9, 8};
        if (armor->face_slot >= TR_ARMOR_FACE_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateItemDye faceSlot %d ArmorIDs.Face.Count Player.cs:8013",
                                    (int)armor->face_slot);
        }
        if (set_has(face_head, 4, armor->face_slot))
            p->c_face_head = dye;
        else if (set_has(face_flower, 4, armor->face_slot))
            p->c_face_flower = dye;
        else
            p->c_face = dye;
    }

    if (armor->beard_slot > 0)
        p->c_beard = dye;

    if (armor->balloon_slot > 0) {
        /* ArmorIDs.Balloon.Sets.DrawInFrontOfBackArmLayer ArmorIDs.cs:1316. */
        if (armor->balloon_slot >= TR_ARMOR_BALLOON_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateItemDye balloonSlot %d ArmorIDs.Balloon.Count Player.cs:8025",
                                    (int)armor->balloon_slot);
        }
        if (armor->balloon_slot == 18)
            p->c_balloon_front = dye;
        else
            p->c_balloon = dye;
    }

    if (armor->wing_slot > 0)
        p->c_wings = dye;
    if (armor->type == 934)
        p->c_carpet = dye;
    if (armor->type == 4404)
        p->c_floating_tube = dye;
    if (armor->type == 4341 || armor->type == 5126)
        p->c_portable_stool = dye;
    if (armor->type == 4563)
        p->c_unicorn_horn = dye;
    if (armor->type == 1987)
        p->c_angel_halo = dye;
    if (armor->type == 4762)
        p->c_minion = dye;
    if (armor->type == 3929)
        p->c_lein_shampoo = dye;
    return TR_TICK_OK;
}

int tr_tick_player_update_dyes(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int i;
    int rc;

    /* Player.UpdateDyes Player.cs:7929. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    p->c_shield_fallback = -1;
    p->c_head = 0;
    p->c_body = 0;
    p->c_legs = 0;
    p->c_hand_on = 0;
    p->c_hand_off = 0;
    p->c_back = 0;
    p->c_front = 0;
    p->c_shoe = 0;
    p->c_waist = 0;
    p->c_shield = 0;
    p->c_neck = 0;
    p->c_face = 0;
    p->c_face_head = 0;
    p->c_face_flower = 0;
    p->c_balloon = 0;
    /* Vanilla assigns cBalloon twice in the reset chain; cBalloonFront is
     * not cleared here. Player.cs:7931. */
    p->c_wings = 0;
    p->c_carpet = 0;
    p->c_floating_tube = 0;
    p->c_backpack = 0;
    p->c_tail = 0;
    p->c_grapple = 0;
    p->c_mount = 0;
    p->c_minecart = 0;
    p->c_pet = 0;
    p->c_light = 0;
    p->c_yorai = 0;
    p->c_portable_stool = 0;
    p->c_unicorn_horn = 0;
    p->c_angel_halo = 0;
    p->c_beard = 0;
    p->c_minion = 0;
    p->c_lein_shampoo = 0;
    p->c_flame_waker = 0;
    p->skin_dye_packed = 0;

    p->c_head = dye_dye_at(p, 0);
    p->c_body = dye_dye_at(p, 1);
    p->c_legs = dye_dye_at(p, 2);
    if (p->wears_robe)
        p->c_legs = p->c_body;

    p->c_pet = misc_dye_at(p, 0);
    p->c_light = misc_dye_at(p, 1);
    p->c_minecart = misc_dye_at(p, 2);
    p->c_mount = misc_dye_at(p, 3);
    p->c_grapple = misc_dye_at(p, 4);

    for (i = 0; i < TR_PLAYER_ARMOR; i++) {
        if (slot_unlocked(sim, p, i)) {
            int num = i % TR_PLAYER_DYE;
            tr_player_eq_item_t armor = armor_at(p, i);
            int hidden = p->hide_visible_accessory[num] ? 1 : 0;
            rc = update_item_dye(sim, p, i < 10, hidden, &armor, dye_dye_at(p, num));
            if (rc != TR_TICK_OK)
                return rc;
        }
        /* AccessorySlotLoader.ModSlotPlayer.UpdateDyes: SlotCount 0 with no
         * mod accessory slots. Player.cs:7952. */
    }

    /* PlayerLoader.UpdateDyes: no ModPlayer hooks. Player.cs:7958. */
    p->c_yorai = p->c_pet;
    return TR_TICK_OK;
}

static int item_visually_incompatible(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                      const tr_player_eq_item_t *item, int *out)
{
    int held;

    /* Player.ItemIsVisuallyIncompatible Player.cs:30427. */
    if (p->composite_back_arm.enabled && item->shield_slot > 0) {
        *out = 1;
        return TR_TICK_OK;
    }

    held = held_item_type(p);
    if (item->shield_slot > 0 && tr_item_sets_is_food(held)) {
        *out = 1;
        return TR_TICK_OK;
    }

    if (p->body == 96 && item->back_slot > 0) {
        static const int32_t tail[] = {18, 19, 21, 25, 26, 27, 28};
        if (item->back_slot >= TR_ARMOR_BACK_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ItemIsVisuallyIncompatible backSlot %d Player.cs:30435",
                                    (int)item->back_slot);
        }
        if (set_has(tail, 7, item->back_slot)) {
            *out = 1;
            return TR_TICK_OK;
        }
    }

    if (p->legs > 0 && item->shoe_slot == 15) {
        /* ArmorIDs.Legs.Sets.IncompatibleWithFrogLeg ArmorIDs.cs:659. */
        static const int32_t frog[] = {106, 143, 217, 222, 226, 228, 138};
        if (p->legs >= TR_ARMOR_LEGS_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ItemIsVisuallyIncompatible legs %d Player.cs:30438",
                                    (int)p->legs);
        }
        if (set_has(frog, 7, p->legs)) {
            *out = 1;
            return TR_TICK_OK;
        }
    }

    if (item->balloon_slot == 18 && (p->body == 93 || p->body == 83)) {
        *out = 1;
        return TR_TICK_OK;
    }
    *out = 0;
    return TR_TICK_OK;
}

static int update_visible_accessory(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                    int item_slot, const tr_player_eq_item_t *item, int modded)
{
    /* Player.UpdateVisibleAccessory Player.cs:30456. */
    if (item->string_color > 0)
        p->string_color = item->string_color;
    if (item->hand_on_slot > 0)
        p->handon = item->hand_on_slot;
    if (item->hand_off_slot > 0)
        p->handoff = item->hand_off_slot;

    if (item->back_slot > 0) {
        static const int32_t backpack[] = {7, 8, 9, 10, 15, 16, 32, 33};
        static const int32_t tail[] = {18, 19, 21, 25, 26, 27, 28};
        if (item->back_slot >= TR_ARMOR_BACK_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateVisibleAccessory backSlot %d Player.cs:30468",
                                    (int)item->back_slot);
        }
        if (set_has(backpack, 8, item->back_slot))
            p->backpack = item->back_slot;
        else if (set_has(tail, 7, item->back_slot))
            p->tail = item->back_slot;
        else {
            p->back = item->back_slot;
            p->front = -1;
        }
    }

    if (item->front_slot > 0)
        p->front = item->front_slot;

    if (p->sitting.is_sitting)
        p->back = -1;

    if (item->shoe_slot > 0) {
        p->shoe = item->shoe_slot;
        if (!player_male(p->skin_variant)) {
            if (p->shoe >= TR_ARMOR_SHOE_COUNT) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED UpdateVisibleAccessory shoe %d MaleToFemaleID Player.cs:30488",
                                        (int)p->shoe);
            }
            /* ArmorIDs.Shoe.Sets.MaleToFemaleID ArmorIDs.cs:1062. */
            if (p->shoe == 25)
                p->shoe = 26;
        }
    }

    if (item->waist_slot > 0)
        p->waist = item->waist_slot;
    if (item->shield_slot > 0)
        p->shield = item->shield_slot;
    if (item->neck_slot > 0)
        p->neck = item->neck_slot;

    if (item->face_slot > 0) {
        static const int32_t face_head[] = {12, 10, 13, 11};
        static const int32_t face_flower[] = {1, 6, 9, 8};
        if (item->face_slot >= TR_ARMOR_FACE_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateVisibleAccessory faceSlot %d Player.cs:30502",
                                    (int)item->face_slot);
        }
        if (set_has(face_head, 4, item->face_slot))
            p->face_head = item->face_slot;
        else if (set_has(face_flower, 4, item->face_slot))
            p->face_flower = item->face_slot;
        else
            p->face = item->face_slot;
    }

    if (item->balloon_slot > 0) {
        if (item->balloon_slot >= TR_ARMOR_BALLOON_COUNT) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateVisibleAccessory balloonSlot %d Player.cs:30511",
                                    (int)item->balloon_slot);
        }
        if (item->balloon_slot == 18)
            p->balloon_front = item->balloon_slot;
        else
            p->balloon = item->balloon_slot;
    }

    if (item->beard_slot > 0)
        p->beard = item->beard_slot;
    if (item->wing_slot > 0)
        p->wings = item->wing_slot;

    if (item->type == 3580) {
        p->yoraiz0r_eye = item_slot - 2;
        if (modded)
            p->yoraiz0r_eye += 5;
    }
    if (item->type == 3581)
        p->yoraiz0r_darkness = 1;
    if (item->type == 3929)
        p->leinfors_hair = 1;
    if (item->type == 4404)
        p->has_floating_tube = 1;
    if (item->type == 4563)
        p->has_unicorn_horn = 1;
    if (item->type == 1987)
        p->has_angel_halo = 1;
    if (item->type == 5075)
        p->has_rainbow_cursor = 1;
    /* ItemLoader.UpdateVisibleAccessory: no ModItem. Player.cs:30548. */
    return TR_TICK_OK;
}

static int update_visible_accessories_one(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          const tr_player_eq_item_t *item, int invisible,
                                          int slot, int modded)
{
    int incompat;
    int rc;

    /* Player.UpdateVisibleAccessories(Item, bool, int, bool) Player.TML.cs:479. */
    if (p->eoc_dash > 0 && p->shield == -1 && item->shield_slot != -1) {
        p->shield = item->shield_slot;
        if (p->c_shield_fallback != -1)
            p->c_shield = p->c_shield_fallback;
    }
    if (p->shield_raised && p->shield == -1 && item->shield_slot != -1) {
        p->shield = item->shield_slot;
        if (p->c_shield_fallback != -1)
            p->c_shield = p->c_shield_fallback;
    }

    rc = item_visually_incompatible(sim, p, item, &incompat);
    if (rc != TR_TICK_OK)
        return rc;
    if (incompat)
        return TR_TICK_OK;

    if (item->wing_slot > 0) {
        if (invisible && (p->velocity.y == 0.0f || p->mount.active))
            return TR_TICK_OK;
        p->wings = item->wing_slot;
    }

    if (!invisible)
        return update_visible_accessory(sim, p, slot, item, modded);
    /* ItemLoader.UpdateVisibleAccessory hideVisuals: no ModItem. */
    return TR_TICK_OK;
}

int tr_tick_player_reset_visible_accessories(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    /* Player.ResetVisibleAccessories Player.cs:25045. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    p->handon = -1;
    p->handoff = -1;
    p->back = -1;
    p->front = -1;
    p->shoe = -1;
    p->waist = -1;
    p->shield = -1;
    p->neck = -1;
    p->face = -1;
    p->balloon = -1;
    p->backpack = -1;
    p->tail = -1;
    p->face_head = -1;
    p->face_flower = -1;
    p->balloon_front = -1;
    p->beard = -1;
    return TR_TICK_OK;
}

int tr_tick_player_update_visible_accessories(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int i;
    int rc;
    int held;

    /* Player.UpdateVisibleAccessories Player.cs:30365. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    for (i = 3; i < 10; i++) {
        tr_player_eq_item_t item;
        int hidden;
        if (!slot_unlocked(sim, p, i))
            continue;
        item = armor_at(p, i);
        hidden = p->hide_visible_accessory[i] ? 1 : 0;
        rc = update_visible_accessories_one(sim, p, &item, hidden, i, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* PlayerLoader.UpdateVisibleAccessories: ModAccessorySlotPlayer loops
     * SlotCount 0. Player.cs:30407. */

    for (i = 13; i < 20; i++) {
        tr_player_eq_item_t item2;
        int incompat;
        if (!slot_unlocked(sim, p, i))
            continue;
        item2 = armor_at(p, i);
        rc = item_visually_incompatible(sim, p, &item2, &incompat);
        if (rc != TR_TICK_OK)
            return rc;
        if (incompat)
            continue;
        rc = update_visible_accessory(sim, p, i, &item2, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* PlayerLoader.UpdateVisibleVanityAccessories: SlotCount 0. Player.cs:30418. */

    held = held_item_type(p);
    if (held == 4760 && p->owned_projectile_counts[866] < 1) {
        p->shield = 9;
        p->c_shield = 0;
    }
    return TR_TICK_OK;
}
