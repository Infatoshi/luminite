/* World steps of the 0083 client frame (include/terraria/client_frame.h):
 * the part of Main.DoUpdate between the animations and UnpausedUpdateSeed
 * that is world state (LuminiteClientFrame.BeforeTick), and the first
 * draw's cloud wind. On the world stream (sim->main_rand). */

#include "terraria/client_frame.h"

#include "terraria/numeric.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_sim.h"
#include "terraria/tick_weather.h"

#include "world_update_priv.h"

#include <math.h>

/* Main.UpdateWindyDayState Main.cs:11639-11665. */
static void update_windy_day_state(tr_tick_world_t *g)
{
    const float min_wind = 0.34f;
    const float max_wind = 0.4f;
    const float min_rain = 0.4f;
    const float max_rain = 0.5f;
    if (g->cloud_alpha == 0.f) {
        g->should_use_storm_music = 0;
        if (g->time < 10800.0 || g->time > 43200.0 || !g->day_time) {
            g->should_use_windy_day_music = 0;
            return;
        }
        if (fabsf(g->wind_speed_target) < min_wind)
            g->should_use_windy_day_music = 0;
        if (fabsf(g->wind_speed_target) >= max_wind)
            g->should_use_windy_day_music = 1;
    } else {
        if (g->cloud_alpha < min_rain || fabsf(g->wind_speed_target) < min_wind)
            g->should_use_storm_music = 0;
        else if (g->cloud_alpha >= max_rain && fabsf(g->wind_speed_target) >= max_wind)
            g->should_use_storm_music = 1;
        if (g->remix_world)
            g->should_use_storm_music = 0;
        else
            g->should_use_windy_day_music = 0;
    }
}

/* Main.updateCloudLayer Main.cs:11776-11825 (netMode 0, in world). */
static void update_cloud_layer(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    float *active = &sim->client.cloud_bg_active;
    const int32_t num = 86400;
    const int32_t num2 = num / 24;
    float num3;
    double rate = g->desired_world_events_update_rate;

    if (g->net_mode == 1 || (g->net_mode == 0 && g->game_menu))
        return;
    num3 = 1.f + 4.f * g->cloud_alpha;
    if (num3 < 1.f)
        num3 = 1.f;
    if (*active > 0.f) {
        if (*active > 1.f)
            *active -= (float)rate / num3;
        if (*active < 1.f)
            *active = 1.f;
        if (*active == 1.f
            && tr_rng_next_double(&sim->main_rand, 11794u)
                   <= rate / (double)((float)(num2 * 2) * num3))
            *active = (float)(-tr_rng_next_range(&sim->main_rand, num2 * 4, num * 4, 11795u));
        return;
    }
    if (*active < 0.f) {
        *active += (float)rate * num3;
        if (g->raining)
            *active += (float)(2.0 * rate) * num3;
    }
    if (*active > 0.f)
        *active = 0.f;
    if (*active == 0.f
        && tr_rng_next_double(&sim->main_rand, 11815u) <= (double)num3 * rate / (double)(num2 * 12))
        *active = (float)tr_rng_next_range(&sim->main_rand, num2 * 3, num * 2, 11816u);
    else if (g->should_use_storm_music)
        *active = (float)tr_rng_next_range(&sim->main_rand, num2, num2 * 4, 11821u);
}

/* The ResetWindCounter(resetExtreme: true) arm of UpdateWeather
 * (Main.cs:51115-51142) with the 0083 wind seed. */
