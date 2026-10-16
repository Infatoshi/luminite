/* Player.UpdateBiomes Player.cs:13973.
 * SceneMetrics auto-property counts are schema-skipped, so this body
 * recomputes ScanAndExportToMain from the tile arrays (SceneMetrics.cs:132)
 * in oracle order, then writes the zone bits that UpdateBiomes reads.
 *
 * Dedicated-server fixtures have TerraRL_Headless.Enabled false, so
 * ManageSpecialBiomeVisuals (Player.cs:14188) NREs on null Filters/SkyManager.
 * Main.ignoreErrors swallows it and aborts Player.Update. Return after the
 * BiomeLoader hook so the captured after-state matches.
 */

#include "terraria/client_frame.h"
#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_BIOME_LIQUID_CAP = 4,
    TR_BIOME_SHIMMER_THRESHOLD = 300,
    TR_BIOME_CORRUPTION_THRESHOLD = 300,
    TR_BIOME_CRIMSON_THRESHOLD = 300,
    TR_BIOME_HALLOW_THRESHOLD = 125,
    TR_BIOME_JUNGLE_THRESHOLD = 140,
    TR_BIOME_SNOW_THRESHOLD = 1500,
    TR_BIOME_DESERT_THRESHOLD = 1500,
    TR_BIOME_MUSHROOM_THRESHOLD = 100,
    TR_BIOME_METEOR_THRESHOLD = 75,
    TR_BIOME_DUNGEON_THRESHOLD = 250,
    TR_BIOME_GRAVEYARD_THRESHOLD = 28,
    TR_BIOME_GRAVEYARD_MIN = 16,
    TR_BIOME_GRAVEYARD_MAX = 36,
    TR_BIOME_WALL_DUNGEON_CAP = 348
};

typedef struct {
    int32_t tile_counts[TR_TILE_SETS_COUNT];
    int32_t liquid_counts[TR_BIOME_LIQUID_CAP];
    int32_t water_candle;
    int32_t peace_candle;
    int32_t shadow_candle;
    int32_t shimmer_tiles;
    int32_t evil_tiles;
    int32_t holy_tiles;
    int32_t snow_tiles;
    int32_t sand_tiles;
    int32_t mushroom_tiles;
    int32_t meteor_tiles;
    int32_t blood_tiles;
    int32_t jungle_tiles;
    int32_t dungeon_tiles;
    int32_t graveyard_tiles;
    int has_garden_gnome;
    int has_campfire;
    int has_cat_bast;
    int has_heart_lantern;
    int has_star_in_bottle;
    int has_clock;
    int32_t active_fountain_color;
    int32_t active_monolith_type;
    int blood_moon_monolith;
    int echo_monolith;
    int32_t shimmer_monolith_state;
    int visual_scanned;
} tr_biome_scene_t;

enum {
    SCENE_FLAG_CAMPFIRE = 1,
    SCENE_FLAG_CAT_BAST = 2,
    SCENE_FLAG_HEART_LANTERN = 4,
    SCENE_FLAG_STAR_IN_BOTTLE = 8
};

/* Frame-dependent HasCampfire / HasCatBast / HasHeartLantern /
 * HasStarInBottle tiles. SceneMetrics.cs:167-180. */
static int scene_flag_tile(uint16_t type, int16_t frame_x, int16_t frame_y)
{
    int f = 0;

    if (type == 215 && frame_y < 36)
        f |= SCENE_FLAG_CAMPFIRE;
    if (type == 405 && frame_x < 54)
        f |= SCENE_FLAG_CAMPFIRE;
    if (type == 506 && frame_x < 72)
        f |= SCENE_FLAG_CAT_BAST;
    if (type == 42 && frame_y >= 324 && frame_y <= 358)
        f |= SCENE_FLAG_HEART_LANTERN;
    if (type == 42 && frame_y >= 252 && frame_y <= 286)
        f |= SCENE_FLAG_STAR_IN_BOTTLE;
    return f;
}

