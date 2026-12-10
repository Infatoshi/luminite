#include "terraria/worldgen_terrain.h"

#include <math.h>
#include <string.h>

#include "terraria/numeric.h"

enum {
    SITE_T_SURFACE = 100,
    SITE_T_ROCK = 101,
    SITE_T_REMIX_ROCK = 102,
    SITE_T_FEATURE = 103,
    SITE_T_FEATURE_TIME = 104,
    SITE_T_PLATEAU_TIME = 105,
    SITE_T_CENTER = 106,
    SITE_T_OFFSET = 107,
    SITE_T_ROCK_STEP = 108,
    SITE_T_ROCK_DELTA = 109,
    SITE_T_WATER = 110,
    SITE_T_LAVA = 111
};

enum { TR_TERRAIN_HISTORY = 500 };

typedef struct {
    double heights[TR_TERRAIN_HISTORY];
    int32_t index;
} surface_history_t;

static double history_get(const surface_history_t *h, int32_t index)
{
    int32_t i = (index + h->index) % TR_TERRAIN_HISTORY;
    if (i < 0) {
        i += TR_TERRAIN_HISTORY;
    }
    return h->heights[i];
}

static void history_set(surface_history_t *h, int32_t index, double value)
{
    int32_t i = (index + h->index) % TR_TERRAIN_HISTORY;
    if (i < 0) {
        i += TR_TERRAIN_HISTORY;
    }
    h->heights[i] = value;
}

static void history_record(surface_history_t *h, double height)
{
    h->heights[h->index] = height;
    h->index = (h->index + 1) % TR_TERRAIN_HISTORY;
}

static double clamp_d(double value, double min_v, double max_v)
{
    if (value > max_v) {
        return max_v;
    }
    if (value < min_v) {
        return min_v;
    }
    return value;
}

static int in_world(const tr_world_t *world, int32_t x, int32_t y)
{
    return world != NULL && x >= 0 && y >= 0 && x < world->width && y < world->height;
}

double tr_terrain_surface_offset(tr_rng_stream_t *rng,
                                 enum tr_terrain_feature feature,
                                 uint32_t flags)
{
    double n = 0.0;
    int special = ((flags & (TR_WG_FLAG_DRUNK | TR_WG_FLAG_GET_GOOD | TR_WG_FLAG_REMIX)) != 0)
                  && tr_rng_next_max(rng, 2, SITE_T_OFFSET) == 0;
    if (special) {
        switch (feature) {
        case TR_TERRAIN_PLATEAU:
            while (tr_rng_next_range(rng, 0, 6, SITE_T_OFFSET) == 0) {
                n += (double)tr_rng_next_range(rng, -1, 2, SITE_T_OFFSET);
            }
            break;
        case TR_TERRAIN_HILL:
            while (tr_rng_next_range(rng, 0, 3, SITE_T_OFFSET) == 0) {
                n -= 1.0;
            }
            while (tr_rng_next_range(rng, 0, 10, SITE_T_OFFSET) == 0) {
                n += 1.0;
            }
            break;
        case TR_TERRAIN_DALE:
            while (tr_rng_next_range(rng, 0, 3, SITE_T_OFFSET) == 0) {
                n += 1.0;
            }
            while (tr_rng_next_range(rng, 0, 10, SITE_T_OFFSET) == 0) {
                n -= 1.0;
            }
            break;
        case TR_TERRAIN_MOUNTAIN:
            while (tr_rng_next_range(rng, 0, 3, SITE_T_OFFSET) != 0) {
                n -= 1.0;
            }
            while (tr_rng_next_range(rng, 0, 6, SITE_T_OFFSET) == 0) {
                n += 1.0;
            }
            break;
        case TR_TERRAIN_VALLEY:
            while (tr_rng_next_range(rng, 0, 3, SITE_T_OFFSET) != 0) {
                n += 1.0;
            }
            while (tr_rng_next_range(rng, 0, 5, SITE_T_OFFSET) == 0) {
                n -= 1.0;
            }
            break;
        }
        return n;
    }

    switch (feature) {
    case TR_TERRAIN_PLATEAU:
        while (tr_rng_next_range(rng, 0, 7, SITE_T_OFFSET) == 0) {
            n += (double)tr_rng_next_range(rng, -1, 2, SITE_T_OFFSET);
        }
        break;
    case TR_TERRAIN_HILL:
        while (tr_rng_next_range(rng, 0, 4, SITE_T_OFFSET) == 0) {
            n -= 1.0;
        }
        while (tr_rng_next_range(rng, 0, 10, SITE_T_OFFSET) == 0) {
            n += 1.0;
        }
        break;
    case TR_TERRAIN_DALE:
        while (tr_rng_next_range(rng, 0, 4, SITE_T_OFFSET) == 0) {
            n += 1.0;
        }
        while (tr_rng_next_range(rng, 0, 10, SITE_T_OFFSET) == 0) {
            n -= 1.0;
        }
        break;
    case TR_TERRAIN_MOUNTAIN:
        while (tr_rng_next_range(rng, 0, 2, SITE_T_OFFSET) == 0) {
            n -= 1.0;
        }
        while (tr_rng_next_range(rng, 0, 6, SITE_T_OFFSET) == 0) {
            n += 1.0;
        }
        break;
    case TR_TERRAIN_VALLEY:
        while (tr_rng_next_range(rng, 0, 2, SITE_T_OFFSET) == 0) {
            n += 1.0;
        }
        while (tr_rng_next_range(rng, 0, 5, SITE_T_OFFSET) == 0) {
            n -= 1.0;
        }
        break;
    }
    return n;
}

