#define _POSIX_C_SOURCE 200809L

/* The 0083 client frame's light map (include/terraria/light.h).
 *
 * Sources, tModLoader 1.4.4.9 with strips 0088 (seeds) and 0089:
 *   Graphics/Light/LightingEngine.cs   ProcessScan, ProcessBlur, Present,
 *                                      UpdateLightDecay, ApplyPerFrameLights
 *   Graphics/Light/TileLightScanner.cs ExportTo, GetTileMask, GetTileLight and
 *                                      its Apply* parts (wall and tile parts in
 *                                      light_tiles.inc, tools/light)
 *   Graphics/Light/LightMap.cs         SetSize, Blur, BlurPass, BlurLine
 *   Lighting.cs                        AddLight, GetColor, Brightness,
 *                                      GetSubLight, UpdateGlobalBrightness
 *   ID/TorchID.cs                      TorchColor
 * The oracle (0089) runs ExportTo on one thread, so a column's last row
 * (j == area.Bottom, index x * h + h) lands in row 0 of the next column
 * before that column writes its own row 0: every cell keeps its own value. */
#include "terraria/light.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tick_sim.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "world_update_priv.h"

typedef tr_light_vec3_t lt_vec3;

/* Strip 0088 (LuminiteTickHarness.SeedTapeGenerators): FastRandom(0x4C554D4C
 * 'LUML') for the scanner, FastRandom(0x4C554D4D 'LUMM') for both maps. */
#define LT_SCANNER_SEED UINT64_C(0x4C554D4C)
#define LT_MAP_SEED UINT64_C(0x4C554D4D)

static void map_init(tr_light_map_t *m)
{
    /* LightMap() LightMap.cs:41-51: 203x203, default decays. */
    m->width = 203;
    m->height = 203;
    m->non_visible_padding = 0;
    m->decay_air = 0.91f;
    m->decay_solid = 0.56f;
    m->decay_water.x = 0.88f * 0.91f;
    m->decay_water.y = 0.96f * 0.91f;
    m->decay_water.z = 1.015f * 0.91f;
    m->decay_honey.x = 0.75f * 0.91f;
    m->decay_honey.y = 0.7f * 0.91f;
    m->decay_honey.z = 0.6f * 0.91f;
}

static uint8_t s_tile_flags[TR_TILE_SETS_COUNT];
static uint8_t s_wall_light[TR_WALL_SETS_COUNT];
static int s_lt_tables_ready = 0;

enum {
    LT_TF_BLOCK_LIGHT = 1u << 0,
    LT_TF_NO_SUN_LIGHT = 1u << 1,
    LT_TF_ALLOW_WATER_LIGHT = 1u << 2
};

static void lt_init_tables(void)
{
    int32_t i;
    if (s_lt_tables_ready)
        return;
    for (i = 0; i < TR_TILE_SETS_COUNT; i++) {
        uint8_t f = 0;
        if (tr_tile_sets_main_tile_block_light(i))
            f |= LT_TF_BLOCK_LIGHT;
        if (tr_tile_sets_main_tile_no_sun_light(i))
            f |= LT_TF_NO_SUN_LIGHT;
        if (tr_tile_sets_allow_light_in_water(i))
            f |= LT_TF_ALLOW_WATER_LIGHT;
        s_tile_flags[i] = f;
    }
    for (i = 0; i < TR_WALL_SETS_COUNT; i++)
        s_wall_light[i] = tr_wall_sets_main_wall_light(i) ? 1u : 0u;
    s_lt_tables_ready = 1;
}

static inline uint8_t lt_tile_flags(int32_t id)
{
    return (uint32_t)id < (uint32_t)TR_TILE_SETS_COUNT ? s_tile_flags[id] : 0u;
}

static inline int lt_wall_light(int32_t id)
{
    return (uint32_t)id < (uint32_t)TR_WALL_SETS_COUNT ? (int)s_wall_light[id] : 0;
}

void tr_light_reset(tr_tick_sim_t *sim)
{
    tr_light_t *L = &sim->light;
    FILE *log = L->log;
    int32_t level = L->log_level;
    lt_init_tables();
    memset(L->maps, 0, sizeof(L->maps));
    map_init(&L->maps[0]);
    map_init(&L->maps[1]);
    tr_fast_random_init_u64(&L->maps[0].random, LT_MAP_SEED);
    tr_fast_random_init_u64(&L->maps[1].random, LT_MAP_SEED);
    tr_fast_random_init_u64(&L->scanner_random, LT_SCANNER_SEED);
    L->active = 0;
    L->per_frame_count = 0;
    L->global_brightness = 1.2f;
    L->log = log;
    L->log_level = level;
}

void tr_light_clear(tr_tick_sim_t *sim)
{
    /* LightingEngine.Clear: both maps' whole arrays and the per-frame list. */
    tr_light_t *L = &sim->light;
    int k;
    for (k = 0; k < 2; k++) {
        memset(L->maps[k].colors, 0, sizeof(L->maps[k].colors));
        memset(L->maps[k].mask, 0, sizeof(L->maps[k].mask));
        L->maps[k].blur_pending = 0;
    }
    L->per_frame_count = 0;
}

/* --- tile accessors for light_tiles.inc ------------------------------- */

typedef struct {
    tr_tick_sim_t *sim;
    const tr_world_t *w;
    tr_tick_world_t *g;
    int draw_invisible_walls;
    int rng_ready;
    float surf_r, surf_g, surf_b, surf_avg, surf_shimmer;
    float hell_num4;
    const char *unimp;
    wu_tile_t t;  /* the cell being scanned, read once (wu_load) */
} lt_scan_t;

