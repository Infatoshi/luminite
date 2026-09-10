/* Item.NewItem_Inner and SetDefaults from the generated table.
 * Oracle: Item.cs 50475-50572, SetDefaults 48324. */

#include "terraria/item/item.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"

#include <math.h>
#include <string.h>

enum { TR_ITEM_WORLD_MAX = 400, TR_PREFIX_CAP = 80 };

static const int32_t k_pre_swords[] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 36, 37, 38, 53, 54,
    55, 39, 40, 56, 41, 57, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60,
    61, 81
};
static const int32_t k_pre_spears[] = {
    36, 37, 38, 53, 54, 55, 39, 40, 56, 41, 57, 59, 60, 61
};
static const int32_t k_pre_guns[] = {
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 58, 36, 37, 38, 53, 54, 55, 39,
    40, 56, 41, 57, 42, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 82
};
static const int32_t k_pre_magic[] = {
    26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 52, 36, 37, 38, 53, 54, 55, 39,
    40, 56, 41, 57, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 59, 60, 61, 83
};
static const int32_t k_pre_acc[] = {
    62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80
};
static const int32_t k_reduced[] = {
    7, 8, 9, 10, 11, 22, 23, 24, 29, 30, 31, 39, 40, 56, 41, 47, 48, 49
};

static int32_t cs_round_f(float x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double v = (double)x;
    double floor_v = floor(v);
    double diff = v - floor_v;
    int64_t n;

    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}

static int in_list(const int32_t *a, int n, int32_t v)
{
    int i;

    for (i = 0; i < n; i++) {
        if (a[i] == v)
            return 1;
    }
    return 0;
}

static void add_pre(int32_t *ids, int32_t *n, const int32_t *src, int src_n)
{
    int i;

    for (i = 0; i < src_n; i++) {
        if (!in_list(ids, *n, src[i]) && *n < TR_PREFIX_CAP)
            ids[(*n)++] = src[i];
    }
}

