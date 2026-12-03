/* Player.ItemCheck_Shoot and ammo/mana helpers.
 * Oracle: Player.cs ItemCheck_Shoot 39260, PickAmmo 43905, ChooseAmmo 43850,
 * IsAmmoFreeThisShot 44053, CheckMana Player.TML.cs 559, GetManaCost 533,
 * ItemCheck_PayMana 43045, ItemCheck_ApplyManaRegenDelay 41749,
 * GetWeaponDamage 43705, GetWeaponKnockback 43657.
 * Dedicated-server netMode 0. This lane owns the shoot arm.
 */

#include "terraria/item/item.h"
#include "terraria/player/player.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/world/game_mode.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tables/tile_sets.h"

#include "world_update_priv.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_AMMO_COIN = 71,
    TR_AMMO_ARROW = 40,
    TR_AMMO_STAKE = 1836,
    TR_AMMO_BULLET = 97,
    TR_AMMO_ROCKET = 771,
    TR_AMMO_SOLUTION = 780,
    TR_ITEM_MEDUSA_HEAD = 3269,
    TR_ITEM_FIREWORKS_LAUNCHER = 3546
};

typedef struct {
    int32_t launcher;
    int32_t ammo;
    int32_t proj;
} tr_launcher_ammo_t;

static const tr_launcher_ammo_t k_launcher_ammo[] = {
    {759, 771, 134}, {759, 772, 137}, {759, 773, 140}, {759, 774, 143},
    {759, 4445, 776}, {759, 4446, 780}, {759, 4457, 793}, {759, 4458, 796},
    {759, 4459, 799}, {759, 4447, 784}, {759, 4448, 787}, {759, 4449, 790},
    {758, 771, 133}, {758, 772, 136}, {758, 773, 139}, {758, 774, 142},
    {758, 4445, 777}, {758, 4446, 781}, {758, 4457, 794}, {758, 4458, 797},
    {758, 4459, 800}, {758, 4447, 785}, {758, 4448, 788}, {758, 4449, 791},
    {760, 771, 135}, {760, 772, 138}, {760, 773, 141}, {760, 774, 144},
    {760, 4445, 778}, {760, 4446, 782}, {760, 4457, 795}, {760, 4458, 798},
    {760, 4459, 801}, {760, 4447, 786}, {760, 4448, 789}, {760, 4449, 792},
    {1946, 771, 338}, {1946, 772, 339}, {1946, 773, 340}, {1946, 774, 341},
    {1946, 4445, 803}, {1946, 4446, 804}, {1946, 4457, 808}, {1946, 4458, 809},
    {1946, 4459, 810}, {1946, 4447, 805}, {1946, 4448, 806}, {1946, 4449, 807},
    {3930, 771, 715}, {3930, 772, 716}, {3930, 773, 717}, {3930, 774, 718},
    {3930, 4445, 717}, {3930, 4446, 718}, {3930, 4457, 717}, {3930, 4458, 718},
    {3930, 4459, 717}, {3930, 4447, 717}, {3930, 4448, 717}, {3930, 4449, 717}
};

static int item_is_coin(const tr_tick_item_t *it)
{
    /* Item.IsACoin. Copper through platinum, types 71-74. */
    if (it->type >= 71 && it->type <= 74)
        return 1;
    return 0;
}

static int item_animation_just_started(const tr_tick_player_t *p)
{
    /* Player.ItemAnimationJustStarted Player.cs 2861. */
    if (p->item_animation == p->item_animation_max && p->item_animation > 0)
        return 1;
    return 0;
}

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. */
    double floor_v;
    double diff;
    int64_t n;

    floor_v = floor(x);
    diff = x - floor_v;
    if (diff > 0.5)
        return (int32_t)(floor_v + 1.0);
    if (diff < 0.5)
        return (int32_t)floor_v;
    n = (int64_t)floor_v;
    if ((n % 2) == 0)
        return (int32_t)n;
    return (int32_t)(n + 1);
}


static float get_weapon_knockback(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  const tr_tick_item_t *it, float base_kb)
{
    /* Player.GetWeaponKnockback Player.cs 43657: Math.Max(0,
     * GetTotalKnockback(item.DamageType).ApplyTo(base)). */
    int32_t dc = it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0;
    float kb = tr_player_total_knockback_apply(sim, p, dc, base_kb);
    return kb > 0.0f ? kb : 0.0f;
}

int32_t tr_player_item_get_mana_cost(const tr_tick_player_t *p,
                                     const tr_tick_item_t *it)
{
    /* Player.GetManaCost Player.TML.cs 533. */
    float reduce;
    float mult;
    int32_t mana;

    reduce = p->mana_cost;
    mult = 1.0f;
    if (p->space_gun && tr_item_sets_is_space_gun(it->type))
        mult = 0.0f;
    if (it->type == 3006 && p->alt_function_use == 2)
        mult = 2.0f;
    mana = tr_f32_to_i32((float)it->mana * reduce * mult);
    if (mana < 0)
        mana = 0;
    return mana;
}

static int ammo_is_arrow(int32_t use_ammo)
{
    /* AmmoID.Sets.IsArrow: Arrow 40 and Stake 1836. AmmoID.TML.cs 22. */
    return use_ammo == TR_AMMO_ARROW || use_ammo == TR_AMMO_STAKE;
}

static int launcher_ammo_match(int32_t launcher, int32_t ammo, int32_t *out)
{
    /* AmmoID.Sets.SpecificLauncherAmmoProjectileMatches. Fallback is -1. */
    size_t i;
    size_t n;

    n = sizeof(k_launcher_ammo) / sizeof(k_launcher_ammo[0]);
    for (i = 0; i < n; i++) {
        if (k_launcher_ammo[i].launcher == launcher
            && k_launcher_ammo[i].ammo == ammo) {
            *out = k_launcher_ammo[i].proj;
            return 1;
        }
    }
    return 0;
}

static int check_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                      const tr_tick_item_t *it, int32_t amount, int pay,
                      int block_quick, int *out)
{
    /* Player.CheckMana Player.TML.cs 559. */
    int rc;

    *out = 0;
    if (amount <= -1)
        amount = tr_player_item_get_mana_cost(p, it);
    if (p->stat_mana >= amount) {
        if (pay)
            p->stat_mana -= amount;
        *out = 1;
        return TR_TICK_OK;
    }
    if (block_quick)
        return TR_TICK_OK;
    if (p->stat_mana < amount && p->mana_flower) {
        rc = tr_tick_player_quick_mana(sim, p->who_am_i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (p->stat_mana >= amount) {
        if (pay)
            p->stat_mana -= amount;
        *out = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static tr_tick_item_t *choose_ammo(tr_tick_player_t *p, const tr_tick_item_t *sitem)
{
    /* Player.ChooseAmmo Player.cs 43850. ItemLoader.CanChooseAmmo is
     * ammo.ammo == weapon.useAmmo. */
    int32_t i;
    tr_tick_item_t *it;
    int found = 0;

    if (sitem->use_ammo == TR_AMMO_COIN) {
        for (i = 0; i < 4; i++) {
            it = &p->inventory[50 + i];
            if (it->stack > 0 && it->ammo == sitem->use_ammo) {
                found = 1;
                return it;
            }
        }
    }
    for (i = 54; i < 58; i++) {
        it = &p->inventory[i];
        if (it->stack > 0 && it->ammo == sitem->use_ammo) {
            found = 1;
            return it;
        }
    }
    if (!found) {
        for (i = 0; i < 54; i++) {
            it = &p->inventory[i];
            if (it->stack > 0 && it->ammo == sitem->use_ammo)
                return it;
        }
    }
    return NULL;
}

static int is_ammo_free(tr_tick_sim_t *sim, tr_tick_player_t *p,
                        const tr_tick_item_t *sitem, const tr_tick_item_t *ammo,
                        int32_t proj_to_shoot, int *out)
{
    /* Player.IsAmmoFreeThisShot Player.cs 44053. CombinedHooks.CanConsumeAmmo
     * is true with no mods. */
    int flag2 = 0;
    int32_t t;
    int32_t dc;

    (void)proj_to_shoot;
    *out = 0;
    t = sitem->type;
    /* consumeAmmoOnFirstShotOnly and consumeAmmoOnLastShotOnly are TML
     * auto-properties (Item.TML.cs 112) the checkpoint schema skips, so an
     * item restored from a checkpoint has them false and the oracle
     * consumes ammo on every shot (hv-shoot-1910). Player.cs 44070-44083.
     * SetDefaults arms set them only for first-shot types 506 (Item.cs
     * 9531) and 1910 (23654) and last-shot types 434 (8557), 779 (12963),
     * 4953 (44040) and 5134 (45277); for an item SetDefaults'd during the
     * run (sim->ammo_prop_fresh) the port models those arms, a restored item
     * keeps both false. */
    if (tr_item_ammo_prop_fresh(sim, t)
        && tr_item_defaults_consume_ammo_on_first_shot_only((uint32_t)t)
        && !item_animation_just_started(p)) {
        /* Player.cs 44078-44080. */
        *out = 1;
        return TR_TICK_OK;
    }
    if (tr_item_ammo_prop_fresh(sim, t)
        && tr_item_defaults_consume_ammo_on_last_shot_only((uint32_t)t)) {
        /* Player.cs 44081-44089. */
        int32_t use_time = tr_player_total_use_time(sim, p, (float)sitem->use_time, sitem);
        int is_last_shot = p->item_animation <= use_time
            || (!tr_item_defaults_use_limit_per_animation_is_null((uint32_t)t)
                && sim->player_item_uses_this_animation[p->who_am_i]
                   == tr_item_defaults_use_limit_per_animation((uint32_t)t) - 1);
        if (!is_last_shot) {
            *out = 1;
            return TR_TICK_OK;
        }
    }
    if (t == 3475 && tr_rng_next_max(&sim->main_rand, 3, 44087u) != 0)
        flag2 = 1;
    if (t == 3930 && tr_rng_next_max(&sim->main_rand, 2, 44090u) == 0)
        flag2 = 1;
    if (t == 3540 && tr_rng_next_max(&sim->main_rand, 3, 44093u) != 0)
        flag2 = 1;
    if (t == 5134 && tr_rng_next_max(&sim->main_rand, 3, 44096u) == 0)
        flag2 = 1;
    if (p->magic_quiver && ammo_is_arrow(sitem->use_ammo)) {
        if (tr_rng_next_max(&sim->main_rand, 5, 44102u) == 0)
            flag2 = 1;
    }
    if (p->ammo_box) {
        if (tr_rng_next_max(&sim->main_rand, 5, 44105u) == 0)
            flag2 = 1;
    }
    if (p->ammo_potion) {
        if (tr_rng_next_max(&sim->main_rand, 5, 44108u) == 0)
            flag2 = 1;
    }
    if (t == 1782 && tr_rng_next_max(&sim->main_rand, 3, 44111u) == 0)
        flag2 = 1;
    if (t == 98 && tr_rng_next_max(&sim->main_rand, 3, 44114u) == 0)
        flag2 = 1;
    if (t == 2270 && tr_rng_next_max(&sim->main_rand, 2, 44117u) == 0)
        flag2 = 1;
    if (t == 533 && tr_rng_next_max(&sim->main_rand, 2, 44120u) == 0)
        flag2 = 1;
    if (t == 1929 && tr_rng_next_max(&sim->main_rand, 2, 44123u) == 0)
        flag2 = 1;
    if (t == 1553 && tr_rng_next_max(&sim->main_rand, 3, 44126u) != 0)
        flag2 = 1;
    if (p->huntress_ammo_cost90) {
        if (tr_rng_next_max(&sim->main_rand, 10, 44139u) == 0)
            flag2 = 1;
    }
    if (p->chloro_ammo_cost80) {
        if (tr_rng_next_max(&sim->main_rand, 5, 44142u) == 0)
            flag2 = 1;
    }
    if (p->ammo_cost80) {
        if (tr_rng_next_max(&sim->main_rand, 5, 44145u) == 0)
            flag2 = 1;
    }
    if (p->ammo_cost75) {
        if (tr_rng_next_max(&sim->main_rand, 4, 44148u) == 0)
            flag2 = 1;
    }
    dc = 0;
    if (ammo->type > 0)
        dc = tr_item_defaults_damage_class_type_id((uint32_t)ammo->type);
    if (dc == 5) {
        /* ThrownCost50/33 are TML auto-properties; restore leaves them false.
         * Player.cs 44152. */
    }
    if (sim->world.remix_world && t == 1319) {
        if (tr_rng_next_max(&sim->main_rand, 2, 44160u) == 0)
            flag2 = 1;
    }
    *out = flag2;
    return TR_TICK_OK;
}

static void turn_to_air(tr_tick_item_t *it)
{
    /* Item.TurnToAir Item.cs 50735. */
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
}

static int pick_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p,
                     const tr_tick_item_t *sitem, int32_t *proj_to_shoot,
                     float *speed, int *can_shoot, int32_t *total_damage,
                     float *knock_back, int32_t *used_ammo_item_id,
                     int dont_consume)
{
    /* Player.PickAmmo Player.cs 43905. */
    tr_tick_item_t *item;
    int32_t damage;
    int32_t picked = 0;
    int free = 0;
    int rc;
    int32_t flat;

    *used_ammo_item_id = 0;
    item = choose_ammo(p, sitem);
    *can_shoot = item != NULL ? 1 : 0;
    if (!*can_shoot)
        return TR_TICK_OK;
    *used_ammo_item_id = item->type;
    flat = *total_damage;
    if (launcher_ammo_match(sitem->type, item->type, &picked))
        *proj_to_shoot = picked;
    else if (sitem->use_ammo == TR_AMMO_ROCKET)
        *proj_to_shoot += item->shoot;
    else if (sitem->use_ammo == TR_AMMO_SOLUTION)
        *proj_to_shoot += item->shoot;
    else if (item->shoot > 0)
        *proj_to_shoot = item->shoot;
    if (sitem->type == 3019 && *proj_to_shoot == 1)
        *proj_to_shoot = 485;
    if (sitem->type == 3052)
        *proj_to_shoot = 495;
    if (sitem->type == 4953 && *proj_to_shoot == 1)
        *proj_to_shoot = 932;
    if (sitem->type == 4381)
        *proj_to_shoot = 819;
    if (sitem->type == 4058 && *proj_to_shoot == 474)
        *proj_to_shoot = 117;
    if (*proj_to_shoot == 42) {
        /* ItemID.Sets.SandgunAmmoProjectileData. ItemID.TML.cs 26. */
        if (item->type == 370) {
            *proj_to_shoot = 65;
            flat += 5;
        } else if (item->type == 408) {
            *proj_to_shoot = 68;
            flat += 5;
        } else if (item->type == 1246) {
            *proj_to_shoot = 354;
            flat += 5;
        }
    }
    if (p->inventory[p->selected_item].type == 2888 && *proj_to_shoot == 1)
        *proj_to_shoot = 469;
    if (p->has_molten_quiver && *proj_to_shoot == 1) {
        *proj_to_shoot = 2;
        flat += 2;
    }
    *speed += item->shoot_speed;
    if (p->magic_quiver && (sitem->use_ammo == TR_AMMO_ARROW
                            || sitem->use_ammo == TR_AMMO_STAKE)) {
        *knock_back *= 1.1f;
        *speed *= 1.1f;
    }
    if ((sitem->use_ammo == TR_AMMO_ARROW || sitem->use_ammo == TR_AMMO_STAKE)
        && p->archery) {
        if (*speed < 20.0f) {
            *speed *= 1.2f;
            if (*speed > 20.0f)
                *speed = 20.0f;
        }
    }
    *knock_back += item->knock_back;
    /* CombineWith unrestored arrow/bullet/specialist zeros Additive, so
     * ApplyTo is Flat (weapon GetWeaponDamage already 0 + sand/quiver). */
    /* A client-faithful run (0083) restores the modifiers: ApplyTo is
     * item.damage + Flat there (Player.cs 44033; critters lane). */
    if (!sim->client.on && tr_player_ammo_kind(item->ammo) >= 0) {
        damage = flat;
    } else {
        /* ammoDamage = GetTotalDamage(ammo class) CombineWith the ammo-kind
         * modifier, Base 0, Flat = totalDamage + adds; ApplyTo(item.damage).
         * Player.cs 43927-44037. */
        int32_t adc = item->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)item->type) : 0;
        damage = tr_f32_to_i32(tr_player_total_damage_apply_ammo(
                                   sim, p, adc, tr_player_ammo_kind(item->ammo),
                                   (float)item->damage, 1, (float)flat) + 5.0e-6f);
    }
    *total_damage = damage;
    if (!dont_consume && item->consumable) {
        rc = is_ammo_free(sim, p, sitem, item, *proj_to_shoot, &free);
        if (rc != TR_TICK_OK)
            return rc;
        if (!free) {
            item->stack--;
            if (item->stack <= 0) {
                item->active = 0;
                turn_to_air(item);
            }
        }
    }
    return TR_TICK_OK;
}

static int summon_class(int32_t type)
{
    /* Item.summon: CountsAsClass(Summon): Summon, SummonMeleeSpeed,
     * MagicSummonHybrid (VanillaDamageClasses.cs GetEffectInheritance). */
    int32_t dc = tr_item_defaults_damage_class_type_id((uint32_t)type);
    return dc == 6 || dc == 7 || dc == 8;
}

static int apply_item_time(tr_tick_sim_t *sim, const tr_tick_item_t *sitem, tr_tick_player_t *p)
{
    /* Player.ApplyItemTime Player.cs 3082. */
    int32_t frames;

    frames = tr_player_total_use_time(sim, p, (float)sitem->use_time, sitem);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

static void vec_rotated_by(float *x, float *y, float radians)
{
    float c;
    float s;
    float nx;
    float ny;

    c = (float)cos((double)radians);
    s = (float)sin((double)radians);
    nx = *x * c - *y * s;
    ny = *x * s + *y * c;
    *x = nx;
    *y = ny;
}

static float vec_len_fna(float x, float y)
{
    /* FNA Vector2.Length. Vector2.cs 181. */
    return (float)sqrt((double)(x * x + y * y));
}

static void vec_normalize_fna(float *x, float *y)
{
    /* FNA Vector2.Normalize. Vector2.cs 198. */
    float val;

    val = 1.0f / vec_len_fna(*x, *y);
    *x *= val;
    *y *= val;
}

static void vec_safe_normalize(float x, float y, float defx, float defy,
                               float *ox, float *oy)
{
    /* Utils.SafeNormalize. Utils.cs 1046. */
    if ((x == 0.0f && y == 0.0f) || (x != x) || (y != y)) {
        *ox = defx;
        *oy = defy;
        return;
    }
    vec_normalize_fna(&x, &y);
    *ox = x;
    *oy = y;
}

static int32_t to_tile_coord(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035. */
    return tr_f32_to_i32(v) >> 4;
}

static void fill_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

int tr_player_change_dir(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dir)
{
    /* Player.ChangeDir Player.cs 35069; the arm/item flip (35100-35104)
     * runs after both branches. */
    int32_t num;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    float mx;

    if (dir == p->direction)
        return TR_TICK_OK;
    if (!p->pulley || p->pulley_dir != 2) {
        p->direction = dir;
    } else {
        num = (int32_t)(p->position.x + (float)(p->width / 2)) / 16 * 16
            + 8 - p->width / 2;
        if (!sim->ck)
            return TR_TICK_OK;
        fill_collision_ctx(sim, &ctx);
        pos.x = (float)num;
        pos.y = p->position.y;
        if (tr_collision_solid_collision(&ctx, pos, p->width, p->height))
            return TR_TICK_OK;
        if (p->who_am_i == sim->world.my_player)
            sim->world.camera_x = sim->world.camera_x + p->position.x
                - (float)num;
        p->pulley_dir = 1;
        p->position.x = (float)num;
        p->direction = dir;
    }
    p->composite_back_arm.rotation *= -1.0f;
    p->composite_front_arm.rotation *= -1.0f;
    p->item_rotation *= -1.0f;
    mx = p->position.x + (float)(p->width / 2);
    p->item_location.x = mx + (mx - p->item_location.x);
    return TR_TICK_OK;
}

static int32_t zenith_target(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                             float cx, float cy, float max_distance)
{
    /* Player.GetZenithTarget Player.cs 38983-39003; NPC.CanBeChasedBy NPC.cs 73489. */
    int32_t best = -1;
    float num2 = max_distance;
    int32_t i;

    (void)p;
    for (i = 0; i < 200 && i < sim->npc_count; i++) {
        const tr_tick_npc_t *n = &sim->npcs[i];
        float d;
        if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
              && !n->friendly && !n->immortal))
            continue;
        d = vec_len_fna(cx - (n->position.x + (float)(n->width / 2)),
                        cy - (n->position.y + (float)(n->height / 2)));
        if (!(num2 <= d)) {
            best = i;
            num2 = d;
        }
    }
    return best;
}