#define MW (s->g)
#define LT_TYPE ((int32_t)s->t.type)
#define LT_WALL ((int32_t)s->t.wall)
#define LT_FX ((int32_t)s->t.st.frame_x)
#define LT_FY ((int32_t)s->t.st.frame_y)
#define LT_FY_AT(tx, ty) ((int32_t)s->w->state[tr_tile_id(s->w, (tx), (ty))].frame_y)
#define LT_ACTIVE ((s->t.st.bits & TR_STATE_ACTIVE) != 0)
#define LT_INVIS_BLOCK ((s->t.vis & TR_VIS_TILE_INVISIBLE) != 0)
#define LT_TCOLOR ((int32_t)((s->t.st.bits >> 3) & 31u))
#define LT_UNIMP(msg) do { if (!s->unimp) s->unimp = (msg); return; } while (0)

static inline int lt_light_blocked(const lt_scan_t *s, size_t id)
{
    (void)id;
    /* TileLightScanner.LightIsBlocked TileLightScanner.cs:122-131. */
    if (LT_ACTIVE && (lt_tile_flags(LT_TYPE) & LT_TF_BLOCK_LIGHT) != 0) {
        if (LT_INVIS_BLOCK)
            return s->draw_invisible_walls;
        return 1;
    }
    return 0;
}

static inline int lt_lazy_rng_next_range(lt_scan_t *s, tr_fast_random_t *r,
                                         int32_t lo, int32_t hi,
                                         int32_t x, int32_t y)
{
    if (!s->rng_ready) {
        *r = tr_fast_random_with_modifier_xy(&s->sim->light.scanner_random, x, y);
        s->rng_ready = 1;
    }
    return tr_fast_random_next_range(r, lo, hi);
}

static void lt_torch_color(const lt_scan_t *s, int32_t id, float *r, float *g, float *b)
{
    tr_light_torch_color(s->sim, id, r, g, b);
}

static void lt_hsl_to_rgb(float h, float sat, float l, lt_vec3 *out)
{
    tr_light_hsl_to_rgb(h, sat, l, out);
}

static void apply_wall_light(lt_scan_t *s, size_t id, int32_t x, int32_t y,
                             tr_fast_random_t *localRandom, lt_vec3 *lightColor);
static void apply_tile_light(lt_scan_t *s, size_t id, int32_t x, int32_t y,
                             tr_fast_random_t *localRandom, lt_vec3 *lightColor);

#define LT_BODY_WALL
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wfloat-conversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#endif
#define tr_fast_random_next_range(r, lo, hi) lt_lazy_rng_next_range(s, (r), (lo), (hi), x, y)
#include "light_tiles.inc"
#undef tr_fast_random_next_range
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* --- surface, hell and liquid light ----------------------------------- */

static int tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_liq(w, x, y);
}

static inline void apply_surface_light(lt_scan_t *s, size_t id, int32_t x, int32_t y, lt_vec3 *lc)
{
    /* TileLightScanner.ApplySurfaceLight TileLightScanner.cs:2233-2330. */
    const tr_world_t *w = s->w;
    tr_tick_world_t *g = s->g;
    float num = 0.f, num2 = 0.f, num3 = 0.f;
    float num4 = s->surf_r;
    float num5 = s->surf_g;
    float num6 = s->surf_b;
    float num7 = s->surf_avg;
    int active = LT_ACTIVE;
    int32_t type = LT_TYPE;
    uint8_t tf = active ? lt_tile_flags(type) : 0u;
    int32_t wall = LT_WALL;
    uint32_t bits = s->t.st.bits;
    int half = (bits & TR_STATE_HALF_BLOCK) != 0;
    int slope = (int)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    int inv_block = LT_INVIS_BLOCK;
    int inv_wall = (s->t.vis & TR_VIS_WALL_INVISIBLE) != 0;
    int liquid = s->t.liq.amount;
    int wall_lit = lt_wall_light(wall) || wall == 73 || wall == 227
        || (inv_wall && !s->draw_invisible_walls);
    (void)id;
    if (active && (tf & LT_TF_ALLOW_WATER_LIGHT) != 0) {
        if (lc->x < num7 && wall_lit) {
            num = num4;
            num2 = num5;
            num3 = num6;
        }
    } else if (lc->x < num7 && wall_lit
               && (!active || (tf & LT_TF_NO_SUN_LIGHT) == 0
                   || ((slope != 0 || half || (inv_block && !s->draw_invisible_walls))
                       && tile_liquid(w, x, y - 1) == 0 && tile_liquid(w, x, y + 1) == 0
                       && tile_liquid(w, x - 1, y) == 0 && tile_liquid(w, x + 1, y) == 0))) {
        if (liquid < 200) {
            if (!half || tile_liquid(w, x, y - 1) < 200) {
                num = num4;
                num2 = num5;
                num3 = num6;
            }
        } else if (g->liquid_alpha[13] > 0.f) {
            /* TileLightScanner.cs:2260-2264: Main.rand.NextFloat() while drawing,
             * the client frame's cosmetic stream (the oracle's draw step runs on
             * LuminiteClientFrame.Cosmetic; strip 0089 keeps the scan on one
             * thread, so the draws come in scan order). */
            num3 = num6 * 0.175f * (1.f + (float)tr_rng_next_double(&s->sim->client.cosmetic, 2264u) * 0.13f)
                   * g->liquid_alpha[13];
        }
    }
    if ((!active || half || (tf & LT_TF_NO_SUN_LIGHT) == 0)
        && ((wall >= 88 && wall <= 93) || wall == 241) && liquid < 255) {
        int32_t num8 = wall - 88;
        num = num4;
        num2 = num5;
        num3 = num6;
        if (wall == 241)
            num8 = 6;
        switch (num8) {
        case 0: num *= 0.9f; num2 *= 0.15f; num3 *= 0.9f; break;
        case 1: num *= 0.9f; num2 *= 0.9f; num3 *= 0.15f; break;
        case 2: num *= 0.15f; num2 *= 0.15f; num3 *= 0.9f; break;
        case 3: num *= 0.15f; num2 *= 0.9f; num3 *= 0.15f; break;
        case 4: num *= 0.9f; num2 *= 0.15f; num3 *= 0.15f; break;
        case 5: {
            float num9 = 0.2f;
            float num10 = 0.7f - num9;
            num *= num10 + (float)g->disco_r / 255.f * num9;
            num2 *= num10 + (float)g->disco_g / 255.f * num9;
            num3 *= num10 + (float)g->disco_b / 255.f * num9;
            break;
        }
        case 6: num *= 0.9f; num2 *= 0.5f; num3 *= 0.f; break;
        default: break;
        }
    }
    if (num != 0.f || num2 != 0.f || num3 != 0.f) {
        float num11 = s->surf_shimmer;
        num *= num11;
        num2 *= num11;
        num3 *= num11;
        if (lc->x < num) lc->x = num;
        if (lc->y < num2) lc->y = num2;
        if (lc->z < num3) lc->z = num3;
    }
}

