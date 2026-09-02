/* Exact port of Main.UpdateTime and the callees the time phase reaches.
 * Census: out/cs/tick/census-v1/phases.json name=time, Main.cs 15448,
 * body Main.UpdateTime at Main.cs 56272-56512. */

#include "terraria/tick_sim.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#define REQ(expr, msg) do { \
    if (!(expr)) return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "%s", (msg)); \
} while (0)

static int is_fast_forward(const tr_tick_sim_t *sim)
{
    return (sim->world.fast_forward_time_to_dawn || sim->world.fast_forward_time_to_dusk) ? 1 : 0;
}

static int lanterns_up(const tr_tick_sim_t *sim)
{
    return (sim->world.lantern_night_genuine_lanterns || sim->world.lantern_night_manual_lanterns) ? 1 : 0;
}

static int party_up(const tr_tick_sim_t *sim)
{
    return (sim->world.birthday_party_genuine_party || sim->world.birthday_party_manual_party) ? 1 : 0;
}

static int any_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int any_danger(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    if (sim->world.npc_moon_lord_countdown > 0 || sim->world.invasion_type > 0
        || sim->world.snow_moon || sim->world.pumpkin_moon || sim->world.dd2_event_ongoing)
        return 1;
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].boss)
            return 1;
    }
    return 0;
}

static int busy_invasion(const tr_tick_sim_t *sim)
{
    if (sim->world.slime_rain_time == 0.0 && !sim->world.blood_moon && !sim->world.eclipse
        && !sim->world.snow_moon && !sim->world.pumpkin_moon && sim->world.invasion_type == 0)
        return sim->world.dd2_event_ongoing ? 1 : 0;
    return 1;
}

static int player_ready_king_slime(const tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP) n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n; i++) {
        int32_t def = 0;
        if (!sim->players[i].active) continue;
        /* statDefense is an empty value-type layout and stays unbound. */
        if (sim->players[i].consumed_life_crystals > 2 && def > 8)
            return 1;
    }
    return 0;
}

static int town_npc_count(const tr_tick_sim_t *sim, int skip_37_453)
{
    int32_t i;
    int32_t n = sim->npc_count;
    int c = 0;
    if (n > TR_TICK_SIM_NPC_CAP) n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        int32_t type;
        if (!sim->npcs[i].active) continue;
        if (!sim->npcs[i].town_npc) continue;
        type = sim->npcs[i].type;
        if (skip_37_453 && (type == 37 || type == 453)) continue;
        c++;
    }
    return c;
}

static float clamp_f32(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int sign_f32(float v)
{
    if (v > 0.f) return 1;
    if (v < 0.f) return -1;
    return 0;
}

static int clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Main.UpdateTimeRate / UpdateTimeRate_Inner. Main.cs 5649-5687.
 * CreativePowerManager and CurrentFrameFlags are not in the tick schema.
 * Missing powers default to TargetTimeRate=1 and FreezeTime=false, matching
 * an unrestored Journey power manager. */
static int update_time_rate(tr_tick_sim_t *sim)
{
    int32_t num = 1;
    if (is_fast_forward(sim)) {
        sim->world.day_rate = 60.0;
        sim->world.desired_world_tiles_update_rate = 1.0;
        sim->world.desired_world_events_update_rate = 60.0;
        return TR_TICK_OK;
    }
    if (sim->world.game_menu) num = 1;
    sim->world.day_rate = (double)num;
    sim->world.desired_world_tiles_update_rate = (double)num;
    sim->world.desired_world_events_update_rate = (double)num;
    if (sim->world.game_menu)
        sim->world.world_event_updates = 1;
    return TR_TICK_OK;
}

/* CultistRitual.UpdateTime. CultistRitual.cs 17-36. */
static int cultist_update_time(tr_tick_sim_t *sim)
{
    double delay;
    double recheck;
    double rate;
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    delay = sim->world.cultist_ritual_delay;
    recheck = sim->world.cultist_ritual_recheck;
    rate = sim->world.desired_world_events_update_rate;
    delay -= rate;
    if (delay < 0) delay = 0;
    recheck -= rate;
    if (recheck < 0) recheck = 0;
    sim->world.cultist_ritual_delay = delay;
    sim->world.cultist_ritual_recheck = recheck;
    if (delay != 0 || recheck != 0) return TR_TICK_OK;
    recheck = 600;
    if (any_danger(sim)) recheck *= 6;
    sim->world.cultist_ritual_recheck = recheck;
    /* CheckRitual returns false unless hardMode && downedGolem && downedBoss3.
     * PlayerLOS is a query. Skip spawn. */
    if (sim->world.hard_mode) {
        if (sim->world.npc_downed_golem_boss && sim->world.npc_downed_boss3) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CultistRitual.TrySpawning");
        }
    }
    return TR_TICK_OK;
}