static int prefix_mults(int32_t pre, float *dmg, float *kb, float *spd,
                        float *size, float *sht, float *mcst, int32_t *crt)
{
    *dmg = 1.0f;
    *kb = 1.0f;
    *spd = 1.0f;
    *size = 1.0f;
    *sht = 1.0f;
    *mcst = 1.0f;
    *crt = 0;
    switch (pre) {
    case 1: *size = 1.12f; break;
    case 2: *size = 1.18f; break;
    case 3: *dmg = 1.05f; *crt = 2; *size = 1.05f; break;
    case 4: *dmg = 1.1f; *size = 1.1f; *kb = 1.1f; break;
    case 5: *dmg = 1.15f; break;
    case 6: *dmg = 1.1f; break;
    case 81: *kb = 1.15f; *dmg = 1.15f; *crt = 5; *spd = 0.9f; *size = 1.1f; break;
    case 7: *size = 0.82f; break;
    case 8: *kb = 0.85f; *dmg = 0.85f; *size = 0.87f; break;
    case 9: *size = 0.9f; break;
    case 10: *dmg = 0.85f; break;
    case 11: *spd = 1.1f; *kb = 0.9f; *size = 0.9f; break;
    case 12: *kb = 1.1f; *dmg = 1.05f; *size = 1.1f; *spd = 1.15f; break;
    case 13: *kb = 0.8f; *dmg = 0.9f; *size = 1.1f; break;
    case 14: *kb = 1.15f; *spd = 1.1f; break;
    case 15: *kb = 0.9f; *spd = 0.85f; break;
    case 16: *dmg = 1.1f; *crt = 3; break;
    case 17: *spd = 0.85f; *sht = 1.1f; break;
    case 18: *spd = 0.9f; *sht = 1.15f; break;
    case 19: *kb = 1.15f; *sht = 1.05f; break;
    case 20: *kb = 1.05f; *sht = 1.05f; *dmg = 1.1f; *spd = 0.95f; *crt = 2; break;
    case 21: *kb = 1.15f; *dmg = 1.1f; break;
    case 82: *kb = 1.15f; *dmg = 1.15f; *crt = 5; *spd = 0.9f; *sht = 1.1f; break;
    case 22: *kb = 0.9f; *sht = 0.9f; *dmg = 0.85f; break;
    case 23: *spd = 1.15f; *sht = 0.9f; break;
    case 24: *spd = 1.1f; *kb = 0.8f; break;
    case 25: *spd = 1.1f; *dmg = 1.15f; *crt = 1; break;
    case 58: *spd = 0.85f; *dmg = 0.85f; break;
    case 26: *mcst = 0.85f; *dmg = 1.1f; break;
    case 27: *mcst = 0.85f; break;
    case 28: *mcst = 0.85f; *dmg = 1.15f; *kb = 1.05f; break;
    case 83: *kb = 1.15f; *dmg = 1.15f; *crt = 5; *spd = 0.9f; *mcst = 0.9f; break;
    case 29: *mcst = 1.1f; break;
    case 30: *mcst = 1.2f; *dmg = 0.9f; break;
    case 31: *kb = 0.9f; *dmg = 0.9f; break;
    case 32: *mcst = 1.15f; *dmg = 1.1f; break;
    case 33: *mcst = 1.1f; *kb = 1.1f; *spd = 0.9f; break;
    case 34: *mcst = 0.9f; *kb = 1.1f; *spd = 1.1f; *dmg = 1.1f; break;
    case 35: *mcst = 1.2f; *dmg = 1.15f; *kb = 1.15f; break;
    case 52: *mcst = 0.9f; *dmg = 0.9f; *spd = 0.9f; break;
    case 84: *kb = 1.17f; *dmg = 1.17f; *crt = 8; break;
    case 36: *crt = 3; break;
    case 37: *dmg = 1.1f; *crt = 3; *kb = 1.1f; break;
    case 38: *kb = 1.15f; break;
    case 53: *dmg = 1.1f; break;
    case 54: *kb = 1.15f; break;
    case 55: *kb = 1.15f; *dmg = 1.05f; break;
    case 59: *kb = 1.15f; *dmg = 1.15f; *crt = 5; break;
    case 60: *dmg = 1.15f; *crt = 5; break;
    case 61: *crt = 5; break;
    case 39: *dmg = 0.7f; *kb = 0.8f; break;
    case 40: *dmg = 0.85f; break;
    case 56: *kb = 0.8f; break;
    case 41: *kb = 0.85f; *dmg = 0.9f; break;
    case 57: *kb = 0.9f; *dmg = 1.18f; break;
    case 42: *spd = 0.9f; break;
    case 43: *dmg = 1.1f; *spd = 0.9f; break;
    case 44: *spd = 0.9f; *crt = 3; break;
    case 45: *spd = 0.95f; break;
    case 46: *crt = 3; *spd = 0.94f; *dmg = 1.07f; break;
    case 47: *spd = 1.15f; break;
    case 48: *spd = 1.2f; break;
    case 49: *spd = 1.08f; break;
    case 50: *dmg = 0.8f; *spd = 1.15f; break;
    case 51: *kb = 0.9f; *spd = 0.9f; *dmg = 1.05f; *crt = 2; break;
    default: break;
    }
    return 1;
}

static int prefix_stats_ok(const tr_tick_item_t *it, int32_t pre)
{
    float dmg, kb, spd, size, sht, mcst;
    int32_t crt;

    prefix_mults(pre, &dmg, &kb, &spd, &size, &sht, &mcst, &crt);
    if (dmg != 1.0f && cs_round_f((float)it->damage * dmg) == it->damage)
        return 0;
    if (spd != 1.0f && cs_round_f((float)it->use_animation * spd) == it->use_animation)
        return 0;
    if (mcst != 1.0f && cs_round_f((float)it->mana * mcst) == it->mana)
        return 0;
    if (kb != 1.0f && it->knock_back == 0.0f)
        return 0;
    return 1;
}

static int can_have_prefixes(const tr_tick_item_t *it)
{
    /* Item.CanHavePrefixes Item.cs 972. */
    if (it->type == 0)
        return 0;
    if (!tr_item_sets_can_get_prefixes(it->type))
        return 0;
    if (it->max_stack != 1)
        return 0;
    if (it->ammo != 0)
        return 0;
    if (it->damage > 0)
        return 1;
    if (it->accessory && !it->vanity)
        return 1;
    return 0;
}

