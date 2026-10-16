/* arena_obs_px.h: a low-resolution pixel observation (TG_LIGHT_OBS builds).
 *
 * TG_PX_W x TG_PX_H tiles centred on the player's centre tile, one cell per
 * tile, TG_PX_C channels, row-major (y, x), channel last:
 *   0  light: 0.44 x luminance of the light map cell (Lighting.GetColor as
 *      of the last Present, arena_light.h), (r + g + b) / 3, capped at 1.
 *      0.44 is the client lane's fit of drawn frame luminance to the map
 *      (sky draws about 0.45, not 1.0);
 *   1  tile id: type + 1 of an active, unactuated tile, 0 for air (an id to
 *      embed, not scaled by light);
 *   2  wall id: wall type, 0 for none;
 *   3  hostile NPCs: the largest life / lifeMax of an active, non-friendly
 *      NPC whose hitbox covers the tile, 0 for none;
 *   4  friendly projectiles: 1 where an active friendly projectile's hitbox
 *      covers the tile;
 *   5  hostile projectiles: the same for hostile ones;
 *   6  player: 1 where the player's hitbox covers the tile.
 * The same function over the real tick is parity.c real_obs_px; the two
 * must agree bit for bit. */
#ifndef TG_ARENA_OBS_PX_H
#define TG_ARENA_OBS_PX_H

#ifdef TG_LIGHT_OBS

enum { TG_PX_W = 64, TG_PX_H = 36, TG_PX_C = 7, TG_PX_N = TG_PX_W * TG_PX_H * TG_PX_C };

/* A hitbox covers tile (x, y): it overlaps [16x, 16x + 16) x [16y, 16y + 16). */
TG_HD static inline int tg_px_covers(float px, float py, int32_t w, int32_t h, int32_t x, int32_t y)
{
    float tx = (float)(x * 16), ty = (float)(y * 16);
    return px < tx + 16.0f && px + (float)w > tx && py < ty + 16.0f && py + (float)h > ty;
}

/* One observation cell (column i, row j of the window), TG_PX_C floats. */
TG_HD static TG_FN void tg_obs_px_cell(const tg_sim_t *sim, const tr_light_vec3_t *colors, int32_t i,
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
    float tile = 0.0f, wall = 0.0f, npc = 0.0f, fproj = 0.0f, hproj = 0.0f, plr = 0.0f;
    int32_t k;
    if (lum > 1.0f)
        lum = 1.0f;
    if (x >= 0 && y >= 0 && x < w->width && y < w->height) {
        size_t id = tr_tile_id(w, x, y);
        uint32_t bits = tg_rd_state(w, id).bits;
        if ((bits & TR_STATE_ACTIVE) && !(bits & TR_STATE_ACTUATED))
            tile = (float)(tg_rd_tile_type(w, id) + 1);
        wall = (float)tg_rd_wall_type(w, id);
    }
    for (k = 0; k < sim->npc_count; k++) {
        const tg_npc_t *n = &sim->npcs[k];
        if (n->active && !n->friendly && n->life_max > 0
            && tg_px_covers(n->position.x, n->position.y, n->width, n->height, x, y)) {
            float f = (float)n->life / (float)n->life_max;
            if (f > npc)
                npc = f;
        }
    }
    for (k = 0; k < sim->projectile_count; k++) {
        const tg_projectile_t *q = &sim->projectiles[k];
        if (q->active && tg_px_covers(q->position.x, q->position.y, q->width, q->height, x, y)) {
            if (q->friendly)
                fproj = 1.0f;
            if (q->hostile)
                hproj = 1.0f;
        }
    }
    if (tg_px_covers(p->position.x, p->position.y, p->width, p->height, x, y))
        plr = 1.0f;
    o[0] = 0.44f * lum;
    o[1] = tile;
    o[2] = wall;
    o[3] = npc;
    o[4] = fproj;
    o[5] = hproj;
    o[6] = plr;
}

/* The observation, one thread; colors and mask are TR_LIGHT_CAP_CELLS
 * scratch. Returns 0, or 1 for an unported tile light. */
TG_HD static TG_FN int tg_obs_px(const tg_sim_t *sim, tr_light_vec3_t *colors, uint8_t *mask, float *out)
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