static void apply_hell_light(lt_scan_t *s, size_t id, int32_t x, int32_t y, lt_vec3 *lc)
{
    /* TileLightScanner.ApplyHellLight TileLightScanner.cs:2332-2393. */
    const tr_world_t *w = s->w;
    tr_tick_world_t *g = s->g;
    float num = 0.f, num2 = 0.f, num3 = 0.f;
    float num4 = s->hell_num4;
    int active = LT_ACTIVE;
    int32_t type = LT_TYPE;
    uint8_t tf = active ? lt_tile_flags(type) : 0u;
    int32_t wall = LT_WALL;
    uint32_t bits = s->t.st.bits;
    int half = (bits & TR_STATE_HALF_BLOCK) != 0;
    int slope = (int)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    int inv_wall = (s->t.vis & TR_VIS_WALL_INVISIBLE) != 0;
    int liquid = s->t.liq.amount;
    (void)id;
    if (lc->x < num4
        && (lt_wall_light(wall) || wall == 73 || wall == 227 || (inv_wall && !s->draw_invisible_walls))
        && liquid < 200 && (!half || tile_liquid(w, x, y - 1) < 200)
        && (!active || (tf & LT_TF_NO_SUN_LIGHT) == 0
            || ((slope != 0 || half) && tile_liquid(w, x, y - 1) == 0 && tile_liquid(w, x, y + 1) == 0
                && tile_liquid(w, x - 1, y) == 0 && tile_liquid(w, x + 1, y) == 0))) {
        num = num4;
        num2 = num4 * 0.6f;
        num3 = num4 * 0.2f;
    }
    if ((!active || half || (tf & LT_TF_NO_SUN_LIGHT) == 0) && wall >= 88 && wall <= 93 && liquid < 255) {
        num = num4;
        num2 = num4 * 0.6f;
        num3 = num4 * 0.2f;
        switch (wall) {
        case 88: num *= 0.9f; num2 *= 0.15f; num3 *= 0.9f; break;
        case 89: num *= 0.9f; num2 *= 0.9f; num3 *= 0.15f; break;
        case 90: num *= 0.15f; num2 *= 0.15f; num3 *= 0.9f; break;
        case 91: num *= 0.15f; num2 *= 0.9f; num3 *= 0.15f; break;
        case 92: num *= 0.9f; num2 *= 0.15f; num3 *= 0.15f; break;
        case 93: {
            float num5 = 0.2f;
            float num6 = 0.7f - num5;
            num *= num6 + (float)g->disco_r / 255.f * num5;
            num2 *= num6 + (float)g->disco_g / 255.f * num5;
            num3 *= num6 + (float)g->disco_b / 255.f * num5;
            break;
        }
        default: break;
        }
    }
    if (lc->x < num) lc->x = num;
    if (lc->y < num2) lc->y = num2;
    if (lc->z < num3) lc->z = num3;
}

static inline void apply_liquid_light(lt_scan_t *s, size_t id, lt_vec3 *lc)
{
    /* TileLightScanner.ApplyLiquidLight TileLightScanner.cs:84-120. */
    tr_tick_world_t *g = s->g;
    int t = s->t.liq.flags & TR_LIQUID_TYPE_MASK;
    if (s->t.liq.amount <= 0)
        return;
    if (t == 1) {
        float num = 0.55f;
        num += (float)(270 - (int)g->mouse_text_color) / 900.f;
        if (lc->x < num) lc->x = num;
        if (lc->y < num) lc->y = num * 0.6f;
        if (lc->z < num) lc->z = num * 0.2f;
    } else if (t == 3) {
        float num2 = 0.7f;
        float num3 = 0.7f;
        num2 += (float)(270 - (int)g->mouse_text_color) / 900.f;
        num3 += (float)(270 - (int)g->mouse_text_color) / 125.f;
        if (lc->x < num2) lc->x = num2 * 0.6f;
        if (lc->y < num3) lc->y = num3 * 0.25f;
        if (lc->z < num2) lc->z = num2 * 0.9f;
    }
}

