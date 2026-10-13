/* The client frame's waterfalls (WaterfallManager, WaterfallManager.cs):
 * FindWaterfalls (DoDraw, Main.cs:53462) and the walk of DrawWaterfall
 * (DoDraw_Waterfalls, Main.cs:54961) without the sprites: the per-step
 * Lighting.AddLight (lava, rainbow, gem and shimmer falls), the sparkle roll
 * on the cosmetic stream with its dust 43, and Main.ambientWaterfall and
 * ambientLavafall fields.
 *
 * Behind sim->waterfall_lights (tick_tape default 1): oracle strip 0109 adds
 * the same walk to the oracle's client frame; with it off nothing here runs. The rain and snow falls (types
 * 11 and 22) only draw sprites and are skipped. Modded waterfall styles
 * (type >= 26) do not occur in vanilla worlds. */

#include "terraria/client_frame.h"
#include "terraria/light.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"

#include "world_update_priv.h"

#include <math.h>
#include <string.h>

enum { WF_MAX = 1000, WF_TYPES = 26 };

/* Main.tile[x, y] with a never-null tilemap: out of the array is a walk
 * error in C# (IndexOutOfRange), so callers fail closed there. */
static int wf_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return wu_in_array(w, x, y);
}

static int wf_slope(const tr_world_t *w, int32_t x, int32_t y) { return wu_slope(w, x, y); }
static int wf_half(const tr_world_t *w, int32_t x, int32_t y) { return wu_half(w, x, y); }
static int wf_top_slope(const tr_world_t *w, int32_t x, int32_t y) { return wu_top_slope(w, x, y); }
static int wf_bottom_slope(const tr_world_t *w, int32_t x, int32_t y) { return wu_bottom_slope(w, x, y); }

/* Main.tileSolid with DrawWaterfall's temporary Main.tileSolid[546] = false
 * (WaterfallManager.cs 224 / 705) when in_walk. */
static int wf_solid(const tr_tick_sim_t *sim, uint16_t t, int in_walk)
{
    if (in_walk && t == 546)
        return 0;
    return wu_solid(sim, t);
}

/* WorldGen.SolidTile(Tile) WorldGen.cs 51856-51868. */
static int wf_solid_tile(const tr_tick_sim_t *sim, const tr_world_t *w, int32_t x, int32_t y,
                         int in_walk)
{
    uint16_t t;
    if (!wu_active(w, x, y))
        return 0;
    t = wu_type(w, x, y);
    return wf_solid(sim, t, in_walk) && !wu_solid_top(sim, t) && !wf_half(w, x, y)
        && wf_slope(w, x, y) == 0 && !wu_inactive(w, x, y);
}

