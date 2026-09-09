/* NPC combat lifecycle, hit side. GOAL.md N5.
 * Oracle: Projectile.Damage Projectile.cs 10185-11720 (NPC loop),
 * NPC.StrikeNPC NPC.cs 65709-65945, VanillaHitEffect NPC.cs 66064+,
 * CombatText.NewText CombatText.cs 42-78, Main.DamageVar Main.cs 57325-57341,
 * HitModifiers.ToHitInfo NPC.TML.Hit.cs 202-251.
 * Death / checkDead when life <= 0 is npc-death-loot; fail-closed here.
 */

#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <stdint.h>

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

static int npc_type_ok(int32_t type)
{
    return type >= 0 && type < TR_NPC_SETS_COUNT;
}

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int32_t npc_banner_id(const tr_tick_npc_t *npc)
{
    /* NPC.BannerID. NPC.cs 1895-1900. */
    if (npc->net_id >= -10)
        return npc->net_id;
    return npc->type;
}

static int32_t npc_to_banner(int32_t id)
{
    /* Item.NPCtoBanner. Item.cs 1897. Type 1/302/333-336 -> 69. */
    if (id == 1 || id == 302 || id == 333 || id == 334 || id == 335
        || id == 336)
        return 69;
    if (id >= 0 && id < TR_NPC_SETS_COUNT)
        return 0;
    return -1;
}

static int combat_supported_proj(int32_t type)
{
    return type == 1 || type == 3;
}

static int combat_supported_npc(int32_t type)
{
    return type == 1;
}

static int player_on_hit_armed(const tr_tick_player_t *pl)
{
    return pl->on_hit_titanium_storm || pl->on_hit_dodge || pl->on_hit_regen
        || pl->stardust_minion || pl->on_hit_petal || pl->crystal_leaf;
}

static int damage_var(tr_tick_sim_t *sim, float dmg, int32_t percent,
                      float luck, int32_t *out_dmg)
{
    /* Main.DamageVar. Main.cs 57325-57341. */
    int32_t roll;
    float num;

    roll = tr_rng_next_range(&sim->main_rand, -percent, percent + 1, 57327u);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck>0 Main.cs 57328");
    if (luck < 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck<0 Main.cs 57335");
    *out_dmg = cs_math_round((double)num);
    return TR_TICK_OK;
}

static int combat_text_rng(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* CombatText.NewText. CombatText.cs 42-68. netMode 0 so the body runs;
     * combatText is schema-skipped presentation, but the two Next draws stay. */
    int32_t w;
    int32_t h;
    int32_t xspan;
    int32_t yspan;

    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    w = npc->width;
    h = npc->height;
    xspan = tr_f64_to_i32((double)w * 0.5);
    yspan = tr_f64_to_i32((double)h * 0.5);
    (void)tr_rng_next_range(&sim->main_rand, -xspan, xspan + 1, 67u);
    (void)tr_rng_next_range(&sim->main_rand, -yspan, yspan + 1, 68u);
    return TR_TICK_OK;
}

static int player_interaction(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t player)
{
    /* NPC.PlayerInteraction / ApplyInteraction. NPC.cs 61029-61107. */
    if (npc->real_life >= 0
            ? (sim->npcs[npc->real_life].last_interaction == player)
            : (npc->last_interaction == player))
        return TR_TICK_OK;
    if (npc->type == 13 || npc->type == 14 || npc->type == 15
        || npc->type == 134 || npc->type == 135 || npc->type == 136
        || npc->type == 35 || npc->type == 36 || npc->type == 113
        || npc->type == 114
        || (npc->type >= 127 && npc->type <= 131)
        || (npc->type >= 245 && npc->type <= 249)
        || npc->type == 396 || npc->type == 397 || npc->type == 393
        || npc->type == 394 || npc->type == 492 || npc->type == 125
        || npc->type == 126) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PlayerInteraction type=%d NPC.cs 61035",
                                (int)npc->type);
    }
    if (npc->real_life >= 0) {
        if (npc->real_life >= sim->npc_count)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "realLife out of range NPC.cs 61097");
        sim->npcs[npc->real_life].player_interaction[player] = 1u;
        if (player < 255)
            sim->npcs[npc->real_life].last_interaction = player;
    } else {
        npc->player_interaction[player] = 1u;
        if (player < 255)
            npc->last_interaction = player;
    }
    return TR_TICK_OK;
}