static int collect_prefix_ids(const tr_tick_item_t *it, int32_t *ids, int32_t *n)
{
    int cats = 0;

    *n = 0;
    switch (it->type) {
    case 96:
    case 800:
        add_pre(ids, n, k_pre_guns, (int)(sizeof(k_pre_guns) / sizeof(k_pre_guns[0])));
        cats = 1;
        break;
    case 64:
    case 1256:
        add_pre(ids, n, k_pre_magic, (int)(sizeof(k_pre_magic) / sizeof(k_pre_magic[0])));
        cats = 1;
        break;
    case 162:
    case 802:
        add_pre(ids, n, k_pre_spears, (int)(sizeof(k_pre_spears) / sizeof(k_pre_spears[0])));
        cats = 1;
        break;
    default:
        break;
    }
    if (cats)
        add_pre(ids, n, k_pre_spears, (int)(sizeof(k_pre_spears) / sizeof(k_pre_spears[0])));
    if (it->accessory && !it->vanity && tr_item_sets_can_get_prefixes(it->type))
        add_pre(ids, n, k_pre_acc, (int)(sizeof(k_pre_acc) / sizeof(k_pre_acc[0])));
    if (*n == 0 && it->damage > 0)
        add_pre(ids, n, k_pre_swords, (int)(sizeof(k_pre_swords) / sizeof(k_pre_swords[0])));
    return *n > 0 ? 1 : 0;
}

static int32_t weighted_pick(tr_tick_sim_t *sim, const int32_t *ids, int32_t n)
{
    double num;
    int32_t i;

    /* WeightedRandom.Get Utilities/WeightedRandom.cs 53. Equal weights. */
    num = tr_rng_next_double(&sim->main_rand, 1013u) * (double)n;
    for (i = 0; i < n; i++) {
        if (num > 1.0) {
            num -= 1.0;
            continue;
        }
        return ids[i];
    }
    return 0;
}

static int item_prefix_minus_one(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    int32_t ids[TR_PREFIX_CAP];
    int32_t n = 0;
    int32_t rolled = -1;
    int flag = 1;
    float dmg, kb, spd, size, sht, mcst;
    int32_t crt;
    float num;
    int32_t base_rare;

    /* Item.Prefix(-1) Item.cs 1013-1147. Overlap item-new-item. */
    if (!can_have_prefixes(it))
        return TR_TICK_OK;
    if (!collect_prefix_ids(it, ids, &n))
        return TR_TICK_OK;
    while (flag) {
        flag = 0;
        if (tr_rng_next_max(&sim->main_rand, 4, 1052u) == 0)
            return TR_TICK_OK;
        rolled = weighted_pick(sim, ids, n);
        if (rolled == 0)
            return TR_TICK_OK;
        if (in_list(k_reduced, (int)(sizeof(k_reduced) / sizeof(k_reduced[0])),
                    rolled)
            && tr_rng_next_max(&sim->main_rand, 3, 1070u) != 0)
            return TR_TICK_OK;
        if (!prefix_stats_ok(it, rolled)) {
            flag = 1;
            rolled = -1;
        }
    }
    it->use_animation -= it->current_use_animation_compensation;
    it->current_use_animation_compensation = 0;
    prefix_mults(rolled, &dmg, &kb, &spd, &size, &sht, &mcst, &crt);
    it->damage = cs_round_f((float)it->damage * dmg);
    it->use_animation = cs_round_f((float)it->use_animation * spd);
    it->use_time = cs_round_f((float)it->use_time * spd);
    it->reuse_delay = cs_round_f((float)it->reuse_delay * spd);
    it->mana = cs_round_f((float)it->mana * mcst);
    it->knock_back *= kb;
    it->scale *= size;
    it->shoot_speed *= sht;
    it->crit += crt;
    if (it->type < 5456 && it->auto_reuse && !it->no_melee) {
        it->use_animation--;
        it->current_use_animation_compensation--;
    }
    num = 1.0f * dmg * (2.0f - spd) * (2.0f - mcst) * size * kb * sht
        * (1.0f + (float)crt * 0.02f);
    if (rolled == 62 || rolled == 69 || rolled == 73 || rolled == 77)
        num *= 1.05f;
    if (rolled == 63 || rolled == 70 || rolled == 74 || rolled == 78
        || rolled == 67)
        num *= 1.1f;
    if (rolled == 64 || rolled == 71 || rolled == 75 || rolled == 79
        || rolled == 66)
        num *= 1.15f;
    if (rolled == 65 || rolled == 72 || rolled == 76 || rolled == 80
        || rolled == 68)
        num *= 1.2f;
    base_rare = it->rare;
    if ((double)num >= 1.2)
        it->rare += 2;
    else if ((double)num >= 1.05)
        it->rare++;
    else if ((double)num <= 0.8)
        it->rare -= 2;
    else if ((double)num <= 0.95)
        it->rare--;
    (void)base_rare;
    if (it->rare > 11)
        it->rare = 11;
    if (it->rare > -11) {
        if (it->rare < -1)
            it->rare = -1;
        if (it->rare > 11)
            it->rare = 11;
    }
    num *= num;
    it->value = (int32_t)((float)it->value * num);
    it->prefix = rolled;
    return TR_TICK_OK;
}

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

