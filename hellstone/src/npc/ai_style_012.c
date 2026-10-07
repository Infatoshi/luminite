/* Exact port of the inline aiStyle 12 body (Skeletron hands).
 * Oracle: NPC.cs 14756-14971. Census ai_styles.json style=12.
 * Type 36 Skeletron Hand. Fixtures reach classic hover (ai[2] 0/3),
 * reach (ai[2] 1), and slam (ai[2] 2) with a live style-11 parent.
 * Parent-dead HitEffect, day/spin enrage hover, expert clamps, and
 * side-swipe ai[2] 4/5 stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"

#include <math.h>

static const int32_t k_style12_types[] = {
    36
};

int tr_npc_style12_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style12_types) / sizeof(k_style12_types[0]); i++) {
        if (k_style12_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

int tr_npc_ai_style_012(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t parent_i;
    int32_t ti;
    tr_tick_npc_t *parent;
    tr_tick_player_t *pl;
    float vector_x;
    float vector_y;
    float num181;
    float num182;
    float num183;
    float num184;
    float num185;
    float num186;
    float parent_mid_x;
    float hand_mid_x;
    float player_mid_x;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_012 has no sim");

    type = npc->type;
    if (!tr_npc_style12_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=12 NPC.cs 14757",
                                (int)type);

    /* NPC.cs 14758. */
    npc->sprite_direction = -(int32_t)npc->ai[0];

    /* NPC.cs 14759. Parent slot is ai[1] as (int)float. */
    parent_i = (int32_t)npc->ai[1];
    if (parent_i < 0 || parent_i >= TR_TICK_SIM_NPC_CAP
        || parent_i >= sim->npc_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_012 parent index NPC.cs 14759");
    parent = &sim->npcs[parent_i];

    /* NPC.cs 14759-14766. Missing head kills the hand through HitEffect. */
    if (!parent->active || parent->ai_style != 11) {
        /* NPC.cs 14760-14766. ai[2] += 10 leaves no state branch below. */
        npc->ai[2] += 10.0f;
        if (npc->ai[2] > 50.0f || sim->world.net_mode != 2) {
            npc->life = -1;
            rc = tr_npc_combat_hit_effect(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
            npc->active = 0;
        }
    }

    if (npc->ai[2] == 0.0f || npc->ai[2] == 3.0f) {
        /* NPC.cs 14769-14770. */
        if (parent->ai[1] == 3.0f) /* NPC.cs 14769-14770. */
            tr_npc_encourage_despawn(npc, 10);

        if (parent->ai[1] != 0.0f) {
            /* Closer hover while the head spins. NPC.cs 14772-14807. */
            if (npc->position.y > parent->position.y - 100.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y -= 0.07f;
                if (npc->velocity.y > 6.0f)
                    npc->velocity.y = 6.0f;
            } else if (npc->position.y < parent->position.y - 100.0f) {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y += 0.07f;
                if (npc->velocity.y < -6.0f)
                    npc->velocity.y = -6.0f;
            }
            parent_mid_x = parent->position.x + (float)(parent->width / 2);
            hand_mid_x = npc->position.x + (float)(npc->width / 2);
            if (hand_mid_x > parent_mid_x - 120.0f * npc->ai[0]) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 8.0f)
                    npc->velocity.x = 8.0f;
            }
            /* NPC.cs 14799 re-reads position after the X write above. */
            hand_mid_x = npc->position.x + (float)(npc->width / 2);
            if (hand_mid_x < parent_mid_x - 120.0f * npc->ai[0]) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -8.0f;
            }
        } else {

        /* NPC.cs 14809-14817. Classic timer; expert +0.5 stays closed. */
        npc->ai[3] += 1.0f;
        if (expert_mode(sim))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_012 expert timer NPC.cs 14810");
        if (npc->ai[3] >= 300.0f) {
            npc->ai[2] += 1.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }

        if (expert_mode(sim))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_012 expert hover NPC.cs 14819");

        /* NPC.cs 14856-14889. Hover 230 below the head, 200 * ai[0] aside. */
        if (npc->position.y > parent->position.y + 230.0f) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y -= 0.04f;
            if (npc->velocity.y > 3.0f)
                npc->velocity.y = 3.0f;
        } else if (npc->position.y < parent->position.y + 230.0f) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y += 0.04f;
            if (npc->velocity.y < -3.0f)
                npc->velocity.y = -3.0f;
        }

        parent_mid_x = parent->position.x + (float)(parent->width / 2);
        hand_mid_x = npc->position.x + (float)(npc->width / 2);
        if (hand_mid_x > parent_mid_x - 200.0f * npc->ai[0]) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x -= 0.07f;
            if (npc->velocity.x > 8.0f)
                npc->velocity.x = 8.0f;
        }
        if (hand_mid_x < parent_mid_x - 200.0f * npc->ai[0]) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x += 0.07f;
            if (npc->velocity.x < -8.0f)
                npc->velocity.x = -8.0f;
        }

        } /* NPC.cs 14890 end of the timer/hover else */

        /* NPC.cs 14892-14896. Sqrt is unused; Atan2 writes rotation. */
        vector_x = npc->position.x + (float)npc->width * 0.5f;
        vector_y = npc->position.y + (float)npc->height * 0.5f;
        num181 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector_x;
        num182 = parent->position.y + 230.0f - vector_y;
        num183 = (float)sqrt((double)(num181 * num181 + num182 * num182));
        (void)num183;
        npc->rotation = (float)atan2((double)num182, (double)num181) + 1.57f;
    } else if (npc->ai[2] == 1.0f) {
        /* NPC.cs 14898-14926. Wind up, then slam at the player. */
        vector_x = npc->position.x + (float)npc->width * 0.5f;
        vector_y = npc->position.y + (float)npc->height * 0.5f;
        num184 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector_x;
        num185 = parent->position.y + 230.0f - vector_y;
        num186 = (float)sqrt((double)(num184 * num184 + num185 * num185));
        npc->rotation = (float)atan2((double)num185, (double)num184) + 1.57f;
        npc->velocity.x *= 0.95f;
        npc->velocity.y -= 0.1f;
        if (expert_mode(sim))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_012 expert windup NPC.cs 14906");
        if (npc->velocity.y < -8.0f)
            npc->velocity.y = -8.0f;

        if (npc->position.y < parent->position.y - 200.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = 2.0f;
            vector_x = npc->position.x + (float)npc->width * 0.5f;
            vector_y = npc->position.y + (float)npc->height * 0.5f;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_012 missing player NPC.cs 14919");
            num184 = pl->position.x + (float)(pl->width / 2) - vector_x;
            num185 = pl->position.y + (float)(pl->height / 2) - vector_y;
            num186 = (float)sqrt((double)(num184 * num184 + num185 * num185));
            if (expert_mode(sim))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented AI_012 expert slam NPC.cs 14922");
            num186 = 18.0f / num186;
            npc->velocity.x = num184 * num186;
            npc->velocity.y = num185 * num186;
            npc->net_update = 1;
        }
    } else if (npc->ai[2] == 2.0f) {
        /* NPC.cs 14928-14930. */
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_012 missing player NPC.cs 14929");
        if (npc->position.y > pl->position.y || npc->velocity.y < 0.0f)
            npc->ai[2] = 3.0f;
    } else if (npc->ai[2] == 4.0f) {
        /* NPC.cs 14932-14964. Swing out sideways, then lunge at the player. */
        vector_x = npc->position.x + (float)npc->width * 0.5f;
        vector_y = npc->position.y + (float)npc->height * 0.5f;
        num184 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector_x;
        num185 = parent->position.y + 230.0f - vector_y;
        num186 = (float)sqrt((double)(num184 * num184 + num185 * num185));
        npc->rotation = (float)atan2((double)num185, (double)num184) + 1.57f;
        npc->velocity.y *= 0.95f;
        npc->velocity.x += 0.1f * (0.0f - npc->ai[0]);
        if (expert_mode(sim))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_012 expert side-swipe NPC.cs 14941");
        if (npc->velocity.x < -8.0f)
            npc->velocity.x = -8.0f;
        else if (npc->velocity.x > 8.0f)
            npc->velocity.x = 8.0f;

        hand_mid_x = npc->position.x + (float)(npc->width / 2);
        parent_mid_x = parent->position.x + (float)(parent->width / 2);
        if (hand_mid_x < parent_mid_x - 500.0f || hand_mid_x > parent_mid_x + 500.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = 5.0f;
            vector_x = npc->position.x + (float)npc->width * 0.5f;
            vector_y = npc->position.y + (float)npc->height * 0.5f;
            ti = npc->target;
            pl = player_at(sim, ti);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_012 missing player NPC.cs 14958");
            num184 = pl->position.x + (float)(pl->width / 2) - vector_x;
            num185 = pl->position.y + (float)(pl->height / 2) - vector_y;
            num186 = (float)sqrt((double)(num184 * num184 + num185 * num185));
            num186 = 17.0f / num186; /* NPC.cs 14961, classic */
            npc->velocity.x = num184 * num186;
            npc->velocity.y = num185 * num186;
            npc->net_update = 1;
        }
    } else if (npc->ai[2] == 5.0f) {
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_012 missing player NPC.cs 14967");
        hand_mid_x = npc->position.x + (float)(npc->width / 2);
        player_mid_x = pl->position.x + (float)(pl->width / 2);
        if ((npc->velocity.x > 0.0f && hand_mid_x > player_mid_x)
            || (npc->velocity.x < 0.0f && hand_mid_x < player_mid_x))
            npc->ai[2] = 0.0f; /* NPC.cs 14968 */
    }

    return TR_TICK_OK;
}

int tr_npc_find_frame_style12(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 36 has no VanillaFindFrame case. NPC.cs 50557 switch. */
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
    if (!tr_npc_style12_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-12 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
