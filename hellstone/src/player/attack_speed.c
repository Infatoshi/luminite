/* Player attack speed (tModLoader DamageClassData.attackSpeed) and the
 * CombinedHooks use-time hooks that read it. Vanilla only writes Melee
 * (meleeSpeed, Player.cs 1655) and SummonMeleeSpeed
 * (summonerWeaponSpeedBonus, Player.cs 1663). Damage class type ids:
 * Default 0, Generic 1, Melee 2, MeleeNoSpeed 3, Ranged 4, Magic 5,
 * Summon 6, SummonMeleeSpeed 7, MagicSummonHybrid 8, Throwing 9.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"

#include <string.h>

static float *speed_slot(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc)
{
    float *v = &sim->player_attack_speed[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][dc];
    if (*v == 0.0f)
        *v = 1.0f; /* DamageClassData.attackSpeed = 1f, DamageClassData.cs 7 */
    return v;
}

void tr_player_attack_speed_reset(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* ResetDamageClassData Player.TML.cs 208. */
    int32_t i;
    for (i = 0; i < 10; i++) {
        sim->player_attack_speed[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i] = 1.0f;
        sim->player_crit_bonus[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i] = 0.0f;
        sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i].additive = 1.0f;
        sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i].multiplicative = 1.0f;
        sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i].flat = 0.0f;
        sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i].base = 0.0f;
        sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][i].set = 1;
    }
}

typedef struct {
    float additive;
    float multiplicative;
    float flat;
    float base;
} stat_mod_t;

static stat_mod_t damage_mod(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc)
{
    stat_mod_t m = { 1.0f, 1.0f, 0.0f, 0.0f };
    const int32_t w = p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1);
    if (sim->player_damage[w][dc].set) {
        m.additive = sim->player_damage[w][dc].additive;
        m.multiplicative = sim->player_damage[w][dc].multiplicative;
        m.flat = sim->player_damage[w][dc].flat;
        m.base = sim->player_damage[w][dc].base;
    }
    return m;
}

static void damage_slot_init(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc)
{
    const int32_t w = p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1);
    if (!sim->player_damage[w][dc].set) {
        sim->player_damage[w][dc].additive = 1.0f;
        sim->player_damage[w][dc].multiplicative = 1.0f;
        sim->player_damage[w][dc].flat = 0.0f;
        sim->player_damage[w][dc].base = 0.0f;
        sim->player_damage[w][dc].set = 1;
    }
}

void tr_player_damage_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float add)
{
    /* StatModifier operator + / - (StatModifier.cs 61-71). */
    if (dc < 0 || dc >= 10)
        return;
    damage_slot_init(sim, p, dc);
    sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][dc].additive += add;
}

void tr_player_damage_mul(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float mul)
{
    /* StatModifier operator * (StatModifier.cs 79). */
    if (dc < 0 || dc >= 10)
        return;
    damage_slot_init(sim, p, dc);
    sim->player_damage[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][dc].multiplicative *= mul;
}

static float crit_inheritance(int32_t dc, int32_t from);

float tr_player_total_damage_apply(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   int32_t dc, float value)
{
    /* GetTotalDamage Player.TML.cs:302: CombineWith(other.Scale(inherit))
     * (StatModifier.cs 127-134); damageInheritance equals the
     * critChanceInheritance table for the vanilla classes. */
    stat_mod_t s;
    int32_t i;
    if (dc < 0 || dc >= 10)
        dc = 0;
    s = damage_mod(sim, p, dc);
    for (i = 0; i < 10; i++) {
        stat_mod_t o;
        float sc;
        if (i == dc)
            continue;
        o = damage_mod(sim, p, i);
        sc = crit_inheritance(dc, i);
        o.additive = 1.0f + (o.additive - 1.0f) * sc;
        o.multiplicative = 1.0f + (o.multiplicative - 1.0f) * sc;
        o.flat = o.flat * sc;
        o.base = o.base * sc;
        s.additive = s.additive + o.additive - 1.0f;
        s.multiplicative = s.multiplicative * o.multiplicative;
        s.flat = s.flat + o.flat;
        s.base = s.base + o.base;
    }
    /* StatModifier.ApplyTo StatModifier.cs:121. */
    return (value + s.base) * s.additive * s.multiplicative + s.flat;
}

void tr_player_crit_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc, float add)
{
    /* GetCritChance(class) += add (meleeCrit, allCrit, ... Player.cs 1617-1620). */
    sim->player_crit_bonus[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][dc] += add;
}

static float crit_value(const tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t dc)
{
    float b = sim->player_crit_bonus[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)][dc];
    return dc == 1 ? 4.0f + b : b;
}