static inline int tile_mask(const lt_scan_t *s, size_t id)
{
    /* TileLightScanner.GetTileMask TileLightScanner.cs:57-69. */
    uint32_t bits = s->t.st.bits;
    int slope = (int)((bits & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    int t = s->t.liq.flags & TR_LIQUID_TYPE_MASK;
    if (lt_light_blocked(s, id) && s->t.type != 131 && (bits & TR_STATE_ACTUATED) == 0 && slope == 0)
        return TR_LIGHT_MASK_SOLID;
    if (t != 1 && s->t.liq.amount > 128) {
        if (t != 2)
            return TR_LIGHT_MASK_WATER;
        return TR_LIGHT_MASK_HONEY;
    }
    return TR_LIGHT_MASK_NONE;
}

static inline void get_tile_light(lt_scan_t *s, size_t id, int32_t x, int32_t y, lt_vec3 *out)
{
    /* TileLightScanner.GetTileLight TileLightScanner.cs:71-82. */
    tr_fast_random_t localRandom;
    s->rng_ready = 0;
    out->x = out->y = out->z = 0.f;
    if (y <= (int32_t)s->g->world_surface)
        apply_surface_light(s, id, x, y, out);
    else if (y > s->g->max_tiles_y - 200)
        apply_hell_light(s, id, x, y, out);
    if (LT_WALL != 0)
        apply_wall_light(s, id, x, y, &localRandom, out);
    if (LT_ACTIVE)
        apply_tile_light(s, id, x, y, &localRandom, out);
    if (s->t.liq.amount > 0)
        apply_liquid_light(s, id, out);
}

static int draw_invisible_walls(const tr_tick_sim_t *sim)
{
    /* Main.ShouldShowInvisibleWalls Main.cs:50309-50315. */
    /* SceneMetrics.EchoMonolith is a VisualScanArea auto-property the port does
     * not compute (src/player/biomes.c); without an Echo monolith on screen it
     * is false. */
    return sim->players[sim->world.my_player].can_see_invisible_blocks != 0;
}

enum { LT_RUN = 16 };

int tr_light_scan(tr_tick_sim_t *sim, int32_t ax, int32_t ay, int32_t aw, int32_t ah)
{
    /* LightingEngine.ProcessScan LightingEngine.cs:108-119 (area already
     * inflated by 28): SetSize, NonVisiblePadding 18, scanner Update (NextSeed),
     * ExportTo. */
    tr_light_t *L = &sim->light;
    tr_light_map_t *m = &L->maps[1 - L->active];
    lt_scan_t s;
    int32_t i, j;
    if ((int64_t)(aw + 1) * (int64_t)(ah + 1) > TR_LIGHT_CAP_CELLS || aw < 0 || ah < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED light area %dx%d over the map capacity", (int)aw, (int)ah);
    m->blur_pending = 0;
    m->width = aw;
    m->height = ah;
    m->non_visible_padding = 18;
    tr_fast_random_next_seed(&L->scanner_random);
    lt_init_tables();
    memset(&s, 0, sizeof(s));
    s.sim = sim;
    s.w = wu_wc(sim);
    s.g = &sim->world;
    s.draw_invisible_walls = draw_invisible_walls(sim);
    s.surf_r = (float)s.g->tile_color.r / 255.f;
    s.surf_g = (float)s.g->tile_color.g / 255.f;
    s.surf_b = (float)s.g->tile_color.b / 255.f;
    s.surf_avg = (s.surf_r + s.surf_g + s.surf_b) / 3.f;
    s.surf_shimmer = 1.f - s.g->shimmer_darken;
    if (ay + ah > s.g->max_tiles_y - 200)
        s.hell_num4 = 0.55f + (float)sin((double)(s.g->global_time_wrapped_hourly * 2.f)) * 0.08f;
    for (i = ax; i < ax + aw; i++) {
        /* The column in runs of LT_RUN cells: the in-world tiles of a run
         * (rows 1 .. height - 2 of an in-world column) are read first. */
        int col_in = wu_in_world(s.w, i, 1, 1);
        size_t col_base = col_in ? tr_tile_id(s.w, i, 0) : 0;
        size_t col_idx = (size_t)(i - ax) * (size_t)ah;
        int32_t j0;
        for (j0 = ay; j0 <= ay + ah; j0 += LT_RUN) {
            int32_t j1 = j0 + LT_RUN <= ay + ah + 1 ? j0 + LT_RUN : ay + ah + 1;
            int32_t lo = j0 > 1 ? j0 : 1;
            int32_t hi = j1 < s.w->height - 1 ? j1 : s.w->height - 1;
            wu_tile_t run[LT_RUN];
            if (col_in && lo < hi)
                wu_load_run(s.w, col_base + (size_t)lo, hi - lo, run);
            if (col_in && lo == j0 && hi == j1) {
                for (j = j0; j < j1; j++) {
                    size_t idx = col_idx + (size_t)(j - ay);
                    size_t id = col_base + (size_t)j;
                    lt_vec3 c;
                    s.t = run[j - lo];
                    m->mask[idx] = (uint8_t)tile_mask(&s, id);
                    get_tile_light(&s, id, i, j, &c);
                    if (s.unimp)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "%s at %d,%d",
                                                s.unimp, (int)i, (int)j);
                    m->colors[idx] = c;
                }
            } else {
                for (j = j0; j < j1; j++) {
                    size_t idx = col_idx + (size_t)(j - ay);
                    lt_vec3 c;
                    if (!wu_in_world(s.w, i, j, 1)) {
                        /* IsTileNullOrTouchingNull: tiles are never null in tModLoader. */
                        m->mask[idx] = TR_LIGHT_MASK_NONE;
                        m->colors[idx].x = m->colors[idx].y = m->colors[idx].z = 0.f;
                        continue;
                    }
                    {
                        size_t id = col_base + (size_t)j;
                        s.t = run[j - lo];
                        m->mask[idx] = (uint8_t)tile_mask(&s, id);
                        get_tile_light(&s, id, i, j, &c);
                        if (s.unimp)
                            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED, "%s at %d,%d",
                                                    s.unimp, (int)i, (int)j);
                        m->colors[idx] = c;
                    }
                }
            }
        }
    }
    return TR_TICK_OK;
}

/* --- blur --------------------------------------------------------------- */

static void update_light_decay(tr_tick_sim_t *sim, tr_light_map_t *m)
{
    /* LightingEngine.UpdateLightDecay LightingEngine.cs:133-213 (no mods:
     * WaterStylesLoader.LightColorMultiplier and ModifyLightingBrightness
     * leave the values). */
    const tr_tick_world_t *g = &sim->world;
    const tr_tick_player_t *p = &sim->players[g->my_player];
    float wx = 0.f, wy = 0.f, wz = 0.f;
    int set = 1;
    m->decay_air = 0.91f;
    m->decay_solid = 0.56f;
    m->decay_honey.x = 0.75f * 0.91f;
    m->decay_honey.y = 0.7f * 0.91f;
    m->decay_honey.z = 0.6f * 0.91f;
    switch (g->water_style) {
    case 0: case 1: case 7: case 8: wx = 0.88f; wy = 0.96f; wz = 1.015f; break;
    case 2: wx = 0.94f; wy = 0.85f; wz = 1.01f; break;
    case 3: wx = 0.84f; wy = 0.95f; wz = 1.015f; break;
    case 4: wx = 0.9f; wy = 0.86f; wz = 1.01f; break;
    case 5: wx = 0.84f; wy = 0.99f; wz = 1.01f; break;
    case 6: wx = 0.83f; wy = 0.93f; wz = 0.98f; break;
    case 9: wx = 1.f; wy = 0.88f; wz = 0.84f; break;
    case 10: wx = 0.83f; wy = 1.f; wz = 1.f; break;
    case 12: wx = 0.95f; wy = 0.98f; wz = 0.85f; break;
    case 13: wx = 0.9f; wy = 1.f; wz = 1.02f; break;
    default: set = 0; break;
    }
    if (set) {
        m->decay_water.x = wx * 0.91f;
        m->decay_water.y = wy * 0.91f;
        m->decay_water.z = wz * 0.91f;
    }
    if (p->night_vision) { m->decay_air *= 1.03f; m->decay_solid *= 1.03f; }
    if (p->blind) { m->decay_air *= 0.95f; m->decay_solid *= 0.95f; }
    if (p->blackout) { m->decay_air *= 0.85f; m->decay_solid *= 0.85f; }
    if (p->headcovered) { m->decay_air *= 0.85f; m->decay_solid *= 0.85f; }
    /* Player.airLightDecay / solidLightDecay are 1 (Player.cs:2147-2148),
     * and the loader's throughAir/throughSolid are 1. */
    m->decay_air *= 1.f;
    m->decay_solid *= 1.f;
}

static void blur_line(tr_light_map_t *m, int32_t start, int32_t end, int32_t stride)
{
    /* LightMap.BlurLine LightMap.cs:96-179. */
    lt_vec3 z = { 0.f, 0.f, 0.f };
    int fx = 0, fy = 0, fz = 0;
    int32_t i;
    for (i = start; i != end + stride; i += stride) {
        lt_vec3 *c = &m->colors[i];
        if (z.x < c->x) { z.x = c->x; fx = 0; }
        else if (!fx) { if (z.x < 0.0185f) fx = 1; else c->x = z.x; }
        if (z.y < c->y) { z.y = c->y; fy = 0; }
        else if (!fy) { if (z.y < 0.0185f) fy = 1; else c->y = z.y; }
        if (z.z < c->z) { z.z = c->z; fz = 0; }
        else if (!fz) { if (z.z < 0.0185f) fz = 1; else c->z = z.z; }
        if (fx && fz && fy)
            continue;
        switch (m->mask[i]) {
        case TR_LIGHT_MASK_NONE:
            if (!fx) z.x *= m->decay_air;
            if (!fy) z.y *= m->decay_air;
            if (!fz) z.z *= m->decay_air;
            break;
        case TR_LIGHT_MASK_SOLID:
            if (!fx) z.x *= m->decay_solid;
            if (!fy) z.y *= m->decay_solid;
            if (!fz) z.z *= m->decay_solid;
            break;
        case TR_LIGHT_MASK_WATER: {
            tr_fast_random_t r = tr_fast_random_with_modifier_u64(&m->random, (uint64_t)(int64_t)i);
            float num = (float)tr_fast_random_next_range(&r, 98, 100) / 100.f;
            if (!fx) z.x *= m->decay_water.x * num;
            if (!fy) z.y *= m->decay_water.y * num;
            if (!fz) z.z *= m->decay_water.z * num;
            break;
        }
        case TR_LIGHT_MASK_HONEY:
            if (!fx) z.x *= m->decay_honey.x;
            if (!fy) z.y *= m->decay_honey.y;
            if (!fz) z.z *= m->decay_honey.z;
            break;
        default:
            break;
        }
    }
}

static void map_blur(tr_light_map_t *m)
{
    /* LightMap.Blur LightMap.cs:72-94: two passes, then NextSeed. */
    int pass;
    int32_t W = m->width, H = m->height, P = m->non_visible_padding;
    for (pass = 0; pass < 2; pass++) {
        int32_t j, i;
        for (j = 0; j < W; j++) {
            blur_line(m, j * H + 0, j * H + (H - 1 - P), 1);
            blur_line(m, j * H + (H - 1), j * H + P, -1);
        }
        for (i = 0; i < H; i++) {
            blur_line(m, 0 * H + i, (W - 1 - P) * H + i, H);
            blur_line(m, (W - 1) * H + i, P * H + i, -H);
        }
    }
    tr_fast_random_next_seed(&m->random);
}

static int light_log_map(tr_tick_sim_t *sim, char stage, const tr_client_rect_t *a,
                         const tr_light_map_t *m, int with_mask);

static void map_blur_pending(tr_light_map_t *m)
{
    tr_fast_random_t after;
    if (!m->blur_pending)
        return;
    after = m->random;
    m->random = m->blur_random;
    map_blur(m);
    m->random = after;
    m->blur_pending = 0;
}
static int light_log_lights(tr_tick_sim_t *sim);

int tr_light_blur_present(tr_tick_sim_t *sim)
{
    /* LightingEngine.ProcessBlur + Present (LightingEngine.cs L126-L137) and
     * ApplyPerFrameLights (LightingEngine.cs L221-L239). */
    tr_light_t *L = &sim->light;
    tr_light_map_t *m = &L->maps[1 - L->active];
    const tr_client_rect_t a = sim->client.working_area;
    const tr_light_per_frame_t *pf =
        (const tr_light_per_frame_t *)sim->pool_ptr[TR_LIGHT_POOL_PER_FRAME];
    int32_t k;
    update_light_decay(sim, m);
    if (L->per_frame_count > 0
        && (!pf || sim->pool_size[TR_LIGHT_POOL_PER_FRAME] / sizeof(*pf) < (size_t)L->per_frame_count))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "per-frame lights pool missing for %d entries",
                                (int)L->per_frame_count);
    if (L->log && L->log_level >= 2 && light_log_lights(sim) != TR_TICK_OK)
        return TR_TICK_ERR_STATE;
    for (k = 0; k < L->per_frame_count; k++) {
        int32_t px = pf[k].x, py = pf[k].y;
        if (px >= a.x && px < a.x + a.w && py >= a.y && py < a.y + a.h) {
            lt_vec3 *c = &m->colors[(px - a.x) * m->height + (py - a.y)];
            lt_vec3 v = pf[k].c;
            /* Vector3.Max(ref value2, ref value): componentwise. */
            if (c->x > v.x) v.x = c->x;
            if (c->y > v.y) v.y = c->y;
            if (c->z > v.z) v.z = c->z;
            *c = v;
        }
    }
    L->per_frame_count = 0;
    /* map_blur(m), deferred to the first read (map_blur_pending): only its
     * NextSeed is a side effect, and it has no inputs a later step changes
     * before the next scan of this map overwrites it. */
    m->blur_random = m->random;
    tr_fast_random_next_seed(&m->random);
    m->blur_pending = 1;
    L->active = 1 - L->active;
    return TR_TICK_OK;
}