static void bits_set(tr_tick_bits_byte_t *b, int bit, int on)
{
    uint8_t mask = (uint8_t)(1u << bit);
    if (on)
        b->value = (uint8_t)(b->value | mask);
    else
        b->value = (uint8_t)(b->value & (uint8_t)~mask);
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

int tr_tick_ocean_depths(const tr_tick_sim_t *sim, int32_t x, int32_t y)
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

static float npc_center_dist(const tr_tick_player_t *p, const tr_tick_npc_t *n)
{
    float dx;
    float dy;
    dx = (n->position.x + (float)(n->width / 2))
        - (p->position.x + (float)(p->width / 2));
    dy = (n->position.y + (float)(n->height / 2))
        - (p->position.y + (float)(p->height / 2));
    return sqrtf(dx * dx + dy * dy);
}

static int tile_read(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                     uint16_t *type_out, uint16_t *wall_out, int *active_out,
                     int16_t *frame_x_out, int16_t *frame_y_out,
                     uint8_t *liq_amt_out, uint8_t *liq_type_out)
{
    const tr_world_t *w;
    size_t id;

    if (!sim || !sim->ck || !type_out || !wall_out || !active_out)
        return -1;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->wall_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    *type_out = w->tile_type[id];
    *wall_out = w->wall_type[id];
    *active_out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    if (frame_x_out)
        *frame_x_out = w->state[id].frame_x;
    if (frame_y_out)
        *frame_y_out = w->state[id].frame_y;
    if (liq_amt_out) {
        if (w->liquid)
            *liq_amt_out = w->liquid[id].amount;
        else
            *liq_amt_out = 0;
    }
    if (liq_type_out) {
        if (w->liquid)
            *liq_type_out = (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK);
        else
            *liq_type_out = 0;
    }
    return 0;
}

static int32_t banner_to_item(int32_t banner)
{
    /* Item.BannerToItem Item.cs:1850. NPCLoader.bannerToItem is empty. */
    if (banner == 289)
        return 5352;
    if (banner >= 276)
        return 4965 + banner - 276;
    if (banner >= 274)
        return 4687 + banner - 274;
    if (banner == 273)
        return 4602;
    if (banner >= 267)
        return 4541 + banner - 267;
    if (banner >= 257)
        return 3837 + banner - 257;
    if (banner >= 252)
        return 3789 + banner - 252;
    if (banner == 251)
        return 3780;
    if (banner >= 249)
        return 3593 + banner - 249;
    if (banner >= 186)
        return 3390 + banner - 186;
    if (banner >= 88)
        return 2897 + banner - 88;
    return 1615 + banner - 1;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue Utils.cs:198. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

/* Scene scan reuse. The loop in scan_and_export is a sum over tiles of
 * independent contributions (tile and liquid counts, candles). When the
 * scan rectangle moves by a few tiles and no chunk under the old and new
 * rectangles was written since the last scan, the counts are the cached
 * ones minus the tiles that left plus the tiles that entered. Banner tiles
 * set flags instead of counts, so any banner tile in play, any error, or a
 * large move falls back to the full scan. */
typedef struct {
    int32_t water;
    int32_t peace;
    int32_t shadow;
    int32_t liquid_counts[sizeof(((tr_tick_scene_metrics_t *)0)->liquid_counts)
                          / sizeof(int32_t)];
    int32_t tile_counts[sizeof(((tr_tick_scene_metrics_t *)0)->tile_counts)
                        / sizeof(int32_t)];
} scene_acc_t;

typedef struct {
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} scene_rect_t;

static int32_t rect_area(const scene_rect_t *r)
{
    if (r->x1 <= r->x0 || r->y1 <= r->y0)
        return 0;
    return (r->x1 - r->x0) * (r->y1 - r->y0);
}

/* a minus b as up to four disjoint rectangles. */
static int rect_diff(const scene_rect_t *a, const scene_rect_t *b,
                     scene_rect_t out[4])
{
    int n = 0;
    int32_t mx0;
    int32_t mx1;
    if (rect_area(a) == 0)
        return 0;
    if (b->x1 <= a->x0 || b->x0 >= a->x1 || b->y1 <= a->y0 || b->y0 >= a->y1
        || rect_area(b) == 0) {
        out[n++] = *a;
        return n;
    }
    if (a->x0 < b->x0) {
        scene_rect_t r = {a->x0, a->y0, b->x0, a->y1};
        out[n++] = r;
    }
    if (b->x1 < a->x1) {
        scene_rect_t r = {b->x1, a->y0, a->x1, a->y1};
        out[n++] = r;
    }
    mx0 = a->x0 > b->x0 ? a->x0 : b->x0;
    mx1 = a->x1 < b->x1 ? a->x1 : b->x1;
    if (a->y0 < b->y0) {
        scene_rect_t r = {mx0, a->y0, mx1, b->y0};
        out[n++] = r;
    }
    if (b->y1 < a->y1) {
        scene_rect_t r = {mx0, b->y1, mx1, a->y1};
        out[n++] = r;
    }
    return n;
}

/* Add sign times each tile's contribution in r. Returns 0, or -1 when the
 * rectangle holds a banner tile or a tile the full scan fails on. */
/* A scanned tile's fields, read once (as light.c lt_load): the device
 * build reads all five through one lookup in the env's changed tiles
 * (stardust/world/tg_tiles.h). A world without a liquid column reads
 * liquid as none. */
typedef struct {
    uint16_t type, wall;
    tr_liquid_t liq;
    uint8_t vis;
    tr_tile_state_t st;
} sc_tile_t;

static void sc_load(const tr_world_t *w, size_t id, sc_tile_t *t)
{
#ifdef TG_TILE_LOAD
    if (w->liquid && w->visibility) {
        TG_TILE_LOAD(w, id, t);
        return;
    }
#endif
    t->type = w->tile_type[id];
    t->wall = w->wall_type[id];
    t->st = w->state[id];
    t->vis = w->visibility ? w->visibility[id] : (uint8_t)0;
    if (w->liquid) {
        t->liq = w->liquid[id];
    } else {
        t->liq.amount = 0;
        t->liq.flags = 0;
    }
}

/* Tiles id0 .. id0 + n - 1 (n <= SC_RUN) of a column, read ahead of use:
 * the device has the whole run's loads in flight at once. */
enum { SC_RUN = 16 };

static void sc_load_run(const tr_world_t *w, size_t id0, int32_t n, sc_tile_t *o)
{
    int32_t k;
#ifdef TG_TILE_LOAD_RUN
    if (w->liquid && w->visibility) {
        TG_TILE_LOAD_RUN(w, id0, n, o);
        return;
    }
#endif
    for (k = 0; k < n; k++)
        sc_load(w, id0 + (size_t)k, &o[k]);
}

static int scene_acc_rect(tr_tick_sim_t *sim, const tr_world_t *w,
                          const scene_rect_t *r, int32_t sign, scene_acc_t *acc)
{
    const int32_t tile_cap = (int32_t)(sizeof(acc->tile_counts)
                                       / sizeof(acc->tile_counts[0]));
    const int32_t liquid_cap = (int32_t)(sizeof(acc->liquid_counts)
                                         / sizeof(acc->liquid_counts[0]));
    int32_t i;
    int32_t j;
    for (i = r->x0; i < r->x1; i++) {
        size_t col = (size_t)i * (size_t)w->height;
        sc_tile_t run[SC_RUN];
        int32_t rq = 0, rn = 0;
        for (j = r->y0; j < r->y1; j++) {
            size_t id = col + (size_t)j;
            uint16_t type;
            int16_t frame_x;
            int16_t frame_y;
            sc_tile_t tl;
            if (rq == rn) {
                rn = r->y1 - j < SC_RUN ? r->y1 - j : SC_RUN;
                sc_load_run(w, id, rn, run);
                rq = 0;
            }
            tl = run[rq++];
            if (!(tl.st.bits & TR_STATE_ACTIVE)) {
                if (tl.liq.amount > 0) {
                    uint8_t lt = (uint8_t)(tl.liq.flags
                                           & TR_LIQUID_TYPE_MASK);
                    if (lt >= liquid_cap)
                        return -1;
                    acc->liquid_counts[lt] += sign;
                }
                continue;
            }
            type = tl.type;
            if (!(tr_tile_sets_is_desert_biome_sand((int32_t)type)
                  && tr_tick_ocean_depths(sim, i, j))) {
                if ((int32_t)type < tile_cap)
                    acc->tile_counts[type] += sign;
            }
            if (type != 49 && type != 372 && type != 646 && type != 91
                && type != 215 && type != 405 && type != 506 && type != 42)
                continue;
            frame_x = tl.st.frame_x;
            frame_y = tl.st.frame_y;
            /* Flag tiles set booleans, not counts: full scan. */
            if (scene_flag_tile(type, frame_x, frame_y))
                return -1;
            if (type == 49 && frame_x < 18)
                acc->water += sign;
            if (type == 372 && frame_x < 18)
                acc->peace += sign;
            if (type == 646 && frame_x < 18)
                acc->shadow += sign;
            if (type == 91 && (frame_x >= 396 || frame_y >= 54))
                return -1;
        }
    }
    return 0;
}

static int scene_region_clean(const tr_tick_checkpoint_t *ck,
                              const scene_rect_t *u, uint64_t gen)
{
    int32_t cs = ck->chunk_size > 0 ? ck->chunk_size : TR_CK_CHUNK_SIZE;
    int32_t cx;
    int32_t cy;
    if (rect_area(u) == 0)
        return 1;
    for (cx = u->x0 / cs; cx <= (u->x1 - 1) / cs; cx++) {
        for (cy = u->y0 / cs; cy <= (u->y1 - 1) / cs; cy++) {
            int32_t idx;
            if (cx >= ck->chunk_count_x || cy >= ck->chunk_count_y)
                return 0;
            idx = cx * ck->chunk_count_y + cy;
            if (idx < 0 || idx >= ck->chunk_count || ck->chunk_gen[idx] > gen)
                return 0;
        }
    }
    return 1;
}

/* Returns 1 when the cache produced this scan's loop results, 0 when the
 * caller must run the full loop. */
static int scene_cache_serve(tr_tick_sim_t *sim, const tr_world_t *w,
                             tr_tick_scene_metrics_t *sm, tr_biome_scene_t *sc,
                             const scene_rect_t *r1, int32_t *water,
                             int32_t *peace, int32_t *shadow)
{
    tr_tick_scene_cache_t *c = &sim->scene_cache;
    const tr_tick_checkpoint_t *ck = sim->ck;
    scene_rect_t r0;
    scene_rect_t u;
    scene_rect_t parts[4];
    scene_acc_t acc;
    int32_t moved = 0;
    int n;
    int k;
    int32_t t;

    if (!c->valid || !ck->chunk_gen || c->ck_epoch != ck->chunk_gen_epoch
        || c->tile_type != w->tile_type || c->banner_tiles != 0
        || c->max_tiles_x != sim->world.max_tiles_x
        || c->world_surface != sim->world.world_surface
        || c->rock_layer != sim->world.rock_layer)
        return 0;
    r0.x0 = c->left;
    r0.y0 = c->top;
    r0.x1 = c->right;
    r0.y1 = c->bottom;
    if (rect_area(&r0) == 0 || rect_area(r1) == 0)
        return 0;
    u.x0 = r0.x0 < r1->x0 ? r0.x0 : r1->x0;
    u.y0 = r0.y0 < r1->y0 ? r0.y0 : r1->y0;
    u.x1 = r0.x1 > r1->x1 ? r0.x1 : r1->x1;
    u.y1 = r0.y1 > r1->y1 ? r0.y1 : r1->y1;
    if (!scene_region_clean(ck, &u, c->gen))
        return 0;
    n = rect_diff(&r0, r1, parts);
    for (k = 0; k < n; k++)
        moved += rect_area(&parts[k]);
    if (moved * 2 > rect_area(r1))
        return 0;
    acc.water = c->water_candle;
    acc.peace = c->peace_candle;
    acc.shadow = c->shadow_candle;
    memcpy(acc.liquid_counts, c->liquid_counts, sizeof(acc.liquid_counts));
    memcpy(acc.tile_counts, c->tile_counts, sizeof(acc.tile_counts));
    for (k = 0; k < n; k++)
        if (scene_acc_rect(sim, w, &parts[k], -1, &acc) != 0)
            return 0;
    n = rect_diff(r1, &r0, parts);
    for (k = 0; k < n; k++)
        if (scene_acc_rect(sim, w, &parts[k], 1, &acc) != 0)
            return 0;

    memcpy(sm->tile_counts, acc.tile_counts, sizeof(sm->tile_counts));
    memcpy(sm->liquid_counts, acc.liquid_counts, sizeof(sm->liquid_counts));
    for (t = 0; t < TR_TILE_SETS_COUNT
         && t < (int32_t)(sizeof(acc.tile_counts) / sizeof(acc.tile_counts[0]));
         t++)
        sc->tile_counts[t] = acc.tile_counts[t];
    for (t = 0; t < TR_BIOME_LIQUID_CAP
         && t < (int32_t)(sizeof(acc.liquid_counts) / sizeof(acc.liquid_counts[0]));
         t++)
        sc->liquid_counts[t] = acc.liquid_counts[t];
    *water = acc.water;
    *peace = acc.peace;
    *shadow = acc.shadow;

    c->left = r1->x0;
    c->top = r1->y0;
    c->right = r1->x1;
    c->bottom = r1->y1;
    c->gen = ck->chunk_gen_clock;
    c->water_candle = acc.water;
    c->peace_candle = acc.peace;
    c->shadow_candle = acc.shadow;
    memcpy(c->liquid_counts, acc.liquid_counts, sizeof(c->liquid_counts));
    memcpy(c->tile_counts, acc.tile_counts, sizeof(c->tile_counts));
    return 1;
}

static void scene_cache_store(tr_tick_sim_t *sim, const tr_world_t *w,
                              const tr_tick_scene_metrics_t *sm,
                              const scene_rect_t *r, int32_t water,
                              int32_t peace, int32_t shadow,
                              int32_t banner_tiles)
{
    tr_tick_scene_cache_t *c = &sim->scene_cache;
    const tr_tick_checkpoint_t *ck = sim->ck;
    c->valid = 0;
    if (!ck->chunk_gen)
        return;
    c->ck_epoch = ck->chunk_gen_epoch;
    c->gen = ck->chunk_gen_clock;
    c->tile_type = w->tile_type;
    c->left = r->x0;
    c->top = r->y0;
    c->right = r->x1;
    c->bottom = r->y1;
    c->max_tiles_x = sim->world.max_tiles_x;
    c->world_surface = sim->world.world_surface;
    c->rock_layer = sim->world.rock_layer;
    c->banner_tiles = banner_tiles;
    c->water_candle = water;
    c->peace_candle = peace;
    c->shadow_candle = shadow;
    memcpy(c->liquid_counts, sm->liquid_counts, sizeof(c->liquid_counts));
    memcpy(c->tile_counts, sm->tile_counts, sizeof(c->tile_counts));
    c->valid = 1;
}

static int scan_and_export(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                           tr_biome_scene_t *sc)
{
    float center_x;
    float center_y;
    int32_t px;
    int32_t py;
    int32_t left;
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t i;
    int32_t j;
    int32_t max_x;
    int32_t max_y;
    int32_t water_c = 0;
    int32_t peace_c = 0;
    int32_t shadow_c = 0;
    int32_t holy;
    int32_t type_i;
    int32_t tile_cap;
    int32_t liquid_cap;
    int32_t banner_cap;
    tr_tick_scene_metrics_t *sm;
    const tr_world_t *w;
    scene_rect_t rect;
    int32_t banner_tiles = 0;

    memset(sc, 0, sizeof(*sc));
    sm = &sim->world.scene_metrics;
    tile_cap = (int32_t)(sizeof(sm->tile_counts) / sizeof(sm->tile_counts[0]));
    liquid_cap = (int32_t)(sizeof(sm->liquid_counts) / sizeof(sm->liquid_counts[0]));
    banner_cap = (int32_t)(sizeof(sm->npc_banner_buff) / sizeof(sm->npc_banner_buff[0]));
    memset(sm->tile_counts, 0, sizeof(sm->tile_counts));
    memset(sm->liquid_counts, 0, sizeof(sm->liquid_counts));
    memset(sm->npc_banner_buff, 0, sizeof(sm->npc_banner_buff));
    sm->can_play_credits_roll = 0;
    sm->has_banner = 0;
    sm->best_ore = -1;
    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;

    center_x = p->position.x + (float)(p->width / 2);
    center_y = p->position.y + (float)(p->height / 2);
    px = tr_f32_to_i32(center_x / 16.0f);
    py = tr_f32_to_i32(center_y / 16.0f);
    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    /* SceneMetrics.ScanAndExportToMain SceneMetrics.cs:143. */
    left = px - sim->world.buff_scan_area_width / 2;
    top = py - sim->world.buff_scan_area_height / 2;
    right = left + sim->world.buff_scan_area_width;
    bottom = top + sim->world.buff_scan_area_height;
    /* WorldUtils.ClampToWorld WorldUtils.cs:8. */
    left = clamp_i32(left, 0, max_x);
    top = clamp_i32(top, 0, max_y);
    right = clamp_i32(right, 0, max_x);
    bottom = clamp_i32(bottom, 0, max_y);

    /* tile_read per tile, hoisted: the same tiles in the same order, with
     * the world pointers checked once and out-of-world tiles skipped by
     * the loop bounds; each tile read once (sc_load). */
    w = &sim->ck->world;
    if (!w->tile_type || !w->wall_type || !w->state)
        right = left;
    if (right > w->width)
        right = w->width;
    if (bottom > w->height)
        bottom = w->height;
    rect.x0 = left;
    rect.y0 = top;
    rect.x1 = right;
    rect.y1 = bottom;
    if (sim->scene_scan_cache) {
        if (scene_cache_serve(sim, w, sm, sc, &rect, &water_c, &peace_c,
                              &shadow_c))
            goto scanned;
        sim->scene_cache.valid = 0;
    }
    for (i = left; i < right; i++) {
        size_t col = (size_t)i * (size_t)w->height;
        /* Columns repeat tile types; cache the desert-sand lookup. */
        int32_t last_type = -1;
        int last_desert = 0;
        sc_tile_t run[SC_RUN];
        int32_t rq = 0, rn = 0;
        for (j = top; j < bottom; j++) {
            size_t id = col + (size_t)j;
            uint16_t type;
            int16_t frame_x;
            int16_t frame_y;
            sc_tile_t tl;

            if (rq == rn) {
                rn = bottom - j < SC_RUN ? bottom - j : SC_RUN;
                sc_load_run(w, id, rn, run);
                rq = 0;
            }
            tl = run[rq++];
            if (!(tl.st.bits & TR_STATE_ACTIVE)) {
                uint8_t liq_amt = tl.liq.amount;
                uint8_t liq_type = (uint8_t)(tl.liq.flags & TR_LIQUID_TYPE_MASK);
                if (liq_amt > 0) {
                    if (liq_type >= liquid_cap) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED ScanAndExportToMain liquidType %u SceneMetrics.cs:158",
                                                (unsigned)liq_type);
                    }
                    sm->liquid_counts[liq_type]++;
                    if (liq_type < TR_BIOME_LIQUID_CAP)
                        sc->liquid_counts[liq_type]++;
                }
                continue;
            }
            type = tl.type;
            if ((int32_t)type != last_type) {
                last_type = (int32_t)type;
                last_desert = tr_tile_sets_is_desert_biome_sand(last_type);
            }
            /* SceneMetrics.cs:164: skip desert-biome sand in ocean depths. */
            if (!(last_desert && tr_tick_ocean_depths(sim, i, j))) {
                if ((int32_t)type < tile_cap)
                    sm->tile_counts[type]++;
                if ((int32_t)type < TR_TILE_SETS_COUNT)
                    sc->tile_counts[type]++;
            }
            if (type != 49 && type != 372 && type != 646 && type != 91
                && type != 215 && type != 405 && type != 506 && type != 42)
                continue;
            frame_x = tl.st.frame_x;
            frame_y = tl.st.frame_y;
            {
                int f = scene_flag_tile(type, frame_x, frame_y);
                if (f) {
                    /* Keeps the scan cache off while a flag tile is in range. */
                    banner_tiles++;
                    if (f & SCENE_FLAG_CAMPFIRE)
                        sc->has_campfire = 1;
                    if (f & SCENE_FLAG_CAT_BAST)
                        sc->has_cat_bast = 1;
                    if (f & SCENE_FLAG_HEART_LANTERN)
                        sc->has_heart_lantern = 1;
                    if (f & SCENE_FLAG_STAR_IN_BOTTLE)
                        sc->has_star_in_bottle = 1;
                }
            }
            if (type == 49 && frame_x < 18)
                water_c++;
            if (type == 372 && frame_x < 18)
                peace_c++;
            if (type == 646 && frame_x < 18)
                shadow_c++;
            if (type == 91 && (frame_x >= 396 || frame_y >= 54)) {
                int32_t num4;
                banner_tiles++;
                int32_t num5;
                int32_t num6;
                num4 = frame_x / 18 - 21;
                for (num5 = frame_y; num5 >= 54; num5 -= 54) {
                    num4 += 90;
                    num4 += 21;
                }
                num6 = banner_to_item(num4);
                if (num6 >= 0 && !tr_item_sets_banner_strength_is_null(num6)
                    && tr_item_sets_banner_strength_enabled(num6)) {
                    if (num4 < 0 || num4 >= banner_cap) {
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                                "UNIMPLEMENTED NPCBannerBuff index %d SceneMetrics.cs:200",
                                                (int)num4);
                    }
                    sm->npc_banner_buff[num4] = 1;
                    sm->has_banner = 1;
                }
            }
        }
    }

    if (sim->scene_scan_cache)
        scene_cache_store(sim, w, sm, &rect, water_c, peace_c, shadow_c,
                          banner_tiles);
