/* Exact port of Main.StartInvasion and the StartDay / size-zero invasion
 * arms this lane owns. Main.cs:55962-56005, 56775-56786, 55875-55886.
 * Chat NewText, SoundEngine.PlaySound, AchievementsHelper, and
 * NetMessage.SendData are presentation: netMode 0 + dedServ. */

#include "terraria/world/invasion_start.h"

#include <stdint.h>

/* Main.StartInvasion Main.cs:55962. InvasionWarning / NewText / NetMessage
 * are not in this method. type 4 (Martian) is the same function; StartDay
 * never passes 4 (NPC.cs:27880 does). DD2 uses DD2Event.StartInvasion. */
int tr_tick_start_invasion(tr_tick_sim_t *sim, int32_t type)
{
    int32_t num = 0;
    int32_t i;
    int32_t n;

    if (!sim)
        return TR_TICK_ERR_ARG;
    /* Main.cs:55964. A finished invasion (size 0) is cleared so a new one
     * can start in this call. A live invasion (type != 0) is a no-op. */
    if (sim->world.invasion_type != 0 && sim->world.invasion_size == 0)
        sim->world.invasion_type = 0;
    if (sim->world.invasion_type != 0)
        return TR_TICK_OK;

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    if (n > TR_TICK_CS_MAX_PLAYERS) n = TR_TICK_CS_MAX_PLAYERS;
    for (i = 0; i < n; i++) {
        /* Main.cs:55975 ConsumedLifeCrystals >= 5 (was statLifeMax >= 200). */
        if (sim->players[i].active && sim->players[i].consumed_life_crystals >= 5)
            num++;
    }

    if (num > 0) {
        sim->world.invasion_type = type;
        sim->world.invasion_size = 80 + 40 * num;
        if (type == 3)
            sim->world.invasion_size += 40 + 20 * num;
        if (type == 4)
            sim->world.invasion_size = 160 + 40 * num;
        sim->world.invasion_size_start = sim->world.invasion_size;
        sim->world.invasion_progress = 0;
        sim->world.invasion_progress_icon = type + 3;
        sim->world.invasion_progress_wave = 0;
        sim->world.invasion_progress_max = sim->world.invasion_size_start;
        sim->world.invasion_warn = 0;
        if (type == 4) {
            sim->world.invasion_x = (double)sim->world.spawn_tile_x - 1.0;
            sim->world.invasion_warn = 2;
        } else if (tr_rng_next_max(&sim->main_rand, 2, 55998u) == 0) {
            sim->world.invasion_x = 0.0;
        } else {
            sim->world.invasion_x = (double)sim->world.max_tiles_x;
        }
    }
    return TR_TICK_OK;
}

/* Main.UpdateTime_StartDay invasion rolls Main.cs:56775-56786.
 * Caller already took the eclipse miss, skipped snow/pumpkin/DD2.Ongoing,
 * and is netMode != 1 with stopEvents false. */
int tr_tick_update_time_start_day_invasions(tr_tick_sim_t *sim)
{
    int rc;
    int hit;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.world_gen_shadow_orb_smashed) {
        if (!sim->world.npc_downed_goblins) {
            if (tr_rng_next_max(&sim->main_rand, 3, 56777u) == 0) {
                rc = tr_tick_start_invasion(sim, 1);
                if (rc != TR_TICK_OK) return rc;
            }
        } else if ((sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 60, 56780u) == 0)
                   || (!sim->world.hard_mode && tr_rng_next_max(&sim->main_rand, 30, 56780u) == 0)) {
            rc = tr_tick_start_invasion(sim, 1);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    if (sim->world.invasion_type == 0 && sim->world.hard_mode
        && sim->world.world_gen_altar_count > 0) {
        if (sim->world.npc_downed_pirates)
            hit = tr_rng_next_max(&sim->main_rand, 60, 56785u) == 0;
        else
            hit = tr_rng_next_max(&sim->main_rand, 30, 56785u) == 0;
        if (hit) {
            rc = tr_tick_start_invasion(sim, 3);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    return TR_TICK_OK;
}

/* NPC.SetEventFlagCleared for UpdateInvasion size-zero types 2/3/4.
 * Main.cs:55875-55886, NPC.cs:60087. gameEventId 1/2/3 take the default
 * lantern arm NPC.cs:60098. InvasionWarning is NewText + PlaySound. */
int tr_tick_invasion_apply_size_zero_flag(tr_tick_sim_t *sim)
{
    int32_t type;

    if (!sim)
        return TR_TICK_ERR_ARG;
    type = sim->world.invasion_type;
    if (type == 2) {
        if (!sim->world.npc_downed_frost)
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        sim->world.npc_downed_frost = 1;
        return TR_TICK_OK;
    }
    if (type == 3) {
        if (!sim->world.npc_downed_pirates)
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        sim->world.npc_downed_pirates = 1;
        return TR_TICK_OK;
    }
    if (type == 4) {
        if (!sim->world.npc_downed_martians)
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        sim->world.npc_downed_martians = 1;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED invasion end type=%d Main.cs:55875",
                            (int)type);
}
