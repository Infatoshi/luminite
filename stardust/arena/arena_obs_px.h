/* arena_obs_px.h: a low-resolution pixel observation (TG_LIGHT_OBS builds).
 *
 * TG_PX_W x TG_PX_H tiles centred on the player's centre tile, one cell per
 * tile, TG_PX_C channels, each scaled by the light the client would draw the
 * tile with (the light map, Lighting.GetColor, as of the last Present;
 * arena_light.h computes it into colors):
 *   0  luminance: (r + g + b) / 3 of the light colour, capped at 1;
 *   1  tile id: (type + 1) / 700 for an active, unactuated tile, times
 *      the luminance (0 for air);
 *   2  wall: 1 when the cell has a wall, times the luminance.
 * Row-major (y, x), channel last. The same function over the real tick's
 * light map is parity.c real_obs_px; the two must agree bit for bit. */
#ifndef TG_ARENA_OBS_PX_H
#define TG_ARENA_OBS_PX_H

#ifdef TG_LIGHT_OBS

enum { TG_PX_W = 64, TG_PX_H = 36, TG_PX_C = 3, TG_PX_N = TG_PX_W * TG_PX_H * TG_PX_C };

/* One observation cell (column i, row j of the window), TG_PX_C floats. */
TG_HD static void tg_obs_px_cell(const tg_sim_t *sim, const tr_light_vec3_t *colors, int32_t i,
                                 int32_t j, float *o)
{
    const tg_player_t *p = &sim->players[0];
    const tr_world_t *w = &sim->tiles.world;
    int32_t cx = tr_f32_to_i32((p->position.x + (float)p->width * 0.5f) / 16.0f);
    int32_t cy = tr_f32_to_i32((p->position.y + (float)p->height * 0.5f) / 16.0f);
    int32_t x = cx - TG_PX_W / 2 + i;
    int32_t y = cy - TG_PX_H / 2 + j;
    tr_light_vec3_t c = tg_light_get_color(sim, colors, x, y);
    float lum = (c.x + c.y + c.z) / 3.0f;
    float tile = 0.0f;
    float wall = 0.0f;
    if (lum > 1.0f)
        lum = 1.0f;
    if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
        size_t id = tr_tile_id(w, x, y);
        uint32_t bits = tg_rd_state(w, id).bits;
        if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED))
            tile = (float)(tg_rd_tile_type(w, id) + 1) / 700.0f;
        if (tg_rd_wall_type(w, id) != 0)
            wall = 1.0f;
    }
    o[0] = lum;
    o[1] = tile * lum;
    o[2] = wall * lum;
}

/* The observation, one thread; colors and mask are TR_LIGHT_CAP_CELLS
 * scratch. Returns 0, or 1 for an unported tile light. */
TG_HD static int tg_obs_px(const tg_sim_t *sim, tr_light_vec3_t *colors, uint8_t *mask, float *out)
{
    int32_t i, j;
    if (tg_light_compute(sim, colors, mask))
        return 1;
    for (j = 0; j < TG_PX_H; j++)
        for (i = 0; i < TG_PX_W; i++)
            tg_obs_px_cell(sim, colors, i, j, out + ((size_t)j * TG_PX_W + (size_t)i) * TG_PX_C);
    return 0;
}

#endif
#endif
