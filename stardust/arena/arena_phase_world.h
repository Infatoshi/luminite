/* arena_phase_world.h: player, spawn, time, world and invasion phases of
 * the arena tick (tick_in_world.c order), ported from the hellstone C on
 * the paths the arena scenario executes. Unported branches call
 * TG_UNPORTED(sim, site) and return its code, like UNIMPLEMENTED.
 * Owner: spawn/time lane.
 *
 *   player        arena_world_player.h  (Player.Update, UpdateBiomes)
 *   after_player  arena_world_player.h  (tick_in_world.c 196-288)
 *   spawn         arena_world_spawn.h   (NPC.SpawnNPC, NewNPC, SetDefaults)
 *   before_npcs   here                  (tick_in_world.c 341-366)
 *   time          here                  (src/tick/phase_time.c)
 *   world         here                  (src/world/update_world.c)
 *   invasion      here                  (src/world/update_world.c)
 *
 * The arena world is read-only and tile updates are frozen
 * (sim->tile_updates_frozen = 1 on the CPU side), so
 * desiredWorldTilesUpdateRate is 0 and every tile-update path is skipped.
 * Liquid.UpdateLiquid (world phase) cannot run on a shared read-only world;
 * see tg_phase_world. */
#ifndef TG_ARENA_PHASE_WORLD_H
#define TG_ARENA_PHASE_WORLD_H

#include "arena_dev.h"
#include "arena_world_player.h"
#include "arena_world_spawn.h"

/* tr_tick_phase_run(sim, "player"): Player.Update for the local player. */
TG_HD static TG_FN int tg_phase_player(tg_sim_t *sim) { return tg_world_phase_player(sim); }

/* tick_in_world.c between the player phase and spawn_npc (tile target,
 * immunity, game_update_count). */
TG_HD static TG_FN int tg_phase_after_player(tg_sim_t *sim) { return tg_world_phase_after_player(sim); }

/* tr_tick_phase_run(sim, "spawn_npc"): NPC.SpawnNPC. */
/* The lifted spawn_npc.c (gen_device.py) is included later; its root is
 * declared here in the lift's namespace. */
namespace tgl_spawn_npc {
TG_HD TG_LIFT_PUB int tr_tick_phase_spawn_npc(tg_sim_t *sim, int32_t slot);
}
TG_HD static TG_FN int tg_phase_spawn(tg_sim_t *sim) { return tgl_spawn_npc::tr_tick_phase_spawn_npc(sim, 0); }

/* tick_in_world.c between spawn_npc and the NPC slots (nearby counts,
 * boss indexes, found-active NPC flags, offset delay). */
TG_HD static TG_FN int tg_phase_before_npcs(tg_sim_t *sim)
{
    int32_t i;
    for (i = 0; i < sim->player_count; i++) {
        sim->players[i].nearby_active_npcs = 0.0f;
        sim->players[i].town_npcs = 0.0f;
    }
    /* Main.CheckBossIndexes Main.cs:15530: the arena keeps wofNPCIndex
     * (read by SpawnNPC); the other boss indexes stay -1 with no boss. */
    {
        int32_t wi = sim->world.wof_npc_index;
        if (!(wi >= 0 && wi < sim->npc_count && sim->npcs[wi].active && sim->npcs[wi].type == 113))
            sim->world.wof_npc_index = -1;
    }
    sim->world.npc_tax_collector = 0;
    /* NPC.ClearFoundActiveNPCs / UpdateFoundActiveNPCs NPC.cs:1333
     * (tick_in_world.c update_found_active_npcs). Slots past the cap are
     * inactive, so the slim loop covers the same set. */
    memset(&sim->world.npc_npcs_found_for_check_active, 0,
           sizeof(sim->world.npc_npcs_found_for_check_active));
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *n = &sim->npcs[i];
        if (n->active && n->type >= 0 && n->type < 688)
            sim->world.npc_npcs_found_for_check_active[n->type] = 1;
    }
    if (sim->world.npc_off_set_delay_time > 0)
        sim->world.npc_off_set_delay_time--;
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 15309); /* remixWorld empressRageMode */
    return TG_OK;
}