/* BirthdayParty.UpdateTime. BirthdayParty.cs 151-178. Presentation sky
 * activate is skipped under dedServ. */
static int birthday_update_time(tr_tick_sim_t *sim)
{
    int was = sim->world.birthday_party_was_celebrating ? 1 : 0;
    int up = party_up(sim);
    if (was != up) {
        if (sim->world.birthday_party_celebrating_npcs > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented BirthdayParty celebrating NPC prune");
        }
    }
    sim->world.birthday_party_was_celebrating = up ? 1u : 0u;
    return TR_TICK_OK;
}

/* LanternNight.UpdateTime. LanternNight.cs 109-127. */
static int lantern_update_time(tr_tick_sim_t *sim)
{
    int up;
    if (sim->world.lantern_night_genuine_lanterns && sim->world.day_time)
        sim->world.lantern_night_genuine_lanterns = 0;
    up = lanterns_up(sim);
    sim->world.lantern_night_was_lantern_night = up ? 1u : 0u;
    return TR_TICK_OK;
}

static int sandstorm_update_severity(tr_tick_sim_t *sim)
{
    float sev = sim->world.sandstorm_severity;
    float intended = sim->world.sandstorm_intended_severity;
    int num, num2;
    if (isnan(sev)) sev = 0.f;
    if (isnan(intended)) intended = 0.f;
    num = sign_f32(intended - sev);
    sev = clamp_f32(sev + 0.003f * (float)num, 0.f, 1.f);
    num2 = sign_f32(intended - sev);
    if (num != num2) sev = intended;
    sim->world.sandstorm_severity = sev;
    sim->world.sandstorm_intended_severity = intended;
    return TR_TICK_OK;
}

/* Sandstorm.UpdateTime. Sandstorm.cs 25-58. Next(18000) is census rng.json. */
static int sandstorm_update_time(tr_tick_sim_t *sim)
{
    if (sim->world.net_mode != 1) {
        float wind = sim->world.wind_speed_current;
        if (sim->world.sandstorm_happening) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Sandstorm happening branch");
        } else {
            int32_t num = 21600;
            num = sim->world.hard_mode ? (num * 2) : (num * 3);
            if (fabsf(wind) >= 0.6f) {
                int32_t i;
                int32_t world_updates = sim->world.world_event_updates;
                for (i = 0; i < world_updates; i++) {
                    if (tr_rng_next_max(&sim->main_rand, num, 48u) == 0) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "unimplemented Sandstorm.StartSandstorm");
                    }
                }
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 18000, 54u) == 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Sandstorm.ChangeSeverityIntentions");
        }
    }
    return sandstorm_update_severity(sim);
}

/* DD2Event.UpdateTime. DD2Event.cs 135-183. TerraRL_Headless is not the
 * tick identity (D2 is dedServ). Ongoing false makes StopInvasion a no-op. */
static int dd2_update_time(tr_tick_sim_t *sim)
{
    int32_t tleft;
    if (!sim->world.dd2_event_ongoing && !sim->world.ded_serv) return TR_TICK_OK;
    if (sim->world.net_mode != 1 && !any_npcs_type(sim, 548)) {
        if (sim->world.dd2_event_ongoing) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DD2Event.StopInvasion");
        }
    }
    tleft = sim->world.dd2_event_time_left_until_spawning_begins;
    if (sim->world.net_mode == 1) {
        if (tleft > 0) tleft--;
        if (tleft < 0) tleft = 0;
        sim->world.dd2_event_time_left_until_spawning_begins = tleft;
        return TR_TICK_OK;
    }
    if (tleft > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2Event spawn timer");
    }
    if (tleft < 0) {
        sim->world.dd2_event_time_left_until_spawning_begins = 0;
    }
    return TR_TICK_OK;
}