/* WaterfallManager.FindWaterfalls WaterfallManager.cs 71-180. */
static int find_waterfalls(tr_tick_sim_t *sim)
{
    const tr_world_t *w = wu_wc(sim);
    tr_tick_world_t *g = &sim->world;
    int32_t dist, quality_max, num, num2, num3, num4, i, j;

    if (++sim->waterfall.find_count < 30)
        return TR_TICK_OK;
    sim->waterfall.find_count = 0;
    dist = (int32_t)(75.0f * g->gfx_quality) + 25;
    quality_max = (int32_t)((float)WF_MAX * g->gfx_quality);
    sim->waterfall.count = 0;
    num = (int32_t)(g->screen_position.x / 16.0f - 1.0f);
    num2 = (int32_t)((g->screen_position.x + (float)g->screen_width) / 16.0f) + 2;
    num3 = (int32_t)(g->screen_position.y / 16.0f - 1.0f);
    num4 = (int32_t)((g->screen_position.y + (float)g->screen_height) / 16.0f) + 2;
    num -= dist;
    num2 += dist;
    num3 -= dist;
    num4 += 20;
    if (num < 0) num = 0;
    if (num2 > g->max_tiles_x) num2 = g->max_tiles_x;
    if (num3 < 0) num3 = 0;
    if (num4 > g->max_tiles_y) num4 = g->max_tiles_y;
    for (i = num; i < num2; i++) {
        for (j = num3; j < num4; j++) {
            int n = sim->waterfall.count;
            wu_tile_t t;
            if (!wu_in_array(w, i, j))
                continue;
            wu_load(w, wu_id(w, i, j), &t);
            if (!(t.st.bits & TR_STATE_ACTIVE))
                continue;
            if (t.st.bits & TR_STATE_HALF_BLOCK) {
                if (!wf_in(w, i, j - 1) || !wf_in(w, i - 1, j) || !wf_in(w, i + 1, j))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED FindWaterfalls at the world edge %d,%d", (int)i, (int)j);
                if (wu_liq(w, i, j - 1) < 16 || wf_solid_tile(sim, w, i, j - 1, 0)) {
                    uint8_t l3 = wu_liq(w, i - 1, j), l4 = wu_liq(w, i + 1, j);
                    if ((l3 > 160 || l4 > 160)
                        && ((l3 == 0 && !wf_solid_tile(sim, w, i - 1, j, 0) && wf_slope(w, i - 1, j) == 0)
                            || (l4 == 0 && !wf_solid_tile(sim, w, i + 1, j, 0) && wf_slope(w, i + 1, j) == 0))
                        && n < quality_max) {
                        int32_t type = 0;
                        if (wu_lava(w, i, j - 1) || wu_lava(w, i + 1, j) || wu_lava(w, i - 1, j))
                            type = 1;
                        else if (wu_honey(w, i, j - 1) || wu_honey(w, i + 1, j) || wu_honey(w, i - 1, j))
                            type = 14;
                        else if (wu_shimmer(w, i, j - 1) || wu_shimmer(w, i + 1, j) || wu_shimmer(w, i - 1, j))
                            type = 25;
                        sim->waterfall.type[n] = type;
                        sim->waterfall.x[n] = i;
                        sim->waterfall.y[n] = j;
                        sim->waterfall.count = ++n;
                    }
                }
            }
            if (t.type == 196 || t.type == 460) {
                if (!wf_in(w, i, j + 1))
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED FindWaterfalls at the world edge %d,%d", (int)i, (int)j);
                if (!wf_solid_tile(sim, w, i, j + 1, 0) && wf_slope(w, i, j + 1) == 0 && n < quality_max) {
                    sim->waterfall.type[n] = t.type == 196 ? 11 : 22;
                    sim->waterfall.x[n] = i;
                    sim->waterfall.y[n] = j + 1;
                    sim->waterfall.count = n + 1;
                }
            }
        }
    }
    return TR_TICK_OK;
}

/* WaterfallManager.AddLight WaterfallManager.cs 806-883. */
static int add_light(tr_tick_sim_t *sim, int32_t type, int32_t x, int32_t y)
{
    const tr_tick_world_t *g = &sim->world;
    float r, gg, b;
    switch (type) {
    case 1: {
        float num3 = (0.55f + (float)(270 - (int32_t)g->mouse_text_color) / 900.0f) * 0.4f;
        r = num3;
        gg = num3 * 0.3f;
        b = num3 * 0.1f;
        break;
    }
    case 2:
        r = (float)g->disco_r / 255.0f * 0.2f;
        gg = (float)g->disco_g / 255.0f * 0.2f;
        b = (float)g->disco_b / 255.0f * 0.2f;
        break;
    case 15: case 17: r = 0.0f; gg = 0.0f; b = 0.2f; break;
    case 16: case 18: r = 0.0f; gg = 0.2f; b = 0.0f; break;
    case 19: case 21: r = 0.2f; gg = 0.0f; b = 0.0f; break;
    case 20: r = 0.2f; gg = 0.2f; b = 0.2f; break;
    case 25: {
        float num = 0.7f + (float)(270 - (int32_t)g->mouse_text_color) / 900.0f;
        float num2 = 0.7f + (float)(270 - (int32_t)g->mouse_text_color) / 125.0f;
        r = num * 0.6f;
        gg = num2 * 0.25f;
        b = num * 0.9f;
        break;
    }
    default:
        return TR_TICK_OK;
    }
    return tr_light_add(sim, x, y, r, gg, b);
}