int tr_item_apply_defaults(tr_tick_item_t *it, uint32_t id)
{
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
    it->hair_dye = tr_item_defaults_hair_dye(id);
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

/* Item.PickAnItemSlotToSpawnItemOn Item.cs 50575. reverseLookup and the
 * two overflow-eviction loops stay fail-closed until a fixture reaches them. */
static int pick_item_slot(tr_tick_sim_t *sim, int reverse_lookup, int32_t *out_slot)
{
    int32_t i;

    if (reverse_lookup) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.PickAnItemSlotToSpawnItemOn reverseLookup Item.cs 50580");
    }
    for (i = 0; i < TR_ITEM_WORLD_MAX; i++) {
        if (!sim->items[i].active
            && sim->world.time_item_slot_cannot_be_reused_for[i] == 0) {
            *out_slot = i;
            return TR_TICK_OK;
        }
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Item.PickAnItemSlotToSpawnItemOn overflow Item.cs 50595");
}

int tr_item_set_defaults(tr_tick_item_t *it, int32_t type)
{
    if (!it)
        return TR_TICK_ERR_ARG;
    if (type < 0 || type >= TR_ITEM_DEFAULTS_COUNT)
        return TR_TICK_ERR_ARG;
    return tr_item_apply_defaults(it, (uint32_t)type);
}

int tr_item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t pfix, int32_t *out_slot)
{
    tr_tick_item_t *it;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t slot = 0;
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
    if ((type == 58 || type == 184)
        && (sim->world.tenth_anniversary_world || sim->world.halloween
            || sim->world.x_mas)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem seasonal type=%d Item.cs 50486",
                                (int)type);
    }
    if (sim->world.item_cached_item_spawns_by_type[type] != -1) {
        sim->world.item_cached_item_spawns_by_type[type] += stack;
        if (out_slot)
            *out_slot = TR_ITEM_WORLD_MAX;
        return TR_TICK_OK;
    }
    /* Item.cs 50525: Main.item[400] = new Item(). */
    tr_item_construct_new(&sim->items[TR_ITEM_WORLD_MAX]);
    /* Item.cs 50527: netMode != 1 searches 0..399. */
    rc = pick_item_slot(sim, 0, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    sim->world.time_item_slot_cannot_be_reused_for[slot] = 0;
    /* Item.cs 50531: Main.item[num] = new Item() then SetDefaults. */
    it = &sim->items[slot];
    tr_item_apply_defaults(it, (uint32_t)type);
    /* Item.Prefix Item.cs 1013-1029. 0 is a no-op. -1 on maxStack>1 returns
     * before RNG. Prefix(-1) on unique prefixable drops is item_prefix_minus_one
     * until item-prefix owns Item.Prefix. */
    if (pfix == -1 && it->max_stack <= 1) {
        rc = item_prefix_minus_one(sim, it);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (pfix != 0 && !(pfix == -1 && it->max_stack > 1)) {
        int can;

        can = it->type != 0 && tr_item_sets_can_get_prefixes(it->type)
            && (it->max_stack == 1
                || tr_item_defaults_allow_reforge_for_stackable_item((uint32_t)it->type))
            && it->ammo == 0
            && (it->damage > 0
                || (it->accessory && !it->vanity
                    && tr_item_sets_can_get_prefixes(it->type)));
        if (can) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Item.Prefix pfix=%d type=%d Item.cs 1013",
                                    (int)pfix, (int)type);
        }
    }
    it->stack = stack;
    it->position.x = (float)(x + width / 2 - it->width / 2);
    it->position.y = (float)(y + height / 2 - it->height / 2);
    fill_ctx(sim, &ctx);
    pos.x = it->position.x;
    pos.y = it->position.y;
    it->wet = tr_collision_wet_collision(&ctx, pos, it->width, it->height)
        ? 1 : 0;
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
