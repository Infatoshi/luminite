/* Player.ItemCheck_Shoot and ammo/mana helpers.
 * Oracle: Player.cs ItemCheck_Shoot 39260, PickAmmo 43905, ChooseAmmo 43850,
 * IsAmmoFreeThisShot 44053, CheckMana Player.TML.cs 559, GetManaCost 533,
 * ItemCheck_PayMana 43045, ItemCheck_ApplyManaRegenDelay 41749,
 * GetWeaponDamage 43705, GetWeaponKnockback 43657.
 * Dedicated-server netMode 0. This lane owns the shoot arm.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_AMMO_COIN = 71,
    TR_AMMO_ARROW = 40,
    TR_AMMO_STAKE = 183,
    TR_AMMO_ROCKET = 771,
    TR_AMMO_SOLUTION = 780,
    TR_ITEM_MEDUSA_HEAD = 3269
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

static int32_t get_weapon_crit(const tr_tick_item_t *it)
{
    /* Player.GetWeaponCrit Player.cs 43684. Class crit is 4. */
    float crit;

    crit = (float)it->crit + 4.0f;
    return tr_f32_to_i32(crit + 5.0e-6f);
}

static float get_weapon_knockback(const tr_tick_item_t *it, float base_kb)
{
    /* Player.GetWeaponKnockback Player.cs 43657. Default modifier. */
    (void)it;
    if (base_kb < 0.0f)
        return 0.0f;
    return base_kb;
}

static int32_t get_mana_cost(const tr_tick_player_t *p, const tr_tick_item_t *it)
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

