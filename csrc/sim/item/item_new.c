/* Item.NewItem_Inner and SetDefaults from the generated table.
 * Oracle: Item.cs 50475-50572, 48324-48561 (SetDefaults: the dump bakes in
 * the whole body, sellPrice tail, hook/drill timing, netID, deprecated
 * TurnToAir). */

#include "terraria/item/item.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/prefix.h"

#include <math.h>
#include <string.h>

enum { TR_ITEM_WORLD_MAX = 400, TR_PREFIX_CAP = 80 };

static float f32_from_bits(uint32_t bits)
{
    float v;
    memcpy(&v, &bits, sizeof(v));
    return v;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

/* Item field initializers plus Entity.direction = 1. Item.cs 36-694. */
void tr_item_construct_new(tr_tick_item_t *it)
{
    memset(it, 0, sizeof(*it));
    it->direction = 1;
    it->scale = 1.0f;
    it->fishing_pole = 1;
    it->tile_wand = -1;
    it->tooltip_context = -1;
    it->hair_dye = -1;
    it->own_ignore = -1;
    it->create_tile = -1;
    it->create_wall = -1;
    it->head_slot = -1;
    it->body_slot = -1;
    it->leg_slot = -1;
    it->hand_on_slot = -1;
    it->hand_off_slot = -1;
    it->back_slot = -1;
    it->front_slot = -1;
    it->shoe_slot = -1;
    it->waist_slot = -1;
    it->wing_slot = -1;
    it->shield_slot = -1;
    it->neck_slot = -1;
    it->face_slot = -1;
    it->balloon_slot = -1;
    it->beard_slot = -1;
    it->player_index_the_item_is_reserved_for = 255;
    it->mount_type = -1;
    it->shop_special_currency = -1;
    it->bestiary_notes = -1;
    it->name_override = -1;
    /* sellPrice field initializers. Item.cs 36-42. */
    it->shadow_orb_price = 75000;
    it->dungeon_price = 87500;
    it->queen_bee_price = 100000;
    it->hell_price = 125000;
    it->eclipse_price = 375000;
    it->eclipse_post_plantera_price = 500000;
    it->eclipse_mothron_price = 625000;
}

int tr_item_set_defaults_in_place(tr_tick_sim_t *sim, tr_tick_item_t *it, uint32_t id)
{
    /* Item.SetDefaults on an existing Item (Item.cs): ResetStats and the
     * per-type tables rewrite the stats, while the Entity motion fields and
     * the world-item timers it never assigns keep their values. */
    tr_tick_item_t keep = *it;
    int rc = tr_item_apply_defaults(sim, it, id);
    if (rc != TR_TICK_OK)
        return rc;
    it->direction = keep.direction;
    it->entity_id = keep.entity_id;
    it->honey_wet = keep.honey_wet;
    it->old_direction = keep.old_direction;
    it->old_position = keep.old_position;
    it->old_velocity = keep.old_velocity;
    it->position = keep.position;
    it->shimmer_wet = keep.shimmer_wet;
    it->velocity = keep.velocity;
    it->who_am_i = keep.who_am_i;
    it->being_grabbed = keep.being_grabbed;
    it->keep_time = keep.keep_time;
    it->new_and_shiny = keep.new_and_shiny;
    it->no_grab_delay = keep.no_grab_delay;
    it->own_ignore = keep.own_ignore;
    it->own_time = keep.own_time;
    it->shimmer_time = keep.shimmer_time;
    it->shimmered = keep.shimmered;
    it->time_left_in_which_the_item_cannot_be_taken_by_enemies
        = keep.time_left_in_which_the_item_cannot_be_taken_by_enemies;
    it->time_since_item_spawned = keep.time_since_item_spawned;
    /* Type 0 has no SetDefaultsN arm and ResetStats never assigns the
     * Entity size, so an emptied slot keeps its width and height. Item.cs
     * 48351-48354. */
    if (id == 0) {
        it->width = keep.width;
        it->height = keep.height;
    }
    return TR_TICK_OK;
}

/* Item types SetDefaults'd during the run that carry TML auto-properties
 * skipped by the checkpoint schema (consumeAmmoOn{First,Last}ShotOnly: bit 0;
 * attackSpeedOnlyAffectsWeaponAnimation, Item.TML.cs 81 / 300-309: bit 1).
 * A restored item has those auto-properties false (LuminiteTickStep.cs 295-309
 * only repairs DamageType); only items freshly SetDefaults'd during the run
 * carry them. The table lives in the sim (tr_tick_sim_t.ammo_prop_fresh), not
 * in a process global, because it is per world: sims stepped on one thread or
 * many must not share it. Reset by tr_tick_sim_load. */
void tr_item_ammo_prop_fresh_reset(tr_tick_sim_t *sim)
{
    if (sim)
        memset(sim->ammo_prop_fresh, 0, sizeof(sim->ammo_prop_fresh));
}

int tr_item_ammo_prop_fresh(const tr_tick_sim_t *sim, int32_t type)
{
    if (!sim || type < 0 || type >= TR_ITEM_DEFAULTS_COUNT)
        return 0;
    return (sim->ammo_prop_fresh[type] & 1u) != 0;
}

int tr_item_attack_speed_only_fresh(const tr_tick_sim_t *sim, int32_t type)
{
    if (!sim || type < 0 || type >= TR_ITEM_DEFAULTS_COUNT)
        return 0;
    return (sim->ammo_prop_fresh[type] & 2u) != 0;
}

static int32_t item_hair_dye(uint32_t id)
{
    /* Item.cs:48387 fallback: hairDye = GameShaders.Hair.GetShaderIdFromItemId
     * (type). The hair shaders bind in DyeInitializer.cs:170-404 order
     * (HairShaderDataSet.cs:25 assigns ++_shaderDataCount): 3259 = 1, then
     * 1977..1986 = 2..11 and 2863 = 12. Non-dye types map to shader id 0 in
     * the C#; the port keeps those at the table's -1 (fail-closed) so the
     * ItemCheck use arm does not newly fire on recordings. Kept here, not in
     * the generated src/tables/item_defaults.c, which the generator rewrites. */
    if (id == 3259)
        return 1;
    if (id >= 1977 && id <= 1986)
        return (int32_t)(id - 1977) + 2;
    if (id == 2863)
        return 12;
    return tr_item_defaults_hair_dye(id);
}

int tr_item_apply_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, uint32_t id)
{
    if (sim && id < TR_ITEM_DEFAULTS_COUNT) {
        if (tr_item_defaults_consume_ammo_on_first_shot_only(id)
            || tr_item_defaults_consume_ammo_on_last_shot_only(id))
            sim->ammo_prop_fresh[id] |= 1u;
        if (tr_item_defaults_attack_speed_only_affects_weapon_animation(id))
            sim->ammo_prop_fresh[id] |= 2u;
    }
    /* Item.SetDefaults dump. Item.cs 48324. Prefix(0) is a no-op. */
    memset(it, 0, sizeof(*it));
    it->active = tr_item_defaults_active(id) ? 1 : 0;
    it->direction = tr_item_defaults_direction(id);
    it->entity_id = tr_item_defaults_entity_id(id);
    it->height = tr_item_defaults_height(id);
    it->honey_wet = tr_item_defaults_honey_wet(id) ? 1 : 0;
    it->lava_wet = tr_item_defaults_lava_wet(id) ? 1 : 0;
    it->old_direction = tr_item_defaults_old_direction(id);
    it->old_position.x = f32_from_bits(tr_item_defaults_old_position_x_bits(id));
    it->old_position.y = f32_from_bits(tr_item_defaults_old_position_y_bits(id));
    it->old_velocity.x = f32_from_bits(tr_item_defaults_old_velocity_x_bits(id));
    it->old_velocity.y = f32_from_bits(tr_item_defaults_old_velocity_y_bits(id));
    it->position.x = f32_from_bits(tr_item_defaults_position_x_bits(id));
    it->position.y = f32_from_bits(tr_item_defaults_position_y_bits(id));
    it->shimmer_wet = tr_item_defaults_shimmer_wet(id) ? 1 : 0;
    it->velocity.x = f32_from_bits(tr_item_defaults_velocity_x_bits(id));
    it->velocity.y = f32_from_bits(tr_item_defaults_velocity_y_bits(id));
    it->wet = tr_item_defaults_wet(id) ? 1 : 0;
    it->wet_count = (uint8_t)tr_item_defaults_wet_count(id);
    it->who_am_i = tr_item_defaults_who_am_i(id);
    it->width = tr_item_defaults_width(id);
    it->bestiary_notes = -1;
    it->dd2_summon = tr_item_defaults_dd2_summon(id) ? 1 : 0;
    it->armor_penetration = tr_item_defaults_armor_penetration(id);
    it->name_override = -1;
    it->accessory = tr_item_defaults_accessory(id) ? 1 : 0;
    it->alpha = tr_item_defaults_alpha(id);
    it->ammo = tr_item_defaults_ammo(id);
    it->auto_reuse = tr_item_defaults_auto_reuse(id) ? 1 : 0;
    it->axe = tr_item_defaults_axe(id);
    it->back_slot = tr_item_defaults_back_slot(id);
    it->bait = tr_item_defaults_bait(id);
    it->balloon_slot = tr_item_defaults_balloon_slot(id);
    it->beard_slot = tr_item_defaults_beard_slot(id);
    it->being_grabbed = tr_item_defaults_being_grabbed(id) ? 1 : 0;
    it->body_slot = tr_item_defaults_body_slot(id);
    it->buff_time = (int32_t)tr_item_defaults_buff_time(id);
    it->buff_type = tr_item_defaults_buff_type(id);
    it->buy = tr_item_defaults_buy(id) ? 1 : 0;
    it->buy_once = tr_item_defaults_buy_once(id) ? 1 : 0;
    it->cart_track = tr_item_defaults_cart_track(id) ? 1 : 0;
    it->channel = tr_item_defaults_channel(id) ? 1 : 0;
    it->chlorophyte_extractinator_consumable =
        tr_item_defaults_chlorophyte_extractinator_consumable(id) ? 1 : 0;
    it->color.r = (uint8_t)tr_item_defaults_color_r(id);
    it->color.g = (uint8_t)tr_item_defaults_color_g(id);
    it->color.b = (uint8_t)tr_item_defaults_color_b(id);
    it->color.a = (uint8_t)tr_item_defaults_color_a(id);
    it->consumable = tr_item_defaults_consumable(id) ? 1 : 0;
    it->create_tile = tr_item_defaults_create_tile(id);
    it->create_wall = tr_item_defaults_create_wall(id);
    it->crit = tr_item_defaults_crit(id);
    it->current_use_animation_compensation =
        tr_item_defaults_current_use_animation_compensation(id);
    it->damage = tr_item_defaults_damage(id);
    it->defense = tr_item_defaults_defense(id);
    it->dungeon_price = (int32_t)tr_item_defaults_dungeon_price(id);
    it->dye = tr_item_defaults_dye(id);
    it->eclipse_mothron_price = (int32_t)tr_item_defaults_eclipse_mothron_price(id);
    it->eclipse_post_plantera_price =
        (int32_t)tr_item_defaults_eclipse_post_plantera_price(id);
    it->eclipse_price = (int32_t)tr_item_defaults_eclipse_price(id);
    it->expert = tr_item_defaults_expert(id) ? 1 : 0;
    it->expert_only = tr_item_defaults_expert_only(id) ? 1 : 0;
    it->face_slot = tr_item_defaults_face_slot(id);
    it->favorited = tr_item_defaults_favorited(id) ? 1 : 0;
    it->fishing_pole = tr_item_defaults_fishing_pole(id);
    it->flame = tr_item_defaults_flame(id) ? 1 : 0;
    it->front_slot = tr_item_defaults_front_slot(id);
    it->glow_mask = tr_i32_to_i16(tr_item_defaults_glow_mask(id));
    it->hair_dye = item_hair_dye(id);
    it->hammer = tr_item_defaults_hammer(id);
    it->hand_off_slot = tr_item_defaults_hand_off_slot(id);
    it->hand_on_slot = tr_item_defaults_hand_on_slot(id);
    it->has_vanity_effects = tr_item_defaults_has_vanity_effects(id) ? 1 : 0;
    it->head_slot = tr_item_defaults_head_slot(id);
    it->heal_life = tr_item_defaults_heal_life(id);
    it->heal_mana = tr_item_defaults_heal_mana(id);
    it->hell_price = (int32_t)tr_item_defaults_hell_price(id);
    it->hold_style = tr_item_defaults_hold_style(id);
    it->instanced = tr_item_defaults_instanced(id) ? 1 : 0;
    it->keep_time = tr_item_defaults_keep_time(id);
    it->knock_back = f32_from_bits(tr_item_defaults_knock_back_bits(id));
    it->leg_slot = tr_item_defaults_leg_slot(id);
    it->life_regen = tr_item_defaults_life_regen(id);
    it->make_npc = tr_item_defaults_make_npc(id);
    it->mana = tr_item_defaults_mana(id);
    it->mana_increase = tr_item_defaults_mana_increase(id);
    it->master = tr_item_defaults_master(id) ? 1 : 0;
    it->master_only = tr_item_defaults_master_only(id) ? 1 : 0;
    it->material = tr_item_defaults_material(id) ? 1 : 0;
    it->max_stack = tr_item_defaults_max_stack(id);
    it->mech = tr_item_defaults_mech(id) ? 1 : 0;
    it->mount_type = tr_item_defaults_mount_type(id);
    it->neck_slot = tr_item_defaults_neck_slot(id);
    it->net_id = tr_item_defaults_net_id(id);
    it->new_and_shiny = tr_item_defaults_new_and_shiny(id) ? 1 : 0;
    it->no_grab_delay = tr_item_defaults_no_grab_delay(id);
    it->no_melee = tr_item_defaults_no_melee(id) ? 1 : 0;
    it->no_use_graphic = tr_item_defaults_no_use_graphic(id) ? 1 : 0;
    it->no_wet = tr_item_defaults_no_wet(id) ? 1 : 0;
    it->not_ammo = tr_item_defaults_not_ammo(id) ? 1 : 0;
    it->own_ignore = tr_item_defaults_own_ignore(id);
    it->own_time = tr_item_defaults_own_time(id);
    it->paint = (uint8_t)tr_item_defaults_paint(id);
    it->paint_coating = (uint8_t)tr_item_defaults_paint_coating(id);
    it->pick = tr_item_defaults_pick(id);
    it->place_style = tr_item_defaults_place_style(id);
    /* Item.cs 48332-48335: netMode 1/2 reserves for 255, else Main.myPlayer. */
    if (sim && sim->world.net_mode != 1 && sim->world.net_mode != 2)
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    else
        it->player_index_the_item_is_reserved_for =
            tr_item_defaults_player_index_the_item_is_reserved_for(id);
    it->potion = tr_item_defaults_potion(id) ? 1 : 0;
    it->prefix = tr_item_defaults_prefix(id);
    it->queen_bee_price = (int32_t)tr_item_defaults_queen_bee_price(id);
    it->quest_item = tr_item_defaults_quest_item(id) ? 1 : 0;
    it->rare = tr_item_defaults_rare(id);
    it->reuse_delay = tr_item_defaults_reuse_delay(id);
    it->scale = f32_from_bits(tr_item_defaults_scale_bits(id));
    it->sentry = tr_item_defaults_sentry(id) ? 1 : 0;
    it->shadow_orb_price = (int32_t)tr_item_defaults_shadow_orb_price(id);
    it->shield_slot = tr_item_defaults_shield_slot(id);
    it->shimmer_time = f32_from_bits(tr_item_defaults_shimmer_time_bits(id));
    it->shimmered = tr_item_defaults_shimmered(id) ? 1 : 0;
    it->shoe_slot = tr_item_defaults_shoe_slot(id);
    it->shoot = tr_item_defaults_shoot(id);
    it->shoot_speed = f32_from_bits(tr_item_defaults_shoot_speed_bits(id));
    it->shoots_every_use = tr_item_defaults_shoots_every_use(id) ? 1 : 0;
    it->shop_custom_price = 0;
    it->shop_special_currency = tr_item_defaults_shop_special_currency(id);
    it->social = tr_item_defaults_social(id) ? 1 : 0;
    it->stack = tr_item_defaults_stack(id);
    it->string_color = tr_item_defaults_string_color(id);
    it->tile_boost = tr_item_defaults_tile_boost(id);
    it->tile_wand = tr_item_defaults_tile_wand(id);
    it->time_left_in_which_the_item_cannot_be_taken_by_enemies =
        tr_item_defaults_time_left_in_which_the_item_cannot_be_taken_by_enemies(id);
    it->time_since_item_spawned = tr_item_defaults_time_since_item_spawned(id);
    it->time_since_the_item_has_been_reserved_for_someone =
        tr_item_defaults_time_since_the_item_has_been_reserved_for_someone(id);
    it->tooltip_context = tr_item_defaults_tooltip_context(id);
    it->type = tr_item_defaults_type(id);
    it->unique_stack = tr_item_defaults_unique_stack(id) ? 1 : 0;
    it->use_ammo = tr_item_defaults_use_ammo(id);
    it->use_animation = tr_item_defaults_use_animation(id);
    it->use_style = tr_item_defaults_use_style(id);
    it->use_time = tr_item_defaults_use_time(id);
    it->use_turn = tr_item_defaults_use_turn(id) ? 1 : 0;
    it->value = (int32_t)tr_item_defaults_value(id);
    it->vanity = tr_item_defaults_vanity(id) ? 1 : 0;
    it->waist_slot = tr_item_defaults_waist_slot(id);
    it->wing_slot = tr_item_defaults_wing_slot(id);
    it->worn_armor = tr_item_defaults_worn_armor(id) ? 1 : 0;
    return TR_TICK_OK;
}

