/* Player.UpdateEquips and Player.UpdateArmorSets. Named type-B phases.
 * Oracle: Player.cs. Dedicated-server netMode 0.
 *
 * Player.armor[] is an Item[] and stays unbound in the typed sim; this
 * body reads the retained checkpoint objects. DefenseStat is an empty
 * layout, so statDefense writes are not stored. extraJumps is a value
 * array and is written back on the checkpoint tree. Player.damageData is
 * skipped as tmodloader_hook, so GetDamage / GetCritChance /
 * GetAttackSpeed / GetKnockback writes are not stored.
 */

#include "terraria/player/player.h"

#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"

#include <stddef.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_EXTRA_JUMP_FLIPPER = 0,
    TR_EXTRA_JUMP_CLOUD = 9
};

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
    if (sim->world.override_for_master_mode)
        return 1;
    return 0;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static tr_ck_value_t *player_object(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim || !sim->ck || !sim->ck->players.objects)
        return NULL;
    if (slot < 0 || slot >= sim->ck->players.count)
        return NULL;
    return &sim->ck->players.objects[slot];
}

static tr_ck_value_t *item_at(tr_ck_value_t *player, const char *arr, int32_t i)
{
    tr_ck_value_t *a;
    if (!player || !arr || i < 0)
        return NULL;
    a = ck_obj_field(player, arr);
    if (!a || a->kind != TR_CK_KIND_ARRAY || !a->u.seq.items)
        return NULL;
    if (i >= a->n)
        return NULL;
    return &a->u.seq.items[i];
}

static int item_i32(tr_ck_value_t *item, const char *name, int32_t *out)
{
    tr_ck_value_t *f;
    if (!out)
        return -1;
    *out = 0;
    if (!item || item->kind == TR_CK_KIND_NULL)
        return 0;
    if (item->kind != TR_CK_KIND_OBJECT)
        return -1;
    f = ck_obj_field(item, name);
    if (!f || f->kind == TR_CK_KIND_NULL)
        return 0;
    if (f->kind != TR_CK_KIND_I32)
        return -1;
    *out = f->u.i32;
    return 0;
}

static int item_bool(tr_ck_value_t *item, const char *name, int *out)
{
    tr_ck_value_t *f;
    if (!out)
        return -1;
    *out = 0;
    if (!item || item->kind == TR_CK_KIND_NULL)
        return 0;
    if (item->kind != TR_CK_KIND_OBJECT)
        return -1;
    f = ck_obj_field(item, name);
    if (!f || f->kind == TR_CK_KIND_NULL)
        return 0;
    if (f->kind != TR_CK_KIND_BOOL)
        return -1;
    *out = f->b ? 1 : 0;
    return 0;
}

static int item_is_air(tr_ck_value_t *item)
{
    int32_t type = 0;
    int32_t stack = 0;
    /* Item.IsAir Item.cs:875. */
    if (item_i32(item, "type", &type) != 0)
        return 1;
    if (type <= 0)
        return 1;
    if (item_i32(item, "stack", &stack) != 0)
        return 1;
    return stack <= 0 ? 1 : 0;
}

static int slot_unlocked(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t slot)
{
    /* Player.IsItemSlotUnlockedAndUsable Player.cs:10252. */
    if (slot == 8 || slot == 18) {
        if (sim->world.game_menu)
            return p->extra_accessory ? 1 : 0;
        if (!expert_mode(sim))
            return 0;
        return p->extra_accessory ? 1 : 0;
    }
    if (slot == 9 || slot == 19) {
        if (sim->world.game_menu)
            return 1;
        return master_mode(sim);
    }
    return 1;
}

static int intern_set_bonus(tr_tick_sim_t *sim, tr_tick_player_t *p, const char *s)
{
    size_t n;
    if (!s)
        s = "";
    n = strlen(s);
    if (n > 2147483647u)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "setBonus too long Player.cs:13266");
    if (tr_tick_sim_intern(sim, s, (int32_t)n, &p->set_bonus) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "setBonus intern Player.cs:13266");
    return TR_TICK_OK;
}

static int extra_jump_enable(tr_tick_sim_t *sim, int32_t slot, int32_t idx,
                             int set_available)
{
    tr_ck_value_t *player;
    tr_ck_value_t *arr;
    tr_ck_value_t *st;
    tr_ck_value_t *en;
    tr_ck_value_t *av;

    /* ExtraJumpState.Enable ExtraJumpState.cs:54. accFlipper also sets
     * Available Player.cs:1856. */
    player = player_object(sim, slot);
    if (!player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "player object missing extraJumps Player.cs:1897");
    arr = ck_obj_field(player, "extraJumps");
    if (!arr || arr->kind != TR_CK_KIND_ARRAY || !arr->u.seq.items)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "extraJumps missing Player.cs:1897");
    if (idx < 0 || idx >= arr->n)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "extraJumps index %d Player.cs:1897", (int)idx);
    st = &arr->u.seq.items[idx];
    if (st->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "extraJumps[%d] not object Player.cs:1897", (int)idx);
    en = ck_obj_field(st, "_enabled");
    if (!en || en->kind != TR_CK_KIND_BOOL)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "extraJumps[%d]._enabled Player.cs:1897", (int)idx);
    en->b = 1u;
    if (idx < (int32_t)(sizeof(sim->players[slot].extra_jumps)
                        / sizeof(sim->players[slot].extra_jumps[0])))
        sim->players[slot].extra_jumps[idx].enabled = 1;
    if (set_available) {
        av = ck_obj_field(st, "_available");
        if (!av || av->kind != TR_CK_KIND_BOOL)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "extraJumps[%d]._available Player.cs:1861",
                                    (int)idx);
        av->b = 1u;
        if (idx < (int32_t)(sizeof(sim->players[slot].extra_jumps)
                            / sizeof(sim->players[slot].extra_jumps[0])))
            sim->players[slot].extra_jumps[idx].available = 1;
    }
    return TR_TICK_OK;
}