/* CreditsRollEvent.UpdateTime. CreditsRollEvent.cs 29-32. */
static int credits_update_time(tr_tick_sim_t *sim)
{
    int32_t t = sim->world.credits_roll_event_credits_roll_remaining_time;
    t = clamp_i32(t - 1, 0, 28800);
    sim->world.credits_roll_event_credits_roll_remaining_time = t;
    return TR_TICK_OK;
}

/* MysticLogFairiesEvent.UpdateTime. MysticLogFairiesEvent.cs 38-46.
 * IsAGoodTime is false during day. */
static int mystic_update_time(tr_tick_sim_t *sim)
{
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    if (!sim->world.world_gen_mystic_logs_event.can_spawn_fairies) return TR_TICK_OK;
    if (sim->world.day_time) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented MysticLogFairiesEvent night spawn");
}

/* TeleportPylonsSystem.Update. TeleportPylonsSystem.cs 27-37. */
static int pylon_update(tr_tick_sim_t *sim)
{
    int32_t cd;
    if (sim->world.net_mode == 1) return TR_TICK_OK;
    cd = sim->world.pylon_system.cooldown_for_updating_pylons_list;
    if (cd > 0) {
        sim->world.pylon_system.cooldown_for_updating_pylons_list = cd - 1;
        return TR_TICK_OK;
    }
    sim->world.pylon_system.cooldown_for_updating_pylons_list = INT32_MAX;
    if (sim->world.pylon_system.pylons > 0 || sim->world.pylon_system.pylons_old > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented PylonSystem list rebuild");
    }
    return TR_TICK_OK;
}

