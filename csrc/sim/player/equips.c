/* Player.UpdateEquips and Player.UpdateArmorSets. Named type-B phases.
 * Oracle: Player.cs. Dedicated-server netMode 0.
 *
 * Player.armor[] is an Item[] and stays unbound in the typed sim; this
 * body reads the retained checkpoint objects. DefenseStat (schema-empty)
 * lives in sim->player_defense (defense.c). extraJumps is a value array
 * and is written back on the checkpoint tree. Player.damageData is
 * skipped as tmodloader_hook: GetAttackSpeed lives in
 * sim->player_attack_speed / player_crit_bonus (attack_speed.c); GetDamage /
 * GetKnockback / GetArmorPenetration writes go to attack_speed.c. Item
 * references (starCloakItem, equippedWings)
 * stay unbound entity references.
 */

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/light.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/player/player.h"
#include "terraria/npc/combat.h"
#include "terraria/tables/tile_sets.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_EXTRA_JUMP_FLIPPER = 0,
    TR_EXTRA_JUMP_BASILISK = 1,
    TR_EXTRA_JUMP_GOAT = 2,
    TR_EXTRA_JUMP_SANTANK = 3,
    TR_EXTRA_JUMP_UNICORN = 4,
    TR_EXTRA_JUMP_SANDSTORM = 5,
    TR_EXTRA_JUMP_BLIZZARD = 6,
    TR_EXTRA_JUMP_FART = 7,
    TR_EXTRA_JUMP_TSUNAMI = 8,
    TR_EXTRA_JUMP_CLOUD = 9,
    TR_DATETIME_KIND_LOCAL = 2,
    TR_WING_STATS_COUNT = 47
};

static const int64_t k_calendar_ticks = 639232992000000000LL;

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
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_value_t *player_object(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim || !sim->ck || !sim->ck->players.objects)
        return NULL;
    if (slot < 0 || slot >= sim->ck->players.count)
        return NULL;
    return &sim->ck->players.objects[slot];
}

