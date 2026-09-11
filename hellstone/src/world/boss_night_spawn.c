/* Exact port of Main.UpdateTime_StartNight spawnEye / spawnHardBoss rolls
 * and the UpdateTime night arm that spawns the rolled boss on a player.
 * Main.cs:56438-56494 (consume) and 56584-56666 (rolls).
 * Chat / NetMessage / AchievementsHelper are culled under dedServ netMode 0:
 * NewText is chat plus PlaySound, and PlaySound returns before RNG.
 * Player.statDefense is an empty DefenseStat layout and restores at 0. */

#include "terraria/world/boss_night_spawn.h"

#include "terraria/npc/npc.h"
#include "terraria/tables/npc_sets.h"

#include <stdint.h>

enum {
    TR_NPC_EYE = 4,
    TR_NPC_DESTROYER = 134,
    TR_NPC_RETINAZER = 125,
    TR_NPC_SPAZMATISM = 126,
    TR_NPC_PRIME = 127,
    TR_NPC_DEERCLOPS = 668
};

static int player_stat_defense(const tr_tick_player_t *p)
{
    /* DefenseStat is schema-unbound (empty object layout). Restore leaves 0. */
    (void)p;
    return 0;
}

static int player_zone_snow(const tr_tick_player_t *p)
{
    /* Player.ZoneSnow is zone1[5]. Player.cs:2392. */
    return (p->zone1.value & (uint8_t)(1u << 5)) ? 1 : 0;
}

static int any_active_boss(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n = sim->npc_count;

    if (n > TR_TICK_CS_MAX_NPCS)
        n = TR_TICK_CS_MAX_NPCS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].boss)
            return 1;
    }
    return 0;
}

static int town_npc_count(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n = sim->npc_count;
    int c = 0;

    if (n > TR_TICK_CS_MAX_NPCS)
        n = TR_TICK_CS_MAX_NPCS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].town_npc)
            c++;
    }
    return c;
}

static int npc_any_danger(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyDanger NPC.cs:64704. quickBossNPCCheck false. */
    if (sim->world.npc_moon_lord_countdown > 0)
        return 1;
    if (sim->world.invasion_type > 0)
        return 1;
    if (sim->world.snow_moon || sim->world.pumpkin_moon
        || sim->world.dd2_event_ongoing)
        return 1;
    n = sim->npc_count;
    if (n > TR_TICK_CS_MAX_NPCS)
        n = TR_TICK_CS_MAX_NPCS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        int32_t type;

        if (!sim->npcs[i].active)
            continue;
        if (sim->npcs[i].boss)
            return 1;
        type = sim->npcs[i].type;
        if (type >= 0 && tr_npc_sets_danger_that_prevents_other_dangers(type))
            return 1;
    }
    return 0;
}

static int player_on_surface(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    return ((double)p->position.y < sim->world.world_surface * 16.0) ? 1 : 0;
}

/* Main.UpdateTime_StartNight spawnEye and spawnHardBoss. Main.cs:56585-56666. */
int tr_tick_boss_night_start_night_rolls(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    int flag;

    if (!sim->world.npc_downed_boss1 && sim->world.net_mode != 1) {
        flag = 0;
        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP)
            n = TR_TICK_SIM_PLAYER_CAP;
        if (n > TR_TICK_CS_MAX_PLAYERS)
            n = TR_TICK_CS_MAX_PLAYERS;
        for (i = 0; i < n; i++) {
            const tr_tick_player_t *p = &sim->players[i];

            /* ConsumedLifeCrystals >= 5 && statDefense > 10. Main.cs:56591.
             * Vanilla comments cite statLifeMax >= 200. */
            if (!p->active)
                continue;
            if (p->consumed_life_crystals >= 5
                && player_stat_defense(p) > 10) {
                flag = 1;
                break;
            }
        }
        if (flag && tr_rng_next_max(&sim->main_rand, 3, 56597u) == 0) {
            if (town_npc_count(sim) >= 4) {
                sim->world.world_gen_spawn_eye = 1;
                /* netMode 0 NewText Lang.misc[9] culled. Main.cs:56607. */
            }
        }
    }

    if (sim->world.net_mode != 1 && !sim->world.pumpkin_moon
        && !sim->world.dd2_event_ongoing && !sim->world.snow_moon
        && sim->world.world_gen_altar_count > 0 && sim->world.hard_mode
        && !sim->world.world_gen_spawn_eye
        && tr_rng_next_max(&sim->main_rand, 10, 56614u) == 0) {
        if (!any_active_boss(sim)
            && (!sim->world.npc_downed_mech_boss1
                || !sim->world.npc_downed_mech_boss2
                || !sim->world.npc_downed_mech_boss3)) {
            if (sim->world.remix_world && sim->world.get_good_world) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented UpdateTime_StartNight remix getGoodWorld spawnHardBoss Main.cs:56622");
            }
            for (i = 0; i < 1000; i++) {
                int32_t num2 = tr_rng_next_max(&sim->main_rand, 3, 56633u) + 1;

                if (num2 == 1 && !sim->world.npc_downed_mech_boss1) {
                    sim->world.world_gen_spawn_hard_boss = num2;
                    /* NewText Lang.misc[28] culled. Main.cs:56637. */
                    break;
                }
                if (num2 == 2 && !sim->world.npc_downed_mech_boss2) {
                    sim->world.world_gen_spawn_hard_boss = num2;
                    /* NewText Lang.misc[29] culled. Main.cs:56646. */
                    break;
                }
                if (num2 == 3 && !sim->world.npc_downed_mech_boss3) {
                    sim->world.world_gen_spawn_hard_boss = num2;
                    /* NewText Lang.misc[30] culled. Main.cs:56656. */
                    break;
                }
            }
        }
    }
    return TR_TICK_OK;
}

