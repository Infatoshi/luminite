/* Shared projectile shell: NewProjectile slot/eviction, Damage's hostile
 * player-hit arm, and the Hurt path that arm calls.
 *
 * Oracle: Projectile.FindOldestProjectile Projectile.cs 9126-9137,
 * NewProjectile free-slot search 9164-9173, Damage hostile player arm
 * 11767-11874, Player.Hurt 31431-31972, CombatText.NewText CombatText.cs
 * 42-98, Main.DamageVar Main.cs 57320-57341.
 *
 * What the existing projectile phase already covers (projectile_update.c /
 * projectile_new.c) and stays fail-closed here:
 *   pre-AI / post-AI Update shell, timeLeft decrement and expiry Kill,
 *   Kill type-independent bookkeeping (projectileIdentity, timeLeft=0,
 *   TryCancelChannel, active=false) plus per-type visual/drop arms,
 *   Damage NPC-hit arm (npc-combat-strike owns StrikeNPC; live NPCs stay
 *   UNIMPLEMENTED at Projectile.cs 10313), BombsHurtPlayers Hurt (11929),
 *   PvP player loop (11622), Damage_GetHitbox special inflates, Colliding
 *   non-rect styles.
 *
 * Player.Hurt overlap: player-npc-collision wrote hellstone/src/player/hurt.c
 * in its own tree. This file has the projectile-only Hurt slice used by
 * Damage's hostile arm. Integrator: keep one Hurt body.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

enum {
    TR_PROJ_POOL = 1000,
    TR_PROJ_HURT_DAMAGE_VAR_SITE = 57327u,
    TR_PROJ_HURT_COMBAT_X_SITE = 31767u,
    TR_PROJ_HURT_COMBAT_Y_SITE = 31768u,
    TR_PROJ_HURT_DUST_SITE = 31951u,
    TR_PROJ_HURT_EYE_JUST_TOOK_DAMAGE = 3,
    TR_PROJ_DAMAGE_VAR_PERCENT = 15
};

static int32_t cs_math_round(double x)
{
    /* System.Math.Round MidpointRounding.ToEven. Main.cs 57341. */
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

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. Screen cull before NewDust body RNG. */
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
}

static int32_t damage_var(tr_tick_sim_t *sim, float dmg, float luck)
{
    /* Main.DamageVar Main.cs 57325-57341. percent = 15. */
    float num;
    int32_t roll;

    roll = tr_rng_next_range(&sim->main_rand, -TR_PROJ_DAMAGE_VAR_PERCENT,
                             TR_PROJ_DAMAGE_VAR_PERCENT + 1,
                             TR_PROJ_HURT_DAMAGE_VAR_SITE);
    num = dmg * (1.0f + (float)roll * 0.01f);
    if (luck > 0.0f || luck < 0.0f)
        return -1;
    return cs_math_round((double)num);
}

static int combat_text_rand(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* CombatText.NewText CombatText.cs 42-98. netMode 0 still draws.
     * combatText is schema-skipped presentation. */
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    xmin = -tr_f64_to_i32((double)p->width * 0.5);
    xmax = tr_f64_to_i32((double)p->width * 0.5) + 1;
    ymin = -tr_f64_to_i32((double)p->height * 0.5);
    ymax = tr_f64_to_i32((double)p->height * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, TR_PROJ_HURT_COMBAT_X_SITE);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, TR_PROJ_HURT_COMBAT_Y_SITE);
    return TR_TICK_OK;
}

static int hurt_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, double num2,
                     int32_t hit_direction)
{
    /* Player.Hurt Player.cs 31937-31964. NextFloat is a NewDust argument. */
    double num24;
    int32_t num27;
    int culled;

    num24 = num2 / (double)p->stat_life_max2 * 100.0;
    culled = 0;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        culled = 1;
    else if (!dust_on_screen(sim, p->position))
        culled = 1;
    (void)hit_direction;
    for (num27 = 0; (double)num27 < num24; num27++) {
        /* Utils.NextFloat is (float)NextDouble. Utils.cs 754. */
        (void)tr_rng_next_double(&sim->main_rand, TR_PROJ_HURT_DUST_SITE);
        if (!culled) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Hurt Dust.NewDust on-screen Player.cs 31962");
        }
    }
    return TR_TICK_OK;
}

