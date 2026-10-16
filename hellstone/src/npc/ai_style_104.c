/* Exact port of the inline aiStyle 104 body (Mysterious Portal).
 * Oracle: NPC.cs 31710-31712. Census ai_styles.json style=104, type 547.
 * The arm is three lines: set active = false. No Main.rand. Unknown types
 * fail closed. FindFrame has no VanillaFindFrame case for 547, so the body
 * is the dedServ netOffset no-op. NPC.cs 50535-50547 and 58685. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"

#include <stddef.h>

static const int32_t k_style104_types[] = {
    547
};

int tr_npc_style104_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style104_types) / sizeof(k_style104_types[0]); i++) {
        if (k_style104_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_npc_ai_style_104(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 104 has no sim");
    if (!tr_npc_style104_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=104 NPC.cs 31710",
                                (int)npc->type);
    /* NPC.cs 31711. */
    npc->active = 0;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style104(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 547 has no VanillaFindFrame case. NPC.cs 58685. */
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
    if (!tr_npc_style104_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-104 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