/* WaterfallManager.TrySparkling WaterfallManager.cs 789-803, on the cosmetic
 * stream (the frame's draw step). A hit makes an ordinary Main.dust entry
 * (dust 43, alpha 254, white, scale 0.5, velocity *= 0) that the next
 * DoUpdateInWorld updates like any other dust (strip 0108). */
static int try_sparkling(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t direction)
{
    uint8_t cr, cg, cb;
    float num;
    tr_light_get_color_rgb(sim, x, y, &cr, &cg, &cb);
    if (!(cr > 20 || cb > 20 || cg > 20))
        return TR_TICK_OK;
    num = (float)cr;
    if ((float)cg > num) num = (float)cg;
    if ((float)cb > num) num = (float)cb;
    if ((float)tr_rng_next_max(&sim->client.cosmetic, 20000, 799u) < num / 30.0f) {
        /* Dust.NewDust draws from Main.rand, which is the cosmetic stream
         * while drawing: run it with the streams swapped. */
        tr_rng_stream_t world = sim->main_rand;
        int32_t slot = 6000;
        int rc;
        sim->main_rand = sim->client.cosmetic;
        rc = tr_npc_dust_new(sim, (float)(x * 16 - direction * 7), (float)(y * 16 + 6), 10, 8, 43,
                             0.0f, 0.0f, 254, 255, 255, 255, 255, 0.5f, &slot);
        sim->client.cosmetic = sim->main_rand;
        sim->main_rand = world;
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_dust_scale_velocity(sim, slot, 0.0f, 0.0f);
    }
    return TR_TICK_OK;
}

typedef struct {
    float num, num2, num3, num6, num7, num8;
    int32_t num4, num5, num9, num10;
} wf_ambient_t;

/* The screen-distance bookkeeping of DrawWaterfall (WaterfallManager.cs 478-516),
 * including its num3 = num39 / num8 = num35 slips. */
static void ambient_step(const tr_tick_sim_t *sim, wf_ambient_t *a, int32_t type, int32_t x, int32_t y)
{
    const tr_tick_world_t *g = &sim->world;
    float dx = fabsf((float)(x * 16 + 8) - (g->screen_position.x + (float)(g->screen_width / 2)));
    float dy = fabsf((float)(y * 16 + 8) - (g->screen_position.y + (float)(g->screen_height / 2)));
    if (type == 1) {
        if (dx < (float)(g->screen_width * 2) && dy < (float)(g->screen_height * 2)) {
            float d = (float)sqrt((double)(dx * dx + dy * dy));
            float s = 1.0f - d / ((float)g->screen_width * 0.75f);
            if (s > 0.0f)
                a->num6 += s;
        }
        if (dx < a->num7) {
            a->num7 = dx;
            a->num9 = x * 16 + 8;
        }
        if (dy < a->num8) {
            a->num8 = dx;
            a->num10 = y * 16 + 8;
        }
    } else if (type != 14 && type != 25 && type != 11 && type != 12 && type != 22) {
        if (dx < (float)(g->screen_width * 2) && dy < (float)(g->screen_height * 2)) {
            float d = (float)sqrt((double)(dx * dx + dy * dy));
            float s = 1.0f - d / ((float)g->screen_width * 0.75f);
            if (s > 0.0f)
                a->num += s;
        }
        if (dx < a->num2) {
            a->num2 = dx;
            a->num4 = x * 16 + 8;
        }
        if (dy < a->num3) {
            a->num3 = dx;
            a->num5 = y * 16 + 8;
        }
    }
}

static int wf_tile_type_or(const tr_world_t *w, int32_t x, int32_t y, int32_t dflt)
{
    return wu_active(w, x, y) ? (int32_t)wu_type(w, x, y) : dflt;
}

