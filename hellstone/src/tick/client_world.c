/* Strip 0083 client frame, world part: what a single-player client runs
 * between two DoUpdateInWorld calls that touches world state
 * (LuminiteClientFrame.BeforeTick / Start in the oracle tree). The camera,
 * lighting phase, cosmetic and animation streams and restore statics belong
 * to the client-port lane; this file keeps the weather, wind and liquid
 * settings. On only when sim->client_world_frame is set. */

#include "terraria/tick_weather.h"

#include "world_update_priv.h"

/* LuminiteClientFrame.WindSeed. */
enum { TR_CLIENT_WIND_SEED = 0x4C554D57 };

/* LuminiteClientFrame.Start after restore: BeginStreams (wind stream),
 * PinOutsideSchema (cloudBGActive 0), and the ResetWindCounter(true) arm
 * of WorldLoadStatics (WorldGen.cs:2942) when both counters are 0. */
void tr_tick_client_world_start(tr_tick_sim_t *sim)
{
    tr_rng_stream_init(&sim->wind_rand, 2);
    tr_rng_stream_seed(&sim->wind_rand, TR_CLIENT_WIND_SEED);
    sim->cloud_bg_active = 0.f;
    sim->partial_world_event_updates = 0.0;
    /* WorldLoadStatics weatherCounter (WorldFile.cs:552) on the load
     * genRand stream UnifiedRandom(LoadSeed + 1), LoadSeed 0x4C554D4C.
     * Restore statics are the client-port lane's; this one arm stands in so
     * the weather can be checked, and is idempotent with theirs (== 0). */
    if (sim->world.weather_counter == 0) {
        tr_rng_stream_t load_gen;
        tr_rng_stream_init(&load_gen, 3);
        tr_rng_stream_seed(&load_gen, 0x4C554D4C + 1);
        sim->world.weather_counter = tr_rng_next_range(&load_gen, 3600, 18000, 552u);
    }
    if (sim->world.wind_counter == 0 && sim->world.extreme_wind_counter == 0)
        tr_tick_reset_wind_counter(sim, 1);
}

/* Main.updateCloudLayer Main.cs:11776-11824. */
static void update_cloud_layer(tr_tick_sim_t *sim)
{
    const int32_t num = 86400;
    const int32_t num2 = num / 24;
    double rate = sim->world.desired_world_events_update_rate;
    float num3;

    if (sim->world.net_mode == 1 || (sim->world.net_mode == 0 && sim->world.game_menu))
        return;
    num3 = 1.f + 4.f * sim->world.cloud_alpha;
    if (num3 < 1.f)
        num3 = 1.f;
    if (sim->cloud_bg_active > 0.f) {
        if (sim->cloud_bg_active > 1.f)
            sim->cloud_bg_active -= (float)rate / num3;
        if (sim->cloud_bg_active < 1.f)
            sim->cloud_bg_active = 1.f;
        if (sim->cloud_bg_active == 1.f
            && tr_rng_next_double(&sim->main_rand, 11794u)
                   <= rate / (double)((float)(num2 * 2) * num3))
            sim->cloud_bg_active =
                (float)-tr_rng_next_range(&sim->main_rand, num2 * 4, num * 4, 11795u);
        return;
    }
    if (sim->cloud_bg_active < 0.f) {
        sim->cloud_bg_active += (float)rate * num3;
        if (sim->world.raining)
            sim->cloud_bg_active += (float)(2.0 * rate) * num3;
    }
    if (sim->cloud_bg_active > 0.f)
        sim->cloud_bg_active = 0.f;
    if (sim->cloud_bg_active == 0.f
        && tr_rng_next_double(&sim->main_rand, 11815u)
               <= (double)num3 * rate / (double)(num2 * 12))
        sim->cloud_bg_active = (float)tr_rng_next_range(&sim->main_rand, num2 * 3, num * 2, 11816u);
    else if (sim->world.should_use_storm_music) /* IsItStorming Main.cs:2794 */
        sim->cloud_bg_active = (float)tr_rng_next_range(&sim->main_rand, num2, num2 * 4, 11821u);
}

/* LuminiteClientFrame.BeforeTick, the world steps in client order: the
 * DrawBG cloud reset (Main.cs:55582-55585), the qaStyle 1 block
 * (Gore.goreTime, Liquid.cycles / curMaxLiquid / quickSettle, Main.cs
 * 14655-14684), UpdateWindyDayState (14786), updateCloudLayer (14817) and
 * UpdateWeather once per world event update (14822-14831). */
int tr_tick_client_world_frame(tr_tick_sim_t *sim)
{
    double partial;
    int32_t n, i;
    int rc;

    if (!sim->client_world_frame)
        return TR_TICK_OK;
    if (sim->world.reset_clouds) {
        sim->world.wind_speed_current = sim->world.wind_speed_target;
        sim->world.reset_clouds = 0;
    }
    sim->world.max_dust_to_draw = 6000;
    sim->world.gore_gore_time = 600;
    if (!sim->world.world_gen_gen) {
        int32_t cur = wu_work_i32(sim, TR_WU_FLD_MAX_LIQUID);
        if (sim->world.setting_use_reduced_max_liquids)
            cur = 5000;
        wu_set_work_i32(sim, TR_WU_FLD_CYCLES, 7);
        wu_set_work_i32(sim, TR_WU_FLD_CUR_MAX, cur);
        if (wu_work_bool(sim, TR_WU_FLD_QUICK_SETTLE))
            wu_set_work_i32(sim, TR_WU_FLD_CYCLES, 1);
    }
    tr_tick_update_windy_day_state(sim);
    update_cloud_layer(sim);
    if (sim->world.desired_world_events_update_rate > 0) {
        partial = sim->partial_world_event_updates + sim->world.desired_world_events_update_rate;
        n = (int32_t)partial;
        sim->world.world_event_updates = n;
        sim->partial_world_event_updates = partial - (double)n;
        for (i = 0; i < n; i++) {
            rc = tr_tick_update_weather(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
