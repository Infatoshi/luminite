/* arena_light.h: the client's light map on demand (TG_LIGHT_OBS builds).
 *
 * LightingEngine runs a 4-state cycle on the client frame (client_frame.c
 * process_area): Scan fills the working map from the tiles
 * (TileLightScanner.ExportTo), Blur applies the per-frame lights and blurs
 * it (LightMap.Blur), Present makes it the active map that GetColor reads.
 * Nothing the slim simulates reads the map, so the tick only records what
 * those states read: a Scan records its area, scanner seed, the world values
 * and the env's tile edits (tg_light_scan_t); a Blur records the decays, the
 * map's seed and the per-frame lights (tg_light_blur_t). tg_light_compute
 * rebuilds the active map from the two records with the same lifted code
 * (gen_device.py: get_tile_light / tile_mask, map_blur / blur_line), so it
 * equals the real map cell for cell (parity_light checks it every tick).
 *
 * Window plus margin. LightMap.BlurLine carries a value along a line,
 * multiplying it per tile by at most max(decayAir 0.91 x 1.03 night vision,
 * water 1.02 x 0.91 x 0.99) = 0.9373, and stops once it is below 0.0185. A
 * value v therefore reaches at most ceil(ln(0.0185 / v) / ln(0.9373))
 * tiles along the sweeps (all four sweeps of both passes together), which is
 * 62 tiles for v = 1, 73 for v = 2. With the observation's 64x36 window on
 * the player, window plus margin reaches past the lit area (131x113 tiles
 * around the screen) on every side, so the margin is the whole working
 * area: the observation computes the whole map, and only reads the window.
 */
#ifndef TG_ARENA_LIGHT_H
#define TG_ARENA_LIGHT_H

#ifdef TG_LIGHT_OBS

/* Strip 0088 seeds (light.c LT_SCANNER_SEED / LT_MAP_SEED). */
#define TG_LT_SCANNER_SEED UINT64_C(0x4C554D4C)
#define TG_LT_MAP_SEED UINT64_C(0x4C554D4D)

/* light.c tr_light_reset: both maps 203x203 and zero, the seeds. */
TG_HD static inline void tr_light_reset(tg_sim_t *sim)
{
    tg_light_t *L = &sim->light;
    int k;
    memset(L, 0, sizeof(*L));
    for (k = 0; k < 2; k++) {
        L->scan[k].zero = 1;
        L->map_w[k] = 203;
        L->map_h[k] = 203;
        L->map_pad[k] = 0;
        tr_fast_random_init_u64(&L->map_random[k], TG_LT_MAP_SEED);
    }
    tr_fast_random_init_u64(&L->scanner_random, TG_LT_SCANNER_SEED);
    L->global_brightness = 1.2f;
}

/* light.c tr_light_clear: both maps' arrays and the per-frame list. */
TG_HD static inline void tr_light_clear(tg_sim_t *sim)
{
    tg_light_t *L = &sim->light;
    L->scan[0].zero = 1;
    L->scan[1].zero = 1;
    L->presented = 0;
    L->per_frame_count = 0;
}

/* light.c draw_invisible_walls (Main.ShouldShowInvisibleWalls). */
TG_HD static inline int tg_light_draw_invisible_walls(const tg_sim_t *sim)
{
    return sim->players[sim->world.my_player].can_see_invisible_blocks != 0;
}

/* light.c tr_light_scan (LightingEngine.ProcessScan): the working map's size
 * and seed advance as there; the scan itself is recorded. */