static int hit_effect(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* VanillaHitEffect. NPC.cs 66064. Type 1 slime dust is NewDust, culled
     * off-screen before RNG (Dust.cs 161-165). Death is another lane. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->life <= 0) {
        /* VanillaHitEffect death. NPC.cs 68748. Type-1 slime Dust is
         * screen-culled; type 16 babies stay fail-closed. Owned with loot.c. */
        if (npc->type != 1 && npc->type != 16 && npc->type != 71
            && npc->type != 244 && npc->type != 535)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HitEffect death type=%d NPC.cs 66064",
                                    (int)npc->type);
        if (npc->type == 16)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HitEffect type 16 babies NPC.cs 68752");
        return TR_TICK_OK;
    }
    if (!combat_supported_npc(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented HitEffect type=%d NPC.cs 66064",
                                (int)npc->type);
    }
    /* type 1, life > 0: Dust.NewDust loop. NPC.cs 68741-68745. Culled. */
    (void)sim;
    return TR_TICK_OK;
}

static int check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.checkDead. NPC.cs 59362. Owned by loot.c. */
    return tr_npc_check_dead(sim, npc);
}

static int strike_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      int32_t damage, int crit, int32_t hit_direction,
                      float knockback, int no_player_interaction,
                      int32_t *out_dealt)
{
    /* NPC.StrikeNPC(HitInfo). NPC.cs 65709-65945. */
    int flag;
    double num;
    int rc;
    int32_t my;

    *out_dealt = 0;
    flag = sim->world.net_mode == 0;
    flag = flag && !no_player_interaction;
    if (!npc->active || npc->life <= 0)
        return TR_TICK_OK;
    num = (double)damage;
    if (npc->life_max > 1) {
        rc = combat_text_rng(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (num < 1.0) {
        *out_dealt = 0;
        return TR_TICK_OK;
    }
    if (flag) {
        my = sim->world.my_player;
        if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "myPlayer out of range NPC.cs 65756");
        rc = player_interaction(sim, npc, my);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->just_hit = 1u;
    if (npc->type == 438 || npc->type == 379) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC type 438/379 NPC.cs 65759");
    }
    if (npc->town_npc) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC townNPC NPC.cs 65765");
    }
    if (npc->ai_style == 8 && sim->world.net_mode != 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC aiStyle 8 NPC.cs 65786");
    }
    if (npc->ai_style == 97 && sim->world.net_mode != 1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC aiStyle 97 NPC.cs 65809");
    }
    if (npc->type == 371 || npc->type == 346 || npc->type == 184
        || npc->type == 535 || npc->type == 185) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC type=%d NPC.cs 65814",
                                (int)npc->type);
    }
    if (!npc->immortal) {
        if (npc->real_life >= 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented StrikeNPC realLife NPC.cs 65834");
        }
        npc->life -= (int32_t)num;
    }
    if (knockback > 0.0f) {
        float num3 = knockback;
        int32_t num8;

        if (num3 > 8.0f) {
            float num4 = num3 - 8.0f;
            num4 *= 0.9f;
            num3 = 8.0f + num4;
        }
        if (num3 > 10.0f) {
            float num5 = num3 - 10.0f;
            num5 *= 0.8f;
            num3 = 10.0f + num5;
        }
        if (num3 > 12.0f) {
            float num6 = num3 - 12.0f;
            num6 *= 0.7f;
            num3 = 12.0f + num6;
        }
        if (num3 > 14.0f) {
            float num7 = num3 - 14.0f;
            num7 *= 0.6f;
            num3 = 14.0f + num7;
        }
        if (num3 > 16.0f)
            num3 = 16.0f;
        if (crit)
            num3 *= 1.4f;
        num8 = (int32_t)num * 10;
        if (num8 > npc->life_max) {
            if (hit_direction < 0 && npc->velocity.x > 0.0f - num3) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= num3;
                npc->velocity.x -= num3;
                if (npc->velocity.x < 0.0f - num3)
                    npc->velocity.x = 0.0f - num3;
            } else if (hit_direction > 0 && npc->velocity.x < num3) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x += num3;
                npc->velocity.x += num3;
                if (npc->velocity.x > num3)
                    npc->velocity.x = num3;
            }
            if (npc->type == 185)
                num3 *= 1.5f;
            num3 = npc->no_gravity ? (num3 * -0.5f) : (num3 * -0.75f);
            if (npc->velocity.y > num3) {
                npc->velocity.y += num3;
                if (npc->velocity.y < num3)
                    npc->velocity.y = num3;
            }
        } else {
            if (!npc->no_gravity)
                npc->velocity.y = (0.0f - num3) * 0.75f
                    * npc->knock_back_resist;
            else
                npc->velocity.y = (0.0f - num3) * 0.5f
                    * npc->knock_back_resist;
            npc->velocity.x = num3 * (float)hit_direction
                * npc->knock_back_resist;
        }
    }
    if ((npc->type == 113 || npc->type == 114) && npc->life <= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StrikeNPC Wall of Flesh NPC.cs 65924");
    }
    rc = hit_effect(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    /* HitSound: SoundEngine.PlaySound skipped under Main.dedServ. */
    if (npc->real_life >= 0) {
        rc = check_dead(sim, &sim->npcs[npc->real_life]);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = check_dead(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    *out_dealt = (int32_t)num;
    return TR_TICK_OK;
}

static int to_hit_info(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                       tr_tick_projectile_t *proj, int crit,
                       float base_knockback, float luck,
                       int32_t *out_damage, float *out_knockback,
                       int32_t *out_dir)
{
    /* HitModifiers.GetDamage / ToHitInfo. NPC.TML.Hit.cs 202-251.
     * GetIncomingStrikeModifiers NPC.cs 65610-65641. */
    float damage;
    float defense;
    float damage_reduction;
    int32_t varied = 0;
    int32_t percent;

    if (npc->ichor || npc->betsys_curse || npc->on_fire2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented strike modifiers debuff NPC.cs 65625");
    }
    if (npc->defense < 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented negative defense NPC.cs 65622");
    }
    damage = (float)proj->damage;
    percent = cs_math_round(15.0);
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    if (percent > 0) {
        int rc;
        rc = damage_var(sim, damage, percent, luck, &varied);
        if (rc != TR_TICK_OK)
            return rc;
        damage = (float)varied;
    }
    defense = (float)npc->defense;
    if (defense < 0.0f)
        defense = 0.0f;
    if (proj->armor_penetration != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ArmorPenetration Projectile.cs 10481");
    }
    damage_reduction = defense * 0.5f;
    damage = damage - damage_reduction;
    if (damage < 1.0f)
        damage = 1.0f;
    if (crit)
        damage = damage * 2.0f;
    damage *= npc->taken_damage_multiplier;
    varied = tr_f32_to_i32(damage);
    if (varied < 1)
        varied = 1;
    *out_damage = varied;
    if (npc->knock_back_resist == 0.0f)
        *out_knockback = 0.0f;
    else {
        *out_knockback = base_knockback * npc->knock_back_resist;
        if (*out_knockback < 0.0f)
            *out_knockback = 0.0f;
    }
    *out_dir = proj->direction;
    return TR_TICK_OK;
}

static int apply_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                     tr_tick_npc_t *npc, int32_t i, int *flag4)
{
    tr_tick_player_t *pl;
    int32_t owner;
    int flag;
    int crit;
    int rc;
    int32_t dealt;
    int32_t hit_damage = 1;
    float hit_knockback = 0.0f;
    int32_t hit_dir = 0;
    int32_t banner;
    float luck;
    float num3;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "projectile owner out of range Projectile.cs 10310");
    pl = &sim->players[owner];
    flag = !proj->npc_proj && !proj->trap;

    if (!combat_supported_proj(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage hit type=%d Projectile.cs 10385",
                                (int)proj->type);
    }
    if (!combat_supported_npc(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage hit npc type=%d Projectile.cs 10385",
                                (int)npc->type);
    }
    if (npc_type_ok(npc->type) && tr_npc_sets_zapping_jellyfish(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented ZappingJellyfish Projectile.cs 10387");
    }
    if (npc->reflects_projectiles) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented reflectsProjectiles Projectile.cs 10467");
    }
    if (proj->type == 876 || proj->type == 604 || proj->type == 442) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type=%d Projectile.cs 10395",
                                (int)proj->type);
    }
    if (player_on_hit_armed(pl)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Player.OnHit accessory Player.cs 4914");
    }
    if (pl->melee_enchant != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusNPC meleeEnchant Projectile.cs 9430");
    }
    if (pl->parry_damage_buff && proj->type != 1 && proj->type != 3) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented parryDamageBuff Projectile.cs 11135");
    }
    if ((pl->set_monk_t2 || pl->set_monk_t3)
        && proj->type >= 688 && proj->type <= 690) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented monk set crit Projectile.cs 10632");
    }
    if (proj->minion || proj->sentry
        || (proj_type_ok(proj->type)
            && (tr_proj_sets_minion_shot(proj->type)
                || tr_proj_sets_sentry_shot(proj->type)))) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented minion tag damage Projectile.cs 10657");
    }

    crit = 0;
    if (flag) {
        /* DamageType.UseStandardCritCalcs is true for Ranged/Default.
         * CritChance is proj->_crit. Projectile.cs 10628. */
        if (tr_rng_next_max(&sim->main_rand, 100, 10628u) < proj->crit)
            crit = 1;
    }

    num3 = proj->knock_back;
    /* Projectile.cs 10769. NextVector2FromRectangle always runs for flag. */
    if (flag) {
        (void)tr_rng_next_double(&sim->main_rand, 761u);
        (void)tr_rng_next_double(&sim->main_rand, 761u);
    }

    banner = npc_to_banner(npc_banner_id(npc));
    if (banner < 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCtoBanner id=%d Item.cs 1897",
                                (int)npc_banner_id(npc));
    }
    if (flag && banner >= 0) {
        int32_t my = sim->world.my_player;
        if (my >= 0 && my < TR_TICK_SIM_PLAYER_CAP)
            sim->players[my].last_creature_hit = banner;
    }

    luck = flag ? pl->luck : 0.0f;
    rc = to_hit_info(sim, npc, proj, crit, num3, luck,
                     &hit_damage, &hit_knockback, &hit_dir);
    if (rc != TR_TICK_OK)
        return rc;

    /* StatusNPC: type 1/3 and meleeEnchant 0 is a no-op. Projectile.cs 9427. */
    /* TryDoingOnHitEffects -> Player.OnHit. Copper loadout is a no-op after
     * the accessory fail-closed above. Player.cs 4905. */

    rc = strike_npc(sim, npc, hit_damage, crit, hit_dir, hit_knockback,
                    !flag, &dealt);
    if (rc != TR_TICK_OK)
        return rc;

    if (flag && pl->acc_dream_catcher) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented accDreamCatcher Projectile.cs 11211");
    }
    if (npc->type == 676 && proj->active && proj->time_left > 10
        && npc->active) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented type 676 reflect Projectile.cs 11217");
    }
    if (flag && !npc->immortal) {
        if (pl->has_lucky_coin && npc->value > 0.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented hasLuckyCoin Projectile.cs 11232");
        }
        if (proj->arrow && proj->type != 631 && pl->phantasm_time > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented phantasmTime Projectile.cs 11291");
        }
        if (dealt > 0 && npc->life_max > 5 && proj->friendly
            && !proj->hostile && proj->ai_style != 59) {
            if (pl->ghost_heal || pl->ghost_hurt || pl->beetle_offense
                || (pl->set_nebula && proj->ai_style == 0)) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented on-hit lifesteal Projectile.cs 11258");
            }
        }
    }
    if (flag && pl->melee_enchant == 7) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented meleeEnchant 7 Projectile.cs 11325");
    }
    if (sim->world.net_mode != 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SendStrikeNPC Projectile.cs 11331");
    }

    /* Immunity. Projectile.cs 11347-11479. Type 1/3 use the default arm. */
    if (proj->uses_id_static_npc_immunity) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented usesIDStaticNPCImmunity Projectile.cs 11347");
    }
    if (proj->uses_local_npc_immunity && proj->local_npc_hit_cooldown != -2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented usesLocalNPCImmunity Projectile.cs 11473");
    }
    if (proj->penetrate != 1 || proj->applies_immunity_time_on_single_hits) {
        if (owner >= 0 && owner < 256)
            npc->immune[owner] = 10;
    }

    if (proj->penetrate > 0 && proj->type != 317 && proj->type != 866) {
        proj->penetrate--;
        if (proj->penetrate == 0) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (proj->stops_dealing_damage_after_penetrate_hits) {
                proj->penetrate = -1;
                proj->damage = 0;
            }
            *flag4 = 0;
        }
    }
    proj->num_hits++;
    (void)i;
    return TR_TICK_OK;
}