void tr_player_set_item_ref(tr_tick_sim_t *sim, const tr_tick_player_t *p, const char *name,
                            const tr_ck_value_t *item)
{
    /* Player Item reference fields (honeyCombItem, starCloakItem,
     * equippedWings): C# points them at the armor[] Item itself, so the
     * checkpoint field aliases that slot's object; NULL clears it. */
    tr_ck_value_t *player = player_object(sim, p->who_am_i);
    tr_ck_value_t *f = player ? ck_obj_field(player, name) : NULL;
    if (!f)
        return;
    if (item)
        *f = *item;
    else
        memset(f, 0, sizeof(*f));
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

static void ck_set_i32(tr_ck_value_t *item, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(item, name);
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static tr_ck_value_t *armor_at(const tr_tick_player_t *p, tr_ck_value_t *player, int32_t k)
{
    /* Player.armor[k]. The typed armor columns (tick_sim_layout armor_*) are
     * the live state; the checkpoint item object is refreshed from them
     * first, so reads of it and item references copied from it are not
     * stale. Untyped fields (prefix, defense, accessory, ...) come from the
     * object as stored. */
    tr_ck_value_t *item = item_at(player, "armor", k);
    if (!item || item->kind != TR_CK_KIND_OBJECT || k < 0 || k >= 20)
        return item;
    ck_set_i32(item, "type", p->armor_type[k]);
    ck_set_i32(item, "stack", p->armor_stack[k]);
    ck_set_i32(item, "dye", p->armor_dye[k]);
    ck_set_i32(item, "headSlot", p->armor_head_slot[k]);
    ck_set_i32(item, "bodySlot", p->armor_body_slot[k]);
    ck_set_i32(item, "legSlot", p->armor_leg_slot[k]);
    ck_set_i32(item, "handOnSlot", p->armor_hand_on_slot[k]);
    ck_set_i32(item, "handOffSlot", p->armor_hand_off_slot[k]);
    ck_set_i32(item, "backSlot", p->armor_back_slot[k]);
    ck_set_i32(item, "frontSlot", p->armor_front_slot[k]);
    ck_set_i32(item, "shoeSlot", p->armor_shoe_slot[k]);
    ck_set_i32(item, "waistSlot", p->armor_waist_slot[k]);
    ck_set_i32(item, "shieldSlot", p->armor_shield_slot[k]);
    ck_set_i32(item, "neckSlot", p->armor_neck_slot[k]);
    ck_set_i32(item, "faceSlot", p->armor_face_slot[k]);
    ck_set_i32(item, "beardSlot", p->armor_beard_slot[k]);
    ck_set_i32(item, "balloonSlot", p->armor_balloon_slot[k]);
    ck_set_i32(item, "wingSlot", p->armor_wing_slot[k]);
    ck_set_i32(item, "stringColor", p->armor_string_color[k]);
    return item;
}

int tr_player_armor_load(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t k,
                         tr_tick_item_t *out)
{
    /* Player.armor[k] as a full Item: the checkpoint object refreshed from
     * the typed columns. */
    tr_ck_value_t *obj = armor_at(p, player_object(sim, p->who_am_i), k);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Player.armor[%d] missing", (int)k);
    return tr_tick_sim_load_item_object(sim, obj, out);
}

int tr_player_armor_store(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t k,
                          const tr_tick_item_t *it)
{
    /* Writes Player.armor[k]: the typed columns and the checkpoint object. */
    tr_ck_value_t *obj = item_at(player_object(sim, p->who_am_i), "armor", k);
    if (!obj || obj->kind != TR_CK_KIND_OBJECT || k < 0 || k >= 20)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Player.armor[%d] missing", (int)k);
    p->armor_type[k] = it->type;
    p->armor_stack[k] = it->stack;
    p->armor_dye[k] = it->dye;
    p->armor_head_slot[k] = it->head_slot;
    p->armor_body_slot[k] = it->body_slot;
    p->armor_leg_slot[k] = it->leg_slot;
    p->armor_hand_on_slot[k] = it->hand_on_slot;
    p->armor_hand_off_slot[k] = it->hand_off_slot;
    p->armor_back_slot[k] = it->back_slot;
    p->armor_front_slot[k] = it->front_slot;
    p->armor_shoe_slot[k] = it->shoe_slot;
    p->armor_waist_slot[k] = it->waist_slot;
    p->armor_shield_slot[k] = it->shield_slot;
    p->armor_neck_slot[k] = it->neck_slot;
    p->armor_face_slot[k] = it->face_slot;
    p->armor_beard_slot[k] = it->beard_slot;
    p->armor_balloon_slot[k] = it->balloon_slot;
    p->armor_wing_slot[k] = it->wing_slot;
    p->armor_string_color[k] = it->string_color;
    return tr_tick_sim_store_item_object(sim, it, obj);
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
    /* The pool is append-only; keep the index when the text is unchanged
     * so a per-tick reset does not exhaust it on long tapes. */
    if (p->set_bonus >= 0 && p->set_bonus < sim->str_n
        && sim->str_len[p->set_bonus] == (int32_t)n
        && (n == 0 || memcmp(sim->str_buf + sim->str_off[p->set_bonus], s, n) == 0))
        return TR_TICK_OK;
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

static void refresh_info_accs(tr_tick_player_t *p, int32_t acc_type)
{
    /* Player.RefreshInfoAccsFromItemType Player.cs:10382. */
    if ((acc_type == 15 || acc_type == 707) && p->acc_watch < 1)
        p->acc_watch = 1;
    if ((acc_type == 16 || acc_type == 708) && p->acc_watch < 2)
        p->acc_watch = 2;
    if ((acc_type == 17 || acc_type == 709) && p->acc_watch < 3)
        p->acc_watch = 3;
    if (acc_type == 393)
        p->acc_compass = 1;
    if (acc_type == 18)
        p->acc_depth_meter = 1;
    if (acc_type == 395 || acc_type == 3123 || acc_type == 3124 || acc_type == 5358
        || acc_type == 5359 || acc_type == 5360 || acc_type == 5361) {
        p->acc_watch = 3;
        p->acc_depth_meter = 1;
        p->acc_compass = 1;
    }
    if (acc_type == 3120 || acc_type == 3036 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_fish_finder = 1;
    if (acc_type == 3037 || acc_type == 3036 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_weather_radio = 1;
    if (acc_type == 3096 || acc_type == 3036 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_calendar = 1;
    if (acc_type == 3084 || acc_type == 3122 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_third_eye = 1;
    if (acc_type == 3095 || acc_type == 3122 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_jar_of_souls = 1;
    if (acc_type == 3118 || acc_type == 3122 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_critter_guide = 1;
    if (acc_type == 3099 || acc_type == 3121 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_stopwatch = 1;
    if (acc_type == 3102 || acc_type == 3121 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_ore_finder = 1;
    if (acc_type == 3119 || acc_type == 3121 || acc_type == 3123 || acc_type == 3124
        || acc_type == 5358 || acc_type == 5359 || acc_type == 5360 || acc_type == 5361)
        p->acc_dream_catcher = 1;
}

static void refresh_mech_accs(tr_tick_player_t *p, int32_t acc_type)
{
    /* Player.RefreshMechanicalAccsFromItemType Player.cs:10433. */
    if (acc_type == 3619 || acc_type == 3611)
        p->info_acc_mech_show_wires = 1;
    if (acc_type == 486 || acc_type == 3611)
        p->ruler_line = 1;
    if (acc_type == 2799 || acc_type == 3611)
        p->ruler_grid = 1;
    if (acc_type == 2216 || acc_type == 3061 || acc_type == 5126)
        p->auto_paint = 1;
    if (acc_type == 3624)
        p->auto_actuator = 1;
    if (acc_type == 4346)
        p->prevent_all_item_pickups = 1;
    if (acc_type == 4767 || acc_type == 5323)
        p->dont_hurt_critters = 1;
    if (acc_type == 5309 || acc_type == 5323)
        p->dont_hurt_nature = 1;
    if (acc_type == 5095)
        p->has_lucy_the_axe = 1;
}

static int grant_prefix_benefits(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t prefix)
{
    /* Player.GrantPrefixBenefits Player.cs:11551. PrefixID 62-80.
     * Damage, meleeSpeed, crit and statDefense live in sim (attack_speed.c,
     * defense.c). */
    if (prefix == 0)
        return TR_TICK_OK;
    if (prefix >= 62 && prefix <= 65) {
        tr_player_defense_add(sim, p, prefix - 61); /* Player.cs:11554-11563 */
        return TR_TICK_OK;
    }
    if (prefix == 66) {
        p->stat_mana_max2 += 20;
        return TR_TICK_OK;
    }
    if (prefix == 67 || prefix == 68) {
        tr_player_crit_add(sim, p, 1, prefix == 67 ? 2.0f : 4.0f); /* allCrit Player.cs:11568-11577 */
        return TR_TICK_OK;
    }
    if (prefix == 69 || prefix == 70 || prefix == 71 || prefix == 72) {
        /* allDamage += 0.01f .. 0.04f Player.cs:11586-11617. */
        static const float k_add[4] = { 0.01f, 0.02f, 0.03f, 0.04f };
        tr_player_damage_add(sim, p, 1, k_add[prefix - 69]);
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
    if (prefix >= 77 && prefix <= 80) {
        /* meleeSpeed += 0.01f..0.04f Player.cs:11639-11648 */
        static const float hasty[4] = {0.01f, 0.02f, 0.03f, 0.04f};
        tr_player_attack_speed_add(sim, p, 2, hasty[prefix - 77]);
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED GrantPrefixBenefits prefix %d Player.cs:11551",
                            (int)prefix);
}

static int tile_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    if (!sim || !sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

int tr_player_worldgen_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;
    uint16_t t;
    uint32_t bits;

    /* WorldGen.SolidTile WorldGen.cs:51917. Catch / OOB is false. */
    if (!tile_in(sim, x, y))
        return 0;
    w = &sim->ck->world;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    t = w->tile_type[id];
    if (t >= 699)
        return 0;
    if (!sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if (((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static void copy_paint_coating(tr_world_t *w, size_t dst, size_t src)
{
    /* Tile.CopyPaintAndCoating Tile.cs:739. */
    uint32_t db = w->state[dst].bits;
    uint32_t sb = w->state[src].bits;
    db = (db & ~TR_STATE_TILE_COLOR_MASK) | (sb & TR_STATE_TILE_COLOR_MASK);
    w->state[dst].bits = db;
    w->visibility[dst] = (uint8_t)((w->visibility[dst]
                                    & (uint8_t)~(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT))
                                   | (w->visibility[src]
                                      & (uint8_t)(TR_VIS_TILE_INVISIBLE | TR_VIS_TILE_FULLBRIGHT)));
}


/* WorldGen.PlatformProperTopFrame WorldGen.cs 51958-51974 (PlatformFrameWidth
 * 18, TileObjectData.cs:4964). */
static int platform_proper_top(int16_t frame_x)
{
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

/* Player.DoBootsEffect(DoBootsEffect_PlaceFlamesOnTile) Player.cs 11678-11698:
 * netMode 0 spawns the FlameWaders particles directly, whose RNG and dust
 * are sim state (tr_particle_flames). */
static int boots_flames(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    const tr_world_t *w;
    int32_t x, y;
    size_t id;
    uint32_t bits;
    int32_t t;
    if ((p->misc_counter % 2) != 0 || p->velocity.y != 0.0f
        || p->grappling[0] != -1 || p->velocity.x == 0.0f)
        return TR_TICK_OK;
    x = tr_f32_to_i32(p->position.x + (float)(p->width / 2)) / 16;
    y = tr_f32_to_i32(p->position.y + (float)p->height - 1.0f) / 16;
    if (!tile_in(sim, x, y + 1))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED flame boots off the map Player.cs:11689");
    w = &sim->ck->world;
    id = tr_tile_id(w, x, y + 1);
    bits = w->state[id].bits;
    t = (int32_t)w->tile_type[id];
    if (!(bits & TR_STATE_ACTIVE) || w->liquid[id].amount > 0)
        return TR_TICK_OK;
    /* WorldGen.SolidTileAllowBottomSlope WorldGen.cs 51968-51979. */
    if (!(t < 699 && (sim->world.tile_solid[t] || sim->world.tile_solid_top[t])))
        return TR_TICK_OK;
    {
        int32_t sl = (int32_t)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
        if (sl == 1 || sl == 2) {
            /* topSlope() only passes for a platform with a proper top
             * frame (WorldGen.cs:51975). */
            if (!tr_tile_sets_platforms(t)
                || !platform_proper_top(w->state[id].frame_x))
                return TR_TICK_OK;
                }
    }
    if ((bits & TR_STATE_HALF_BLOCK) || (bits & TR_STATE_ACTUATED))
        return TR_TICK_OK;
    return tr_particle_flames(sim, (float)(x * 16 + 8), (float)(y * 16 + 16), 16);
}

static int place_flowers_on_tile(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_world_t *w;
    int32_t x;
    int32_t y;
    size_t id;
    size_t below;
    uint16_t below_t;
    static const int32_t k_styles[] = {
        6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
        21, 24, 27, 30, 33, 36, 39, 42
    };
    int32_t num;
    int32_t idx;

    /* Player.DoBootsEffect Player.cs 11678, then DoBootsEffect_PlaceFlowersOnTile
     * Player.cs 11700-11785. */
    if ((p->misc_counter % 2) != 0 || p->velocity.y != 0.0f
        || p->grappling[0] != -1 || p->velocity.x == 0.0f)
        return TR_TICK_OK;
    x = tr_f32_to_i32(p->position.x + (float)p->width * 0.5f) / 16;
    y = tr_f32_to_i32(p->position.y + (float)p->height - 1.0f) / 16;
    if (!tile_in(sim, x, y) || !tile_in(sim, x, y + 1))
        return TR_TICK_OK;
    w = &sim->ck->world;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
        return TR_TICK_OK;
    if (w->liquid[id].amount != 0)
        return TR_TICK_OK;
    if (!tr_player_worldgen_solid_tile(sim, x, y + 1))
        return TR_TICK_OK;
    /* Every path below writes Main.tile[x, y]; re-hash its chunk. */
    tr_tick_mark_tile_dirty(sim->ck, x, y);
    w->state[id].frame_y = 0;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    below = tr_tile_id(w, x, y + 1);
    below_t = w->tile_type[below];
    if (below_t == 2 || below_t == 477) {
        idx = tr_rng_next_max(&sim->main_rand, 22, 11711u);
        num = k_styles[idx];
        switch (num) {
        case 21:
        case 24:
        case 27:
        case 30:
        case 33:
        case 36:
        case 39:
        case 42:
            num += tr_rng_next_max(&sim->main_rand, 3, 11721u);
            break;
        default:
            break;
        }
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 3;
        w->state[id].frame_x = (int16_t)(num * 18);
        copy_paint_coating(w, id, below);
        return TR_TICK_OK;
    }
    if (below_t == 109 || below_t == 492) {
        if (tr_rng_next_max(&sim->main_rand, 2, 11736u) == 0) {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = 110;
            w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 4, 7, 11739u));
            copy_paint_coating(w, id, below);
            while (w->state[id].frame_x == 90)
                w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 4, 7, 11742u));
        } else {
            w->state[id].bits |= TR_STATE_ACTIVE;
            w->tile_type[id] = 113;
            w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 2, 8, 11748u));
            copy_paint_coating(w, id, below);
            while (w->state[id].frame_x == 90)
                w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 2, 8, 11751u));
        }
        return TR_TICK_OK;
    }
    if (below_t == 60) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 74;
        w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 9, 17, 11764u));
        copy_paint_coating(w, id, below);
        return TR_TICK_OK;
    }
    if (below_t == 633) {
        w->state[id].bits |= TR_STATE_ACTIVE;
        w->tile_type[id] = 637;
        w->state[id].frame_x = (int16_t)(18 * tr_rng_next_range(&sim->main_rand, 6, 11, 11775u));
        copy_paint_coating(w, id, below);
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int32_t wing_fly_time(int32_t wing_id)
{
    /* Player.GetWingStats Player.cs:11869 / WingStatsInitializer.cs:11. */
    if (wing_id <= 0 || wing_id >= TR_WING_STATS_COUNT)
        return 0;
    switch (wing_id) {
    case 46:
        return 25;
    case 1:
    case 2:
        return 100;
    case 25:
    case 7:
    case 6:
    case 10:
        return 130;
    case 4:
        return 150;
    case 15:
    case 5:
    case 14:
    case 9:
    case 13:
        return 160;
    case 11:
    case 8:
    case 27:
    case 24:
        return 170;
    case 22:
        return 170;
    case 21:
    case 20:
    case 12:
    case 23:
        return 180;
    case 26:
        return 180;
    case 45:
        return 180;
    case 37:
        return 150;
    case 44:
        return 150;
    case 29:
    case 32:
        return 180;
    case 30:
    case 31:
        return 180;
    case 3:
    case 16:
    case 17:
    case 18:
    case 19:
    case 28:
    case 33:
    case 34:
    case 35:
    case 36:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 43:
        return 150;
    default:
        return 0;
    }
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
    refresh_info_accs(p, type);
    refresh_mech_accs(p, type);
    if (type == 3017 || type == 3993) {
        p->flower_boots = 1;
        if (p->who_am_i == sim->world.my_player) {
            rc = place_flowers_on_tile(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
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
    tr_player_defense_add(sim, p, defense);
    p->life_regen += life_regen;
    if (item_i32(item, "shieldSlot", &shield) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "armor shieldSlot Player.cs:10677");
    if (shield > 0)
        p->has_raisable_shield = 1;
    if (type == 4404)
        p->can_float_in_water = 1;
    switch (type) {
        case 3797:
            p->max_turrets++;
            p->mana_cost -= 0.1f;
            { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
            break;
        case 3798:
            { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            break;
        case 3799:
            { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
            tr_player_crit_add(sim, p, 5, 20.0f); /* magicCrit */
            p->move_speed += 0.2f;
            break;
        case 3800:
            p->max_turrets++;
            p->life_regen += 4;
            break;
        case 3801:
            { tr_player_damage_add(sim, p, 2, 0.15f); /* meleeDamage += 0.15f */ }
            { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
            break;
        case 3802:
            { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
            tr_player_crit_add(sim, p, 2, 15.0f); /* meleeCrit */
            p->move_speed += 0.15f;
            break;
        case 3806:
            p->max_turrets++;
            tr_player_attack_speed_add(sim, p, 2, 0.2f); /* meleeSpeed */
            break;
        case 3807:
            { tr_player_damage_add(sim, p, 2, 0.2f); /* meleeDamage += 0.2f */ }
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            break;
        case 3808:
            { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
            tr_player_crit_add(sim, p, 2, 15.0f); /* meleeCrit */
            p->move_speed += 0.2f;
            break;
        case 3803:
            p->max_turrets++;
            tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
            break;
        case 3804:
            { tr_player_damage_add(sim, p, 4, 0.2f); /* rangedDamage += 0.2f */ }
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            p->huntress_ammo_cost90 = 1;
            break;
        case 3805:
            { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
            p->move_speed += 0.2f;
            break;
        case 3871:
            p->max_turrets += 2;
            { tr_player_damage_add(sim, p, 2, 0.1f); /* meleeDamage += 0.1f */ }
            { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
            break;
        case 3872:
            { tr_player_damage_add(sim, p, 6, 0.3f); /* minionDamage += 0.3f */ }
            p->life_regen += 8;
            break;
        case 3873:
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            tr_player_crit_add(sim, p, 2, 20.0f); /* meleeCrit */
            p->move_speed += 0.2f;
            break;
        case 3874:
            p->max_turrets += 2;
            { tr_player_damage_add(sim, p, 5, 0.15f); /* magicDamage += 0.15f */ }
            { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
            break;
        case 3875:
            { tr_player_damage_add(sim, p, 6, 0.25f); /* minionDamage += 0.25f */ }
            { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
            p->mana_cost -= 0.15f;
            break;
        case 3876:
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            tr_player_crit_add(sim, p, 5, 25.0f); /* magicCrit */
            p->move_speed += 0.2f;
            break;
        case 3877:
            p->max_turrets += 2;
            { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
            tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
            break;
        case 3878:
            { tr_player_damage_add(sim, p, 6, 0.25f); /* minionDamage += 0.25f */ }
            { tr_player_damage_add(sim, p, 4, 0.25f); /* rangedDamage += 0.25f */ }
            p->ammo_cost80 = 1;
            break;
        case 3879:
            { tr_player_damage_add(sim, p, 6, 0.25f); /* minionDamage += 0.25f */ }
            tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
            p->move_speed += 0.2f;
            break;
        case 3880:
            p->max_turrets += 2;
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            { tr_player_damage_add(sim, p, 2, 0.2f); /* meleeDamage += 0.2f */ }
            break;
        case 3881:
            tr_player_attack_speed_add(sim, p, 2, 0.2f); /* meleeSpeed */
            tr_player_crit_add(sim, p, 2, 5.0f); /* meleeCrit */
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            break;
        case 3882:
            { tr_player_damage_add(sim, p, 6, 0.2f); /* minionDamage += 0.2f */ }
            tr_player_crit_add(sim, p, 2, 20.0f); /* meleeCrit */
            p->move_speed += 0.3f;
            break;
    }
    if (type == 5100)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpawnHallucination Player.cs:11653");
    if (type == 268)
        p->acc_diving_helm = 1;
    if (type == 238) {
        { tr_player_damage_add(sim, p, 5, 0.05f); /* magicDamage += 0.05f */ }
        if (sim->world.tenth_anniversary_world)
            p->max_minions++;
    }
    if (type == 3770)
        p->slow_fall = 1;
    if (type == 4404)
        p->can_float_in_water = 1;
    if (type == 3776) {
        { tr_player_damage_add(sim, p, 5, 0.15f); /* magicDamage += 0.15f */ }
        { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
    }
    if (type == 3777) {
        p->stat_mana_max2 += 40;
        { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
        p->max_minions++;
    }
    if (type == 3778) {
        p->stat_mana_max2 += 40;
        { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
        p->max_minions++;
    }
    if (type == 3212)
        tr_player_armor_pen_add(sim, p, 1, 5.0f); /* armorPenetration += 5 Player.cs:10831 */
    if (type == 2277) {
        { tr_player_damage_add(sim, p, 1, 0.05f); /* allDamage += 0.05f */ }
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
        tr_player_attack_speed_add(sim, p, 2, 0.1f); /* meleeSpeed */
        p->move_speed += 0.1f;
    }
    if (type == 2279) {
        { tr_player_damage_add(sim, p, 5, 0.06f); /* magicDamage += 0.06f */ }
        tr_player_crit_add(sim, p, 5, 6.0f); /* magicCrit */
        p->mana_cost -= 0.1f;
    }
    if (type == 3109 || type == 4008)
        p->night_vision = 1;
    if (type == 256 || type == 257 || type == 258) {
        tr_player_crit_add(sim, p, 1, 3.0f); /* allCrit */
    }
    if (type == 3374)
        tr_player_crit_add(sim, p, 4, 4.0f); /* rangedCrit */
    if (type == 3375)
        { tr_player_damage_add(sim, p, 4, 0.05f); /* rangedDamage += 0.05f */ }
    if (type == 3376)
        tr_player_crit_add(sim, p, 4, 4.0f); /* rangedCrit */
    if (type == 151 || type == 959 || type == 152 || type == 153)
        { tr_player_damage_add(sim, p, 4, 0.05f); /* rangedDamage += 0.05f */ }
    if (type == 2275) {
        { tr_player_damage_add(sim, p, 5, 0.06f); /* magicDamage += 0.06f */ }
        tr_player_crit_add(sim, p, 5, 6.0f); /* magicCrit */
    }
    if (type == 123 || type == 124 || type == 125)
        { tr_player_damage_add(sim, p, 5, 0.09f); /* magicDamage += 0.09f */ }
    if (type == 228 || type == 960) {
        p->stat_mana_max2 += 40;
        tr_player_crit_add(sim, p, 5, 6.0f); /* magicCrit */
    }
    if (type == 229 || type == 961) {
        p->stat_mana_max2 += 20;
        { tr_player_damage_add(sim, p, 5, 0.06f); /* magicDamage += 0.06f */ }
    }
    if (type == 230 || type == 962) {
        p->stat_mana_max2 += 20;
        tr_player_crit_add(sim, p, 5, 6.0f); /* magicCrit */
    }
    if (type == 100 || type == 101 || type == 102) {
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
    }
    if (type == 956 || type == 957 || type == 958) {
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
    }
    if (type == 792 || type == 793 || type == 794) {
        { tr_player_damage_add(sim, p, 1, 0.03f); /* allDamage += 0.03f */ }
    }
    if (type == 231)
        tr_player_crit_add(sim, p, 2, 7.0f); /* meleeCrit */
    if (type == 232)
        { tr_player_damage_add(sim, p, 2, 0.07f); /* meleeDamage += 0.07f */ }
    if (type == 233)
        tr_player_attack_speed_add(sim, p, 2, 0.07f); /* meleeSpeed */
    if (type == 371) {
        tr_player_crit_add(sim, p, 5, 9.0f); /* magicCrit */
        { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
        p->stat_mana_max2 += 40;
    }
    if (type == 372) {
        p->move_speed += 0.1f;
        { tr_player_damage_add(sim, p, 2, 0.15f); /* meleeDamage += 0.15f */ }
    }
    if (type == 373) {
        { tr_player_damage_add(sim, p, 4, 0.1f); /* rangedDamage += 0.1f */ }
        tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
    }
    if (type == 374) {
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
    }
    if (type == 375) {
        { tr_player_damage_add(sim, p, 1, 0.03f); /* allDamage += 0.03f */ }
        p->move_speed += 0.1f;
    }
    if (type == 376) {
        { tr_player_damage_add(sim, p, 5, 0.15f); /* magicDamage += 0.15f */ }
        p->stat_mana_max2 += 60;
    }
    if (type == 377) {
        tr_player_crit_add(sim, p, 2, 8.0f); /* meleeCrit */
        { tr_player_damage_add(sim, p, 2, 0.1f); /* meleeDamage += 0.1f */ }
    }
    if (type == 378) {
        { tr_player_damage_add(sim, p, 4, 0.12f); /* rangedDamage += 0.12f */ }
        tr_player_crit_add(sim, p, 4, 7.0f); /* rangedCrit */
    }
    if (type == 379) {
        { tr_player_damage_add(sim, p, 1, 0.07f); /* allDamage += 0.07f */ }
    }
    if (type == 380) {
        tr_player_crit_add(sim, p, 1, 10.0f); /* allCrit */
    }
    if (type >= 2367 && type <= 2369)
        p->fishing_skill += 5;
    if (type == 400) {
        { tr_player_damage_add(sim, p, 5, 0.12f); /* magicDamage += 0.12f */ }
        tr_player_crit_add(sim, p, 5, 12.0f); /* magicCrit */
        p->stat_mana_max2 += 80;
    }
    if (type == 401) {
        tr_player_crit_add(sim, p, 2, 7.0f); /* meleeCrit */
        { tr_player_damage_add(sim, p, 2, 0.14f); /* meleeDamage += 0.14f */ }
    }
    if (type == 402) {
        { tr_player_damage_add(sim, p, 4, 0.14f); /* rangedDamage += 0.14f */ }
        tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
    }
    if (type == 403) {
        { tr_player_damage_add(sim, p, 1, 0.08f); /* allDamage += 0.08f */ }
    }
    if (type == 404) {
        tr_player_crit_add(sim, p, 1, 7.0f); /* allCrit */
        p->move_speed += 0.05f;
    }
    if (type == 1205) {
        { tr_player_damage_add(sim, p, 2, 0.12f); /* meleeDamage += 0.12f */ }
        tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
    }
    if (type == 1206) {
        { tr_player_damage_add(sim, p, 4, 0.09f); /* rangedDamage += 0.09f */ }
        tr_player_crit_add(sim, p, 4, 9.0f); /* rangedCrit */
    }
    if (type == 1207) {
        { tr_player_damage_add(sim, p, 5, 0.09f); /* magicDamage += 0.09f */ }
        tr_player_crit_add(sim, p, 5, 9.0f); /* magicCrit */
        p->stat_mana_max2 += 60;
    }
    if (type == 1208) {
        { tr_player_damage_add(sim, p, 1, 0.03f); /* allDamage += 0.03f */ }
        tr_player_crit_add(sim, p, 1, 2.0f); /* allCrit */
    }
    if (type == 1209) {
        { tr_player_damage_add(sim, p, 1, 0.02f); /* allDamage += 0.02f */ }
        tr_player_crit_add(sim, p, 1, 1.0f); /* allCrit */
    }
    if (type == 1210) {
        { tr_player_damage_add(sim, p, 2, 0.11f); /* meleeDamage += 0.11f */ }
        tr_player_attack_speed_add(sim, p, 2, 0.11f); /* meleeSpeed */
        p->move_speed += 0.07f;
    }
    if (type == 1211) {
        tr_player_crit_add(sim, p, 4, 15.0f); /* rangedCrit */
        p->move_speed += 0.08f;
    }
    if (type == 1212) {
        tr_player_crit_add(sim, p, 5, 18.0f); /* magicCrit */
        p->stat_mana_max2 += 80;
    }
    if (type == 1213) {
        tr_player_crit_add(sim, p, 1, 6.0f); /* allCrit */
    }
    if (type == 1214) {
        p->move_speed += 0.11f;
        { tr_player_damage_add(sim, p, 1, 0.08f); /* allDamage += 0.08f */ }
    }
    if (type == 1215) {
        { tr_player_damage_add(sim, p, 2, 0.09f); /* meleeDamage += 0.09f */ }
        tr_player_crit_add(sim, p, 2, 9.0f); /* meleeCrit */
        tr_player_attack_speed_add(sim, p, 2, 0.09f); /* meleeSpeed */
    }
    if (type == 1216) {
        { tr_player_damage_add(sim, p, 4, 0.16f); /* rangedDamage += 0.16f */ }
        tr_player_crit_add(sim, p, 4, 7.0f); /* rangedCrit */
    }
    if (type == 1217) {
        { tr_player_damage_add(sim, p, 5, 0.16f); /* magicDamage += 0.16f */ }
        tr_player_crit_add(sim, p, 5, 7.0f); /* magicCrit */
        p->stat_mana_max2 += 100;
    }
    if (type == 1218) {
        { tr_player_damage_add(sim, p, 1, 0.04f); /* allDamage += 0.04f */ }
        tr_player_crit_add(sim, p, 1, 3.0f); /* allCrit */
    }
    if (type == 1219) {
        { tr_player_damage_add(sim, p, 1, 0.03f); /* allDamage += 0.03f */ }
        tr_player_crit_add(sim, p, 1, 3.0f); /* allCrit */
        p->move_speed += 0.06f;
    }
    if (type == 558 || type == 4898) {
        { tr_player_damage_add(sim, p, 5, 0.12f); /* magicDamage += 0.12f */ }
        tr_player_crit_add(sim, p, 5, 12.0f); /* magicCrit */
        p->stat_mana_max2 += 100;
    }
    if (type == 559 || type == 4896) {
        tr_player_crit_add(sim, p, 2, 10.0f); /* meleeCrit */
        { tr_player_damage_add(sim, p, 2, 0.1f); /* meleeDamage += 0.1f */ }
        tr_player_attack_speed_add(sim, p, 2, 0.1f); /* meleeSpeed */
    }
    if (type == 553 || type == 4897) {
        { tr_player_damage_add(sim, p, 4, 0.15f); /* rangedDamage += 0.15f */ }
        tr_player_crit_add(sim, p, 4, 8.0f); /* rangedCrit */
    }
    if (type == 4873 || type == 4899) {
        { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
        p->max_minions++;
    }
    if (type == 551 || type == 4900) {
        tr_player_crit_add(sim, p, 1, 7.0f); /* allCrit */
    }
    if (type == 552 || type == 4901) {
        { tr_player_damage_add(sim, p, 1, 0.07f); /* allDamage += 0.07f */ }
        p->move_speed += 0.08f;
    }
    if (type == 4982) {
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
        p->mana_cost -= 0.1f;
    }
    if (type == 4983) {
        { tr_player_damage_add(sim, p, 1, 0.05f); /* allDamage += 0.05f */ }
        p->huntress_ammo_cost90 = 1;
    }
    if (type == 4984) {
        tr_player_attack_speed_add(sim, p, 2, 0.1f); /* meleeSpeed */
        p->move_speed += 0.2f;
    }
    if (type == 1001) {
        { tr_player_damage_add(sim, p, 2, 0.16f); /* meleeDamage += 0.16f */ }
        tr_player_crit_add(sim, p, 2, 6.0f); /* meleeCrit */
    }
    if (type == 1002) {
        { tr_player_damage_add(sim, p, 4, 0.16f); /* rangedDamage += 0.16f */ }
        p->chloro_ammo_cost80 = 1;
    }
    if (type == 1003) {
        p->stat_mana_max2 += 80;
        p->mana_cost -= 0.17f;
        { tr_player_damage_add(sim, p, 5, 0.16f); /* magicDamage += 0.16f */ }
    }
    if (type == 1004) {
        { tr_player_damage_add(sim, p, 1, 0.05f); /* allDamage += 0.05f */ }
        tr_player_crit_add(sim, p, 1, 7.0f); /* allCrit */
    }
    if (type == 1005) {
        tr_player_crit_add(sim, p, 1, 8.0f); /* allCrit */
        p->move_speed += 0.05f;
    }
    if (type == 2189) {
        p->stat_mana_max2 += 60;
        p->mana_cost -= 0.13f;
        { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
        tr_player_crit_add(sim, p, 5, 10.0f); /* magicCrit */
    }
    if (type == 1504) {
        { tr_player_damage_add(sim, p, 5, 0.07f); /* magicDamage += 0.07f */ }
        tr_player_crit_add(sim, p, 5, 7.0f); /* magicCrit */
    }
    if (type == 1505) {
        { tr_player_damage_add(sim, p, 5, 0.08f); /* magicDamage += 0.08f */ }
        p->move_speed += 0.08f;
    }
    if (type == 1546) {
        tr_player_crit_add(sim, p, 4, 5.0f); /* rangedCrit */
        { tr_player_ammo_damage_mul(sim, p, 0, 1.15f); /* arrowDamage */ }
    }
    if (type == 1547) {
        tr_player_crit_add(sim, p, 4, 5.0f); /* rangedCrit */
        { tr_player_ammo_damage_mul(sim, p, 1, 1.15f); /* bulletDamage */ }
    }
    if (type == 1548) {
        tr_player_crit_add(sim, p, 4, 5.0f); /* rangedCrit */
        { tr_player_ammo_damage_mul(sim, p, 2, 1.15f); /* specialistDamage */ }
    }
    if (type == 1549) {
        tr_player_crit_add(sim, p, 4, 13.0f); /* rangedCrit */
        { tr_player_damage_add(sim, p, 4, 0.13f); /* rangedDamage += 0.13f */ }
        p->ammo_cost80 = 1;
    }
    if (type == 1550) {
        tr_player_crit_add(sim, p, 4, 7.0f); /* rangedCrit */
        p->move_speed += 0.12f;
    }
    if (type == 1282) {
        p->stat_mana_max2 += 20;
        p->mana_cost -= 0.05f;
    }
    if (type == 1283) {
        p->stat_mana_max2 += 40;
        p->mana_cost -= 0.07f;
    }
    if (type == 1284) {
        p->stat_mana_max2 += 40;
        p->mana_cost -= 0.09f;
    }
    if (type == 1285) {
        p->stat_mana_max2 += 60;
        p->mana_cost -= 0.11f;
    }
    if (type == 1286 || type == 4256) {
        p->stat_mana_max2 += 60;
        p->mana_cost -= 0.13f;
    }
    if (type == 1287) {
        p->stat_mana_max2 += 80;
        p->mana_cost -= 0.15f;
    }
    if (type == 1316 || type == 1317 || type == 1318)
        p->aggro += 250;
    if (type == 1316)
        { tr_player_damage_add(sim, p, 2, 0.06f); /* meleeDamage += 0.06f */ }
    if (type == 1317) {
        { tr_player_damage_add(sim, p, 2, 0.08f); /* meleeDamage += 0.08f */ }
        tr_player_crit_add(sim, p, 2, 8.0f); /* meleeCrit */
    }
    if (type == 1318)
        tr_player_crit_add(sim, p, 2, 4.0f); /* meleeCrit */
    if (type == 2199 || type == 2202)
        p->aggro += 250;
    if (type == 2201)
        p->aggro += 400;
    if (type == 2199)
        { tr_player_damage_add(sim, p, 2, 0.06f); /* meleeDamage += 0.06f */ }
    if (type == 2200) {
        { tr_player_damage_add(sim, p, 2, 0.08f); /* meleeDamage += 0.08f */ }
        tr_player_crit_add(sim, p, 2, 8.0f); /* meleeCrit */
        tr_player_attack_speed_add(sim, p, 2, 0.06f); /* meleeSpeed */
        p->move_speed += 0.06f;
    }
    if (type == 2201) {
        { tr_player_damage_add(sim, p, 2, 0.05f); /* meleeDamage += 0.05f */ }
        tr_player_crit_add(sim, p, 2, 5.0f); /* meleeCrit */
    }
    if (type == 2202) {
        tr_player_attack_speed_add(sim, p, 2, 0.06f); /* meleeSpeed */
        p->move_speed += 0.06f;
    }
    if (type == 684) {
        { tr_player_damage_add(sim, p, 4, 0.16f); /* rangedDamage += 0.16f */ }
        { tr_player_damage_add(sim, p, 2, 0.16f); /* meleeDamage += 0.16f */ }
    }
    if (type == 685) {
        tr_player_crit_add(sim, p, 2, 11.0f); /* meleeCrit */
        tr_player_crit_add(sim, p, 4, 11.0f); /* rangedCrit */
    }
    if (type == 686) {
        p->move_speed += 0.08f;
        tr_player_attack_speed_add(sim, p, 2, 0.1f); /* meleeSpeed */
    }
    if (type == 5068) {
        p->max_minions++;
        { tr_player_damage_add(sim, p, 6, 0.05f); /* minionDamage += 0.05f */ }
    }
    if (type == 2361) {
        p->max_minions++;
        { tr_player_damage_add(sim, p, 6, 0.04f); /* minionDamage += 0.04f */ }
    }
    if (type == 2362) {
        p->max_minions++;
        { tr_player_damage_add(sim, p, 6, 0.04f); /* minionDamage += 0.04f */ }
    }
    if (type == 2363)
        { tr_player_damage_add(sim, p, 6, 0.05f); /* minionDamage += 0.05f */ }
    if (type == 3266)
        { tr_player_damage_add(sim, p, 6, 0.08f); /* minionDamage += 0.08f */ }
    if (type == 3267)
        p->max_minions++;
    if (type == 3268)
        { tr_player_damage_add(sim, p, 6, 0.08f); /* minionDamage += 0.08f */ }
    if (type == 410)
        p->pick_speed -= 0.1f;
    if (type == 411)
        p->pick_speed -= 0.1f;
    if (type >= 1158 && type <= 1161)
        p->max_minions++;
    if (type == 1159)
        p->whip_range_multiplier += 0.1f;
    if (type >= 1159 && type <= 1161)
        { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
    if (type >= 2370 && type <= 2371) {
        { tr_player_damage_add(sim, p, 6, 0.05f); /* minionDamage += 0.05f */ }
        p->max_minions++;
    }
    if (type == 2372) {
        { tr_player_damage_add(sim, p, 6, 0.06f); /* minionDamage += 0.06f */ }
        p->max_minions++;
    }
    if (type == 3381) {
        p->max_minions++;
        p->max_turrets++;
        { tr_player_damage_add(sim, p, 6, 0.22f); /* minionDamage += 0.22f */ }
    }
    if (type == 3382 || type == 3383) {
        p->max_minions += 2;
        p->whip_range_multiplier += 0.15f;
        { tr_player_damage_add(sim, p, 6, 0.22f); /* minionDamage += 0.22f */ }
    }
    if (type == 2763) {
        p->aggro += 300;
        tr_player_crit_add(sim, p, 2, 26.0f); /* meleeCrit */
        p->life_regen += 2;
    }
    if (type == 2764) {
        p->aggro += 300;
        { tr_player_damage_add(sim, p, 2, 0.29f); /* meleeDamage += 0.29f */ }
        p->life_regen += 2;
    }
    if (type == 2765) {
        p->aggro += 300;
        tr_player_attack_speed_add(sim, p, 2, 0.15f); /* meleeSpeed */
        p->move_speed += 0.15f;
        p->life_regen += 2;
    }
    if (type == 2757) {
        tr_player_crit_add(sim, p, 4, 7.0f); /* rangedCrit */
        { tr_player_damage_add(sim, p, 4, 0.16f); /* rangedDamage += 0.16f */ }
    }
    if (type == 2758) {
        p->ammo_cost75 = 1;
        tr_player_crit_add(sim, p, 4, 12.0f); /* rangedCrit */
        { tr_player_damage_add(sim, p, 4, 0.12f); /* rangedDamage += 0.12f */ }
    }
    if (type == 2759) {
        tr_player_crit_add(sim, p, 4, 8.0f); /* rangedCrit */
        { tr_player_damage_add(sim, p, 4, 0.08f); /* rangedDamage += 0.08f */ }
        p->move_speed += 0.1f;
    }
    if (type == 2760) {
        p->stat_mana_max2 += 60;
        p->mana_cost -= 0.15f;
        tr_player_crit_add(sim, p, 5, 7.0f); /* magicCrit */
        { tr_player_damage_add(sim, p, 5, 0.07f); /* magicDamage += 0.07f */ }
    }
    if (type == 2761) {
        { tr_player_damage_add(sim, p, 5, 0.09f); /* magicDamage += 0.09f */ }
        tr_player_crit_add(sim, p, 5, 9.0f); /* magicCrit */
    }
    if (type == 2762) {
        p->move_speed += 0.1f;
        { tr_player_damage_add(sim, p, 5, 0.1f); /* magicDamage += 0.1f */ }
    }
    if (type == 1832) {
        p->max_minions++;
        { tr_player_damage_add(sim, p, 6, 0.11f); /* minionDamage += 0.11f */ }
    }
    if (type == 1833) {
        p->max_minions += 2;
        { tr_player_damage_add(sim, p, 6, 0.11f); /* minionDamage += 0.11f */ }
    }
    if (type == 1834) {
        p->move_speed += 0.2f;
        p->max_minions++;
        { tr_player_damage_add(sim, p, 6, 0.11f); /* minionDamage += 0.11f */ }
    }
    if (type == 4256 || (type >= 1282 && type <= 1287))
        p->has_gem_robe = 1;

    return TR_TICK_OK;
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
    /* Player.UpdateBootVisualEffects Player.cs:30317. */
    (void)sim;
    switch (type) {
    case 128:
        p->vanity_rocket_boots = 1;
        break;
    case 54:
        return cancel_boot_visuals(p);
    case 405:
    case 898:
        cancel_boot_visuals(p);
        p->vanity_rocket_boots = 2;
        break;
    case 4874:
        cancel_boot_visuals(p);
        p->vanity_rocket_boots = 5;
        p->hellfire_treads = 1;
        break;
    case 1862:
        cancel_boot_visuals(p);
        p->vanity_rocket_boots = 3;
        break;
    case 5000:
        cancel_boot_visuals(p);
        p->vanity_rocket_boots = 4;
        break;
    case 3200:
    case 3990:
        cancel_boot_visuals(p);
        p->sail_dash = 1;
        break;
    case 1579:
        cancel_boot_visuals(p);
        p->cold_dash = 1;
        break;
    case 4055:
        cancel_boot_visuals(p);
        p->desert_dash = 1;
        break;
    case 3993:
        cancel_boot_visuals(p);
        p->fairy_boots = 1;
        p->vanity_rocket_boots = 2;
        break;
    default:
        break;
    }
    return TR_TICK_OK;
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

static void apply_music_box(tr_tick_sim_t *sim, int32_t type)
{
    /* Player.ApplyMusicBox Player.cs:13067. MusicLoader is a no-op without mods. */
    if (type >= 562 && type <= 574)
        sim->world.music_box2 = type - 562;
    if (type >= 1596 && type <= 1609)
        sim->world.music_box2 = type - 1596 + 13;
    if (type == 1610)
        sim->world.music_box2 = 27;
    if (type == 1963)
        sim->world.music_box2 = 28;
    if (type == 1964)
        sim->world.music_box2 = 29;
    if (type == 1965)
        sim->world.music_box2 = 30;
    if (type == 2742)
        sim->world.music_box2 = 31;
    if (type == 3044)
        sim->world.music_box2 = 32;
    if (type == 3235)
        sim->world.music_box2 = 33;
    if (type == 3236)
        sim->world.music_box2 = 34;
    if (type == 3237)
        sim->world.music_box2 = 35;
    if (type == 3370)
        sim->world.music_box2 = 36;
    if (type == 3371)
        sim->world.music_box2 = 37;
    if (type == 3796)
        sim->world.music_box2 = 38;
    if (type == 3869)
        sim->world.music_box2 = 39;
    if (type == 4082)
        sim->world.music_box2 = 40;
    if (type == 4078)
        sim->world.music_box2 = 41;
    if (type == 4079)
        sim->world.music_box2 = 42;
    if (type == 4077)
        sim->world.music_box2 = 43;
    if (type == 4080)
        sim->world.music_box2 = 44;
    if (type == 4081)
        sim->world.music_box2 = 45;
    if (type == 4237)
        sim->world.music_box2 = 46;
    if (type == 4356)
        sim->world.music_box2 = 47;
    if (type == 4357)
        sim->world.music_box2 = 48;
    if (type == 4358)
        sim->world.music_box2 = 49;
    if (type == 4421)
        sim->world.music_box2 = 50;
    if (type == 4606)
        sim->world.music_box2 = 51;
    if (type == 4979)
        sim->world.music_box2 = 52;
    if (type == 4985)
        sim->world.music_box2 = 53;
    if (type == 4990)
        sim->world.music_box2 = 54;
    if (type == 4991)
        sim->world.music_box2 = 55;
    if (type == 4992)
        sim->world.music_box2 = 56;
    if (type == 5006)
        sim->world.music_box2 = 57;
    if (type == 5014)
        sim->world.music_box2 = 58;
    if (type == 5015)
        sim->world.music_box2 = 59;
    if (type == 5016)
        sim->world.music_box2 = 60;
    if (type == 5017)
        sim->world.music_box2 = 61;
    if (type == 5018)
        sim->world.music_box2 = 62;
    if (type == 5019)
        sim->world.music_box2 = 63;
    if (type == 5020)
        sim->world.music_box2 = 64;
    if (type == 5021)
        sim->world.music_box2 = 65;
    if (type == 5022)
        sim->world.music_box2 = 66;
    if (type == 5023)
        sim->world.music_box2 = 67;
    if (type == 5024)
        sim->world.music_box2 = 68;
    if (type == 5025)
        sim->world.music_box2 = 69;
    if (type == 5026)
        sim->world.music_box2 = 70;
    if (type == 5027)
        sim->world.music_box2 = 71;
    if (type == 5028)
        sim->world.music_box2 = 72;
    if (type == 5029)
        sim->world.music_box2 = 73;
    if (type == 5030)
        sim->world.music_box2 = 74;
    if (type == 5031)
        sim->world.music_box2 = 75;
    if (type == 5032)
        sim->world.music_box2 = 76;
    if (type == 5033)
        sim->world.music_box2 = 77;
    if (type == 5034)
        sim->world.music_box2 = 78;
    if (type == 5035)
        sim->world.music_box2 = 79;
    if (type == 5036)
        sim->world.music_box2 = 80;
    if (type == 5037)
        sim->world.music_box2 = 81;
    if (type == 5038)
        sim->world.music_box2 = 82;
    if (type == 5039)
        sim->world.music_box2 = 83;
    if (type == 5040)
        sim->world.music_box2 = 84;
    if (type == 5044)
        sim->world.music_box2 = 85;
    if (type == 5112)
        sim->world.music_box2 = 86;
    if (type == 5362)
        sim->world.music_box2 = 87;
    sim->world.music_box_not_modified_by_volume = sim->world.music_box2;
}

static int apply_wilson_beard(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              tr_ck_value_t *item, int32_t type)
{
    /* Player.ApplyWilsonBeard Player.cs:13053. SoundEngine is skipped
     * under Main.dedServ. SetDefaults stays fail-closed. */
    (void)item;
    p->beard_growth_timer++;
    if (p->beard_growth_timer >= 43200) {
        if (tr_rng_next_max(&sim->main_rand, 540, 13056u) == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyWilsonBeard SetDefaults type %d Player.cs:13063",
                                    (int)type);
    }
    return TR_TICK_OK;
}

/* Collision.SolidCollision / WetCollision share one ctx. Player.cs 35419. */
static void spore_sac_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* Collision.CanHit with the tile_solid tables filled (Player.cs 35423). */
static void spore_sac_can_hit_init(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

/* Player.SporeSac. Player.cs 35392-35458. GetProjectileSource_Accessory
 * (35454) has no ported-side effect: Projectile.NewProjectile ignores the
 * source without mods. */
static int player_spore_sac(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int damage = 70;
    float knock_back = 1.5f;
    int num = 0;
    int i, j, k;

    /* Player.cs 35396-35398. */
    if (tr_rng_next_max(&sim->main_rand, 15, 35396u) != 0)
        return TR_TICK_OK;

    /* Player.cs 35399-35403. */
    for (i = 0; i < 1000 && i < TR_TICK_SIM_PROJECTILE_CAP; i++) {
        if (sim->projectiles[i].active && sim->projectiles[i].owner == p->who_am_i
            && (sim->projectiles[i].type == 567 || sim->projectiles[i].type == 568))
            num++;
    }
    if (tr_rng_next_max(&sim->main_rand, 15, 35405u) < num || num >= 10)
        return TR_TICK_OK;

    for (j = 0; j < 50; j++) {
        /* Player.cs 35412-35417. */
        int num5 = tr_rng_next_range(&sim->main_rand, 200 - j * 2, 400 + j * 2, 35412u);
        tr_collision_ctx_t ctx;
        tr_collision_query_t cq;
        tr_vec2_t center;
        float hit_x, hit_y;
        int num6, num7, flag = 0;

        center.x = p->position.x + (float)(p->width / 2);
        center.y = p->position.y + (float)(p->height / 2);
        center.x += (float)tr_rng_next_range(&sim->main_rand, -num5, num5 + 1, 35414u);
        center.y += (float)tr_rng_next_range(&sim->main_rand, -num5, num5 + 1, 35415u);
        spore_sac_collision_ctx(sim, &ctx);
        if (tr_collision_solid_collision(&ctx, center, 24, 24)
            || tr_collision_wet_collision(&ctx, center, 24, 24))
            continue;

        center.x += 24 / 2;
        center.y += 24 / 2;
        hit_x = p->position.x + (float)(p->width / 2);
        hit_y = p->position.y;
        spore_sac_can_hit_init(sim, &cq);
        if (!tr_collision_can_hit(&cq, hit_x, hit_y, 1, 1, center.x, center.y, 1, 1)
            && !tr_collision_can_hit(&cq, hit_x, hit_y - 50.0f, 1, 1,
                                     center.x, center.y, 1, 1))
            continue;

        /* Player.cs 35429-35443. */
        num6 = tr_f32_to_i32(center.x) / 16;
        num7 = tr_f32_to_i32(center.y) / 16;
        if (tr_rng_next_max(&sim->main_rand, 3, 35427u) == 0
            && tile_in(sim, num6, num7)
            && sim->ck->world.wall_type[tr_tile_id(&sim->ck->world, num6, num7)] > 0) {
            flag = 1;
        } else {
            center.x -= 90 / 2;
            center.y -= 90 / 2;
            spore_sac_collision_ctx(sim, &ctx);
            if (tr_collision_solid_collision(&ctx, center, 90, 90)) {
                center.x += 90 / 2;
                center.y += 90 / 2;
                flag = 1;
            } else if (tile_in(sim, num6, num7)
                       && (sim->ck->world.state[tr_tile_id(&sim->ck->world, num6, num7)].bits
                           & TR_STATE_ACTIVE) != 0
                       && sim->ck->world.tile_type[tr_tile_id(&sim->ck->world, num6, num7)] == 19) {
                flag = 1;
            }
        }

        if (!flag)
            continue;

        /* Player.cs 35445-35451. */
        for (k = 0; k < 1000 && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            const tr_tick_projectile_t *q = &sim->projectiles[k];
            float dx = center.x - (q->position.x + (float)(q->width / 2));
            float dy = center.y - (q->position.y + (float)(q->height / 2));
            if (q->active && q->owner == p->who_am_i && q->ai_style == 105
                && sqrtf(dx * dx + dy * dy) < 48.0f) {
                flag = 0;
                break;
            }
        }

        /* Player.cs 35453-35455. */
        if (flag && sim->world.my_player == p->who_am_i) {
            int32_t slot = -1;
            int rc = tr_projectile_new(sim, center.x, center.y, 0.0f, 0.0f,
                                       567 + tr_rng_next_max(&sim->main_rand, 2, 35454u),
                                       damage, knock_back, p->who_am_i, 0.0f, 0.0f, 0.0f,
                                       &slot);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    }
    return TR_TICK_OK;
}

/* FNA Vector2.Normalize. Vector2.cs 198 (local copy; item_shoot.c keeps its
 * own). */
static void gelatin_normalize_fna(float *x, float *y)
{
    float val;

    val = 1.0f / (float)sqrt((double)(*x * *x + *y * *y));
    *x *= val;
    *y *= val;
}

/* Utils.SafeNormalize. Utils.cs 1046 (local copy; item_shoot.c keeps its
 * own). */
static void gelatin_safe_normalize(float x, float y, float defx, float defy,
                                   float *ox, float *oy)
{
    if ((x == 0.0f && y == 0.0f) || (x != x) || (y != y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    gelatin_normalize_fna(&x, &y);
    *ox = x;
    *oy = y;
}

/* Player.VolatileGelatin Player.cs 35460-35491. GetProjectileSource_Accessory
 * (35489) has no ported-side effect: Projectile.NewProjectile ignores the
 * source without mods. */
static int player_volatile_gelatin(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    float num = 640.0f;
    float cx, cy;
    int32_t target = -1;
    int i;

    /* Player.cs 35462-35466. */
    if (sim->world.my_player != p->who_am_i)
        return TR_TICK_OK;
    p->volatile_gelatin_counter++;
    if (p->volatile_gelatin_counter <= 40)
        return TR_TICK_OK;
    p->volatile_gelatin_counter = 0;
    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    /* Player.cs 35468-35479: nearest chaseable NPC the player can hit. */
    for (i = 0; i < 200 && i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float ncx, ncy, dx, dy, dist;
        tr_collision_query_t cq;
        /* NPC.CanBeChasedBy NPC.cs 73489-73494. */
        if (!n->active || !n->chaseable || n->life_max <= 5 || n->dont_take_damage
            || n->friendly || n->immortal)
            continue;
        spore_sac_can_hit_init(sim, &cq);
        /* Collision.CanHit(this, nPC2), the Entity overload. Collision.cs 313. */
        if (!tr_collision_can_hit(&cq, p->position.x, p->position.y, p->width,
                                  p->height, n->position.x, n->position.y,
                                  n->width, n->height))
            continue;
        ncx = n->position.x + (float)(n->width / 2);
        ncy = n->position.y + (float)(n->height / 2);
        dx = ncx - cx;
        dy = ncy - cy;
        /* Vector2.Distance. Vector2.cs 265. */
        dist = (float)sqrt((double)(dx * dx + dy * dy));
        if (dist < num) {
            num = dist;
            target = i;
        }
    }
    if (target >= 0) {
        const tr_tick_npc_t *n = &sim->npcs[target];
        float vx, vy;
        int32_t pslot = -1;
        int rc;
        gelatin_safe_normalize(n->position.x + (float)(n->width / 2) - cx,
                               n->position.y + (float)(n->height / 2) - cy,
                               0.0f, 0.0f, &vx, &vy);
        vx *= 12.0f;
        vy *= 12.0f;
        vy -= 1.3f;
        rc = tr_projectile_new(sim, cx, cy, vx, vy, 937, 65, 7.0f, p->who_am_i,
                               0.0f, 0.0f, 0.0f, &pslot);
        if (rc != TR_TICK_OK)
            return rc;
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
    int32_t held_use_ammo = 0;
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
        p->dd2_accessory = 1;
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
    if (item_i32(item, "stringColor", &string_color) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "stringColor Player.cs:12084");
    if (item_i32(item, "wingSlot", &wing) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "wingSlot Player.cs:12859");
    /* Typed inventory: the checkpoint objects are only repacked for the state log. */
    held_use_ammo = (p->selected_item >= 0 && p->selected_item < 59)
        ? p->inventory[p->selected_item].use_ammo : 0;
    switch (type) {
        case 4056:
            p->chisel_speed = 1;
            break;
        case 3990:
            p->acc_run_speed = 6.0f;
            p->auto_jump = 1;
            p->jump_speed_boost += 1.6f;
            p->extra_fall += 10;
            break;
        case 3991:
            p->mana_flower = 1;
            p->mana_cost -= 0.08f;
            p->aggro -= 400;
            break;
        case 3992:
            p->kb_glove = 1;
            p->auto_reuse_glove = 1;
            p->melee_scale_glove = 1;
            tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
            p->aggro += 400;
            break;
        case 3993:
            p->acc_run_speed = 6.0f;
            {
                p->vanity_rocket_boots = 2;
                p->rocket_boots = p->vanity_rocket_boots;
            }
            break;
        case 4055:
            p->acc_run_speed = 6.0f;
            p->desert_boots = 1;
            break;
        case 3994:
            p->auto_jump = 1;
            p->jump_speed_boost += 1.6f;
            p->extra_fall += 10;
            {
                rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            break;
        case 3995:
            p->auto_jump = 1;
            p->jump_speed_boost += 1.6f;
            p->extra_fall += 10;
            {
                rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            p->spiked_boots += 2;
            break;
        case 3996:
            p->auto_jump = 1;
            p->jump_speed_boost += 1.6f;
            p->extra_fall += 10;
            p->spiked_boots += 2;
            break;
        case 3998:
            p->aggro += 400;
            break;
        case 4038:
            p->fire_walk = 1;
            break;
        case 4003:
            p->fire_walk = 1;
            p->lava_rose = 1;
            break;
        case 4000:
            p->mana_flower = 1;
            p->mana_cost -= 0.08f;
            p->mana_magnet = 1;
            break;
        case 4001:
            p->mana_flower = 1;
            p->mana_cost -= 0.08f;
            sim->player_star_cloak_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* starCloakItem */
            tr_player_set_item_ref(sim, p, "starCloakItem", item);
            {
            sim->player_star_cloak_override[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][2] = type;
            tr_player_set_item_ref(sim, p, "starCloakItem_manaCloakOverrideItem", item);
        }
            break;
        case 4002:
            p->magic_quiver = 1;
            { tr_player_ammo_damage_add(sim, p, 0, 0.1f); /* arrowDamageAdditiveStack */ }
            p->has_molten_quiver = 1;
            break;
        case 4004:
            p->fire_walk = 1;
            p->lava_rose = 1;
            break;
        case 3999:
            p->fire_walk = 1;
            break;
        case 4005:
            tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
            { tr_player_damage_add(sim, p, 4, 0.1f); /* rangedDamage += 0.1f */ }
            p->aggro -= 400;
            break;
        case 4006:
            p->aggro -= 400;
            p->magic_quiver = 1;
            { tr_player_ammo_damage_add(sim, p, 0, 0.1f); /* arrowDamageAdditiveStack */ }
            break;
        case 4007:
            sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
            tr_player_set_item_ref(sim, p, "honeyCombItem", item);
            tr_player_armor_pen_add(sim, p, 1, 5.0f); /* armorPenetration += 5 Player.cs:11988 */
            break;
        case 4341:
        case 5126:
            p->portable_stool_info.has_a_stool = 1;
            p->portable_stool_info.height_boost = 26;
            p->portable_stool_info.visual_y_offset = 26;
            p->portable_stool_info.map_y_offset = 26;
            break;
        case 4409:
            p->can_see_invisible_blocks = 1;
            break;
        case 5010:
            p->treasure_magnet = 1;
            break;
        case 3245:
            /* Player.cs 12000-12002. */
            sim->player_bone_glove_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type;
            tr_player_set_item_ref(sim, p, "boneGloveItem", item);
            break;
        case 5107:
            p->has_magiluminescence = 1;
            {
                /* v3_1 = (0.9, 0.8, 0.5); CastLightOpen Center..Center +
                 * velocity * 6 and Left..Right, width 20. Player.cs 12004-12008. */
                int lrc = tr_cast_light_entity(sim, p->position.x, p->position.y, p->width,
                                               p->height, p->velocity.x, p->velocity.y, 6.0f,
                                               20.0f, 20.0f, 0.9f, 0.8f, 0.5f);
                if (lrc != TR_TICK_OK)
                    return lrc;
            }
            break;
    }
    if (type == 3015) {
        p->aggro -= 400;
        { tr_player_damage_add(sim, p, 1, 0.05f); /* allDamage += 0.05f */ }
        tr_player_crit_add(sim, p, 1, 5.0f); /* allCrit */
    }
    if (type == 3016)
        p->aggro += 400;
    if (type == 2373)
        p->acc_fishing_line = 1;
    if (type == 2374)
        p->fishing_skill += 10;
    if (type == 5139 || type == 5144 || type == 5142 || type == 5141 || type == 5146 || type == 5140 || type == 5145 || type == 5143)
        p->acc_fishing_bobber = 1;
    if (type == 2375)
        p->acc_tackle_box = 1;
    if (type == 4881)
        p->acc_lava_fishing = 1;
    if (type == 3721) {
        p->acc_fishing_line = 1;
        p->acc_tackle_box = 1;
        p->fishing_skill += 10;
    }
    if (type == 5064) {
        p->acc_fishing_line = 1;
        p->acc_tackle_box = 1;
        p->fishing_skill += 10;
        p->acc_lava_fishing = 1;
    }
    if (type == 3090) {
        if (1 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[1] = 1;
        if (16 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[16] = 1;
        if (59 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[59] = 1;
        if (71 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[71] = 1;
        if (81 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[81] = 1;
        if (138 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[138] = 1;
        if (121 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[121] = 1;
        if (122 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[122] = 1;
        if (141 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[141] = 1;
        if (147 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[147] = 1;
        if (183 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[183] = 1;
        if (184 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[184] = 1;
        if (204 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[204] = 1;
        if (225 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[225] = 1;
        if (244 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[244] = 1;
        if (302 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[302] = 1;
        if (333 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[333] = 1;
        if (335 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[335] = 1;
        if (334 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[334] = 1;
        if (336 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[336] = 1;
        if (537 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[537] = 1;
        if (676 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[676] = 1;
        if (667 < (int)(sizeof(p->npc_type_no_aggro) / sizeof(p->npc_type_no_aggro[0])))
            p->npc_type_no_aggro[667] = 1;
    }
    if (string_color > 0)
        p->yoyo_string = 1;
    if (type == 3366) {
        p->counter_weight = 556 + tr_rng_next_max(&sim->main_rand, 6, 12088u);
        p->yoyo_glove = 1;
        p->yoyo_string = 1;
    }
    if (type >= 3309 && type <= 3314)
        p->counter_weight = 556 + type - 3309;
    if (type == 3334)
        p->yoyo_glove = 1;
    if (type == 3337)
        p->shiny_stone = 1;
    if (type == 4989) {
        p->empress_brooch = 1;
        p->move_speed += 0.075f;
    }
    if (type == 3336) {
        rc = player_spore_sac(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        p->spore_sac = 1;
    }
    if (type == 4987) {
        /* VolatileGelatin(currentItem) then volatileGelatin = true
         * (Player.cs 12112-12114). */
        rc = player_volatile_gelatin(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        p->volatile_gelatin = 1;
    }
    switch (type) {
        case 3538:
            p->stardust_monolith_shader = 1;
            break;
        case 3537:
            p->nebula_monolith_shader = 1;
            break;
        case 3536:
            p->vortex_monolith_shader = 1;
            break;
        case 3539:
            p->solar_monolith_shader = 1;
            break;
        case 4318:
            p->moon_lord_monolith_shader = 1;
            break;
        case 4054:
            p->blood_moon_monolith_shader = 1;
            break;
        case 5345:
            p->can_see_invisible_blocks = 1;
            break;
        case 5347:
            p->shimmer_monolith_shader = 1;
            break;
    }
    if (type == 5113)
        p->dont_starve_shader = p->dont_starve_shader ? 0 : 1;
    if (type == 2423) {
        p->auto_jump = 1;
        p->jump_speed_boost += 1.6f;
        p->extra_fall += 10;
    }
    if (type == 857)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_SANDSTORM, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 983) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_SANDSTORM, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
    }
    if (type == 987)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_BLIZZARD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 1163) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_BLIZZARD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
    }
    if (type == 1724)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FART, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 1863) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FART, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
    }
    if (type == 1164) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_SANDSTORM, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_BLIZZARD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
    }
    if (type == 5331) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_SANDSTORM, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_BLIZZARD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 1250) {
        p->jump_boost = 1;
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 1252) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_SANDSTORM, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 1251) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_BLIZZARD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 3250) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FART, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 3252) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_TSUNAMI, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->jump_boost = 1;
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 3251) {
        p->jump_boost = 1;
        sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
        tr_player_set_item_ref(sim, p, "honeyCombItem", item);
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 1249) {
        p->jump_boost = 1;
        sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
        tr_player_set_item_ref(sim, p, "honeyCombItem", item);
    }
    if (type == 3241) {
        p->jump_boost = 1;
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_TSUNAMI, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if ((type == 1253 || type == 3997) && (float)p->stat_life <= (float)p->stat_life_max2 * 0.5f) {
        rc = tr_player_add_buff(sim, p, 62, 5, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 1290)
        p->panic = 1;
    if ((type == 1300 || type == 1858 || type == 4005) && (held_use_ammo == 97 || held_use_ammo == 1783 || held_use_ammo == 1836 || held_use_ammo == 23 || held_use_ammo == 780))
        p->scope = 1;
    if (type == 1858) {
        tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit */
        { tr_player_damage_add(sim, p, 4, 0.1f); /* rangedDamage += 0.1f */ }
    }
    if (type == 1301) {
        { tr_player_damage_add(sim, p, 1, 0.1f); /* allDamage += 0.1f */ }
        tr_player_crit_add(sim, p, 1, 8.0f); /* allCrit */
    }
    if (type == 111)
        p->stat_mana_max2 += 20;
    if (type == 982) {
        p->stat_mana_max2 += 20;
        p->mana_regen_delay_bonus += 1.0f;
        p->mana_regen_bonus += 25;
    }
    if (type == 1595) {
        p->stat_mana_max2 += 20;
        p->magic_cuffs = 1;
    }
    if (type == 2219)
        p->mana_magnet = 1;
    if (type == 2220) {
        p->mana_magnet = 1;
        { tr_player_damage_add(sim, p, 5, 0.15f); /* magicDamage += 0.15f */ }
    }
    if (type == 2221) {
        p->mana_magnet = 1;
        p->stat_mana_max2 += 20;
        p->magic_cuffs = 1;
    }
    if (p->who_am_i == sim->world.my_player && type == 1923) {
        sim->world.player_tile_range_x++;
        sim->world.player_tile_range_y++;
    }
    if (type == 1247) {
        sim->player_star_cloak_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* starCloakItem */
        tr_player_set_item_ref(sim, p, "starCloakItem", item);
        sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
        tr_player_set_item_ref(sim, p, "honeyCombItem", item);
        {
            sim->player_star_cloak_override[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][1] = type;
            tr_player_set_item_ref(sim, p, "starCloakItem_beeCloakOverrideItem", item);
        }
    }
    if (type == 1248) {
        tr_player_crit_add(sim, p, 1, 10.0f); /* allCrit */
    }
    if (type == 854)
        p->discount_equipped = 1;
    if (type == 855) {
        p->has_lucky_coin = 1;
        p->has_luck_lucky_coin = 1;
    }
    if (type == 3033)
        p->gold_ring = 1;
    if (type == 3034) {
        p->gold_ring = 1;
        p->has_lucky_coin = 1;
        p->has_luck_lucky_coin = 1;
    }
    if (type == 3035) {
        p->gold_ring = 1;
        p->has_lucky_coin = 1;
        p->has_luck_lucky_coin = 1;
        p->discount_equipped = 1;
    }
    if (type == 53)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 3201)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_TSUNAMI, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 54)
        p->acc_run_speed = 6.0f;
    if (type == 3068)
        p->cordage = 1;
    if (type == 1579)
        p->acc_run_speed = 6.0f;
    if (type == 3200)
        p->acc_run_speed = 6.0f;
    if (type == 128)
        {
            p->vanity_rocket_boots = 1;
            p->rocket_boots = p->vanity_rocket_boots;
        }
    if (type == 156)
        p->no_knockback = 1;
    if (type == 158) {
        p->no_fall_dmg = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 934)
        p->carpet = 1;
    if (type == 953)
        p->spiked_boots++;
    if (type == 975)
        p->spiked_boots++;
    if (type == 976)
        p->spiked_boots += 2;
    if (type == 977)
        p->dash_type = 1;
    if (type == 3097)
        p->dash_type = 2;
    if (type == 963)
        p->black_belt = 1;
    if (type == 984) {
        p->black_belt = 1;
        p->dash_type = 1;
        p->spiked_boots = 2;
    }
    if (type == 1131)
        p->grav_control2 = 1;
    if (type == 1132) {
        sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
        tr_player_set_item_ref(sim, p, "honeyCombItem", item);
    }
    if (type == 1578) {
        sim->player_honey_comb_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* honeyCombItem */
        tr_player_set_item_ref(sim, p, "honeyCombItem", item);
        p->panic = 1;
    }
    if (type == 3224)
        p->endurance += 0.17f;
    if (type == 3223) {
        /* Player.cs 12415-12416. */
        sim->player_brain_of_confusion_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type;
        tr_player_set_item_ref(sim, p, "brainOfConfusionItem", item);
    }
    if (type == 950)
        p->ice_skate = 1;
    if (type == 159)
        p->jump_boost = 1;
    if (type == 3225)
        p->jump_boost = 1;
    if (type == 187)
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    if (type == 211) {
        p->auto_reuse_glove = 1;
        tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
    }
    if (type == 223)
        p->mana_cost -= 0.06f;
    if (type == 285)
        p->move_speed += 0.05f;
    if (type == 212)
        p->move_speed += 0.1f;
    if (type == 267)
        p->kill_guide = 1;
    if (type == 1307)
        p->kill_clothier = 1;
    if (type == 193)
        p->fire_walk = 1;
    if (type == 861) {
        p->acc_merman = 1;
        p->wolf_acc = 1;
        if (hide) {
            p->hide_merman = 1;
            p->hide_wolf = 1;
        }
    }
    if (type == 862) {
        sim->player_star_cloak_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* starCloakItem */
        tr_player_set_item_ref(sim, p, "starCloakItem", item);
        p->long_invince = 1;
        {
            sim->player_star_cloak_override[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][0] = type;
            tr_player_set_item_ref(sim, p, "starCloakItem_starVeilOverrideItem", item);
        }
    }
    if (type == 860)
        p->p_stone = 1;
    if (type == 863)
        p->water_walk2 = 1;
    if (type == 907) {
        p->water_walk2 = 1;
        p->fire_walk = 1;
    }
    if (type == 5044)
        p->has_credits_scene_music_box = 1;
    if (type == 908 || type == 5000) {
        p->water_walk = 1;
        p->fire_walk = 1;
        p->lava_max += 420;
        p->lava_rose = 1;
    }
    if ((!p->mount.active || p->mount.type != 47) && !hide && (type == 4822 || type == 4874)) {
        int frc = boots_flames(sim, p); /* Player.cs 12489-12490 */
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (type == 906 || type == 4038 || type == 3999 || type == 4003)
        p->lava_max += 420;
    if (type == 485) {
        p->wolf_acc = 1;
        if (hide)
            p->hide_wolf = 1;
    }
    if (type == 486)
        p->ruler_line = 1;
    if (type == 2799)
        p->ruler_grid = 1;
    if (type == 394) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->acc_diving_helm = 1;
    }
    if (type == 396) {
        p->no_fall_dmg = 1;
        p->fire_walk = 1;
        p->has_luck_lucky_horseshoe = 1;
    }
    if (type == 397) {
        p->no_knockback = 1;
        p->fire_walk = 1;
    }
    if (type == 399) {
        p->jump_boost = 1;
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_CLOUD, 0);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (type == 405) {
        p->acc_run_speed = 6.0f;
        {
            p->vanity_rocket_boots = 2;
            p->rocket_boots = p->vanity_rocket_boots;
        }
    }
    if (type == 1303) {
        /* Player.cs:12534-12538. */
        rc = tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16, (int32_t)(p->position.y + (float)(p->height / 2)) / 16, p->wet ? 1.8f : 0.225f, p->wet ? 0.4f : 0.05f, p->wet ? 1.2f : 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 1860) {
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->acc_diving_helm = 1;
        /* Player.cs:12544-12548. */
        rc = tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16, (int32_t)(p->position.y + (float)(p->height / 2)) / 16, p->wet ? 1.8f : 0.225f, p->wet ? 0.4f : 0.05f, p->wet ? 1.2f : 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 1861) {
        p->arctic_diving_gear = 1;
        {
            rc = extra_jump_enable(sim, slot, TR_EXTRA_JUMP_FLIPPER, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->acc_diving_helm = 1;
        p->ice_skate = 1;
        /* Player.cs:12556-12560. */
        rc = tr_light_add(sim, (int32_t)(p->position.x + (float)(p->width / 2)) / 16, (int32_t)(p->position.y + (float)(p->height / 2)) / 16, p->wet ? 0.4f : 0.05f, p->wet ? 1.2f : 0.15f, p->wet ? 1.8f : 0.225f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (type == 2214)
        p->equipped_any_tile_speed_acc = 1;
    if (type == 2215)
        p->equipped_any_tile_range_acc = 1;
    if (type == 2216)
        p->auto_paint = 1;
    if (type == 2217)
        p->equipped_any_wall_speed_acc = 1;
    if (type == 3061) {
        p->equipped_any_wall_speed_acc = 1;
        p->equipped_any_tile_speed_acc = 1;
        p->auto_paint = 1;
        p->equipped_any_tile_range_acc = 1;
    }
    if (type == 5126) {
        p->equipped_any_wall_speed_acc = 1;
        p->equipped_any_tile_speed_acc = 1;
        p->auto_paint = 1;
        p->equipped_any_tile_range_acc = 1;
        p->treasure_magnet = 1;
        p->chisel_speed = 1;
    }
    if (type == 3624)
        p->auto_actuator = 1;
    if (type == 897) {
        p->kb_glove = 1;
        p->auto_reuse_glove = 1;
        p->melee_scale_glove = 1;
        tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
    }
    if (type == 1343) {
        p->kb_glove = 1;
        p->auto_reuse_glove = 1;
        p->melee_scale_glove = 1;
        tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
        { tr_player_damage_add(sim, p, 2, 0.12f); /* meleeDamage += 0.12f */ }
        p->magma_stone = 1;
    }
    if (type == 1167) {
        tr_player_knockback_base_add(sim, p, 6, 2.0f); /* minionKB Player.cs:12611/12616 */
        { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
    }
    if (type == 1864) {
        tr_player_knockback_base_add(sim, p, 6, 2.0f); /* minionKB Player.cs:12611/12616 */
        { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
        p->max_minions++;
    }
    if (type == 1845) {
        { tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f */ }
        p->max_minions++;
    }
    if (type == 1321) {
        p->magic_quiver = 1;
        { tr_player_ammo_damage_add(sim, p, 0, 0.1f); /* arrowDamageAdditiveStack */ }
    }
    if (type == 1322)
        p->magma_stone = 1;
    if (type == 1323)
        p->lava_rose = 1;
    if (type == 3333)
        p->strong_bees = 1;
    if (type == 938 || type == 3997 || type == 3998) {
        p->no_knockback = 1;
        if ((float)p->stat_life > (float)p->stat_life_max2 * 0.25f) {
            p->has_paladin_shield = 1;
            if (p->who_am_i != sim->world.my_player && p->misc_counter % 10 == 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED paladin other-player AddBuff Player.cs:12644");
        }
    }
    if (type == 936) {
        p->kb_glove = 1;
        p->auto_reuse_glove = 1;
        p->melee_scale_glove = 1;
        tr_player_attack_speed_add(sim, p, 2, 0.12f); /* meleeSpeed */
        { tr_player_damage_add(sim, p, 2, 0.12f); /* meleeDamage += 0.12f */ }
    }
    if (type == 898) {
        p->acc_run_speed = 6.75f;
        {
            p->vanity_rocket_boots = 2;
            p->rocket_boots = p->vanity_rocket_boots;
        }
        p->move_speed += 0.08f;
    }
    if (type == 1862) {
        p->acc_run_speed = 6.75f;
        {
            p->vanity_rocket_boots = 3;
            p->rocket_boots = p->vanity_rocket_boots;
        }
        p->move_speed += 0.08f;
        p->ice_skate = 1;
    }
    if (type == 5000) {
        p->acc_run_speed = 6.75f;
        {
            p->vanity_rocket_boots = 4;
            p->rocket_boots = p->vanity_rocket_boots;
        }
        p->move_speed += 0.08f;
        p->ice_skate = 1;
    }
    if (type == 4874) {
        p->acc_run_speed = 6.0f;
        {
            p->vanity_rocket_boots = 5;
            p->rocket_boots = p->vanity_rocket_boots;
        }
    }
    if (type == 3110) {
        p->acc_merman = 1;
        p->wolf_acc = 1;
        if (hide) {
            p->hide_merman = 1;
            p->hide_wolf = 1;
        }
    }
    if (type == 1865 || type == 3110)
        p->sky_stone_effects = 1;
    if (type == 899 && sim->world.day_time)
        p->sky_stone_effects = 1;
    if (type == 900 && (!sim->world.day_time || sim->world.eclipse))
        p->sky_stone_effects = 1;
    if (type == 407)
        p->block_range++;
    if (type == 489)
        { tr_player_damage_add(sim, p, 5, 0.15f); /* magicDamage += 0.15f */ }
    if (type == 490)
        { tr_player_damage_add(sim, p, 2, 0.15f); /* meleeDamage += 0.15f */ }
    if (type == 491)
        { tr_player_damage_add(sim, p, 4, 0.15f); /* rangedDamage += 0.15f */ }
    if (type == 2998)
        { tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f */ }
    if (type == 935) {
        { tr_player_damage_add(sim, p, 1, 0.12f); /* allDamage += 0.12f */ }
    }
    if (wing != -1)
        p->wing_time_max = wing_fly_time(wing);
    if (wing == 26)
        p->ignore_water = 1;
    if (type == 5452)
        p->remote_vision_for_drone = 1;
    if (type == 885)
        if (30 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[30] = 1;
    if (type == 886)
        if (36 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[36] = 1;
    if (type == 887)
        if (20 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[20] = 1;
    if (type == 888)
        if (22 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[22] = 1;
    if (type == 889)
        if (32 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[32] = 1;
    if (type == 890)
        if (35 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[35] = 1;
    if (type == 891)
        if (23 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[23] = 1;
    if (type == 892)
        if (33 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[33] = 1;
    if (type == 893)
        if (31 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[31] = 1;
    if (type == 3781)
        if (156 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[156] = 1;
    if (type == 901) {
        if (33 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[33] = 1;
        if (36 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[36] = 1;
    }
    if (type == 902) {
        if (30 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[30] = 1;
        if (20 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[20] = 1;
    }
    if (type == 903) {
        if (32 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[32] = 1;
        if (31 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[31] = 1;
    }
    if (type == 904) {
        if (35 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[35] = 1;
        if (23 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[23] = 1;
    }
    if (type == 5354) {
        if (22 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[22] = 1;
        if (156 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[156] = 1;
    }
    if (type == 5355 && !p->control_down_hold)
        p->shimmer_immune = 1;
    if (type == 1921) {
        if (46 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[46] = 1;
        if (47 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[47] = 1;
    }
    if (type == 1612) {
        if (33 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[33] = 1;
        if (36 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[36] = 1;
        if (30 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[30] = 1;
        if (20 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[20] = 1;
        if (32 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[32] = 1;
        if (31 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[31] = 1;
        if (35 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[35] = 1;
        if (23 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[23] = 1;
        if (22 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[22] = 1;
        if (156 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[156] = 1;
    }
    if (type == 1613) {
        if (46 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[46] = 1;
        p->no_knockback = 1;
        p->fire_walk = 1;
        if (33 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[33] = 1;
        if (36 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[36] = 1;
        if (30 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[30] = 1;
        if (20 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[20] = 1;
        if (32 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[32] = 1;
        if (31 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[31] = 1;
        if (35 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[35] = 1;
        if (23 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[23] = 1;
        if (22 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[22] = 1;
        if (156 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[156] = 1;
    }
    if (type == 497) {
        p->acc_merman = 1;
        if (hide)
            p->hide_merman = 1;
    }
    if (type == 535)
        p->p_stone = 1;
    if (type == 536) {
        p->kb_glove = 1;
        p->melee_scale_glove = 1;
    }
    if (type == 532) {
        sim->player_star_cloak_item[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* starCloakItem */
        tr_player_set_item_ref(sim, p, "starCloakItem", item);
    }
    if (type == 554)
        p->long_invince = 1;
    if (type == 555) {
        p->mana_flower = 1;
        p->mana_cost -= 0.08f;
    }
    if (wing > 0) {
        if (!hide || (p->velocity.y != 0.0f && !p->mount.active))
            p->wings = wing;
        p->wings_logic = wing;
        sim->player_equipped_wings[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)] = type; /* equippedWings Player.cs:12864 */
        tr_player_set_item_ref(sim, p, "equippedWings", item);
    }

    /* ItemLoader.UpdateAccessory: no ModItem. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (type == 5104 || type == 5105) {
        rc = apply_wilson_beard(sim, p, item, type);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (type == 576) {
        /* Player.cs:12876. Next(540) is drawn even when curMusic is 0. */
        if (tr_rng_next_max(&sim->main_rand, 540, 12876u) == 0
            && sim->world.cur_music > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED empty music box SetDefaults Player.cs:12876");
    }
    apply_music_box(sim, type);
    return TR_TICK_OK;
}

static int apply_equip_vanity(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              tr_ck_value_t *item, int hide)
{
    int32_t type = 0;
    int32_t wing = 0;
    int rc;

    /* Player.ApplyEquipVanity Player.cs:11793. */
    if (item_i32(item, "type", &type) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyEquipVanity type Player.cs:11795");
    if (item_i32(item, "wingSlot", &wing) != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "ApplyEquipVanity wingSlot Player.cs:11796");
    if (wing > 0)
        p->wings = wing;
    if (type == 861 || type == 3110 || type == 485) {
        p->hide_wolf = 0;
        p->force_werewolf = 1;
    }
    switch (type) {
    case 5452:
        p->remote_vision_for_drone = 1;
        break;
    case 3538:
        p->stardust_monolith_shader = 1;
        break;
    case 3537:
        p->nebula_monolith_shader = 1;
        break;
    case 3536:
        p->vortex_monolith_shader = 1;
        break;
    case 3539:
        p->solar_monolith_shader = 1;
        break;
    case 4318:
        p->moon_lord_monolith_shader = 1;
        break;
    case 4054:
        p->blood_moon_monolith_shader = 1;
        break;
    case 5345:
        p->can_see_invisible_blocks = 1;
        break;
    case 5347:
        p->shimmer_monolith_shader = 1;
        break;
    default:
        break;
    }
    if (type == 5113)
        p->dont_starve_shader = p->dont_starve_shader ? 0 : 1;
    if (((p->wet && !p->lava_wet
          && (!p->mount.active || (p->mount.type != 3 && p->mount.type != 50)))
         || !p->force_werewolf)
        && (type == 861 || type == 3110 || type == 497)) {
        p->hide_merman = 0;
        p->force_merman = 1;
    }
    if ((!p->mount.active || p->mount.type != 47) && (type == 4822 || type == 4874)) {
        int frc = boots_flames(sim, p); /* Player.cs 11842-11843 */
        (void)hide;
        if (frc != TR_TICK_OK)
            return frc;
    }
    if (sim->world.my_player == p->who_am_i)
        apply_music_box(sim, type);
    rc = update_boot_visuals(sim, p, type);
    if (rc != TR_TICK_OK)
        return rc;
    rc = update_fishing_bobber(p, type);
    if (rc != TR_TICK_OK)
        return rc;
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
    a0 = armor_at(p, player, 0);
    a1 = armor_at(p, player, 1);
    a2 = armor_at(p, player, 2);
    a10 = armor_at(p, player, 10);
    a11 = armor_at(p, player, 11);
    a12 = armor_at(p, player, 12);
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
    if ((p->were_wolf || p->force_werewolf) && !p->hide_wolf) {
        num3 = 20;
        num2 = 21;
        num = 38;
    }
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
    /* Player.FindBuffIndex Player.cs:3690. */
    if (type >= 0 && type < (int32_t)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0]))
        && p->buff_immune[type])
        return -1;
    for (i = 0; i < (int32_t)(sizeof(p->buff_type) / sizeof(p->buff_type[0])); i++) {
        if (p->buff_time[i] >= 1 && p->buff_type[i] == type)
            return (int)i;
    }
    return -1;
}


static int eyebrella_rain(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* DoEyebrellaRainEffect Player.cs:11858-11866 after Main.rand.Next(4)
     * == 0. Main.rain is not in the schema; Rain.NewRainForced (Rain.cs:121)
     * is taken to find a free slot (750 drops rarely fill up). */
    const tr_world_t *w = &sim->ck->world;
    float mount_offset = 0.0f;
    float vx;
    float vy;
    int32_t tx;
    int32_t ty;
    size_t id;
    int solid3;

    if (p->mount.active) {
        if (!tr_mount_supported(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED HeightOffsetHitboxCenter mount type %d Player.cs:2241",
                                    (int)p->mount.type);
        mount_offset = (float)tr_mount_player_offset_hitbox(p);
    } else if (p->portable_stool_info.is_in_use) {
        mount_offset = (float)(p->portable_stool_info.height_boost
                               - p->portable_stool_info.visual_y_offset);
    }
    /* MountedCenter - (0, height * 0.5) + ((NextFloat - 0.5) * (width + 18), -30). */
    vx = p->position.x + (float)(p->width / 2);
    vy = p->position.y + 21.0f + mount_offset;
    vy -= (float)p->height * 0.5f;
    vx += (-0.5f + (float)tr_rng_next_double(&sim->main_rand, 11858u))
        * (float)(p->width + 18);
    vy += -30.0f;
    tx = (int32_t)(vx / 16.0f);
    ty = (int32_t)(vy / 16.0f);
    /* WorldGen.InWorld(x, y) fluff 0. */
    if (tx < 0 || ty < 0 || tx >= sim->world.max_tiles_x || ty >= sim->world.max_tiles_y)
        return TR_TICK_OK;
    if (!w->state || tx >= w->width || ty >= w->height)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "eyebrella tile %d,%d", (int)tx, (int)ty);
    id = tr_tile_id(w, tx, ty);
    /* WorldGen.SolidTile3 WorldGen.cs:52120. */
    solid3 = 0;
    if ((w->state[id].bits & TR_STATE_ACTIVE) && !(w->state[id].bits & TR_STATE_ACTUATED)) {
        uint16_t t = w->tile_type[id];
        if (t < 699 && sim->world.tile_solid[t])
            solid3 = !sim->world.tile_solid_top[t];
    }
    if (solid3 || (w->liquid && w->liquid[id].amount > 0))
        return TR_TICK_OK;
    /* Rain.NewRainForced Rain.cs:121-150: scale roll, then the type roll for
     * vanilla water styles (Main.maxLiquidTypes 15). */
    (void)tr_rng_next_range(&sim->main_rand, -20, 21, 138u);
    if (sim->world.water_style < 15)
        (void)tr_rng_next_max(&sim->main_rand, 3, 149u);
    return TR_TICK_OK;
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

    type = (p->selected_item >= 0 && p->selected_item < 59) ? p->inventory[p->selected_item].type : 0;
    if (type == 277 && (!p->mount.active || !tr_mount_is_cart(p->mount.type)))
        p->trident = 1;

    flag = 0;
    for (k = 0; k < 58; k++) {
        type = p->inventory[k].type;
        /* ItemLoader.UpdateInventory: no ModItem. */
        refresh_info_accs(p, type);
        refresh_mech_accs(p, type);
        if (type == 4743)
            p->has_football = 1;
        if (type == 4131)
            flag = 1;
    }
    type = p->inventory[58].type;
    if (type == 4743)
        p->has_football = 1;

    for (k = 0; k < 10; k++) {
        item = armor_at(p, player, k);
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
        int32_t l;
        int32_t type2 = 0;

        /* Player.UpdateEquips void vault Player.cs:10533. */
        for (l = 0; l < 40; l++) {
            type2 = p->bank4_item[l].type;
            if (!tr_item_sets_works_in_void_bag(type2))
                continue;
            /* ItemLoader.UpdateInventory: no ModItem. */
            refresh_info_accs(p, type2);
            refresh_mech_accs(p, type2);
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
        item = armor_at(p, player, m);
        hide = 0;
        if (m >= 0 && m < 10)
            hide = p->hide_visible_accessory[m] ? 1 : 0;
        rc = apply_equip_functional(sim, p, slot, item, hide);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* PlayerLoader.UpdateEquips: no ModPlayer. */
    if (p->kb_glove) /* GetKnockback(Melee) *= 2f, Player.cs:10559-10560. */
        tr_player_knockback_mul(sim, p, 2, 2.0f);
    if (p->acc_fishing_bobber)
        p->fishing_skill += 10;
    if (p->sky_stone_effects) {
        p->life_regen += 2;
        tr_player_defense_add(sim, p, 4); /* Player.cs:10567 */
        tr_player_attack_speed_add(sim, p, 2, 0.1f); /* meleeSpeed Player.cs:10568 */
        tr_player_crit_add(sim, p, 1, 2.0f); /* allCrit Player.cs:10570 */
        tr_player_damage_add(sim, p, 1, 0.1f); /* allDamage Player.cs:10569 */
        p->pick_speed -= 0.15f;
        tr_player_knockback_base_add(sim, p, 6, 0.5f); /* minionKB Player.cs:10583 */
    }
    if (p->dd2_accessory) {
        tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage Player.cs:10587 */
        p->max_turrets++;
    }

    for (num = 13; num < 20; num++) {
        if (!slot_unlocked(sim, p, num))
            continue;
        item = armor_at(p, player, num);
        rc = apply_equip_vanity(sim, p, item, 0);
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
    /* Player.cs 10611: a clock in the last VisualScanArea (world lane). */
    {
        tr_scene_env_t env;
        if (p->who_am_i == sim->world.my_player && tr_scene_env_get(sim, &env)
            && env.has_clock && p->acc_watch < 3)
            p->acc_watch++;
    }
    {
        int32_t create_tile = 0;

        create_tile = (p->selected_item >= 0 && p->selected_item < 59)
            ? p->inventory[p->selected_item].create_tile : -1;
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
    if (!p->acc_dream_catcher && p->dps_started) {
        p->dps_started = 0;
        p->dps_end.ticks = k_calendar_ticks;
        p->dps_end.kind = TR_DATETIME_KIND_LOCAL;
    }
    type = (p->selected_item >= 0 && p->selected_item < 59) ? p->inventory[p->selected_item].type : 0;
    if (type == 4760 && p->owned_projectile_counts[866] < 1)
        p->has_raisable_shield = 1;

    {
        int32_t t0 = 0;
        int32_t t10 = 0;
        item = armor_at(p, player, 0);
        if (item_i32(item, "type", &t0) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[0].type Player.cs:10648");
        item = armor_at(p, player, 10);
        if (item_i32(item, "type", &t10) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "armor[10].type Player.cs:10648");
        if (t0 == 5101 || t10 == 5101) {
            /* DoEyebrellaRainEffect Player.cs:11854. dedServ returns
             * before Main.rand. */
            if (!(sim->world.net_mode == 2 || sim->world.ded_serv)
                && tr_rng_next_max(&sim->main_rand, 4, 11856u) == 0) {
                int rc_rain = eyebrella_rain(sim, p);
                if (rc_rain != TR_TICK_OK)
                    return rc_rain;
            }
            p->eyebrella_cloud = 1;
        }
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
    int32_t i;
    char buf[384];
    const char *key_dir;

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

    if (p->body == 67 && p->legs == 56 && p->head >= 103 && p->head <= 105) {
        rc = intern_set_bonus(sim, p, "Not moving puts you in stealth,\nincreasing ranged ability and reducing chance for enemies to target you");
        if (rc != TR_TICK_OK)
            return rc;
        p->shroomite_stealth = 1;
    }
    if ((p->head == 52 && p->body == 32 && p->legs == 31)
        || (p->head == 53 && p->body == 33 && p->legs == 32)
        || (p->head == 54 && p->body == 34 && p->legs == 33)
        || (p->head == 55 && p->body == 35 && p->legs == 34)
        || (p->head == 71 && p->body == 47 && p->legs == 43)
        || (p->head == 166 && p->body == 173 && p->legs == 108)
        || (p->head == 167 && p->body == 174 && p->legs == 109)) {
        rc = intern_set_bonus(sim, p, "1 defense");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_defense_add(sim, p, 1); /* Player.cs:13274 */
    }
    if (p->head == 278 && p->body == 246 && p->legs == 234) {
        rc = intern_set_bonus(sim, p, "Reduces damage from touching lava");
        if (rc != TR_TICK_OK)
            return rc;
        p->ash_wood_bonus = 1;
    }
    if ((p->head == 1 && p->body == 1 && p->legs == 1)
        || ((p->head == 72 || p->head == 2) && p->body == 2 && p->legs == 2)
        || (p->head == 47 && p->body == 28 && p->legs == 27)) {
        rc = intern_set_bonus(sim, p, "2 defense");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_defense_add(sim, p, 2); /* Player.cs:13284 */
    }
    if ((p->head == 3 && p->body == 3 && p->legs == 3)
        || ((p->head == 73 || p->head == 4) && p->body == 4 && p->legs == 4)
        || (p->head == 48 && p->body == 29 && p->legs == 28)
        || (p->head == 49 && p->body == 30 && p->legs == 29)) {
        rc = intern_set_bonus(sim, p, "3 defense");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_defense_add(sim, p, 3); /* Player.cs:13289 */
    }
    if (p->head == 50 && p->body == 31 && p->legs == 30) {
        rc = intern_set_bonus(sim, p, "4 defense");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_defense_add(sim, p, 4); /* Player.cs:13294 */
    }
    if (p->head == 112 && p->body == 75 && p->legs == 64) {
        rc = intern_set_bonus(sim, p, "10% increased damage");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 1, 0.1f); /* allDamage += 0.1f Player.cs:13299 */
    }
    if (p->head == 180 && p->body == 182 && p->legs == 122) {
        rc = intern_set_bonus(sim, p, "Grants immunity to knockback");
        if (rc != TR_TICK_OK)
            return rc;
        p->no_knockback = 1;
    }
    if (p->head == 22 && p->body == 14 && p->legs == 14) {
        rc = intern_set_bonus(sim, p, "20% increased movement speed");
        if (rc != TR_TICK_OK)
            return rc;
        p->move_speed += 0.2f;
    }
    if (p->head == 188 && p->body == 189 && p->legs == 129) {
        rc = intern_set_bonus(sim, p, "20% chance to save ammo");
        if (rc != TR_TICK_OK)
            return rc;
        p->ammo_cost80 = 1;
    }
    if ((p->head == 75 || p->head == 7) && p->body == 7 && p->legs == 7) {
        rc = intern_set_bonus(sim, p, "10% increased ranged critical strike chance");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_crit_add(sim, p, 4, 10.0f); /* rangedCrit Player.cs:13325 */
    }

    /* Player.UpdateArmorSets Player.cs 13328-13368 (BeetleDamage). */
    if (p->head == 157 && p->body == 105 && p->legs == 98) {
        int32_t num = 0;
        int32_t num2 = 400;
        int32_t num3 = 1200;
        int32_t num4 = 3600;

        rc = intern_set_bonus(sim, p, "Beetles increase your melee damage and speed");
        if (rc != TR_TICK_OK)
            return rc;
        p->beetle_offense = 1;
        p->beetle_counter -= 3.0f;
        p->beetle_counter -= (float)(p->beetle_countdown / 20);
        p->beetle_countdown++;
        if (p->beetle_counter < 0.0f)
            p->beetle_counter = 0.0f;
        if (p->beetle_counter > (float)(num2 + num3 + num4 + num3))
            p->beetle_counter = (float)(num2 + num3 + num4 + num3);
        if (p->beetle_counter > (float)(num2 + num3 + num4)) {
            rc = tr_player_add_buff(sim, p, 100, 5, 0);
            if (rc != TR_TICK_OK)
                return rc;
            num = 3;
        } else if (p->beetle_counter > (float)(num2 + num3)) {
            rc = tr_player_add_buff(sim, p, 99, 5, 0);
            if (rc != TR_TICK_OK)
                return rc;
            num = 2;
        } else if (p->beetle_counter > (float)num2) {
            rc = tr_player_add_buff(sim, p, 98, 5, 0);
            if (rc != TR_TICK_OK)
                return rc;
            num = 1;
        }
        if (num < p->beetle_orbs)
            p->beetle_countdown = 0;
        else if (num > p->beetle_orbs)
            p->beetle_counter += 200.0f;
        if (num != p->beetle_orbs && p->beetle_orbs > 0) {
            for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
                if (p->buff_type[i] >= 98 && p->buff_type[i] <= 100
                    && p->buff_type[i] != 97 + num)
                    tr_player_del_buff(p, i);
            }
        }
    } else if (p->head == 157 && p->body == 106 && p->legs == 98) {
        /* Player.UpdateArmorSets Player.cs 13369-13394 (BeetleDefense). */
        int32_t num5 = 180;

        rc = intern_set_bonus(sim, p, "Beetles protect you from damage");
        if (rc != TR_TICK_OK)
            return rc;
        p->beetle_defense = 1;
        p->beetle_counter += 1.0f;
        if (p->beetle_counter >= (float)num5) {
            if (p->beetle_orbs > 0 && p->beetle_orbs < 3) {
                for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
                    if (p->buff_type[i] >= 95 && p->buff_type[i] <= 96)
                        tr_player_del_buff(p, i);
                }
            }
            if (p->beetle_orbs < 3) {
                rc = tr_player_add_buff(sim, p, 95 + p->beetle_orbs, 5, 0);
                if (rc != TR_TICK_OK)
                    return rc;
                p->beetle_counter = 0.0f;
            } else {
                p->beetle_counter = (float)num5;
            }
        }
    }

    if (!p->beetle_defense && !p->beetle_offense) {
        p->beetle_counter = 0.0f;
    } else {
        int32_t l;
        int32_t m;

        p->beetle_frame_counter++;
        if (p->beetle_frame_counter >= 1) {
            p->beetle_frame_counter = 0;
            p->beetle_frame++;
            if (p->beetle_frame > 2)
                p->beetle_frame = 0;
        }
        for (l = p->beetle_orbs; l < 3; l++) {
            p->beetle_pos[l].x = 0.0f;
            p->beetle_pos[l].y = 0.0f;
        }
        for (m = 0; m < p->beetle_orbs; m++) {
            float x;
            float y;
            float num6;
            int32_t num7;
            int32_t num8;

            p->beetle_pos[m].x += p->beetle_vel[m].x;
            p->beetle_pos[m].y += p->beetle_vel[m].y;
            p->beetle_vel[m].x += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 13411u) * 0.005f;
            p->beetle_vel[m].y += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 13412u) * 0.005f;
            x = p->beetle_pos[m].x;
            y = p->beetle_pos[m].y;
            num6 = (float)sqrt((double)(x * x + y * y));
            if (num6 > 100.0f) {
                num6 = 20.0f / num6;
                x *= 0.0f - num6;
                y *= 0.0f - num6;
                num7 = 10;
                p->beetle_vel[m].x = (p->beetle_vel[m].x * (float)(num7 - 1) + x) / (float)num7;
                p->beetle_vel[m].y = (p->beetle_vel[m].y * (float)(num7 - 1) + y) / (float)num7;
            } else if (num6 > 30.0f) {
                num6 = 10.0f / num6;
                x *= 0.0f - num6;
                y *= 0.0f - num6;
                num8 = 20;
                p->beetle_vel[m].x = (p->beetle_vel[m].x * (float)(num8 - 1) + x) / (float)num8;
                p->beetle_vel[m].y = (p->beetle_vel[m].y * (float)(num8 - 1) + y) / (float)num8;
            }
            x = p->beetle_vel[m].x;
            y = p->beetle_vel[m].y;
            num6 = (float)sqrt((double)(x * x + y * y));
            if (num6 > 2.0f) {
                p->beetle_vel[m].x *= 0.9f;
                p->beetle_vel[m].y *= 0.9f;
            }
            p->beetle_pos[m].x -= p->velocity.x * 0.25f;
            p->beetle_pos[m].y -= p->velocity.y * 0.25f;
        }
    }

    if (p->head == 14 && ((p->body >= 58 && p->body <= 63) || p->body == 167 || p->body == 213)) {
        rc = intern_set_bonus(sim, p, "10% increased magic critical strike chance");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_crit_add(sim, p, 5, 10.0f); /* magicCrit Player.cs:13445 */
    }
    if (p->head == 159 && ((p->body >= 58 && p->body <= 63) || p->body == 167 || p->body == 213)) {
        rc = intern_set_bonus(sim, p, "Increases maximum mana by 60");
        if (rc != TR_TICK_OK)
            return rc;
        p->stat_mana_max2 += 60;
    }
    if ((p->head == 5 || p->head == 74) && (p->body == 5 || p->body == 48)
        && (p->legs == 5 || p->legs == 44)) {
        rc = intern_set_bonus(sim, p, "Increased movement speed and acceleration");
        if (rc != TR_TICK_OK)
            return rc;
        p->shadow_armor = 1;
    }
    if (p->head == 57 && p->body == 37 && p->legs == 35) {
        rc = intern_set_bonus(sim, p, "Greatly increased life regen");
        if (rc != TR_TICK_OK)
            return rc;
        p->crimson_regen = 1;
    }
    if (p->head == 101 && p->body == 66 && p->legs == 55) {
        rc = intern_set_bonus(sim, p, "Reduces Magic damage by 40% and converts it to healing force\nMagic damage done to enemies heals the player with lowest health");
        if (rc != TR_TICK_OK)
            return rc;
        p->ghost_heal = 1;
        tr_player_damage_add(sim, p, 5, -0.4f); /* magicDamage -= 0.4f Player.cs:13467 */
    }
    if (p->head == 156 && p->body == 66 && p->legs == 55) {
        rc = intern_set_bonus(sim, p, "Magic damage done will hurt extra nearby enemies");
        if (rc != TR_TICK_OK)
            return rc;
        p->ghost_hurt = 1;
    }
    if (p->head == 6 && p->body == 6 && p->legs == 6) {
        rc = intern_set_bonus(sim, p, "Space Gun costs 0 mana");
        if (rc != TR_TICK_OK)
            return rc;
        p->space_gun = 1;
    }
    if (p->head == 46 && p->body == 27 && p->legs == 26) {
        rc = intern_set_bonus(sim, p, "Melee and ranged attacks cause frostburn\nIncreases melee and ranged damage by 10%");
        if (rc != TR_TICK_OK)
            return rc;
        p->frost_burn = 1;
        tr_player_damage_add(sim, p, 2, 0.1f); /* meleeDamage += 0.1f Player.cs:13479 */
        tr_player_damage_add(sim, p, 4, 0.1f); /* rangedDamage += 0.1f Player.cs:13480 */
    }
    if ((p->head == 76 || p->head == 8) && (p->body == 49 || p->body == 8)
        && (p->legs == 45 || p->legs == 8)) {
        rc = intern_set_bonus(sim, p, "16% reduced mana costs");
        if (rc != TR_TICK_OK)
            return rc;
        p->mana_cost -= 0.16f;
    }
    if (p->head == 9 && p->body == 9 && p->legs == 9) {
        rc = intern_set_bonus(sim, p, "10% extra melee damage,\nCannot be set on fire");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 2, 0.1f); /* meleeDamage += 0.1f Player.cs:13493 */
        if (24 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[24] = 1;
    }
    if ((p->head == 58 || p->head == 77) && (p->body == 38 || p->body == 50)
        && (p->legs == 36 || p->legs == 46)) {
        rc = intern_set_bonus(sim, p, "Cannot be frozen or chilled");
        if (rc != TR_TICK_OK)
            return rc;
        if (46 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[46] = 1;
        if (47 < (int)(sizeof(p->buff_immune) / sizeof(p->buff_immune[0])))
            p->buff_immune[47] = 1;
    }
    if (p->head == 11 && p->body == 20 && p->legs == 19) {
        rc = intern_set_bonus(sim, p, "10% increased mining speed");
        if (rc != TR_TICK_OK)
            return rc;
        p->pick_speed -= 0.1f;
    }
    if (p->head == 216 && p->body == 20 && p->legs == 19) {
        rc = intern_set_bonus(sim, p, "10% increased mining speed");
        if (rc != TR_TICK_OK)
            return rc;
        p->pick_speed -= 0.1f;
    }
    if (p->head == 78 && p->body == 51 && p->legs == 47) {
        rc = intern_set_bonus(sim, p, "Summons a powerful leaf crystal to shoot at nearby enemies\nReduces damage taken by 5%");
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_add_buff(sim, p, 60, 18000, 0);
        if (rc != TR_TICK_OK)
            return rc;
        p->endurance += 0.05f;
    } else if ((p->head == 80 || p->head == 79) && p->body == 51 && p->legs == 47) {
        rc = intern_set_bonus(sim, p, "Summons a powerful leaf crystal to shoot at nearby enemies");
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_add_buff(sim, p, 60, 18000, 0);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (p->crystal_leaf) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] == 60)
                tr_player_del_buff(p, i);
        }
    }
    if (p->head == 161 && p->body == 169 && p->legs == 104) {
        rc = intern_set_bonus(sim, p, "Decreased enemy spawn rate");
        if (rc != TR_TICK_OK)
            return rc;
        p->angler_set_spawn_reduction = 1;
    }
    if (p->head == 70 && p->body == 46 && p->legs == 42) {
        rc = intern_set_bonus(sim, p, "Attackers take damage from the cactus spines");
        if (rc != TR_TICK_OK)
            return rc;
        p->cactus_thorns = 1;
    }
    if (p->head == 99 && p->body == 65 && p->legs == 54) {
        rc = intern_set_bonus(sim, p, "Attackers also take double damage\nReduces damage taken by 15%");
        if (rc != TR_TICK_OK)
            return rc;
        p->endurance += 0.15f;
        p->thorns = 1.0f;
        p->turtle_thorns = 1;
    }
    if (p->body == 17 && p->legs == 16) {
        if (p->head == 29) {
            rc = intern_set_bonus(sim, p, "14% reduced mana costs");
            if (rc != TR_TICK_OK)
                return rc;
            p->mana_cost -= 0.14f;
        } else if (p->head == 30) {
            rc = intern_set_bonus(sim, p, "15% increased melee speed");
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_attack_speed_add(sim, p, 2, 0.15f); /* meleeSpeed Player.cs:13553 */
        } else if (p->head == 31) {
            rc = intern_set_bonus(sim, p, "20% chance to save ammo");
            if (rc != TR_TICK_OK)
                return rc;
            p->ammo_cost80 = 1;
        }
    }
    if (p->body == 18 && p->legs == 17) {
        if (p->head == 32) {
            rc = intern_set_bonus(sim, p, "17% reduced mana costs");
            if (rc != TR_TICK_OK)
                return rc;
            p->mana_cost -= 0.17f;
        } else if (p->head == 33) {
            rc = intern_set_bonus(sim, p, "10% increased melee critical strike chance");
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_crit_add(sim, p, 2, 10.0f); /* meleeCrit Player.cs:13568 */
        } else if (p->head == 34) {
            rc = intern_set_bonus(sim, p, "20% chance to save ammo");
            if (rc != TR_TICK_OK)
                return rc;
            p->ammo_cost80 = 1;
        }
    }
    if (p->body == 19 && p->legs == 18) {
        if (p->head == 35) {
            rc = intern_set_bonus(sim, p, "19% reduced mana costs");
            if (rc != TR_TICK_OK)
                return rc;
            p->mana_cost -= 0.19f;
        } else if (p->head == 36) {
            rc = intern_set_bonus(sim, p, "20% increased melee and movement speed");
            if (rc != TR_TICK_OK)
                return rc;
            tr_player_attack_speed_add(sim, p, 2, 0.2f); /* meleeSpeed Player.cs:13583 */
            p->move_speed += 0.2f;
        } else if (p->head == 37) {
            rc = intern_set_bonus(sim, p, "25% chance to save ammo");
            if (rc != TR_TICK_OK)
                return rc;
            p->ammo_cost75 = 1;
        }
    }
    if (p->body == 54 && p->legs == 49 && (p->head == 83 || p->head == 84 || p->head == 85)) {
        rc = intern_set_bonus(sim, p, "Greatly increases life regeneration after striking an enemy");
        if (rc != TR_TICK_OK)
            return rc;
        p->on_hit_regen = 1;
    }
    if (p->body == 55 && p->legs == 50 && (p->head == 86 || p->head == 87 || p->head == 88)) {
        rc = intern_set_bonus(sim, p, "Flower petals will fall on your target for extra damage");
        if (rc != TR_TICK_OK)
            return rc;
        p->on_hit_petal = 1;
    }
    if (p->body == 56 && p->legs == 51) {
        int flag = 0;
        if (p->head == 91 || p->head == 89 || p->head == 90) {
            rc = intern_set_bonus(sim, p, "Attacking generates a defensive barrier of titanium shards");
            if (rc != TR_TICK_OK)
                return rc;
            flag = 1;
        }
        if (flag)
            p->on_hit_titanium_storm = 1;
    }
    if ((p->body == 24 || p->body == 229) && (p->legs == 23 || p->legs == 212)
        && (p->head == 42 || p->head == 41 || p->head == 43 || p->head == 254
            || p->head == 257 || p->head == 256 || p->head == 255 || p->head == 258)) {
        if (p->head == 254 || p->head == 258) {
            rc = intern_set_bonus(sim, p, "Become immune after striking an enemy,\nand increases your max number of minions by 2");
            if (rc != TR_TICK_OK)
                return rc;
            p->max_minions += 2;
        } else {
            rc = intern_set_bonus(sim, p, "Become immune after striking an enemy");
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->on_hit_dodge = 1;
    }
    if (p->head == 261 && p->body == 230 && p->legs == 213) {
        rc = intern_set_bonus(sim, p, "Allows the ability to dash\n10% increased damage and critical strike chance");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 1, 0.1f); /* allDamage += 0.1f Player.cs:13635 */
        tr_player_crit_add(sim, p, 1, 10.0f); /* allCrit Player.cs:13636 */
        p->dash_type = 5;
    }
    if (p->head == 82 && p->body == 53 && p->legs == 48) {
        rc = intern_set_bonus(sim, p, "Increases your max number of minions\nIncreases whip range by 20%");
        if (rc != TR_TICK_OK)
            return rc;
        p->max_minions++;
        p->whip_range_multiplier += 0.2f;
    }
    if (p->head == 134 && p->body == 95 && p->legs == 79) {
        rc = intern_set_bonus(sim, p, "Increases summon damage by 25%");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 6, 0.25f); /* minionDamage += 0.25f Player.cs:13657 */
    }
    if (p->head == 160 && p->body == 168 && p->legs == 103) {
        rc = intern_set_bonus(sim, p, "Increases summon damage by 10%");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 6, 0.1f); /* minionDamage += 0.1f Player.cs:13662; AchievementsHelper is presentation */
    }
    if (p->head == 162 && p->body == 170 && p->legs == 105) {
        rc = intern_set_bonus(sim, p, "Increases summon damage by 12%");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 6, 0.12f); /* minionDamage += 0.12f Player.cs:13669 */
    }

    if (p->head == 171 && p->body == 177 && p->legs == 112) {
        int32_t num9 = 180;
        int32_t num12;
        int32_t num13;
        int flag2;

        p->endurance += 0.12f;
        p->set_solar = 1;
        rc = intern_set_bonus(sim, p, "Solar shields charge over time to protect you & let you dash\nA charge is used to damage enemies you touch\nConsumed charges explode & damage enemies");
        if (rc != TR_TICK_OK)
            return rc;
        p->solar_counter++;
        if (p->solar_counter >= num9) {
            if (p->solar_shields > 0 && p->solar_shields < 3) {
                for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
                    if (p->buff_type[i] >= 170 && p->buff_type[i] <= 171)
                        tr_player_del_buff(p, i);
                }
            }
            if (p->solar_shields < 3) {
                rc = tr_player_add_buff(sim, p, 170 + p->solar_shields, 5, 0);
                if (rc != TR_TICK_OK)
                    return rc;
                for (i = 0; i < 16; i++) {
                    /* Player.cs:13688-13695; shader = ArmorSetDye() draws
                     * Next(3) even for the Main.dust[6000] dummy. */
                    int32_t ds = 6000;
                    rc = tr_npc_dust_new(sim, p->position.x, p->position.y, p->width,
                                         p->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.7f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 5.0f, 5.0f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    (void)tr_rng_next_max(&sim->main_rand, 3, 8056u);
                }
                p->solar_counter = 0;
            } else {
                p->solar_counter = num9;
            }
        }
        for (num12 = p->solar_shields; num12 < 3; num12++) {
            p->solar_shield_pos[num12].x = 0.0f;
            p->solar_shield_pos[num12].y = 0.0f;
        }
        for (num13 = 0; num13 < p->solar_shields; num13++) {
            float ang;
            float vx;
            float vy;

            p->solar_shield_pos[num13].x += p->solar_shield_vel[num13].x;
            p->solar_shield_pos[num13].y += p->solar_shield_vel[num13].y;
            ang = (float)p->misc_counter / 100.0f * ((float)3.14159265358979323846 * 2.0f)
                + (float)num13 * ((float)3.14159265358979323846 * 2.0f / (float)p->solar_shields);
            vx = (float)cos((double)ang) * 6.0f;
            vy = (float)sin((double)ang) * 6.0f;
            vx = (float)(p->direction * 20);
            if (p->mount.active && p->mount.type == 52)
                vx = (float)(p->direction * 50);
            p->solar_shield_vel[num13].x = (vx - p->solar_shield_pos[num13].x) * 0.2f;
            p->solar_shield_vel[num13].y = (vy - p->solar_shield_pos[num13].y) * 0.2f;
        }
        if (p->dash_delay >= 0) {
            p->solar_dashing = 0;
            p->solar_dash_consumed_flare = 0;
        }
        flag2 = p->solar_dashing && p->dash_delay < 0;
        if (p->solar_shields > 0 || flag2)
            p->dash_type = 3;
    } else {
        p->solar_counter = 0;
    }

    if (p->head == 169 && p->body == 175 && p->legs == 110) {
        p->set_vortex = 1;
        key_dir = sim->world.reversed_up_down_armor_set_bonuses ? "UP" : "DOWN";
        snprintf(buf, sizeof(buf),
                 "Double tap %s to toggle stealth,\nincreasing ranged ability and reducing chance for enemies to target you but slowing movement speed",
                 key_dir);
        rc = intern_set_bonus(sim, p, buf);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        p->vortex_stealth_active = 0;
    }

    if (p->head == 170 && p->body == 176 && p->legs == 111) {
        if (p->nebula_cd > 0)
            p->nebula_cd--;
        p->set_nebula = 1;
        rc = intern_set_bonus(sim, p, "Magic damage has a chance to spawn buff boosters,\npick boosters up to get stacking buffs");
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (p->head == 189 && p->body == 190 && p->legs == 130) {
        key_dir = sim->world.reversed_up_down_armor_set_bonuses ? "UP" : "DOWN";
        (void)key_dir;
        rc = intern_set_bonus(sim, p, "A stardust guardian will protect you from nearby enemies");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_stardust = 1;
        if (p->who_am_i == sim->world.my_player) {
            if (find_buff_index(p, 187) == -1) {
                rc = tr_player_add_buff(sim, p, 187, 3600, 0);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (p->owned_projectile_counts[623] < 1) {
                /* Player.cs 13754-13758: num14 = 10 knockback, num15 = 30
                 * damage, velocity (0, -1), then originalDamage = num15. */
                int32_t gslot = -1;
                rc = tr_projectile_new(sim,
                                       p->position.x + (float)(p->width / 2),
                                       p->position.y + (float)(p->height / 2),
                                       0.0f, -1.0f, 623, 30, 10.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                       &gslot);
                if (rc != TR_TICK_OK)
                    return rc;
                sim->projectiles[gslot].original_damage = 30;
            }
        }
    } else if (find_buff_index(p, 187) != -1) {
        tr_player_del_buff(p, find_buff_index(p, 187));
    }

    if (p->head == 200 && p->body == 198 && p->legs == 142) {
        int32_t n656 = 0;
        int32_t pi;

        key_dir = sim->world.reversed_up_down_armor_set_bonuses ? "UP" : "DOWN";
        snprintf(buf, sizeof(buf),
                 "Double tap %s to call an ancient storm to the cursor location",
                 key_dir);
        rc = intern_set_bonus(sim, p, buf);
        if (rc != TR_TICK_OK)
            return rc;
        p->set_forbidden = 1;
        /* UpdateForbiddenSetLock Player.cs:47301. */
        for (pi = 0; pi < sim->projectile_count && pi < TR_TICK_SIM_PROJECTILE_CAP; pi++) {
            if (sim->projectiles[pi].active && sim->projectiles[pi].type == 656
                && sim->projectiles[pi].owner == p->who_am_i)
                n656++;
        }
        p->set_forbidden_cooldown_locked = n656 > 1 ? 1 : 0;
        /* Player.cs 13770. */
        rc = tr_light_add_center(sim, p->position.x, p->position.y, p->width, p->height, 0.8f,
                                 0.7f, 0.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->head == 204 && p->body == 201 && p->legs == 145) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nBallista pierces more targets and panics when you take damage");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_squire_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 203 && p->body == 200 && p->legs == 144) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nFlameburst field of view and range are dramatically increased");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_apprentice_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 205 && p->body == 202 && (p->legs == 147 || p->legs == 146)) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nExplosive Traps recharge faster and oil enemies\nSet oiled enemies on fire for extra damage");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_huntress_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 206 && p->body == 203 && p->legs == 148) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nLightning Aura can now crit and strikes faster");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_monk_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 210 && p->body == 204 && p->legs == 152) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nGreatly enhances Ballista effectiveness");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_squire_t3 = 1;
        p->set_squire_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 211 && p->body == 205 && p->legs == 153) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nGreatly enhances Flameburst effectiveness");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_apprentice_t3 = 1;
        p->set_apprentice_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 212 && p->body == 206 && (p->legs == 154 || p->legs == 155)) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nGreatly enhances Explosive Traps effectiveness");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_huntress_t3 = 1;
        p->set_huntress_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 213 && p->body == 207 && p->legs == 156) {
        rc = intern_set_bonus(sim, p, "Increases your max number of sentries\nGreatly enhances Lightning Aura effectiveness");
        if (rc != TR_TICK_OK)
            return rc;
        p->set_monk_t3 = 1;
        p->set_monk_t2 = 1;
        p->max_turrets++;
    }
    if (p->head == 185 && p->body == 187 && p->legs == 127) {
        rc = intern_set_bonus(sim, p, "Increases whip range by 30% and speed by 15%,\nIncreases summon damage by 15%");
        if (rc != TR_TICK_OK)
            return rc;
        tr_player_damage_add(sim, p, 6, 0.15f); /* minionDamage += 0.15f Player.cs:13827 */
        p->whip_range_multiplier += 0.3f;
        tr_player_attack_speed_add(sim, p, 7, 1.15f - 1.0f); /* summonerWeaponSpeedBonus += num17 - 1 Player.cs:13834 */
    }

    rc = apply_armor_sound_dust(sim, p, player, slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* ItemLoader.UpdateArmorSet: no ModItem. */
    return TR_TICK_OK;
}