scanned:
    sc->water_candle = water_c;
    sc->peace_candle = peace_c;
    sc->shadow_candle = shadow_c;

    /* SceneMetrics.ExportTileCountsToMain SceneMetrics.cs:315 plus
     * TileLoader.RecountTiles TileLoader.cs:1449. Commented vanilla sums
     * are replaced by the TileID.Sets weights. */
    if (sc->tile_counts[567] > 0)
        sc->has_garden_gnome = 1;
    sc->shimmer_tiles = sc->liquid_counts[3];
    sc->meteor_tiles = sc->tile_counts[37];
    sc->graveyard_tiles = sc->tile_counts[85];
    sc->graveyard_tiles -= sc->tile_counts[27] / 2;

    for (type_i = 0; type_i < TR_TILE_SETS_COUNT; type_i++) {
        int32_t n = sc->tile_counts[type_i];
        int32_t corrupt;
        int32_t crimson;
        int32_t jungle;
        if (n == 0)
            continue;
        sc->holy_tiles += n * tr_tile_sets_hallow_biome(type_i);
        sc->snow_tiles += n * tr_tile_sets_snow_biome(type_i);
        sc->mushroom_tiles += n * tr_tile_sets_mushroom_biome(type_i);
        sc->sand_tiles += n * tr_tile_sets_sand_biome(type_i);
        sc->dungeon_tiles += n * tr_tile_sets_dungeon_biome(type_i);
        if (!sim->world.remix_world) {
            corrupt = tr_tile_sets_corrupt_biome(type_i);
            crimson = tr_tile_sets_crimson_biome(type_i);
            jungle = tr_tile_sets_jungle_biome(type_i);
        } else {
            corrupt = tr_tile_sets_remix_corrupt_biome(type_i);
            crimson = tr_tile_sets_remix_crimson_biome(type_i);
            jungle = tr_tile_sets_remix_jungle_biome(type_i);
        }
        sc->evil_tiles += n * corrupt;
        sc->blood_tiles += n * crimson;
        sc->jungle_tiles += n * jungle;
    }

    if (sc->graveyard_tiles < 0)
        sc->graveyard_tiles = 0;
    if (sc->holy_tiles < 0)
        sc->holy_tiles = 0;
    if (sc->evil_tiles < 0)
        sc->evil_tiles = 0;
    if (sc->blood_tiles < 0)
        sc->blood_tiles = 0;

    holy = sc->holy_tiles;
    sc->holy_tiles -= sc->evil_tiles;
    sc->holy_tiles -= sc->blood_tiles;
    sc->evil_tiles -= holy;
    sc->blood_tiles -= holy;
    if (sc->holy_tiles < 0)
        sc->holy_tiles = 0;
    if (sc->evil_tiles < 0)
        sc->evil_tiles = 0;
    if (sc->blood_tiles < 0)
        sc->blood_tiles = 0;
    return TR_TICK_OK;
}