/* ---- time phase (src/tick/phase_time.c, Main.UpdateTime Main.cs
 * 56272-56512) ---- */

TG_HD static inline int tg_lanterns_up(const tg_sim_t *sim)
{
    return (sim->world.lantern_night_genuine_lanterns || sim->world.lantern_night_manual_lanterns) ? 1 : 0;
}

TG_HD static TG_FN int tg_any_npcs_type(const tg_sim_t *sim, int32_t type)
{
    int32_t i;
    for (i = 0; i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    return 0;
}

TG_HD static TG_FN int tg_any_danger(const tg_sim_t *sim)
{
    int32_t i;
    if (sim->world.npc_moon_lord_countdown > 0 || sim->world.invasion_type > 0
        || sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    for (i = 0; i < sim->npc_count; i++)
        if (sim->npcs[i].active && sim->npcs[i].boss)
            return 1;
    return 0;
}

TG_HD static TG_FN int tg_busy_invasion(const tg_sim_t *sim)
{
    if (sim->world.slime_rain_time == 0.0 && !sim->world.blood_moon && !sim->world.eclipse
        && !sim->world.snow_moon && !sim->world.pumpkin_moon && sim->world.invasion_type == 0)
        return sim->world.dd2_event_ongoing ? 1 : 0;
    return 1;
}

TG_HD static TG_FN int tg_town_npc_count(const tg_sim_t *sim, int skip_37_453)
{
    int32_t i;
    int c = 0;
    for (i = 0; i < sim->npc_count; i++) {
        int32_t type;
        if (!sim->npcs[i].active || !sim->npcs[i].town_npc)
            continue;
        type = sim->npcs[i].type;
        if (skip_37_453 && (type == 37 || type == 453))
            continue;
        c++;
    }
    return c;
}

TG_HD static TG_FN int tg_lanterns_can_start(const tg_sim_t *sim)
{
    int32_t i;
    if (sim->world.blood_moon || sim->world.pumpkin_moon || sim->world.snow_moon)
        return 0;
    if (sim->world.invasion_type != 0 || sim->world.npc_moon_lord_countdown != 0)
        return 0;
    for (i = 0; i < sim->npc_count; i++) {
        if (!sim->npcs[i].active)
            continue;
        if (sim->npcs[i].boss)
            return 0;
        if (sim->npcs[i].type >= 13 && sim->npcs[i].type <= 15)
            return 0;
    }
    return 1;
}

/* Main.StopRain Main.cs:56153. */
TG_HD static TG_FN void tg_stop_rain(tg_sim_t *sim)
{
    sim->world.rain_time = 0.0;
    sim->world.raining = 0;
    sim->world.max_raining = 0.f;
}

/* Main.ChangeRain Main.cs:56205 (phase_time.c change_rain): cloudBGActive
 * is the client frame's (sim->client, 0 on a dedicated server). */
TG_HD static TG_FN void tg_change_rain(tg_sim_t *sim)
{
    float num;
    if (sim->client.cloud_bg_active >= 1.f || (double)sim->world.num_clouds > 150.0) {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 40, 91, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 20, 91, 56207u) * 0.01f;
    } else if ((double)sim->world.num_clouds > 100.0) {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 20, 61, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 10, 71, 56207u) * 0.01f;
    } else {
        if (tr_rng_next_max(&sim->main_rand, 3, 56207u) != 0)
            num = (float)tr_rng_next_range(&sim->main_rand, 5, 31, 56207u) * 0.01f;
        else
            num = (float)tr_rng_next_range(&sim->main_rand, 5, 41, 56207u) * 0.01f;
    }
    sim->world.max_raining = num;
}