/* --- per-frame lights ---------------------------------------------------- */

static int push_light(tr_tick_sim_t *sim, int32_t i, int32_t j, float r, float g, float b)
{
    /* LightingEngine.AddLight (LightingEngine.cs L44-L49): appends to
     * _perFrameLights (List<PerFrameLight>, LightingEngine.cs L35). */
    tr_light_t *L = &sim->light;
    tr_light_per_frame_t *pf;
    size_t cap;
    if (!sim->client.on || sim->rl_skip_light)
        return TR_TICK_OK;
    pf = (tr_light_per_frame_t *)sim->pool_ptr[TR_LIGHT_POOL_PER_FRAME];
    cap = pf ? sim->pool_size[TR_LIGHT_POOL_PER_FRAME] / sizeof(*pf) : 0;
    if ((size_t)L->per_frame_count >= cap) {
        size_t new_cap = cap ? cap * 2u : (size_t)TR_LIGHT_PER_FRAME_INIT;
        if (new_cap <= (size_t)L->per_frame_count || new_cap > (size_t)INT32_MAX / sizeof(*pf))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "per-frame lights capacity overflow (%d)",
                                    (int)L->per_frame_count);
        pf = (tr_light_per_frame_t *)tr_tick_sim_pool_grow(
            sim, TR_LIGHT_POOL_PER_FRAME, new_cap * sizeof(*pf));
        if (!pf)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "out of memory growing per-frame lights to %zu", new_cap);
    }
    pf[L->per_frame_count].x = i;
    pf[L->per_frame_count].y = j;
    pf[L->per_frame_count].c.x = r;
    pf[L->per_frame_count].c.y = g;
    pf[L->per_frame_count].c.z = b;
    L->per_frame_count++;
    return TR_TICK_OK;
}