static int info_acc_writes(int32_t type)
{
    /* RefreshInfoAccsFromItemType Player.cs:10382. */
    switch (type) {
    case 15:
    case 16:
    case 17:
    case 18:
    case 393:
    case 395:
    case 707:
    case 708:
    case 709:
    case 3036:
    case 3037:
    case 3084:
    case 3095:
    case 3096:
    case 3099:
    case 3102:
    case 3118:
    case 3119:
    case 3120:
    case 3121:
    case 3122:
    case 3123:
    case 3124:
    case 5358:
    case 5359:
    case 5360:
    case 5361:
        return 1;
    default:
        return 0;
    }
}

static int mech_acc_writes(int32_t type)
{
    /* RefreshMechanicalAccsFromItemType Player.cs:10433. */
    switch (type) {
    case 486:
    case 2216:
    case 2799:
    case 3061:
    case 3611:
    case 3619:
    case 3624:
    case 4346:
    case 4767:
    case 5095:
    case 5126:
    case 5309:
    case 5323:
        return 1;
    default:
        return 0;
    }
}

static int refresh_accs(tr_tick_sim_t *sim, int32_t type, const char *site)
{
    if (info_acc_writes(type) || mech_acc_writes(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED %s type %d", site, (int)type);
    return TR_TICK_OK;
}

static int grant_prefix_benefits(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t prefix)
{
    /* Player.GrantPrefixBenefits Player.cs:11551. PrefixID 62-80. */
    if (prefix == 0)
        return TR_TICK_OK;
    if (prefix == 62) {
        /* statDefense++: DefenseStat empty layout. Player.cs:11553. */
        return TR_TICK_OK;
    }
    if (prefix == 63) {
        /* statDefense += 2. Player.cs:11556. */
        return TR_TICK_OK;
    }
    if (prefix == 64) {
        /* statDefense += 3. Player.cs:11559. */
        return TR_TICK_OK;
    }
    if (prefix == 65) {
        /* statDefense += 4. Player.cs:11562. */
        return TR_TICK_OK;
    }
    if (prefix == 66) {
        p->stat_mana_max2 += 20;
        return TR_TICK_OK;
    }
    if (prefix == 67) {
        /* allCrit += 2: GetCritChance Generic, damageData skipped. */
        return TR_TICK_OK;
    }
    if (prefix == 68) {
        /* allCrit += 4. Player.cs:11577. */
        return TR_TICK_OK;
    }
    if (prefix == 69) {
        /* allDamage += 0.01f: GetDamage Generic, damageData skipped. */
        return TR_TICK_OK;
    }
    if (prefix == 70) {
        /* allDamage += 0.02f. Player.cs:11596. */
        return TR_TICK_OK;
    }
    if (prefix == 71) {
        /* allDamage += 0.03f. Player.cs:11606. */
        return TR_TICK_OK;
    }
    if (prefix == 72) {
        /* allDamage += 0.04f. Player.cs:11616. */
        return TR_TICK_OK;
    }
    if (prefix == 73) {
        p->move_speed += 0.01f;
        return TR_TICK_OK;
    }
    if (prefix == 74) {
        p->move_speed += 0.02f;
        return TR_TICK_OK;
    }
    if (prefix == 75) {
        p->move_speed += 0.03f;
        return TR_TICK_OK;
    }
    if (prefix == 76) {
        p->move_speed += 0.04f;
        return TR_TICK_OK;
    }
    if (prefix == 77) {
        /* meleeSpeed += 0.01f: GetAttackSpeed Melee, damageData skipped. */
        return TR_TICK_OK;
    }
    if (prefix == 78) {
        /* meleeSpeed += 0.02f. Player.cs:11641. */
        return TR_TICK_OK;
    }
    if (prefix == 79) {
        /* meleeSpeed += 0.03f. Player.cs:11644. */
        return TR_TICK_OK;
    }
    if (prefix == 80) {
        /* meleeSpeed += 0.04f. Player.cs:11647. */
        return TR_TICK_OK;
    }
    /* PrefixLoader.ApplyAccessoryEffects: no ModPrefix. Player.cs:11650. */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED GrantPrefixBenefits prefix %d Player.cs:11551",
                            (int)prefix);
}

static int grant_armor_benefits(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                tr_ck_value_t *item)
{
    int32_t type = 0;
    int32_t defense = 0;
    int32_t life_regen = 0;
    int32_t shield = 0;
    int rc;

    /* Player.GrantArmorBenefits Player.cs:10659. */
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor type Player.cs:10661");
    rc = refresh_accs(sim, type, "GrantArmorBenefits Player.cs:10662");
    if (rc != TR_TICK_OK)
        return rc;
    if (type == 3017 || type == 3993) {
        p->flower_boots = 1;
        if (p->who_am_i == sim->world.my_player) {
            /* DoBootsEffect Player.cs:11680. Standing still is a no-op. */
            if ((p->misc_counter % 2) == 0 && p->velocity.y == 0.0f
                && p->grappling[0] == -1 && p->velocity.x != 0.0f)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED DoBootsEffect_PlaceFlowersOnTile Player.cs:11700");
        }
    }
    if (type == 5001) {
        p->move_speed += 0.25f;
        p->moon_lord_legs = 1;
    }
    if (item_i32(item, "defense", &defense) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor defense Player.cs:10675");
    if (item_i32(item, "lifeRegen", &life_regen) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor lifeRegen Player.cs:10676");
    /* statDefense += defense: DefenseStat unbound. */
    p->life_regen += life_regen;
    if (item_i32(item, "shieldSlot", &shield) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor shieldSlot Player.cs:10677");
    if (shield > 0)
        p->has_raisable_shield = 1;
    if (type == 4404)
        p->can_float_in_water = 1;
    switch (type) {
    case 49:
    case 53:
    case 54:
    case 76:
    case 77:
    case 80:
    case 81:
    case 89:
    case 90:
    case 156:
    case 158:
    case 187:
    case 193:
    case 211:
    case 212:
    case 216:
    case 285:
    case 536:
    case 2214:
    case 2215:
    case 2217:
    case 3017:
    case 3993:
    case 4056:
    case 4404:
    case 5001:
        return TR_TICK_OK;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GrantArmorBenefits type %d Player.cs:10680",
                                (int)type);
    }
}

static int can_grant_benefits(int32_t slot, tr_ck_value_t *item)
{
    int32_t head = 0;
    int32_t body = 0;
    int32_t legs = 0;
    int acc = 0;

    /* Player.UpdateEquips_CanItemGrantBenefits Player.cs:10478. */
    switch (slot) {
    case 0:
        if (item_i32(item, "headSlot", &head) != 0)
            return 0;
        return head > -1;
    case 1:
        if (item_i32(item, "bodySlot", &body) != 0)
            return 0;
        return body > -1;
    case 2:
        if (item_i32(item, "legSlot", &legs) != 0)
            return 0;
        return legs > -1;
    case 3:
    case 4:
    case 5:
    case 6:
    case 7:
    case 8:
    case 9:
        if (item_bool(item, "accessory", &acc) != 0)
            return 0;
        return acc;
    default:
        return 1;
    }
}

static int cancel_boot_visuals(tr_tick_player_t *p)
{
    /* Player.CancelAllBootRunVisualEffects Player.cs:30278. */
    p->sail_dash = 0;
    p->cold_dash = 0;
    p->desert_dash = 0;
    p->fairy_boots = 0;
    p->hellfire_treads = 0;
    return TR_TICK_OK;
}

static int update_boot_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type)
{
    /* Player.UpdateBootVisualEffects Player.cs:30317. Default is a no-op. */
    switch (type) {
    case 54:
        return cancel_boot_visuals(p);
    case 128:
    case 405:
    case 898:
    case 1579:
    case 1862:
    case 3200:
    case 3990:
    case 3993:
    case 4055:
    case 4874:
    case 5000:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateBootVisualEffects type %d Player.cs:30317",
                                (int)type);
    default:
        return TR_TICK_OK;
    }
}

static int update_fishing_bobber(tr_tick_player_t *p, int32_t type)
{
    /* Player.UpdateFishingBobber Player.cs:30287-30315. */
    switch (type) {
    case 5139:
        p->override_fishing_bobber = 986;
        break;
    case 5140:
        p->override_fishing_bobber = 987;
        break;
    case 5141:
        p->override_fishing_bobber = 988;
        break;
    case 5142:
        p->override_fishing_bobber = 989;
        break;
    case 5143:
        p->override_fishing_bobber = 990;
        break;
    case 5144:
        p->override_fishing_bobber = 991;
        break;
    case 5145:
        p->override_fishing_bobber = 992;
        break;
    case 5146:
        p->override_fishing_bobber = 993;
        break;
    default:
        break;
    }
    return TR_TICK_OK;
}

static int apply_equip_functional(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  int32_t slot, tr_ck_value_t *item, int hide)
{
    int32_t type = 0;
    int expert_only = 0;
    int master_only = 0;
    int32_t wing = 0;
    int32_t string_color = 0;
    int rc;

    /* Player.ApplyEquipFunctional Player.cs:11878. */
    if (item_bool(item, "expertOnly", &expert_only) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "expertOnly Player.cs:11883");
    if (item_bool(item, "masterOnly", &master_only) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "masterOnly Player.cs:11883");
    if ((expert_only && !expert_mode(sim)) || (master_only && !master_mode(sim)))
        return TR_TICK_OK;
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyEquipFunctional type Player.cs:11886");
    if (type == 3810 || type == 3809 || type == 3812 || type == 3811)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dd2Accessory Player.cs:11886");
    if (!hide) {
        rc = update_boot_visuals(sim, p, type);
        if (rc != TR_TICK_OK)
            return rc;
        rc = update_fishing_bobber(p, type);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 5139 || type == 5144 || type == 5142 || type == 5141
        || type == 5146 || type == 5140 || type == 5145 || type == 5143)
        p->acc_fishing_bobber = 1;
    /* ApplyEquipFunctional switch Player.cs:11894. */
    switch (type) {
    case 4056:
        p->chisel_speed = 1;
        break;
    default:
        break;
    }
    switch (type) {
    case 0:
    case 49:
    case 53:
    case 54:
    case 156:
    case 158:
    case 187:
    case 193:
    case 211:
    case 212:
    case 216:
    case 285:
    case 536:
    case 977:
    case 984:
    case 2214:
    case 2215:
    case 2217:
    case 3017:
    case 3097:
    case 4056:
    case 4404:
    case 5139:
    case 5140:
    case 5141:
    case 5142:
    case 5143:
    case 5144:
    case 5145:
    case 5146:
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyEquipFunctional type %d Player.cs:11894",
                                (int)type);
    }
    if (item_i32(item, "stringColor", &string_color) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "stringColor Player.cs:12084");
    if (string_color > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED yoyoString Player.cs:12085");
    if (type == 53) {
        rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 54)
        p->acc_run_speed = 6.0f;
    if (type == 156)
        p->no_knockback = 1;
    if (type == 158) {
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 187) {
        rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 211) {
        p->auto_reuse_glove = 1;
        /* meleeSpeed += 0.12f: GetAttackSpeed Melee, damageData skipped. */
    }
    if (type == 285)
        p->move_speed += 0.05f;
    if (type == 212)
        p->move_speed += 0.1f;
    if (type == 193)
        p->fire_walk = 1;
    if (type == 2214)
        p->equipped_any_tile_speed_acc = 1;
    if (type == 2215)
        p->equipped_any_tile_range_acc = 1;
    if (type == 2217)
        p->equipped_any_wall_speed_acc = 1;
    if (type == 536) {
        p->kb_glove = 1;
        p->melee_scale_glove = 1;
    }
    /* Tabi / Shield of Cthulhu / Master Ninja Gear. dash.c owns dashType. */
    tr_player_apply_dash_item(p, type);
    if (item_i32(item, "wingSlot", &wing) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "wingSlot Player.cs:12859");
    if (wing > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED wings Player.cs:12859");
    /* ItemLoader.UpdateAccessory: no ModItem. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (type == 5104 || type == 5105)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyWilsonBeard Player.cs:12873");
    if (type == 576)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED music box Main.rand Player.cs:12876");
    /* ApplyMusicBox: music-box type ranges only. */
    if ((type >= 562 && type <= 574) || (type >= 1596 && type <= 1609)
        || type == 1610 || type == 1963 || type == 1964 || type == 1965
        || type == 2742 || type == 3044)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyMusicBox type %d Player.cs:13067",
                                (int)type);
    return TR_TICK_OK;
}

static int apply_equip_vanity(tr_tick_sim_t *sim, tr_ck_value_t *item)
{
    int32_t type = 0;
    int32_t wing = 0;

    /* Player.ApplyEquipVanity Player.cs:11793. */
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyEquipVanity type Player.cs:11795");
    if (item_i32(item, "wingSlot", &wing) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyEquipVanity wingSlot Player.cs:11796");
    if (wing > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED vanity wings Player.cs:11796");
    if (type != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyEquipVanity type %d Player.cs:11799",
                                (int)type);
    return TR_TICK_OK;
}

static int apply_armor_sound_dust(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  tr_ck_value_t *player, int32_t slot)
{
    tr_ck_value_t *a0;
    tr_ck_value_t *a1;
    tr_ck_value_t *a2;
    tr_ck_value_t *a10;
    tr_ck_value_t *a11;
    tr_ck_value_t *a12;
    int32_t num = 0;
    int32_t num2 = 0;
    int32_t num3 = 0;
    int32_t v = 0;

    /* Player.ApplyArmorSoundAndDustChanges Player.cs:31379. */
    a0 = item_at(player, "armor", 0);
    a1 = item_at(player, "armor", 1);
    a2 = item_at(player, "armor", 2);
    a10 = item_at(player, "armor", 10);
    a11 = item_at(player, "armor", 11);
    a12 = item_at(player, "armor", 12);
    if (item_i32(a0, "headSlot", &num) != 0
        || item_i32(a1, "bodySlot", &num2) != 0
        || item_i32(a2, "legSlot", &num3) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyArmorSoundAndDustChanges slots Player.cs:31381");
    if (item_i32(a10, "headSlot", &v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor[10].headSlot Player.cs:31384");
    if (v >= 0)
        num = v;
    if (item_i32(a11, "bodySlot", &v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor[11].bodySlot Player.cs:31387");
    if (v >= 0)
        num2 = v;
    if (item_i32(a12, "legSlot", &v) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor[12].legSlot Player.cs:31390");
    if (v >= 0)
        num3 = v;
    if ((p->were_wolf || p->force_werewolf) && !p->hide_wolf)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED wereWolf armor visuals Player.cs:31393");
    if ((num == 75 || num == 7) && num2 == 7 && num3 == 7)
        p->bone_armor = 1;
    if (num2 == 27 && num == 46 && num3 == 26)
        p->frost_armor = 1;
    (void)slot;
    return TR_TICK_OK;
}

static int find_buff_index(const tr_tick_player_t *p, int32_t type)
{
    int32_t i;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] == type)
            return (int)i;
    }
    return -1;
}

static int set_unimp(tr_tick_sim_t *sim, int cond, const char *msg)
{
    if (!cond)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "%s", msg);
}

int tr_tick_player_update_equips(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_ck_value_t *player;
    tr_ck_value_t *item;
    int32_t type = 0;
    int32_t prefix = 0;
    int expert_only = 0;
    int acc = 0;
    int flag = 0;
    int hide;
    int32_t k;
    int32_t m;
    int32_t num;
    int rc;

    /* Player.UpdateEquips Player.cs:10500. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    player = player_object(sim, slot);
    if (!player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "player object missing UpdateEquips Player.cs:10500");

    item = item_at(player, "inventory", p->selected_item);
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "HeldItem type Player.cs:10502");
    if (type == 277)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED trident Player.cs:10502");

    flag = 0;
    for (k = 0; k < 58; k++) {
        item = item_at(player, "inventory", k);
        if (item_i32(item, "type", &type) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "inventory[%d].type Player.cs:10507", (int)k);
        /* ItemLoader.UpdateInventory: no ModItem. */
        rc = refresh_accs(sim, type, "UpdateEquips inventory Player.cs:10511");
        if (rc != TR_TICK_OK)
            return rc;
        if (type == 4743)
            p->has_football = 1;
        if (type == 4131)
            flag = 1;
    }
    item = item_at(player, "inventory", 58);
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "inventory[58].type Player.cs:10520");
    if (type == 4743)
        p->has_football = 1;

    for (k = 0; k < 10; k++) {
        item = item_at(player, "armor", k);
        if (item_is_air(item))
            continue;
        if (!slot_unlocked(sim, p, k))
            continue;
        if (item_bool(item, "expertOnly", &expert_only) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[%d].expertOnly Player.cs:10525", (int)k);
        if (expert_only && !expert_mode(sim))
            continue;
        if (!can_grant_benefits(k, item))
            continue;
        if (item_bool(item, "accessory", &acc) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[%d].accessory Player.cs:10526", (int)k);
        if (acc) {
            if (item_i32(item, "prefix", &prefix) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "armor[%d].prefix Player.cs:10527", (int)k);
            rc = grant_prefix_benefits(sim, p, prefix);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = grant_armor_benefits(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (flag) {
        tr_ck_value_t *bank4;
        int32_t l;
        int32_t type2 = 0;

        /* Player.UpdateEquips void vault Player.cs:10533. */
        bank4 = ck_obj_field(player, "bank4");
        if (!bank4 || bank4->kind != TR_CK_KIND_OBJECT)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "bank4 missing WorksInVoidBag Player.cs:10533");
        for (l = 0; l < 40; l++) {
            item = item_at(bank4, "item", l);
            if (item_i32(item, "type", &type2) != 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "bank4.item[%d].type Player.cs:10535",
                                        (int)l);
            if (!tr_item_sets_works_in_void_bag(type2))
                continue;
            rc = refresh_accs(sim, type2, "WorksInVoidBag Player.cs:10536");
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    p->equipped_any_wall_speed_acc = 0;
    p->equipped_any_tile_speed_acc = 0;
    p->equipped_any_tile_range_acc = 0;
    if (p->who_am_i == sim->world.my_player)
        sim->world.music_box_not_modified_by_volume = -1;

    for (m = 3; m < 10; m++) {
        if (!slot_unlocked(sim, p, m))
            continue;
        item = item_at(player, "armor", m);
        hide = 0;
        if (m >= 0 && m < 10)
            hide = p->hide_visible_accessory[m] ? 1 : 0;
        rc = apply_equip_functional(sim, p, slot, item, hide);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* PlayerLoader.UpdateEquips: no ModPlayer. */
    /* kbGlove GetKnockback(Melee) *= 2f: damageData skipped. Player.cs:10559. */
    if (p->acc_fishing_bobber)
        p->fishing_skill += 10;
    if (p->sky_stone_effects) {
        p->life_regen += 2;
        /* statDefense += 4: DefenseStat unbound. Player.cs:10567. */
        /* meleeSpeed += 0.1f / allDamage / allCrit: damageData skipped. */
        p->pick_speed -= 0.15f;
        /* minionKB += 0.5f: GetKnockback Summon, damageData skipped. */
    }
    if (p->dd2_accessory)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dd2Accessory Player.cs:10586");

    for (num = 13; num < 20; num++) {
        if (!slot_unlocked(sim, p, num))
            continue;
        item = item_at(player, "armor", num);
        rc = apply_equip_vanity(sim, item);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (p->wet && p->can_float_in_water && !p->control_down) {
        /* ShouldFloatInWater Player.cs:2700. */
        if (p->mount.active) {
            if (p->mount.type == 37) {
                rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* SceneMetrics.HasClock is a skipped auto-property and restores at 0. */
    {
        int32_t create_tile = 0;

        item = item_at(player, "inventory", p->selected_item);
        if (item_i32(item, "createTile", &create_tile) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "HeldItem createTile Player.cs:10614");
        if (p->equipped_any_tile_speed_acc && create_tile != 4)
            p->tile_speed += 0.5f;
    }
    if (p->chisel_speed)
        p->pick_speed -= 0.25f;
    if (p->equipped_any_wall_speed_acc)
        p->wall_speed += 0.5f;
    if (p->equipped_any_tile_range_acc && p->who_am_i == sim->world.my_player) {
        sim->world.player_tile_range_x += 3;
        sim->world.player_tile_range_y += 2;
    }
    if (!p->acc_third_eye)
        p->acc_third_eye_counter = 0;
    /* RefreshInfoAccsFromTeamPlayers: netMode != 1 returns. Player.cs:10317. */
    if (p->who_am_i == sim->world.my_player && p->has_luck_lucky_horseshoe)
        p->equipment_based_luck_bonus += 0.05f;
    if (p->who_am_i == sim->world.my_player && p->has_luck_lucky_coin)
        p->equipment_based_luck_bonus += 0.05f;
    if (!p->acc_dream_catcher && p->dps_started)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED dpsStarted DateTime Player.cs:10638");
    item = item_at(player, "inventory", p->selected_item);
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "HeldItem type Player.cs:10643");
    if (type == 4760 && p->owned_projectile_counts[866] < 1)
        p->has_raisable_shield = 1;

    {
        int32_t t0 = 0;
        int32_t t10 = 0;
        item = item_at(player, "armor", 0);
        if (item_i32(item, "type", &t0) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[0].type Player.cs:10648");
        item = item_at(player, "armor", 10);
        if (item_i32(item, "type", &t10) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[10].type Player.cs:10648");
        if (t0 == 5101 || t10 == 5101)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED DoEyebrellaRainEffect Player.cs:10649");
    }

    if (p->last_equipment_based_luck_bonus != p->equipment_based_luck_bonus) {
        p->last_equipment_based_luck_bonus = p->equipment_based_luck_bonus;
        p->luck_needs_sync = 1;
    }
    return TR_TICK_OK;
}

int tr_tick_player_update_armor_sets(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    tr_ck_value_t *player;
    int rc;

    /* Player.UpdateArmorSets Player.cs:13264. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    player = player_object(sim, slot);
    if (!player)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "player object missing UpdateArmorSets Player.cs:13264");

    rc = intern_set_bonus(sim, p, "");
    if (rc != TR_TICK_OK)
        return rc;

    rc = set_unimp(sim, p->body == 67 && p->legs == 56 && p->head >= 103 && p->head <= 105,
                   "UNIMPLEMENTED UpdateArmorSets Shroomite Player.cs:13267");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim,
                   (p->head == 52 && p->body == 32 && p->legs == 31)
                       || (p->head == 53 && p->body == 33 && p->legs == 32)
                       || (p->head == 54 && p->body == 34 && p->legs == 33)
                       || (p->head == 55 && p->body == 35 && p->legs == 34)
                       || (p->head == 71 && p->body == 47 && p->legs == 43)
                       || (p->head == 166 && p->body == 173 && p->legs == 108)
                       || (p->head == 167 && p->body == 174 && p->legs == 109),
                   "UNIMPLEMENTED UpdateArmorSets Wood Player.cs:13272");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 278 && p->body == 246 && p->legs == 234,
                   "UNIMPLEMENTED UpdateArmorSets AshWood Player.cs:13277");
    if (rc != TR_TICK_OK)
        return rc;

    if ((p->head == 1 && p->body == 1 && p->legs == 1)
        || ((p->head == 72 || p->head == 2) && p->body == 2 && p->legs == 2)
        || (p->head == 47 && p->body == 28 && p->legs == 27)) {
        /* ArmorSetBonus.MetalTier1. en-US text is "2 defense". */
        rc = intern_set_bonus(sim, p, "2 defense");
        if (rc != TR_TICK_OK)
            return rc;
        /* statDefense += 2: DefenseStat unbound. */
    }

    rc = set_unimp(sim,
                   (p->head == 3 && p->body == 3 && p->legs == 3)
                       || ((p->head == 73 || p->head == 4) && p->body == 4 && p->legs == 4)
                       || (p->head == 48 && p->body == 29 && p->legs == 28)
                       || (p->head == 49 && p->body == 30 && p->legs == 29),
                   "UNIMPLEMENTED UpdateArmorSets MetalTier2 Player.cs:13287");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 50 && p->body == 31 && p->legs == 30,
                   "UNIMPLEMENTED UpdateArmorSets Platinum Player.cs:13292");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 112 && p->body == 75 && p->legs == 64,
                   "UNIMPLEMENTED UpdateArmorSets Pumpkin Player.cs:13297");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 180 && p->body == 182 && p->legs == 122,
                   "UNIMPLEMENTED UpdateArmorSets Gladiator Player.cs:13308");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 22 && p->body == 14 && p->legs == 14,
                   "UNIMPLEMENTED UpdateArmorSets Ninja Player.cs:13313");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 188 && p->body == 189 && p->legs == 129,
                   "UNIMPLEMENTED UpdateArmorSets Fossil Player.cs:13318");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, (p->head == 75 || p->head == 7) && p->body == 7 && p->legs == 7,
                   "UNIMPLEMENTED UpdateArmorSets Bone Player.cs:13323");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 157 && p->body == 105 && p->legs == 98,
                   "UNIMPLEMENTED UpdateArmorSets BeetleDamage Player.cs:13328");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 157 && p->body == 106 && p->legs == 98,
                   "UNIMPLEMENTED UpdateArmorSets BeetleDefense Player.cs:13369");
    if (rc != TR_TICK_OK)
        return rc;

    if (!p->beetle_defense && !p->beetle_offense)
        p->beetle_counter = 0.0f;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED beetle orbs Main.rand Player.cs:13395");

    rc = set_unimp(sim, p->head == 14 && ((p->body >= 58 && p->body <= 63) || p->body == 167 || p->body == 213),
                   "UNIMPLEMENTED UpdateArmorSets Wizard Player.cs:13443");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 159 && ((p->body >= 58 && p->body <= 63) || p->body == 167 || p->body == 213),
                   "UNIMPLEMENTED UpdateArmorSets MagicHat Player.cs:13448");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, (p->head == 5 || p->head == 74) && (p->body == 5 || p->body == 48)
                           && (p->legs == 5 || p->legs == 44),
                   "UNIMPLEMENTED UpdateArmorSets ShadowScale Player.cs:13453");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 57 && p->body == 37 && p->legs == 35,
                   "UNIMPLEMENTED UpdateArmorSets Crimson Player.cs:13458");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 101 && p->body == 66 && p->legs == 55,
                   "UNIMPLEMENTED UpdateArmorSets SpectreHealing Player.cs:13463");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 156 && p->body == 66 && p->legs == 55,
                   "UNIMPLEMENTED UpdateArmorSets SpectreDamage Player.cs:13469");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 6 && p->body == 6 && p->legs == 6,
                   "UNIMPLEMENTED UpdateArmorSets Meteor Player.cs:13474");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 46 && p->body == 27 && p->legs == 26,
                   "UNIMPLEMENTED UpdateArmorSets Frost Player.cs:13479");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, (p->head == 76 || p->head == 8) && (p->body == 49 || p->body == 8)
                           && (p->legs == 45 || p->legs == 8),
                   "UNIMPLEMENTED UpdateArmorSets Jungle Player.cs:13486");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 9 && p->body == 9 && p->legs == 9,
                   "UNIMPLEMENTED UpdateArmorSets Molten Player.cs:13491");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, (p->head == 58 || p->head == 77) && (p->body == 38 || p->body == 50)
                           && (p->legs == 36 || p->legs == 46),
                   "UNIMPLEMENTED UpdateArmorSets Snow Player.cs:13497");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 11 && p->body == 20 && p->legs == 19,
                   "UNIMPLEMENTED UpdateArmorSets Mining Player.cs:13503");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 216 && p->body == 20 && p->legs == 19,
                   "UNIMPLEMENTED UpdateArmorSets Mining alt Player.cs:13508");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 78 && p->body == 51 && p->legs == 47,
                   "UNIMPLEMENTED UpdateArmorSets ChlorophyteMelee Player.cs:13513");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, (p->head == 80 || p->head == 79) && p->body == 51 && p->legs == 47,
                   "UNIMPLEMENTED UpdateArmorSets Chlorophyte Player.cs:13518");
    if (rc != TR_TICK_OK)
        return rc;
    if (p->crystal_leaf)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED crystalLeaf DelBuff Player.cs:13522");
    rc = set_unimp(sim, p->head == 161 && p->body == 169 && p->legs == 104,
                   "UNIMPLEMENTED UpdateArmorSets Angler Player.cs:13529");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 70 && p->body == 46 && p->legs == 42,
                   "UNIMPLEMENTED UpdateArmorSets Cactus Player.cs:13534");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 99 && p->body == 65 && p->legs == 54,
                   "UNIMPLEMENTED UpdateArmorSets Turtle Player.cs:13539");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 17 && p->legs == 16 && (p->head == 29 || p->head == 30 || p->head == 31),
                   "UNIMPLEMENTED UpdateArmorSets Cobalt Player.cs:13546");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 18 && p->legs == 17 && (p->head == 32 || p->head == 33 || p->head == 34),
                   "UNIMPLEMENTED UpdateArmorSets Mythril Player.cs:13561");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 19 && p->legs == 18 && (p->head == 35 || p->head == 36 || p->head == 37),
                   "UNIMPLEMENTED UpdateArmorSets Adamantite Player.cs:13576");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 54 && p->legs == 49 && (p->head == 83 || p->head == 84 || p->head == 85),
                   "UNIMPLEMENTED UpdateArmorSets Palladium Player.cs:13592");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 55 && p->legs == 50 && (p->head == 86 || p->head == 87 || p->head == 88),
                   "UNIMPLEMENTED UpdateArmorSets Orichalcum Player.cs:13597");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->body == 56 && p->legs == 51 && (p->head == 91 || p->head == 89 || p->head == 90),
                   "UNIMPLEMENTED UpdateArmorSets Titanium Player.cs:13602");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim,
                   (p->body == 24 || p->body == 229) && (p->legs == 23 || p->legs == 212)
                       && (p->head == 42 || p->head == 41 || p->head == 43 || p->head == 254
                           || p->head == 257 || p->head == 256 || p->head == 255 || p->head == 258),
                   "UNIMPLEMENTED UpdateArmorSets Hallowed Player.cs:13621");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 261 && p->body == 230 && p->legs == 213,
                   "UNIMPLEMENTED UpdateArmorSets CrystalNinja Player.cs:13633");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 82 && p->body == 53 && p->legs == 48,
                   "UNIMPLEMENTED UpdateArmorSets Tiki Player.cs:13649");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 134 && p->body == 95 && p->legs == 79,
                   "UNIMPLEMENTED UpdateArmorSets Spooky Player.cs:13655");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 160 && p->body == 168 && p->legs == 103,
                   "UNIMPLEMENTED UpdateArmorSets Bee Player.cs:13660");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 162 && p->body == 170 && p->legs == 105,
                   "UNIMPLEMENTED UpdateArmorSets Spider Player.cs:13667");
    if (rc != TR_TICK_OK)
        return rc;

    if (p->head == 171 && p->body == 177 && p->legs == 112)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateArmorSets Solar Player.cs:13672");
    p->solar_counter = 0;

    if (p->head == 169 && p->body == 175 && p->legs == 110)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateArmorSets Vortex Player.cs:13731");
    p->vortex_stealth_active = 0;

    rc = set_unimp(sim, p->head == 170 && p->body == 176 && p->legs == 111,
                   "UNIMPLEMENTED UpdateArmorSets Nebula Player.cs:13739");
    if (rc != TR_TICK_OK)
        return rc;

    if (p->head == 189 && p->body == 190 && p->legs == 130)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateArmorSets Stardust Player.cs:13747");
    if (find_buff_index(p, 187) != -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Stardust DelBuff 187 Player.cs:13762");

    rc = set_unimp(sim, p->head == 200 && p->body == 198 && p->legs == 142,
                   "UNIMPLEMENTED UpdateArmorSets Forbidden Player.cs:13766");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 204 && p->body == 201 && p->legs == 145,
                   "UNIMPLEMENTED UpdateArmorSets SquireTier2 Player.cs:13773");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 203 && p->body == 200 && p->legs == 144,
                   "UNIMPLEMENTED UpdateArmorSets ApprenticeTier2 Player.cs:13779");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 205 && p->body == 202 && (p->legs == 147 || p->legs == 146),
                   "UNIMPLEMENTED UpdateArmorSets HuntressTier2 Player.cs:13785");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 206 && p->body == 203 && p->legs == 148,
                   "UNIMPLEMENTED UpdateArmorSets MonkTier2 Player.cs:13791");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 210 && p->body == 204 && p->legs == 152,
                   "UNIMPLEMENTED UpdateArmorSets SquireTier3 Player.cs:13797");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 211 && p->body == 205 && p->legs == 153,
                   "UNIMPLEMENTED UpdateArmorSets ApprenticeTier3 Player.cs:13804");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 212 && p->body == 206 && (p->legs == 154 || p->legs == 155),
                   "UNIMPLEMENTED UpdateArmorSets HuntressTier3 Player.cs:13811");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 213 && p->body == 207 && p->legs == 156,
                   "UNIMPLEMENTED UpdateArmorSets MonkTier3 Player.cs:13818");
    if (rc != TR_TICK_OK)
        return rc;
    rc = set_unimp(sim, p->head == 185 && p->body == 187 && p->legs == 127,
                   "UNIMPLEMENTED UpdateArmorSets ObsidianOutlaw Player.cs:13825");
    if (rc != TR_TICK_OK)
        return rc;

    rc = apply_armor_sound_dust(sim, p, player, slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* ItemLoader.UpdateArmorSet: no ModItem. */
    return TR_TICK_OK;
}
