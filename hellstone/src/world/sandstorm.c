/* Exact port of Sandstorm.UpdateTime and the blizzard (storm-music) flag.
 * Sandstorm.cs 25-107. Main.UpdateWindyDayState Main.cs 11639-11665.
 * Weather-phase UpdateWeather shell overlaps world-time-transitions (wave 40):
 * this file owns the sandstorm bodies and the cloudAlpha/wind storm flag. */

#include "terraria/world/sandstorm.h"

#include "terraria/tick_sim.h"

#include <math.h>
#include <stdint.h>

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

static int lanterns_up(const tr_tick_sim_t *sim)
{
    return (sim->world.lantern_night_genuine_lanterns
            || sim->world.lantern_night_manual_lanterns) ? 1 : 0;
}

static int has_sufficient_wind(const tr_tick_sim_t *sim)
{
    /* Sandstorm.HasSufficientWind Sandstorm.cs:18. */
    return fabsf(sim->world.wind_speed_current) >= 0.6f;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

/* Sandstorm.ChangeSeverityIntentions Sandstorm.cs:61-72.
 * NetMessage.SendData returns immediately at netMode 0 (NetMessage.cs:86). */
static int change_severity_intentions(tr_tick_sim_t *sim)
{
    if (sim->world.sandstorm_happening)
        sim->world.sandstorm_intended_severity = 0.4f + rng_next_float(sim, 64u);
    else if (tr_rng_next_max(&sim->main_rand, 3, 65u) == 0)
        sim->world.sandstorm_intended_severity = 0.f;
    else
        sim->world.sandstorm_intended_severity = rng_next_float(sim, 68u) * 0.3f;
    if (sim->world.net_mode == 2) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Sandstorm.ChangeSeverityIntentions NetMessage.SendData Sandstorm.cs:71");
    }
    return TR_TICK_OK;
}

