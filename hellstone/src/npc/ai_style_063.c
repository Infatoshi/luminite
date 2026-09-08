/* Exact port of the inline aiStyle 63 body (Flocko).
 * Oracle: NPC.cs 24508-24551. Census ai_styles.json style=63 type 352.
 * FindFrame: VanillaFindFrame case 352. NPC.cs 55030-55038.
 * No Main.rand draws in the AI body. Dust/light stay culled under dedServ. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"

#include <math.h>

static const int32_t k_style63_types[] = {
    352
};

int tr_npc_style63_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style63_types) / sizeof(k_style63_types[0]); i++) {
        if (k_style63_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

int tr_npc_ai_style_063(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    float num1003;
    float vector133_x;
    float vector133_y;
    float num1004;
    float num1005;
    float num1006;
    float num1007;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_063 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_063 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style63_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=63 NPC.cs 24508",
                                (int)type);

    /* NPC.cs 24510. TargetClosest() faceTarget defaults true. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_063 missing player NPC.cs 24513");

    /* NPC.cs 24511-24518. */
    num1003 = 11.0f;
    vector133_x = npc->position.x + (float)(npc->width / 2)
        + (float)(npc->direction * 20);
    vector133_y = npc->position.y + (float)(npc->height / 2) + 6.0f;
    num1004 = pl->position.x + (float)pl->width * 0.5f - vector133_x;
    num1005 = pl->position.y + (float)(pl->height / 2) - vector133_y;
    num1006 = (float)sqrt((double)(num1004 * num1004 + num1005 * num1005));
    num1007 = num1003 / num1006;
    num1004 *= num1007;
    num1005 *= num1007;
    if (sim->world.day_time) {
        num1004 = 0.0f - num1004;
        num1005 = 0.0f - num1005;
    }

    /* NPC.cs 24524-24536. */
    npc->ai[0] -= 1.0f;
    if (num1006 < 200.0f || npc->ai[0] > 0.0f) {
        if (num1006 < 200.0f)
            npc->ai[0] = 20.0f;

        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;

        npc->rotation += (float)npc->direction * 0.3f;
        return TR_TICK_OK;
    }

    /* NPC.cs 24538-24550. 50/51 then tighter 10/11 and 7/8 clamps. */
    npc->velocity.x = (npc->velocity.x * 50.0f + num1004) / 51.0f;
    npc->velocity.y = (npc->velocity.y * 50.0f + num1005) / 51.0f;
    if (num1006 < 350.0f) {
        npc->velocity.x = (npc->velocity.x * 10.0f + num1004) / 11.0f;
        npc->velocity.y = (npc->velocity.y * 10.0f + num1005) / 11.0f;
    }

    if (num1006 < 300.0f) {
        npc->velocity.x = (npc->velocity.x * 7.0f + num1004) / 8.0f;
        npc->velocity.y = (npc->velocity.y * 7.0f + num1005) / 8.0f;
    }

    npc->rotation = npc->velocity.x * 0.15f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style63(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame Flocko. NPC.cs 55030-55038. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style63_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-63 type NPC.cs 55030");
    }

    npc->frame_counter += 1.0;
    if (npc->frame_counter > 3.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y > num * 5)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