static void circular(tr_tick_sim_t *sim, float hw, float hh, float *ox, float *oy)
{
    /* Utils.NextVector2Circular: NextVector2Unit * (hw, hh) * NextFloat.
     * Utils.cs 762-763. */
    float a = 0.0f + 3.14159274f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 762u);
    float ux = (float)cos((double)a);
    float uy = (float)sin((double)a);
    float f;
    ux *= hw;
    uy *= hh;
    f = (float)tr_rng_next_double(&sim->main_rand, 763u);
    *ox = ux * f;
    *oy = uy * f;
}

static int mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          float *x, float *y)
{
    /* Player.MountedCenter Player.cs 2304. HeightOffsetHitboxCenter 2239. */
    float hitbox;

    hitbox = 0.0f;
    if (p->mount.active) {
        if (!tr_mount_supported(p->mount.type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED MountedCenter mount type %d Player.cs:2241",
                                    (int)p->mount.type);
        hitbox = (float)tr_mount_player_offset_hitbox(p);
    } else if (p->portable_stool_info.is_in_use) {
        hitbox = (float)(p->portable_stool_info.height_boost
                         - p->portable_stool_info.visual_y_offset);
    }
    *x = p->position.x + (float)(p->width / 2);
    *y = p->position.y + 21.0f + hitbox;
    return TR_TICK_OK;
}

static int rotated_relative_point(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  float *px, float *py)
{
    /* Player.RotatedRelativePoint Player.cs 2941. addGfxOffY true. */
    float num;
    float vx;
    float vy;
    float v2x;
    float v2y;
    int32_t num2;
    float posx;
    float posy;
    float dirx;
    float diry;

    if (p->mount.active && !tr_mount_supported(p->mount.type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RotatedRelativePoint mount type %d Player.cs:2948",
                                (int)p->mount.type);
    num = p->full_rotation;
    if (p->sleeping.is_sleeping)
        num = 0.0f;
    vx = p->position.x + (float)(p->width / 2);
    vy = p->position.y + (float)p->height + p->gfx_off_y;
    num2 = tr_mount_player_offset(p) / 2 + 4;
    v2x = 0.0f;
    v2y = (float)(-num2);
    {
        float rx = 0.0f;
        float ry = (float)num2;
        vec_rotated_by(&rx, &ry, num);
        v2x += rx;
        v2y += ry;
    }
    posx = *px;
    posy = *py + p->gfx_off_y;
    {
        float dx = posx - vx;
        float dy = posy - vy;
        vec_rotated_by(&dx, &dy, num);
        *px = vx + dx + v2x;
        *py = vy + dy + v2y;
    }
    dirx = (float)p->direction;
    diry = p->grav_dir;
    if (p->sleeping.is_sleeping) {
        *px += p->sleeping.visual_offset_of_bed_base.x * dirx
            + 0.0f;
        *py += p->sleeping.visual_offset_of_bed_base.y * diry
            + (float)p->sleeping.sleeping_index * p->grav_dir * -4.0f;
    }
    if (p->sitting.is_sitting) {
        float seat;
        float ox;
        float oy;

        ox = (float)(p->sitting.sitting_index * p->direction * 8);
        oy = (float)p->sitting.sitting_index * p->grav_dir * -4.0f;
        seat = -4.0f;
        seat += (float)tr_f32_to_i32(p->sitting.offset_for_seat.y);
        ox += p->sitting.offset_for_seat.x * dirx;
        oy += p->sitting.offset_for_seat.y * diry;
        *px += ox;
        *py += oy + seat;
    }
    (void)sim;
    return TR_TICK_OK;
}

static int apply_stats_from_item(tr_tick_sim_t *sim, const tr_tick_player_t *p, tr_tick_projectile_t *proj,
                                 const tr_tick_item_t *sitem)
{
    /* Projectile.ApplyStatsFromSource Projectile.TML.cs 119 with
     * EntitySource_ItemUse_WithAmmo. originalDamage is then overwritten
     * to item.damage. */
    proj->crit += tr_player_weapon_crit(sim, p, sitem);
    proj->armor_penetration += tr_player_weapon_armor_pen(sim, p, sitem);
    if (sitem->damage >= 0)
        proj->original_damage = sitem->damage;
    if (proj >= sim->projectiles && proj < sim->projectiles + TR_TICK_SIM_PROJECTILE_CAP) {
        /* Projectile.TML.cs 136-137. */
        size_t k = (size_t)(proj - sim->projectiles);
        sim->proj_original_crit[k] += sitem->crit;
        sim->proj_original_armor_pen[k] += sitem->armor_penetration;
    }
    return TR_TICK_OK;
}

/* Exported for projectile AI that calls Player.PickAmmo and spawns with
 * GetProjectileSource_Item_WithPotentialAmmo (AI_075 held guns). */
int tr_player_pick_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p, const tr_tick_item_t *sitem,
                        int32_t *proj_to_shoot, float *speed, int *can_shoot,
                        int32_t *total_damage, float *knock_back, int32_t *used_ammo_item_id)
{
    return pick_ammo(sim, p, sitem, proj_to_shoot, speed, can_shoot, total_damage, knock_back,
                     used_ammo_item_id, 0);
}

int tr_player_apply_item_stats(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                               tr_tick_projectile_t *proj, const tr_tick_item_t *sitem)
{
    return apply_stats_from_item(sim, p, proj, sitem);
}

static int spawn_one(tr_tick_sim_t *sim, tr_tick_player_t *p,
                     const tr_tick_item_t *sitem, float x, float y,
                     float vx, float vy, int32_t proj_to_shoot,
                     int32_t damage, float knock_back, float ai0, float ai1,
                     float ai2, int32_t *slot_out)
{
    int rc;
    int32_t slot;
    tr_tick_projectile_t *proj;

    rc = tr_projectile_new(sim, x, y, vx, vy, proj_to_shoot, damage, knock_back,
                           p->who_am_i, ai0, ai1, ai2, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewProjectile slot %d Player.cs:40875", slot);
    proj = &sim->projectiles[slot];
    apply_stats_from_item(sim, p, proj, sitem);
    if (slot_out)
        *slot_out = slot;
    return TR_TICK_OK;
}

static int is_prox_mine(int32_t t)
{
    return t == 135 || t == 138 || t == 141 || t == 144 || t == 778 || t == 782 || t == 786
        || t == 789 || t == 792 || t == 795 || t == 798 || t == 801;
}

static int destroy_oldest_mines(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t cap)
{
    /* Player.DestroyOldestProximityMinesOverMinesCap. Player.cs 39221-39258. */
    int32_t list[TR_TICK_SIM_PROJECTILE_CAP];
    int32_t n = 0, i;
    int rc;

    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP && i < 1000; i++) {
        const tr_tick_projectile_t *q = &sim->projectiles[i];

        if (q->active && q->owner == p->who_am_i && is_prox_mine(q->type))
            list[n++] = i;
    }
    while (n > cap) {
        int32_t best = 0, j;

        for (j = 1; j < n; j++) {
            if (sim->projectiles[list[j]].time_left < sim->projectiles[list[best]].time_left)
                best = j;
        }
        rc = tr_projectile_kill(sim, &sim->projectiles[list[best]]);
        if (rc != TR_TICK_OK)
            return rc;
        for (j = best; j + 1 < n; j++)
            list[j] = list[j + 1];
        n--;
    }
    return TR_TICK_OK;
}

static int shoot_default_type(int32_t t)
{
    switch (t) {
    /* No sItem.type arm in ItemCheck_Shoot (Player.cs 39260-40910) and no
     * sItem.shoot == 18/72/500/650 arm: Enchanted Boomerang 55, Flower of
     * Fire 112, Throwing Knife 279, Handgun 164, Flintlock Pistol 95, 219,
     * Diamond Staff 744, 1325, 3051, Glowstick 282, 3069; fixtures
     * pf-explore-2/3/4 (player-full lane). */
    case 55:
    case 112:
    case 279:
    case 164:
    case 95:
    case 219:
    case 744:
    case 1325:
    case 3051:
    case 282:
    case 3069:
    /* Bulk gap-probe batch (client lane worklist, Player.cs:39548 cluster):
     * no sItem.type arm in ItemCheck_Shoot (Player.cs 39260-40910) and no
     * sItem.shoot == 18/72/500/650 arm. Fixtures pf-shoot-<item>. */
    case 6: case 66: case 67: case 119: case 160: case 167: case 286: case 287:
    case 383: case 384: case 385: case 386: case 387: case 388: case 389: case 390:
    case 406: case 422: case 423: case 435: case 436: case 481: case 514: case 537:
    case 561: case 578: case 579: case 655: case 658: case 661: case 670: case 683:
    case 723: case 756: case 788: case 796: case 801: case 859: case 923: case 985:
    case 989: case 1000: case 1122: case 1130: case 1168: case 1178: case 1186: case 1187:
    case 1189: case 1190: case 1193: case 1194: case 1196: case 1197: case 1200: case 1201:
    case 1203: case 1204: case 1226: case 1228: case 1231: case 1232: case 1259: case 1260:
    case 1262: case 1264: case 1295: case 1296: case 1297: case 1314: case 1336: case 1444:
    case 1445: case 1446: case 1513: case 1571: case 1809: case 1825: case 1870: case 1913:
    case 1918: case 1947: case 2272: case 2291: case 2292: case 2293: case 2294: case 2295:
    case 2296: case 2331: case 2332: case 2342: case 2352: case 2353: case 2421: case 2422:
    case 2424: case 2515: case 2590: case 2610: case 2622: case 2747: case 2774: case 2779:
    case 2784: case 2798: case 2880: case 2882: case 2886: case 3002: case 3005: case 3012:
    case 3018: case 3054: case 3079: case 3080: case 3098: case 3105: case 3112: case 3197:
    case 3209: case 3213: case 3315: case 3316: case 3317: case 3368: case 3377: case 3379:
    case 3389: case 3464: case 3476: case 3477: case 3480: case 3486: case 3489: case 3492:
    case 3495: case 3498: case 3501: case 3504: case 3510: case 3513: case 3516: case 3519:
    case 3541: case 3835: case 4061: case 4062: case 4092: case 4093: case 4094: case 4144:
    case 4272: case 4325: case 4343: case 4344: case 4347: case 4348: case 4369: case 4370:
    case 4371: case 4379: case 4442: case 4587: case 4588: case 4589: case 4590: case 4591:
    case 4592: case 4593: case 4594: case 4595: case 4596: case 4597: case 4598: case 4610:
    case 4611: case 4612: case 4613: case 4648: case 4649: case 4650: case 4651: case 4669:
    case 4670: case 4671: case 4674: case 4675: case 4676: case 4677: case 4678: case 4679:
    case 4680: case 4681: case 4683: case 4684: case 4702: case 4764: case 4765: case 4766:
    case 4788: case 4789: case 4790: case 4818: case 4824: case 4825: case 4826: case 4827:
    case 4908: case 4909: case 4911: case 4912: case 4914: case 4986: case 5011: case 5012:
    case 5147: case 5282: case 5285: case 5294: case 5298: case 5325: case 5382: case 5438:
    case 120: /* Molten Fury: its only arm (wooden arrow 1 -> 2, Player.cs
               * 39341) is ported above; fixture pf-combo-ranged. */
    /* Same check, second batch (bows, magic, yoyos, boomerangs, thrown):
     * fixtures pf-shoot-<item> (player-full lane). */
    case 44:
    case 99:
    case 64:
    case 157:
    case 165:
    case 272:
    case 519:
    case 740:
    case 741:
    case 742:
    case 743:
    case 161:
    case 284:
    case 191:
    case 3279:
    case 3280:
    case 3281:
    case 3282:
    case 3283:
    case 3284:
    case 3285:
    case 3286:
    case 3287:
    case 3288:
    case 3289:
    case 3290:
    case 3291:
    case 3292:
    case 2269:
    case 1324:
    case 1327:
    case 3008:
    case 800:
    /* Book of Skulls 1313: no item arm in ItemCheck_Shoot; verified by am-837
     * (npc-combat lane). */
    case 1313:
    /* Coin Gun 905: no item arm in ItemCheck_Shoot; verified by am-158 and
     * am-160 (npc-combat lane). */
    case 905:
    /* Geode 4400: no item arm in ItemCheck_Shoot; verified by am-772
     * (npc-combat lane). */
    case 4400:
    /* Ice Rod 496: no item arm in ItemCheck_Shoot; verified by am-80
     * (npc-combat lane). Demon Scythe 272 is in the player-full batch above. */
    case 496:
    /* Chum Bucket 4608: no item arm in ItemCheck_Shoot (Player.cs 39548);
     * verified by ux-chum (critters lane). */
    case 4608:
    /* Spear 280, Trident 277, Wooden Yoyo 3278, kites 4367/4368: default arm
     * verified by hv-spear-280, hv-spear-277, hv-yoyo-3278, hv-kite-4367,
     * hv-kite-4368 (scripts/shoot-probe workflow, harness2 lane). */
    case 277:
    case 280:
    case 3278:
    /* Flails 162/163/220, whips 4672/5074, spear 802: default arm verified
     * by the probe build (coordinator, hv-flail/hv-whip/hv-spear runs). */
    case 162:
    case 163:
    case 220:
    case 4672:
    case 5074:
    case 802:
    case 4367:
    case 4368:
    case 3611: /* The Grand Design (wire kite 651): default arm, no 3611/651
                * case in ItemCheck_Shoot (Player.cs 39373 is commented out);
                * wire-kite fixture (harness2 lane). */
    case 113: /* Magic Missile, Flamelash, Rainbow Rod: no ItemCheck_Shoot arm */
    case 218: /* for them or their shots 16 / 34 / 79 (Player.cs 39300-41100); */
    case 495: /* fixtures mm-113, mm-218, mm-495 (npc-combat lane). */
    case 274: /* Dark Lance and Gungnir (spears 46 / 105): no ItemCheck_Shoot */
    case 550: /* arm; fixtures sp-274, sp-550 (npc-combat lane). */
    case 1266: /* Magnet Sphere (shoot 254): no ItemCheck_Shoot arm; fixture
                * ms-1266 (npc-combat lane). */
    case 3030: /* Flying Knife (shoot 491): no ItemCheck_Shoot arm; fixture
                * fk-3030 (npc-combat lane). */
    case 4039: /* Golf club (shoot 722, AI_150): no ItemCheck_Shoot arm;
                * fixture golf-4039 (npc-combat lane). */
    case 168: /* Grenade: default ItemCheck_Shoot arm (critters lane EoW kill). */
    case 166: /* Bomb, Sticky Bomb, Sticky Grenade, Sticky Dynamite, Bouncy */
    case 235: /* Bomb, Bouncy Grenade, Bomb Fish, Bouncy Dynamite, Happy */
    case 2586: /* Grenade, Scarab Bomb: no item or shoot arm in ItemCheck_Shoot */
    case 2896: /* (Player.cs 39260-41100); fixtures ex-* (npc-combat lane). */
    case 3115:
    case 3116:
    case 3196:
    case 3547:
    case 3548:
    case 127: /* Space Gun (shoot 20): no ItemCheck_Shoot arm; am-20. */
    case 4423:
    case 39:
    case 42:
    case 65:
    case 96:
    case 98:
    case 114:
    case 197:
    case 266:
    case 281:
    case 434:
    case 494:
    case 517:
    case 682:
    case 725:
    case 726:
    case 724:
    case 676:
    case 739:
    case 760: /* Proximity Mine Launcher: mines cap below; rk-760. */
    case 1946: /* Snowman Cannon: default arm; rk-1946. */
    case 758:
    case 759:
    case 779:
    case 949:
    case 986:
    case 1254:
    case 1255:
    case 1306:
    case 1227:
    case 1928:
    case 1929:
    case 2223:
    case 2270:
    case 2289:
    case 2795:
    case 2888:
    case 3007:
    case 3019:
    case 3052:
    case 3063:
    case 3094:
    case 3269:
    case 3483: /* Platinum Shortsword, as 3507 (arena-ks) */
    case 3507:
    case 3779:
    case 3852:
    case 4058:
    /* Code 1 yoyo 3262 and whip 4913: no type arm in ItemCheck_Shoot
     * (Player.cs 39264-40664); hv-yoyo-3262, hv-whip-4913. */
    case 3262:
    case 4913:
    /* Only pre-spawn arms in ItemCheck_Shoot, all ported (Player.cs 39350,
     * 39390, 39401, 39409, 40890), then the default arm: Flairon 2611,
     * Electrosphere Launcher 2796, 3378, Daybreak 3543, Flying Dragon 3827. */
    case 2611:
    case 2796:
    case 3378:
    case 3543:
    case 3827:
    /* Flamethrower 506 (shoot 85): only the ported projToShoot 85 point
     * arm (Player.cs 39472-39476); pf-ammo-434-506. */
    case 506:
    /* Football 4743 (shoot 861): no arm in ItemCheck_Shoot. */
    case 4743:
    /* Probe set 3: no item or shoot arm in ItemCheck_Shoot (Player.cs
     * 39260-40910) for Bone 154 (21), 4131 (734), 4760 (866), 4776 (870),
     * 5118 (969). */
    case 154:
    case 4131:
    case 4760:
    case 4776:
    case 5118:
        return 1;
    default:
        return 0;
    }
}

static void limit_point(const tr_tick_player_t *p, float *px, float *py)
{
    /* Player.LimitPointToPlayerReachableArea Player.cs 37988. */
    float cx;
    float cy;
    float dx;
    float dy;
    float num;
    float num2;
    float num3;
    float num4;

    cx = p->position.x + (float)(p->width / 2);
    cy = p->position.y + (float)(p->height / 2);
    dx = *px - cx;
    dy = *py - cy;
    num = dx < 0.0f ? -dx : dx;
    num2 = dy < 0.0f ? -dy : dy;
    num3 = 1.0f;
    if (num > 960.0f) {
        num4 = 960.0f / num;
        if (num3 > num4)
            num3 = num4;
    }
    if (num2 > 600.0f) {
        num4 = 600.0f / num2;
        if (num3 > num4)
            num3 = num4;
    }
    *px = cx + dx * num3;
    *py = cy + dy * num3;
}

static int spawn_minion_on_cursor(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *sitem, int32_t type,
                                  float knock_back, float off_x, float off_y,
                                  float vx, float vy, int32_t *slot_out)
{
    /* Player.SpawnMinionOnCursor Player.cs 40942-40967; damage and
     * originalDamage are sItem.damage (ItemCheck_Shoot's lowercase damage). */
    float x = (float)sim->world.mouse_x + sim->world.screen_position.x;
    float y = (float)sim->world.mouse_y + sim->world.screen_position.y;
    float ai = 0.0f;
    int32_t slot = 0;
    int rc;

    /* Main.MouseWorld Main.cs 2703-2710. */
    if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
        && sim->players[sim->world.my_player].grav_dir == -1.0f)
        y = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y;
    x += off_x;
    y += off_y;
    limit_point(p, &x, &y);
    switch (sitem->type) {
    case 1157:
        ai = 60.0f;
        break;
    case 2364: case 2365: case 2535: case 2621: case 2749: case 3474:
        ai = 1.0f;
        break;
    default:
        break;
    }
    rc = spawn_one(sim, p, sitem, x, y, vx, vy, type, sitem->damage, knock_back,
                   0.0f, ai, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    sim->projectiles[slot].original_damage = sitem->damage;
    if (slot_out)
        *slot_out = slot;
    return TR_TICK_OK;
}

static int post_spawn(tr_tick_sim_t *sim, tr_tick_player_t *p,
                      const tr_tick_item_t *sitem, int32_t proj_to_shoot,
                      int32_t slot)
{
    tr_tick_projectile_t *proj;

    proj = &sim->projectiles[slot];
    /* .magic / .melee write DamageType, which is schema-skipped. Player.cs 40876. */
    (void)sitem;
    /* Item 760 mines cap ran in the default arm (Player.cs 40887-40888). */
    if (proj_to_shoot == 80) {
        proj->ai[0] = (float)sim->world.player_tile_target_x;
        proj->ai[1] = (float)sim->world.player_tile_target_y;
    }
    if (proj_to_shoot == 442) {
        proj->ai[0] = (float)sim->world.player_tile_target_x;
        proj->ai[1] = (float)sim->world.player_tile_target_y;
    }
    if (proj_to_shoot == 826)
        proj->ai[1] = (float)tr_rng_next_max(&sim->main_rand, 3, 40896u);
    if (sitem->type == 949)
        proj->ai[1] = 1.0f;
    /* AchievementsHelper.HandleSpecialEvent is a no-op. Player.cs 40901. */
    (void)p;
    return TR_TICK_OK;
}

int tr_player_item_has_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *sitem, int can_use, int *out)
{
    /* Player.HasAmmo Player.cs 43768. NeedsAmmo is true. */
    (void)sim;
    *out = 0;
    if (!can_use)
        return TR_TICK_OK;
    if (sitem->use_ammo == 0 || choose_ammo(p, sitem) != NULL)
        *out = 1;
    return TR_TICK_OK;
}