TG_HD static inline int tr_light_scan(tg_sim_t *sim, int32_t ax, int32_t ay, int32_t aw, int32_t ah)
{
    tg_light_t *L = &sim->light;
    int32_t m = 1 - L->active;
    tg_light_scan_t *sn = &L->scan[m];
    const tg_world_t *g = &sim->world;
    int32_t k;
    if ((int64_t)(aw + 1) * (int64_t)(ah + 1) > TR_LIGHT_CAP_CELLS || aw < 0 || ah < 0)
        return TG_UNPORTED(sim, 990010u); /* light area over the map capacity */
    L->map_w[m] = aw;
    L->map_h[m] = ah;
    L->map_pad[m] = 18;
    tr_fast_random_next_seed(&L->scanner_random);
    sn->light.scanner_random = L->scanner_random;
    sn->ax = ax;
    sn->ay = ay;
    sn->aw = aw;
    sn->ah = ah;
    sn->zero = 0;
    sn->draw_invisible_walls = tg_light_draw_invisible_walls(sim);
    sn->world.max_tiles_y = g->max_tiles_y;
    sn->world.world_surface = g->world_surface;
    sn->world.time = g->time;
    sn->world.day_time = g->day_time;
    sn->world.raining = g->raining;
    sn->world.mouse_text_color = g->mouse_text_color;
    sn->world.global_time_wrapped_hourly = g->global_time_wrapped_hourly;
    for (k = 0; k < 15; k++)
        sn->world.liquid_alpha[k] = g->liquid_alpha[k];
    sn->world.tile_color = g->tile_color;
    sn->world.demon_torch = g->demon_torch;
    sn->world.disco_r = g->disco_r;
    sn->world.disco_g = g->disco_g;
    sn->world.disco_b = g->disco_b;
    sn->world.sundial_cooldown = g->sundial_cooldown;
    sn->world.moondial_cooldown = g->moondial_cooldown;
    sn->world.shimmer_darken = g->shimmer_darken;
    sn->world.cage_frames = g->cage_frames;
    /* The tiles as of this scan: the shared world plus the edits so far. */
    sn->tiles.world = sim->tiles.world;
    sn->tiles.tile_pack = NULL;
    sn->tiles.n = sim->tiles.n;
    sn->tiles.overflow = 0;
    for (k = 0; k < sim->tiles.n; k++)
        sn->tiles.e[k] = sim->tiles.e[k];
    return TG_OK;
}

/* light.c tr_light_blur_present (ProcessBlur + Present): the decays, the
 * map seed and the per-frame lights are recorded; the map seed and the
 * active index advance as there. */
TG_HD static inline int tr_light_blur_present(tg_sim_t *sim)
{
    tg_light_t *L = &sim->light;
    int32_t m = 1 - L->active;
    tg_light_blur_t *b = &L->blur;
    tr_light_map_t hdr;
    int32_t k;
    memset(&hdr, 0, sizeof(hdr));
    tgl_light::update_light_decay(sim, &hdr);
    b->width = L->map_w[m];
    b->height = L->map_h[m];
    b->non_visible_padding = L->map_pad[m];
    if ((int64_t)b->width * (int64_t)b->height > TR_LIGHT_CAP_CELLS)
        return TG_UNPORTED(sim, 990011u); /* blur of a map never scanned */
    b->decay_air = hdr.decay_air;
    b->decay_solid = hdr.decay_solid;
    b->decay_water = hdr.decay_water;
    b->decay_honey = hdr.decay_honey;
    b->random = L->map_random[m];
    b->ax = sim->client.working_area.x;
    b->ay = sim->client.working_area.y;
    b->aw = sim->client.working_area.w;
    b->ah = sim->client.working_area.h;
    b->count = L->per_frame_count;
    for (k = 0; k < L->per_frame_count; k++)
        b->lights[k] = L->per_frame[k];
    L->per_frame_count = 0;
    tr_fast_random_next_seed(&L->map_random[m]); /* map_blur's NextSeed */
    L->active = m;
    L->presented = 1;
    return TG_OK;
}

/* The active map, the light.c way, into colors / mask (TR_LIGHT_CAP_CELLS
 * each). The parts are separate so the GPU can run them across a block. */

/* One cell of the Scan (light.c tr_light_scan's loop body); k is the cell
 * index (column-major, height ah). Returns 0, or 1 for a tile light the
 * port does not have (LT_UNIMP). */