static void update_graveyard(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t graveyard_tiles)
{
    float lerp;
    /* Player.UpdateGraveyard Player.cs:13917. */
    lerp = get_lerp_value((float)TR_BIOME_GRAVEYARD_MIN,
                          (float)TR_BIOME_GRAVEYARD_MAX,
                          (float)graveyard_tiles, 1);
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

/* SceneMetrics counts left by the last ForceUpdateBiomes on the tape. */
/* Per-sim (tr_tick_sim_pool id 42); set is cleared on load. */
enum { TR_PF_POOL_TAPE_SCENE = 42 };
typedef struct {
    tr_biome_scene_t sc;
    int32_t set;
} tape_scene_pool_t;

static const tr_biome_scene_t *tape_sc_get(const tr_tick_sim_t *sim)
{
    const tape_scene_pool_t *tp = (const tape_scene_pool_t *)sim->pool_ptr[TR_PF_POOL_TAPE_SCENE];
    return tp && tp->set ? &tp->sc : NULL;
}

static int tape_sc_put(tr_tick_sim_t *sim, const tr_biome_scene_t *sc)
{
    tape_scene_pool_t *tp = (tape_scene_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_TAPE_SCENE,
                                                                  sizeof(tape_scene_pool_t));
    if (!tp)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "tape scene pool");
    tp->sc = *sc;
    tp->set = 1;
    return TR_TICK_OK;
}