static float crit_inheritance(int32_t dc, int32_t from)
{
    /* critChanceInheritance, VanillaDamageClasses.cs. */
    switch (dc) {
    case 0:
    case 1:
        return 0.0f;
    case 3:
        return (from == 1 || from == 2) ? 1.0f : 0.0f;
    case 7:
        return (from == 1 || from == 6) ? 1.0f : 0.0f;
    case 8:
        return (from == 1 || from == 5 || from == 6) ? 1.0f : 0.0f;
    default:
        return from == 1 ? 1.0f : 0.0f;
    }
}

float tr_player_total_crit_chance(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                  int32_t dc)
{
    /* Player.GetTotalCritChance Player.TML.cs 318. */
    float stat;
    int32_t i;

    if (dc < 0 || dc >= 10)
        dc = 0;
    stat = crit_value(sim, p, dc);
    for (i = 0; i < 10; i++) {
        if (i != dc)
            stat += crit_value(sim, p, i) * crit_inheritance(dc, i);
    }
    return stat;
}

int32_t tr_player_weapon_crit(const tr_tick_sim_t *sim, const tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    /* Player.GetWeaponCrit Player.cs 43688; no ModifyWeaponCrit hooks. */
    float crit = (float)it->crit
        + tr_player_total_crit_chance(
            sim, p, it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0);
    return tr_f32_to_i32(crit + 5.0e-6f);
}

void tr_player_attack_speed_add(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                int32_t dc, float delta)
{
    float *v = speed_slot(sim, p, dc);
    *v += delta;
}

static float inheritance(int32_t dc, int32_t from)
{
    /* GetModifierInheritance attackSpeedInheritance, DamageClass.cs 86 and
     * VanillaDamageClasses.cs. */
    switch (dc) {
    case 0:
    case 1:
        return 0.0f;
    case 3:
        return 0.0f; /* MeleeNoSpeed: attackSpeedInheritance = 0 */
    case 7:
        return (from == 1 || from == 2 || from == 6) ? 1.0f : 0.0f;
    case 8:
        return (from == 1 || from == 5 || from == 6) ? 1.0f : 0.0f;
    default:
        return from == 1 ? 1.0f : 0.0f;
    }
}

float tr_player_total_attack_speed(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                   int32_t dc)
{
    /* Player.GetTotalAttackSpeed Player.TML.cs 334. */
    float stat;
    int32_t i;

    if (dc < 0 || dc >= 10)
        dc = 0;
    stat = *speed_slot(sim, p, dc);
    for (i = 0; i < 10; i++) {
        if (i != dc)
            stat += (*speed_slot(sim, p, i) - 1.0f) * inheritance(dc, i);
    }
    return stat;
}

float tr_player_inverse_melee_speed(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.inverseMeleeSpeed Player.cs 1658. */
    return 1.0f / tr_player_total_attack_speed(sim, p, 2);
}

float tr_player_total_use_speed_multiplier(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                           const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseSpeedMultiplier CombinedHooks.cs 225; no
     * PlayerLoader/ItemLoader hooks (1f each). GetWeaponAttackSpeed
     * Player.TML.cs 387. */
    float speed;
    float mul;
    uint32_t bits;

    speed = tr_player_total_attack_speed(
        sim, p, it->type > 0 ? tr_item_defaults_damage_class_type_id((uint32_t)it->type) : 0);
    bits = tr_item_sets_bonus_attack_speed_multiplier_bits(it->type);
    memcpy(&mul, &bits, sizeof(mul));
    speed = 1.0f + (speed - 1.0f) * mul;
    return 1.0f * 1.0f * speed;
}

int32_t tr_player_total_use_time(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                 float use_time, const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime / TotalUseTimeMultiplier CombinedHooks.cs 230-244. */
    float mult = 1.0f * 1.0f;
    int32_t r;

    if (it->type <= 0
        || !tr_item_defaults_attack_speed_only_affects_weapon_animation((uint32_t)it->type))
        mult /= tr_player_total_use_speed_multiplier(sim, p, it);
    r = tr_f32_to_i32(use_time * mult);
    return r < 1 ? 1 : r;
}

int32_t tr_player_total_animation_time(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                       float use_animation, const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalAnimationTime / TotalUseAnimationMultiplier
     * CombinedHooks.cs 247-270. useTime 0 would throw in C#; held at 1. */
    float result = 1.0f * 1.0f;
    int32_t use_time = it->use_time < 1 ? 1 : it->use_time;
    int32_t use_anim = it->use_animation < 1 ? 1 : it->use_animation;
    int32_t multiplied;
    int32_t relative;
    int32_t r;

    multiplied = tr_f32_to_i32((float)use_time
                               * (1.0f / tr_player_total_use_speed_multiplier(sim, p, it)));
    if (multiplied < 1)
        multiplied = 1;
    relative = multiplied * use_anim / use_time;
    if (relative < 1)
        relative = 1;
    result *= (float)relative / (float)use_anim;
    r = tr_f32_to_i32(use_animation * result);
    return r < 1 ? 1 : r;
}
