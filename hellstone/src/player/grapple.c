/* Player.GrappleMovement and RemoveAllGrapplingHooks.
 * Oracle: Player.cs 18779-18874 (GrappleMovement), 18893-18985
 * (GetGrapplingForces), 18987-18994 (RefreshMovementAbilities),
 * 27064-27075 (StopVanityActions), 27148-27157 (RemoveAllGrapplingHooks),
 * 35069-35099 (ChangeDir).
 *
 * Invoked as phase player.GrappleMovement. The rest of Player.Update
 * (pulley clear at 21926, grappling reset at 23484) is not this method.
 * ExtraJumpLoader.RefreshJumps writes ExtraJumpState, which is not bound;
 * vanilla extra jumps are disabled on the copper loadout so it is a no-op.
 * ProjectileLoader.GrappleTargetPoint / GrapplePullSpeed are no-ops
 * without mods. NetMessage is net-only.
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>
#include <stdint.h>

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

static int vec_has_nans(float x, float y)
{
    /* Vector2.HasNaNs. */
    if (!isnan(x))
        return isnan(y) ? 1 : 0;
    return 1;
}

static void vec_normalize(float *x, float *y)
{
    /* FNA Vector2.Normalize: multiply by 1 / sqrt(x*x + y*y). */
    float inv = 1.0f / (float)sqrt((double)(*x * *x + *y * *y));
    *x *= inv;
    *y *= inv;
}

static void safe_normalize(float *x, float *y, float dx, float dy)
{
    /* Utils.SafeNormalize Utils.cs 1046. */
    if ((*x == 0.0f && *y == 0.0f) || vec_has_nans(*x, *y)) {
        *x = dx;
        *y = dy;
        return;
    }
    vec_normalize(x, y);
}

static int stop_vanity_actions(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.StopVanityActions. Player.cs 27064-27068. */
    p->is_petting_animal = 0;
    p->is_the_animal_being_pet_small = 0;
    if (p->sitting.is_sitting) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SitUp isSitting Player.cs:27067");
    }
    if (p->sleeping.is_sleeping) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED StopSleeping isSleeping Player.cs:27068");
    }
    return TR_TICK_OK;
}

int tr_player_remove_all_grappling_hooks(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t n;
    int rc;

    /* Player.RemoveAllGrapplingHooks. Player.cs 27148-27157. */
    tr_player_grapple_blacklist_clear(sim, p);
    p->grappling[0] = -1;
    p->grap_count = 0;
    for (n = 0; n < TR_TICK_CS_MAX_PROJECTILES; n++) {
        tr_tick_projectile_t *proj;
        if (n >= sim->projectile_count)
            break;
        proj = &sim->projectiles[n];
        if (proj->active && proj->owner == p->who_am_i && proj->ai_style == 7) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int get_grappling_forces(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                float from_x, float from_y,
                                int *has_dir, int32_t *dir_out,
                                float *vel_x, float *vel_y)
{
    float num = 0.0f;
    float num2 = 0.0f;
    int32_t num3 = 0;
    int32_t i;
    float num6;
    float num7;
    float num8;
    float num9;
    float num10;
    int32_t t0;
    int32_t gi0;

    /* Player.GetGrapplingForces. Player.cs 18893-18985. */
    *has_dir = 0;
    *dir_out = 0;
    for (i = 0; i < p->grap_count; i++) {
        int32_t gi;
        tr_tick_projectile_t *proj;
        int32_t type;

        if (i >= 20)
            break;
        gi = p->grappling[i];
        if (gi < 0 || gi >= sim->projectile_count) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "GetGrapplingForces grappling[%d]=%d Player.cs:18900",
                                    (int)i, (int)gi);
        }
        proj = &sim->projectiles[gi];
        if (proj->ai[0] != 2.0f || vec_has_nans(proj->position.x, proj->position.y))
            continue;
        type = proj->type;
        num += proj->position.x + (float)(proj->width / 2);
        num2 += proj->position.y + (float)(proj->height / 2);
        num3++;
        if (type == 446 || type == 652) {
            /* Player.cs 18913-18941: Anti-Gravity / Static hook steering. */
            float cx = p->position.x + (float)(p->width / 2);
            float cy = p->position.y + (float)(p->height / 2);
            float px = proj->position.x + (float)(proj->width / 2);
            float py = proj->position.y + (float)(proj->height / 2);
            float ix = (float)((p->control_right ? 1 : 0) - (p->control_left ? 1 : 0));
            float iy = (float)((p->control_down ? 1 : 0) - (p->control_up ? 1 : 0)) * p->grav_dir;
            if (type == 446) {
                float vx;
                float vy;
                if (ix != 0.0f || iy != 0.0f)
                    vec_normalize(&ix, &iy);
                ix *= 100.0f;
                iy *= 100.0f;
                vx = cx - px + ix;
                vy = cy - py + iy;
                vec_normalize(&vx, &vy);
                if (vec_has_nans(vx, vy)) {
                    vx = -0.0f;
                    vy = -1.0f;
                }
                num += vx * 200.0f;
                num2 += vy * 200.0f;
            } else {
                float v3x = px - cx;
                float v3y = py - cy;
                float v4x = v3x;
                float v4y = v3y;
                float valx = 0.0f;
                float valy = 0.0f;
                float num5 = 6.0f;
                safe_normalize(&ix, &iy, 0.0f, 0.0f);
                safe_normalize(&v4x, &v4y, 0.0f, 0.0f);
                if (ix != 0.0f || iy != 0.0f) {
                    float d = v4x * ix + v4y * iy;
                    valx = v4x * d;
                    valy = v4y * d;
                }
                if (valx * v3x + valy * v3y < 0.0f
                    && (float)sqrt((double)(v3x * v3x + v3y * v3y)) >= 600.0f)
                    num5 = 0.0f;
                num += 0.0f - v3x + valx * num5;
                num2 += 0.0f - v3y + valy * num5;
            }
        } else if (type == 865) {
            /* Player.cs 18942-18949: squirrel hook pulls along its facing. */
            float r = proj->rotation - 1.5707963705062866f;
            float v5x = (float)cos((double)r);
            float v5y = (float)sin((double)r);
            safe_normalize(&v5x, &v5y, 0.0f, 1.0f);
            num += -v5x * 28.0f;
            num2 += -v5y * 28.0f;
            if (v5x != 0.0f) {
                *has_dir = 1;
                *dir_out = v5x > 0.0f ? 1 : -1;
            }
        }
        /* ProjectileLoader.GrappleTargetPoint is a no-op without mods. */
    }

    if (num3 == 0) {
        *vel_x = p->velocity.x;
        *vel_y = p->velocity.y;
        return TR_TICK_OK;
    }

    num6 = num / (float)num3;
    num7 = num2 / (float)num3;
    *vel_x = num6 - from_x;
    *vel_y = num7 - from_y;
    num8 = (float)sqrt((double)((*vel_x) * (*vel_x) + (*vel_y) * (*vel_y)));
    num9 = 11.0f;
    gi0 = p->grappling[0];
    if (gi0 < 0 || gi0 >= sim->projectile_count) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "GetGrapplingForces grappling[0]=%d Player.cs:18971",
                                (int)gi0);
    }
    t0 = sim->projectiles[gi0].type;
    if (t0 == 315)
        num9 = 14.0f;
    if (t0 == 487)
        num9 = 12.0f;
    if (t0 >= 646 && t0 <= 649)
        num9 = 16.0f;
    /* ProjectileLoader.GrapplePullSpeed is a no-op without mods. */
    num10 = num8;
    num10 = (!(num8 > num9)) ? 1.0f : (num9 / num8);
    *vel_x *= num10;
    *vel_y *= num10;
    return TR_TICK_OK;
}

