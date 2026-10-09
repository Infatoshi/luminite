/* arena_host.cpp: the slim arena tick on the host, behind a C API, for the
 * parity harness (parity.c). Same headers the GPU env compiles. */
#include "arena_core.h"

extern "C" {
int tg_host_tick(tg_sim_t *sim, const int32_t *act) { return tg_tick(sim, act); }
void tg_host_bind_tiles(tg_sim_t *sim) { tg_bind_tiles(sim, sim->ck); }
void tg_host_observe(const tg_sim_t *sim, float *obs, float *info) { tg_observe(sim, obs, info, 0, 0, 0); }
void tg_host_seed(tg_sim_t *sim, int32_t seed) { tr_rng_stream_seed(&sim->main_rand, seed); }
int tg_host_obs_dim(void) { return TG_OBS; }
/* Draw-site trace: on resets and starts it, get copies up to cap sites. */
void tg_host_trace(int on) { g_tg_rng_trace.on = on; g_tg_rng_trace.n = 0; }
int tg_host_trace_get(uint32_t *buf, int cap)
{
    int n = g_tg_rng_trace.n < cap ? g_tg_rng_trace.n : cap;
    memcpy(buf, g_tg_rng_trace.site, (size_t)n * sizeof(uint32_t));
    return n;
}
}

/* One phase of the arena tick, for the parity harness phase mode. Ids
 * follow tg_run_in_world: 0 apply action, 1 player, 2 after player,
 * 3 spawn, 4 before npcs, 5 npc slot, 6 projectile slot, 7 before items,
 * 8 item slot, 9 time, 10 world, 11 invasion, 12 item check + grab,
 * 13 locomotion + critter despawn. */
extern "C" int tg_host_phase(tg_sim_t *sim, int phase, int32_t slot, const int32_t *a)
{
    switch (phase) {
    case 0: {
        tg_action_t act;
        int rc;
        tg_make_action(sim, a, &act);
        rc = tr_client_frame_before_tick(sim, 0);
        if (rc)
            return rc;
        tg_apply_action(sim, &act);
        tr_client_frame_after_action(sim, act.use, 0);
        return TG_OK;
    }
    case 1: return tg_phase_player(sim);
    case 2: return sim->player_update_full ? tg_phase_full_tail(sim) : tg_phase_after_player(sim);
    case 3: {
        int rc = tg_phase_spawn(sim);
        if (rc == TG_OK)
            tg_despawn_critters(sim);
        return rc;
    }
    case 4: return tg_phase_before_npcs(sim);
    case 5: return tg_phase_npc(sim, slot);
    case 6: return tg_phase_projectile(sim, slot);
    case 7: return tg_phase_before_items(sim);
    case 8: return tg_phase_item(sim, slot);
    case 9: {
        int rc = tg_dust_update(sim);
        return rc ? rc : tg_phase_time(sim);
    }
    case 10: return tg_phase_world(sim);
    case 11: return tg_phase_invasion(sim);
    case 12: {
        tg_player_t *p = &sim->players[0];
        int rc;
        if (!p->active || sim->player_update_full)
            return TG_OK;
        if (p->control_use_item || p->item_animation > 0 || sim->world.mouse_x != 0
            || sim->world.mouse_y != 0) {
            rc = tg_item_check(sim, 0);
            if (rc)
                return rc;
        }
        return tg_grab_items(sim, 0);
    }
    case 13: {
        int32_t q;
        if (sim->player_update_full)
            tg_fence(sim);
        else
            tg_locomotion(sim);
        sim->players[0].is_controlled_by_film = 0;
        for (q = 0; q < sim->npc_count; q++)
            if (sim->npcs[q].active && sim->npcs[q].catch_item > 0)
                sim->npcs[q].active = 0;
        sim->world.ded_serv = sim->client.on ? 0 : 1;
        sim->world.net_mode = 0;
        sim->world.game_menu = 0;
        sim->world.my_player = 0;
        return TG_OK;
    }
    }
    return TG_ERR_UNPORTED;
}

#ifdef TG_LIGHT_OBS
/* The pixel observation (arena_obs_px.h) and the light map it reads
 * (arena_light.h) for parity.c's light check. Returns 0, or 1 for an
 * unported tile light. */
static tr_light_vec3_t g_px_colors[TR_LIGHT_CAP_CELLS];
static uint8_t g_px_mask[TR_LIGHT_CAP_CELLS];
extern "C" int tg_host_obs_px(const tg_sim_t *sim, float *out)
{
    return tg_obs_px(sim, g_px_colors, g_px_mask, out);
}
/* The light at (x, y) of the map the last tg_host_obs_px computed. */
extern "C" void tg_host_light_at(const tg_sim_t *sim, int32_t x, int32_t y, float *rgb)
{
    tr_light_vec3_t c = tg_light_get_color(sim, g_px_colors, x, y);
    rgb[0] = c.x;
    rgb[1] = c.y;
    rgb[2] = c.z;
}
#endif
