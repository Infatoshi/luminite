/* NPC slot lifecycle: GetAvailableNPCSlot, EncourageDespawn, CheckActive.
 * Oracle: NPC.cs 1439-1453, 59120-59351, 65284-65305. */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>

void tr_npc_encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (!npc)
        return;
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

void tr_npc_discourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.DiscourageDespawn. NPC.cs 1447-1453. */
    if (!npc)
        return;
    if (npc->time_left < despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 0;
}

int32_t tr_npc_get_available_slot(tr_tick_sim_t *sim, int32_t type, int32_t start_index)
{
    int from_last;
    int32_t t;
    int32_t num2;
    int32_t i;

    /* NPC.GetAvailableNPCSlot. NPC.cs 65284-65305. Main.maxNPCs is 200. */
    if (!sim)
        return -1;
    from_last = (type >= 0 && tr_npc_sets_spawn_from_last_empty_slot(type)) ? 1 : 0;
    t = TR_TICK_CS_MAX_NPCS;
    num2 = 1;
    if (from_last) {
        int32_t tmp;
        t--;
        tmp = start_index;
        start_index = t;
        t = tmp;
        num2 = -1;
    }
    for (i = start_index; i != t; i += num2) {
        if (i < 0 || i >= TR_TICK_CS_MAX_NPCS || i >= TR_TICK_SIM_NPC_CAP)
            break;
        if (i >= sim->npc_count || !sim->npcs[i].active)
            return i;
    }
    for (i = start_index; i != t; i += num2) {
        if (i < 0 || i >= TR_TICK_CS_MAX_NPCS || i >= TR_TICK_SIM_NPC_CAP)
            break;
        if (i < sim->npc_count && sim->npcs[i].can_be_replaced_by_other_npcs)
            return i;
    }
    return -1;
}