static void reset_wind_extreme(tr_tick_sim_t *sim)
{
    tr_tick_world_t *g = &sim->world;
    tr_client_reset_wind_counter(sim, 1);
    if (tr_rng_next_max(&sim->main_rand, 30, 51118u) < 13) {
        if (tr_rng_next_max(&sim->main_rand, 2, 51119u) == 0) {
            g->wind_speed_target = 0.f;
            g->wind_counter = tr_rng_next_range(&sim->main_rand, 7200, 28801, 51121u);
        } else {
            g->wind_speed_target = (float)tr_rng_next_range(&sim->main_rand, -200, 201, 51124u) * 0.001f;
        }
    } else if (tr_rng_next_max(&sim->main_rand, 20, 51127u) < 13) {
        g->wind_speed_target = (float)tr_rng_next_range(&sim->main_rand, -400, 401, 51128u) * 0.001f;
    } else {
        g->wind_speed_target = (float)tr_rng_next_range(&sim->main_rand, -850, 851, 51131u) * 0.001f;
    }
    if ((double)fabsf(g->wind_speed_target) > 0.3)
        g->extreme_wind_counter += tr_rng_next_range(&sim->main_rand, 5, 11, 51135u);
    if ((double)fabsf(g->wind_speed_target) > 0.5)
        g->extreme_wind_counter += tr_rng_next_range(&sim->main_rand, 10, 21, 51138u);
    if ((double)fabsf(g->wind_speed_target) > 0.7)
        g->extreme_wind_counter += tr_rng_next_range(&sim->main_rand, 15, 31, 51141u);
}