int tr_player_item_pay_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            const tr_tick_item_t *sitem, int can_use, int *out)
{
    /* Player.ItemCheck_PayMana Player.cs 43045. */
    int flag2 = 0;
    int ok = 0;
    int rc;
    int flag;

    *out = can_use;
    flag = p->alt_function_use == 2 ? 1 : 0;
    if (sitem->type == 2795)
        flag2 = 1;
    /* type 3852 alt doubles the unused `num`. Player.cs 43053. */
    if (sitem->type == 3852 && flag) {
        /* GetManaCost is unchanged; num is dead after the TML split. */
    }
    if (sitem->shoot > 0 && p->alt_function_use == 2
        && (tr_proj_sets_turret_feature(sitem->shoot)
            || tr_proj_sets_minion_targetting_feature(sitem->shoot)))
        flag2 = 1;
    if (sitem->type == 3006)
        flag2 = 1;
    if (sitem->type != TR_ITEM_MEDUSA_HEAD) {
        rc = check_mana(sim, p, sitem, -1, flag2 ? 0 : 1, 0, &ok);
        if (rc != TR_TICK_OK)
            return rc;
        if (!ok)
            *out = 0;
    }
    return TR_TICK_OK;
}

int tr_player_item_apply_mana_regen_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          const tr_tick_item_t *sitem)
{
    /* Player.ItemCheck_ApplyManaRegenDelay Player.cs 41749. */
    (void)sim;
    if (tr_player_item_get_mana_cost(p, sitem) > 0)
        p->mana_regen_delay = (float)tr_f32_to_i32(p->max_regen_delay);
    return TR_TICK_OK;
}