/* Item.PickAnItemSlotToSpawnItemOn Item.cs 50575-50610. next_item is the
 * incoming slot (400 from NewItem_Inner) and is returned unchanged when
 * every search misses. */
static int pick_item_slot(tr_tick_sim_t *sim, int reverse_lookup,
                          int32_t next_item, int32_t *out_slot)
{
    int32_t start = 0;
    int32_t end = TR_ITEM_WORLD_MAX;
    int32_t step = 1;
    int32_t i;
    int found = 0;

    if (reverse_lookup) {
        /* Item.cs 50577-50580. */
        start = TR_ITEM_WORLD_MAX - 1;
        end = -1;
        step = -1;
    }
    for (i = start; i != end; i += step) {
        if (!sim->items[i].active
            && sim->world.time_item_slot_cannot_be_reused_for[i] == 0) {
            next_item = i;
            found = 1;
            break;
        }
    }
    if (!found) {
        /* Overflow eviction: oldest active item loses its slot. Item.cs
         * 50586-50594. */
        int32_t num4 = 0;

        for (i = 0; i < TR_ITEM_WORLD_MAX; i++) {
            if (sim->world.time_item_slot_cannot_be_reused_for[i] == 0
                && !sim->items[i].instanced
                && sim->items[i].time_since_item_spawned > num4) {
                num4 = sim->items[i].time_since_item_spawned;
                next_item = i;
                found = 1;
            }
        }
        if (!found) {
            /* No instanced-free candidate either: fall back to the oldest
             * slot ignoring instanced. Item.cs 50597-50604. */
            for (i = 0; i < TR_ITEM_WORLD_MAX; i++) {
                if (sim->items[i].time_since_item_spawned
                    - sim->world.time_item_slot_cannot_be_reused_for[i] > num4) {
                    num4 = sim->items[i].time_since_item_spawned
                        - sim->world.time_item_slot_cannot_be_reused_for[i];
                    next_item = i;
                }
            }
        }
    }
    *out_slot = next_item;
    return TR_TICK_OK;
}