/* Main.UpdateWeather Main.cs:50995-51220 on a single-player client. */
static int update_weather(tr_tick_sim_t *sim, int32_t iteration)
{
    tr_tick_world_t *g = &sim->world;
    float num6 = 0.8f;
    float num7 = 0.0003f;
    float num8;
    int rc;

    if (g->net_mode != 2 && iteration == 0) {
        if (g->thunder_delay > 0) {
            g->thunder_delay--;
            if (g->thunder_delay == 0) {
                rc = tr_tick_weather_on_thunder_zero(sim);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (g->lightning_speed > 0.f) {
            rc = tr_tick_weather_lightning_speed(sim);
            if (rc == TR_TICK_OK)
                rc = tr_client_light_tiles(sim);
            if (rc == TR_TICK_OK)
                rc = tr_client_light_tiles(sim);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (g->lightning > 0.f) {
            rc = tr_tick_weather_lightning_decay(sim);
            if (rc == TR_TICK_OK)
                rc = tr_client_light_tiles(sim);
            if (rc == TR_TICK_OK)
                rc = tr_client_light_tiles(sim);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (g->thunder_delay <= 0
                   && (double)sim->players[g->my_player].position.y < g->rock_layer * 16.0
                   && g->atmo == 1.f && !g->remix_world) {
            if (g->should_use_storm_music)
                rc = tr_tick_weather_storming(sim);
            else if ((double)g->graveyard_visual_intensity >= 0.9)
                rc = tr_tick_weather_graveyard(sim);
            else
                rc = TR_TICK_OK;
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    num8 = g->wind_speed_target * (1.f + 5.f / 9.f * g->max_raining);
    num7 += fabsf(num8 - g->wind_speed_current) * 0.0015f;
    if (g->wind_speed_current < num8) {
        g->wind_speed_current += num7;
        if (g->wind_speed_current > num8)
            g->wind_speed_current = num8;
    } else if (g->wind_speed_current > num8) {
        g->wind_speed_current -= num7;
        if (g->wind_speed_current < num8)
            g->wind_speed_current = num8;
    }
    if (g->net_mode == 1 || (g->net_mode != 2 && g->game_menu))
        return TR_TICK_OK;

    /* FreezeWindDirectionAndStrength is a Journey power, off. */
    if (g->lantern_night_genuine_lanterns || g->lantern_night_manual_lanterns)
        return TR_TICK_OK;
    g->wind_counter--;
    if (g->wind_counter <= 0) {
        float num9 = 1.f;
        if (g->wind_speed_target < 0.f)
            num9 = -1.f;
        if (tr_rng_next_max(&sim->main_rand, 4, 51108u) == 0)
            g->wind_speed_target += (float)tr_rng_next_range(&sim->main_rand, -25, 26, 51109u) * 0.001f;
        else if (tr_rng_next_max(&sim->main_rand, 2, 51110u) == 0)
            g->wind_speed_target += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 51111u) * 0.001f;
        else
            g->wind_speed_target += (float)tr_rng_next_range(&sim->main_rand, -100, 101, 51113u) * 0.001f;
        g->extreme_wind_counter--;
        if (g->extreme_wind_counter <= 0)
            reset_wind_extreme(sim);
        else
            tr_client_reset_wind_counter(sim, 0);
        if (tr_rng_next_max(&sim->main_rand, 3, 51147u) != 0
            && ((num9 < 0.f && g->wind_speed_target > 0.f) || (num9 > 0.f && g->wind_speed_target < 0.f)))
            g->wind_speed_target *= -1.f;
    }
    if (g->wind_speed_target > num6)
        g->wind_speed_target = num6;
    if (g->wind_speed_target < 0.f - num6)
        g->wind_speed_target = 0.f - num6;

    if (tr_rng_next_max(&sim->main_rand, 60, 51158u) == 0)
        g->num_clouds_temp += tr_rng_next_range(&sim->main_rand, -1, 2, 51159u);
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51161u) < 50.f * sim->client.cloud_bg_alpha)
        g->num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1300, 51164u) < 25.f * (1.f - sim->client.cloud_bg_alpha))
        g->num_clouds_temp--;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51167u) < 200.f * g->cloud_alpha && g->num_clouds_temp < 100)
        g->num_clouds_temp++;
    if ((float)tr_rng_next_max(&sim->main_rand, 1000, 51170u) < 50.f * g->cloud_alpha)
        g->num_clouds_temp++;
    if (g->num_clouds_temp > 66 && tr_rng_next_max(&sim->main_rand, 100, 51173u) == 0)
        g->num_clouds_temp -= tr_rng_next_range(&sim->main_rand, 1, 3, 51174u);
    if (g->num_clouds_temp < 50 && tr_rng_next_max(&sim->main_rand, 100, 51176u) == 0)
        g->num_clouds_temp += tr_rng_next_range(&sim->main_rand, 1, 3, 51177u);
    if (sim->client.cloud_bg_active <= 0.f && g->num_clouds_temp > 100 && g->cloud_alpha == 0.f)
        g->num_clouds_temp = 100;
    if (g->num_clouds_temp < -20)
        g->num_clouds_temp = -20;
    if (g->cloud_alpha > 0.f && (float)g->num_clouds < 200.f * g->cloud_alpha) {
        rc = tr_tick_weather_num_clouds_catchup(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    g->weather_counter--;
    if (g->weather_counter > 0)
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 2, 51203u) == 0) {
        if (tr_rng_next_max(&sim->main_rand, 2, 51204u) == 0)
            g->num_clouds_temp += tr_rng_next_max(&sim->main_rand, 250, 51205u);
        else
            g->num_clouds_temp += tr_rng_next_max(&sim->main_rand, 100, 51207u);
    }
    if (g->num_clouds_temp < 0)
        g->num_clouds_temp = 0;
    if (g->num_clouds_temp > 200)
        g->num_clouds_temp = 200;
    g->num_clouds = g->num_clouds_temp;
    g->weather_counter = tr_rng_next_range(&sim->main_rand, 3600, 10800, 51217u);
    return TR_TICK_OK;
}