int tr_light_add(tr_tick_sim_t *sim, int32_t i, int32_t j, float r, float g, float b)
{
    /* Lighting.AddLight(int, int, float, float, float) Lighting.cs:173-180. */
    if (sim->world.game_paused || sim->world.net_mode == 2)
        return TR_TICK_OK;
    return push_light(sim, i, j, r, g, b);
}

int tr_light_add_pos(tr_tick_sim_t *sim, float px, float py, float r, float g, float b)
{
    /* Lighting.AddLight(Vector2, float, float, float): (int)(position / 16f). */
    return tr_light_add(sim, (int32_t)(px / 16.f), (int32_t)(py / 16.f), r, g, b);
}

int tr_light_add_center(tr_tick_sim_t *sim, float px, float py, int32_t w, int32_t h, float r,
                        float g, float b)
{
    return tr_light_add_pos(sim, px + (float)(w / 2), py + (float)(h / 2), r, g, b);
}

int tr_light_add_torch(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t torch_id, float amount)
{
    /* Lighting.AddLight(int, int, int torchID, float) Lighting.cs:150-154: no
     * paused / server test. */
    float r, g, b;
    tr_light_torch_color(sim, torch_id, &r, &g, &b);
    return push_light(sim, i, j, r * amount, g * amount, b * amount);
}

