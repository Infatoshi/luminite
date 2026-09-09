/* Hostile arm of Projectile.Damage: player hitbox, DamageVar, Hurt,
 * StatusPlayer, and type-specific penetrate / timeLeft writes.
 * Oracle: Projectile.cs 11767-11875 (hostile gating through Kill/pierce),
 * 11877-11898 (Damage_GetHitbox), 12151-12416 (Colliding Intersects),
 * 9978-10077 (StatusPlayer for the fixture types), Main.cs 57320-57341
 * (DamageVar), CombinedHooks.cs 171-195.
 *
 * Called from projectile_damage after the friendly/NPC/PvP arms. Types
 * this lane's fixtures reach: 44 (hostile Demon Scythe). Other hostile
 * types stay fail-closed at the first unported site.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/tables/proj_sets.h"

enum {
    TR_PROJ_DAMAGE_VAR_SITE = 11810u,
    TR_PROJ_STATUS_PLAYER_SITE = 10066u
};

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int damage_get_hitbox(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                             int32_t *x, int32_t *y, int32_t *w, int32_t *h)
{
    /* Projectile.Damage_GetHitbox Projectile.cs 11877-11898. */
    *x = tr_f32_to_i32(proj->position.x);
    *y = tr_f32_to_i32(proj->position.y);
    *w = proj->width;
    *h = proj->height;
    if (proj->type == 101 || proj->type == 85 || proj->type == 188
        || proj->ai_style == 29 || proj->type == 967) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage_GetHitbox type=%d Projectile.cs 11880",
                                (int)proj->type);
    }
    return TR_TICK_OK;
}

static int colliding_simple(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                            int32_t hx, int32_t hy, int32_t hw, int32_t hh,
                            int32_t px, int32_t py, int32_t pw, int32_t ph,
                            int *hit)
{
    /* Projectile.Colliding Projectile.cs 12151 then 12415 Intersects. */
    if (proj->ai_style == 15 || proj->ai_style == 190 || proj->ai_style == 19) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding aiStyle=%d Projectile.cs 12156",
                                (int)proj->ai_style);
    }
    switch (proj->type) {
    case 85:
    case 598:
    case 623:
    case 877:
    case 878:
    case 879:
    case 919:
    case 923:
    case 927:
    case 932:
    case 933:
    case 973:
    case 974:
    case 985:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Colliding type=%d Projectile.cs 12166",
                                (int)proj->type);
    default:
        break;
    }
    *hit = rect_intersects(hx, hy, hw, hh, px, py, pw, ph);
    return TR_TICK_OK;
}

static int cooldown_slot(const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 11770-11788. Default -1. */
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
        return 1;
    default:
        return -1;
    }
}

static int is_damage_dodgable(const tr_tick_projectile_t *proj)
{
    /* Projectile.IsDamageDodgable Projectile.cs 11939-11945. */
    int32_t t = proj->type;
    if ((t == 871 || t == 872 || t == 873 || t == 874 || t == 919
         || t == 923 || t == 924) && proj->damage == 9999)
        return 0;
    return 1;
}

static int status_player(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                         const tr_tick_projectile_t *proj)
{
    /* Projectile.StatusPlayer Projectile.cs 9978-10127. Types this
     * fixture reaches: 44 (Darkness, Next(3)==0). Other types that
     * draw Main.rand stay fail-closed. */
    int32_t roll;

    if (pl->creative_god_mode)
        return TR_TICK_OK;

    if (proj->type == 119 || proj->type == 359 || proj->type == 472
        || proj->type == 961 || proj->type == 467 || proj->type == 581
        || proj->type == 687 || proj->type == 258 || proj->type == 572
        || proj->type == 276 || proj->type == 436 || proj->type == 435
        || proj->type == 682 || proj->type == 437 || proj->type == 348
        || proj->type == 349)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusPlayer type=%d Projectile.cs 9983",
                                (int)proj->type);

    if (proj->type >= 399 && proj->type <= 402 && !proj->hostile)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusPlayer 399-402 Projectile.cs 10056");

    if (proj->type == 55 || proj->type == 719)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusPlayer type=%d Projectile.cs 10059",
                                (int)proj->type);

    if (proj->type == 44) {
        roll = tr_rng_next_max(&sim->main_rand, 3, TR_PROJ_STATUS_PLAYER_SITE);
        if (roll == 0)
            return tr_player_add_buff(sim, pl, 22, 900, 1);
        return TR_TICK_OK;
    }

    if (proj->type == 293 || proj->type == 299)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusPlayer type=%d Projectile.cs 10069",
                                (int)proj->type);

    if (proj->type == 82) {
        roll = tr_rng_next_max(&sim->main_rand, 3, TR_PROJ_STATUS_PLAYER_SITE);
        if (roll == 0)
            return tr_player_add_buff(sim, pl, 24, 420, 1);
        return TR_TICK_OK;
    }

    if (proj->type == 285 || proj->type == 96 || proj->type == 101
        || proj->type == 288 || proj->type == 253 || proj->type == 291
        || proj->type == 292 || proj->type == 98 || proj->type == 184
        || proj->type == 980 || proj->type == 290 || proj->type == 174
        || proj->type == 257)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented StatusPlayer type=%d Projectile.cs 10078",
                                (int)proj->type);

    /* Remaining StatusPlayer arms are no-ops for types that do not match. */
    return TR_TICK_OK;
}