int tr_tick_player_grapple_movement(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int32_t num;
    int32_t i;
    int has_dir = 0;
    int32_t pref_dir = 0;
    float pref_vx = 0.0f;
    float pref_vy = 0.0f;
    float from_x;
    float from_y;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.GrappleMovement. Player.cs 18779. */
    if (p->grappling[0] < 0)
        return TR_TICK_OK;

    rc = stop_vanity_actions(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.my_player == p->who_am_i && p->mount.active) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GrappleMovement mount.Dismount Player.cs:18785");
    }

    p->can_carpet = 1;
    p->carpet_frame = -1;
    p->wing_frame = 1;
    if (p->velocity.y == 0.0f
        || (p->wet && (double)p->velocity.y > -0.02
            && (double)p->velocity.y < 0.02))
        p->wing_frame = 0;
    if (p->wings == 4)
        p->wing_frame = 3;
    if (p->wings == 30)
        p->wing_frame = 0;

    /* RefreshMovementAbilities(doubleJumps: true). Player.cs 18987. */
    p->wing_time = (float)p->wing_time_max;
    p->rocket_time = p->rocket_time_max;
    p->rocket_delay = 0;
    /* RefreshDoubleJumps -> ExtraJumpLoader.RefreshJumps. ExtraJumpState is
     * not bound; Enabled is false without extra-jump equipment. */

    p->rocket_frame = 0;
    p->can_rocket = 0;
    p->rocket_release = 0;
    p->fall_start = tr_f32_to_i32(p->position.y / 16.0f);

    num = -1;
    for (i = 0; i < p->grap_count; i++) {
        int32_t gi;
        if (i >= 20)
            break;
        gi = p->grappling[i];
        if (gi < 0 || gi >= sim->projectile_count) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "GrappleMovement grappling[%d]=%d Player.cs:18807",
                                    (int)i, (int)gi);
        }
        if (sim->projectiles[gi].type == 403)
            num = i;
    }

    from_x = p->position.x + (float)(p->width / 2);
    from_y = p->position.y + (float)(p->height / 2);
    rc = get_grappling_forces(sim, p, from_x, from_y, &has_dir, &pref_dir,
                              &pref_vx, &pref_vy);
    if (rc != TR_TICK_OK)
        return rc;
    if (pref_vy > 0.0f)
        p->going_down_with_grapple = 1;

    p->velocity.x = pref_vx;
    p->velocity.y = pref_vy;
    if (num != -1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED GrappleMovement minecart hook Player.cs:18817");
    }

    if (p->item_animation == 0) {
        if (p->velocity.x == 0.0f && has_dir) {
            rc = tr_player_change_dir(sim, p, pref_dir);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->velocity.x > 0.0f) {
            rc = tr_player_change_dir(sim, p, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->velocity.x < 0.0f) {
            rc = tr_player_change_dir(sim, p, -1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (p->control_jump) {
        if (p->release_jump) {
            if ((p->velocity.y == 0.0f
                 || (p->wet && (double)p->velocity.y > -0.02
                     && (double)p->velocity.y < 0.02))
                && !p->control_down) {
                p->velocity.y = 0.0f - sim->world.player_jump_speed;
                p->jump = sim->world.player_jump_height / 2;
                p->release_jump = 0;
            } else {
                p->velocity.y += 0.01f;
                p->release_jump = 0;
            }
            rc = tr_player_remove_all_grappling_hooks(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        p->release_jump = 1;
    }
    return TR_TICK_OK;
}