static int can_see_shimmer_effects(const tr_tick_sim_t *sim,
                                   const tr_tick_player_t *p, int zone_shimmer)
{
    /* Player.CanSeeShimmerEffects Player.cs:13956, with the last
     * VisualScanArea ShimmerMonolithState. */
    const tr_biome_scene_t *tsc = tape_sc_get(sim);
    int32_t sms = tsc && tsc->visual_scanned ? tsc->shimmer_monolith_state : 0;
    if (sms == 2)
        return 0;
    if (zone_shimmer)
        return 1;
    if (p->shimmer_monolith_shader || sms == 1)
        return 1;
    if (!((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0)
        || !((sim->world.screen_position.y / 16.0f)
             < (float)(sim->world.max_tiles_y - 330 - 100)))
        return 0;
    return p->shimmering ? 1 : 0;
}


/* renderCount value (after its increment) on which LightingEngine is in
 * EngineState.ExportMetrics. The engine cycles MinimapUpdate, ExportMetrics,
 * Scan, Blur in lockstep with renderCount (LightingEngine.cs:67-100); the
 * phase offset must be confirmed against the first 0083 recording. */

/* Player.UpdateGraveyard(now: true) (Player.cs 13917-13926), as Spawn and
 * the recall paths call it: graveImmediateTime 30, then one step that sets
 * GraveyardVisualIntensity from Main.SceneMetrics.GraveyardTileCount (the
 * last exported scan; 0 when no scan has run on this sim). */
void tr_player_update_graveyard_now(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    const tr_biome_scene_t *tsc = tape_sc_get(sim);
    int32_t tiles = tsc ? tsc->graveyard_tiles : 0;
    p->grave_immediate_time = 30;
    update_graveyard(sim, p, tiles);
}

int tr_scene_env_get(const tr_tick_sim_t *sim, tr_scene_env_t *out)
{
    /* Skipped SceneMetrics auto-properties left by the last scan that
     * persisted (ForceUpdateBiomes, or the 0083 lighting export). */
    memset(out, 0, sizeof(*out));
    /* SceneMetrics() calls Reset (SceneMetrics.cs 127-130, 413): no monolith
     * before the first scan. */
    out->active_monolith_type = -1;
    const tr_biome_scene_t *tsc = tape_sc_get(sim);
    if (!tsc)
        return 0;
    out->water_candle = tsc->water_candle;
    out->evil_tiles = tsc->evil_tiles;
    out->blood_tiles = tsc->blood_tiles;
    out->jungle_tiles = tsc->jungle_tiles;
    out->mushroom_tiles = tsc->mushroom_tiles;
    out->holy_tiles = tsc->holy_tiles;
    out->peace_candle = tsc->peace_candle;
    out->shadow_candle = tsc->shadow_candle;
    out->has_campfire = tsc->has_campfire;
    out->has_cat_bast = tsc->has_cat_bast;
    out->has_heart_lantern = tsc->has_heart_lantern;
    out->has_star_in_bottle = tsc->has_star_in_bottle;
    out->has_clock = tsc->has_clock;
    /* Reset() defaults when no visual scan has run (SceneMetrics.cs 410-419). */
    out->active_fountain_color = tsc->visual_scanned ? tsc->active_fountain_color : -1;
    out->active_monolith_type = tsc->visual_scanned ? tsc->active_monolith_type : -1;
    out->blood_moon_monolith = tsc->blood_moon_monolith;
    out->echo_monolith = tsc->echo_monolith;
    out->shimmer_monolith_state = tsc->shimmer_monolith_state;
    return 1;
}

/* SceneMetrics.ScanAndExportToMain VisualScanArea loop, SceneMetrics.cs
 * 213-300: HasClock. The music box, fountain and monolith properties
 * stay fail-closed when one of those tiles is switched on in range.
 * (x0, y0, x1, y1) is the GetAreaToLight rectangle before Inflate(28). */
static int visual_scan(tr_tick_sim_t *sim, int32_t x0, int32_t y0, int32_t x1,
                       int32_t y1, tr_biome_scene_t *sc)
{
    const tr_world_t *w = &sim->ck->world;
    int32_t mx = sim->world.max_tiles_x, my = sim->world.max_tiles_y;
    int32_t l = x0 - 28, t = y0 - 28, r = x1 + 28, b = y1 + 28;
    int32_t k, m;

    sc->active_fountain_color = -1;
    sc->active_monolith_type = -1;
    sc->blood_moon_monolith = 0;
    sc->echo_monolith = 0;
    sc->shimmer_monolith_state = 0;
    sc->visual_scanned = 1;
    /* WorldUtils.ClampToWorld WorldUtils.cs 8-15. */
    l = l < mx ? l : mx; l = l > 0 ? l : 0;
    t = t < my ? t : my; t = t > 0 ? t : 0;
    r = r < mx ? r : mx; r = r > 0 ? r : 0;
    b = b < my ? b : my; b = b > 0 ? b : 0;
    for (k = l; k < r; k++) {
        size_t col = (size_t)k * (size_t)w->height;
        sc_tile_t run[SC_RUN];
        int32_t rq = 0, rn = 0;
        for (m = t; m < b; m++) {
            size_t id = col + (size_t)m;
            uint16_t type;
            int16_t fx, fy;
            sc_tile_t tl;
            if (rq == rn) {
                rn = b - m < SC_RUN ? b - m : SC_RUN;
                sc_load_run(w, id, rn, run);
                rq = 0;
            }
            tl = run[rq++];
            if (!(tl.st.bits & TR_STATE_ACTIVE))
                continue;
            type = tl.type;
            if (tr_tile_sets_clock((int32_t)type))
                sc->has_clock = 1;
            fx = tl.st.frame_x;
            fy = tl.st.frame_y;
            /* SceneMetrics.cs 224-262. ActiveMusicBox only feeds music. */
            switch (type) {
            case 207:
                if (fy >= 72) {
                    static const int8_t k_fc[10] = { 0, 12, 3, 5, 2, 10, 4, 9, 8, 6 };
                    int32_t st = fx / 36;
                    sc->active_fountain_color = (st >= 0 && st < 10) ? k_fc[st] : -1;
                }
                break;
            case 410:
                if (fy >= 56)
                    sc->active_monolith_type = fx / 36;
                break;
            case 509:
                if (fy >= 56)
                    sc->active_monolith_type = 4;
                break;
            case 480:
                if (fy >= 54)
                    sc->blood_moon_monolith = 1;
                break;
            case 657:
                if (fy >= 54)
                    sc->echo_monolith = 1;
                break;
            case 658:
                sc->shimmer_monolith_state = fy / 54;
                break;
            default:
                break;
            }
        }
    }
    return TR_TICK_OK;
}

/* SceneMetrics ore finder (ScanOreFinderData, SceneMetrics.cs:138-139, 205-206,
 * 309-310, 427-450): over the biome scan rectangle, in scan order, every
 * active tile whose Main.tileOreFinderPriority is nonzero goes into
 * _oreFinderTileLocations; bestOre is the type with the highest priority
 * among the valid ones (first wins ties), -1 for none. The list lives in the
 * checkpoint tree (Main.SceneMetrics._oreFinderTileLocations); its points
 * are kept here. ClosestOrePosition is a skipped auto-property. */
enum { ORE_LIST_CAP = 1 << 16 };
/* _oreFinderTileLocations backing storage, per sim (tr_tick_sim_pool id 48). */
enum { TR_PF_POOL_ORE_POINTS = 48 };
typedef struct {
    tr_ck_value_t points[ORE_LIST_CAP];
} ore_pool_t;

static int ore_valid(const tr_tick_sim_t *sim, uint16_t type, int16_t frame_x)
{
    /* SceneMetrics.IsValidForOreFinder SceneMetrics.cs:441-450. */
    if (type == 227 && (frame_x < 272 || frame_x > 374))
        return 0;
    if (type == 129 && frame_x < 324)
        return 0;
    return sim->world.tile_ore_finder_priority[type] > 0;
}

static int ore_finder_scan(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    const tr_world_t *w;
    tr_tick_scene_metrics_t *sm = &sim->world.scene_metrics;
    tr_ck_field_t *f;
    tr_ck_value_t *lst;
    ore_pool_t *op;
    int32_t px, py, left, top, right, bottom, i, j, n = 0, best = -1;
    const int32_t prio_cap = (int32_t)(sizeof(sim->world.tile_ore_finder_priority)
                                       / sizeof(sim->world.tile_ore_finder_priority[0]));

    if (!sim->ck || !sim->ck->world_owned)
        return TR_TICK_OK;
    op = (ore_pool_t *)tr_tick_sim_pool(sim, TR_PF_POOL_ORE_POINTS, sizeof(ore_pool_t));
    if (!op)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "ore finder pool");
    w = &sim->ck->world;
    px = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    py = tr_f32_to_i32((p->position.y + (float)(p->height / 2)) / 16.0f);
    left = clamp_i32(px - sim->world.buff_scan_area_width / 2, 0, sim->world.max_tiles_x);
    top = clamp_i32(py - sim->world.buff_scan_area_height / 2, 0, sim->world.max_tiles_y);
    right = clamp_i32(px - sim->world.buff_scan_area_width / 2 + sim->world.buff_scan_area_width,
                      0, sim->world.max_tiles_x);
    bottom = clamp_i32(py - sim->world.buff_scan_area_height / 2 + sim->world.buff_scan_area_height,
                       0, sim->world.max_tiles_y);
    if (right > w->width)
        right = w->width;
    if (bottom > w->height)
        bottom = w->height;
    for (i = left; i < right; i++) {
        for (j = top; j < bottom; j++) {
            size_t id = (size_t)i * (size_t)w->height + (size_t)j;
            uint16_t type;
            if (!(w->state[id].bits & TR_STATE_ACTIVE))
                continue;
            type = w->tile_type[id];
            if ((int32_t)type >= prio_cap || sim->world.tile_ore_finder_priority[type] == 0)
                continue;
            if (n >= ORE_LIST_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED more than %d ore finder tiles", ORE_LIST_CAP);
            memset(&op->points[n], 0, sizeof(op->points[n]));
            op->points[n].kind = TR_CK_KIND_POINT;
            op->points[n].u.point.x = i;
            op->points[n].u.point.y = j;
            n++;
            if (ore_valid(sim, type, w->state[id].frame_x)
                && (best < 0 || sim->world.tile_ore_finder_priority[type]
                                    > sim->world.tile_ore_finder_priority[best]))
                best = (int32_t)type;
        }
    }
    sm->best_ore = best;
    sm->ore_finder_tile_locations = n;
    f = tr_ck_section_field_fast(&sim->ck->bin_section[0], "Main.SceneMetrics");
    lst = f ? tr_ck_obj_field_fast(&f->value, "_oreFinderTileLocations") : NULL;
    if (!lst || (lst->kind != TR_CK_KIND_LIST && lst->kind != TR_CK_KIND_ARRAY))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.SceneMetrics._oreFinderTileLocations missing");
    lst->n = n;
    lst->u.seq.items = n ? op->points : NULL;
    if (lst->u.seq.lengths)
        lst->u.seq.lengths[0] = n;
    return TR_TICK_OK;
}

/* Main.GetAreaToLight Main.cs:55534-55547 at zoom 1. */
static void area_to_light(const tr_tick_sim_t *sim, int32_t *x0, int32_t *x1,
                          int32_t *y0, int32_t *y1)
{
    float sx = sim->world.screen_position.x;
    float sy = sim->world.screen_position.y;
    *x0 = tr_f64_to_i32(floor((double)(sx / 16.0f))) - 1;
    *x1 = tr_f64_to_i32(floor((double)((sx + (float)sim->world.screen_width) / 16.0f))) + 2;
    *y0 = tr_f64_to_i32(floor((double)(sy / 16.0f))) - 1;
    *y1 = tr_f64_to_i32(floor((double)((sy + (float)sim->world.screen_height) / 16.0f))) + 2;
}

int tr_scene_metrics_lighting_step(tr_tick_sim_t *sim)
{
    tr_biome_scene_t sc;
    int32_t me;
    int rc;

    /* LightingEngine.ProcessArea's ExportMetrics state (LightingEngine.cs:79-87).
     * The caller is the client frame's state counter (src/tick/client_frame.c),
     * which also advances Main.renderCount. Not under dedServ. */
    if (!sim->client_scene_scan || sim->world.ded_serv)
        return TR_TICK_OK;
    me = sim->world.my_player;
    if (me < 0 || me >= sim->player_count || me >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SceneMetrics myPlayer");
    /* ScanOreFinderData = LocalPlayer.accOreFinder; VisualScanArea is the
     * lighting area inflated by 28 (screen-dependent). */
    rc = scan_and_export(sim, &sim->players[me], &sc);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->players[me].acc_ore_finder) {
        rc = ore_finder_scan(sim, &sim->players[me]);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* VisualScanArea = the LightTiles area inflated by 28. */
    rc = visual_scan(sim, sim->client.first_tile_x, sim->client.first_tile_y,
                     sim->client.last_tile_x, sim->client.last_tile_y, &sc);
    if (rc != TR_TICK_OK)
        return rc;
    /* The counts persist for UpdateBiomes until the next export. */
    return tape_sc_put(sim, &sc);
}

int tr_player_update_biomes_ex(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int persist_scene)
{
    tr_biome_scene_t sc;
    tr_tick_scene_metrics_t saved_sm;
    int32_t cx;
    int32_t cy;
    uint16_t tile_type = 0;
    uint16_t wall = 0;
    int active = 0;
    int behind;
    int32_t i;
    float num5 = 1.0f;
    float num6 = 1.0f;
    float num7;
    int flag;
    int32_t underworld;
    float center_x;
    float center_y;
    int zone_shimmer;
    int rc;
    int desert;
    int wall_dungeon;

    center_x = p->position.x + (float)(p->width / 2);
    center_y = p->position.y + (float)(p->height / 2);
    /* Point point = Center.ToTileCoordinates Player.cs:13975. */
    cx = tr_f32_to_i32(center_x / 16.0f);
    cy = tr_f32_to_i32(center_y / 16.0f);
    underworld = underworld_layer(sim);

    saved_sm = sim->world.scene_metrics;
    if (persist_scene == 2) {
        /* Player.ForceUpdateBiomes Player.cs:13939 (respawn): a real scan;
         * its auto-property counts stay for later tape ticks. */
        rc = scan_and_export(sim, p, &sc);
        if (rc != TR_TICK_OK)
            return rc;
        /* ScanOreFinderData = accOreFinder Player.cs:13949, scanned as in
         * the per-frame client scan above. */
        if (p->acc_ore_finder) {
            rc = ore_finder_scan(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        {
            int32_t ax0, ax1, ay0, ay1;
            area_to_light(sim, &ax0, &ax1, &ay0, &ay1);
            rc = visual_scan(sim, ax0, ay0, ax1, ay1, &sc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tape_sc_put(sim, &sc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (sim->in_world_tick) {
        /* In-world ticks read the counts of the last SceneMetrics export:
         * full-mode tapes run the client's LightingEngine ExportMetrics scan
         * every 4 ticks (strip 0083, tr_scene_metrics_lighting_step) and
         * ForceUpdateBiomes scans on respawn. Abort-mode tapes skip the
         * periodic scan by design, so there the counts stay zero (every
         * EnoughTilesFor* false) until a respawn. */
        if (tape_sc_get(sim))
            sc = *tape_sc_get(sim);
        else
            memset(&sc, 0, sizeof(sc));
    } else {
        rc = scan_and_export(sim, p, &sc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (persist_scene == 0)
        sim->world.scene_metrics = saved_sm;

    bits_set(&p->zone1, 0, 0); /* ZoneDungeon */
    if (sc.dungeon_tiles >= TR_BIOME_DUNGEON_THRESHOLD
        && (double)center_y > sim->world.world_surface * 16.0) {
        int32_t num = tr_f32_to_i32(center_x / 16.0f);
        int32_t num2 = tr_f32_to_i32(center_y / 16.0f);
        if (tile_read(sim, num, num2, &tile_type, &wall, &active, NULL, NULL,
                      NULL, NULL) == 0) {
            wall_dungeon = 0;
            if ((int32_t)wall < TR_BIOME_WALL_DUNGEON_CAP)
                wall_dungeon = sim->world.wall_dungeon[wall] ? 1 : 0;
            if (wall_dungeon)
                bits_set(&p->zone1, 0, 1);
        }
    }

    bits_set(&p->zone4, 5, 0); /* ZoneLihzhardTemple */
    if (tile_read(sim, cx, cy, &tile_type, &wall, &active, NULL, NULL,
                  NULL, NULL) == 0 && wall == 87)
        bits_set(&p->zone4, 5, 1);

    /* Framing.GetTileSafely(Center) Player.cs:13990 / Framing.cs:402. */
    behind = 0;
    if (tile_read(sim, cx, cy, &tile_type, &wall, &active, NULL, NULL,
                  NULL, NULL) == 0 && wall > 0)
        behind = 1;
    p->behind_back_wall = behind ? 1 : 0;

    desert = (p->zone2.value & (1u << 5)) ? 1 : 0;
    if (behind && desert && (double)center_y > sim->world.world_surface) {
        if (tr_wall_sets_conversion_sandstone((int32_t)wall)
            || tr_wall_sets_conversion_hardened_sand((int32_t)wall))
            bits_set(&p->zone2, 7, 1);
    } else {
        bits_set(&p->zone2, 7, 0);
    }

    if (behind && (wall == 184 || wall == 180))
        bits_set(&p->zone4, 1, 1);
    else
        bits_set(&p->zone4, 1, 0);

    if (behind && (wall == 183 || wall == 178))
        bits_set(&p->zone4, 2, 1);
    else
        bits_set(&p->zone4, 2, 0);

    if (behind && (wall == 108 || wall == 86))
        bits_set(&p->zone4, 3, 1);
    else
        bits_set(&p->zone4, 3, 0);

    if (behind && wall >= 48 && wall <= 53)
        bits_set(&p->zone4, 4, 1);
    else
        bits_set(&p->zone4, 4, 0);

    flag = ((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0
            && sim->world.screen_position.y / 16.0f
               < (float)(sim->world.max_tiles_y - 330 - 100));
    zone_shimmer = (sc.shimmer_tiles >= TR_BIOME_SHIMMER_THRESHOLD && flag) ? 1 : 0;
    bits_set(&p->zone5, 0, zone_shimmer);
    bits_set(&p->zone1, 1, sc.evil_tiles >= TR_BIOME_CORRUPTION_THRESHOLD);
    bits_set(&p->zone1, 6, sc.blood_tiles >= TR_BIOME_CRIMSON_THRESHOLD);
    bits_set(&p->zone1, 2, sc.holy_tiles >= TR_BIOME_HALLOW_THRESHOLD);
    bits_set(&p->zone1, 4,
             (sc.jungle_tiles >= TR_BIOME_JUNGLE_THRESHOLD
              && p->position.y / 16.0f < (float)underworld) ? 1 : 0);
    bits_set(&p->zone1, 5, sc.snow_tiles >= TR_BIOME_SNOW_THRESHOLD);
    bits_set(&p->zone2, 5, sc.sand_tiles >= TR_BIOME_DESERT_THRESHOLD);
    bits_set(&p->zone2, 6, sc.mushroom_tiles >= TR_BIOME_MUSHROOM_THRESHOLD);
    bits_set(&p->zone1, 3, sc.meteor_tiles >= TR_BIOME_METEOR_THRESHOLD);
    bits_set(&p->zone1, 7, sc.water_candle > 0);
    bits_set(&p->zone2, 0, sc.peace_candle > 0);
    bits_set(&p->zone4, 7, sc.shadow_candle > 0);
    bits_set(&p->zone4, 6, sc.graveyard_tiles >= TR_BIOME_GRAVEYARD_THRESHOLD);
    update_graveyard(sim, p, sc.graveyard_tiles);

    if ((p->has_garden_gnome_nearby ? 1 : 0) != sc.has_garden_gnome) {
        p->luck_needs_sync = 1;
        p->has_garden_gnome_nearby = (uint8_t)(sc.has_garden_gnome ? 1 : 0);
    }

    bits_set(&p->zone3, 4, cy > underworld ? 1 : 0);
    bits_set(&p->zone3, 3,
             (cy <= underworld && (double)cy > sim->world.rock_layer) ? 1 : 0);
    bits_set(&p->zone3, 2,
             ((double)cy <= sim->world.rock_layer
              && (double)cy > sim->world.world_surface) ? 1 : 0);
    bits_set(&p->zone3, 1,
             ((double)cy <= sim->world.world_surface
              && (double)cy > sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    bits_set(&p->zone3, 0,
             ((double)cy <= sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    bits_set(&p->zone3, 5, tr_tick_ocean_depths(sim, cx, cy) ? 1 : 0);
    bits_set(&p->zone3, 6,
             (sim->world.raining && (double)cy <= sim->world.world_surface) ? 1 : 0);
    if (sim->world.remix_world) {
        bits_set(&p->zone3, 7,
                 ((double)cy >= sim->world.rock_layer
                  && (p->zone2.value & (1u << 5))
                  && !(p->zone3.value & (1u << 5))
                  && sim->world.sandstorm_happening) ? 1 : 0);
    } else {
        bits_set(&p->zone3, 7,
                 ((double)cy <= sim->world.world_surface
                  && (p->zone2.value & (1u << 5))
                  && !(p->zone3.value & (1u << 5))
                  && sim->world.sandstorm_happening) ? 1 : 0);
    }

    bits_set(&p->zone2, 4, 0); /* ZoneTowerStardust */
    bits_set(&p->zone2, 3, 0); /* ZoneTowerNebula */
    bits_set(&p->zone2, 2, 0); /* ZoneTowerVortex */
    bits_set(&p->zone2, 1, 0); /* ZoneTowerSolar */
    bits_set(&p->zone4, 0, 0); /* ZoneOldOneArmy */
    for (i = 0; i < 200; i++) {
        tr_tick_npc_t *npc;
        if (i >= TR_TICK_SIM_NPC_CAP)
            break;
        npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        if (npc->type == 493) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 4, 1);
        } else if (npc->type == 507) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 3, 1);
        } else if (npc->type == 422) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 2, 1);
        } else if (npc->type == 517) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 1, 1);
        } else if (npc->type == 549) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone4, 0, 1);
        }
    }

    num7 = sim->world.shimmer_alpha;
    if (can_see_shimmer_effects(sim, p, zone_shimmer)) {
        num5 *= 1.0f;
        num6 *= 0.7f;
        if (num7 < 1.0f) {
            num7 += 0.025f;
            if (num7 > 1.0f)
                num7 = 1.0f;
        }
        if (num7 >= 0.5f) {
            /* Player.cs 14110-14113 (critters lane). */
            sim->world.shimmer_darken = fminf(fmaxf(sim->world.shimmer_darken + 0.025f, 0.0f), 1.0f);
            sim->world.shimmer_brighten_delay = 4.0f;
        }
    } else if (num7 > 0.0f) {
        /* Player.cs 14115-14124 (critters lane). */
        sim->world.shimmer_darken = fminf(fmaxf(sim->world.shimmer_darken - 0.05f, 0.0f), 1.0f);
        if (sim->world.shimmer_darken == 0.0f && sim->world.shimmer_brighten_delay > 0.0f)
            sim->world.shimmer_brighten_delay -= 1.0f;
        if (sim->world.shimmer_brighten_delay == 0.0f)
            num7 -= 0.05f;
        if (num7 < 0.0f)
            num7 = 0.0f;
    }
    sim->world.shimmer_alpha = num7;

    if (sim->world.get_good_world) {
        /* Player.cs 14128-14146: an Eater's Head (245) within 2000 px cuts
         * the decay to 0.6x, else jungle temple 0.88x, dungeon 0.94x. */
        int flag7 = 0;
        int n = sim->npc_count < 200 ? sim->npc_count : 200;
        int32_t k;

        for (k = 0; k < n; k++) {
            /* NPC.FindFirstNPC(245). */
            if (sim->npcs[k].active && sim->npcs[k].type == 245) {
                if (npc_center_dist(p, &sim->npcs[k]) < 2000.0f)
                    flag7 = 1;
                break;
            }
        }
        if (flag7) {
            num5 *= 0.6f;
            num6 *= 0.6f;
        } else if (p->zone4.value & (1u << 5)) {
            /* ZoneLihzhardTemple. */
            num5 *= 0.88f;
            num6 *= 0.88f;
        } else if (p->zone1.value & 1u) {
            /* ZoneDungeon. */
            num5 *= 0.94f;
            num6 *= 0.94f;
        }
    }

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

    /* BiomeLoader.UpdateBiomes: no ModPlayer hooks on this fixture. */

    /* ManageSpecialBiomeVisuals Player.cs:14188. SkyManager.Instance and
     * Filters.Scene are null on the dedicated-server oracle. The NRE is
     * swallowed by Main.ignoreErrors (Main.cs:533) and aborts Player.Update.
     * Returning here reproduces that after-state. Under strip 0107 (client
     * mode) the SkyManager part runs on the real skies. */
    tr_client_skies_update_biomes(sim, p);
    return TR_TICK_OK;
}

int tr_player_update_biomes(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.Update calls UpdateBiomes after restore; skipped SceneMetrics
     * auto-properties are 0 and the packed object stays at the loaded
     * Reset() values. Persist only the named player.UpdateBiomes phase. */
    return tr_player_update_biomes_ex(sim, p, 0);
}

int tr_tick_player_update_biomes(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player.UpdateBiomes",
                                (int)slot);
    if (!sim->players[slot].active)
        return TR_TICK_OK;
    return tr_player_update_biomes_ex(sim, &sim->players[slot], 1);
}

void tr_player_biomes_sim_reset(tr_tick_sim_t *sim)
{
    /* Per-load state (tr_player_sim_reset): the tape scene counts belong to
     * the previous load; the ore points are rewritten before each read. */
    if (sim && sim->pool_ptr[TR_PF_POOL_TAPE_SCENE])
        ((tape_scene_pool_t *)sim->pool_ptr[TR_PF_POOL_TAPE_SCENE])->set = 0;
}