static int check_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                      const tr_tick_item_t *it, int32_t amount, int pay,
                      int block_quick, int *out)
{
    /* Player.CheckMana Player.TML.cs 559. */
    *out = 0;
    if (amount <= -1)
        amount = get_mana_cost(p, it);
    if (p->stat_mana >= amount) {
        if (pay)
            p->stat_mana -= amount;
        *out = 1;
        return TR_TICK_OK;
    }
    if (block_quick)
        return TR_TICK_OK;
    if (p->stat_mana < amount && p->mana_flower)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickMana manaFlower Player.TML.cs:577");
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

    (void)ammo;
    (void)proj_to_shoot;
    *out = 0;
    t = sitem->type;
    if (tr_item_defaults_consume_ammo_on_first_shot_only((uint32_t)t)
        && !item_animation_just_started(p)) {
        *out = 1;
        return TR_TICK_OK;
    }
    if (tr_item_defaults_consume_ammo_on_last_shot_only((uint32_t)t))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED consumeAmmoOnLastShotOnly Player.cs:44074");
    if (t == 3475 || t == 3930 || t == 3540 || t == 5134 || t == 1782
        || t == 98 || t == 2270 || t == 533 || t == 1929 || t == 1553
        || t == 1319)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ammo save type %d Player.cs:44086",
                                (int)t);
    if (p->magic_quiver && (sitem->use_ammo == TR_AMMO_ARROW
                            || sitem->use_ammo == TR_AMMO_STAKE)) {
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
    int free = 0;
    int rc;

    *used_ammo_item_id = 0;
    item = choose_ammo(p, sitem);
    *can_shoot = item != NULL ? 1 : 0;
    if (!*can_shoot)
        return TR_TICK_OK;
    *used_ammo_item_id = item->type;
    if (sitem->use_ammo == TR_AMMO_ROCKET || sitem->use_ammo == TR_AMMO_SOLUTION)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PickAmmo rocket/solution Player.cs:43947");
    if (sitem->type == 3019 || sitem->type == 3052 || sitem->type == 4953
        || sitem->type == 4381 || sitem->type == 4058)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PickAmmo remap type %d Player.cs:43954",
                                (int)sitem->type);
    if (item->shoot > 0)
        *proj_to_shoot = item->shoot;
    if (*proj_to_shoot == 42)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Sandgun ammo Player.cs:43969");
    if (p->inventory[p->selected_item].type == 2888 && *proj_to_shoot == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PickAmmo 2888 Player.cs:43991");
    if (p->has_molten_quiver && *proj_to_shoot == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED moltenQuiver Player.cs:43994");
    *speed += item->shoot_speed;
    if (p->magic_quiver && (sitem->use_ammo == TR_AMMO_ARROW
                            || sitem->use_ammo == TR_AMMO_STAKE))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED magicQuiver speed Player.cs:44000");
    if ((sitem->use_ammo == TR_AMMO_ARROW || sitem->use_ammo == TR_AMMO_STAKE)
        && p->archery)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED archery potion Player.cs:44017");
    *knock_back += item->knock_back;
    /* ammoDamage.Base = 0; Flat = totalDamage; ApplyTo(item.damage). */
    /* ammoDamage CombineWith unrestored arrow/bullet StatModifier (Additive=0,
     * Multiplicative=0) then Base=0, Flat=totalDamage. ApplyTo is 0. */
    if (item->ammo == TR_AMMO_ARROW || item->ammo == TR_AMMO_STAKE
        || item->ammo == 97)
        damage = 0;
    else
        damage = tr_f32_to_i32((float)item->damage + (float)*total_damage
                               + 5.0e-6f);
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

static int apply_item_time(const tr_tick_item_t *sitem, tr_tick_player_t *p)
{
    /* Player.ApplyItemTime Player.cs 3082. TotalUseTime with speed 1. */
    int32_t frames;

    frames = sitem->use_time;
    if (frames < 1)
        frames = 1;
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

static int change_dir(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t dir)
{
    /* Player.ChangeDir Player.cs 35069. */
    if (dir == p->direction)
        return TR_TICK_OK;
    if (!p->pulley || p->pulley_dir != 2) {
        p->direction = dir;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED ChangeDir pulleyDir 2 Player.cs:35078");
}

static int mounted_center(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          float *x, float *y)
{
    /* Player.MountedCenter Player.cs 2304. HeightOffsetHitboxCenter 2239. */
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MountedCenter mount Player.cs:2241");
    if (p->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED MountedCenter stool Player.cs:2244");
    *x = p->position.x + (float)(p->width / 2);
    *y = p->position.y + 21.0f;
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

    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RotatedRelativePoint sleep Player.cs:2944");
    if (p->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RotatedRelativePoint sit Player.cs:2959");
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED RotatedRelativePoint mount Player.cs:2948");
    num = p->full_rotation;
    vx = p->position.x + (float)(p->width / 2);
    vy = p->position.y + (float)p->height + p->gfx_off_y;
    num2 = 4;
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
    return TR_TICK_OK;
}

static int apply_stats_from_item(tr_tick_projectile_t *proj,
                                 const tr_tick_item_t *sitem)
{
    /* Projectile.ApplyStatsFromSource Projectile.TML.cs 119 with
     * EntitySource_ItemUse_WithAmmo. originalDamage is then overwritten
     * to item.damage. */
    proj->crit += get_weapon_crit(sitem);
    proj->armor_penetration += sitem->armor_penetration;
    if (sitem->damage >= 0)
        proj->original_damage = sitem->damage;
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

    *out = can_use;
    if (sitem->type == 2795 || sitem->type == 3006 || sitem->type == 3852
        || sitem->type == TR_ITEM_MEDUSA_HEAD)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PayMana type %d Player.cs:43050",
                                (int)sitem->type);
    if (sitem->shoot > 0 && p->alt_function_use == 2
        && (tr_proj_sets_turret_feature(sitem->shoot)
            || tr_proj_sets_minion_targetting_feature(sitem->shoot)))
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
    if (get_mana_cost(p, sitem) > 0)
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
    int32_t slot = 0;
    tr_tick_projectile_t *proj;

    proj_to_shoot = sitem->shoot;
    speed = sitem->shoot_speed;
    if (sitem->type != 39 && sitem->type != 96 && sitem->type != 739) {
        /* melee inverseMeleeSpeed and throwing velocity cap. Player.cs 39268.
         * inverseMeleeSpeed is 1 after ResetDamageClassData with no melee
         * speed accessories. tape-e3 copper shortsword 3507 / proj 938. */
        if (tr_item_defaults_damage_class_type_id((uint32_t)sitem->type) == 1
            && !tr_proj_sets_no_melee_speed_velocity_scaling(proj_to_shoot))
            speed = speed / 1.0f;
        if (tr_item_defaults_damage_class_type_id((uint32_t)sitem->type) == 5)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED throwing shootSpeed Player.cs:39272");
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
    if (sitem->type == 1254 || sitem->type == 1255 || sitem->type == 1265
        || sitem->type == 3542 || sitem->type == 1928 || sitem->type == 3063
        || sitem->type == 1306 || sitem->type == 1227)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot remap type %d Player.cs:39296",
                                (int)sitem->type);
    if (!can_shoot)
        return TR_TICK_OK;
    if (p->who_am_i != sim->world.my_player) {
        apply_item_time(sitem, p);
        return TR_TICK_OK;
    }
    knock_back = get_weapon_knockback(sitem, knock_back);
    if (proj_to_shoot == 228)
        knock_back = 0.0f;
    if (proj_to_shoot == 1 && sitem->type == 120)
        proj_to_shoot = 2;
    if (sitem->type == 682 || sitem->type == 725 || sitem->type == 2796
        || sitem->type == 167 || sitem->type == 2223 || sitem->type == 5117)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot override type %d Player.cs:39344",
                                (int)sitem->type);
    if (sitem->fishing_pole > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED fishing bobber override Player.cs:39362");
    apply_item_time(sitem, p);
    rc = mounted_center(sim, p, &point_x, &point_y);
    if (rc != TR_TICK_OK)
        return rc;
    rc = rotated_relative_point(sim, p, &point_x, &point_y);
    if (rc != TR_TICK_OK)
        return rc;
    /* ChangePlayerDirectionOnShoot is a TML auto-property and is schema-skipped.
     * Restore uses GetUninitializedObject, so the backing field is false.
     * Player.cs 39370. */
    flag = 0;
    value_x = 1.0f;
    value_y = 0.0f;
    vec_rotated_by(&value_x, &value_y, p->full_rotation);
    mx = (float)sim->world.mouse_x + sim->world.screen_position.x;
    my = (float)sim->world.mouse_y + sim->world.screen_position.y;
    vec_x = mx - point_x;
    vec_y = my - point_y;
    if (sitem->type == 3852)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot 3852 Player.cs:39376");
    if (!(vec_x == 0.0f && vec_y == 0.0f)) {
        num4 = (float)sqrt((double)vec_x * (double)vec_x
                           + (double)vec_y * (double)vec_y);
        vec_x /= num4;
        vec_y /= num4;
    }
    num = value_x * vec_x + value_y * vec_y;
    if (flag) {
        if (num > 0.0f) {
            rc = change_dir(sim, p, 1);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            rc = change_dir(sim, p, -1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sitem->type == 3094 || sitem->type == 3378 || sitem->type == 3543
        || sitem->type == 5117 || sitem->type == 517 || sitem->type == 2611
        || sitem->type == 3827)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot point type %d Player.cs:39390",
                                (int)sitem->type);
    if (proj_to_shoot == 9)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot starfury Player.cs:39412");
    if (sitem->type == 986 || sitem->type == 281 || sitem->type == 3007)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot offset type %d Player.cs:39418",
                                (int)sitem->type);
    num2 = (float)sim->world.mouse_x + sim->world.screen_position.x - point_x;
    num3 = (float)sim->world.mouse_y + sim->world.screen_position.y - point_y;
    if (p->grav_dir == -1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot gravDir -1 Player.cs:39436");
    num4 = (float)sqrt((double)num2 * (double)num2 + (double)num3 * (double)num3);
    if (((num2 != num2) && (num3 != num3)) || (num2 == 0.0f && num3 == 0.0f)) {
        num2 = (float)p->direction;
        num3 = 0.0f;
        num4 = speed;
    } else {
        num4 = speed / num4;
    }
    if (sitem->type == 1929 || sitem->type == 2270)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot spread type %d Player.cs:39450",
                                (int)sitem->type);
    num2 *= num4;
    num3 *= num4;
    if (proj_to_shoot == 250 || proj_to_shoot == 12 || proj_to_shoot == 728
        || proj_to_shoot == 85 || proj_to_shoot == 802 || proj_to_shoot == 842
        || proj_to_shoot == 17)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot proj %d Player.cs:39457",
                                (int)proj_to_shoot);
    if (sitem->use_style == 5) {
        if (sitem->type == 3029 || sitem->type == 4381 || sitem->type == 3779)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED useStyle 5 type %d Player.cs:39497",
                                    (int)sitem->type);
        p->item_rotation = (float)atan2((double)(num3 * (float)p->direction),
                                        (double)(num2 * (float)p->direction))
            - p->full_rotation;
    }
    if (sitem->use_style == 13) {
        /* Player.cs 39525. NetMessage.SendData 13/41 is a no-op at netMode 0.
         * tape-e3 copper shortsword 3507. */
        p->item_rotation = (float)atan2((double)(num3 * (float)p->direction),
                                        (double)(num2 * (float)p->direction))
            - p->full_rotation;
    }
    /* CombinedHooks.Shoot is true. DirtBallShoot skips type 17. */
    if (proj_to_shoot == 76)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Shoot harp 76 Player.cs:39549");
    /* Default NewProjectile Player.cs 40874. Types 39/96/739 are the shoot-lane
     * bows; 3507 is the tape-e3 copper shortsword (proj 938, aiStyle 161). */
    if (sitem->type != 39 && sitem->type != 96 && sitem->type != 739
        && sitem->type != 3507)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_Shoot type %d Player.cs:39548",
                                (int)sitem->type);
    /* Default NewProjectile Player.cs 40874. */
    rc = tr_projectile_new(sim, point_x, point_y, num2, num3, proj_to_shoot,
                           damage, knock_back, p->who_am_i, 0.0f, 0.0f, 0.0f,
                           &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewProjectile slot %d Player.cs:40875", slot);
    proj = &sim->projectiles[slot];
    apply_stats_from_item(proj, sitem);
    if (sitem->type == 726 || sitem->type == 724 || sitem->type == 676
        || sitem->type == 760 || sitem->type == 949)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED post-spawn type %d Player.cs:40876",
                                (int)sitem->type);
    if (proj_to_shoot == 80 || proj_to_shoot == 442 || proj_to_shoot == 826)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED post-spawn proj %d Player.cs:40882",
                                (int)proj_to_shoot);
    if (proj->ai_style == 99 || proj->ai_style == 160)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED achievement aiStyle %d Player.cs:40901",
                                (int)proj->ai_style);
    (void)used_ammo;
    return TR_TICK_OK;
}
