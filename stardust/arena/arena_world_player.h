/* arena_world_player.h: the "player" phase (Player.Update for the local
 * player, src/player/player_update.c player_update) with UpdateBiomes
 * (src/player/biomes.c tr_player_update_biomes_ex, persist_scene 0) and
 * UpdateTeleportVisuals (src/player/teleport_visuals.c), plus the
 * tick_in_world.c block between the player and spawn_npc phases.
 *
 * Player.Update aborts at ManageSpecialBiomeVisuals (Player.cs:14188) on
 * the dedicated-server tick, so the body ends after UpdateBiomes like the
 * C port. Writes that are presentation only and never read by the arena
 * tick are left out (listed at each site). Owner: world lane. */
#ifndef TG_ARENA_WORLD_PLAYER_H
#define TG_ARENA_WORLD_PLAYER_H

#include "arena_dev.h"

#ifndef TR_LIQUID_TYPE_MASK
#define TR_LIQUID_TYPE_MASK UINT8_C(0x3f)
#endif

enum {
    TG_BIOME_SHIMMER_THRESHOLD = 300,
    TG_BIOME_CORRUPTION_THRESHOLD = 300,
    TG_BIOME_CRIMSON_THRESHOLD = 300,
    TG_BIOME_HALLOW_THRESHOLD = 125,
    TG_BIOME_JUNGLE_THRESHOLD = 140,
    TG_BIOME_SNOW_THRESHOLD = 1500,
    TG_BIOME_DESERT_THRESHOLD = 1500,
    TG_BIOME_MUSHROOM_THRESHOLD = 100,
    TG_BIOME_METEOR_THRESHOLD = 75,
    TG_BIOME_DUNGEON_THRESHOLD = 250,
    TG_BIOME_GRAVEYARD_THRESHOLD = 28,
    TG_BIOME_GRAVEYARD_MIN = 16,
    TG_BIOME_GRAVEYARD_MAX = 36,
    TG_BIOME_WALL_DUNGEON_CAP = 348,
    TG_TILE_SETS_COUNT = 693
};

TG_HD static inline void tg_bits_set(tr_tick_bits_byte_t *b, int bit, int on)
{
    uint8_t mask = (uint8_t)(1u << bit);
    if (on)
        b->value = (uint8_t)(b->value | mask);
    else
        b->value = (uint8_t)(b->value & (uint8_t)~mask);
}

TG_HD static inline int tg_zone_bit(tr_tick_bits_byte_t z, int bit)
{
    return (z.value & (uint8_t)(1u << bit)) != 0;
}

