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

#include "terraria/numeric.h"
#include "terraria/npc/npc.h"
#include "terraria/projectile/projectile.h"

#include <math.h>

int tr_projectile_style49_supported_type(int32_t type)
{
    return type == 281;
}

static int can_release_npcs(tr_tick_sim_t *sim, int32_t who)
{
    /* NPC.CanReleaseNPCs. NPC.cs 61111-61137. */
    float num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t i;

    num = 0.7f;
    if (sim->world.net_mode != 1)
        num += 0.05f;
    num2 = 0;
    num3 = 0;
    for (i = 0; i < 200 && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (i < sim->npc_count && sim->npcs[i].active) {
            num3++;
            if (sim->npcs[i].release_owner == (int16_t)who)
                num2++;
        }
    }
    num4 = 0;
    for (i = 0; i < 255 && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        if (i < sim->player_count && sim->players[i].active)
            num4++;
    }
    if (num4 == 0)
        return 0;
    num5 = (int32_t)(200.0f * num / (float)num4);
    if ((float)num3 < 200.0f * num && num2 < num5)
        return 1;
    return 0;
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
            if (!can_release_npcs(sim, proj->owner))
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
            /* Projectile.cs 21244-21276. Launch puff: 10+10 Dust.NewDust
             * and one Gore.NewGore. Unreached by this lane's fixtures. */
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 49 ai[0]==3 dust/gore Projectile.cs 21244");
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