int tr_item_set_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t type)
{
    if (!it)
        return TR_TICK_ERR_ARG;
    if (type < 0 || type >= TR_ITEM_DEFAULTS_COUNT)
        return TR_TICK_ERR_ARG;
    return tr_item_apply_defaults(sim, it, (uint32_t)type);
}

/* Item.netDefaults Item.cs 1686-1839: SetDefaults for netID -1 .. -48. */
static const int16_t k_net_id_types[48] = {
    3521, 3520, 3519, 3518, 3517, 3516, 3515, 3514, 3513, 3512, 3511, 3510,
    3509, 3508, 3507, 3506, 3505, 3504, 3764, 3765, 3766, 3767, 3768, 3769,
    3503, 3502, 3501, 3500, 3499, 3498, 3497, 3496, 3495, 3494, 3493, 3492,
    3491, 3490, 3489, 3488, 3487, 3486, 3485, 3484, 3483, 3482, 3481, 3480
};

int tr_item_net_defaults(tr_tick_sim_t *sim, tr_tick_item_t *it, int32_t type)
{
    if (!it)
        return TR_TICK_ERR_ARG;
    if (type < 0) {
        /* The switch has no default arm: an unknown netID keeps new Item(). */
        if (type < -48) {
            tr_item_construct_new(it);
            return TR_TICK_OK;
        }
        type = k_net_id_types[-type - 1];
    }
    return tr_item_set_defaults(sim, it, type);
}