/* Main.StartRain Main.cs:56164. */
TG_HD static TG_FN void tg_start_rain(tg_sim_t *sim)
{
    int32_t num = 86400;
    int32_t num2 = num / 24;
    int32_t num3;
    float num4;
    num3 = tr_rng_next_range(&sim->main_rand, num2 * 8, num, 56168u);
    if (tr_rng_next_max(&sim->main_rand, 3, 56169u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2, 56170u);
    if (tr_rng_next_max(&sim->main_rand, 4, 56172u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 2, 56173u);
    if (tr_rng_next_max(&sim->main_rand, 5, 56175u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 2, 56176u);
    if (tr_rng_next_max(&sim->main_rand, 6, 56178u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 3, 56179u);
    if (tr_rng_next_max(&sim->main_rand, 7, 56181u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 4, 56182u);
    if (tr_rng_next_max(&sim->main_rand, 8, 56184u) == 0)
        num3 += tr_rng_next_range(&sim->main_rand, 0, num2 * 5, 56185u);
    num4 = 1.f;
    if (tr_rng_next_max(&sim->main_rand, 2, 56188u) == 0)
        num4 += 0.05f;
    if (tr_rng_next_max(&sim->main_rand, 3, 56191u) == 0)
        num4 += 0.1f;
    if (tr_rng_next_max(&sim->main_rand, 4, 56194u) == 0)
        num4 += 0.15f;
    if (tr_rng_next_max(&sim->main_rand, 5, 56197u) == 0)
        num4 += 0.2f;
    sim->world.rain_time = (double)(int32_t)((float)num3 * num4);
    tg_change_rain(sim);
    sim->world.raining = 1;
}

/* src/world/sandstorm.c (Sandstorm.cs 25-107). */
TG_HD static TG_FN void tg_sandstorm_change_severity_intentions(tg_sim_t *sim)
{
    /* Sandstorm.ChangeSeverityIntentions Sandstorm.cs:61-72; netMode 0. */
    if (sim->world.sandstorm_happening)
        sim->world.sandstorm_intended_severity = 0.4f + (float)tr_rng_next_double(&sim->main_rand, 64u);
    else if (tr_rng_next_max(&sim->main_rand, 3, 65u) == 0)
        sim->world.sandstorm_intended_severity = 0.f;
    else
        sim->world.sandstorm_intended_severity = (float)tr_rng_next_double(&sim->main_rand, 68u) * 0.3f;
}

TG_HD static TG_FN void tg_sandstorm_update_time(tg_sim_t *sim)
{
    float sev;
    float intended;
    int num;
    int num2;
    if (sim->world.sandstorm_happening) {
        if (sim->world.sandstorm_time_left > 86400.0)
            sim->world.sandstorm_time_left = 0.0;
        sim->world.sandstorm_time_left -= sim->world.desired_world_events_update_rate;
        /* Sandstorm.HasSufficientWind Sandstorm.cs:18. */
        if (!(fabsf(sim->world.wind_speed_current) >= 0.6f))
            sim->world.sandstorm_time_left -= 15.0 * sim->world.desired_world_events_update_rate;
        if (sim->world.wind_speed_current == 0.f)
            sim->world.sandstorm_time_left = 0.0;
        if (sim->world.sandstorm_time_left <= 0.0) {
            /* Sandstorm.StopSandstorm Sandstorm.cs:102. */
            sim->world.sandstorm_happening = 0u;
            sim->world.sandstorm_time_left = 0.0;
            tg_sandstorm_change_severity_intentions(sim);
        }
    } else {
        int32_t lim = sim->world.hard_mode ? 21600 * 2 : 21600 * 3;
        if (fabsf(sim->world.wind_speed_current) >= 0.6f) {
            int32_t i;
            for (i = 0; i < sim->world.world_event_updates; i++) {
                if (tr_rng_next_max(&sim->main_rand, lim, 48u) == 0) {
                    /* Sandstorm.StartSandstorm Sandstorm.cs:92. */
                    sim->world.sandstorm_happening = 1u;
                    sim->world.sandstorm_time_left =
                        (double)tr_rng_next_range(&sim->main_rand, 28800, 86401, 95u);
                    tg_sandstorm_change_severity_intentions(sim);
                }
            }
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 18000, 54u) == 0)
        tg_sandstorm_change_severity_intentions(sim);
    /* Sandstorm.UpdateSeverity Sandstorm.cs:74-87. */
    sev = sim->world.sandstorm_severity;
    intended = sim->world.sandstorm_intended_severity;
    if (isnan(sev))
        sev = 0.f;
    if (isnan(intended))
        intended = 0.f;
    num = (intended - sev > 0.f) ? 1 : ((intended - sev < 0.f) ? -1 : 0);
    sev = sev + 0.003f * (float)num;
    sev = sev < 0.f ? 0.f : (sev > 1.f ? 1.f : sev);
    num2 = (intended - sev > 0.f) ? 1 : ((intended - sev < 0.f) ? -1 : 0);
    if (num != num2)
        sev = intended;
    sim->world.sandstorm_severity = sev;
    sim->world.sandstorm_intended_severity = intended;
}

/* tr_tick_phase_time (Main.UpdateTime). */
/* time_events.c tr_tick_time_start_day, lifted (gen_device.py). */
namespace tgl_start_day {
TG_HD TG_LIFT_PUB int tr_tick_time_start_day(tg_sim_t *sim, int *stop_events);
}

TG_HD static TG_FN int tg_phase_time(tg_sim_t *sim)
{
    int lantern;
    double lady;
    double rate;
    double slime_time;
    double time;
    double prev_time;
    double day_rate;
    int ff;
    int stop_events;

    if (sim->world.net_mode != 0)
        return TG_UNPORTED(sim, 56272); /* netMode != 0 */
    lantern = tg_lanterns_up(sim);
    if (lantern) {
        sim->client.cloud_bg_active = 0.f; /* Main.cs:56277 */
        if (sim->world.num_clouds > 30)
            sim->world.num_clouds = 30;
    }
    lady = sim->world.lady_bug_rain_boost;
    rate = sim->world.desired_world_events_update_rate;
    if (lady > 0) {
        lady -= rate;
        sim->world.lady_bug_rain_boost = lady;
    }
    if (sim->world.pumpkin_moon) {
        sim->world.blood_moon = 0;
        sim->world.snow_moon = 0;
    }
    if (sim->world.snow_moon)
        sim->world.blood_moon = 0;

    if (!sim->world.game_menu) {
        slime_time = sim->world.slime_rain_time;
        if (slime_time > 0.0) {
            slime_time -= rate;
            sim->world.slime_rain_time = slime_time;
            if (slime_time <= 0.0)
                return TG_UNPORTED(sim, 56290); /* StopSlimeRain */
        } else if (slime_time < 0.0) {
            slime_time += rate;
            if (slime_time > 0.0)
                slime_time = 0.0;
            sim->world.slime_rain_time = slime_time;
        }
        if (sim->world.raining) {
            if (lantern) {
                tg_stop_rain(sim);
            } else {
                sim->world.rain_time -= rate;
                if (rate > 0) {
                    double num = 86400.0 / rate / 24.0;
                    if (sim->world.rain_time <= 0.0)
                        tg_stop_rain(sim);
                    else if (tr_rng_next_double(&sim->main_rand, 56316u) <= (1.0 / (num * 2.0)))
                        tg_change_rain(sim);
                }
            }
        } else if (!sim->world.slime_rain && !lantern
                   && !sim->world.lantern_night_next_night_is_lantern_night) {
            if (rate != 0.0) {
                double num2 = 86400.0 / rate;
                /* Main.cs:56328-56334, an else-if chain. */
                if (tr_rng_next_double(&sim->main_rand, 56329u) <= (1.0 / (num2 * 5.75)))
                    tg_start_rain(sim);
                else if (sim->client.cloud_bg_active >= 1.f
                         && tr_rng_next_double(&sim->main_rand, 56331u) <= (1.0 / (num2 * 4.25)))
                    tg_start_rain(sim);
                else if (lady > 0
                         && tr_rng_next_double(&sim->main_rand, 56333u) <= (1.0 / num2))
                    tg_start_rain(sim);
            }
            /* King Slime slime rain (56349): PlayerReadyForKingSlime needs
             * statDefense > 8, which is unbound and 0, so no draw. */
        }
    }
    if (sim->world.max_raining != sim->world.old_max_raining)
        sim->world.old_max_raining = sim->world.max_raining;

    /* Main.UpdateTimeRate Main.cs 5649-5687. */
    if (sim->world.fast_forward_time_to_dawn || sim->world.fast_forward_time_to_dusk)
        return TG_UNPORTED(sim, 5660); /* fast forward (sleeping / sundial) */
    sim->world.day_rate = 1.0;
    sim->world.desired_world_tiles_update_rate = 0.0; /* tile updates frozen */
    sim->world.desired_world_events_update_rate = 1.0;
    if (sim->world.game_menu)
        sim->world.world_event_updates = 1;
    time = sim->world.time;
    prev_time = time; /* num4, phase_time.c 529 */
    day_rate = sim->world.day_rate;
    time += day_rate;
    sim->world.time = time;

    /* CultistRitual.UpdateTime CultistRitual.cs 17-36. */
    {
        double delay = sim->world.cultist_ritual_delay;
        double recheck = sim->world.cultist_ritual_recheck;
        double r = sim->world.desired_world_events_update_rate;
        delay -= r;
        if (delay < 0)
            delay = 0;
        recheck -= r;
        if (recheck < 0)
            recheck = 0;
        sim->world.cultist_ritual_delay = delay;
        sim->world.cultist_ritual_recheck = recheck;
        if (delay == 0 && recheck == 0) {
            recheck = 600;
            if (tg_any_danger(sim))
                recheck *= 6;
            sim->world.cultist_ritual_recheck = recheck;
            if (sim->world.hard_mode && sim->world.npc_downed_golem_boss && sim->world.npc_downed_boss3)
                return TG_UNPORTED(sim, 36); /* CultistRitual.TrySpawning */
        }
    }
    /* BirthdayParty.UpdateTime BirthdayParty.cs 151-178. */
    {
        int was = sim->world.birthday_party_was_celebrating ? 1 : 0;
        int up = tg_party_is_up(sim);
        if (was != up && sim->world.birthday_party_celebrating_npcs > 0)
            return TG_UNPORTED(sim, 160); /* CelebratingNPCs prune */
        sim->world.birthday_party_was_celebrating = up ? 1u : 0u;
    }
    /* LanternNight.UpdateTime LanternNight.cs 109-127. */
    if (sim->world.lantern_night_genuine_lanterns
        && !(!sim->world.day_time && tg_lanterns_can_start(sim)))
        sim->world.lantern_night_genuine_lanterns = 0;
    sim->world.lantern_night_was_lantern_night = tg_lanterns_up(sim) ? 1u : 0u;
    tg_sandstorm_update_time(sim);
    /* DD2Event.UpdateTime DD2Event.cs 135-183. */
    if (sim->world.dd2_event_ongoing || sim->world.ded_serv) {
        if (sim->world.dd2_event_ongoing && !tg_any_npcs_type(sim, 548))
            return TG_UNPORTED(sim, 150); /* DD2Event.StopInvasion */
        if (sim->world.dd2_event_time_left_until_spawning_begins > 0)
            return TG_UNPORTED(sim, 170); /* DD2Event spawn timer */
        if (sim->world.dd2_event_time_left_until_spawning_begins < 0)
            sim->world.dd2_event_time_left_until_spawning_begins = 0;
    }
    /* CreditsRollEvent.UpdateTime CreditsRollEvent.cs 29-32. */
    {
        int32_t t = sim->world.credits_roll_event_credits_roll_remaining_time - 1;
        t = t < 0 ? 0 : (t > 28800 ? 28800 : t);
        sim->world.credits_roll_event_credits_roll_remaining_time = t;
    }
    /* MysticLogFairiesEvent.UpdateTime MysticLogFairiesEvent.cs 38-46. */
    if (sim->world.world_gen_mystic_logs_event.can_spawn_fairies && !sim->world.day_time)
        return TG_UNPORTED(sim, 44); /* MysticLogFairiesEvent night spawn */
    /* TeleportPylonsSystem.Update TeleportPylonsSystem.cs 27-37. The list
     * rebuild only touches the checkpoint's pylon lists (no tile entities
     * in the arena world). */
    if (sim->world.pylon_system.cooldown_for_updating_pylons_list > 0)
        sim->world.pylon_system.cooldown_for_updating_pylons_list--;
    else
        sim->world.pylon_system.cooldown_for_updating_pylons_list = INT32_MAX;
    if (sim->world.npc_moon_lord_countdown > 0)
        return TG_UNPORTED(sim, 56389); /* moon lord countdown */
    if (sim->world.npc_tax_collector && !sim->world.game_menu)
        return TG_UNPORTED(sim, 56395); /* tax collector */
    /* Slime rain warning: NewText is presentation. */
    if (sim->world.slime_warning_time > 0)
        sim->world.slime_warning_time--;

    ff = 0;
    if (sim->world.npc_travel_npc) {
        if (!sim->world.day_time || time > 48600.0)
            return TG_UNPORTED(sim, 56414); /* UnspawnTravelNPC */
    } else if (!ff && sim->world.day_time && time < 27000.0) {
        if (tr_rng_next_double(&sim->main_rand, 56420u) < (day_rate / (27000.0 * 4.0))) {
            if (tg_town_npc_count(sim, 1) >= 2)
                return TG_UNPORTED(sim, 56423); /* SpawnTravelNPC */
        }
    }
    sim->world.npc_travel_npc = 0;

    stop_events = !(!sim->world.npc_lunar_apocalypse_is_up && !tg_any_npcs_type(sim, 398)
                    && sim->world.npc_moon_lord_countdown <= 0)
        || tg_lanterns_up(sim);
    (void)stop_events;
    if (!sim->world.day_time) {
        /* Main.UpdateTime night (phase_time.c 585-595). */
        sim->world.eclipse = 0;
        if (!ff && !stop_events) {
            /* boss_night_spawn.c tr_tick_boss_night_event_spawns: the Eye's
             * and the mechs' natural spawns need their WorldGen flags; the
             * Deerclops roll needs rain at the 16200 crossing. */
            if (sim->world.world_gen_spawn_eye || sim->world.world_gen_spawn_hard_boss > 0)
                return TG_UNPORTED(sim, 56441);
            if (sim->world.raining && prev_time < 16200.0 && time >= 16200.0
                && (!sim->world.npc_downed_deerclops
                    || tr_rng_next_max(&sim->main_rand, 4, 56485u) == 0)) {
                /* boss_night_spawn.c Deerclops (Main.cs 56485-56496): a
                 * player above the surface in the snow biome spawns it (not
                 * ported); none in the arena's biomes. */
                const tg_player_t *p = &sim->players[0];
                if (p->active && !p->dead && (double)p->position.y < sim->world.world_surface * 16.0
                    && (p->zone1.value & (uint8_t)(1u << 5))) /* ZoneSnow, zone1[5] */
                    return TG_UNPORTED(sim, 56485);
            }
        }
        if (time > 32400.0) {
            /* Main.UpdateTime_StartDay (time_events.c, lifted). */
            int rc = tgl_start_day::tr_tick_time_start_day(sim, &stop_events);
            if (rc != TG_OK)
                return rc;
        }
        /* Main.HandleMeteorFall (meteor.c): only with WorldGen.spawnMeteor. */
        /* Main.HandleMeteorFall Main.cs 56790-56811 (meteor.c): the sky
         * meteor flag; WorldGen.dropMeteor after time 16200 is not ported. */
        if (sim->world.net_mode != 1 && sim->world.world_gen_spawn_meteor) {
            if (sim->world.time < 15000.0)
                sim->world.can_show_meteor_fall = 1;
            else
                sim->world.can_show_meteor_fall = 0;
        }
        if (sim->world.time > 16200.0 && sim->world.world_gen_spawn_meteor)
            return TG_UNPORTED(sim, 56790); /* WorldGen.dropMeteor */
        return TG_OK;
    }
    sim->world.world_gen_spawn_hard_boss = 0;
    sim->world.world_gen_spawn_eye = 0;
    sim->world.blood_moon = 0;
    if (sim->world.pumpkin_moon || sim->world.snow_moon)
        return TG_UNPORTED(sim, 56471); /* stopMoonEvent */
    if (time > 54000.0)
        return TG_UNPORTED(sim, 56473); /* StartNight */
    /* UpdateTime_SpawnTownNPCs returns at once with tile updates frozen. */
    return TG_OK;
}

/* tr_tick_phase_run(sim, "world") (WorldGen.UpdateWorld, tile updates
 * frozen): Wiring.UpdateMech with no mechs, TELogicSensor start/end with no
 * tile entities (checkpoint-only writes), CountTiles every 30 ticks (world
 * evil/good percentages, read by nothing in the arena tick) and
 * Liquid.UpdateLiquid every other tick. The rest returns at
 * GetWorldUpdateRate() == 0.
 *
 * Not ported: Liquid.UpdateLiquid. It settles water in the shared world
 * on the CPU (with WorldGen.genRand, not Main.rand) and needs the global
 * liquid list; the GPU world is read-only, so the arena treats liquid as
 * frozen. CountTiles state is not kept (no arena reader). */
TG_HD static TG_FN int tg_phase_world(tg_sim_t *sim)
{
    if (sim->world.net_mode == 1 || sim->world.world_gen_gen)
        return TG_OK;
    if (sim->world.wiring_num_mechs > 0)
        return TG_UNPORTED(sim, 120); /* Wiring.UpdateMech timers */
    if (sim->world.npc_lunar_apocalypse_is_up)
        return TG_UNPORTED(sim, 53003); /* UpdateLunarApocalypse */
    return TG_OK;
}

/* tr_tick_phase_invasion (Main.UpdateInvasion Main.cs:55853). */
TG_HD static TG_FN int tg_phase_invasion(tg_sim_t *sim)
{
    double num;
    if (sim->world.net_mode == 1 || sim->world.invasion_type <= 0)
        return TG_OK;
    if (sim->world.invasion_size <= 0) {
        if (sim->world.invasion_type == 1) {
            if (!sim->world.npc_downed_goblins)
                sim->world.lantern_night_next_night_is_lantern_night = 1;
            sim->world.npc_downed_goblins = 1;
        } else {
            return TG_UNPORTED(sim, 55870); /* invasion size-zero flags */
        }
        sim->world.invasion_type = 0;
        sim->world.invasion_delay = 0;
    }
    if (sim->world.invasion_x == (double)sim->world.spawn_tile_x)
        return TG_OK;
    num = sim->world.desired_world_events_update_rate;
    if (num < 0.0)
        num = 0.0;
    if (sim->world.invasion_x > (double)sim->world.spawn_tile_x) {
        sim->world.invasion_x -= num;
        if (sim->world.invasion_x <= (double)sim->world.spawn_tile_x)
            sim->world.invasion_x = (double)sim->world.spawn_tile_x;
        else if (num > 0.0f)
            sim->world.invasion_warn--;
    } else if (sim->world.invasion_x < (double)sim->world.spawn_tile_x) {
        sim->world.invasion_x += num;
        if (sim->world.invasion_x >= (double)sim->world.spawn_tile_x)
            sim->world.invasion_x = (double)sim->world.spawn_tile_x;
        else if (num > 0.0f)
            sim->world.invasion_warn--;
    }
    if (sim->world.invasion_warn <= 0)
        sim->world.invasion_warn = 3600;
    return TG_OK;
}

#endif
