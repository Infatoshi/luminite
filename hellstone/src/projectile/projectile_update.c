/* Projectile.Update phase. Census phases.json name=projectile.
 * Oracle: Projectile.cs 12986-13500 (Update), 13510-13616
 * (UpdateEnchantmentVisuals / EmitEnchantmentVisualsAt), VanillaAI at 16716.
 */

#include "terraria/projectile/projectile.h"

#include "terraria/projectile/projectile_ai.h"
#include "terraria/tables/proj_sets.h"

#include <string.h>

enum { TR_PROJ_MAX = 1000 };

static int proj_type_ok(int32_t type)
{
    return type >= 0 && type < TR_PROJ_SETS_COUNT;
}

/* Match C# `new Projectile()` field initializers. Projectile.cs 67-418,
 * Entity.cs 21-68. LuminiteTickPhases.cs 289-290 ignoreErrors catch. */
static void construct_new(tr_tick_projectile_t *p)
{
    memset(p, 0, sizeof(*p));
    p->direction = 1;
    p->sprite_direction = 1;
    p->scale = 1.0f;
    p->step_speed = 1.0f;
    p->owner = 255;
    p->owner_hit_check_distance = 1000.0f;
    p->penetrate = 1;
    p->max_penetrate = 1;
    p->proj_u_uid = -1;
    p->local_npc_hit_cooldown = -2;
    p->id_static_npc_hit_cooldown = -1;
    p->name_override = -1;
    p->misc_text = -1;
}

static int vanilla_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.VanillaAI. Projectile.cs 16716. */
    if (proj->ai_style == 10)
        return tr_projectile_ai_style_010(sim, proj);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented VanillaAI aiStyle=%d Projectile.cs 16716",
                            (int)proj->ai_style);
}

static int projectile_ai(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.AI -> ProjectileLoader.ProjectileAI. Projectile.cs 16711,
     * ProjectileLoader.cs 142-157. No mods: PreAI is true, VanillaAI runs. */
    return vanilla_ai(sim, proj);
}

static int emit_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    int32_t owner;

    /* CombinedHooks.EmitEnchantmentVisualsAt. CombinedHooks.cs 133-139.
     * TryGetOwner uses Main.player[owner]; owner 255 is the dummy slot and
     * is inactive, so PlayerLoader is skipped. ProjectileLoader is a no-op
     * without GlobalProjectile hooks. */

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented EmitEnchantmentVisualsAt owner=%d Projectile.cs 13543",
                                (int)owner);
    pl = &sim->players[owner];

    /* Projectile.cs 13545. frostBurn short-circuits; melee is not read. */
    if (pl->frost_burn) {
        /* melee getter would NRE the same way as 13552. */
        construct_new(proj);
        return TR_TICK_OK;
    }

    /* Projectile.cs 13552: `if (melee && player.magmaStone ...)`.
     * melee -> CountsAsClass(DamageClass.Melee) -> DamageType.Type.
     * Checkpoint restore uses GetUninitializedObject (LuminiteTickCheckpoint.cs
     * 1134); DamageType is an unbound class reference and stays null, so the
     * getter throws. Main.ignoreErrors is true; LuminiteTickPhases.cs 285-291
     * replaces the slot with `new Projectile()`. */
    (void)pl;
    construct_new(proj);
    return TR_TICK_OK;
}

static int update_enchantment_visuals(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.UpdateEnchantmentVisuals. Projectile.cs 13510-13533. */
    if (proj->npc_proj)
        return TR_TICK_OK;
    if (!proj_type_ok(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateEnchantmentVisuals type=%d Projectile.cs 13524",
                                (int)proj->type);
    }
    if (tr_proj_sets_is_awhip(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented whip UpdateEnchantmentVisuals Projectile.cs 13524");
    }
    return emit_enchantment_visuals(sim, proj);
}

static int update_one(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t slot)
{
    int rc;

    /* Projectile.Update. Projectile.cs 12986-13500. */
    if (!proj->active)
        return TR_TICK_OK;

    if (sim->world.net_mode == 1 && proj_type_ok(proj->type)
        && (tr_proj_sets_is_agolf_ball(proj->type) || proj->type == 820)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client golf section load Projectile.cs 12991");
    }

    proj->num_updates = proj->extra_updates;
    while (proj->num_updates >= 0) {
        proj->num_updates--;
        if (proj->type == 640 && proj->ai[1] > 0.0f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented type 640 extra-update skip Projectile.cs 13001");
        }

        if (proj->position.x <= sim->world.left_world
            || proj->position.x + (float)proj->width >= sim->world.right_world
            || proj->position.y <= sim->world.top_world
            || proj->position.y + (float)proj->height >= sim->world.bottom_world) {
            proj->active = 0;
            return TR_TICK_OK;
        }

        if (!proj->no_enchantment_visuals) {
            rc = update_enchantment_visuals(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            /* ignoreErrors catch rebuilt the slot; Update does not continue. */
            if (!proj->active && proj->type == 0)
                return TR_TICK_OK;
        }

        if (proj->minion || proj->sentry) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented minion/sentry damage stats Projectile.cs 13017");
        }

        /* ContinuouslyUpdateDamageStats is unbound and defaults false after
         * restore. A true value would be a TML property we do not bind. */

        if (proj->minion && proj->num_updates == -1 && proj->type != 625
            && proj->type != 628) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented minion slot bookkeeping Projectile.cs 13028");
        }

        {
            float num3 = 1.0f + (proj->velocity.x < 0.0f ? -proj->velocity.x
                                                         : proj->velocity.x) / 3.0f;
            if (proj->gfx_off_y > 0.0f) {
                proj->gfx_off_y -= num3 * proj->step_speed;
                if (proj->gfx_off_y < 0.0f)
                    proj->gfx_off_y = 0.0f;
            } else if (proj->gfx_off_y < 0.0f) {
                proj->gfx_off_y += num3 * proj->step_speed;
                if (proj->gfx_off_y > 0.0f)
                    proj->gfx_off_y = 0.0f;
            }
            if (proj->gfx_off_y > 16.0f)
                proj->gfx_off_y = 16.0f;
            if (proj->gfx_off_y < -16.0f)
                proj->gfx_off_y = -16.0f;
        }

        proj->old_velocity = proj->velocity;
        proj->who_am_i = slot;
        if (proj->sound_delay > 0)
            proj->sound_delay--;
        proj->net_update = 0;
        {
            int j;
            for (j = 0; j < 255; j++) {
                if (proj->player_immune[j] > 0)
                    proj->player_immune[j]--;
            }
        }
        if (proj->uses_local_npc_immunity) {
            int k;
            for (k = 0; k < 200; k++) {
                if (proj->local_npc_immunity[k] > 0)
                    proj->local_npc_immunity[k]--;
            }
        }

        rc = projectile_ai(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;

        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Projectile.Update post-AI Projectile.cs 13091");
    }
    return TR_TICK_OK;
}

int tr_tick_phase_projectile(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_projectile_t *proj;
    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "projectile phase has no sim");
    if (slot < 0 || slot >= TR_PROJ_MAX)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "projectile slot %d", (int)slot);
    if (slot >= sim->projectile_count)
        return TR_TICK_OK;
    proj = &sim->projectiles[slot];
    /* LuminiteTickPhases.cs 283-284: headless skips inactive slots. */
    if (!proj->active)
        return TR_TICK_OK;
    return update_one(sim, proj, slot);
}