static int new_item_inner(tr_tick_sim_t *sim, int32_t x, int32_t y,
                          int32_t width, int32_t height, int32_t type,
                          int32_t stack, int32_t pfix, int32_t *out_slot,
                          const tr_tick_item_t *clone)
{
    tr_tick_item_t *it;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t slot = 0;
    int32_t pick;
    int rc;

    /* Item.NewItem_Inner Item.cs 50476-50572. netMode 0 ignores the
     * noGrabDelay argument (it only feeds NetMessage on netMode 2).
     * Callers such as NPC loot write noGrabDelay = 100 after return. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.world_gen_gen) {
        if (out_slot)
            *out_slot = 0;
        return TR_TICK_OK;
    }
    if (sim->world.item_new_item_disabled) {
        if (out_slot)
            *out_slot = TR_ITEM_WORLD_MAX;
        return TR_TICK_OK;
    }
    if (type <= 0 || type >= TR_ITEM_DEFAULTS_COUNT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem type=%d Item.cs 50470",
                                (int)type);
    }
    if (sim->world.tenth_anniversary_world && (type == 58 || type == 184)) {
        /* Item.cs 50486-50500. */
        static const int32_t k_season_58[3] = { 1734, 1867, 58 };
        static const int32_t k_season_184[3] = { 1735, 1868, 184 };
        if (type == 58) {
            pick = tr_rng_next_max(&sim->main_rand, 3, 50488u);
            if (pick < 0)
                return (int)pick;
            type = k_season_58[pick];
        }
        if (type == 184) {
            pick = tr_rng_next_max(&sim->main_rand, 3, 50496u);
            if (pick < 0)
                return (int)pick;
            type = k_season_184[pick];
        }
    }
    if (sim->world.halloween) {
        /* Item.cs 50502-50508. */
        if (type == 58)
            type = 1734;
        if (type == 184)
            type = 1735;
    }
    if (sim->world.x_mas) {
        /* Item.cs 50510-50517. */
        if (type == 58)
            type = 1867;
        if (type == 184)
            type = 1868;
    }
    /* Item.cs 50513: the clone overload never takes the spawn cache. */
    if (!clone && sim->world.item_cached_item_spawns_by_type[type] != -1) {
        sim->world.item_cached_item_spawns_by_type[type] += stack;
        if (out_slot)
            *out_slot = TR_ITEM_WORLD_MAX;
        return TR_TICK_OK;
    }
    /* Item.cs 50525: Main.item[400] = new Item(). */
    tr_item_construct_new(&sim->items[TR_ITEM_WORLD_MAX]);
    /* Item.cs 50527-50529: netMode != 1 searches 0..399; num starts at 400. */
    rc = pick_item_slot(sim, 0, TR_ITEM_WORLD_MAX, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    sim->world.time_item_slot_cannot_be_reused_for[slot] = 0;
    /* Item.cs 50531: Main.item[num] = new Item() then SetDefaults, or
     * Item.cs 50532-50539: Main.item[num] = itemToClone.Clone() (the clone
     * keeps its own prefix, so SetDefaults and Prefix are skipped). */
    it = &sim->items[slot];
    if (clone) {
        *it = *clone;
        /* Item.cs 50536: Type = itemToClone.type undoes the season swaps. */
        type = clone->type;
    } else {
        tr_item_apply_defaults(sim, it, (uint32_t)type);
        /* Item.Prefix Item.cs 50542. Owned by prefix.c. */
        {
            int prc = tr_item_prefix(sim, it, pfix);
            if (prc != TR_TICK_OK)
                return prc;
        }
        it->stack = stack;
    }
    it->position.x = (float)(x + width / 2 - it->width / 2);
    it->position.y = (float)(y + height / 2 - it->height / 2);
    fill_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    it->wet = tr_collision_wet_collision(&ctx, pos, it->width, it->height)
        ? 1 : 0;
    /* WetCollision writes the Collision.honey / shimmer statics. Collision.cs
     * 1139-1178 (critters lane). */
    sim->world.collision_honey = ctx.honey ? 1u : 0u;
    sim->world.collision_shimmer = ctx.shimmer ? 1u : 0u;
    it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 50549u)
        * 0.1f;
    it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -40, -15, 50550u)
        * 0.1f;
    if (type == 859 || type == 4743) {
        it->velocity.x = 0.0f;
        it->velocity.y = 0.0f;
    }
    if (type == 520 || type == 521 || tr_item_sets_nebula_pickup(it->type)) {
        it->velocity.x = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 50555u)
            * 0.1f;
        it->velocity.y = (float)tr_rng_next_range(&sim->main_rand, -30, 31, 50556u)
            * 0.1f;
    }
    it->active = 1;
    it->time_since_item_spawned = tr_item_sets_overflow_protection_time_offset(type);
    sim->world.item_number_of_new_items++;
    /* ItemSlot.Options.HighlightNewItems defaults true. Item.cs 50562. */
    if (type >= 0 && !tr_item_sets_never_appears_as_new_in_inventory(type))
        it->new_and_shiny = 1;
    if (sim->world.net_mode == 0)
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
    if (slot + 1 > sim->item_count)
        sim->item_count = slot + 1;
    if (out_slot)
        *out_slot = slot;
    return TR_TICK_OK;
}

int tr_item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t pfix, int32_t *out_slot)
{
    return new_item_inner(sim, x, y, width, height, type, stack, pfix,
                          out_slot, NULL);
}

int tr_item_new_item_clone(tr_tick_sim_t *sim, int32_t x, int32_t y,
                           int32_t width, int32_t height,
                           const tr_tick_item_t *clone, int32_t *out_slot)
{
    return new_item_inner(sim, x, y, width, height, clone ? clone->type : 0,
                          clone ? clone->stack : 0, 0, out_slot, clone);
}
