/* Exact port of the inline aiStyle 20 body (spike ball).
 * Oracle: NPC.cs 16706-16775. Census ai_styles.json style=20 SpikeBall.
 * Type 70 Spike Ball. Unknown types fail closed.
 * First tick (ai[0]==0) faces away from the target, stores the chain base
 * in ai[1]/ai[2], rolls Main.rand.Next(15) into ai[3], and starts the
 * vertical leg. Later ticks trace a diamond: constant-speed vertical,
 * then the corner that sets ai[0]=-1, then the circular accel/reverse.
 * Rotation is assigned only in Main.DrawNPC (Main.cs 19574-19578) and is
 * skipped under dedServ. No dust or sound in the AI body. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

static const int32_t k_style20_types[] = {
    70
};

int tr_npc_style20_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style20_types) / sizeof(k_style20_types[0]); i++) {
        if (k_style20_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_npc_ai_style_020(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num293;
    float num294;
    float num295;
    int32_t lim;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_020 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_020 has no checkpoint");
    if (!tr_npc_style20_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_020 type=%d NPC.cs 16706",
                                (int)npc->type);

    /* NPC.cs 16707-16732. */
    if (npc->ai[0] == 0.0f) {
        if (sim->world.net_mode != 1) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->direction *= -1;
            npc->direction_y *= -1;
            npc->position.y += (float)(npc->height / 2 + 8);
            npc->ai[1] = npc->position.x + (float)(npc->width / 2);
            npc->ai[2] = npc->position.y + (float)(npc->height / 2);
            if (npc->direction == 0)
                npc->direction = 1;
            if (npc->direction_y == 0)
                npc->direction_y = 1;
            npc->ai[3] = 1.0f
                + (float)tr_rng_next_max(&sim->main_rand, 15, 16721u) * 0.1f;
            npc->velocity.y = (float)(npc->direction_y * 6) * npc->ai[3];
            npc->ai[0] += 1.0f;
            npc->net_update = 1;
        } else {
            npc->ai[1] = npc->position.x + (float)(npc->width / 2);
            npc->ai[2] = npc->position.y + (float)(npc->height / 2);
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 16734-16775. */
    num293 = 6.0f * npc->ai[3];
    num294 = 0.2f * npc->ai[3];
    num295 = num293 / num294 / 2.0f;
    lim = tr_f32_to_i32(num295);
    if (npc->ai[0] >= 1.0f && npc->ai[0] < (float)lim) {
        npc->velocity.y = (float)npc->direction_y * num293;
        npc->ai[0] += 1.0f;
        return TR_TICK_OK;
    }
    if (npc->ai[0] >= (float)lim) {
        npc->velocity.y = 0.0f;
        npc->direction_y *= -1;
        npc->velocity.x = num293 * (float)npc->direction;
        npc->ai[0] = -1.0f;
        return TR_TICK_OK;
    }

    if (npc->direction_y > 0) {
        if (npc->velocity.y >= num293) {
            npc->direction_y *= -1;
            npc->velocity.y = num293;
        }
    } else if (npc->direction_y < 0 && npc->velocity.y <= 0.0f - num293) {
        npc->direction_y *= -1;
        npc->velocity.y = 0.0f - num293;
    }

    if (npc->direction > 0) {
        if (npc->velocity.x >= num293) {
            npc->direction *= -1;
            npc->velocity.x = num293;
        }
    } else if (npc->direction < 0 && npc->velocity.x <= 0.0f - num293) {
        npc->direction *= -1;
        npc->velocity.x = 0.0f - num293;
    }

    npc->velocity.x += num294 * (float)npc->direction;
    npc->velocity.y += num294 * (float)npc->direction_y;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style20(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 70 has no VanillaFindFrame case. NPC.cs 58637-58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style20_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-20 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
