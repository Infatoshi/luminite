/* Exact port of Projectile.VanillaAI aiStyle 148 (star spawner).
 * Oracle: Projectile.cs 28677-28679 dispatch and AI_148_StarSpawner at
 * 37418-37445. Census ai_styles.json projectile style=148 type 720
 * (FallingStarAnimation). Other types fail closed.
 *
 * Dust, light, and sound are absent from this body. Star.StarFall is
 * presentation plus Main.rand in Star.Fall (Star.cs 43-61 / 125-131);
 * Main.star is not bound, so that taken branch stays fail-closed.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style148_types[] = { 720 };

int tr_projectile_style148_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style148_types) / sizeof(k_style148_types[0]); i++) {
        if (k_style148_types[i] == type)
            return 1;
    }
    return 0;
}

static float center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 108. Integer half-width. */
    return pos_x + (float)(width / 2);
}

static int spawn_falling_star(tr_tick_sim_t *sim, const tr_tick_projectile_t *parent)
{
    int32_t slot;
    int32_t owner;
    int rc;
    tr_tick_projectile_t *child;
    tr_tick_player_t *pl;

    /* Projectile.cs 37443. NewProjectile uses position, not Center.
     * GetProjectileSource_FromThis is EntitySource_Parent (Projectile.cs 16486).
     * Owner is Main.myPlayer. Damage 1000, knockBack 10f. */
    owner = sim->world.my_player;
    rc = tr_projectile_new(sim, parent->position.x, parent->position.y,
                           parent->velocity.x, parent->velocity.y,
                           12, 1000, 10.0f, owner, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_148 NewProjectile slot %d Projectile.cs 37443",
                                (int)slot);
    child = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 119-160. Parent projectile. */
    child->original_damage = child->damage;
    child->crit += parent->crit;
    child->armor_penetration += parent->armor_penetration;
    child->banner_id_to_respond_to = parent->banner_id_to_respond_to;
    /* Player.TryUpdateChannel. Player.cs 43335-43337. */
    if (owner >= 0 && owner < TR_TICK_SIM_PLAYER_CAP) {
        pl = &sim->players[owner];
        if (pl->channel_shot_cache.projectile_type_expected == child->type)
            pl->channel_shot_cache.projectile_index_expected = child->who_am_i;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_148(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    tr_tick_player_t *local;
    int32_t my;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 148 has no sim");
    if (!tr_projectile_style148_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 148 type=%d Projectile.cs 37418",
                                (int)proj->type);
    }

    /* Projectile.cs 37420-37423. */
    if (sim->world.day_time && !sim->world.remix_world) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 37425. */
    proj->ai[0] += (float)sim->world.desired_world_events_update_rate;

    /* Projectile.cs 37426-37430. */
    if (proj->local_ai[0] == 0.0f && sim->world.net_mode != 2) {
        proj->local_ai[0] = 1.0f;
        my = sim->world.my_player;
        if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_148 LocalPlayer myPlayer=%d Projectile.cs 37428",
                                    (int)my);
        local = &sim->players[my];
        if ((double)local->position.y < sim->world.world_surface * 16.0
            && sim->world.num_stars > 0) {
            /* Star.StarFall (Star.cs 43-61) with numStars 0 only bumps the
             * static starFallCount; Main.star is not bound otherwise. */
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Star.StarFall Projectile.cs 37429");
        }
    }

    /* Projectile.cs 37432-37433. */
    if (proj->owner != sim->world.my_player || !(proj->ai[0] >= 180.0f))
        return TR_TICK_OK;

    /* Projectile.cs 37435-37441. */
    if (proj->ai[1] > -1.0f) {
        int32_t idx;
        tr_tick_player_t *pl;
        float proj_cx;
        float pl_cx;

        proj->velocity.x *= 0.35f;
        idx = tr_f32_to_i32(proj->ai[1]);
        if (idx < 0 || idx >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                    "AI_148 ai[1] player=%d Projectile.cs 37437",
                                    (int)idx);
        pl = &sim->players[idx];
        proj_cx = center_x(proj->position.x, proj->width);
        pl_cx = center_x(pl->position.x, pl->width);
        if (proj_cx < pl_cx)
            proj->velocity.x = fabsf(proj->velocity.x);
        else
            proj->velocity.x = tr_zero_minus_abs_f(proj->velocity.x);
    }

    rc = spawn_falling_star(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return tr_projectile_kill(sim, proj);
}
