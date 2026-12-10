/* Exact port of the Moon Lord countdown in Main.UpdateTime and the
 * WorldGen.UpdateLunarApocalypse / StartImpendingDoom arm that arms it.
 * Oracle: Main.cs 56387-56390, NPC.SpawnOnPlayer case 398 NPC.cs 65028-65037,
 * WorldGen.cs 64987-65055. Spawn goes through NPC.SpawnOnPlayer type 398,
 * which NewNPC-s the core (aiStyle 77). Announcements are presentation. */

#include "terraria/npc/moon_lord_countdown.h"

#include "terraria/npc/npc.h"

#include <stdint.h>

static int32_t find_closest(const tr_tick_sim_t *sim, float pos_x, float pos_y,
                            int32_t width, int32_t height)
{
    /* Player.FindClosest Player.cs 3342-3363. */
    int32_t result = 0;
    int32_t i;
    int32_t n;
    float best = -1.0f;
    float cx = pos_x + (float)(width / 2);
    float cy = pos_y + (float)(height / 2);

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        float dy;

        if (!p->active || p->dead)
            continue;
        d = p->position.x + (float)(p->width / 2) - cx;
        if (d < 0.0f)
            d = -d;
        dy = p->position.y + (float)(p->height / 2) - cy;
        if (dy < 0.0f)
            dy = -dy;
        d += dy;
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

static int get_rid_of_cultists(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;

    /* WorldGen.GetRidOfCultists WorldGen.cs 65046-65054. */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        int32_t type;

        if (!sim->npcs[i].active)
            continue;
        type = sim->npcs[i].type;
        if (type == 437 || type == 438 || type == 379)
            sim->npcs[i].active = 0;
    }
    return TR_TICK_OK;
}

static int start_impending_doom(tr_tick_sim_t *sim, int32_t countdown_time)
{
    int rc;

    /* WorldGen.StartImpendingDoom WorldGen.cs 65035-65044.
     * NetMessage.SendData and BroadcastText are presentation. */
    sim->world.npc_lunar_apocalypse_is_up = 0;
    sim->world.npc_max_moon_lord_countdown = countdown_time;
    sim->world.npc_moon_lord_countdown = countdown_time;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    rc = get_rid_of_cultists(sim);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_world_start_impending_doom(tr_tick_sim_t *sim, int32_t countdown_time)
{
    return start_impending_doom(sim, countdown_time);
}

int tr_world_update_lunar_apocalypse(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    int flag = 0;
    int flag2 = 0;
    int flag3 = 0;
    int flag4 = 0;
    int flag5 = 0;

    /* WorldGen.UpdateLunarApocalypse WorldGen.cs 64987-65033. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!sim->world.npc_lunar_apocalypse_is_up)
        return TR_TICK_OK;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        if (!sim->npcs[i].active)
            continue;
        switch (sim->npcs[i].type) {
        case 398:
            flag = 1;
            break;
        case 517:
            flag2 = 1;
            break;
        case 422:
            flag3 = 1;
            break;
        case 507:
            flag4 = 1;
            break;
        case 493:
            flag5 = 1;
            break;
        default:
            break;
        }
    }
    if (!flag2)
        sim->world.npc_tower_active_solar = 0;
    if (!flag3)
        sim->world.npc_tower_active_vortex = 0;
    if (!flag4)
        sim->world.npc_tower_active_nebula = 0;
    if (!flag5)
        sim->world.npc_tower_active_stardust = 0;
    if (!sim->world.npc_tower_active_solar && !sim->world.npc_tower_active_vortex
        && !sim->world.npc_tower_active_nebula && !sim->world.npc_tower_active_stardust
        && !flag)
        return start_impending_doom(sim, 3600);
    return TR_TICK_OK;
}

int tr_npc_moon_lord_countdown(tr_tick_sim_t *sim)
{
    int32_t plr;
    float pos_x;
    float pos_y;

    /* Main.UpdateTime Main.cs 56387-56390. Shake filter is !dedServ. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.npc_moon_lord_countdown <= 0)
        return TR_TICK_OK;
    sim->world.npc_moon_lord_countdown--;
    if (sim->world.npc_moon_lord_countdown > 0)
        return TR_TICK_OK;
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    pos_x = (float)(sim->world.max_tiles_x / 2) * 16.f;
    pos_y = ((float)sim->world.world_surface / 2.f) * 16.f;
    plr = find_closest(sim, pos_x, pos_y, 0, 0);
    return tr_npc_spawn_on_player(sim, plr, 398);
}