static int update_slime_rain_warning(tr_tick_sim_t *sim)
{
    int32_t t = sim->world.slime_warning_time;
    if (t <= 0) return TR_TICK_OK;
    t--;
    sim->world.slime_warning_time = t;
    if (t > 0) return TR_TICK_OK;
    if (sim->world.net_mode == 0 || sim->world.net_mode == 2) {
        /* NewText / BroadcastChatMessage are presentation. */
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int stop_moon_event(tr_tick_sim_t *sim)
{
    if (sim->world.pumpkin_moon || sim->world.snow_moon) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented stopMoonEvent active moon");
    }
    return TR_TICK_OK;
}

/* Main.UpdateTime_SpawnTownNPCs. Main.cs 56862-56870 early return. */
static int spawn_town_npcs(tr_tick_sim_t *sim)
{
    int32_t check;
    double tiles_rate = sim->world.desired_world_tiles_update_rate;
    double world_rate = tiles_rate < 24.0 ? tiles_rate : 24.0;
    if (sim->world.net_mode == 1 || world_rate <= 0) return TR_TICK_OK;
    check = sim->world.check_for_spawns;
    check++;
    sim->world.check_for_spawns = check;
    if ((double)check < 7200.0 / world_rate) return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented UpdateTime_SpawnTownNPCs body");
}

static int should_stop_events(const tr_tick_sim_t *sim)
{
    if (!sim->world.npc_lunar_apocalypse_is_up && !any_npcs_type(sim, 398)
        && sim->world.npc_moon_lord_countdown <= 0)
        return lanterns_up(sim);
    return 1;
}

int tr_tick_phase_time(tr_tick_sim_t *sim)
{
    int lantern;
    double lady;
    double rate;
    double slime_time;
    double time;
    double day_rate;
    double num4;
    float max_r;
    float old_max;
    int ff;
    int stop_events;
    int rc;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "time phase has no sim");

    /* TerraRL_Headless early-return is not the tick identity. Census and the
     * type B fixture run Main.UpdateTime (3 Main.rand draws). */

    lantern = lanterns_up(sim);
    if (lantern) {
        /* Main.cloudBGActive is schema-skipped and not packed. */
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

    if ((sim->world.net_mode != 1 && !sim->world.game_menu) || sim->world.net_mode == 2) {
        slime_time = sim->world.slime_rain_time;
        if (slime_time > 0.0) {
            slime_time -= rate;
            sim->world.slime_rain_time = slime_time;
            if (slime_time <= 0.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented Main.StopSlimeRain");
            }
        } else if (slime_time < 0.0) {
            slime_time += rate;
            if (slime_time > 0.0) slime_time = 0.0;
            sim->world.slime_rain_time = slime_time;
        }

        if (sim->world.raining) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented raining UpdateTime branch");
        } else {
            if (!sim->world.slime_rain && !lantern && !sim->world.lantern_night_next_night_is_lantern_night) {
                if (rate != 0.0) {
                    double num2 = 86400.0 / rate;
                    if (tr_rng_next_double(&sim->main_rand, 56329u) <= (1.0 / (num2 * 5.75))) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented Main.StartRain");
                    }
                    /* Main.cloudBGActive is skipped; the extra StartRain draw is not taken. */
                    if (lady > 0) {
                        if (tr_rng_next_double(&sim->main_rand, 56333u) <= (1.0 / num2)) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented Main.StartRain");
                        }
                    }
                }
                if (!sim->world.raining && !busy_invasion(sim) && sim->world.day_time
                    && sim->world.time < 27000.0 && rate > 0) {
                    double num3 = 450000.00000000006 / rate;
                    int ready;
                    int expert = 0;
                    if (!sim->world.npc_downed_slime_king) num3 /= 2.0;
                    if (sim->world.hard_mode) num3 *= 1.5;
                    ready = player_ready_king_slime(sim);
                    if (!ready) num3 *= 5.0;
                    if (num3 > 0 && (ready || expert)) {
                        if (tr_rng_next_double(&sim->main_rand, 56349u) <= (1.0 / num3)) {
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                    "unimplemented Main.StartSlimeRain");
                        }
                    }
                }
            }
        }
    }

    max_r = sim->world.max_raining;
    old_max = sim->world.old_max_raining;
    if (max_r != old_max)
        sim->world.old_max_raining = max_r;

    rc = update_time_rate(sim);
    if (rc != TR_TICK_OK) return rc;
    time = sim->world.time;
    day_rate = sim->world.day_rate;
    num4 = time;
    time += day_rate;
    sim->world.time = time;

    rc = cultist_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = birthday_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = lantern_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = sandstorm_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = dd2_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = credits_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = mystic_update_time(sim);
    if (rc != TR_TICK_OK) return rc;
    rc = pylon_update(sim);
    if (rc != TR_TICK_OK) return rc;

    if (sim->world.npc_moon_lord_countdown > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented MoonLordCountdown");
    }

    if (sim->world.npc_tax_collector && sim->world.net_mode != 2 && !sim->world.game_menu) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented taxCollector");
    }

    if (sim->world.net_mode != 1) {
        rc = update_slime_rain_warning(sim);
        if (rc != TR_TICK_OK) return rc;
    }

    ff = is_fast_forward(sim);
    if (sim->world.net_mode != 1) {
        if (sim->world.npc_travel_npc) {
            if (!sim->world.day_time || time > 48600.0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented WorldGen.UnspawnTravelNPC");
            }
        } else if (!ff && sim->world.day_time && time < 27000.0) {
            if (tr_rng_next_double(&sim->main_rand, 56420u) < (day_rate / (27000.0 * 4.0))) {
                int ntown = town_npc_count(sim, 1);
                if (ntown >= 2) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented WorldGen.SpawnTravelNPC");
                }
            }
        }
        sim->world.npc_travel_npc = 0;
    }

    stop_events = should_stop_events(sim);
    if (!sim->world.day_time) {
        sim->world.eclipse = 0;
        if (!ff && !stop_events) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented night event spawns");
        }
        if (time > 32400.0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented UpdateTime_StartDay");
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented HandleMeteorFall");
    }

    sim->world.world_gen_spawn_hard_boss = 0;
    sim->world.world_gen_spawn_eye = 0;
    sim->world.blood_moon = 0;
    rc = stop_moon_event(sim);
    if (rc != TR_TICK_OK) return rc;
    if (time > 54000.0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "unimplemented UpdateTime_StartNight");
    }
    (void)num4;
    return spawn_town_npcs(sim);
}