/* One DrawWaterfall(Style, Alpha) pass, WaterfallManager.cs 222-706, without
 * the sprites. */
static int draw_pass(tr_tick_sim_t *sim, int32_t style)
{
    const tr_world_t *w = wu_wc(sim);
    tr_tick_world_t *g = &sim->world;
    wf_ambient_t a = { 0.0f, 99999.0f, 99999.0f, 0.0f, 99999.0f, 99999.0f, -1, -1, -1, -1 };
    int32_t dist = (int32_t)(75.0f * g->gfx_quality) + 25;
    int32_t i;
    int rc;

    for (i = 0; i < sim->waterfall.count; i++) {
        int32_t num12 = sim->waterfall.type[i];
        int32_t num13 = sim->waterfall.x[i];
        int32_t num14 = sim->waterfall.y[i];
        int32_t num15 = 0, num16 = 0, num17 = 0, num18 = 0, num19 = 0;
        int32_t num29 = 0, num22, k;

        if (num12 == 11 || num12 == 22)
            continue; /* rain / snow: sprites only */
        if (num12 == 0)
            num12 = style;
        num22 = dist;
        for (k = 0; k < num22; k++) {
            int32_t num30 = 0, num31 = num18, num32 = 0, num33 = 0, num34 = -1;
            int flag2 = 0;
            int32_t x4 = num13 - 1, x6 = num13 + 1, y5 = num14 + 1;
            if (num29 >= 2)
                break;
            rc = add_light(sim, num12, num13, num14);
            if (rc != TR_TICK_OK)
                return rc;
            if (!wf_in(w, num13, num14) || !wf_in(w, x4, num14) || !wf_in(w, x6, num14)
                || !wf_in(w, num13, y5))
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED DrawWaterfall walk at the world edge %d,%d",
                                        (int)num13, (int)num14);
            /* tile3 nactive and solid, not solidTop, not a platform, blockType 0. */
            if (wu_nactive(w, num13, num14)) {
                uint16_t t3 = wu_type(w, num13, num14);
                if (wf_solid(sim, t3, 1) && !wu_solid_top(sim, t3) && !tr_tile_sets_platforms(t3)
                    && !wf_half(w, num13, num14) && wf_slope(w, num13, num14) == 0)
                    break;
            }
            if (wf_top_slope(w, num13, y5) && !wf_half(w, num13, num14)
                && wu_type(w, num13, y5) != 19) {
                flag2 = 1;
                if (wf_slope(w, num13, y5) == 1) {
                    num30 = 1; num32 = 1; num17 = 1; num18 = num17;
                } else {
                    num30 = -1; num32 = -1; num17 = -1; num18 = num17;
                }
                num33 = 1;
            } else if ((!wf_solid_tile(sim, w, num13, y5, 1) && !wf_bottom_slope(w, num13, y5)
                        && !wf_half(w, num13, num14))
                       || (!wu_active(w, num13, y5) && !wf_half(w, num13, num14))) {
                num29 = 0; num33 = 1; num32 = 0;
            } else if ((wf_solid_tile(sim, w, x4, num14, 1) || wf_top_slope(w, x4, num14)
                        || wu_liq(w, x4, num14) > 0)
                       && !wf_solid_tile(sim, w, x6, num14, 1) && wu_liq(w, x6, num14) == 0) {
                if (num17 == -1)
                    num29++;
                num32 = 1; num33 = 0; num17 = 1;
            } else if ((wf_solid_tile(sim, w, x6, num14, 1) || wf_top_slope(w, x6, num14)
                        || wu_liq(w, x6, num14) > 0)
                       && !wf_solid_tile(sim, w, x4, num14, 1) && wu_liq(w, x4, num14) == 0) {
                if (num17 == 1)
                    num29++;
                num32 = -1; num33 = 0; num17 = -1;
            } else if (((!wf_solid_tile(sim, w, x6, num14, 1) && !wf_top_slope(w, num13, num14))
                        || wu_liq(w, x6, num14) == 0)
                       && !wf_solid_tile(sim, w, x4, num14, 1)
                       && !wf_top_slope(w, num13, num14)
                       && wu_liq(w, x4, num14) == 0) {
                num33 = 0; num32 = num17;
            } else {
                num29++; num33 = 0; num32 = 0;
            }
            if (num29 >= 2) {
                num17 *= -1;
                num32 *= -1;
            }
            if (num12 != 1 && num12 != 14 && num12 != 25) {
                num34 = wf_tile_type_or(w, num13, y5, num34);
                num34 = wf_tile_type_or(w, num13, num14, num34);
            }
            if (num34 == 160)
                num12 = 2;
            else if (num34 >= 262 && num34 <= 268)
                num12 = 15 + num34 - 262;
            if (k > 50) {
                rc = try_sparkling(sim, num13, num14, num17);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            ambient_step(sim, &a, num12, num13, num14);
            (void)flag2;
            /* WaterfallManager.cs 527-536: a path change only the sprites see,
             * except num17 = num18 (never reached: num30 != 0 implies
             * num18 == num17 above). */
            if (num15 == 0 && num30 != 0 && num16 == 1 && num17 != num18) {
                num30 = 0;
                num17 = num18;
            }
            /* switch (num32) case 0 (WaterfallManager.cs 670-676). */
            if (!(num33 == 1 && num30 == 0 && num19 == 0) && num32 == 0 && num33 == 0)
                k = 1000;
            if (wu_liq(w, num13, num14) > 0 && !wf_half(w, num13, num14))
                k = 1000;
            num16 = num33;
            num18 = num17;
            num15 = num32;
            num13 += num32;
            num14 += num33;
            num19 = num30;
            (void)num31;
            {
                int32_t t4 = wf_tile_type_or(w, x4, num14 - num33, -1);
                int32_t t6 = wf_tile_type_or(w, x6, num14 - num33, -1);
                int32_t t5 = wf_tile_type_or(w, num13 - num32, y5, -1);
                if (t4 == 189 || t4 == 196 || t6 == 189 || t6 == 196 || t5 == 189 || t5 == 196)
                    num22 = (int32_t)(40.0f * ((float)g->max_tiles_x / 4200.0f) * g->gfx_quality);
            }
        }
    }
    g->ambient_waterfall_x = (float)a.num4;
    g->ambient_waterfall_y = (float)a.num5;
    g->ambient_waterfall_strength = a.num;
    g->ambient_lavafall_x = (float)a.num9;
    g->ambient_lavafall_y = (float)a.num10;
    g->ambient_lavafall_strength = a.num6;
    return TR_TICK_OK;
}