void tr_terrain_fill_column(tr_world_t *world,
                            int32_t x,
                            double world_surface,
                            double rock_layer)
{
    int32_t y;
    if (!world || x < 0 || x >= world->width) {
        return;
    }
    for (y = 0; (double)y < world_surface; y++) {
        if (!in_world(world, x, y)) {
            break;
        }
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits &= ~TR_STATE_ACTIVE;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
    for (y = tr_f64_to_i32(world_surface); y < world->height; y++) {
        if (!in_world(world, x, y)) {
            break;
        }
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits |= TR_STATE_ACTIVE;
        world->tile_type[id] = ((double)y < rock_layer) ? (uint16_t)TR_TILE_DIRT
                                                       : (uint16_t)TR_TILE_STONE;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
}

void tr_terrain_retarget_column(tr_world_t *world, int32_t x, double world_surface)
{
    int32_t y;
    if (!world || x < 0 || x >= world->width) {
        return;
    }
    for (y = 0; (double)y < world_surface; y++) {
        if (!in_world(world, x, y)) {
            break;
        }
        size_t id = tr_tile_id(world, x, y);
        world->state[id].bits &= ~TR_STATE_ACTIVE;
        world->state[id].frame_x = -1;
        world->state[id].frame_y = -1;
    }
    for (y = tr_f64_to_i32(world_surface); y < world->height; y++) {
        int active;
        if (!in_world(world, x, y)) {
            break;
        }
        size_t id = tr_tile_id(world, x, y);
        active = (world->state[id].bits & TR_STATE_ACTIVE) != 0;
        if (world->tile_type[id] != (uint16_t)TR_TILE_STONE || !active) {
            world->state[id].bits |= TR_STATE_ACTIVE;
            world->tile_type[id] = (uint16_t)TR_TILE_DIRT;
            world->state[id].frame_x = -1;
            world->state[id].frame_y = -1;
        }
    }
}

static void retarget_surface_history(tr_world_t *world,
                                     surface_history_t *history,
                                     int32_t target_x,
                                     double target_height)
{
    int32_t i;
    int32_t j;
    int32_t k;
    for (i = 0; i < TR_TERRAIN_HISTORY / 2; i++) {
        if (history_get(history, TR_TERRAIN_HISTORY - 1) <= target_height) {
            break;
        }
        for (j = 0; j < TR_TERRAIN_HISTORY - i * 2; j++) {
            double n = history_get(history, TR_TERRAIN_HISTORY - j - 1);
            n -= 1.0;
            history_set(history, TR_TERRAIN_HISTORY - j - 1, n);
            if (n <= target_height) {
                break;
            }
        }
    }
    for (k = 0; k < TR_TERRAIN_HISTORY; k++) {
        double world_surface = history_get(history, TR_TERRAIN_HISTORY - k - 1);
        tr_terrain_retarget_column(world, target_x - k, world_surface);
    }
}

int tr_worldgen_terrain(tr_wg_pass_ctx_t *ctx)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t padding;
    enum tr_terrain_feature feature;
    int32_t feature_time;
    double surface;
    double rock;
    double surface_low;
    double surface_high;
    double rock_low;
    double rock_high;
    double beach_cap;
    surface_history_t history;
    int32_t x;
    int32_t width;
    int32_t height;
    uint32_t flags;

    if (!ctx || !ctx->world || !ctx->gen_rand) {
        return -1;
    }
    world = ctx->world;
    rng = ctx->gen_rand;
    width = world->width;
    height = world->height;
    if (width <= 0 || height <= 0) {
        return -1;
    }
    flags = ctx->flags;
    padding = ctx->flat_beach_padding;

    feature = TR_TERRAIN_PLATEAU;
    feature_time = 0;
    surface = (double)height * 0.3;
    surface *= (double)tr_rng_next_range(rng, 90, 110, SITE_T_SURFACE) * 0.005;
    rock = surface + (double)height * 0.2;
    rock *= (double)tr_rng_next_range(rng, 90, 110, SITE_T_ROCK) * 0.01;
    if ((flags & TR_WG_FLAG_REMIX) != 0) {
        rock = (double)height * 0.5;
        if (width > 2500) {
            rock = (double)height * 0.6;
        }
        rock *= (double)tr_rng_next_range(rng, 95, 106, SITE_T_REMIX_ROCK) * 0.01;
    }

    surface_low = surface;
    surface_high = surface;
    rock_low = rock;
    rock_high = rock;
    beach_cap = (double)height * 0.23;
    memset(&history, 0, sizeof(history));
    feature_time = ctx->left_beach_end + padding;

    for (x = 0; x < width; x++) {
        double min_surface;
        double max_surface;
        if (surface < surface_low) {
            surface_low = surface;
        }
        if (surface > surface_high) {
            surface_high = surface;
        }
        if (rock < rock_low) {
            rock_low = rock;
        }
        if (rock > rock_high) {
            rock_high = rock;
        }
        if (feature_time <= 0) {
            feature = (enum tr_terrain_feature)tr_rng_next_range(rng, 0, 5, SITE_T_FEATURE);
            feature_time = tr_rng_next_range(rng, 5, 40, SITE_T_FEATURE_TIME);
            if (feature == TR_TERRAIN_PLATEAU) {
                feature_time *= tr_f64_to_i32((double)tr_rng_next_range(rng, 5, 30, SITE_T_PLATEAU_TIME) * 0.2);
            }
        }
        feature_time--;
        if ((double)x > (double)width * 0.45 && (double)x < (double)width * 0.55
            && (feature == TR_TERRAIN_MOUNTAIN || feature == TR_TERRAIN_VALLEY)) {
            feature = (enum tr_terrain_feature)tr_rng_next_max(rng, 3, SITE_T_CENTER);
        }
        if ((double)x > (double)width * 0.48 && (double)x < (double)width * 0.52) {
            feature = TR_TERRAIN_PLATEAU;
        }
        surface += tr_terrain_surface_offset(rng, feature, flags);
        min_surface = 0.17;
        max_surface = 0.26;
        if ((flags & TR_WG_FLAG_DRUNK) != 0) {
            min_surface = 0.15;
            max_surface = 0.28;
        }
        if (x < ctx->left_beach_end + padding || x > ctx->right_beach_start - padding) {
            surface = clamp_d(surface, (double)height * 0.17, beach_cap);
        } else if (surface < (double)height * min_surface) {
            surface = (double)height * min_surface;
            feature_time = 0;
        } else if (surface > (double)height * max_surface) {
            surface = (double)height * max_surface;
            feature_time = 0;
        }
        while (tr_rng_next_range(rng, 0, 3, SITE_T_ROCK_STEP) == 0) {
            rock += (double)tr_rng_next_range(rng, -2, 3, SITE_T_ROCK_DELTA);
        }
        if ((flags & TR_WG_FLAG_REMIX) != 0) {
            if (width > 2500) {
                if (rock > (double)height * 0.7) {
                    rock -= 1.0;
                }
            } else if (rock > (double)height * 0.6) {
                rock -= 1.0;
            }
        } else {
            if (rock < surface + (double)height * 0.06) {
                rock += 1.0;
            }
            if (rock > surface + (double)height * 0.35) {
                rock -= 1.0;
            }
        }
        history_record(&history, surface);
        tr_terrain_fill_column(world, x, surface, rock);
        if (x == ctx->right_beach_start - padding) {
            if (surface > beach_cap) {
                retarget_surface_history(world, &history, x, beach_cap);
            }
            feature = TR_TERRAIN_PLATEAU;
            feature_time = width - x;
        }
    }

    ctx->main_world_surface = (double)tr_f64_to_i32(surface_high + 25.0);
    ctx->main_rock_layer = rock_high;
    {
        double quantized = (double)(tr_f64_to_i32((ctx->main_rock_layer - ctx->main_world_surface) / 6.0) * 6);
        ctx->main_rock_layer = (double)tr_f64_to_i32(ctx->main_world_surface + quantized);
    }
    ctx->water_line = tr_f64_to_i32(ctx->main_rock_layer + (double)height) / 2
                      + tr_rng_next_range(rng, -100, 20, SITE_T_WATER);
    ctx->lava_line = ctx->water_line + tr_rng_next_range(rng, 50, 80, SITE_T_LAVA);
    if ((flags & TR_WG_FLAG_REMIX) != 0) {
        ctx->lava_line = tr_f64_to_i32(ctx->main_world_surface * 4.0 + rock) / 5;
    }
    if (rock_low < surface_high + 20.0) {
        double middle = (rock_low + surface_high) / 2.0;
        double gap = rock_low - surface_high;
        if (gap < 0.0) {
            gap = -gap;
        }
        if (gap < 20.0) {
            gap = 20.0;
        }
        rock_low = middle + gap / 2.0;
        surface_high = middle - gap / 2.0;
    }
    ctx->gen_rock_layer = rock;
    ctx->gen_rock_layer_high = rock_high;
    ctx->gen_rock_layer_low = rock_low;
    ctx->gen_world_surface = surface;
    ctx->gen_world_surface_high = surface_high;
    ctx->gen_world_surface_low = surface_low;
    return 0;
}