int tr_npc_combat_projectile_damage_npcs(tr_tick_sim_t *sim,
                                         tr_tick_projectile_t *proj)
{
    int32_t i;
    int32_t owner;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int32_t hx;
    int32_t hy;
    int32_t hw;
    int32_t hh;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "Damage NPC loop has no sim");

    /* Projectile.cs 10209-10324. Caller already gated owner==myPlayer &&
     * damage>0. Hitbox is Damage_GetHitbox: type 1/3 have no inflate. */
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    hw = proj->width;
    hh = proj->height;
    if (proj->type == 101 || proj->type == 85 || proj->type == 188
        || proj->type == 967 || proj->ai_style == 29) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage_GetHitbox type=%d Projectile.cs 11880",
                                (int)proj->type);
    }

    owner = proj->owner;
    flag = !proj->npc_proj && !proj->trap;
    flag2 = proj->uses_owner_melee_hit_cd && flag && owner < 255;
    flag3 = proj->damage > 0;
    if (!flag3)
        return TR_TICK_OK;
    if (flag2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented usesOwnerMeleeHitCD Projectile.cs 10311");
    }
    if (proj->type == 626 || proj->type == 627 || proj->type == 628) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented stardust dragon immunity Projectile.cs 10315");
    }

    flag4 = 1;
    for (i = 0; i < 200 && flag4; i++) {
        tr_tick_npc_t *npc;
        int flag5;
        int flag6;
        int flag8;
        int flag9;
        int32_t nx;
        int32_t ny;

        if (i >= sim->npc_count)
            break;
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;

        flag5 = (!proj->uses_local_npc_immunity
                 && !proj->uses_id_static_npc_immunity)
            || (proj->uses_local_npc_immunity
                && proj->local_npc_immunity[i] == 0);
        if (proj->uses_id_static_npc_immunity) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented IsNPCIndexImmuneToProjectileType Projectile.cs 10326");
        }
        if (!((!npc->dont_take_damage
               || (npc_type_ok(npc->type)
                   && tr_npc_sets_zapping_jellyfish(npc->type)))
              && flag5)
            || (npc->ai_style == 112 && npc->ai[2] > 1.0f))
            continue;

        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;

        flag6 = !npc->friendly;
        if (proj->type == 318)
            flag6 = 1;
        if (npc->type == 22 && owner < 255 && sim->players[owner].kill_guide)
            flag6 = 1;
        if (npc->type == 54 && owner < 255 && sim->players[owner].kill_clothier)
            flag6 = 1;
        if (owner < 255) {
            /* Player.CanNPCBeHitByPlayerOrPlayerProjectile. Player.cs 17359. */
            if (npc_type_ok(npc->type) && tr_npc_sets_counts_as_critter(npc->type)
                && (sim->players[owner].dont_hurt_critters
                    || proj->minion || proj->sentry
                    || (proj_type_ok(proj->type)
                        && (tr_proj_sets_minion_shot(proj->type)
                            || tr_proj_sets_sentry_shot(proj->type)))))
                flag6 = 0;
        }

        if (!((proj->friendly
               && (flag6
                   || (npc_type_ok(npc->type)
                       && tr_npc_sets_zapping_jellyfish(npc->type))))
              || (proj->hostile && npc->friendly
                  && !npc->dont_take_damage_from_hostiles))) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        flag8 = proj->max_penetrate == 1 && !proj->uses_local_npc_immunity
            && !proj->uses_id_static_npc_immunity;
        if (!(owner < 0 || npc->immune[owner] == 0 || flag8)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        flag9 = 0;
        if (proj->type == 11 && (npc->type == 47 || npc->type == 57))
            flag9 = 1;
        else if (proj->type == 31 && npc->type == 69)
            flag9 = 1;
        else if (npc->trap_immune && proj->trap)
            flag9 = 1;
        else if (npc->immortal && proj->npc_proj)
            flag9 = 1;
        if (flag9) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }
        if (!(npc->no_tile_collide || !proj->owner_hit_check)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented ownerHitCheck Projectile.cs 10370");
        }

        nx = tr_f32_to_i32(npc->position.x);
        ny = tr_f32_to_i32(npc->position.y);
        if (npc->type == 414) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Colliding type 414 Projectile.cs 10372");
        }
        if (!rect_intersects(hx, hy, hw, hh, nx, ny, npc->width, npc->height)) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            continue;
        }

        rc = apply_hit(sim, proj, npc, i, &flag4);
        if (rc != TR_TICK_OK)
            return rc;

        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }

    if (flag3) {
        int32_t my = sim->world.my_player;
        if (my >= 0 && my < TR_TICK_SIM_PLAYER_CAP
            && sim->players[my].hostile) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Damage PvP loop Projectile.cs 11622");
        }
    }
    return TR_TICK_OK;
}

int tr_npc_strike_npc_hit(tr_tick_sim_t *sim, int32_t npc_slot,
                          const tr_npc_hit_info_t *hit, int from_net,
                          int no_player_interaction, int32_t *dmg_done)
{
    tr_tick_npc_t *npc;
    int rc;
    int32_t dealt = 0;

    /* NPC.StrikeNPC(HitInfo). Player.ItemCheck melee. Body is strike_npc. */
    (void)from_net;
    if (!sim || !hit)
        return TR_TICK_ERR_ARG;
    if (npc_slot < 0 || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for npc", (int)npc_slot);
    npc = &sim->npcs[npc_slot];
    if (hit->instant_kill)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StrikeNPC InstantKill NPC.cs:65726");
    rc = strike_npc(sim, npc, hit->damage, hit->crit, hit->hit_direction,
                    hit->knockback, no_player_interaction, &dealt);
    if (rc != TR_TICK_OK)
        return rc;
    if (dmg_done)
        *dmg_done = dealt;
    return TR_TICK_OK;
}
