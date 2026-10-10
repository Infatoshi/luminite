/* Exact port of Projectile.VanillaAI aiStyle 49 (ProjAIStyleID.ExplosiveBunny).
 * Oracle: Projectile.cs 21206-21284 inline body and OnTileCollide 14712-14734.
 * Census ai_styles.json projectile style=49. Kill visuals live in
 * projectile_update.c at Projectile.cs 54886-54943.
 *
 * Supported type: Explosive Bunny 281. Other types fail closed.
 * Dust.NewDust screen-culls before RNG; PlaySound is skipped under
 * Main.dedServ. Landing at low speed ReleaseNPC(614) through NPC.NewNPC.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style49_supported_type(int32_t type)
{
    return type == 281;
}

int tr_projectile_ai_style_049_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int flag11;
    int rc;
    int32_t slot;
    int32_t num35;
    int32_t style;
    int32_t num2;
    int32_t x;
    int32_t y;
    tr_tick_npc_t *npc;

    /* Projectile.cs 14712-14734. Type 281 only. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 49 OnTileCollide has no sim");
    if (!tr_projectile_style49_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 49 type=%d Projectile.cs 14712",
                                (int)proj->type);
    }

    flag11 = (fabsf(proj->velocity.x) + fabsf(proj->velocity.y) < 2.0f)
        || proj->ai[0] == -1.0f;
    if (proj->ai[0] == -2.0f || proj->ai[0] == -3.0f)
        flag11 = 0;

    if (flag11) {
        if (sim->world.my_player == proj->owner) {
            num35 = (proj->velocity.x > 0.0f) ? 1 : 2;
            if (proj->damage == 0)
                num35 += 2;
            /* NPC.ReleaseNPC. NPC.cs 61140-61188. netMode 0, owner is
             * myPlayer, so the local NewNPC arm runs. */
            if (sim->world.net_mode == 1) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented ReleaseNPC netMode 1 NPC.cs 61143");
            }
            if (!tr_npc_can_release_npcs(sim, proj->owner))
                return TR_TICK_OK;
            x = tr_f32_to_i32(proj->position.x
                              + (float)(proj->width / 2));
            y = tr_f32_to_i32(proj->position.y + (float)proj->height) - 4;
            rc = tr_npc_new(sim, x, y, 614, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                            &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < 200 && slot < TR_TICK_SIM_NPC_CAP) {
                npc = &sim->npcs[slot];
                npc->release_owner = (int16_t)proj->owner;
                style = num35;
                num2 = 1;
                if (proj->owner >= 0 && proj->owner < TR_TICK_SIM_PLAYER_CAP
                    && proj->owner < sim->player_count)
                    num2 = sim->players[proj->owner].direction;
                if (style > 2) {
                    style -= 2;
                    npc->spawned_from_statue = 1;
                    npc->can_be_replaced_by_other_npcs = 1;
                }
                if (style == 1)
                    num2 = 1;
                if (style == 2)
                    num2 = -1;
                npc->direction = num2;
                npc->sprite_direction = num2;
                npc->net_update = 1;
            }
            proj->ai[0] = -3.0f;
            proj->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (proj->velocity.x != last.x)
        proj->velocity.x = (0.0f - last.x) * 0.5f;
    if (proj->velocity.y != last.y)
        proj->velocity.y = (0.0f - last.y) * 0.5f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_049(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 49 has no sim");
    if (!tr_projectile_style49_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 49 type=%d Projectile.cs 21206",
                                (int)proj->type);
    }

    /* Projectile.cs 21207-21284. */
    if (proj->ai[0] == -2.0f) {
        proj->hostile = 1;
        return tr_projectile_kill(sim, proj);
    }
    if (proj->ai[0] == -3.0f)
        return tr_projectile_kill(sim, proj);

    if (proj->sound_delay == 0) {
        proj->sound_delay = 3000;
        /* SoundEngine.PlaySound(SoundID.Item14). skipped under dedServ. */
    }

    if (proj->ai[0] >= 0.0f) {
        if (proj->velocity.x > 0.0f)
            proj->direction = 1;
        else if (proj->velocity.x < 0.0f)
            proj->direction = -1;
        proj->sprite_direction = proj->direction;
        proj->ai[0] += 1.0f;
        proj->rotation += proj->velocity.x * 0.05f
            + (float)proj->direction * 0.05f;
        if (proj->ai[0] >= 18.0f) {
            proj->velocity.y += 0.28f;
            proj->velocity.x *= 0.99f;
        }
        if ((double)proj->velocity.y > 15.9)
            proj->velocity.y = 15.9f;
        if (!(proj->ai[0] > 2.0f))
            return TR_TICK_OK;
        proj->alpha = 0;
        if (proj->ai[0] == 3.0f) {
            /* Projectile.cs 21244-21276. Launch puff (real Dust.NewDust;
             * off-screen the dummy 6000 takes the writes). */
            int k, rc;
            int32_t gs = 600, gt;
            float gx = 0.0f, gy = 0.0f;

            for (k = 0; k < 10; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.1f,
                                                  proj->velocity.y * 0.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (k = 0; k < 5; k++) {
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.2f,
                                                  proj->velocity.y * 0.2f);
                if (rc != TR_TICK_OK)
                    return rc;
                ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                                  proj->velocity.y * 0.3f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            gt = tr_rng_next_range(&sim->main_rand, 61, 64, 21269u);
            rc = tr_npc_gore_new_slot(sim, proj->position.x - 10.0f, proj->position.y - 10.0f,
                                      0.0f, 0.0f, gt, 1.5f, &gs);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_gore_get_vec2(sim, gs, "position", &gx, &gy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "position", gx + proj->velocity.x * 1.25f,
                                          gy + proj->velocity.y * 1.25f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity",
                                          (gx + proj->velocity.x * 0.5f) * 0.02f,
                                          (gy + proj->velocity.y * 0.5f) * 0.02f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->ai[0] == -1.0f) {
        proj->rotation = 0.0f;
        proj->velocity.x *= 0.95f;
        proj->velocity.y += 0.2f;
        return TR_TICK_OK;
    }

    return TR_TICK_OK;
}