int tr_waterfall_find(tr_tick_sim_t *sim)
{
    if (!sim->waterfall_lights || !sim->client.on || sim->world.game_menu)
        return TR_TICK_OK;
    return find_waterfalls(sim);
}

int tr_waterfall_draw(tr_tick_sim_t *sim)
{
    /* WaterfallManager.Draw WaterfallManager.cs 886-929: one pass per
     * visible liquid style. Main.drewLava is false throughout. */
    static const int8_t k_slot[12] = { 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13 };
    static const int8_t k_style[12] = { 0, 3, 4, 5, 6, 7, 8, 9, 10, 13, 23, 24 };
    int p, rc;
    if (!sim->waterfall_lights || !sim->client.on)
        return TR_TICK_OK;
    for (p = 0; p < 12; p++) {
        if (sim->world.liquid_alpha[k_slot[p]] > 0.0f) {
            rc = draw_pass(sim, k_style[p]);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

void tr_waterfall_reset(tr_tick_sim_t *sim)
{
    /* Start state until strip 0108 pins it: findWaterfallCount 0 after the
     * restore, so the first scan is the 30th frame. A real client after a
     * scenario load (l90-fk-wof) shows its first waterfall lights in the
     * light log's tick-31 record. */
    sim->waterfall.find_count = 0;
    sim->waterfall.count = 0;
}