static int player_hurt_from_projectile(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_projectile_t *proj,
                                       int32_t damage, int32_t hit_direction,
                                       int32_t cooldown_counter, int dodgeable,
                                       double *damage_out)
{
    /* Player.Hurt Player.cs 31431 then Hurt(HurtInfo) Player.cs 31761.
     * statDefense and DefenseEffectiveness are schema-unbound and restore
     * at 0; copper loadout defense is 0 so GetDamage is identity.
     * Overlap: player-npc-collision hurt.c player_hurt(). */
    int flag;
    float knockback;
    float info_knockback;
    int32_t info_damage;
    double num2;
    int32_t immune_time;
    int rc;

    *damage_out = 0.0;

    if (p->shimmering)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt shimmer dodge Player.cs 31435");
    if (p->creative_god_mode)
        return TR_TICK_OK;

    flag = p->immune ? 0 : 1;
    switch (cooldown_counter) {
    case 0:
    case 1:
    case 3:
    case 4:
        flag = p->hurt_cooldowns[cooldown_counter] <= 0 ? 1 : 0;
        break;
    case 2:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt DD2 ogre knockback Player.cs 31454");
    default:
        break;
    }
    if (!flag)
        return TR_TICK_OK;

    if (p->endurance != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt endurance Player.cs 31587");
    if (p->set_solar && p->solar_shields > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt setSolar Player.cs 31588");
    if (p->beetle_defense && p->beetle_orbs > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt beetleDefense Player.cs 31591");
    if (p->defended_by_paladin)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt paladin shield Player.cs 31594");

    info_damage = damage;
    if (info_damage < 1)
        info_damage = 1;
    knockback = 4.5f;
    info_knockback = knockback;
    if (p->no_knockback)
        info_knockback = 0.0f;

    if (dodgeable) {
        if (p->who_am_i == sim->world.my_player && p->black_belt)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Hurt blackBelt Player.cs 31491");
        if (p->who_am_i == sim->world.my_player && p->shadow_dodge)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Hurt shadowDodge Player.cs 31501");
    }

    if (p->who_am_i == sim->world.my_player && p->panic)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt panic AddBuff Player.cs 31521");
    if (p->who_am_i == sim->world.my_player && p->set_squire_t2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt setSquireT2 AddBuff Player.cs 31524");
    p->stealth = 1.0f;
    if (p->who_am_i == sim->world.my_player && p->has_football)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt hasFootball Player.cs 31544");
    if (p->channel)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt channel Player.cs 31564");
    if (p->item_animation > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt itemAnimation Player.cs 31568");
    if (p->invis)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt invis DelBuff Player.cs 31574");
    if (p->magic_cuffs)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt magicCuffs Player.cs 31652");

    rc = combat_text_rand(sim, p);
    if (rc != TR_TICK_OK)
        return rc;

    num2 = (double)info_damage;
    p->stat_life -= info_damage;
    switch (cooldown_counter) {
    case -1:
        p->immune = 1;
        if (p->long_invince)
            immune_time = (num2 == 1.0) ? 40 : 80;
        else
            immune_time = (num2 == 1.0) ? 20 : 40;
        p->immune_time = immune_time;
        break;
    case 0:
    case 1:
    case 3:
    case 4:
        if (num2 == 1.0)
            p->hurt_cooldowns[cooldown_counter] = p->long_invince ? 40 : 20;
        else
            p->hurt_cooldowns[cooldown_counter] = p->long_invince ? 80 : 40;
        break;
    default:
        break;
    }

    p->life_regen_time = 0.0f;
    if (proj->type >= 0 && proj->type < TR_PROJ_SETS_COUNT
        && tr_proj_sets_dismounts_players_on_hit(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt DismountsPlayersOnHit type=%d Player.cs 31818",
                                (int)proj->type);

    if (p->is_petting_animal)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt StopPettingAnimal Player.cs 27073");
    if (p->sitting.is_sitting)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt SitUp PlayerSittingHelper.cs 69");
    if (p->sleeping.is_sleeping)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Hurt StopSleeping PlayerSleepingHelper.cs 112");

    if (info_knockback != 0.0f && hit_direction != 0) {
        if (p->mount.active)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Hurt mount knockback Player.cs 31914");
        p->velocity.x = info_knockback * (float)hit_direction;
        p->velocity.y = info_knockback * -7.0f / 9.0f;
        p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);
    }

    p->eye_helper.state = TR_PROJ_HURT_EYE_JUST_TOOK_DAMAGE;
    p->eye_helper.time_in_state = 0;

    if (p->stat_life > 0) {
        rc = hurt_dust(sim, p, num2, hit_direction);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        p->stat_life = 0;
        if (p->who_am_i == sim->world.my_player)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Hurt KillMe Player.cs 31972");
    }

    *damage_out = num2;
    return TR_TICK_OK;
}

int tr_projectile_find_oldest(const tr_tick_sim_t *sim)
{
    /* Projectile.FindOldestProjectile. Projectile.cs 9126-9137. */
    int32_t result;
    int32_t num;
    int32_t i;
    int32_t n;

    result = 1000;
    num = 9999999;
    if (!sim)
        return result;
    n = sim->projectile_count;
    if (n > TR_PROJ_POOL)
        n = TR_PROJ_POOL;
    if (n > TR_TICK_SIM_PROJECTILE_CAP)
        n = TR_TICK_SIM_PROJECTILE_CAP;
    for (i = 0; i < TR_PROJ_POOL && i < n; i++) {
        const tr_tick_projectile_t *p = &sim->projectiles[i];
        if (!p->net_important && p->time_left < num) {
            result = i;
            num = p->time_left;
        }
    }
    return result;
}

int tr_projectile_damage_hostile_player(tr_tick_sim_t *sim,
                                        tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t my_player;
    int32_t owner;
    int32_t num49;
    int32_t num50;
    int32_t num51;
    int32_t num54;
    int32_t px;
    int32_t py;
    int32_t hit_x;
    int32_t hit_y;
    int32_t hit_w;
    int32_t hit_h;
    int flag28;
    int dodgeable;
    double hurt;
    int rc;

    /* Projectile.Damage hostile player arm. Projectile.cs 11767-11874. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "Damage hostile has no sim");
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!proj->hostile)
        return TR_TICK_OK;
    my_player = sim->world.my_player;
    if (my_player >= 255)
        return TR_TICK_OK;
    if (proj->damage <= 0)
        return TR_TICK_OK;

    num49 = -1;
    switch (proj->type) {
    case 452:
    case 454:
    case 455:
    case 462:
    case 871:
    case 872:
    case 873:
    case 874:
    case 919:
    case 923:
    case 924:
        num49 = 1;
        break;
    default:
        break;
    }

    if (my_player < 0 || my_player >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Damage hostile myPlayer=%d Projectile.cs 11793",
                                (int)my_player);
    pl = &sim->players[my_player];
    flag28 = 0;
    if (pl->active && !pl->dead && (!pl->immune || num49 != -1))
        flag28 = 1;
    if (flag28 && proj->type == 281)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type 281 player filter Projectile.cs 11795");
    if (sim->world.get_good_world && proj->type == 281)
        flag28 = 1;

    hit_x = tr_f32_to_i32(proj->position.x);
    hit_y = tr_f32_to_i32(proj->position.y);
    hit_w = proj->width;
    hit_h = proj->height;
    if (proj->type == 101 || proj->type == 85 || proj->type == 188
        || proj->type == 967 || proj->ai_style == 29)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage_GetHitbox type=%d Projectile.cs 11877",
                                (int)proj->type);

    px = tr_f32_to_i32(pl->position.x);
    py = tr_f32_to_i32(pl->position.y);
    if (!flag28
        || !rect_intersects(hit_x, hit_y, hit_w, hit_h, px, py, pl->width,
                            pl->height))
        return TR_TICK_OK;

    /* CombinedHooks.CanBeHitByProjectile: no mods, always true.
     * Projectile.cs 11804. */

    if (proj->ai_style == 15 || proj->type == 973 || proj->type == 85
        || proj->type == 985 || proj->ai_style == 190 || proj->type == 623
        || proj->type == 933)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12151",
                                (int)proj->type);

    num50 = 1;
    if (pl->position.x + (float)(pl->width / 2)
        < proj->position.x + (float)(proj->width / 2))
        num50 = -1;

    if (pl->shield_parry_time_left > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CanParryAgainst Projectile.cs 11809");

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "Damage hostile owner=%d Projectile.cs 11810",
                                (int)owner);
    if (sim->players[owner].luck != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck Projectile.cs 11810");
    num51 = damage_var(sim, (float)proj->damage, 0.0f - sim->players[owner].luck);
    if (num51 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DamageVar luck Projectile.cs 11810");

    /* TML comments out the in-Damage difficulty multiply and uses
     * num51 * 2, then CombinedHooks.ModifyHitByProjectile (via
     * PlayerLoader.ModifyHurt) multiplies SourceDamage by
     * Main.GameModeInfo.EnemyDamageMultiplier. CombinedHooks.cs 185-194.
     * GameModeInfo is unbound after GetUninitializedObject restore, so the
     * multiplier is 0 and GetDamage clamps to 1. Player.TML.Hurt.cs 149. */
    num54 = num51 * 2;
    if (!proj->reflected
        && !(proj->type >= 0 && proj->type < TR_PROJ_SETS_COUNT
             && tr_proj_sets_player_hurt_damage_ignores_difficulty_scaling(proj->type)))
        num54 = 1;
    if (proj->type == 961)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type 961 penetrate Projectile.cs 11836");

    dodgeable = 1;
    if (((proj->type >= 871 && proj->type <= 874) || proj->type == 919
         || proj->type == 923 || proj->type == 924)
        && proj->damage == 9999)
        dodgeable = 0;

    if (proj->type >= 0 && proj->type < TR_PROJ_SETS_COUNT
        && tr_proj_sets_is_agravestone(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage gravestone playerIndex Projectile.cs 11848");

    rc = player_hurt_from_projectile(sim, pl, proj, num54, num50, num49,
                                     dodgeable, &hurt);
    if (rc != TR_TICK_OK)
        return rc;
    if (hurt > 0.0 && !pl->dead) {
        /* Projectile.StatusPlayer. Projectile.cs 9978-10144. Type 31 is a
         * no-op (no matching arm). */
        if (proj->type == 31)
            ;
        else
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented StatusPlayer type=%d Projectile.cs 9978",
                                    (int)proj->type);
    }
    if (proj->trap)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage trapDebuffSource Projectile.cs 11855");

    if (proj->type == 435 || proj->type == 682 || proj->type == 436
        || proj->type == 437)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage penetrate type=%d Projectile.cs 11863",
                                (int)proj->type);
    if (proj->type == 681)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type 681 timeLeft Projectile.cs 11869");
    return TR_TICK_OK;
}