TG_HD static inline int tg_expert_mode(const tg_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

TG_HD static inline int32_t tg_underworld_layer(const tg_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

TG_HD static inline int tg_ocean_depths(const tg_sim_t *sim, int32_t x, int32_t y)
{
    double ocean;
    /* WorldGen.oceanDepths WorldGen.cs:6132. beachDistance is readonly 380. */
    ocean = (sim->world.world_surface + sim->world.rock_layer) / 2.0 + 40.0;
    if ((double)y > ocean)
        return 0;
    if (x < 380 || x > sim->world.max_tiles_x - 380)
        return 1;
    return 0;
}

/* biomes.c tile_read (type and wall only). */
TG_HD static inline int tg_tile_read_wall(const tg_sim_t *sim, int32_t x, int32_t y, uint16_t *wall_out)
{
    const tr_world_t *w = &sim->tiles.world;
    size_t id;
    if (!w->tile_type || !w->wall_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    *wall_out = tg_rd_wall_type(w, id);
    return 0;
}

/* tg_biome_scene_t: arena_state.h (gen_slim.py). */

/* Per-tile contributions of biomes.c scan_and_export
 * (SceneMetrics.ScanAndExportToMain SceneMetrics.cs:143 +
 * ExportTileCountsToMain SceneMetrics.cs:315). Every term depends only on
 * the tile and on world constants, so the scan is a sum over a rectangle:
 * the host scans tile by tile, the GPU env reads summed-area tables built
 * once from the same function (tg_scene_sat_build). The C port fills
 * per-type counts and then sums count * weight; summing weight per tile
 * gives the same integers. */
enum {
    TG_SC_SHIMMER, TG_SC_ERR_LIQUID, TG_SC_METEOR, TG_SC_27, TG_SC_85, TG_SC_567,
    TG_SC_HOLY, TG_SC_SNOW, TG_SC_MUSHROOM, TG_SC_SAND, TG_SC_DUNGEON, TG_SC_EVIL,
    TG_SC_BLOOD, TG_SC_JUNGLE, TG_SC_WATER_CANDLE, TG_SC_PEACE_CANDLE, TG_SC_SHADOW_CANDLE,
    TG_SC_ERR_BANNER, TG_SC_CAMPFIRE, TG_SC_CAT_BAST, TG_SC_HEART_LANTERN,
    TG_SC_STAR_IN_BOTTLE, TG_SC_N
};

TG_HD static inline void tg_scene_cell_rec(const tg_sim_t *sim, int32_t i, int32_t j, uint16_t type,
                                          tr_liquid_t liq, tr_tile_state_t st, int32_t *ch)
{
    if (!(st.bits & TR_STATE_ACTIVE)) {
        if (liq.amount > 0) {
            uint8_t lt = (uint8_t)(liq.flags & TR_LIQUID_TYPE_MASK);
            if (lt >= 4)
                ch[TG_SC_ERR_LIQUID]++; /* SceneMetrics.cs:158 liquidType */
            else if (lt == 3)
                ch[TG_SC_SHIMMER]++;
        }
        return;
    }
    /* SceneMetrics.cs:164: skip desert-biome sand in ocean depths. */
    if (!(tr_tile_sets_is_desert_biome_sand((int32_t)type) && tg_ocean_depths(sim, i, j))
        && (int32_t)type < TG_TILE_SETS_COUNT) {
        int32_t t = (int32_t)type;
        if (t == 27) ch[TG_SC_27]++;
        if (t == 37) ch[TG_SC_METEOR]++;
        if (t == 85) ch[TG_SC_85]++;
        if (t == 567) ch[TG_SC_567]++;
        ch[TG_SC_HOLY] += tr_tile_sets_hallow_biome(t);
        ch[TG_SC_SNOW] += tr_tile_sets_snow_biome(t);
        ch[TG_SC_MUSHROOM] += tr_tile_sets_mushroom_biome(t);
        ch[TG_SC_SAND] += tr_tile_sets_sand_biome(t);
        ch[TG_SC_DUNGEON] += tr_tile_sets_dungeon_biome(t);
        ch[TG_SC_EVIL] += tr_tile_sets_corrupt_biome(t);
        ch[TG_SC_BLOOD] += tr_tile_sets_crimson_biome(t);
        ch[TG_SC_JUNGLE] += tr_tile_sets_jungle_biome(t);
    }
    /* Frame-dependent flags, biomes.c scene_flag_tile (SceneMetrics.cs:167-180). */
    if ((type == 215 && st.frame_y < 36) || (type == 405 && st.frame_x < 54))
        ch[TG_SC_CAMPFIRE]++;
    if (type == 506 && st.frame_x < 72)
        ch[TG_SC_CAT_BAST]++;
    if (type == 42 && st.frame_y >= 324 && st.frame_y <= 358)
        ch[TG_SC_HEART_LANTERN]++;
    if (type == 42 && st.frame_y >= 252 && st.frame_y <= 286)
        ch[TG_SC_STAR_IN_BOTTLE]++;
    if (type == 49 && st.frame_x < 18)
        ch[TG_SC_WATER_CANDLE]++;
    if (type == 372 && st.frame_x < 18)
        ch[TG_SC_PEACE_CANDLE]++;
    if (type == 646 && st.frame_x < 18)
        ch[TG_SC_SHADOW_CANDLE]++;
    if (type == 91 && (st.frame_x >= 396 || st.frame_y >= 54))
        ch[TG_SC_ERR_BANNER]++; /* SceneMetrics.cs:200 NPCBannerBuff */
}

TG_HD static inline void tg_scene_cell(const tg_sim_t *sim, int32_t i, int32_t j, int32_t *ch)
{
    const tr_world_t *w = &sim->tiles.world;
    size_t id = (size_t)i * (size_t)w->height + (size_t)j;
    tr_liquid_t liq = {0, 0};
    if (w->liquid)
        liq = tg_rd_liquid(w, id);
    tg_scene_cell_rec(sim, i, j, tg_rd_tile_type(w, id), liq, tg_rd_state(w, id), ch);
}

/* Summed-area tables: TG_SC_N planes of (width+1) x (height+1) int32,
 * plane[x * (height + 1) + y] = sum over tiles [0,x) x [0,y). Host only. */
static inline size_t tg_scene_sat_plane(const tr_world_t *w)
{
    return (size_t)(w->width + 1) * (size_t)(w->height + 1);
}

static inline void tg_scene_sat_build(const tg_sim_t *sim, int32_t *sat)
{
    const tr_world_t *w = &sim->tiles.world;
    size_t plane = tg_scene_sat_plane(w);
    size_t H = (size_t)w->height + 1;
    int32_t i, j, c;
    memset(sat, 0, plane * TG_SC_N * sizeof(int32_t));
    for (i = 0; i < w->width; i++) {
        for (j = 0; j < w->height; j++) {
            int32_t ch[TG_SC_N];
            memset(ch, 0, sizeof(ch));
            tg_scene_cell(sim, i, j, ch);
            for (c = 0; c < TG_SC_N; c++) {
                int32_t *p = sat + (size_t)c * plane;
                p[(size_t)(i + 1) * H + (size_t)(j + 1)] = ch[c] + p[(size_t)i * H + (size_t)(j + 1)]
                    + p[(size_t)(i + 1) * H + (size_t)j] - p[(size_t)i * H + (size_t)j];
            }
        }
    }
}

/* WaterfallManager.FindWaterfalls sources that light or draw dust: active
 * half blocks (waterfall.c find_waterfalls; the cloud falls 196 / 460 are
 * sprite-only, skipped by Draw). The list (packed x * 2048 + y, ascending)
 * is built once per world on the host (tg_wf_src_build) and shared; the
 * arena never makes a half block (WorldGen.SlopeTile only clears one), so
 * the list stays a superset. */
static inline int32_t tg_wf_src_build(const tr_world_t *w, int32_t *out)
{
    int32_t n = 0, x, y;
    for (x = 0; x < w->width; x++)
        for (y = 0; y < w->height; y++) {
            const tr_tile_state_t *st = &w->state[(size_t)x * (size_t)w->height + (size_t)y];
            if ((st->bits & TR_STATE_ACTIVE) && (st->bits & TR_STATE_HALF_BLOCK)) {
                if (out)
                    out[n] = x * 2048 + y;
                n++;
            }
        }
    return n;
}

TG_HD static TG_FN int tg_scan_and_export(tg_sim_t *sim, const tg_player_t *p, tg_biome_scene_t *sc)
{
    const tr_world_t *w = &sim->tiles.world;
    float center_x = p->position.x + (float)(p->width / 2);
    float center_y = p->position.y + (float)(p->height / 2);
    int32_t px = tr_f32_to_i32(center_x / 16.0f);
    int32_t py = tr_f32_to_i32(center_y / 16.0f);
    int32_t max_x = sim->world.max_tiles_x;
    int32_t max_y = sim->world.max_tiles_y;
    int32_t left, top, right, bottom, i, j;
    int32_t ch[TG_SC_N];
    int32_t holy;

    memset(sc, 0, sizeof(*sc));
    memset(ch, 0, sizeof(ch));
    left = px - sim->world.buff_scan_area_width / 2;
    top = py - sim->world.buff_scan_area_height / 2;
    right = left + sim->world.buff_scan_area_width;
    bottom = top + sim->world.buff_scan_area_height;
    /* WorldUtils.ClampToWorld WorldUtils.cs:8. */
    left = left < 0 ? 0 : (left > max_x ? max_x : left);
    top = top < 0 ? 0 : (top > max_y ? max_y : top);
    right = right < 0 ? 0 : (right > max_x ? max_x : right);
    bottom = bottom < 0 ? 0 : (bottom > max_y ? max_y : bottom);
    if (!w->tile_type || !w->wall_type || !w->state)
        right = left;
    if (right > w->width)
        right = w->width;
    if (bottom > w->height)
        bottom = w->height;
    if (right > left && bottom > top) {
        if (sim->ck->scene_sat) {
            const int32_t *sat = sim->ck->scene_sat;
            size_t plane = (size_t)(w->width + 1) * (size_t)(w->height + 1);
            size_t H = (size_t)w->height + 1;
            int32_t c;
            for (c = 0; c < TG_SC_N; c++) {
                const int32_t *q = sat + (size_t)c * plane;
                ch[c] = q[(size_t)right * H + (size_t)bottom] - q[(size_t)left * H + (size_t)bottom]
                    - q[(size_t)right * H + (size_t)top] + q[(size_t)left * H + (size_t)top];
            }
            /* The tables are of the shared world: swap in the env's
             * edited tiles inside the rectangle. */
            for (c = 0; c < sim->tiles.n; c++) {
                const tg_tile_ov_t *o = &sim->tiles.e[c];
                int32_t ox = (int32_t)(o->id / (uint32_t)w->height);
                int32_t oy = (int32_t)(o->id % (uint32_t)w->height);
                if (ox >= left && ox < right && oy >= top && oy < bottom) {
                    int32_t old_ch[TG_SC_N], new_ch[TG_SC_N], q2;
                    tr_liquid_t liq = {0, 0};
                    memset(old_ch, 0, sizeof(old_ch));
                    memset(new_ch, 0, sizeof(new_ch));
                    if (w->liquid)
                        liq = w->liquid[o->id];
                    tg_scene_cell_rec(sim, ox, oy, w->tile_type[o->id], liq, w->state[o->id], old_ch);
                    tg_scene_cell_rec(sim, ox, oy, o->tile_type, o->liquid, o->state, new_ch);
                    for (q2 = 0; q2 < TG_SC_N; q2++)
                        ch[q2] += new_ch[q2] - old_ch[q2];
                }
            }
        } else {
            for (i = left; i < right; i++)
                for (j = top; j < bottom; j++)
                    tg_scene_cell(sim, i, j, ch);
        }
    }
    if (ch[TG_SC_ERR_LIQUID])
        return TG_UNPORTED(sim, 158); /* SceneMetrics.cs:158 liquidType */
    if (ch[TG_SC_ERR_BANNER])
        return TG_UNPORTED(sim, 200); /* SceneMetrics.cs:200 NPCBannerBuff */
    sc->shimmer_tiles = ch[TG_SC_SHIMMER];
    sc->meteor_tiles = ch[TG_SC_METEOR];
    sc->snow_tiles = ch[TG_SC_SNOW];
    sc->mushroom_tiles = ch[TG_SC_MUSHROOM];
    sc->sand_tiles = ch[TG_SC_SAND];
    sc->dungeon_tiles = ch[TG_SC_DUNGEON];
    sc->jungle_tiles = ch[TG_SC_JUNGLE];
    sc->water_candle = ch[TG_SC_WATER_CANDLE];
    sc->peace_candle = ch[TG_SC_PEACE_CANDLE];
    sc->shadow_candle = ch[TG_SC_SHADOW_CANDLE];
    sc->has_campfire = ch[TG_SC_CAMPFIRE] > 0;
    sc->has_cat_bast = ch[TG_SC_CAT_BAST] > 0;
    sc->has_heart_lantern = ch[TG_SC_HEART_LANTERN] > 0;
    sc->has_star_in_bottle = ch[TG_SC_STAR_IN_BOTTLE] > 0;
    {
        /* The exported SceneMetrics fields the tick reads: _tileCounts[27]
         * and [85] (Player.cs:21312), _liquidCounts[3] (shimmer); the other
         * per-type counts have no arena reader and are not kept (parity
         * compares these). No banner is in range (fails closed above). */
        tr_tick_scene_metrics_t *sm = &sim->world.scene_metrics;
        sm->tile_counts[27] = ch[TG_SC_27];
        sm->tile_counts[85] = ch[TG_SC_85];
        sm->liquid_counts[3] = ch[TG_SC_SHIMMER];
        memset(sm->npc_banner_buff, 0, sizeof(sm->npc_banner_buff));
        sm->can_play_credits_roll = 0;
        sm->has_banner = 0;
        sm->best_ore = -1;
    }
    if (ch[TG_SC_567] > 0)
        sc->has_garden_gnome = 1;
    sc->graveyard_tiles = ch[TG_SC_85];
    sc->graveyard_tiles -= ch[TG_SC_27] / 2;
    sc->holy_tiles = ch[TG_SC_HOLY];
    sc->evil_tiles = ch[TG_SC_EVIL];
    sc->blood_tiles = ch[TG_SC_BLOOD];
    if (sc->graveyard_tiles < 0) sc->graveyard_tiles = 0;
    if (sc->holy_tiles < 0) sc->holy_tiles = 0;
    if (sc->evil_tiles < 0) sc->evil_tiles = 0;
    if (sc->blood_tiles < 0) sc->blood_tiles = 0;
    holy = sc->holy_tiles;
    sc->holy_tiles -= sc->evil_tiles;
    sc->holy_tiles -= sc->blood_tiles;
    sc->evil_tiles -= holy;
    sc->blood_tiles -= holy;
    if (sc->holy_tiles < 0) sc->holy_tiles = 0;
    if (sc->evil_tiles < 0) sc->evil_tiles = 0;
    if (sc->blood_tiles < 0) sc->blood_tiles = 0;
    return TG_OK;
}

/* biomes.c tr_scene_metrics_lighting_step: LightingEngine's ExportMetrics
 * state (LightingEngine.cs:79-87), called by the client frame's lighting
 * counter (arena_client.h). */
TG_HD static TG_FN int tg_scene_lighting_step(tg_sim_t *sim)
{
    tg_biome_scene_t sc;
    int rc;
    if (sim->world.ded_serv)
        return TG_OK;
#ifdef TG_BENCH_NO_SCAN
    /* Measurement-only build (bench_env cost of the scan); not a tick. */
    return TG_OK;
#endif
    if (sim->players[0].acc_ore_finder)
        return TG_UNPORTED(sim, 84); /* ScanOreFinderData LightingEngine.cs:84 */
    rc = tg_scan_and_export(sim, &sim->players[0], &sc);
    if (rc != TG_OK)
        return rc;
    sim->tgs_scene = sc;
    sim->tgs_scene_valid = 1;
    return TG_OK;
}

TG_HD static TG_FN float tg_get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue Utils.cs:198. */
    if (clamped) {
        if (from < to) {
            if (t < from) return 0.0f;
            if (t > to) return 1.0f;
        } else {
            if (t < to) return 1.0f;
            if (t > from) return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

/* tr_player_update_biomes_ex, persist_scene 0 (Player.UpdateBiomes
 * Player.cs:13973). */
TG_HD static TG_FN int tg_update_biomes(tg_sim_t *sim, tg_player_t *p)
{
    tg_biome_scene_t sc;
    float center_x = p->position.x + (float)(p->width / 2);
    float center_y = p->position.y + (float)(p->height / 2);
    int32_t cx = tr_f32_to_i32(center_x / 16.0f);
    int32_t cy = tr_f32_to_i32(center_y / 16.0f);
    int32_t underworld = tg_underworld_layer(sim);
    uint16_t wall = 0;
    int behind;
    int desert;
    int flag;
    int zone_shimmer;
    float num5 = 1.0f;
    float num6 = 1.0f;
    float num7;
    int32_t i;
    int rc;

    /* biomes.c in_world_tick: the counts of the last persisted scan (the
     * client lighting export, tg_scene_lighting_step), zero before the
     * first one (and always on a dedicated server). */
    if (sim->tgs_scene_valid)
        sc = sim->tgs_scene;
    else
        memset(&sc, 0, sizeof(sc));
    (void)rc;

    tg_bits_set(&p->zone1, 0, 0); /* ZoneDungeon */
    if (sc.dungeon_tiles >= TG_BIOME_DUNGEON_THRESHOLD
        && (double)center_y > sim->world.world_surface * 16.0) {
        int32_t num = tr_f32_to_i32(center_x / 16.0f);
        int32_t num2 = tr_f32_to_i32(center_y / 16.0f);
        if (tg_tile_read_wall(sim, num, num2, &wall) == 0) {
            if ((int32_t)wall < TG_BIOME_WALL_DUNGEON_CAP && sim->world.wall_dungeon[wall])
                tg_bits_set(&p->zone1, 0, 1);
        }
    }

    tg_bits_set(&p->zone4, 5, 0); /* ZoneLihzhardTemple */
    if (tg_tile_read_wall(sim, cx, cy, &wall) == 0 && wall == 87)
        tg_bits_set(&p->zone4, 5, 1);

    /* Framing.GetTileSafely(Center) Player.cs:13990. */
    behind = 0;
    if (tg_tile_read_wall(sim, cx, cy, &wall) == 0 && wall > 0)
        behind = 1;
    p->behind_back_wall = behind ? 1 : 0;

    desert = (p->zone2.value & (1u << 5)) ? 1 : 0;
    if (behind && desert && (double)center_y > sim->world.world_surface) {
        if (tr_wall_sets_conversion_sandstone((int32_t)wall)
            || tr_wall_sets_conversion_hardened_sand((int32_t)wall))
            tg_bits_set(&p->zone2, 7, 1);
    } else {
        tg_bits_set(&p->zone2, 7, 0);
    }
    tg_bits_set(&p->zone4, 1, behind && (wall == 184 || wall == 180));
    tg_bits_set(&p->zone4, 2, behind && (wall == 183 || wall == 178));
    tg_bits_set(&p->zone4, 3, behind && (wall == 108 || wall == 86));
    tg_bits_set(&p->zone4, 4, behind && wall >= 48 && wall <= 53);

    flag = ((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0
            && sim->world.screen_position.y / 16.0f < (float)(sim->world.max_tiles_y - 330 - 100));
    zone_shimmer = (sc.shimmer_tiles >= TG_BIOME_SHIMMER_THRESHOLD && flag) ? 1 : 0;
    tg_bits_set(&p->zone5, 0, zone_shimmer);
    tg_bits_set(&p->zone1, 1, sc.evil_tiles >= TG_BIOME_CORRUPTION_THRESHOLD);
    tg_bits_set(&p->zone1, 6, sc.blood_tiles >= TG_BIOME_CRIMSON_THRESHOLD);
    tg_bits_set(&p->zone1, 2, sc.holy_tiles >= TG_BIOME_HALLOW_THRESHOLD);
    tg_bits_set(&p->zone1, 4, (sc.jungle_tiles >= TG_BIOME_JUNGLE_THRESHOLD
                                && p->position.y / 16.0f < (float)underworld) ? 1 : 0);
    tg_bits_set(&p->zone1, 5, sc.snow_tiles >= TG_BIOME_SNOW_THRESHOLD);
    tg_bits_set(&p->zone2, 5, sc.sand_tiles >= TG_BIOME_DESERT_THRESHOLD);
    tg_bits_set(&p->zone2, 6, sc.mushroom_tiles >= TG_BIOME_MUSHROOM_THRESHOLD);
    tg_bits_set(&p->zone1, 3, sc.meteor_tiles >= TG_BIOME_METEOR_THRESHOLD);
    tg_bits_set(&p->zone1, 7, sc.water_candle > 0);
    tg_bits_set(&p->zone2, 0, sc.peace_candle > 0);
    tg_bits_set(&p->zone4, 7, sc.shadow_candle > 0);
    tg_bits_set(&p->zone4, 6, sc.graveyard_tiles >= TG_BIOME_GRAVEYARD_THRESHOLD);
    {
        /* Player.UpdateGraveyard Player.cs:13917. */
        float lerp = tg_get_lerp_value((float)TG_BIOME_GRAVEYARD_MIN, (float)TG_BIOME_GRAVEYARD_MAX,
                                       (float)sc.graveyard_tiles, 1);
        if (p->grave_immediate_time > 0) {
            p->grave_immediate_time--;
            sim->world.graveyard_visual_intensity = lerp;
        } else if (sim->world.graveyard_visual_intensity < lerp) {
            sim->world.graveyard_visual_intensity += 0.02f;
            if (sim->world.graveyard_visual_intensity > lerp)
                sim->world.graveyard_visual_intensity = lerp;
        } else if (sim->world.graveyard_visual_intensity > lerp) {
            sim->world.graveyard_visual_intensity -= 0.01f;
            if (sim->world.graveyard_visual_intensity < lerp)
                sim->world.graveyard_visual_intensity = lerp;
        }
    }
    if ((p->has_garden_gnome_nearby ? 1 : 0) != sc.has_garden_gnome) {
        p->luck_needs_sync = 1;
        p->has_garden_gnome_nearby = (uint8_t)(sc.has_garden_gnome ? 1 : 0);
    }

    tg_bits_set(&p->zone3, 4, cy > underworld ? 1 : 0);
    tg_bits_set(&p->zone3, 3, (cy <= underworld && (double)cy > sim->world.rock_layer) ? 1 : 0);
    tg_bits_set(&p->zone3, 2, ((double)cy <= sim->world.rock_layer
                               && (double)cy > sim->world.world_surface) ? 1 : 0);
    tg_bits_set(&p->zone3, 1, ((double)cy <= sim->world.world_surface
                               && (double)cy > sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    tg_bits_set(&p->zone3, 0, ((double)cy <= sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    tg_bits_set(&p->zone3, 5, tg_ocean_depths(sim, cx, cy) ? 1 : 0);
    tg_bits_set(&p->zone3, 6, (sim->world.raining && (double)cy <= sim->world.world_surface) ? 1 : 0);
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 13973); /* remixWorld ZoneSandstorm */
    tg_bits_set(&p->zone3, 7, ((double)cy <= sim->world.world_surface
                               && (p->zone2.value & (1u << 5))
                               && !(p->zone3.value & (1u << 5))
                               && sim->world.sandstorm_happening) ? 1 : 0);

    tg_bits_set(&p->zone2, 4, 0); /* ZoneTowerStardust */
    tg_bits_set(&p->zone2, 3, 0); /* ZoneTowerNebula */
    tg_bits_set(&p->zone2, 2, 0); /* ZoneTowerVortex */
    tg_bits_set(&p->zone2, 1, 0); /* ZoneTowerSolar */
    tg_bits_set(&p->zone4, 0, 0); /* ZoneOldOneArmy */
    for (i = 0; i < sim->npc_count; i++) {
        const tg_npc_t *npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        /* Pillars 493/507/422/517 and the DD2 crystal 549 set tower zones. */
        if (npc->type == 493 || npc->type == 507 || npc->type == 422 || npc->type == 517
            || npc->type == 549)
            return TG_UNPORTED(sim, 14050); /* tower / old one's army zones */
    }

    num7 = sim->world.shimmer_alpha;
    /* Player.CanSeeShimmerEffects Player.cs:13956. */
    if (zone_shimmer || p->shimmer_monolith_shader
        || ((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0
            && (sim->world.screen_position.y / 16.0f) < (float)(sim->world.max_tiles_y - 330 - 100)
            && p->shimmering)) {
        num5 *= 1.0f;
        num6 *= 0.7f;
        if (num7 < 1.0f) {
            num7 += 0.025f;
            if (num7 > 1.0f)
                num7 = 1.0f;
        }
        if (num7 >= 0.5f)
            return TG_UNPORTED(sim, 14111); /* shimmerDarken */
    } else if (num7 > 0.0f) {
        return TG_UNPORTED(sim, 14115); /* shimmerAlpha decay */
    }
    sim->world.shimmer_alpha = num7;

    if (sim->world.get_good_world)
        return TG_UNPORTED(sim, 14128); /* getGoodWorld biome light */

    if (num5 != sim->world.player_air_light_decay) {
        if (sim->world.player_air_light_decay >= num5) {
            sim->world.player_air_light_decay -= 0.005f;
            if (sim->world.player_air_light_decay < num5)
                sim->world.player_air_light_decay = num5;
        } else {
            sim->world.player_air_light_decay += 0.005f;
            if (sim->world.player_air_light_decay > num5)
                sim->world.player_air_light_decay = num5;
        }
    }
    if (num6 != sim->world.player_solid_light_decay) {
        if (sim->world.player_solid_light_decay >= num6) {
            sim->world.player_solid_light_decay -= 0.005f;
            if (sim->world.player_solid_light_decay < num6)
                sim->world.player_solid_light_decay = num6;
        } else {
            sim->world.player_solid_light_decay += 0.005f;
            if (sim->world.player_solid_light_decay > num6)
                sim->world.player_solid_light_decay = num6;
        }
    }
    /* ManageSpecialBiomeVisuals Player.cs:14188 aborts Player.Update. */
    return TG_OK;
}

/* DoorOpeningHelper.Update DoorOpeningHelper.cs:205
 * (player_update_full.c tr_player_door_helper_update), in-world ticks.
 * The arena keeps no door list: the scenario's _ongoingOpenDoors is empty
 * and _timeWeCanOpenDoorsUsingVelocityAlone 0, and both stay so until a
 * door opens, which fails closed here (a closed door, tile 10, or a tall
 * gate, 388, in the swept hitbox). */
TG_HD static TG_FN int tg_door_helper_update(tg_sim_t *sim, const tg_player_t *p)
{
    const tr_world_t *w = &sim->tiles.world;
    int32_t num = (p->control_right ? 1 : 0) - (p->control_left ? 1 : 0);
    int32_t hx = tr_f32_to_i32(p->position.x);
    int32_t hy = tr_f32_to_i32(p->position.y);
    float num2 = p->velocity.x;
    float value;
    int32_t num3;
    int32_t ux0, uy0, ux1, uy1, px0, py0, px1, py1, i, j;
    if (num == 0)
        num2 = 0.0f; /* _timeWeCanOpenDoorsUsingVelocityAlone == 0 */
    value = (float)num + num2;
    num3 = (value > 0.0f ? 1 : (value < 0.0f ? -1 : 0)) * tr_f64_to_i32(ceil((double)fabsf(value)));
    if (num == 0)
        num = value > 0.0f ? 1 : (value < 0.0f ? -1 : 0);
    if (num == 0 && p->velocity.x == 0.0f)
        return TG_OK;
    ux0 = hx < hx + num3 ? hx : hx + num3;
    uy0 = hy;
    ux1 = (hx + p->width) > (hx + num3 + p->width) ? (hx + p->width) : (hx + num3 + p->width);
    uy1 = hy + p->height;
    px0 = tr_f32_to_i32((float)ux0 / 16.0f);
    py0 = tr_f32_to_i32((float)uy0 / 16.0f);
    px1 = tr_f32_to_i32((float)ux1 / 16.0f);
    py1 = tr_f32_to_i32((float)uy1 / 16.0f);
    for (i = px0; i <= px1; i++) {
        for (j = py0; j <= py1; j++) {
            uint16_t type;
            if (!tr_worldgen_in_world(i, j, 3, sim->world.max_tiles_x, sim->world.max_tiles_y))
                continue;
            if (i >= w->width || j >= w->height)
                continue;
            type = tg_rd_tile_type(w, tr_tile_id(w, i, j));
            if (type == 388)
                return TG_UNPORTED(sim, 131); /* DoorOpeningHelper.cs:131 tall gate */
            if (type == 10)
                return TG_UNPORTED(sim, 64); /* DoorOpeningHelper.cs:64 TryOpenDoor */
        }
    }
    return TG_OK;
}

/* player_update.c player_update for the local player (slot 0). */
TG_HD static TG_FN int tg_player_update(tg_sim_t *sim, int32_t i)
{
    tg_player_t *p = &sim->players[i];
    float num4;
    float num5;
    int rc;

    if (i != sim->world.my_player)
        return TG_UNPORTED(sim, 20518); /* Player.Update remote slot */
    if (sim->world.dont_starve_world)
        return TG_UNPORTED(sim, 20260);

    p->max_fall_speed = 10.0f;
    p->gravity = sim->world.player_default_gravity;
    sim->world.player_jump_height = 15;
    sim->world.player_jump_speed = 5.01f;
    p->max_run_speed = 3.0f;
    p->run_acceleration = 0.08f;
    p->run_slowdown = 0.2f;
    p->acc_run_speed = p->max_run_speed;
    if (p->mount.active)
        return TG_UNPORTED(sim, 20270); /* mounts (cart onWrongGround, ResizeHitbox boost) */
    /* onWrongGround = false, instantMovementAccumulatedThisFrame = 0:
     * not read on the arena path. */
    p->held_proj = -1;
    if (p->portal_physics_time > 0)
        return TG_UNPORTED(sim, 20275);
    if (p->shimmer_wet || p->shimmering)
        return TG_UNPORTED(sim, 20278);
    if (p->wet) {
        /* Player.cs:20289. */
        if (p->honey_wet) {
            p->gravity = 0.1f;
            p->max_fall_speed = 3.0f;
        } else if (p->merman) {
            p->gravity = 0.3f;
            p->max_fall_speed = 7.0f;
        } else if (p->trident && !p->lava_wet) {
            return TG_UNPORTED(sim, 20298);
        } else {
            p->gravity = 0.2f;
            p->max_fall_speed = 5.0f;
            sim->world.player_jump_height = 30;
            sim->world.player_jump_speed = 6.01f;
        }
    }
    if (p->vortex_debuff)
        p->gravity = 0.0f;
    p->max_fall_speed += 0.01f;

    if (sim->world.map_fullscreen)
        return TG_UNPORTED(sim, 20323);
    if (p->quick_grapple_cooldown > 0)
        p->quick_grapple_cooldown--;
    /* TileObject.objectPreview.Reset, downedDD2EventAnyDifficulty and
     * autoReuseAllWeapons copies (Player.cs:20326-20331) are constant
     * stores the arena tick never reads back. */

    if (sim->world.npc_free_cake)
        return TG_UNPORTED(sim, 20334);
    if (p->emote_time > 0)
        p->emote_time--;
    if (p->ghost_dmg > 0.0f)
        p->ghost_dmg -= 6.6666665f;
    if (p->ghost_dmg < 0.0f)
        p->ghost_dmg = 0.0f;
    if (tg_expert_mode(sim)) {
        if (p->life_steal < 70.0f)
            p->life_steal += 0.5f;
        if (p->life_steal > 70.0f)
            p->life_steal = 70.0f;
    } else {
        if (p->life_steal < 80.0f)
            p->life_steal += 0.6f;
        if (p->life_steal > 80.0f)
            p->life_steal = 80.0f;
    }

    /* ResizeHitbox Player.cs:23806. Mounts fail closed above. */
    if (p->portable_stool_info.is_in_use)
        return TG_UNPORTED(sim, 23809);
    p->position.y += (float)p->height;
    p->height = 42;
    p->position.y -= (float)p->height;

    /* outOfRange / remote section load: local player only. */
    if (p->tank_pet >= 0) {
        if (!p->tank_pet_reset)
            p->tank_pet_reset = 1;
        else
            p->tank_pet = -1;
    }
    /* voidVaultInfo bit 0 cleared (Player.cs:20412): not read by the arena. */
    /* chatOverhead.timeLeft (Player.cs:20416): presentation. */
    if (p->snow_ball_launcher_interaction_cooldown > 0)
        p->snow_ball_launcher_interaction_cooldown--;
    if (p->environment_buff_immunity_timer > 0)
        p->environment_buff_immunity_timer--;
    else
        p->environment_buff_immunity_timer = 0;

    /* UpdateHairDyeDust Player.cs:20222. */
    if (sim->world.net_mode != 2 && !sim->world.game_paused && !p->dead && !p->ghost
        && !p->stoned && !p->frozen && p->hair_dye > 0)
        return TG_UNPORTED(sim, 20224);
    /* UpdateMiscCounter Player.cs:23873. */
    p->misc_counter++;
    if (p->misc_counter >= 300)
        p->misc_counter = 0;

    p->inferno_counter++;
    if (p->inferno_counter >= 180)
        p->inferno_counter = 0;
    p->time_since_last_dash_started++;
    if (p->time_since_last_dash_started >= 300)
        p->time_since_last_dash_started = 300;
    p->frames_left_eligible_for_deadmans_chest_death_achievement--;
    if (p->frames_left_eligible_for_deadmans_chest_death_achievement < 0)
        p->frames_left_eligible_for_deadmans_chest_death_achievement = 0;
    if (p->titanium_storm_cooldown > 0)
        p->titanium_storm_cooldown--;
    if (p->star_cloak_cooldown > 0)
        return TG_UNPORTED(sim, 20444);
    p->time_since_last_immune_get++;
    if (p->time_since_last_immune_get >= 10000)
        p->time_since_last_immune_get = 10000;

    num4 = (float)sim->world.max_tiles_x / 4200.0f;
    num4 *= num4;
    num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                   / (sim->world.world_surface / 6.0));
    if (sim->world.remix_world)
        return TG_UNPORTED(sim, 20452); /* remixWorld gravity scale */
    if ((double)num5 < 0.25)
        num5 = 0.25f;
    if (num5 > 1.0f)
        num5 = 1.0f;
    p->gravity *= num5;
    p->max_regen_delay = (1.0f - (float)p->stat_mana / (float)p->stat_mana_max2) * 60.0f * 4.0f + 45.0f;
    p->max_regen_delay *= 0.7f;

    /* UpdateSocialShadow Player.cs:13842 (player_update.c): shadowDirection
     * is read by Player.Update (player_update_full.c, a shield's offset);
     * shadowPos / Rotation / Origin and the count are presentation. */
    p->shadow_direction[2] = p->shadow_direction[1];
    p->shadow_direction[1] = p->shadow_direction[0];
    p->shadow_direction[0] = p->direction;

    /* UpdateTeleportVisuals Player.cs:13869. Styles 0/1 draw Next(100) and
     * write a culled dust slot (checkpoint only); the draw is kept. */
    if (p->teleport_time > 0.0f) {
        if (p->teleport_style == 0) {
            int32_t roll = tr_rng_next_max(&sim->main_rand, 100, 13875u);
            if ((float)roll <= 100.0f * p->teleport_time * 2.0f)
                return TG_UNPORTED(sim, 13876); /* NewDust cull / dust slot */
        } else if (p->teleport_style == 1) {
            int32_t roll = tr_rng_next_max(&sim->main_rand, 100, 13883u);
            if ((float)roll <= 100.0f * p->teleport_time)
                return TG_UNPORTED(sim, 13884);
        } else if (p->teleport_style == 2 || p->teleport_style == 3) {
            p->teleport_time = 0.005f;
        } else if (p->teleport_style == 4 || p->teleport_style == 9) {
            return TG_UNPORTED(sim, 13896);
        }
        p->teleport_time -= 0.005f;
    }
    p->who_am_i = i;
    if (sim->world.dd2_event_ongoing)
        return TG_UNPORTED(sim, 20490);
    /* doorHelper.Update Player.cs:20494 (in-world ticks). */
    rc = tg_door_helper_update(sim, p);
    if (rc)
        return rc;
    if (p->run_sound_delay > 0)
        p->run_sound_delay--;
    if (p->attack_cd > 0)
        p->attack_cd--;
    if (p->item_animation == 0)
        p->attack_cd = 0;
    if (p->potion_delay > 0)
        p->potion_delay--;
    rc = tg_update_biomes(sim, p);
    if (rc)
        return rc;
    /* ManageSpecialBiomeVisuals throws; ignoreErrors aborts Update. */
    return TG_OK;
}

/* tr_tick_phase_run(sim, "player"): Player.Update for each active player. */
TG_HD static TG_FN int tg_world_phase_player(tg_sim_t *sim)
{
    int32_t i;
    int rc;
    for (i = 0; i < sim->player_count; i++) {
        if (!sim->players[i].active)
            continue;
        rc = tg_player_update(sim, i);
        if (rc)
            return rc;
    }
    return TG_OK;
}

/* tick_in_world.c 196-286 (Player.cs 21187-21264), player_update_abort 0.
 * shaderObstruction / stormShaderObstruction, lastChest, extraAccessory
 * and the potion/restoration/mushroom delay copies are not read on the
 * arena path. RevengeManager._gameTime lives in the checkpoint only. */
TG_HD static TG_FN int tg_world_phase_after_player(tg_sim_t *sim)
{
    int32_t s = sim->world.my_player;
    if (s >= 0 && s < sim->player_count) {
        tg_player_t *p = &sim->players[s];
        int32_t tx = tr_f32_to_i32(((float)sim->world.mouse_x + sim->world.screen_position.x) / 16.0f);
        int32_t ty = tr_f32_to_i32(((float)sim->world.mouse_y + sim->world.screen_position.y) / 16.0f);
        int32_t hi;
        if (p->grav_dir == -1.0f)
            ty = tr_f32_to_i32((sim->world.screen_position.y + (float)sim->world.screen_height
                                - (float)sim->world.mouse_y) / 16.0f);
        if (tx >= sim->world.max_tiles_x - 5)
            tx = sim->world.max_tiles_x - 5;
        if (ty >= sim->world.max_tiles_y - 5)
            ty = sim->world.max_tiles_y - 5;
        if (tx < 5)
            tx = 5;
        if (ty < 5)
            ty = 5;
        sim->world.player_tile_target_x = tx;
        sim->world.player_tile_target_y = ty;
        /* Player.UpdateImmunity Player.cs:16041. */
        if (p->immune) {
            p->immune_time--;
            if (p->immune_time <= 0) {
                p->immune = 0;
                p->immune_no_blink = 0;
            }
            if (p->immune_no_blink) {
                p->immune_alpha = 0;
            } else {
                p->immune_alpha += p->immune_alpha_direction * 50;
                if (p->immune_alpha <= 50)
                    p->immune_alpha_direction = 1;
                else if (p->immune_alpha >= 205)
                    p->immune_alpha_direction = -1;
            }
        } else {
            p->immune_alpha = 0;
        }
        for (hi = 0; hi < 5; hi++)
            if (p->hurt_cooldowns[hi] > 0)
                p->hurt_cooldowns[hi]--;
        /* Player.cs 21244-21254. */
        if (p->petal_timer > 0)
            p->petal_timer--;
        if (p->shadow_dodge_timer > 0)
            p->shadow_dodge_timer--;
        if (p->bone_glove_timer > 0)
            p->bone_glove_timer--;
        if (p->crystal_leaf_cooldown > 0)
            p->crystal_leaf_cooldown--;
    }
    sim->world.game_update_count++;
    return TG_OK;
}

#endif