void tr_light_torch_color(const tr_tick_sim_t *sim, int32_t id, float *r, float *g, float *b)
{
    /* TorchID.TorchColor and TorchID.Initialize (TorchID.cs:131-162). */
    static const float k[24][3] = {
        { 1.f, 0.95f, 0.8f }, { 0.f, 0.1f, 1.3f }, { 1.f, 0.1f, 0.1f }, { 0.f, 1.f, 0.1f },
        { 0.9f, 0.f, 0.9f }, { 1.4f, 1.4f, 1.4f }, { 0.9f, 0.9f, 0.f }, { 0.f, 0.f, 0.f },
        { 1.f, 1.6f, 0.5f }, { 0.75f, 0.85f, 1.4f }, { 1.f, 0.5f, 0.f }, { 1.4f, 1.4f, 0.7f },
        { 0.75f, 1.3499999f, 1.5f }, { 0.95f, 0.75f, 1.3f }, { 0.f, 0.f, 0.f }, { 1.f, 0.f, 1.f },
        { 1.4f, 0.85f, 0.55f }, { 0.25f, 1.3f, 0.8f }, { 0.95f, 0.4f, 1.4f }, { 1.4f, 0.7f, 0.5f },
        { 1.25f, 0.6f, 1.2f }, { 0.75f, 1.45f, 0.9f }, { 0.3f, 0.78f, 1.2f }, { 0.f, 0.f, 0.f }
    };
    const tr_tick_world_t *gw = &sim->world;
    if (id < 0 || id >= 24) {
        *r = *g = *b = 0.f;
        return;
    }
    if (id == 7) {
        /* DemonTorchLight. */
        *r = 0.5f * gw->demon_torch + (1.f - gw->demon_torch);
        *g = 0.3f;
        *b = gw->demon_torch + 0.5f * (1.f - gw->demon_torch);
        return;
    }
    if (id == 14) {
        /* DiscoTorchLight. */
        *r = (float)gw->disco_r / 255.f;
        *g = (float)gw->disco_g / 255.f;
        *b = (float)gw->disco_b / 255.f;
        return;
    }
    if (id == 23) {
        /* ShimmerTorchLight. */
        float num = 0.9f, num2 = 0.9f;
        num += (float)(270 - (int)gw->mouse_text_color) / 900.f;
        num2 += (float)(270 - (int)gw->mouse_text_color) / 125.f;
        num = num < 0.f ? 0.f : (num > 1.f ? 1.f : num);
        num2 = num2 < 0.f ? 0.f : (num2 > 1.f ? 1.f : num2);
        *r = num * 0.9f;
        *g = num2 * 0.55f;
        *b = num * 1.2f;
        return;
    }
    *r = k[id][0];
    *g = k[id][1];
    *b = k[id][2];
}

/* --- reads --------------------------------------------------------------- */

tr_light_vec3_t tr_light_get_color(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* LightingEngine.GetColor LightingEngine.cs:56-64. */
    const tr_light_t *L = &sim->light;
    const tr_client_rect_t a = sim->client.active_area;
    lt_vec3 z = { 0.f, 0.f, 0.f };
    if (sim->rl_skip_light)
        return z; /* RL fast path: no light map, reads as on dedServ. */
    if (!(x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h))
        return z;
    if (L->maps[L->active].blur_pending)
        map_blur_pending((tr_light_map_t *)&L->maps[L->active]);
    return L->maps[L->active].colors[(x - a.x) * L->maps[L->active].height + (y - a.y)];
}

void tr_light_update_global_brightness(tr_tick_sim_t *sim)
{
    sim->light.global_brightness = 1.2f;
    if (sim->players[sim->world.my_player].blind)
        sim->light.global_brightness = 1.f;
}

void tr_light_get_color_rgb(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                            uint8_t *r, uint8_t *g, uint8_t *b)
{
    /* Lighting.GetColor(int, int) Lighting.cs:246-270. */
    lt_vec3 c;
    float num;
    int32_t n2, n3, n4;
    if (sim->world.game_menu) {
        *r = *g = *b = 255;
        return;
    }
    c = tr_light_get_color(sim, x, y);
    num = sim->light.global_brightness * 255.f;
    n2 = (int32_t)(c.x * num);
    n3 = (int32_t)(c.y * num);
    n4 = (int32_t)(c.z * num);
    if (n2 > 255) n2 = 255;
    if (n3 > 255) n3 = 255;
    if (n4 > 255) n4 = 255;
    *r = (uint8_t)n2;
    *g = (uint8_t)n3;
    *b = (uint8_t)n4;
}

float tr_light_brightness(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Lighting.Brightness Lighting.cs:103-107. */
    lt_vec3 c = tr_light_get_color(sim, x, y);
    return sim->light.global_brightness * (c.x + c.y + c.z) / 3.f;
}

static lt_vec3 lerp3(lt_vec3 a, lt_vec3 b, float t)
{
    /* Vector3.Lerp: a + (b - a) * t. */
    lt_vec3 r;
    r.x = a.x + (b.x - a.x) * t;
    r.y = a.y + (b.y - a.y) * t;
    r.z = a.z + (b.z - a.z) * t;
    return r;
}

tr_light_vec3_t tr_light_get_sub_light(const tr_tick_sim_t *sim, float px, float py)
{
    /* Lighting.GetSubLight Lighting.cs:113-125. */
    float vx = px / 16.f - 0.5f;
    float vy = py / 16.f - 0.5f;
    float fx = fmodf(vx, 1.f);
    float fy = fmodf(vy, 1.f);
    int32_t num = (int32_t)vx;
    int32_t num2 = (int32_t)vy;
    lt_vec3 c = tr_light_get_color(sim, num, num2);
    lt_vec3 c2 = tr_light_get_color(sim, num + 1, num2);
    lt_vec3 c3 = tr_light_get_color(sim, num, num2 + 1);
    lt_vec3 c4 = tr_light_get_color(sim, num + 1, num2 + 1);
    return lerp3(lerp3(c, c2, fx), lerp3(c3, c4, fx), fy);
}

static double hue2rgb(double c, double t1, double t2)
{
    /* Main.hue2rgb Main.cs:41270-41288. */
    if (c < 0.0) c += 1.0;
    if (c > 1.0) c -= 1.0;
    if (6.0 * c < 1.0) return t1 + (t2 - t1) * 6.0 * c;
    if (2.0 * c < 1.0) return t2;
    if (3.0 * c < 2.0) return t1 + (t2 - t1) * (2.0 / 3.0 - c) * 6.0;
    return t1;
}