TG_HD static inline int tg_light_scan_cell(const tg_light_t *L, int32_t k, tr_light_vec3_t *colors,
                                           uint8_t *mask)
{
    const tg_light_scan_t *sn = &L->scan[L->active];
    int32_t i, j;
    tgl_light_px::lt_scan_t s;
    tr_light_vec3_t c;
    if (sn->zero) {
        colors[k].x = colors[k].y = colors[k].z = 0.0f;
        mask[k] = TR_LIGHT_MASK_NONE;
        return 0;
    }
    i = sn->ax + k / sn->ah;
    j = sn->ay + k % sn->ah;
    if (!wu_in_world(&sn->tiles.world, i, j, 1)) {
        colors[k].x = colors[k].y = colors[k].z = 0.0f;
        mask[k] = TR_LIGHT_MASK_NONE;
        return 0;
    }
    memset(&s, 0, sizeof(s));
    s.sim = (tg_light_scan_t *)sn;
    s.w = &sn->tiles.world;
    s.g = (tg_light_world_t *)&sn->world;
    s.draw_invisible_walls = sn->draw_invisible_walls;
    {
        size_t id = tr_tile_id(s.w, i, j);
        mask[k] = (uint8_t)tgl_light_px::tile_mask(&s, id);
        tgl_light_px::get_tile_light(&s, id, i, j, &c);
    }
    colors[k] = c;
    return s.unimp ? 1 : 0;
}

/* The number of scan cells (aw x ah; the scan's extra row is overwritten
 * by the next column's first cell, or lands past the map). */
TG_HD static inline int32_t tg_light_scan_cells(const tg_light_t *L)
{
    const tg_light_scan_t *sn = &L->scan[L->active];
    if (sn->zero)
        return L->blur.width * L->blur.height;
    return sn->aw * sn->ah;
}

/* The Blur state's map header over the scratch arrays. */
TG_HD static inline void tg_light_map(const tg_light_t *L, tr_light_vec3_t *colors, uint8_t *mask,
                                      tr_light_map_t *m)
{
    const tg_light_blur_t *b = &L->blur;
    m->colors = colors;
    m->mask = mask;
    m->width = b->width;
    m->height = b->height;
    m->non_visible_padding = b->non_visible_padding;
    m->decay_air = b->decay_air;
    m->decay_solid = b->decay_solid;
    m->decay_water = b->decay_water;
    m->decay_honey = b->decay_honey;
    m->random = b->random;
}

/* ApplyPerFrameLights (light.c tr_light_blur_present). */
TG_HD static inline void tg_light_apply_lights(const tg_light_t *L, tr_light_map_t *m)
{
    const tg_light_blur_t *b = &L->blur;
    int32_t k;
    for (k = 0; k < b->count; k++) {
        int32_t px = b->lights[k].x, py = b->lights[k].y;
        if (px >= b->ax && px < b->ax + b->aw && py >= b->ay && py < b->ay + b->ah) {
            tr_light_vec3_t *c = &m->colors[(px - b->ax) * m->height + (py - b->ay)];
            tr_light_vec3_t v = b->lights[k].c;
            if (c->x > v.x) v.x = c->x;
            if (c->y > v.y) v.y = c->y;
            if (c->z > v.z) v.z = c->z;
            *c = v;
        }
    }
}

/* The whole active map, one thread. Returns 0, or 1 for an unported tile
 * light. With nothing presented the map is all 0 and nothing is written. */
TG_HD static TG_FN int tg_light_compute(const tg_sim_t *sim, tr_light_vec3_t *colors, uint8_t *mask)
{
    const tg_light_t *L = &sim->light;
    tr_light_map_t m;
    int32_t k, n;
    if (!L->presented)
        return 0;
    n = tg_light_scan_cells(L);
    for (k = 0; k < n; k++)
        if (tg_light_scan_cell(L, k, colors, mask))
            return 1;
    tg_light_map(L, colors, mask, &m);
    tg_light_apply_lights(L, &m);
    tgl_light::map_blur(&m);
    return 0;
}

/* light.c tr_light_get_color (LightingEngine.GetColor) on a computed map. */
TG_HD static inline tr_light_vec3_t tg_light_get_color(const tg_sim_t *sim, const tr_light_vec3_t *colors,
                                                       int32_t x, int32_t y)
{
    const tr_client_rect_t a = sim->client.active_area;
    tr_light_vec3_t z = {0.0f, 0.0f, 0.0f};
    if (!sim->light.presented || !(x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h))
        return z;
    return colors[(x - a.x) * sim->light.blur.height + (y - a.y)];
}

#endif
#endif