/* Sandstorm.UpdateSeverity Sandstorm.cs:74-87. */
static int update_severity(tr_tick_sim_t *sim)
{
    float sev = sim->world.sandstorm_severity;
    float intended = sim->world.sandstorm_intended_severity;
    int num;
    int num2;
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

/* Sandstorm.StartSandstorm Sandstorm.cs:92-97. */
static int start_sandstorm(tr_tick_sim_t *sim)
{
    sim->world.sandstorm_happening = 1u;
    sim->world.sandstorm_time_left =
        (double)tr_rng_next_range(&sim->main_rand, 28800, 86401, 95u);
    return change_severity_intentions(sim);
}

/* Sandstorm.StopSandstorm Sandstorm.cs:102-107. */
static int stop_sandstorm(tr_tick_sim_t *sim)
{
    sim->world.sandstorm_happening = 0u;
    sim->world.sandstorm_time_left = 0.0;
    return change_severity_intentions(sim);
}

/* Sandstorm.UpdateTime Sandstorm.cs:25-58. */
int tr_sandstorm_update_time(tr_tick_sim_t *sim)
{
    int rc;
    if (sim->world.net_mode != 1) {
        if (sim->world.sandstorm_happening) {
            if (sim->world.sandstorm_time_left > 86400.0)
                sim->world.sandstorm_time_left = 0.0;
            sim->world.sandstorm_time_left -= sim->world.desired_world_events_update_rate;
            if (!has_sufficient_wind(sim))
                sim->world.sandstorm_time_left -=
                    15.0 * sim->world.desired_world_events_update_rate;
            if (sim->world.wind_speed_current == 0.f)
                sim->world.sandstorm_time_left = 0.0;
            if (sim->world.sandstorm_time_left <= 0.0) {
                rc = stop_sandstorm(sim);
                if (rc != TR_TICK_OK) return rc;
            }
        } else {
            int32_t num = 21600;
            num = sim->world.hard_mode ? (num * 2) : (num * 3);
            if (has_sufficient_wind(sim)) {
                int32_t i;
                int32_t world_updates = sim->world.world_event_updates;
                for (i = 0; i < world_updates; i++) {
                    if (tr_rng_next_max(&sim->main_rand, num, 48u) == 0) {
                        rc = start_sandstorm(sim);
                        if (rc != TR_TICK_OK) return rc;
                    }
                }
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 18000, 54u) == 0) {
            rc = change_severity_intentions(sim);
            if (rc != TR_TICK_OK) return rc;
        }
    }
    return update_severity(sim);
}

/* Main.UpdateWindyDayState Main.cs:11639. IsItStorming is _shouldUseStormMusic. */
static void update_windy_day_state(tr_tick_sim_t *sim)
{
    const float min_wind = 0.34f;
    const float max_wind = 0.4f;
    const float min_rain = 0.4f;
    const float max_rain = 0.5f;
    if (sim->world.cloud_alpha == 0.f) {
        sim->world.should_use_storm_music = 0;
        if (sim->world.time < 10800.0 || sim->world.time > 43200.0
            || !sim->world.day_time) {
            sim->world.should_use_windy_day_music = 0;
            return;
        }
        if (fabsf(sim->world.wind_speed_target) < min_wind)
            sim->world.should_use_windy_day_music = 0;
        if (fabsf(sim->world.wind_speed_target) >= max_wind)
            sim->world.should_use_windy_day_music = 1;
    } else {
        if (sim->world.cloud_alpha < min_rain
            || fabsf(sim->world.wind_speed_target) < min_wind)
            sim->world.should_use_storm_music = 0;
        else if (sim->world.cloud_alpha >= max_rain
                 && fabsf(sim->world.wind_speed_target) >= max_wind)
            sim->world.should_use_storm_music = 1;
        if (sim->world.remix_world)
            sim->world.should_use_storm_music = 0;
        else
            sim->world.should_use_windy_day_music = 0;
    }
}

/* Main.UpdateWeather Main.cs:50995 plus UpdateWindyDayState.
 * LuminiteTickPhases.InvokeWeather. Cloud rolls overlap world-time-transitions. */
int tr_tick_phase_weather(tr_tick_sim_t *sim)
{
    float num6;
    float num7;
    float num8;
    int32_t mp;
    int wind_counter_before;

    if (!sim || !sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "weather phase has no sim");

    wind_counter_before = sim->world.wind_counter;

    if (sim->world.net_mode != 2) {
        if (sim->world.thunder_delay > 0) {
            sim->world.thunder_delay--;
            if (sim->world.thunder_delay == 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented UpdateWeather thunderDelay==0 Main.cs:51001");
            }
        }
        if (sim->world.lightning_speed > 0.f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateWeather lightningSpeed Main.cs:51017");
        } else if (sim->world.lightning > 0.f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UpdateWeather lightning decay Main.cs:51027");
        } else if (sim->world.thunder_delay <= 0 && !sim->world.remix_world) {
            mp = sim->world.my_player;
            if (mp >= 0 && mp < sim->player_count && mp < TR_TICK_SIM_PLAYER_CAP
                && sim->world.atmo == 1.f
                && (double)sim->players[mp].position.y < sim->world.rock_layer * 16.0) {
                if (sim->world.should_use_storm_music) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented UpdateWeather IsItStorming lightning Main.cs:51033");
                }
                if (sim->world.graveyard_visual_intensity >= 0.9f) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented UpdateWeather graveyard lightning Main.cs:51072");
                }
            }
        }
    }

    num6 = 0.8f;
    num7 = 0.0003f;
    num8 = sim->world.wind_speed_target * (1.f + 5.f / 9.f * sim->world.max_raining);
    num7 += fabsf(num8 - sim->world.wind_speed_current) * 0.0015f;
    if (sim->world.wind_speed_current < num8) {
        sim->world.wind_speed_current += num7;
        if (sim->world.wind_speed_current > num8)
            sim->world.wind_speed_current = num8;
    } else if (sim->world.wind_speed_current > num8) {
        sim->world.wind_speed_current -= num7;
        if (sim->world.wind_speed_current < num8)
            sim->world.wind_speed_current = num8;
    }

    if (sim->world.net_mode == 1
        || (sim->world.net_mode != 2 && sim->world.game_menu)) {
        update_windy_day_state(sim);
        return TR_TICK_OK;
    }

    /* FreezeWindDirectionAndStrength defaults disabled. LanternsUp returns
     * from UpdateWeather before the cloud rolls. Main.cs:51099. */
    if (lanterns_up(sim)) {
        update_windy_day_state(sim);
        return TR_TICK_OK;
    }

    sim->world.wind_counter--;
    if (sim->world.wind_counter <= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateWeather windCounter expire Main.cs:51103");
    }
    if (sim->world.wind_speed_target > num6)
        sim->world.wind_speed_target = num6;
    if (sim->world.wind_speed_target < 0.f - num6)
        sim->world.wind_speed_target = 0.f - num6;

    if (tr_rng_next_max(&sim->main_rand, 60, 51158u) == 0)
        sim->world.num_clouds_temp += tr_rng_next_range(&sim->main_rand, -1, 2, 51159u);
    /* cloudBGAlpha is schema-skipped presentation and treated as 0. */
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51161u) < 50.f * 0.f)
        sim->world.num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1300, 51164u) < 25.f * (1.f - 0.f))
        sim->world.num_clouds_temp--;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51167u) < 200.f * sim->world.cloud_alpha
        && sim->world.num_clouds_temp < 100)
        sim->world.num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51170u) < 50.f * sim->world.cloud_alpha)
        sim->world.num_clouds_temp++;
    if (sim->world.num_clouds_temp > 66
        && tr_rng_next_max(&sim->main_rand, 100, 51173u) == 0)
        sim->world.num_clouds_temp -= tr_rng_next_range(&sim->main_rand, 1, 3, 51174u);
    if (sim->world.num_clouds_temp < 50
        && tr_rng_next_max(&sim->main_rand, 100, 51176u) == 0)
        sim->world.num_clouds_temp += tr_rng_next_range(&sim->main_rand, 1, 3, 51177u);
    if (sim->world.num_clouds_temp > 100 && sim->world.cloud_alpha == 0.f)
        sim->world.num_clouds_temp = 100;
    if (sim->world.num_clouds_temp < -20)
        sim->world.num_clouds_temp = -20;
    if (sim->world.cloud_alpha > 0.f
        && (float)sim->world.num_clouds < 200.f * sim->world.cloud_alpha) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateWeather numClouds catch-up Main.cs:51185");
    }

    sim->world.weather_counter--;
    if (sim->world.weather_counter <= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented UpdateWeather weatherCounter expire Main.cs:51200");
    }

    if (wind_counter_before <= 1)
        sim->world.wind_counter = 0;

    update_windy_day_state(sim);
    return TR_TICK_OK;
}