int tr_client_frame_world_steps(struct tr_tick_sim *sim)
{
    tr_tick_world_t *g = &sim->world;
    double partial;
    int32_t n;
    int32_t i;
    int rc;

    /* The qaStyle 1 quality block (Main.cs:14655-14661, 14679-14684):
     * gfxQuality 1. */
    g->gore_gore_time = 600;
    if (!g->world_gen_gen) {
        int32_t max_liquid = wu_work_i32(sim, TR_WU_FLD_MAX_LIQUID);
        rc = wu_set_work_i32(sim, TR_WU_FLD_CYCLES, 7);
        if (rc == 0)
            rc = wu_set_work_i32(sim, TR_WU_FLD_CUR_MAX,
                                 g->setting_use_reduced_max_liquids
                                     ? 5000
                                     : tr_f64_to_i32((double)max_liquid * 0.25 + (double)max_liquid * 0.75 * 1.0));
        if (rc == 0 && wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE)) {
            rc = wu_set_work_i32(sim, TR_WU_FLD_CUR_MAX, g->setting_use_reduced_max_liquids ? 5000 : max_liquid);
            if (rc == 0)
                rc = wu_set_work_i32(sim, TR_WU_FLD_CYCLES, 1);
        }
        if (rc != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "client frame: Liquid work fields");
    }
    /* Main.cs:14786. */
    update_windy_day_state(g);
    /* Main.cs:14816-14817. */
    if (g->net_mode != 1)
        update_cloud_layer(sim);
    /* Main.cs:14819-14831. */
    if (g->desired_world_events_update_rate <= 0.0)
        return TR_TICK_OK;
    partial = sim->client.partial_world_event_updates + g->desired_world_events_update_rate;
    n = (int32_t)partial;
    g->world_event_updates = n;
    sim->client.partial_world_event_updates = partial - (double)n;
    for (i = 0; i < n; i++) {
        rc = update_weather(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_client_frame_draw_bg(struct tr_tick_sim *sim)
{
    /* DrawBG Main.cs:55582-55585 -> Cloud.resetClouds (Cloud.cs:26-30): on a
     * client the reset sets the wind. The cloud objects are presentation. */
    tr_tick_world_t *g = &sim->world;
    int flag;
    if (g->reset_clouds) {
        g->wind_speed_current = g->wind_speed_target;
        g->reset_clouds = 0;
    }
    /* Strip 0090: DrawBG's surface background style, Main.cs:55587-55635. */
    {
        int32_t preferred = tr_client_preferred_bg_style(sim);
        int32_t num6 = 30;
        g->color_of_surface_backgrounds_modified = g->color_of_the_skies;
        g->color_of_surface_backgrounds_base = g->color_of_the_skies;
        g->background_layer_transition_speed = 0.05f;
        if (preferred == 0)
            num6 = 60;
        if (g->bg_delay < 0) {
            g->bg_delay++;
        } else if (preferred != g->bg_style) {
            g->bg_delay++;
            if (g->bg_delay > num6) {
                g->bg_delay = -60;
                g->bg_style = preferred;
                if (preferred == 0)
                    g->bg_delay = 0;
            }
        } else if (g->bg_delay > 0) {
            g->bg_delay--;
        }
        if (sim->client.instant_bg_counter > 0) {
            sim->client.instant_bg_counter--;
            g->bg_style = preferred;
            g->background_layer_transition_speed = 1.0f;
        }
    }
    /* Oracle strip 0084: DrawBG -> DrawSurfaceBG (Main.cs:51507-51518) fades
     * cloudBGAlpha every draw; UpdateWeather's cloud rolls read it. 0083
     * runs lack it; they agree while cloudBGActive stays <= 0. */
    flag = (!g->remix_world || (g->game_menu && !g->world_gen_remix_world_gen))
           && (!g->world_gen_remix_world_gen || !g->world_gen_drunk_world_gen);
    if (g->map_fullscreen)
        flag = 0;
    if (!g->world_gen_drunk_world_gen && flag
        && (double)(g->screen_position.y / 16.0f) <= g->world_surface + 10.0
        && g->background_enabled) {
        float step = 0.0005f * (float)g->desired_world_events_update_rate;
        if (sim->client.cloud_bg_active > 0.f) {
            sim->client.cloud_bg_alpha += step;
            if (sim->client.cloud_bg_alpha > 1.f)
                sim->client.cloud_bg_alpha = 1.f;
        } else {
            sim->client.cloud_bg_alpha -= step;
            if (sim->client.cloud_bg_alpha < 0.f)
                sim->client.cloud_bg_alpha = 0.f;
        }
    }
    return TR_TICK_OK;
}
