/* Exact port of the inline aiStyle 55 body (Creeper).
 * Oracle: NPC.cs 23377-23454. Census type 267.
 * No Brain of Cthulhu (crimsonBoss < 0) deactivates. Orbit and dash stay
 * implemented so a later Brain fixture is exact; unknown types fail closed.
 * FindFrame has no type 267 case. NPC.cs 50535-50547 and 58637-58685. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style55_types[] = {
    267
};

int tr_npc_style55_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style55_types) / sizeof(k_style55_types[0]); i++) {
        if (k_style55_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. GameModeData is unbound. */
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

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    return &sim->npcs[i];
}

/* Entity.Center. Entity.cs 75-78. */
static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

int tr_npc_ai_style_055(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_npc_t *brain;
    tr_tick_player_t *pl;
    float vector106_x;
    float vector106_y;
    float num866;
    float num867;
    float num868;
    float vector107_x;
    float vector107_y;
    float val;
    float vx;
    float vy;
    float factor;
    float vector108_x;
    float vector108_y;
    float num869;
    float num870;
    float num871;
    int dash;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_055 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_055 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style55_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=55 NPC.cs 23377",
                                (int)type);

    /* NPC.cs 23379-23383. */
    if (sim->world.npc_crimson_boss < 0) {
        npc->active = 0;
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    brain = npc_at(sim, sim->world.npc_crimson_boss);
    if (!brain)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_055 crimsonBoss NPC.cs 23388");

    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 23385-23418. */
        npc->ai[1] = 0.0f;
        vector106_x = entity_center_x(npc->position.x, npc->width);
        vector106_y = entity_center_y(npc->position.y, npc->height);
        num866 = entity_center_x(brain->position.x, brain->width) - vector106_x;
        num867 = entity_center_y(brain->position.y, brain->height) - vector106_y;
        num868 = (float)sqrt((double)(num866 * num866 + num867 * num867));
        if (num868 > 90.0f) {
            num868 = 8.0f / num868;
            num866 *= num868;
            num867 *= num868;
            npc->velocity.x = (npc->velocity.x * 15.0f + num866) / 16.0f;
            npc->velocity.y = (npc->velocity.y * 15.0f + num867) / 16.0f;
            return TR_TICK_OK;
        }

        if (fabsf(npc->velocity.x) + fabsf(npc->velocity.y) < 8.0f) {
            npc->velocity.y *= 1.05f;
            npc->velocity.x *= 1.05f;
        }

        dash = 0;
        if (sim->world.net_mode != 1) {
            /* NPC.cs 23405. expertMode short-circuits Next(100). */
            if (expert_mode(sim)
                && tr_rng_next_max(&sim->main_rand, 100, 23405u) == 0)
                dash = 1;
            if (!dash && tr_rng_next_max(&sim->main_rand, 200, 23405u) == 0)
                dash = 1;
        }
        if (dash) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                pl = player_at(sim, 0);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_055 missing player NPC.cs 23408");
            vector106_x = entity_center_x(npc->position.x, npc->width);
            vector106_y = entity_center_y(npc->position.y, npc->height);
            num866 = entity_center_x(pl->position.x, pl->width) - vector106_x;
            num867 = entity_center_y(pl->position.y, pl->height) - vector106_y;
            num868 = (float)sqrt((double)(num866 * num866 + num867 * num867));
            num868 = 8.0f / num868;
            npc->velocity.x = num866 * num868;
            npc->velocity.y = num867 * num868;
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    /* NPC.cs 23421-23432. */
    if (expert_mode(sim)) {
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_055 missing player NPC.cs 23422");
        vector107_x = entity_center_x(pl->position.x, pl->width)
            - entity_center_x(npc->position.x, npc->width);
        vector107_y = entity_center_y(pl->position.y, pl->height)
            - entity_center_y(npc->position.y, npc->height);
        /* FNA Vector2.Normalize. Vector2.cs 198-203. */
        val = 1.0f / (float)sqrt((double)((vector107_x * vector107_x)
                                          + (vector107_y * vector107_y)));
        vector107_x *= val;
        vector107_y *= val;
        if (sim->world.get_good_world) {
            vector107_x *= 12.0f;
            vector107_y *= 12.0f;
            vx = npc->velocity.x * 49.0f + vector107_x;
            vy = npc->velocity.y * 49.0f + vector107_y;
            factor = 1.0f / 50.0f;
            npc->velocity.x = vx * factor;
            npc->velocity.y = vy * factor;
        } else {
            vector107_x *= 9.0f;
            vector107_y *= 9.0f;
            vx = npc->velocity.x * 99.0f + vector107_x;
            vy = npc->velocity.y * 99.0f + vector107_y;
            factor = 1.0f / 100.0f;
            npc->velocity.x = vx * factor;
            npc->velocity.y = vy * factor;
        }
    }

    /* NPC.cs 23434-23453. */
    vector108_x = entity_center_x(npc->position.x, npc->width);
    vector108_y = entity_center_y(npc->position.y, npc->height);
    num869 = entity_center_x(brain->position.x, brain->width) - vector108_x;
    num870 = entity_center_y(brain->position.y, brain->height) - vector108_y;
    num871 = (float)sqrt((double)(num869 * num869 + num870 * num870));
    if (num871 > 700.0f) {
        npc->ai[0] = 0.0f;
    } else {
        if (!npc->just_hit)
            return TR_TICK_OK;
        if (npc->knock_back_resist == 0.0f) {
            npc->ai[1] += 1.0f;
            if (npc->ai[1] > 5.0f)
                npc->ai[0] = 0.0f;
        } else {
            npc->ai[0] = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style55(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 267 has no VanillaFindFrame case. NPC.cs 58637-58685. */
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
    if (!tr_npc_style55_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-55 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