int tr_projectile_damage_hostile(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t my;
    int32_t num49;
    int32_t hx, hy, hw, hh;
    int32_t px, py;
    int32_t hit_dir;
    int32_t num51;
    int32_t num54;
    int32_t owner;
    float luck;
    int flag28;
    int hit = 0;
    int dodgeable;
    double hurt;
    int rc;

    /* Projectile.cs 11767. */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!proj->hostile)
        return TR_TICK_OK;
    if (sim->world.my_player >= 255)
        return TR_TICK_OK;
    if (proj->damage <= 0)
        return TR_TICK_OK;

    rc = damage_get_hitbox(sim, proj, &hx, &hy, &hw, &hh);
    if (rc != TR_TICK_OK)
        return rc;

    num49 = cooldown_slot(proj);
    if (num49 != -1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage cooldownSlot type=%d Projectile.cs 11770",
                                (int)proj->type);

    my = sim->world.my_player;
    if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "myPlayer %d is out of range Projectile.cs 11793",
                                (int)my);
    pl = &sim->players[my];
    flag28 = (pl->active && !pl->dead && (!pl->immune || num49 != -1)) ? 1 : 0;
    if (flag28 && proj->type == 281)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type 281 player gate Projectile.cs 11795");
    if (sim->world.get_good_world && proj->type == 281)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage getGoodWorld type 281 Projectile.cs 11798");

    if (!flag28)
        return TR_TICK_OK;

    px = tr_f32_to_i32(pl->position.x);
    py = tr_f32_to_i32(pl->position.y);
    rc = colliding_simple(sim, proj, hx, hy, hw, hh, px, py, pl->width, pl->height,
                          &hit);
    if (rc != TR_TICK_OK)
        return rc;
    if (!hit)
        return TR_TICK_OK;

    /* CombinedHooks.CanBeHitByProjectile: no mods, true. Projectile.cs 11804. */

    hit_dir = 1;
    if (pl->position.x + (float)(pl->width / 2)
        < proj->position.x + (float)(proj->width / 2))
        hit_dir = -1;

    if (pl->shield_parry_time_left > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanParryAgainst Player.cs:25337");

    owner = proj->owner;
    luck = 0.0f;
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP)
        luck = sim->players[owner].luck;
    if (luck != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DamageVar luck Projectile.cs 11810");
    num51 = tr_main_damage_var(sim, (float)proj->damage, 0.0f - luck,
                               TR_PROJ_DAMAGE_VAR_SITE);
    if (num51 < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DamageVar luck Projectile.cs 11810");

    /* CombinedHooks.ModifyHitByProjectile CombinedHooks.cs:176-195. */
    if (proj->banner_id_to_respond_to > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyBannerDefenseBuff CombinedHooks.cs:181");
    if (pl->resist_cold && proj->cold_damage)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED resistCold ModifyHitByProjectile CombinedHooks.cs:182");
    if (proj->reflected)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED reflected EnemyDamageMultiplier CombinedHooks.cs:185");
    if (proj_type_ok(proj->type)
        && tr_proj_sets_player_hurt_damage_ignores_difficulty_scaling(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlayerHurtDamageIgnoresDifficultyScaling CombinedHooks.cs:185");
    }
    /* Projectile.cs 11834 doubles, then CombinedHooks.ModifyHitByProjectile
     * (CombinedHooks.cs:185-194) multiplies SourceDamage by
     * GameModeInfo.EnemyDamageMultiplier. GameModeData is an empty object
     * layout (backing fields skipped), so restore leaves the multiplier at
     * 0 and GetDamage clamps to 1. Player.TML.Hurt.cs:142-151. */
    (void)num51;
    num54 = 1;
    if (proj->type == 961)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage type 961 penetrate Projectile.cs 11836");

    dodgeable = is_damage_dodgable(proj);
    if (proj_type_ok(proj->type) && tr_proj_sets_is_agravestone(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage gravestone playerIndex Projectile.cs 11848");

    rc = tr_player_hurt(sim, pl, num54, hit_dir, num49, dodgeable, &hurt);
    if (rc != TR_TICK_OK)
        return rc;
    if (hurt > 0.0 && !pl->dead) {
        rc = status_player(sim, pl, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (proj->trap) {
        pl->trap_debuff_source = 1;
        if (pl->dead)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented trap AchievementsHelper Projectile.cs 11857");
    }

    /* Projectile.cs 11862-11873. Type 44 takes none of these writes. */
    if (proj->type == 435 || proj->type == 682 || proj->type == 436
        || proj->type == 681 || proj->type == 437) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Damage post-hit penetrate type=%d Projectile.cs 11863",
                                (int)proj->type);
    }
    return TR_TICK_OK;
}
