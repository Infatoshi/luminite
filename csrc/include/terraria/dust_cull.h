#ifndef TERRARIA_DUST_CULL_H
#define TERRARIA_DUST_CULL_H

/* Dust.NewDust's early returns (Dust.cs 146-165): gameMenu, gamePaused,
 * WorldGen.gen, netMode 2, then the screen rectangle inflated by
 * 400 * (1 - dCount) against a 10x10 box at Position. A culled call returns
 * 6000 before any Main.rand draw. Sites that skip the dust body must call
 * tr_dust_require_culled: the screen moves (far respawn, client camera), so
 * an on-screen dust there fails closed instead of silently skipping RNG. */

#include "terraria/tick_sim.h"
#include "terraria/numeric.h"

static inline int tr_dust_culled(const tr_tick_sim_t *sim, float x, float y)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t vx;
    int32_t vy;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return 1;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(x);
    vy = tr_f32_to_i32(y);
    return !(rx < vx + 10 && vx < rx + rw && ry < vy + 10 && vy < ry + rh);
}

static inline int tr_dust_require_culled(tr_tick_sim_t *sim, float x, float y,
                                         const char *site)
{
    if (tr_dust_culled(sim, x, y))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED on-screen Dust.NewDust %s", site);
}

/* Conservative form for sites that never compute the dust positions: every
 * NewDust the site makes lies within margin pixels of the entity box
 * (x, y, w, h). If that grown box misses the cull rectangle, every dust is
 * culled; otherwise fail closed. */
static inline int tr_dust_require_culled_near(tr_tick_sim_t *sim, float x, float y,
                                              int32_t w, int32_t h, int32_t margin,
                                              const char *site)
{
    int32_t num;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t bx;
    int32_t by;
    int32_t bw;
    int32_t bh;

    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    bx = tr_f32_to_i32(x) - margin;
    by = tr_f32_to_i32(y) - margin;
    bw = w + 2 * margin + 10;
    bh = h + 2 * margin + 10;
    if (!(rx < bx + bw && bx < rx + rw && ry < by + bh && by < ry + rh))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED on-screen Dust.NewDust %s", site);
}

#endif