int tr_player_item_check_shoot(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t *sitem, int32_t weapon_damage)
{
    /* Player.ItemCheck_Shoot Player.cs 39260. CombinedHooks.CanShoot is true. */
    int32_t proj_to_shoot;
    float speed;
    int can_shoot = 0;
    int32_t damage;
    float knock_back;
    int32_t used_ammo = 0;
    int rc;
    int flag;
    float point_x = 0.0f;
    float point_y = 0.0f;
    float mx;
    float my;
    float value_x;
    float value_y;
    float vec_x;
    float vec_y;
    float num;
    float num2;
    float num3;
    float num4;
    float num5;
    int32_t slot = 0;
    tr_collision_query_t cq;
    int has_cq = 0;

    proj_to_shoot = sitem->shoot;
    speed = sitem->shoot_speed;
    if (sitem->type != 39 && sitem->type != 96 && sitem->type != 739) {
        const char *clr;

        int32_t sdc = tr_item_defaults_damage_class_type_id((uint32_t)sitem->type);
        /* sItem.melee (CountsAsClass Melee: Melee, MeleeNoSpeed) Player.cs 39272. */
        if ((sdc == 2 || sdc == 3)
            && !tr_proj_sets_no_melee_speed_velocity_scaling(proj_to_shoot))
            speed /= tr_player_inverse_melee_speed(sim, p);
        /* Vanilla 1.4.4 items use Ranged/Magic, not ThrowingDamageClass.
         * ThrownVelocity default is 1. Player.cs 39272. */
        clr = tr_item_defaults_damage_class_clr_type((uint32_t)sitem->type);
        if (clr && strstr(clr, "ThrowingDamageClass") && speed < 16.0f) {
            speed *= 1.0f;
            if (speed > 16.0f)
                speed = 16.0f;
        }
    }
    damage = weapon_damage;
    knock_back = sitem->knock_back;
    if (sitem->use_ammo > 0) {
        rc = pick_ammo(sim, p, sitem, &proj_to_shoot, &speed, &can_shoot,
                       &damage, &knock_back, &used_ammo,
                       tr_item_sets_gun_proj(sitem->type));
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        can_shoot = 1;
    }
    if (tr_item_sets_gun_proj(sitem->type)) {
        knock_back = sitem->knock_back;
        damage = weapon_damage;
        speed = sitem->shoot_speed;
    }
    if (item_is_coin(sitem))
        can_shoot = 0;
    if (sitem->type == 1254 && proj_to_shoot == 14)
        proj_to_shoot = 242;
    if (sitem->type == 1255 && proj_to_shoot == 14)
        proj_to_shoot = 242;
    if (sitem->type == 1265 && proj_to_shoot == 14)
        proj_to_shoot = 242;
    if (sitem->type == 3542) {
        if (tr_rng_next_max(&sim->main_rand, 100, 39306u) < 20) {
            proj_to_shoot++;
            damage *= 3;
        } else {
            speed -= 1.0f;
        }
    }
    if (sitem->type == 1928)
        damage = tr_f32_to_i32((float)damage * 1.0f);
    if (sitem->type == 3063)
        damage = tr_f32_to_i32((float)damage * 1.25f);
    if (sitem->type == 1306)
        damage = tr_f32_to_i32((float)((double)damage * 0.67));
    if (sitem->type == 1227)
        damage = tr_f32_to_i32((float)((double)damage * 0.7));
    if (!can_shoot)
        return TR_TICK_OK;
    if (p->who_am_i != sim->world.my_player) {
        apply_item_time(sim, sitem, p);
        return TR_TICK_OK;
    }
    knock_back = get_weapon_knockback(sim, p, sitem, knock_back);
    if (proj_to_shoot == 228)
        knock_back = 0.0f;
    if (proj_to_shoot == 1 && sitem->type == 120)
        proj_to_shoot = 2;
    if (sitem->type == 682)
        proj_to_shoot = 117;
    if (sitem->type == 725)
        proj_to_shoot = 120;
    if (sitem->type == 2796)
        proj_to_shoot = 442;
    if (sitem->type == TR_ITEM_FIREWORKS_LAUNCHER)
        proj_to_shoot = 167;
    if (sitem->type == 2223)
        proj_to_shoot = 357;
    if (sitem->type == 5117)
        proj_to_shoot = 968;
    if (sitem->fishing_pole > 0 && p->override_fishing_bobber > -1)
        proj_to_shoot = p->override_fishing_bobber;
    apply_item_time(sim, sitem, p);
    rc = mounted_center(sim, p, &point_x, &point_y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = rotated_relative_point(sim, p, &point_x, &point_y);
    if (rc != TR_TICK_OK)
        return rc;
    /* ChangePlayerDirectionOnShoot is schema-skipped and restores false. */
    flag = 0;
    value_x = 1.0f;
    value_y = 0.0f;
    vec_rotated_by(&value_x, &value_y, p->full_rotation);
    mx = (float)sim->world.mouse_x + sim->world.screen_position.x;
    my = (float)sim->world.mouse_y + sim->world.screen_position.y;
    vec_x = mx - point_x;
    vec_y = my - point_y;
    if (sitem->type == 3852 && !item_animation_just_started(p)) {
        float vx;
        float vy;
        float ang;

        vx = (float)cos((double)p->item_rotation) * (float)p->direction;
        vy = (float)sin((double)p->item_rotation) * (float)p->direction;
        ang = (float)atan2((double)vy, (double)vx) + p->full_rotation;
        vec_x = (float)cos((double)ang);
        vec_y = (float)sin((double)ang);
    }
    if (!(vec_x == 0.0f && vec_y == 0.0f))
        vec_normalize_fna(&vec_x, &vec_y);
    num = value_x * vec_x + value_y * vec_y;
    if (flag) {
        if (num > 0.0f) {
            rc = tr_player_change_dir(sim, p, 1);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            rc = tr_player_change_dir(sim, p, -1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sitem->type == 3094 || sitem->type == 3378 || sitem->type == 3543)
        point_y = p->position.y + (float)(p->height / 3);
    if (sitem->type == 5117)
        point_y = p->position.y + (float)(p->height / 3);
    if (sitem->type == 517) {
        point_x += (float)tr_rng_next_range(&sim->main_rand, -3, 4, 39397u) * 3.5f;
        point_y += (float)tr_rng_next_range(&sim->main_rand, -3, 4, 39398u) * 3.5f;
    }
    if (sitem->type == 2611) {
        float nx;
        float ny;

        nx = vec_x;
        ny = vec_y;
        if (!(nx == 0.0f && ny == 0.0f))
            vec_normalize_fna(&nx, &ny);
        point_x += nx;
        point_y += ny;
    }
    if (sitem->type == 3827) {
        float nx;
        float ny;
        float pi2;

        vec_safe_normalize(vec_x, vec_y, 0.0f, 0.0f, &nx, &ny);
        pi2 = (float)p->direction * (-(float)acos(-1.0) / 2.0f);
        vec_rotated_by(&nx, &ny, pi2);
        point_x += nx * 24.0f;
        point_y += ny * 24.0f;
    }
    if (proj_to_shoot == 9) {
        float mcx;
        float mcy;

        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        point_x = p->position.x + (float)p->width * 0.5f
            + (float)(tr_rng_next_max(&sim->main_rand, 201, 39413u) * -p->direction)
            + ((float)sim->world.mouse_x + sim->world.screen_position.x - p->position.x);
        point_y = mcy - 600.0f;
        knock_back = 0.0f;
        damage = tr_f32_to_i32((float)damage * 1.5f);
    }
    if (sitem->type == 986 || sitem->type == 281) {
        point_x += (float)(6 * p->direction);
        point_y -= 6.0f * p->grav_dir;
    }
    if (sitem->type == 3007) {
        point_x -= (float)(4 * p->direction);
        point_y -= 2.0f * p->grav_dir;
    }
    num2 = (float)sim->world.mouse_x + sim->world.screen_position.x - point_x;
    num3 = (float)sim->world.mouse_y + sim->world.screen_position.y - point_y;
    if (sitem->type == 3852 && !item_animation_just_started(p)) {
        num2 = vec_x;
        num3 = vec_y;
    }
    if (p->grav_dir == -1.0f)
        num3 = sim->world.screen_position.y + (float)sim->world.screen_height
            - (float)sim->world.mouse_y - point_y;
    num4 = vec_len_fna(num2, num3);
    num5 = num4;
    if (((num2 != num2) && (num3 != num3)) || (num2 == 0.0f && num3 == 0.0f)) {
        num2 = (float)p->direction;
        num3 = 0.0f;
        num4 = speed;
    } else {
        num4 = speed / num4;
    }
    if (sitem->type == 1929 || sitem->type == 2270) {
        num2 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 39451u) * 0.03f / num4;
        num3 += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 39452u) * 0.03f / num4;
    }
    num2 *= num4;
    num3 *= num4;
    if (sim->ck) {
        tr_collision_query_init(&cq, &sim->ck->world);
        has_cq = 1;
    }
    if (proj_to_shoot == 250) {
        int32_t j;

        for (j = 0; j < TR_TICK_SIM_PROJECTILE_CAP; j++) {
            if (sim->projectiles[j].active
                && sim->projectiles[j].owner == p->who_am_i
                && (sim->projectiles[j].type == 250
                    || sim->projectiles[j].type == 251)) {
                rc = tr_projectile_kill(sim, &sim->projectiles[j]);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    if (proj_to_shoot == 12 && has_cq) {
        float hx = point_x + num2 * 4.0f;
        float hy = point_y + num3 * 4.0f;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);

        if (tr_collision_can_hit_line(&cq, cx, cy, 0, 0, hx, hy, 0, 0)) {
            point_x += num2 * 3.0f;
            point_y += num3 * 3.0f;
        }
    }
    if (proj_to_shoot == 728 && has_cq) {
        float hx = point_x + num2 * 2.0f;
        float hy = point_y + num3 * 2.0f;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);

        if (!tr_collision_can_hit_line(&cq, cx, cy, 0, 0, hx, hy, 0, 0)) {
            point_x = cx - num2 * 0.25f;
            point_y = cy - num3 * 0.25f;
        }
    }
    if (proj_to_shoot == 85) {
        float ox = 0.0f;
        float oy = -6.0f * (float)p->direction * p->grav_dir;
        float ang;

        ang = (float)atan2((double)vec_y, (double)vec_x);
        vec_rotated_by(&ox, &oy, ang);
        point_x += ox;
        point_y += oy;
        if (has_cq) {
            float hx = point_x + num2 * 5.0f;
            float hy = point_y + num3 * 5.0f;

            if (tr_collision_can_hit_line(&cq, point_x, point_y, 0, 0, hx, hy, 0, 0)) {
                point_x += num2 * 4.0f;
                point_y += num3 * 4.0f;
            }
        }
    }
    if (proj_to_shoot == 802 || proj_to_shoot == 842) {
        float vlen;
        float nx;
        float ny;
        float rot;
        float nf;
        float nd;
        const float pi4 = (float)acos(-1.0) / 4.0f;

        vlen = vec_len_fna(num2, num3);
        vec_safe_normalize(num2, num3, 0.0f, 0.0f, &nx, &ny);
        nf = (float)tr_rng_next_double(&sim->main_rand, 39481u);
        nd = (float)tr_rng_next_double(&sim->main_rand, 39482u) * 2.0f - 1.0f;
        rot = pi4 * (nf - 0.5f);
        vec_rotated_by(&nx, &ny, rot);
        nx *= (vlen - nd * 0.7f);
        ny *= (vlen - nd * 0.7f);
        num2 = nx;
        num3 = ny;
    }
    if (proj_to_shoot == 17) {
        point_x = (float)sim->world.mouse_x + sim->world.screen_position.x;
        point_y = (float)sim->world.mouse_y + sim->world.screen_position.y;
        if (p->grav_dir == -1.0f)
            point_y = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        limit_point(p, &point_x, &point_y);
    }
    if (sitem->use_style == 5) {
        if (sitem->type == 3029 || sitem->type == 4381) {
            float vx;
            float vy;

            vx = (float)sim->world.mouse_x + sim->world.screen_position.x - point_x;
            vy = (float)sim->world.mouse_y + sim->world.screen_position.y - point_y
                - 1000.0f;
            p->item_rotation = (float)atan2((double)(vy * (float)p->direction),
                                            (double)(vx * (float)p->direction));
        } else if (sitem->type == 3779) {
            p->item_rotation = 0.0f;
        } else {
            p->item_rotation = (float)atan2((double)(num3 * (float)p->direction),
                                            (double)(num2 * (float)p->direction))
                - p->full_rotation;
        }
    }
    if (sitem->use_style == 13) {
        p->item_rotation = (float)atan2((double)(num3 * (float)p->direction),
                                        (double)(num2 * (float)p->direction))
            - p->full_rotation;
    }
    if (proj_to_shoot == 76) {
        float num7;
        float num8;
        float num9;
        int32_t num10;
        tr_tick_projectile_t *hp;

        proj_to_shoot += tr_rng_next_max(&sim->main_rand, 3, 39550u);
        num7 = (float)sim->world.screen_height / 1.0f;
        num5 /= num7 / 2.0f;
        if (num5 > 1.0f)
            num5 = 1.0f;
        num8 = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39557u) * 0.01f;
        num9 = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39558u) * 0.01f;
        num8 *= num5 + 0.25f;
        num9 *= num5 + 0.25f;
        rc = spawn_one(sim, p, sitem, point_x, point_y, num8, num9, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &num10);
        if (rc != TR_TICK_OK)
            return rc;
        hp = &sim->projectiles[num10];
        hp->ai[1] = 1.0f;
        num5 = num5 * 2.0f - 1.0f;
        if (num5 < -1.0f)
            num5 = -1.0f;
        if (num5 > 1.0f)
            num5 = 1.0f;
        num5 = (float)cs_math_round((double)(num5 * (float)sim->world.player_music_notes));
        num5 /= (float)sim->world.player_music_notes;
        hp->ai[0] = num5;
        return TR_TICK_OK;
    }
    if (sitem->type == 98 || sitem->type == 533) {
        float sx;
        float sy;

        sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39640u) * 0.01f;
        sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39641u) * 0.01f;
        rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 1319) {
        float sx;
        float sy;

        sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39645u) * 0.02f;
        sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39646u) * 0.02f;
        rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 3019) {
        float vx12;
        float vy12;
        float n20;
        float n21;
        float n19;

        vx12 = num2;
        vy12 = num3;
        n19 = vec_len_fna(vx12, vy12);
        vx12 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39701u) * 0.01f * n19 * 0.15f;
        vy12 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39702u) * 0.01f * n19 * 0.15f;
        n20 = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39703u) * 0.03f;
        n21 = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39704u) * 0.03f;
        vec_normalize_fna(&vx12, &vy12);
        vx12 *= n19;
        vy12 *= n19;
        n20 *= (float)tr_rng_next_range(&sim->main_rand, 50, 150, 39707u) * 0.01f;
        n21 *= (float)tr_rng_next_range(&sim->main_rand, 50, 150, 39708u) * 0.01f;
        n20 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39710u) * 0.025f;
        n21 += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39711u) * 0.025f;
        vec_normalize_fna(&n20, &n21);
        n20 *= n19;
        n21 *= n19;
        rc = spawn_one(sim, p, sitem, point_x, point_y, n20, n21, proj_to_shoot,
                       damage, knock_back, vx12, vy12, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 3029 || sitem->type == 4381) {
        /* Daedalus Stormbow / Blood Rain Bow: arrows from the sky.
         * Player.cs 39578-39645. */
        int is_dae = sitem->type == 3029;
        int32_t cnt;
        int32_t k;
        float mcx;
        float mcy;
        float mxw = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float myw = (float)sim->world.mouse_y + sim->world.screen_position.y;
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        if (is_dae) {
            cnt = 3;
            if (tr_proj_sets_fires_fewer_from_daedalus_stormbow(proj_to_shoot)) {
                if (tr_rng_next_max(&sim->main_rand, 3, 39582u) == 0)
                    cnt--;
            } else if (tr_rng_next_max(&sim->main_rand, 3, 39585u) == 0) {
                cnt++;
            }
        } else {
            cnt = tr_rng_next_range(&sim->main_rand, 1, 3, 39615u);
            if (tr_rng_next_max(&sim->main_rand, 3, 39616u) == 0)
                cnt++;
        }
        for (k = 0; k < cnt; k++) {
            float px;
            float py;
            float vx;
            float vy;
            float n4;
            float sx;
            float sy;
            float cx = p->position.x + (float)(p->width / 2);
            px = p->position.x + (float)p->width * 0.5f
                + (float)(tr_rng_next_max(&sim->main_rand, is_dae ? 201 : 61, 39590u)
                          * -p->direction)
                + (mxw - p->position.x);
            py = mcy - 600.0f;
            px = (px * 10.0f + cx) / 11.0f
                + (float)(is_dae ? tr_rng_next_range(&sim->main_rand, -100, 101, 39591u)
                                 : tr_rng_next_range(&sim->main_rand, -30, 31, 39591u));
            if (is_dae)
                py -= (float)(150 * k);
            else
                py -= 150.0f * (float)tr_rng_next_double(&sim->main_rand, 39620u);
            vx = mxw - px;
            vy = myw - py;
            if (vy < 0.0f)
                vy *= -1.0f;
            if (vy < 20.0f)
                vy = 20.0f;
            n4 = (float)sqrt((double)(vx * vx + vy * vy));
            n4 = speed / n4;
            vx *= n4;
            vy *= n4;
            if (is_dae) {
                sx = vx + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39603u) * 0.03f;
                sy = vy + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39604u) * 0.03f;
                sx *= (float)tr_rng_next_range(&sim->main_rand, 75, 150, 39605u) * 0.01f;
            } else {
                sx = vx + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 39636u) * 0.03f;
                sy = vy + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39637u) * 0.03f;
                sx *= (float)tr_rng_next_range(&sim->main_rand, 55, 80, 39638u) * 0.01f;
            }
            px += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 39606u);
            rc = spawn_one(sim, p, sitem, px, py, sx, sy, proj_to_shoot, damage, knock_back,
                           0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[slot].no_drop_item = 1;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3053) {
        /* Shadowflame Hex Doll. Player.cs 39672-39701. */
        int flag3 = p->item_animation <= p->item_time_max;
        float vx = num2;
        float vy = num3;
        float n17;
        float n18;
        vec_normalize_fna(&vx, &vy);
        vx *= 4.0f;
        vy *= 4.0f;
        if (!flag3) {
            float ax = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39681u);
            float ay = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 39681u);
            vec_normalize_fna(&ax, &ay);
            vx += ax;
            vy += ay;
        }
        vec_normalize_fna(&vx, &vy);
        vx *= sitem->shoot_speed;
        vy *= sitem->shoot_speed;
        n17 = (float)tr_rng_next_range(&sim->main_rand, 10, 80, 39688u) * 0.001f;
        if (tr_rng_next_max(&sim->main_rand, 2, 39689u) == 0)
            n17 *= -1.0f;
        n18 = (float)tr_rng_next_range(&sim->main_rand, 10, 80, 39692u) * 0.001f;
        if (tr_rng_next_max(&sim->main_rand, 2, 39693u) == 0)
            n18 *= -1.0f;
        if (flag3)
            n18 = (n17 = 0.0f);
        return spawn_one(sim, p, sitem, point_x, point_y, vx, vy, proj_to_shoot, damage,
                         knock_back, n18, n17, 0.0f, &slot);
    }
    if (sitem->type == 2797) {
        /* Player.cs 39722-39737. */
        float v14x = num2;
        float v14y = num3;
        float ai;
        float num22 = 3.14159274f * 2.0f / 3.0f;
        int32_t num23;
        int32_t m;
        vec_normalize_fna(&v14x, &v14y);
        v14x = v14x * 40.0f * sitem->scale;
        v14y = v14y * 40.0f * sitem->scale;
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 2797 CanHit");
        if (tr_collision_can_hit(&cq, point_x, point_y, 0, 0, point_x + v14x, point_y + v14y, 0, 0)) {
            point_x += v14x;
            point_y += v14y;
        }
        ai = (float)atan2((double)num3, (double)num2);
        num23 = tr_rng_next_range(&sim->main_rand, 4, 5, 39728u);
        if (tr_rng_next_max(&sim->main_rand, 4, 39729u) == 0)
            num23++;
        for (m = 0; m < num23; m++) {
            float num24 = (float)tr_rng_next_double(&sim->main_rand, 39733u) * 0.2f + 0.05f;
            float vx = num2;
            float vy = num3;
            vec_rotated_by(&vx, &vy, num22 * (float)tr_rng_next_double(&sim->main_rand, 39734u)
                                         - num22 / 2.0f);
            vx *= num24;
            vy *= num24;
            rc = spawn_one(sim, p, sitem, point_x, point_y, vx, vy, 444, damage, knock_back,
                           ai, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[slot].local_ai[0] = (float)proj_to_shoot;
            sim->projectiles[slot].local_ai[1] = speed;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 1930) {
        /* Razorpine. Player.cs 39758-39774. */
        int32_t cnt = 2 + tr_rng_next_max(&sim->main_rand, 3, 39759u);
        int32_t n;
        for (n = 0; n < cnt; n++) {
            float n30 = num2;
            float n31 = num3;
            float n32 = 0.025f * (float)n;
            float n4;
            float x;
            float y;
            n30 += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 39764u) * n32;
            n31 += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 39765u) * n32;
            n4 = (float)sqrt((double)(n30 * n30 + n31 * n31));
            n4 = speed / n4;
            n30 *= n4;
            n31 *= n4;
            x = point_x + num2 * (float)(cnt - n) * 1.75f;
            y = point_y + num3 * (float)(cnt - n) * 1.75f;
            rc = spawn_one(sim, p, sitem, x, y, n30, n31, proj_to_shoot, damage, knock_back,
                           (float)tr_rng_next_range(&sim->main_rand, 0, 10 * (n + 1), 39772u),
                           0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 1931 || sitem->type == 2750 || sitem->type == 3570) {
        /* Blizzard Staff, Meteor Staff, Lunar Flare: from above the cursor.
         * Player.cs 39775-39854. */
        int32_t cnt = sitem->type == 1931 ? 2 : (sitem->type == 2750 ? 1 : 3);
        int32_t k;
        float mcx;
        float mcy;
        float mxw = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float myw = (float)sim->world.mouse_y + sim->world.screen_position.y;
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < cnt; k++) {
            float cx = p->position.x + (float)(p->width / 2);
            float px = p->position.x + (float)p->width * 0.5f
                + (float)(tr_rng_next_max(&sim->main_rand, 201, 39778u) * -p->direction)
                + (mxw - p->position.x);
            float py = mcy - 600.0f;
            float vx;
            float vy;
            float n4;
            float ai2 = 0.0f;
            px = (px + cx) / 2.0f + (float)tr_rng_next_range(&sim->main_rand, -200, 201, 39779u);
            py -= (float)(100 * k);
            vx = mxw - px;
            if (sitem->type == 2750)
                vx += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39806u) * 0.03f;
            vy = myw - py;
            if (sitem->type == 3570)
                ai2 = vy + py;
            if (sitem->type != 3570 && p->grav_dir == -1.0f)
                vy = sim->world.screen_position.y + (float)sim->world.screen_height
                    - (float)sim->world.mouse_y - py;
            if (vy < 0.0f)
                vy *= -1.0f;
            if (vy < 20.0f)
                vy = 20.0f;
            n4 = (float)sqrt((double)(vx * vx + vy * vy));
            n4 = speed / n4;
            vx *= n4;
            vy *= n4;
            if (sitem->type == 1931) {
                float sx = vx + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39796u) * 0.02f;
                float sy = vy + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39797u) * 0.02f;
                rc = spawn_one(sim, p, sitem, px, py, sx, sy, proj_to_shoot, damage, knock_back,
                               0.0f, (float)tr_rng_next_max(&sim->main_rand, 5, 39798u), 0.0f,
                               &slot);
            } else if (sitem->type == 2750) {
                float sy = vy + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39823u) * 0.02f;
                int32_t t = proj_to_shoot + tr_rng_next_max(&sim->main_rand, 3, 39824u);
                float a1 = 0.5f + (float)tr_rng_next_double(&sim->main_rand, 39824u) * 0.3f;
                rc = spawn_one(sim, p, sitem, px, py, vx * 0.75f, sy * 0.75f, t, damage,
                               knock_back, 0.0f, a1, 0.0f, &slot);
            } else {
                rc = spawn_one(sim, p, sitem, px, py, vx / 2.0f, vy / 2.0f, proj_to_shoot,
                               damage, knock_back, 0.0f, ai2, 0.0f, &slot);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3065) {
        /* Star Wrath. Player.cs 39855-39879. */
        float v17x = sim->world.screen_position.x + (float)sim->world.mouse_x;
        float v17y = sim->world.screen_position.y + (float)sim->world.mouse_y;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        float num41 = v17y;
        int32_t k;
        if (num41 > cy - 200.0f)
            num41 = cy - 200.0f;
        for (k = 0; k < 3; k++) {
            float px = cx + (float)(-tr_rng_next_range(&sim->main_rand, 0, 401, 39862u)
                                    * p->direction);
            float py = cy + -600.0f;
            float vx;
            float vy;
            float sy;
            py -= (float)(100 * k);
            vx = v17x - px;
            vy = v17y - py;
            if (vy < 0.0f)
                vy *= -1.0f;
            if (vy < 20.0f)
                vy = 20.0f;
            vec_normalize_fna(&vx, &vy);
            vx *= speed;
            vy *= speed;
            sy = vy + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39876u) * 0.02f;
            rc = spawn_one(sim, p, sitem, px, py, vx, sy, proj_to_shoot, damage, knock_back,
                           0.0f, num41, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 2624) {
        /* Tsunami. Player.cs 39880-39893. */
        float num43 = 3.14159274f / 10.0f;
        int32_t num44 = 5;
        float v19x = num2;
        float v19y = num3;
        int flag4;
        int32_t k;
        vec_normalize_fna(&v19x, &v19y);
        v19x *= 40.0f;
        v19y *= 40.0f;
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 2624 CanHit");
        flag4 = tr_collision_can_hit(&cq, point_x, point_y, 0, 0, point_x + v19x, point_y + v19y,
                                     0, 0);
        for (k = 0; k < num44; k++) {
            float num46 = (float)k - ((float)num44 - 1.0f) / 2.0f;
            float vx = v19x;
            float vy = v19y;
            vec_rotated_by(&vx, &vy, num43 * num46);
            if (!flag4) {
                vx -= v19x;
                vy -= v19y;
            }
            rc = spawn_one(sim, p, sitem, point_x + vx, point_y + vy, num2, num3, proj_to_shoot,
                           damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[slot].no_drop_item = 1;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3107 || sitem->type == 1553 || sitem->type == 518
        || sitem->type == 1265) {
        /* Player.cs 39653-39656, 39902-39919: one shot with spread. */
        int32_t lo = sitem->type == 1265 ? -30 : -40;
        int32_t hi = sitem->type == 1265 ? 31 : 41;
        float m = sitem->type == 3107 ? 0.02f
            : (sitem->type == 1553 ? 0.005f : (sitem->type == 518 ? 0.04f : 0.03f));
        float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, lo, hi, 39903u) * m;
        float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, lo, hi, 39904u) * m;
        return spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                         knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 534) {
        /* Shotgun. Player.cs 40020-40029. */
        int32_t cnt = tr_rng_next_range(&sim->main_rand, 4, 6, 40021u);
        int32_t k;
        for (k = 0; k < cnt; k++) {
            float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40025u) * 0.05f;
            float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40026u) * 0.05f;
            rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 4703) {
        /* Quad-Barrel Shotgun. Player.cs 40030-40044. */
        float num70 = 3.14159274f / 2.0f;
        int32_t k;
        rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                       knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        for (k = 0; k < 7; k++) {
            float vx = num2;
            float vy = num3;
            float num72 = vec_len_fna(vx, vy);
            float nx;
            float ny;
            float f1;
            float fd;
            vec_safe_normalize(vx, vy, 0.0f, 0.0f, &nx, &ny);
            f1 = (float)tr_rng_next_double(&sim->main_rand, 40035u);
            vec_rotated_by(&nx, &ny, num70 * f1);
            fd = (float)tr_rng_next_double(&sim->main_rand, 40035u) * 2.0f - 1.0f;
            vx += nx * fd * 5.0f;
            vy += ny * fd * 5.0f;
            vec_safe_normalize(vx, vy, 0.0f, 0.0f, &vx, &vy);
            vx *= num72;
            vy *= num72;
            vx += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40039u) * 0.05f;
            vy += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40040u) * 0.05f;
            rc = spawn_one(sim, p, sitem, point_x, point_y, vx, vy, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 2188 || sitem->type == 1308 || sitem->type == 1569) {
        /* Venom Staff, Poison Staff, Vampire Knives: a widening fan of
         * re-normalized shots. Player.cs 40135-40180, 40200-40228. */
        int32_t cnt;
        int32_t k;
        if (sitem->type == 2188) {
            cnt = 4;
            if (tr_rng_next_max(&sim->main_rand, 3, 40137u) == 0)
                cnt++;
            if (tr_rng_next_max(&sim->main_rand, 4, 40140u) == 0)
                cnt++;
            if (tr_rng_next_max(&sim->main_rand, 5, 40143u) == 0)
                cnt++;
        } else if (sitem->type == 1308) {
            cnt = 3;
            if (tr_rng_next_max(&sim->main_rand, 3, 40163u) == 0)
                cnt++;
        } else {
            cnt = 4;
            if (tr_rng_next_max(&sim->main_rand, 2, 40202u) == 0)
                cnt++;
            if (tr_rng_next_max(&sim->main_rand, 4, 40205u) == 0)
                cnt++;
            if (tr_rng_next_max(&sim->main_rand, 8, 40208u) == 0)
                cnt++;
            if (tr_rng_next_max(&sim->main_rand, 16, 40211u) == 0)
                cnt++;
        }
        for (k = 0; k < cnt; k++) {
            float sx = num2;
            float sy = num3;
            float m = 0.05f * (float)k;
            float n4;
            sx += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40150u) * m;
            sy += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40151u) * m;
            n4 = (float)sqrt((double)(sx * sx + sy * sy));
            n4 = speed / n4;
            sx *= n4;
            sy *= n4;
            rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 1258) {
        /* Stynger. Player.cs 40181-40189. */
        float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40184u) * 0.01f;
        float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40185u) * 0.01f;
        point_x += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40186u) * 0.05f;
        point_y += (float)tr_rng_next_range(&sim->main_rand, -45, 36, 40187u) * 0.05f;
        return spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                         knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 964 || sitem->type == 1155 || sitem->type == 1801
        || sitem->type == 679 || sitem->type == 1156 || sitem->type == 4682
        || sitem->type == 2623) {
        /* Boomstick, Chlorophyte Partisan... fixed or random counts of
         * jittered copies. Player.cs 40190-40199, 40309-40364. */
        int32_t cnt;
        int32_t lo = -40;
        int32_t hi = 41;
        float m = 0.05f;
        int32_t k;
        switch (sitem->type) {
        case 964:
            cnt = tr_rng_next_range(&sim->main_rand, 3, 5, 40191u);
            lo = -35; hi = 36; m = 0.04f;
            break;
        case 1155:
            cnt = tr_rng_next_range(&sim->main_rand, 2, 5, 40310u);
            lo = -35; hi = 36; m = 0.02f;
            break;
        case 1801:
            cnt = tr_rng_next_range(&sim->main_rand, 2, 4, 40320u);
            lo = -35; hi = 36;
            break;
        case 679:
            cnt = 6;
            break;
        case 4682:
            cnt = 3;
            lo = -20; hi = 21; m = 0.1f;
            break;
        case 2623:
            cnt = 3;
            m = 0.1f;
            break;
        default:
            cnt = 3;
            break;
        }
        for (k = 0; k < cnt; k++) {
            float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, lo, hi, 40195u) * m;
            float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, lo, hi, 40196u) * m;
            rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 1244 || sitem->type == 1256) {
        /* Nimbus Rod, Crimson Rod. Player.cs 40257-40261. */
        rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                       knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        sim->projectiles[slot].ai[0] = (float)sim->world.mouse_x + sim->world.screen_position.x;
        sim->projectiles[slot].ai[1] = (float)sim->world.mouse_y + sim->world.screen_position.y;
        return TR_TICK_OK;
    }
    if (sitem->type == 1229) {
        /* Chlorophyte Shotbow. Player.cs 40262-40288. */
        int32_t cnt = 2;
        int32_t k;
        if (tr_rng_next_max(&sim->main_rand, 3, 40264u) == 0)
            cnt++;
        for (k = 0; k < cnt; k++) {
            float sx = num2;
            float sy = num3;
            int32_t r;
            for (r = 0; r < k && r < 3; r++) {
                sx += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40271u) * 0.04f;
                sy += (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40272u) * 0.04f;
            }
            rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[slot].no_drop_item = 1;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 1121) {
        /* Bee Gun. Player.cs 40289-40308; beeType/beeDamage/beeKB 10131-10155. */
        int32_t cnt = tr_rng_next_range(&sim->main_rand, 1, 4, 40290u);
        int32_t k;
        if (tr_rng_next_max(&sim->main_rand, 6, 40291u) == 0)
            cnt++;
        if (tr_rng_next_max(&sim->main_rand, 6, 40294u) == 0)
            cnt++;
        if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 3, 40297u) == 0)
            cnt++;
        for (k = 0; k < cnt; k++) {
            float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40303u) * 0.02f;
            float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -35, 36, 40304u) * 0.02f;
            int32_t btype;
            int32_t bdmg;
            float bkb;
            if (p->strong_bees && tr_rng_next_max(&sim->main_rand, 2, 10133u) == 0) {
                p->make_strong_bee = 1;
                btype = 566;
            } else {
                p->make_strong_bee = 0;
                btype = 181;
            }
            if (p->make_strong_bee)
                bdmg = damage + tr_rng_next_range(&sim->main_rand, 1, 4, 10145u);
            else
                bdmg = damage + tr_rng_next_max(&sim->main_rand, 2, 10147u);
            bkb = p->make_strong_bee ? 0.5f + knock_back * 1.1f : knock_back;
            /* .magic = true writes DamageType, schema-skipped. Player.cs 40306. */
            rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, btype, bdmg, bkb,
                           0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3210) {
        /* Toxic Flask. Player.cs 40365-40374. */
        float vx = num2;
        float vy = num3;
        float mul;
        vx += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 40367u) * 0.04f;
        vy += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 40368u) * 0.03f;
        vec_normalize_fna(&vx, &vy);
        mul = (float)tr_rng_next_range(&sim->main_rand, 70, 91, 40370u) * 0.1f;
        vx *= mul;
        vy *= mul;
        vx += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 40371u) * 0.04f;
        vy += (float)tr_rng_next_range(&sim->main_rand, -30, 31, 40372u) * 0.03f;
        return spawn_one(sim, p, sitem, point_x, point_y, vx, vy, proj_to_shoot, damage,
                         knock_back, (float)tr_rng_next_max(&sim->main_rand, 20, 40373u),
                         0.0f, 0.0f, &slot);
    }
    if (sitem->type == 3531) {
        /* Stardust Dragon Staff. Player.cs 40427-40471. */
        int32_t head = -1;
        int32_t tail = -1;
        int32_t k;
        int32_t n = sim->projectile_count;
        int32_t s145;
        int32_t s146;
        int32_t s147;
        int32_t s148;
        if (n > TR_TICK_SIM_PROJECTILE_CAP)
            n = TR_TICK_SIM_PROJECTILE_CAP;
        for (k = 0; k < n && k < 1000; k++) {
            const tr_tick_projectile_t *q = &sim->projectiles[k];
            if (q->active && q->owner == sim->world.my_player) {
                if (head == -1 && q->type == 625)
                    head = k;
                if (tail == -1 && q->type == 628)
                    tail = k;
                if (head != -1 && tail != -1)
                    break;
            }
        }
        if (head == -1 && tail == -1) {
            float px = (float)sim->world.mouse_x + sim->world.screen_position.x;
            float py = (float)sim->world.mouse_y + sim->world.screen_position.y;
            rc = spawn_one(sim, p, sitem, px, py, 0.0f, 0.0f, proj_to_shoot, damage, knock_back,
                           0.0f, 0.0f, 0.0f, &s145);
            if (rc != TR_TICK_OK)
                return rc;
            rc = spawn_one(sim, p, sitem, px, py, 0.0f, 0.0f, proj_to_shoot + 1, damage,
                           knock_back, (float)s145, 0.0f, 0.0f, &s146);
            if (rc != TR_TICK_OK)
                return rc;
            rc = spawn_one(sim, p, sitem, px, py, 0.0f, 0.0f, proj_to_shoot + 2, damage,
                           knock_back, (float)s146, 0.0f, 0.0f, &s147);
            if (rc != TR_TICK_OK)
                return rc;
            rc = spawn_one(sim, p, sitem, px, py, 0.0f, 0.0f, proj_to_shoot + 3, damage,
                           knock_back, (float)s147, 0.0f, 0.0f, &s148);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[s146].local_ai[1] = (float)s147;
            sim->projectiles[s147].local_ai[1] = (float)s148;
            sim->projectiles[s145].original_damage = sitem->damage;
            sim->projectiles[s146].original_damage = sitem->damage;
            sim->projectiles[s147].original_damage = sitem->damage;
            sim->projectiles[s148].original_damage = sitem->damage;
        } else if (head != -1 && tail != -1) {
            tr_tick_projectile_t *t = &sim->projectiles[tail];
            int32_t s149 = tr_f32_to_i32(t->ai[0]);
            int32_t s150;
            int32_t s151;
            rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot + 1,
                           damage, knock_back, (float)s149, 0.0f, 0.0f, &s150);
            if (rc != TR_TICK_OK)
                return rc;
            rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot + 2,
                           damage, knock_back, (float)s150, 0.0f, 0.0f, &s151);
            if (rc != TR_TICK_OK)
                return rc;
            sim->projectiles[s150].local_ai[1] = (float)s151;
            sim->projectiles[s150].net_update = 1;
            sim->projectiles[s150].ai[1] = 1.0f;
            sim->projectiles[s151].local_ai[1] = (float)tail;
            sim->projectiles[s151].net_update = 1;
            sim->projectiles[s151].ai[1] = 1.0f;
            t->ai[0] = (float)s151;
            t->net_update = 1;
            t->ai[1] = 1.0f;
            sim->projectiles[s150].original_damage = sitem->damage;
            sim->projectiles[s151].original_damage = sitem->damage;
            t->original_damage = sitem->damage;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 273 || sitem->type == 368 || sitem->type == 1826
        || sitem->type == 675 || sitem->type == 674 || sitem->type == 757) {
        /* Sword swings from MountedCenter. Player.cs 40692-40725. */
        float sc = tr_player_adjusted_item_scale(p, sitem);
        float dg = (float)p->direction * p->grav_dir;
        float am = (float)p->item_animation_max;
        float mcx;
        float mcy;
        int32_t first = proj_to_shoot;
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        if (sitem->type == 675)
            first = 972;
        else if (sitem->type == 757)
            first = 984;
        rc = spawn_one(sim, p, sitem, mcx, mcy, (float)p->direction, 0.0f, first, damage,
                       knock_back, dg, am, sc, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (sitem->type == 273)
            rc = spawn_one(sim, p, sitem, mcx, mcy, num2, num3, proj_to_shoot, damage,
                           knock_back, dg * 0.1f, 30.0f, sc, &slot);
        else if (sitem->type == 675)
            rc = spawn_one(sim, p, sitem, mcx, mcy, num2, num3, proj_to_shoot, damage / 2,
                           knock_back, dg, 32.0f, sc, &slot);
        else if (sitem->type == 674)
            rc = spawn_one(sim, p, sitem, mcx, mcy, (float)p->direction, 0.0f, 982, 0,
                           knock_back, dg, am, sc, &slot);
        else if (sitem->type == 757)
            rc = spawn_one(sim, p, sitem, mcx, mcy, num2 * 5.0f, num3 * 5.0f, proj_to_shoot,
                           damage, knock_back, dg, 18.0f, sc, &slot);
        return rc;
    }
    if (sitem->type == 4463 || sitem->type == 486 || sitem->type == 3540
        || sitem->type == 3854 || sitem->type == 4923 || sitem->type == 1910
        || sitem->type == 5134) {
        /* Plain shots with a fixed type or ai. Player.cs 40669, 40778,
         * 40790, 40868-40877. */
        int32_t t = proj_to_shoot;
        float a0 = 0.0f;
        float a1 = 0.0f;
        if (sitem->type == 3540)
            t = 630;
        else if (sitem->type == 3854)
            t = 705;
        else if (sitem->type == 4923)
            a1 = tr_player_adjusted_item_scale(p, sitem);
        else if (sitem->type == 1910)
            a0 = 1.0f;
        else if (sitem->type == 5134)
            a1 = 1.0f;
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, t, damage, knock_back,
                         a0, a1, 0.0f, &slot);
    }
    if (sitem->type == 3475 || sitem->type == 3930) {
        /* Vortex Beater, Celebration Mk2. Player.cs 40772-40777. */
        int32_t t = sitem->type == 3475 ? 615 : 714;
        float a0 = (float)(5 * tr_rng_next_range(&sim->main_rand, 0, 20, 40773u));
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, t, damage, knock_back,
                         a0, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 5451) {
        /* Player.cs 40781-40789: one at a time. */
        int32_t k;
        for (k = 0; k < sim->projectile_count && k < 1000; k++) {
            tr_tick_projectile_t *q = &sim->projectiles[k];
            if (q->active && q->type == proj_to_shoot && q->owner == p->who_am_i) {
                rc = tr_projectile_kill(sim, q);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                         knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 3546) {
        /* Celebration. Player.cs 40793-40802. */
        int32_t k;
        for (k = 0; k < 2; k++) {
            float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40797u) * 0.05f;
            float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40798u) * 0.05f;
            float rx = sx;
            float ry = sy;
            int32_t t;
            vec_rotated_by(&rx, &ry, -3.14159274f / 2.0f * (float)p->direction);
            vec_normalize_fna(&rx, &ry);
            t = 167 + tr_rng_next_max(&sim->main_rand, 4, 40800u);
            rc = spawn_one(sim, p, sitem, point_x + rx * 6.0f, point_y + ry * 6.0f, sx, sy, t,
                           damage, knock_back, 0.0f, 1.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3350) {
        /* Player.cs 40803-40812. */
        float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -1, 2, 40806u) * 0.5f;
        float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -1, 2, 40807u) * 0.5f;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 3350 CanHitLine");
        if (tr_collision_can_hit_line(&cq, cx, cy, 0, 0, point_x + sx * 2.0f,
                                      point_y + sy * 2.0f, 0, 0)) {
            point_x += sx;
            point_y += sy;
        }
        return spawn_one(sim, p, sitem, point_x, point_y - p->grav_dir * 4.0f, sx, sy,
                         proj_to_shoot, damage, knock_back, 0.0f,
                         (float)tr_rng_next_max(&sim->main_rand, 12, 40811u) / 6.0f, 0.0f,
                         &slot);
    }
    if (sitem->type == 3473) {
        /* Solar Eruption. Player.cs 40544-40548. */
        float ai4 = ((float)tr_rng_next_double(&sim->main_rand, 40545u) - 0.5f)
            * (3.14159274f / 4.0f);
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                         knock_back, 0.0f, ai4, 0.0f, &slot);
    }
    if (sitem->type == 3836) {
        /* Player.cs 40577-40580. */
        float ai6 = (float)tr_rng_next_double(&sim->main_rand, 40578u) * speed * 0.75f
            * (float)p->direction;
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                         knock_back, ai6, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 3858) {
        /* Sky Dragon's Fury. Player.cs 40581-40592. */
        if (p->alt_function_use == 2) {
            float ai7 = (0.3f + 0.7f * (float)tr_rng_next_double(&sim->main_rand, 40586u))
                * speed * 1.75f * (float)p->direction;
            return spawn_one(sim, p, sitem, point_x, point_y, num2 * 1.5f, num3 * 1.5f, 708,
                             (int32_t)((float)damage * 0.5f), knock_back + 4.0f, ai7, 0.0f,
                             0.0f, &slot);
        }
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                         knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 3859 || sitem->type == 3870) {
        /* Aerial Bane / Betsy's Wrath. Player.cs 40593-40615. */
        float v44x = num2 * 0.8f;
        float v44y = num3 * 0.8f;
        float nx;
        float ny;
        float deg = 3.14159274f / 180.0f * (float)(-p->direction);
        if (sitem->type == 3870) {
            float ox = num2;
            float oy = num3;
            vec_normalize_fna(&ox, &oy);
            ox = ox * 40.0f * sitem->scale;
            oy = oy * 40.0f * sitem->scale;
            if (!has_cq)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 3870 CanHit");
            if (tr_collision_can_hit(&cq, point_x, point_y, 0, 0, point_x + ox, point_y + oy,
                                     0, 0)) {
                point_x += ox;
                point_y += oy;
            }
        }
        vec_safe_normalize(v44x, v44y, 0.0f, -1.0f, &nx, &ny);
        if (sitem->type == 3859) {
            float f;
            for (f = -2.5f; f < 3.0f; f += 1.0f) {
                float vx = v44x + nx * f * 0.5f;
                float vy = v44y + ny * f * 0.5f;
                vec_rotated_by(&vx, &vy, f * deg);
                rc = spawn_one(sim, p, sitem, point_x, point_y, vx, vy, 710, damage,
                               knock_back, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            int32_t k;
            for (k = 0; k <= 2; k++) {
                float vx = v44x + nx * (float)k * 1.0f;
                float vy = v44y + ny * (float)k * 1.0f;
                vec_rotated_by(&vx, &vy, (float)k * deg);
                rc = spawn_one(sim, p, sitem, point_x, point_y, vx, vy, proj_to_shoot, damage,
                               knock_back, 0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (sitem->type == 3542) {
        /* Nebula Blaze. Player.cs 40616-40624. */
        float n168 = ((float)tr_rng_next_double(&sim->main_rand, 40617u) - 0.5f)
            * (3.14159274f / 4.0f) * 0.7f;
        int32_t k;
        float vx;
        float vy;
        float m;
        for (k = 0; k < 10; k++) {
            vx = num2;
            vy = num3;
            vec_rotated_by(&vx, &vy, n168);
            if (!has_cq)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 3542 CanHit");
            if (tr_collision_can_hit(&cq, point_x, point_y, 0, 0, point_x + vx * 100.0f,
                                     point_y + vy * 100.0f, 0, 0))
                break;
            n168 = ((float)tr_rng_next_double(&sim->main_rand, 40622u) - 0.5f)
                * (3.14159274f / 4.0f) * 0.7f;
        }
        vx = num2;
        vy = num3;
        vec_rotated_by(&vx, &vy, n168);
        m = 0.95f + (float)tr_rng_next_double(&sim->main_rand, 40625u) * 0.3f;
        return spawn_one(sim, p, sitem, point_x, point_y, vx * m, vy * m, proj_to_shoot,
                         damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 3788) {
        /* Onyx Blaster. Player.cs 40659-40668. */
        float num173 = 3.14159274f / 4.0f;
        int32_t k;
        float nx;
        float ny;
        float dx;
        float dy;
        vec_safe_normalize(num2, num3, 0.0f, 0.0f, &nx, &ny);
        for (k = 0; k < 2; k++) {
            int s;
            for (s = 0; s < 2; s++) {
                float a = (s == 0 ? num173 : 0.0f - num173)
                    * ((float)tr_rng_next_double(&sim->main_rand, 40662u) * 0.5f + 0.5f);
                float fd;
                float rx = nx;
                float ry = ny;
                vec_rotated_by(&rx, &ry, a);
                fd = (float)tr_rng_next_double(&sim->main_rand, 40662u) * 2.0f - 1.0f;
                rc = spawn_one(sim, p, sitem, point_x, point_y, num2 + rx * fd * 2.0f,
                               num3 + ry * fd * 2.0f, proj_to_shoot, damage, knock_back,
                               0.0f, 0.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        vec_safe_normalize(num2, num3, (float)p->direction, 0.0f, &dx, &dy);
        return spawn_one(sim, p, sitem, point_x, point_y, dx * (speed * 1.3f),
                         dy * (speed * 1.3f), 661, damage * 2, knock_back, 0.0f, 0.0f, 0.0f,
                         &slot);
    }
    if (sitem->type == 3006 || sitem->type == 3014 || sitem->type == 5065) {
        /* Player.cs 40495-40543 and 39850-39854 (5065, same as 3006); GetFarthestSpawnPositionOnLine 40915-40940. */
        float msx = (float)sim->world.mouse_x;
        float msy = (float)sim->world.mouse_y;
        float tx;
        float ty;
        float sx = num2;
        float sy = num3;
        int32_t guard = 0;

        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot %d CanHitLine",
                                    (int)sitem->type);
        /* 3006: Main.ReverseGravitySupport(Main.MouseScreen) + screenPosition
         * (Player.cs 40917, Main.cs 2900); 3014: Main.MouseWorld (Main.cs
         * 2703-2710). Same point, different float order when reversed. */
        tx = msx + sim->world.screen_position.x;
        ty = msy + sim->world.screen_position.y;
        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f) {
            if (sitem->type != 3014)
                ty = ((float)sim->world.screen_height - msy) + sim->world.screen_position.y;
            else
                ty = sim->world.screen_position.y + (float)sim->world.screen_height - msy;
        }
        limit_point(p, &tx, &ty);
        if (sitem->type != 3014) {
            float num2l = vec_len_fna(sx, sy);
            float num3l = vec_len_fna(tx - point_x, ty - point_y);
            float cx = p->position.x + (float)(p->width / 2) + (float)(p->direction * 16);
            float cy = p->position.y + (float)(p->height / 2);
            int32_t n = 0;

            while (tr_collision_can_hit_line(&cq, cx, cy, 0, 0, point_x, point_y, 0, 0)) {
                n++;
                point_x += sx;
                point_y += sy;
                if (vec_len_fna(point_x - tx, point_y - ty)
                    < 20.0f + fabsf(sx) + fabsf(sy)) {
                    point_x = tx;
                    point_y = ty;
                    break;
                }
                if (num2l * (float)n >= num3l) {
                    point_x = tx;
                    point_y = ty;
                    break;
                }
            }
            return spawn_one(sim, p, sitem, point_x, point_y, 0.0f, 0.0f, proj_to_shoot,
                             damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        } else {
            const tr_world_t *w = wu_wc(sim);
            int32_t n153;
            int32_t n154;
            int32_t n155;
            int flag5 = 0;
            float n156;
            float n157;
            float n158;

            while (tr_collision_can_hit_line(&cq, p->position.x, p->position.y, p->width,
                                             p->height, point_x, point_y, 1, 1)) {
                point_x += sx;
                point_y += sy;
                if (vec_len_fna(point_x - tx, point_y - ty)
                    < 20.0f + fabsf(sx) + fabsf(sy)) {
                    point_x = tx;
                    point_y = ty;
                    break;
                }
                if (++guard > 100000)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "ItemCheck_Shoot 3014 walk Player.cs 40504");
            }
            n153 = tr_f32_to_i32(point_y) / 16;
            n154 = tr_f32_to_i32(point_x) / 16;
            n155 = n153;
            for (;;) {
                if (!wu_in_array(w, n154, n153))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED ItemCheck_Shoot 3014 tile OOB Player.cs 40516");
                if (!(n153 < sim->world.max_tiles_y - 10 && n153 - n155 < 30
                      && !wu_solid_tile(sim, n154, n153)
                      && !tr_tile_sets_platforms((int32_t)wu_type(w, n154, n153))))
                    break;
                n153++;
            }
            if (!wu_solid_tile(sim, n154, n153)
                && !tr_tile_sets_platforms((int32_t)wu_type(w, n154, n153)))
                flag5 = 1;
            n156 = (float)(n153 * 16);
            n153 = n155;
            for (;;) {
                if (!wu_in_array(w, n154, n153))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED ItemCheck_Shoot 3014 tile OOB Player.cs 40524");
                if (!(n153 > 10 && n155 - n153 < 30 && !wu_solid_tile(sim, n154, n153)))
                    break;
                n153--;
            }
            n157 = (float)(n153 * 16 + 16);
            n158 = n156 - n157;
            if (n158 > (float)(16 * 15))
                n158 = (float)(16 * 15);
            n157 = n156 - n158;
            point_x = (float)(tr_f32_to_i32(point_x / 16.0f) * 16);
            if (!flag5)
                return spawn_one(sim, p, sitem, point_x, point_y, 0.0f, 0.0f, proj_to_shoot,
                                 damage, knock_back, n157, n158, 0.0f, &slot);
            return TR_TICK_OK;
        }
    }
    if (sitem->type == 46 || sitem->type == 190) {
        /* Light's Bane (46) Player.cs 40672-40691, Blade of Grass (190) 40726-40771;
         * GetZenithTarget Player.cs 38983-39003. */
        float mcx;
        float mcy;
        float dx = (float)p->direction;
        float dy = p->grav_dir;
        float scx;
        float scy;
        int32_t tgt;
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        if (sitem->type == 46) {
            float v54x;
            float v54y;
            float ai8 = 1.0f;
            int32_t dmg = damage;
            float fd;

            vec_safe_normalize((float)p->direction, p->grav_dir * 4.0f, 0.0f, 1.0f, &v54x,
                               &v54y);
            fd = (float)tr_rng_next_double(&sim->main_rand, 40674u) * 2.0f - 1.0f;
            vec_rotated_by(&v54x, &v54y, 3.14159274f * 2.0f * fd * 0.05f);
            scx = mcx + 70.0f * dx + v54x * -10.0f;
            scy = mcy + -40.0f * dy + v54y * -10.0f;
            tgt = zenith_target(sim, p, scx, scy, 50.0f);
            if (tgt >= 0) {
                const tr_tick_npc_t *n = &sim->npcs[tgt];
                float ox;
                float oy;
                circular(sim, (float)(n->width / 2), (float)(n->height / 2), &ox, &oy);
                scx = n->position.x + (float)(n->width / 2) + ox;
                scy = n->position.y + (float)(n->height / 2) + oy;
            } else {
                float ox;
                float oy;
                circular(sim, 20.0f, 20.0f, &ox, &oy);
                scx += ox;
                scy += oy;
            }
            if ((float)tr_rng_next_max(&sim->main_rand, 100, 40686u)
                < tr_player_class_crit(sim, p, 2)) {
                ai8 = 2.0f;
                dmg *= 2;
            }
            return spawn_one(sim, p, sitem, scx, scy, v54x * 0.001f, v54y * 0.001f,
                             proj_to_shoot, (int32_t)((double)dmg * 0.5), knock_back, ai8, 0.0f,
                             0.0f, &slot);
        } else {
            float v56x;
            float v56y;
            float v6x;
            float v6y;
            float num175;
            int32_t num176 = 60;
            float num177;
            float num178 = 16.0f;
            float num179;
            float v57x;
            float v57y;
            float v7x;
            float v7y;
            int32_t num180 = 0;
            float num181;
            float spx;
            float spy;
            int zen;

            scx = mcx + 70.0f * dx;
            scy = mcy + -40.0f * dy;
            tgt = zenith_target(sim, p, scx, scy, 150.0f);
            zen = tgt >= 0;
            if (zen) {
                const tr_tick_npc_t *n = &sim->npcs[tgt];
                /* NextVector2FromRectangle(Hitbox) Utils.cs 761. */
                scx = (float)tr_f32_to_i32(n->position.x)
                    + (float)tr_rng_next_double(&sim->main_rand, 40731u) * (float)n->width;
                scy = (float)tr_f32_to_i32(n->position.y)
                    + (float)tr_rng_next_double(&sim->main_rand, 40731u) * (float)n->height;
            } else {
                float ox;
                float oy;
                circular(sim, 20.0f, 20.0f, &ox, &oy);
                scx += ox;
                scy += oy;
            }
            {
                float fd = (float)tr_rng_next_double(&sim->main_rand, 40737u) * 2.0f - 1.0f;
                v56x = p->position.x + (float)(p->width / 2)
                    + fd * (float)p->width / 2.0f * dx;
                v56y = p->position.y + (float)(p->height / 2) + (float)(p->height / 2) * dy;
            }
            v6x = scx - v56x;
            v6y = scy - v56y;
            num175 = (3.14159274f + 3.14159274f * 2.0f
                      * (float)tr_rng_next_double(&sim->main_rand, 40739u) * 1.5f)
                * ((float)(-p->direction) * p->grav_dir);
            num177 = num175 / (float)num176;
            num179 = vec_len_fna(v6x, v6y);
            if (fabsf(num177) >= 0.17f)
                num177 *= 0.7f;
            v57x = num178;
            v57y = 0.0f;
            v7x = v57x;
            v7y = v57y;
            while (vec_len_fna(v7x, v7y) < num179 && num180 < num176) {
                num180++;
                v7x += v57x;
                v7y += v57y;
                vec_rotated_by(&v57x, &v57y, num177);
            }
            num181 = (float)atan2((double)v7y, (double)v7x);
            vec_safe_normalize(v6x, v6y, 0.0f, 1.0f, &spx, &spy);
            vec_rotated_by(&spx, &spy, 0.0f - num181 - num177);
            spx *= num178;
            spy *= num178;
            if (num180 == num176) {
                spx = (float)p->direction * num178;
                spy = 0.0f * num178;
            }
            if (!zen) {
                v56y -= p->grav_dir * 24.0f;
                vec_rotated_by(&spx, &spy,
                               (float)p->direction * p->grav_dir * (3.14159274f * 2.0f) * 0.14f);
            }
            return spawn_one(sim, p, sitem, v56x, v56y, spx, spy, proj_to_shoot,
                             (int32_t)((double)damage * 0.25), knock_back, num177,
                             (float)num180, 0.0f, &slot);
        }
    }
    if (sitem->type == 1572 || sitem->type == 2366 || sitem->type == 3571
        || sitem->type == 3569 || sitem->type == 5119) {
        /* Sentry staffs. Player.cs 40229-40256. */
        int hover = sitem->type == 3571 || sitem->type == 3569;
        int32_t n104 = tr_f32_to_i32((float)sim->world.mouse_x + sim->world.screen_position.x)
            / 16;
        int32_t n105 = tr_f32_to_i32((float)sim->world.mouse_y + sim->world.screen_position.y)
            / 16;
        float a0 = 0.0f;

        if (p->grav_dir == -1.0f)
            n105 = tr_f32_to_i32(sim->world.screen_position.y + (float)sim->world.screen_height
                                 - (float)sim->world.mouse_y) / 16;
        if (!hover) {
            const tr_world_t *w;

            if (!sim->ck)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot sentry world");
            w = wu_wc(sim);
            for (;;) {
                if (!(n105 < sim->world.max_tiles_y - 10))
                    break;
                if (!wu_in_array(w, n104 - 1, n105) || !wu_in_array(w, n104 + 1, n105))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED sentry Main.tile OOB Player.cs 40236");
                if (tr_player_solid_tile2(sim, n104, n105)
                    || tr_player_solid_tile2(sim, n104 - 1, n105)
                    || tr_player_solid_tile2(sim, n104 + 1, n105))
                    break;
                n105++;
            }
            n105--;
        }
        if (sitem->type == 1572)
            a0 = 60.0f;
        else if (sitem->type == 5119)
            a0 = 90.0f;
        rc = spawn_one(sim, p, sitem, (float)sim->world.mouse_x + sim->world.screen_position.x,
                       (float)(n105 * 16 - 24), 0.0f, 15.0f, proj_to_shoot, damage, knock_back,
                       a0, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        sim->projectiles[slot].original_damage = sitem->damage;
        return tr_player_update_max_turrets(sim, p);
    }
    if (sitem->type == 5117) {
        /* Player.cs 39751-39757. */
        float sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -15, 16, 39752u) * 0.075f;
        float sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -15, 16, 39753u) * 0.075f;
        int32_t frames = tr_proj_sets_main_proj_frames(sitem->shoot);
        int32_t n28 = tr_rng_next_max(&sim->main_rand, frames, 39754u);
        return spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot, damage,
                         knock_back, 0.0f, (float)n28, 0.0f, &slot);
    }
    if (sitem->type == 4952) {
        /* Player.cs 39965-39978. */
        float ax;
        float ay;
        float bx;
        float by;
        float vx;
        float vy;
        float n58;
        float mcx;
        float mcy;
        float px;
        float py;
        const tr_world_t *w;
        int32_t tx;
        int32_t ty;
        float a;

        circular(sim, 1.0f, 1.0f, &ax, &ay);
        a = 0.0f + 3.14159274f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 764u);
        bx = (float)cos((double)a) * 3.0f;
        by = (float)sin((double)a) * 3.0f;
        vx = ax + bx;
        vy = ay + by;
        if (vy > 0.0f)
            vy *= -1.0f;
        n58 = (float)p->item_animation / (float)p->item_animation_max * 0.66f
            + (float)p->misc_counter / 300.0f;
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        px = mcx + (float)(p->direction * 15);
        py = mcy + p->grav_dir * 3.0f;
        if (!sim->ck)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 4952 world");
        w = wu_wc(sim);
        tx = tr_f32_to_i32(px) >> 4;
        ty = tr_f32_to_i32(py) >> 4;
        if (!wu_in_array(w, tx, ty))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ItemCheck_Shoot 4952 Main.tile OOB Player.cs 39973");
        if (wu_nactive(w, tx, ty) && wu_solid(sim, wu_type(w, tx, ty))
            && !wu_solid_top(sim, wu_type(w, tx, ty))
            && !tr_tile_sets_platforms((int32_t)wu_type(w, tx, ty))) {
            px = mcx;
            py = mcy;
        }
        return spawn_one(sim, p, sitem, px, py, vx, vy, proj_to_shoot, damage, knock_back,
                         -1.0f, fmodf(n58, 1.0f), 0.0f, &slot);
    }
    if (sitem->type == 4953) {
        /* Player.cs 39979-40019. */
        float num59 = 3.14159274f / 10.0f;
        int32_t num60 = 5;
        float v22x = num2;
        float v22y = num3;
        int num61;
        int32_t num62;
        int32_t num63;
        float num64;
        float v23x;
        float v23y;
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float ox;
        float oy;
        float v24x;
        float v24y;
        float w2x;
        float w2y;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        float dist;
        float lerp;
        float v3x;
        float v3y;
        int32_t t = proj_to_shoot;
        int32_t dmg = damage;

        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        vec_normalize_fna(&v22x, &v22y);
        v22x *= 40.0f;
        v22y *= 40.0f;
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 4953 CanHit");
        num61 = tr_collision_can_hit(&cq, point_x, point_y, 0, 0, point_x + v22x,
                                     point_y + v22y, 0, 0);
        num62 = (p->item_animation_max - p->item_animation) / 2;
        num63 = num62;
        if (p->direction == 1)
            num63 = 4 - num62;
        num64 = (float)num63 - ((float)num60 - 1.0f) / 2.0f;
        v23x = v22x;
        v23y = v22y;
        vec_rotated_by(&v23x, &v23y, num59 * num64);
        if (!num61) {
            v23x -= v22x;
            v23y -= v22y;
        }
        ox = point_x + v23x;
        oy = point_y + v23y;
        v24x = mwx - ox;
        v24y = mwy - oy;
        vec_normalize_fna(&v24x, &v24y);
        vec_safe_normalize(v24x, v24y, 0.0f, -1.0f, &v24x, &v24y);
        w2x = (cx + num2) - cx;
        w2y = (cy + num3) - cy;
        vec_normalize_fna(&w2x, &w2y);
        vec_safe_normalize(w2x, w2y, 0.0f, -1.0f, &w2x, &w2y);
        dist = vec_len_fna(mwx - cx, mwy - cy);
        if (dist < 40.0f)
            lerp = 1.0f;
        else if (dist > 100.0f)
            lerp = 0.0f;
        else
            lerp = (dist - 100.0f) / (40.0f - 100.0f);
        if (lerp > 0.0f) {
            float dx;
            float dy;
            float lx = v24x + (w2x - v24x) * lerp;
            float ly = v24y + (w2y - v24y) * lerp;
            vec_safe_normalize(num2, num3, 0.0f, -1.0f, &dx, &dy);
            vec_safe_normalize(lx, ly, dx, dy, &v24x, &v24y);
        }
        v3x = v24x * speed;
        v3y = v24y * speed;
        if (num62 == 2) {
            t = 932;
            dmg *= 2;
        }
        if (t == 932) {
            float ai3 = fmodf((float)p->misc_counter / 300.0f * 12.0f, 1.0f);
            vec_safe_normalize(v3x, v3y, 0.0f, 0.0f, &v3x, &v3y);
            v3x *= speed * 2.0f;
            v3y *= speed * 2.0f;
            return spawn_one(sim, p, sitem, ox, oy, v3x, v3y, t, dmg, knock_back, 0.0f, ai3,
                             0.0f, &slot);
        }
        rc = spawn_one(sim, p, sitem, ox, oy, v3x, v3y, t, dmg, knock_back, 0.0f, 0.0f, 0.0f,
                       &slot);
        if (rc != TR_TICK_OK)
            return rc;
        sim->projectiles[slot].no_drop_item = 1;
        return TR_TICK_OK;
    }
    if (sitem->type == 3787) {
        /* Player.cs 40640-40658. */
        float two_pi = 3.14159274f * 2.0f;
        float f = (float)tr_rng_next_double(&sim->main_rand, 40641u) * two_pi;
        float l;
        float v51x;
        float v51y;
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float v5x;
        float v5y;
        float v52x;
        float v52y;
        int32_t k;

        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        l = 20.0f + (60.0f - 20.0f) * (float)tr_rng_next_double(&sim->main_rand, 40644u);
        v51x = point_x + (float)cos((double)f) * l;
        v51y = point_y + (float)sin((double)f) * l;
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 3787 CanHit");
        for (k = 0; k < 50; k++) {
            float nx;
            float ny;
            l = 20.0f + (60.0f - 20.0f) * (float)tr_rng_next_double(&sim->main_rand, 40646u);
            v51x = point_x + (float)cos((double)f) * l;
            v51y = point_y + (float)sin((double)f) * l;
            vec_safe_normalize(v51x - point_x, v51y - point_y, 1.0f, 0.0f, &nx, &ny);
            if (tr_collision_can_hit(&cq, point_x, point_y, 0, 0, v51x + nx * 8.0f,
                                     v51y + ny * 8.0f, 0, 0))
                break;
            f = (float)tr_rng_next_double(&sim->main_rand, 40650u) * two_pi;
        }
        v5x = mwx - v51x;
        v5y = mwy - v51y;
        vec_safe_normalize(num2, num3, 0.0f, 1.0f, &v52x, &v52y);
        v52x *= speed;
        v52y *= speed;
        vec_safe_normalize(v5x, v5y, v52x, v52y, &v5x, &v5y);
        v5x *= speed;
        v5y *= speed;
        v5x = v5x + (v52x - v5x) * 0.25f;
        v5y = v5y + (v52y - v5y) * 0.25f;
        return spawn_one(sim, p, sitem, v51x, v51y, v5x, v5y, proj_to_shoot, damage,
                         knock_back, 0.0f, 0.0f, 0.0f, &slot);
    }
    if (sitem->type == 4956) {
        /* Zenith. Player.cs 40549-40576; FinalFractalHelper.GetRandomProfileIndex
         * (FinalFractalHelper.cs 61-96: 21 profiles in dictionary order). */
        static const int32_t profiles[21] = {
            65, 1123, 46, 121, 190, 368, 674, 273, 675, 2880, 989,
            1826, 3063, 3065, 757, 155, 795, 3018, 4144, 3507, 4956
        };
        int32_t n161;
        int32_t idx;
        int32_t n162;
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float mcx;
        float mcy;
        float v42x;
        float v42y;
        float ai5;

        if (p->item_time == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "ItemCheck_Shoot 4956 itemTime 0 Player.cs 40550");
        n161 = (p->item_animation_max - p->item_animation) / p->item_time;
        idx = tr_rng_next_max(&sim->main_rand, 21, 89u);
        n162 = profiles[idx];
        if (n162 == 4956) {
            /* list.RemoveAt(index): 4956 is last, so the first 20 remain. */
            idx = tr_rng_next_max(&sim->main_rand, 20, 92u);
            n162 = profiles[idx];
        }
        if (n161 == 0)
            n162 = 4956;
        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        limit_point(p, &mwx, &mwy);
        rc = mounted_center(sim, p, &mcx, &mcy);
        if (rc != TR_TICK_OK)
            return rc;
        v42x = mwx - mcx;
        v42y = mwy - mcy;
        if (n161 == 1 || n161 == 2) {
            int32_t tgt = zenith_target(sim, p, mwx, mwy, 400.0f);
            int flag6 = n161 == 2;
            if (tgt >= 0) {
                const tr_tick_npc_t *n = &sim->npcs[tgt];
                v42x = n->position.x + (float)(n->width / 2) - mcx;
                v42y = n->position.y + (float)(n->height / 2) - mcy;
            }
            if (n161 == 1 && tgt < 0)
                flag6 = 1;
            if (flag6) {
                float ox;
                float oy;
                circular(sim, 150.0f, 150.0f, &ox, &oy);
                v42x += ox;
                v42y += oy;
            }
        }
        ai5 = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 40574u);
        return spawn_one(sim, p, sitem, point_x, point_y, v42x / 2.0f, v42y / 2.0f,
                         proj_to_shoot, damage, knock_back, ai5, (float)n162, 0.0f, &slot);
    }
    if (sitem->type == 4270) {
        /* Sharp Tears. Player.cs 40045-40052; FindSharpTearsSpot Player.cs 40969-41016 and
         * FindSharpTearsOpening Player.cs 41018-41033 (Collision.AimingLaserScan, 3 samples). */
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float ox;
        float oy;
        float v25x;
        float v25y;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        float vtx;
        float vty;
        float dx;
        float dy;
        float samples[3];
        float mn = INFINITY;
        float tsx;
        float tsy;
        int32_t ptx;
        int32_t pty;
        int32_t r1x, r1y, r1r, r1b, r2x, r2y, r2r, r2b, ix, iy, ir, ib;
        int32_t j;
        int32_t k;
        int32_t *l1 = NULL;
        int32_t *l2 = NULL;
        int32_t n1 = 0;
        int32_t n2 = 0;
        int32_t sx;
        int32_t sy;
        int32_t a17;
        int32_t b17;
        float v26x;
        float v26y;
        float v27x;
        float v27y;

        if (!has_cq || !sim->ck)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 4270 world");
        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        limit_point(p, &mwx, &mwy);
        circular(sim, 8.0f, 8.0f, &ox, &oy);
        v25x = mwx + ox;
        v25y = mwy + oy;
        vtx = v25x - cx;
        vty = v25y - cy;
        vec_safe_normalize(vtx, vty, 0.0f, 0.0f, &dx, &dy);
        if (tr_collision_laser_scan(&cq, cx, cy, dx, dy, 4.0f, vec_len_fna(vtx, vty), samples,
                                    3)
            != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "LaserScan Collision.cs");
        for (k = 0; k < 3; k++)
            if (samples[k] < mn)
                mn = samples[k];
        tsx = cx + dx * mn;
        tsy = cy + dy * mn;
        ptx = tr_f32_to_i32(tsx) >> 4;
        pty = tr_f32_to_i32(tsy) >> 4;
        /* Rectangle(point, 1, 1).Inflate(6, 16) and Intersect with the
         * world inflated by -40 (FNA Rectangle.Intersect). */
        r1x = ptx - 6;
        r1y = pty - 16;
        r1r = r1x + 13;
        r1b = r1y + 33;
        r2x = 40;
        r2y = 40;
        r2r = 40 + (sim->world.max_tiles_x - 80);
        r2b = 40 + (sim->world.max_tiles_y - 80);
        if (r2x < r1r && r1x < r2r && r2y < r1b && r1y < r2b) {
            ix = r1x > r2x ? r1x : r2x;
            iy = r1y > r2y ? r1y : r2y;
            ir = r1r < r2r ? r1r : r2r;
            ib = r1b < r2b ? r1b : r2b;
        } else {
            ix = iy = ir = ib = 0;
        }
        l1 = (int32_t *)malloc(sizeof(int32_t) * 2 * (size_t)((ir - ix + 1) * (ib - iy + 1) + 1));
        l2 = (int32_t *)malloc(sizeof(int32_t) * 2 * (size_t)((ir - ix + 1) * (ib - iy + 1) + 1));
        if (!l1 || !l2) {
            free(l1);
            free(l2);
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "FindSharpTearsSpot alloc");
        }
        for (j = ix; j <= ir; j++) {
            for (k = iy; k <= ib; k++) {
                float ddx;
                float ddy;
                int open;
                if (!tr_player_solid_tile2(sim, j, k))
                    continue;
                ddx = tsx - (float)(j * 16 + 8);
                ddy = tsy - (float)(k * 16 + 8);
                if ((float)sqrt((double)(ddx * ddx + ddy * ddy)) > 200.0f)
                    continue;
                open = (j > ptx && !wu_solid_tile(sim, j - 1, k))
                    || (j < ptx && !wu_solid_tile(sim, j + 1, k))
                    || (k > pty && !wu_solid_tile(sim, j, k - 1))
                    || (k < pty && !wu_solid_tile(sim, j, k + 1));
                if (open) {
                    l1[2 * n1] = j;
                    l1[2 * n1 + 1] = k;
                    n1++;
                } else {
                    l2[2 * n2] = j;
                    l2[2 * n2 + 1] = k;
                    n2++;
                }
            }
        }
        if (n1 == 0 && n2 == 0) {
            /* (Center.ToTileCoordinates().ToVector2() + NextVector2Square(-2, 2)).ToPoint() */
            float qx = (float)(tr_f32_to_i32(cx) >> 4)
                + ((2.0f - -2.0f) * (float)tr_rng_next_double(&sim->main_rand, 760u) + -2.0f);
            float qy = (float)(tr_f32_to_i32(cy) >> 4)
                + ((2.0f - -2.0f) * (float)tr_rng_next_double(&sim->main_rand, 760u) + -2.0f);
            l1[0] = tr_f32_to_i32(qx);
            l1[1] = tr_f32_to_i32(qy);
            n1 = 1;
        }
        if (n1 > 0) {
            k = tr_rng_next_max(&sim->main_rand, n1, 41014u);
            sx = l1[2 * k];
            sy = l1[2 * k + 1];
        } else {
            k = tr_rng_next_max(&sim->main_rand, n2, 41014u);
            sx = l2[2 * k];
            sy = l2[2 * k + 1];
        }
        free(l1);
        free(l2);
        a17 = tr_rng_next_max(&sim->main_rand, 17, 40049u);
        b17 = tr_rng_next_max(&sim->main_rand, 17, 40049u);
        v26x = (float)sx * 16.0f + (float)a17;
        v26y = (float)sy * 16.0f + (float)b17;
        vec_safe_normalize(v25x - v26x, v25y - v26y, 0.0f, -1.0f, &v27x, &v27y);
        v27x *= 16.0f;
        v27y *= 16.0f;
        return spawn_one(sim, p, sitem, v26x, v26y, v27x, v27y, proj_to_shoot, damage,
                         knock_back, 0.0f,
                         (float)tr_rng_next_double(&sim->main_rand, 40051u) * 0.5f + 0.6f, 0.0f,
                         &slot);
    }
    if (sitem->type == 4715 || sitem->type == 4722) {
        /* Guitars. Player.cs 40053-40125; GetSparkleGuitarTarget 38967-38980. */
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        int32_t rx = tr_f32_to_i32(cx - 1000.0f / 2.0f);
        int32_t ry = tr_f32_to_i32(cy - 800.0f / 2.0f);
        int32_t valid[200];
        int32_t nv = 0;
        int32_t i2;
        float tx;
        float ty;
        float vx;
        float vy;
        float a;

        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        for (i2 = 0; i2 < 200 && i2 < sim->npc_count; i2++) {
            const tr_tick_npc_t *n = &sim->npcs[i2];
            int32_t nx = tr_f32_to_i32(n->position.x);
            int32_t ny = tr_f32_to_i32(n->position.y);
            if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                  && !n->friendly && !n->immortal))
                continue;
            if (rx < nx + n->width && nx < rx + 1000 && ry < ny + n->height && ny < ry + 800)
                valid[nv++] = i2;
        }
        tx = mwx;
        ty = mwy;
        if (nv > 0) {
            const tr_tick_npc_t *n =
                &sim->npcs[valid[tr_rng_next_max(&sim->main_rand, nv, 40056u)]];
            tx = n->position.x + (float)(n->width / 2) + n->velocity.x * 20.0f;
            ty = n->position.y + (float)(n->height / 2) + n->velocity.y * 20.0f;
        }
        vx = tx - cx;
        vy = ty - cy;
        if (sitem->type == 4715) {
            float l;
            float ex;
            float ey;
            if (nv == 0) {
                float ox;
                float oy;
                circular(sim, 24.0f, 24.0f, &ox, &oy);
                tx += ox;
                ty += oy;
                l = vec_len_fna(vx, vy);
                if (l > 700.0f) {
                    float m = 700.0f / l;
                    vx *= m;
                    vy *= m;
                    tx = cx + vx;
                    ty = cy + vy;
                }
            }
            a = 0.0f + 3.14159274f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 764u);
            ex = (float)cos((double)a);
            ey = (float)sin((double)a);
            if (ey > 0.0f) {
                ex *= -1.0f;
                ey *= -1.0f;
            }
            if (fabsf(ey) < 0.5f)
                ey = (0.0f - (float)tr_rng_next_double(&sim->main_rand, 40074u)) * 0.5f - 0.5f;
            l = vec_len_fna(vx, vy) * 2.0f;
            ex *= l;
            ey *= l;
            return spawn_one(sim, p, sitem, point_x, point_y, ex, ey, proj_to_shoot, damage,
                             knock_back, tx, ty, 0.0f, &slot);
        } else {
            float ex;
            float ey;
            float num78;
            float num80;
            float v34x;
            float v34y;
            float v35x = 0.0f;
            float v35y = 0.0f;
            float v36x;
            float v36y;
            float lerp2;
            int32_t k;

            a = 0.0f + 3.14159274f * 2.0f * (float)tr_rng_next_double(&sim->main_rand, 764u);
            ex = (float)cos((double)a);
            ey = (float)sin((double)a);
            if (nv == 0) {
                float ox;
                float oy;
                float l;
                float vl;
                float num76;
                circular(sim, 24.0f, 24.0f, &ox, &oy);
                tx += ox;
                ty += oy;
                l = vec_len_fna(vx, vy);
                if (l > 700.0f) {
                    float m = 700.0f / l;
                    vx *= m;
                    vy *= m;
                    tx = cx + vx;
                    ty = cy + vy;
                }
                vl = vec_len_fna(p->velocity.x, p->velocity.y);
                num76 = vl < 0.0f ? 0.0f : (vl > 6.0f ? 1.0f : (vl - 0.0f) / (6.0f - 0.0f));
                num76 *= 0.8f;
                ex *= 1.0f - num76;
                ey *= 1.0f - num76;
                ex += p->velocity.x * num76;
                ey += p->velocity.y * num76;
                vec_safe_normalize(ex, ey, 1.0f, 0.0f, &ex, &ey);
            }
            num78 = ((float)tr_rng_next_double(&sim->main_rand, 40104u) * 2.0f - 1.0f)
                * 3.14159274f * (1.0f / 60.0f) * 0.5f * 1.0f;
            num80 = 12.0f + (float)tr_rng_next_double(&sim->main_rand, 40106u) * 2.0f;
            v34x = ex * num80;
            v34y = ey * num80;
            v36x = v34x;
            v36y = v34y;
            for (k = 0; (float)k < 60.0f / 2.0f; k++) {
                v35x += v36x;
                v35y += v36y;
                vec_rotated_by(&v36x, &v36y, num78);
            }
            {
                float am = (float)p->item_animation_max;
                float an = (float)p->item_animation;
                /* GetLerpValue(itemAnimationMax, 0, itemAnimation, clamped). */
                if (am < 0.0f) {
                    lerp2 = an < am ? 0.0f : (an > 0.0f ? 1.0f : (an - am) / (0.0f - am));
                } else {
                    if (an < 0.0f)
                        lerp2 = 1.0f;
                    else if (an > am)
                        lerp2 = 0.0f;
                    else
                        lerp2 = (an - am) / (0.0f - am);
                }
            }
            return spawn_one(sim, p, sitem, tx + -v35x, ty + -v35y, v34x, v34y, proj_to_shoot,
                             damage, knock_back, num78, lerp2, 0.0f, &slot);
        }
    }
    if (sitem->type == 4262) {
        /* Player.cs 39921-39964: WorldUtils.Find with Searches.Down(31) and
         * Conditions.MysticSnake (Conditions.cs 32-41, Searches.cs 56-64). */
        float num52 = 2.6666667f;
        float num54 = fabsf((float)sim->world.mouse_x + sim->world.screen_position.x
                            - p->position.x) / 16.0f;
        int32_t num53;
        float cx = p->position.x + (float)(p->width / 2);
        float cy = p->position.y + (float)(p->height / 2);
        int32_t ptx = tr_f32_to_i32(cx) >> 4;
        int32_t pty = tr_f32_to_i32(cy) >> 4;
        int32_t n55;
        const tr_world_t *w;

        if (!has_cq || !sim->ck)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot 4262 world");
        w = wu_wc(sim);
        if (p->direction < 0)
            num54 += 1.0f;
        num53 = tr_f32_to_i32(num54);
        if (num53 > 15)
            num53 = 15;
        for (n55 = num53; n55 >= 0; n55--) {
            int32_t fx;
            int32_t fy = -1;
            int32_t i3;
            int32_t num56;

            if (!tr_collision_can_hit_line(&cq, cx, cy, 1, 1,
                                           cx + (float)(16 * n55 * p->direction), cy, 1, 1))
                continue;
            fx = ptx + p->direction * n55;
            for (i3 = 0; i3 < 31 && pty + i3 < sim->world.max_tiles_y; i3++) {
                int32_t t;
                if (!wu_in_array(w, fx, pty + i3))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED 4262 MysticSnake OOB Conditions.cs 36");
                if (!wu_active(w, fx, pty + i3))
                    continue;
                t = (int32_t)wu_type(w, fx, pty + i3);
                if (!tr_tile_sets_main_tile_cut(t) && t != 504) {
                    fy = pty + i3;
                    break;
                }
            }
            if (fy < 0)
                continue;
            num56 = fy;
            for (;;) {
                if (!wu_in_array(w, fx, num56 - 1))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED 4262 Main.tile OOB Player.cs 39940");
                if (!wu_active(w, fx, num56 - 1))
                    break;
                num56--;
                if (num56 < 10 || fy - num56 > 7) {
                    num56 = -1;
                    break;
                }
            }
            if (num56 >= 10) {
                int32_t k;
                fy = num56;
                for (k = 0; k < sim->projectile_count && k < 1000; k++) {
                    tr_tick_projectile_t *q = &sim->projectiles[k];
                    if (q->active && q->owner == p->who_am_i && q->type == proj_to_shoot) {
                        if (q->ai[1] == 2.0f) {
                            q->time_left = 4;
                        } else {
                            rc = tr_projectile_kill(sim, q);
                            if (rc != TR_TICK_OK)
                                return rc;
                        }
                    }
                }
                return spawn_one(sim, p, sitem, (float)(fx * 16 + 8),
                                 (float)(fy * 16 + 8 - 16), 0.0f, 0.0f - num52, proj_to_shoot,
                                 damage, knock_back, (float)(fy * 16 + 8 - 16), 0.0f, 0.0f,
                                 &slot);
            }
        }
        return TR_TICK_OK;
    }
    if ((sitem->type >= 3818 && sitem->type <= 3820) || (sitem->type >= 3824 && sitem->type <= 3826)
        || (sitem->type >= 3829 && sitem->type <= 3834)) {
        /* DD2 sentries. Player.cs 40819-40855; PayDD2CrystalsBeforeUse 35348,
         * FindSentryRestingSpot Player.cs 43380-43424, GetBallistraShotDelay
         * Projectile.cs 49413-49426, GetExplosiveTrapCooldown 49768-49778. */
        int32_t need = 10;
        int32_t k;
        int32_t check = sitem->shoot;
        float mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        int32_t snum;
        int32_t ti;
        int32_t world_x;
        int32_t world_y;
        int32_t push = 41;
        float a0 = 0.0f;
        float a1 = 0.0f;
        float l0 = 0.0f;
        const tr_world_t *w;

        for (k = 0; k < need; k++) {
            int32_t i4;
            for (i4 = 57; i4 != -1; i4--) {
                tr_tick_item_t *ci = &p->inventory[i4];
                if (ci->stack > 0 && ci->type == 3822) {
                    ci->stack--;
                    if (ci->stack <= 0) {
                        rc = tr_item_set_defaults_in_place(sim,ci, 0);
                        if (rc != TR_TICK_OK)
                            return rc;
                        /* Item.cs 48332-48335. */
                        ci->player_index_the_item_is_reserved_for =
                            (sim->world.net_mode == 1 || sim->world.net_mode == 2)
                                ? 255 : sim->world.my_player;
                    }
                    break;
                }
            }
        }
        if (sim->world.my_player >= 0 && sim->world.my_player < TR_TICK_SIM_PLAYER_CAP
            && sim->players[sim->world.my_player].grav_dir == -1.0f)
            mwy = sim->world.screen_position.y + (float)sim->world.screen_height
                - (float)sim->world.mouse_y;
        limit_point(p, &mwx, &mwy);
        snum = tr_f32_to_i32(mwx) / 16;
        ti = tr_f32_to_i32(mwy) / 16;
        world_x = snum * 16 + 8;
        switch (check) {
        case 663: case 677: case 678:
            world_x += p->direction;
            break;
        case 665:
            push += 2;
            break;
        case 667:
            push += 3;
            break;
        case 691: case 692: case 693:
            push = 20;
            world_x += p->direction;
            push += 2;
            break;
        default:
            break;
        }
        if (!sim->ck)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "FindSentryRestingSpot world");
        w = wu_wc(sim);
        for (;;) {
            if (!(ti < sim->world.max_tiles_y - 10))
                break;
            if (!wu_in_array(w, snum - 1, ti) || !wu_in_array(w, snum + 1, ti))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED FindSentryRestingSpot OOB Player.cs 43414");
            if (tr_player_solid_tile2(sim, snum, ti) || tr_player_solid_tile2(sim, snum - 1, ti)
                || tr_player_solid_tile2(sim, snum + 1, ti))
                break;
            ti++;
        }
        ti++;
        ti--;
        push -= 14;
        world_y = ti * 16;
        switch (sitem->type) {
        case 3824: case 3825: case 3826:
            a0 = 1.0f;
            a1 = 160.0f;
            if (p->set_squire_t3)
                a1 = 100.0f;
            if (p->ballista_panic)
                a1 = 60.0f;
            if (p->ballista_panic && p->set_squire_t3)
                a1 = 30.0f;
            break;
        case 3832: case 3833: case 3834:
            l0 = 90.0f;
            if (p->set_huntress_t2)
                l0 = 60.0f;
            if (p->set_huntress_t3)
                l0 = 30.0f;
            break;
        case 3818:
            a0 = 1.0f;
            a1 = 80.0f;
            break;
        case 3819:
            a0 = 1.0f;
            a1 = 70.0f;
            break;
        case 3820:
            a0 = 1.0f;
            a1 = 60.0f;
            break;
        default:
            break;
        }
        rc = spawn_one(sim, p, sitem, (float)world_x, (float)(world_y - push), 0.0f, 0.0f,
                       proj_to_shoot, damage, knock_back, a0, a1, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        sim->projectiles[slot].original_damage = sitem->damage;
        sim->projectiles[slot].local_ai[0] = l0;
        return tr_player_update_max_turrets(sim, p);
    }
    if (sitem->type == 3384) {
        /* Portal Gun. Player.cs 40540-40543. */
        float n160 = p->alt_function_use == 2 ? 1.0f : 0.0f;
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                         knock_back, 0.0f, n160, 0.0f, &slot);
    }
    if (sitem->type == 2270) {
        float n26;
        float n27;

        n26 = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39738u) * 0.05f;
        n27 = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39739u) * 0.05f;
        if (tr_rng_next_max(&sim->main_rand, 3, 39740u) == 0) {
            n26 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 39741u) * 0.02f;
            n27 *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 39742u) * 0.02f;
        }
        rc = spawn_one(sim, p, sitem, point_x, point_y, n26, n27, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 1929) {
        float sx;
        float sy;

        sx = num2 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39894u) * 0.03f;
        sy = num3 + (float)tr_rng_next_range(&sim->main_rand, -40, 41, 39895u) * 0.03f;
        rc = spawn_one(sim, p, sitem, point_x, point_y, sx, sy, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 434) {
        float n139;
        float n140;

        n139 = num2;
        n140 = num3;
        if (p->item_animation < 5) {
            n139 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40375u) * 0.01f;
            n140 += (float)tr_rng_next_range(&sim->main_rand, -40, 41, 40376u) * 0.01f;
            n139 *= 1.1f;
            n140 *= 1.1f;
        } else if (p->item_animation < 10) {
            n139 += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 40381u) * 0.01f;
            n140 += (float)tr_rng_next_range(&sim->main_rand, -20, 21, 40382u) * 0.01f;
            n139 *= 1.05f;
            n140 *= 1.05f;
        }
        rc = spawn_one(sim, p, sitem, point_x, point_y, n139, n140, proj_to_shoot,
                       damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 3779) {
        float n170;
        int32_t n171;
        float two_pi;
        float vx;
        float vy;
        float px;
        float py;

        two_pi = (float)acos(-1.0) * 2.0f;
        n170 = (float)tr_rng_next_double(&sim->main_rand, 40625u) * two_pi;
        for (n171 = 0; n171 < 10; n171++) {
            vx = num2;
            vy = num3;
            vec_rotated_by(&vx, &vy, n170);
            px = point_x + vx * 100.0f;
            py = point_y + vy * 100.0f;
            if (!has_cq)
                break;
            if (tr_collision_can_hit(&cq, point_x, point_y, 0, 0, px, py, 0, 0))
                break;
            n170 = (float)tr_rng_next_double(&sim->main_rand, 40630u) * two_pi;
        }
        vx = num2;
        vy = num3;
        vec_rotated_by(&vx, &vy, n170);
        n170 = 0.95f + (float)tr_rng_next_double(&sim->main_rand, 40633u) * 0.3f;
        vx *= n170;
        vy *= n170;
        rc = spawn_one(sim, p, sitem, point_x + vx * 30.0f, point_y + vy * 30.0f,
                       0.0f, 0.0f, proj_to_shoot, damage, knock_back, -2.0f, 0.0f,
                       0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 3852) {
        if (p->alt_function_use == 2) {
            rc = spawn_one(sim, p, sitem, point_x,
                           p->position.y + (float)p->height - 100.0f,
                           (float)p->direction * speed, 0.0f, 704,
                           tr_f32_to_i32((float)damage * 1.75f), knock_back,
                           0.0f, 0.0f, 0.0f, &slot);
        } else {
            rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3,
                           proj_to_shoot, damage, knock_back, 0.0f, 0.0f, 0.0f,
                           &slot);
        }
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (sitem->type == 65) {
        float mwx;
        float mwy;
        float vecx;
        float vecy;
        float nx;
        float ny;

        mwx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        mwy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        vecx = mwx;
        vecy = mwy;
        vec_safe_normalize(point_x - mwx, point_y - mwy, 0.0f, -1.0f, &nx, &ny);
        if (sim->ck) {
            while (vecy > point_y
                   && wu_solid_tile(sim, to_tile_coord(vecx),
                                    to_tile_coord(vecy))) {
                vecx += nx * 16.0f;
                vecy += ny * 16.0f;
            }
        }
        rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot,
                       damage, knock_back, 0.0f, vecy, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    if (tr_proj_sets_is_agolf_ball(proj_to_shoot)) {
        /* Golf balls Player.cs:39654-39667. */
        float gx = (float)sim->world.mouse_x + sim->world.screen_position.x;
        float gy = (float)sim->world.mouse_y + sim->world.screen_position.y;
        float dx = gx - (p->position.x + (float)p->width * 0.5f);
        float dy = gy - (p->position.y + (float)p->height * 0.5f);
        float len = (float)sqrt((double)(dx * dx + dy * dy));
        if (len < 100.0f) {
            /* TryPlacingAGolfBallNearANearbyTee Player.cs:41038-41095: a golf
             * tee (494) within two tiles of the cursor places the ball. */
            int32_t tx = (int32_t)(gx / 16.0f), ty = (int32_t)(gy / 16.0f);
            int32_t lox = tx - 5 + 1, hix = tx + 5 - 1; /* tileRangeX 5, Player.cs:1708 */
            int32_t loy = ty - 4 + 1, hiy = ty + 4 - 2; /* tileRangeY 4, Player.cs:1710 */
            float wy5 = (p->grav_dir == -1.0f)
                ? sim->world.screen_position.y + (float)sim->world.screen_height
                      - (float)sim->world.mouse_y
                : gy; /* value5 Player.cs:41047-41049 */
            int32_t lox2 = lox, hix2 = hix, loy2 = loy, hiy2 = hiy;
            float best = -1.0f;
            int32_t bx = 0, by = 0, a, b, k2, found = 0;
            const tr_world_t *w = &sim->ck->world;
            /* Utils.Clamp(., 10, maxTiles - 10), Player.cs:41043-41046. */
            lox2 = lox < 10 ? 10 : (lox > sim->world.max_tiles_x - 10
                                        ? sim->world.max_tiles_x - 10
                                        : lox);
            hix2 = hix < 10 ? 10 : (hix > sim->world.max_tiles_x - 10
                                        ? sim->world.max_tiles_x - 10
                                        : hix);
            loy2 = loy < 10 ? 10 : (loy > sim->world.max_tiles_y - 10
                                        ? sim->world.max_tiles_y - 10
                                        : loy);
            hiy2 = hiy < 10 ? 10 : (hiy > sim->world.max_tiles_y - 10
                                        ? sim->world.max_tiles_y - 10
                                        : hiy);
            for (a = -2; a <= 2; a++) {
                for (b = -2; b <= 2; b++) {
                    int32_t x = tx + a, y = ty + b;
                    size_t id;
                    if (!wu_in_world(w, x, y, 1)) /* WorldGen.InWorld Player.cs:41056 */
                        continue;
                    id = tr_tile_id(w, x, y);
                    if ((w->state[id].bits & TR_STATE_ACTIVE) && w->tile_type[id] == 494) {
                        float ddx = (float)(x * 16) + 8.0f - gx;
                        float ddy = (float)(y * 16) + 8.0f - wy5;
                        float d = (float)sqrt((double)(ddx * ddx + ddy * ddy));
                        /* Nearest tee wins, ties keep the earliest. Player.cs:41070-41076 */
                        if (!found || d < best) {
                            found = 1;
                            best = d;
                            bx = x;
                            by = y;
                        }
                        break; /* one tee per column, Player.cs:41061 */
                    }
                }
            }
            if (found && bx >= lox2 && bx <= hix2 && by >= loy2 && by <= hiy2) {
                /* Collision.InTileBounds Player.cs:41078/2707. */
                int32_t ball = 721;
                for (k2 = 0; k2 < sim->projectile_count
                     && k2 < TR_TICK_SIM_PROJECTILE_CAP;
                     k2++) {
                    tr_tick_projectile_t *q = &sim->projectiles[k2];
                    if (!q->active || q->owner != p->who_am_i
                        || !tr_proj_sets_is_agolf_ball(q->type))
                        continue; /* Kill() no-ops on inactive, Projectile.cs:50710 */
                    rc = tr_projectile_kill(sim, q);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                /* GetPreferredGolfBallToUse Player.cs:41097-41124. */
                if (!(sitem->type == 0 && sitem->stack == 0) && sitem->shoot > 0
                    && tr_proj_sets_is_agolf_ball(sitem->shoot)) {
                    ball = sitem->shoot;
                } else {
                    for (k2 = 19; k2 >= 0; k2--) {
                        int32_t at = p->armor_type[k2];
                        int usable = 1; /* IsItemSlotUnlockedAndUsable Player.cs:10252 */
                        if (k2 == 8 || k2 == 18)
                            usable = p->extra_accessory && tr_main_expert_mode(sim);
                        else if (k2 == 9 || k2 == 19)
                            usable = tr_main_master_mode(sim);
                        if (!usable || at <= 0)
                            continue;
                        if (tr_item_defaults_shoot((uint32_t)at) > 0
                            && tr_proj_sets_is_agolf_ball(
                                tr_item_defaults_shoot((uint32_t)at))) {
                            ball = tr_item_defaults_shoot((uint32_t)at);
                            break;
                        }
                    }
                }
                /* Player.cs:41088-41089: ai1 = -1. */
                rc = spawn_one(sim, p, sitem, (float)(bx * 16) + 8.5f,
                               (float)(by * 16) + 6.0f, 0.0f, 0.0f, ball, 0, 0.0f,
                               0.0f, -1.0f, 0.0f, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                return post_spawn(sim, p, sitem, ball, slot);
            }
        }
        if (!has_cq)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ItemCheck_Shoot golf CanHit");
        if (len > 100.0f
            || !tr_collision_can_hit(&cq, p->position.x + (float)p->width * 0.5f,
                                     p->position.y + (float)p->height * 0.5f, 1, 1, gx, gy, 1, 1))
            rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, damage,
                           knock_back, 0.0f, 0.0f, 0.0f, &slot);
        else
            rc = spawn_one(sim, p, sitem, gx, gy, 0.0f, 0.0f, proj_to_shoot, damage, knock_back,
                           0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return post_spawn(sim, p, sitem, proj_to_shoot, slot);
    }
    switch (sitem->type) {
    case 1157:
        /* Player.cs 40393-40397. */
        proj_to_shoot = tr_rng_next_range(&sim->main_rand, 191, 195, 40394u);
        rc = spawn_minion_on_cursor(sim, p, sitem, proj_to_shoot, knock_back,
                                    0.0f, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        sim->projectiles[slot].local_ai[0] = 30.0f;
        return TR_TICK_OK;
    case 2535:
        /* Player.cs 40404-40411: num2 = num3 = 0, so both offsets and
         * velocities are the rotated zero vector. */
        rc = spawn_minion_on_cursor(sim, p, sitem, proj_to_shoot, knock_back,
                                    0.0f, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return spawn_minion_on_cursor(sim, p, sitem, proj_to_shoot + 1, knock_back,
                                      0.0f, 0.0f, 0.0f, 0.0f, &slot);
    case 2551:
        /* Player.cs 40412-40416. */
        rc = spawn_minion_on_cursor(sim, p, sitem,
                                    proj_to_shoot + p->next_cycled_spider_minion_type,
                                    knock_back, 0.0f, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        p->next_cycled_spider_minion_type++;
        p->next_cycled_spider_minion_type %= 3;
        return TR_TICK_OK;
    case 2584:
        /* Player.cs 40418-40420. */
        proj_to_shoot += tr_rng_next_max(&sim->main_rand, 3, 40419u);
        return spawn_minion_on_cursor(sim, p, sitem, proj_to_shoot, knock_back,
                                      0.0f, 0.0f, 0.0f, 0.0f, &slot);
    case 1802: case 2364: case 2365: case 2621: case 4607: case 5069: case 5114:
    case 2749: case 3249: case 3474: case 4273: case 4281:
    case 1309: case 4758: case 4269: case 5005:
        /* Player.cs 40398-40427, 40472-40474. */
        return spawn_minion_on_cursor(sim, p, sitem, proj_to_shoot, knock_back,
                                      0.0f, 0.0f, 0.0f, 0.0f, &slot);
    default:
        break;
    }
    if (sitem->shoot > 0
        && (tr_proj_sets_main_proj_pet(sitem->shoot) || sitem->shoot == 72
            || sitem->shoot == 18 || sitem->shoot == 500 || sitem->shoot == 650)
        && !summon_class(sitem->type)) {
        /* Player.cs:40476-40490: replace the owner's existing pet/light pet. */
        int32_t k;
        for (k = 0; k < sim->projectile_count && k < TR_TICK_SIM_PROJECTILE_CAP; k++) {
            tr_tick_projectile_t *q = &sim->projectiles[k];
            int kill = 0;
            if (!q->active || q->owner != p->who_am_i)
                continue;
            if (sitem->shoot == 72 && (q->type == 72 || q->type == 86 || q->type == 87))
                kill = 1;
            else if (sitem->type == 5131 && (q->type == 881 || q->type == 934))
                kill = 1;
            else if (sitem->shoot == q->type)
                kill = 1;
            if (kill) {
                rc = tr_projectile_kill(sim, q);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot, 0, 0.0f,
                         0.0f, 0.0f, 0.0f, &slot);
    }
#ifdef TR_SHOOT_GATE_PROBE
    /* Gate probe (CFLAGS+=-DTR_SHOOT_GATE_PROBE): items outside the
     * default-arm allow-list take the default arm and are named on stderr,
     * so a fixture can show whether that arm is right for them. */
    if (!shoot_default_type(sitem->type))
        fprintf(stderr, "SHOOT-PROBE item=%d\n", (int)sitem->type);
#else
    if (!shoot_default_type(sitem->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_Shoot type %d Player.cs:39548",
                                (int)sitem->type);
#endif
    rc = spawn_one(sim, p, sitem, point_x, point_y, num2, num3, proj_to_shoot,
                   damage, knock_back, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    (void)used_ammo;
    if (sitem->type == 760) {
        rc = destroy_oldest_mines(sim, p, 20);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return post_spawn(sim, p, sitem, proj_to_shoot, slot);
}