/* Main.UpdateTime night spawnEye / spawnHardBoss consume and Deerclops.
 * Main.cs:56438-56494. */
int tr_tick_boss_night_event_spawns(tr_tick_sim_t *sim, double num4, double time)
{
    int32_t i;
    int32_t n;
    int rc;

    if (sim->world.world_gen_spawn_eye && sim->world.net_mode != 1
        && time > 4860.0) {
        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP)
            n = TR_TICK_SIM_PLAYER_CAP;
        if (n > TR_TICK_CS_MAX_PLAYERS)
            n = TR_TICK_CS_MAX_PLAYERS;
        for (i = 0; i < n; i++) {
            const tr_tick_player_t *p = &sim->players[i];

            if (!p->active || p->dead)
                continue;
            if (!player_on_surface(sim, p) && !sim->world.remix_world)
                continue;
            rc = tr_npc_spawn_on_player(sim, i, TR_NPC_EYE);
            if (rc != TR_TICK_OK)
                return rc;
            sim->world.world_gen_spawn_eye = 0;
            break;
        }
    }

    if (sim->world.world_gen_spawn_hard_boss > 0 && sim->world.net_mode != 1
        && time > 4860.0) {
        if (!any_active_boss(sim)) {
            n = sim->player_count;
            if (n > TR_TICK_SIM_PLAYER_CAP)
                n = TR_TICK_SIM_PLAYER_CAP;
            if (n > TR_TICK_CS_MAX_PLAYERS)
                n = TR_TICK_CS_MAX_PLAYERS;
            for (i = 0; i < n; i++) {
                const tr_tick_player_t *p = &sim->players[i];

                if (!p->active || p->dead)
                    continue;
                if (!player_on_surface(sim, p) && !sim->world.remix_world)
                    continue;
                if (sim->world.remix_world && sim->world.get_good_world) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented night SpawnMechQueen Main.cs:56460");
                }
                if (sim->world.world_gen_spawn_hard_boss == 1) {
                    rc = tr_npc_spawn_on_player(sim, i, TR_NPC_DESTROYER);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else if (sim->world.world_gen_spawn_hard_boss == 2) {
                    rc = tr_npc_spawn_on_player(sim, i, TR_NPC_RETINAZER);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_spawn_on_player(sim, i, TR_NPC_SPAZMATISM);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else if (sim->world.world_gen_spawn_hard_boss == 3) {
                    rc = tr_npc_spawn_on_player(sim, i, TR_NPC_PRIME);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                break;
            }
        }
        sim->world.world_gen_spawn_hard_boss = 0;
    }

    if (sim->world.net_mode != 1) {
        double num9 = 16200.0;
        int num10 = (num4 < num9 && time >= num9) ? 1 : 0;
        int flag3 = sim->world.raining ? 1 : 0;

        if (num10 && flag3
            && (!sim->world.npc_downed_deerclops
                || tr_rng_next_max(&sim->main_rand, 4, 56485u) == 0)) {
            n = sim->player_count;
            if (n > TR_TICK_SIM_PLAYER_CAP)
                n = TR_TICK_SIM_PLAYER_CAP;
            if (n > TR_TICK_CS_MAX_PLAYERS)
                n = TR_TICK_CS_MAX_PLAYERS;
            for (i = 0; i < n; i++) {
                const tr_tick_player_t *p = &sim->players[i];
                int def;

                if (!p->active || p->dead)
                    continue;
                if ((double)p->position.y >= sim->world.world_surface * 16.0)
                    continue;
                if (!player_zone_snow(p))
                    continue;
                if (p->town_npcs > 0.f)
                    continue;
                def = player_stat_defense(p);
                if (!(p->stat_life_max2 >= 200 || def >= 9))
                    continue;
                if (npc_any_danger(sim))
                    continue;
                rc = tr_npc_spawn_on_player(sim, i, TR_NPC_DEERCLOPS);
                if (rc != TR_TICK_OK)
                    return rc;
                break;
            }
        }
    }
    return TR_TICK_OK;
}
