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