void tr_light_hsl_to_rgb(float hue, float sat, float lum, tr_light_vec3_t *out)
{
    /* Main.hslToRgb Main.cs:41242-41268, then Color.ToVector3. Math.Round is
     * round-half-to-even (rint). */
    uint8_t r, g, b;
    if (sat == 0.f) {
        r = g = b = (uint8_t)rint((double)lum * 255.0);
    } else {
        double num = hue;
        double num2 = !((double)lum < 0.5) ? (double)(lum + sat - lum * sat) : (double)lum * (1.0 + (double)sat);
        double t = 2.0 * (double)lum - num2;
        r = (uint8_t)rint(hue2rgb(num + 1.0 / 3.0, t, num2) * 255.0);
        g = (uint8_t)rint(hue2rgb(num, t, num2) * 255.0);
        b = (uint8_t)rint(hue2rgb(num - 1.0 / 3.0, t, num2) * 255.0);
    }
    out->x = (float)r / 255.f;
    out->y = (float)g / 255.f;
    out->z = (float)b / 255.f;
}

/* --- light_log (strip 0089 LuminiteLightLog format) ---------------------- */

int tr_light_log_open(tr_tick_sim_t *sim, const char *dir, int32_t level)
{
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "zstd -3 -q -f -o '%s/light.zst'", dir);
    sim->light.log = popen(cmd, "w");
    if (!sim->light.log)
        return -1;
    /* One MB of stdio buffer: the pipe sees whole records, not 4-byte fwrites. */
    setvbuf(sim->light.log, NULL, _IOFBF, 1 << 20);
    sim->light.log_level = level;
    return 0;
}

void tr_light_log_tick(tr_tick_sim_t *sim, int32_t tick)
{
    sim->light.log_tick = tick;
}

void tr_light_log_close(tr_tick_sim_t *sim)
{
    if (sim->light.log) {
        pclose(sim->light.log);
        sim->light.log = NULL;
    }
    free(sim->light.log_buf);
    sim->light.log_buf = NULL;
    sim->light.log_buf_cap = 0;
}

static void put_i32(FILE *f, int32_t v)
{
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    fwrite(b, 1, 4, f);
}

static void put_f32(FILE *f, float v)
{
    uint32_t u;
    memcpy(&u, &v, 4);
    put_i32(f, (int32_t)u);
}

static int light_log_map(tr_tick_sim_t *sim, char stage, const tr_client_rect_t *a,
                         const tr_light_map_t *m, int with_mask)
{
    tr_light_t *L = &sim->light;
    FILE *f = L->log;
    int32_t n = a->w * a->h, i;
    uint8_t *buf;
    fputc(stage, f);
    put_i32(f, L->log_tick);
    put_i32(f, a->x);
    put_i32(f, a->y);
    put_i32(f, a->w);
    put_i32(f, a->h);
    /* Same bytes as per-pixel put_f32 calls, batched into one fwrite: the
     * light log went through stdio as 4-byte calls (266 MB on a 6000-tick
     * light_log=2 run), ~10% of that replay in _IO_fwrite alone. */
    if (n > 0 && (size_t)n * 12 > L->log_buf_cap) {
        uint8_t *nb = realloc(L->log_buf, (size_t)n * 12);
        if (!nb)
            return -1;
        L->log_buf = nb;
        L->log_buf_cap = (size_t)n * 12;
    }
    buf = L->log_buf;
    for (i = 0; i < n; i++) {
        uint32_t u;
        memcpy(&u, &m->colors[i].x, 4);
        *buf++ = (uint8_t)u;
        *buf++ = (uint8_t)(u >> 8);
        *buf++ = (uint8_t)(u >> 16);
        *buf++ = (uint8_t)(u >> 24);
        memcpy(&u, &m->colors[i].y, 4);
        *buf++ = (uint8_t)u;
        *buf++ = (uint8_t)(u >> 8);
        *buf++ = (uint8_t)(u >> 16);
        *buf++ = (uint8_t)(u >> 24);
        memcpy(&u, &m->colors[i].z, 4);
        *buf++ = (uint8_t)u;
        *buf++ = (uint8_t)(u >> 8);
        *buf++ = (uint8_t)(u >> 16);
        *buf++ = (uint8_t)(u >> 24);
    }
    if (n > 0 && fwrite(L->log_buf, 1, (size_t)n * 12, f) != (size_t)n * 12)
        return -1;
    if (with_mask)
        fwrite(m->mask, 1, (size_t)n, f);
    return TR_TICK_OK;
}

static int light_log_lights(tr_tick_sim_t *sim)
{
    /* LightingEngine.ApplyPerFrameLights (LightingEngine.cs L223-L227). */
    tr_light_t *L = &sim->light;
    const tr_light_per_frame_t *pf =
        (const tr_light_per_frame_t *)sim->pool_ptr[TR_LIGHT_POOL_PER_FRAME];
    FILE *f = L->log;
    int32_t k;
    fputc('P', f);
    put_i32(f, L->log_tick);
    put_i32(f, L->per_frame_count);
    for (k = 0; k < L->per_frame_count; k++) {
        put_i32(f, pf[k].x);
        put_i32(f, pf[k].y);
        put_f32(f, pf[k].c.x);
        put_f32(f, pf[k].c.y);
        put_f32(f, pf[k].c.z);
    }
    return TR_TICK_OK;
}

int tr_light_log_scan(tr_tick_sim_t *sim)
{
    tr_light_t *L = &sim->light;
    if (!L->log || L->log_level < 2)
        return TR_TICK_OK;
    return light_log_map(sim, 'S', &sim->client.working_area, &L->maps[1 - L->active], 1);
}

int tr_light_log_present(tr_tick_sim_t *sim)
{
    tr_light_t *L = &sim->light;
    if (!L->log || L->log_level < 1)
        return TR_TICK_OK;
    map_blur_pending(&L->maps[L->active]);
    return light_log_map(sim, 'B', &sim->client.active_area, &L->maps[L->active], 0);
}
