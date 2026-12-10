#include "terraria/worldgen_dunes.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"

enum {
    SITE_D_COUNT = 200,
    SITE_D_POINT_X = 201,
    SITE_D_POINT_Y = 202,
    SITE_D_HEIGHT = 203,
    SITE_D_WIDTH = 204,
    SITE_D_WIND = 205,
    SITE_D_HILL_COUNT = 206,
    SITE_D_HILL_JITTER = 207,
    SITE_D_LARGE_COUNT = 208,
    SITE_D_LARGE_JITTER = 209,
    SITE_D_HILL_WIND = 210,
    SITE_D_PYRAMID = 211,
    SITE_D_PYRAMID_X = 212
};

static int in_world(const tr_world_t *world, int32_t x, int32_t y)
{
    return world != NULL && x >= 0 && y >= 0 && x < world->width && y < world->height;
}

static int default_type_solid(uint16_t type)
{
    return type == (uint16_t)TR_TILE_DIRT
        || type == (uint16_t)TR_TILE_STONE
        || type == (uint16_t)TR_TILE_SAND;
}

static int type_solid(const tr_wg_pass_ctx_t *ctx, uint16_t type)
{
    if (ctx && ctx->type_is_solid) {
        return ctx->type_is_solid(type);
    }
    return default_type_solid(type);
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    if (!in_world(world, x, y)) {
        return 0;
    }
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int tile_actuated(const tr_world_t *world, int32_t x, int32_t y)
{
    if (!in_world(world, x, y)) {
        return 0;
    }
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTUATED) != 0;
}

static int tile_empty(const tr_world_t *world, int32_t x, int32_t y)
{
    if (!in_world(world, x, y)) {
        return 1;
    }
    if (tile_active(world, x, y)) {
        return tile_actuated(world, x, y);
    }
    return 1;
}

static int solid_or_sloped(const tr_wg_pass_ctx_t *ctx, int32_t x, int32_t y)
{
    const tr_world_t *world;
    size_t id;
    if (!ctx || !ctx->world) {
        return 0;
    }
    world = ctx->world;
    if (!in_world(world, x, y) || !tile_active(world, x, y) || tile_actuated(world, x, y)) {
        return 0;
    }
    id = tr_tile_id(world, x, y);
    return type_solid(ctx, world->tile_type[id]);
}

static int can_pound_tile(const tr_wg_pass_ctx_t *ctx, int32_t x, int32_t y)
{
    const tr_world_t *world;
    uint16_t type;
    uint16_t above;
    if (!ctx || !ctx->world) {
        return 0;
    }
    world = ctx->world;
    if (!in_world(world, x, y) || !in_world(world, x, y - 1) || !in_world(world, x, y + 1)) {
        return 0;
    }
    if (!tile_active(world, x, y)) {
        return 0;
    }
    type = world->tile_type[tr_tile_id(world, x, y)];
    switch (type) {
    case 10:
    case 48:
    case 137:
    case 138:
    case 232:
    case 380:
    case 387:
    case 388:
    case 476:
    case 484:
    case 664:
    case 665:
        return 0;
    default:
        if (type == 190 || type == 30) {
            return 0;
        }
        break;
    }
    if (tile_active(world, x, y - 1)) {
        above = world->tile_type[tr_tile_id(world, x, y - 1)];
        switch (above) {
        case 21:
        case 26:
        case 77:
        case 88:
        case 235:
        case 237:
        case 441:
        case 467:
        case 468:
        case 470:
        case 475:
        case 488:
        case 597:
            return 0;
        default:
            break;
        }
    }
    return 1;
}

static void set_half_brick(tr_world_t *world, size_t id, int on)
{
    if (on) {
        world->state[id].bits |= TR_STATE_HALF_BLOCK;
    } else {
        world->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    }
}

static void set_slope(tr_world_t *world, size_t id, uint32_t slope)
{
    uint32_t bits = world->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    world->state[id].bits = bits;
}

void tr_dunes_smooth_slope(tr_wg_pass_ctx_t *ctx, int32_t x, int32_t y, int apply_to_neighbors)
{
    tr_world_t *world;
    size_t id;
    int flag;
    int flag2;
    int flag3;
    int flag4;
    int flag5;
    int packed;
    if (!ctx || !ctx->world) {
        return;
    }
    world = ctx->world;
    if (apply_to_neighbors) {
        tr_dunes_smooth_slope(ctx, x + 1, y, 0);
        tr_dunes_smooth_slope(ctx, x - 1, y, 0);
        tr_dunes_smooth_slope(ctx, x, y + 1, 0);
        tr_dunes_smooth_slope(ctx, x, y - 1, 0);
    }
    if (!in_world(world, x, y) || !can_pound_tile(ctx, x, y) || !solid_or_sloped(ctx, x, y)) {
        return;
    }
    id = tr_tile_id(world, x, y);
    flag = !tile_empty(world, x, y - 1);
    flag2 = !solid_or_sloped(ctx, x, y - 1) && flag;
    flag3 = solid_or_sloped(ctx, x, y + 1);
    flag4 = solid_or_sloped(ctx, x - 1, y);
    flag5 = solid_or_sloped(ctx, x + 1, y);
    packed = ((flag ? 1 : 0) << 3) | ((flag3 ? 1 : 0) << 2) | ((flag4 ? 1 : 0) << 1)
             | (flag5 ? 1 : 0);
    switch (packed) {
    case 10:
        if (!flag2) {
            set_half_brick(world, id, 0);
            set_slope(world, id, 3);
        }
        break;
    case 9:
        if (!flag2) {
            set_half_brick(world, id, 0);
            set_slope(world, id, 4);
        }
        break;
    case 6:
        set_half_brick(world, id, 0);
        set_slope(world, id, 1);
        break;
    case 5:
        set_half_brick(world, id, 0);
        set_slope(world, id, 2);
        break;
    case 4:
        set_slope(world, id, 0);
        set_half_brick(world, id, 1);
        break;
    default:
        set_half_brick(world, id, 0);
        set_slope(world, id, 0);
        break;
    }
}

static double lerp_d(double a, double b, double t)
{
    return a + (b - a) * t;
}

tr_point_i32_t tr_dunes_vector2d_lerp_to_point(double ax, double ay,
                                               double bx, double by,
                                               double amount)
{
    tr_point_i32_t p;
    p.x = tr_f64_to_i32(lerp_d(ax, bx, amount));
    p.y = tr_f64_to_i32(lerp_d(ay, by, amount));
    return p;
}

int32_t tr_dunes_scale_value(int32_t value,
                             int32_t scale_mode,
                             int32_t world_width,
                             int32_t world_height)
{
    double scale = 1.0;
    switch (scale_mode) {
    case TR_WG_SCALE_WORLD_AREA:
        scale = ((double)world_width * (double)world_height) / 5040000.0;
        break;
    case TR_WG_SCALE_WORLD_WIDTH:
        scale = (double)world_width / 4200.0;
        break;
    default:
        scale = 1.0;
        break;
    }
    return tr_f64_to_i32(scale * (double)value);
}

int32_t tr_dunes_range_next(tr_rng_stream_t *rng,
                            int32_t minimum,
                            int32_t maximum,
                            int32_t scale_mode,
                            int32_t world_width,
                            int32_t world_height,
                            uint32_t site)
{
    int32_t lo = tr_dunes_scale_value(minimum, scale_mode, world_width, world_height);
    int32_t hi = tr_dunes_scale_value(maximum, scale_mode, world_width, world_height);
    return tr_rng_next_range(rng, lo, hi + 1, site);
}

tr_point_i32_t tr_dunes_random_world_point(tr_rng_stream_t *rng,
                                           int32_t world_width,
                                           int32_t world_height,
                                           int32_t top,
                                           int32_t right,
                                           int32_t bottom,
                                           int32_t left)
{
    tr_point_i32_t p;
    p.x = tr_rng_next_range(rng, left, world_width - right, SITE_D_POINT_X);
    p.y = tr_rng_next_range(rng, top, world_height - bottom, SITE_D_POINT_Y);
    return p;
}

int16_t tr_dunes_surface_at(const tr_dunes_surface_map_t *map, int32_t absolute_x)
{
    int32_t i;
    if (!map) {
        return 0;
    }
    i = absolute_x - map->x;
    if (i < 0 || i >= map->width) {
        return 0;
    }
    return map->heights[i];
}

int tr_dunes_surface_map_from_area(tr_dunes_surface_map_t *map,
                                   const tr_wg_pass_ctx_t *ctx,
                                   int32_t start_x,
                                   int32_t width)
{
    const tr_world_t *world;
    int32_t scan;
    int32_t i;
    int32_t max_h;
    int32_t min_h;
    int32_t sum;
    if (!map || !ctx || !ctx->world || width <= 0 || width > TR_DUNES_SURFACE_MAX) {
        return -1;
    }
    world = ctx->world;
    memset(map, 0, sizeof(*map));
    map->x = start_x;
    map->width = width;
    scan = world->height / 2;
    max_h = 0;
    min_h = INT32_MAX;
    sum = 0;
    for (i = start_x; i < start_x + width; i++) {
        int found = 0;
        int32_t surface_y = 0;
        int32_t y;
        for (y = 50; y < 50 + scan; y++) {
            if (in_world(world, i, y) && tile_active(world, i, y)) {
                uint16_t type = world->tile_type[tr_tile_id(world, i, y)];
                if (type == (uint16_t)TR_TILE_CLOUDS
                    || type == (uint16_t)TR_TILE_RAIN_CLOUD
                    || type == (uint16_t)TR_TILE_SNOW_CLOUD) {
                    found = 0;
                } else if (!found) {
                    surface_y = y;
                    found = 1;
                }
            }
            if (!found) {
                surface_y = scan + 50;
            }
        }
        map->heights[i - start_x] = tr_i32_to_i16(surface_y);
        sum += surface_y;
        if (surface_y > max_h) {
            max_h = surface_y;
        }
        if (surface_y < min_h) {
            min_h = surface_y;
        }
    }
    if ((double)max_h > ctx->main_world_surface - 10.0) {
        max_h = tr_f64_to_i32(ctx->main_world_surface) - 10;
    }
    map->bottom = max_h;
    map->top = min_h;
    map->average = (double)sum / (double)width;
    return 0;
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0) {
        return -v;
    }
    return v;
}

void tr_dunes_place_curved_line(tr_wg_pass_ctx_t *ctx,
                                tr_point_i32_t start,
                                tr_point_i32_t end,
                                tr_point_i32_t anchor_offset,
                                const tr_dunes_surface_map_t *surface,
                                tr_rect_i32_t area)
{
    tr_world_t *world;
    tr_point_i32_t p;
    tr_point_i32_t previous;
    double step;
    double amount;
    int32_t center_x;
    if (!ctx || !ctx->world || !surface) {
        return;
    }
    world = ctx->world;
    p.x = (start.x + end.x) / 2 + anchor_offset.x;
    p.y = (start.y + end.y) / 2 + anchor_offset.y;
    step = 0.5 / ((double)end.x - (double)start.x);
    previous.x = -1;
    previous.y = -1;
    center_x = area.x + area.width / 2;
    for (amount = 0.0; amount <= 1.0; amount += step) {
        double ax = lerp_d((double)start.x, (double)p.x, amount);
        double ay = lerp_d((double)start.y, (double)p.y, amount);
        double bx = lerp_d((double)p.x, (double)end.x, amount);
        double by = lerp_d((double)p.y, (double)end.y, amount);
        tr_point_i32_t q = tr_dunes_vector2d_lerp_to_point(ax, ay, bx, by, amount);
        int32_t distance;
        int32_t bottom;
        int32_t y;
        if (q.x == previous.x && q.y == previous.y) {
            continue;
        }
        previous = q;
        distance = area.width / 2 - i32_abs(q.x - center_x);
        {
            int64_t extra = (int64_t)tr_f64_to_i32(sqrt((double)distance) * 3.0);
            int64_t bottom64 = (int64_t)tr_dunes_surface_at(surface, q.x) + extra;
            if (bottom64 > (int64_t)INT32_MAX) {
                bottom = INT32_MAX;
            } else if (bottom64 < (int64_t)INT32_MIN) {
                bottom = INT32_MIN;
            } else {
                bottom = (int32_t)bottom64;
            }
        }
        for (y = q.y - 10; y < q.y; y++) {
            size_t id;
            if (!in_world(world, q.x, y)) {
                continue;
            }
            id = tr_tile_id(world, q.x, y);
            if (tile_active(world, q.x, y) && world->tile_type[id] != (uint16_t)TR_TILE_SAND) {
                tr_tile_clear(world, id);
            }
        }
        for (y = q.y; y < bottom; y++) {
            if (!in_world(world, q.x, y)) {
                continue;
            }
            tr_tile_reset_to_type(world, tr_tile_id(world, q.x, y), (uint16_t)TR_TILE_SAND);
            tr_dunes_smooth_slope(ctx, q.x, y, 1);
        }
    }
}

static void place_hill(tr_wg_pass_ctx_t *ctx,
                       int32_t start_x,
                       int32_t end_x,
                       double scale,
                       enum tr_dunes_wind wind,
                       const tr_dunes_surface_map_t *surface,
                       tr_rect_i32_t area)
{
    tr_point_i32_t start;
    tr_point_i32_t end;
    tr_point_i32_t mid;
    tr_point_i32_t down;
    tr_point_i32_t up;
    int32_t max_offset;
    int32_t min_offset;
    start.x = start_x;
    start.y = (int32_t)tr_dunes_surface_at(surface, start_x);
    end.x = end_x;
    end.y = (int32_t)tr_dunes_surface_at(surface, end_x);
    mid.x = (start.x + end.x) / 2;
    mid.y = (start.y + end.y) / 2 - tr_f64_to_i32(35.0 * scale);
    max_offset = (end.x - mid.x) / 4;
    min_offset = (end.x - mid.x) / 16;
    if (wind == TR_DUNES_WIND_LEFT) {
        mid.x -= tr_rng_next_range(ctx->gen_rand, min_offset, max_offset + 1, SITE_D_HILL_WIND);
    } else {
        mid.x += tr_rng_next_range(ctx->gen_rand, min_offset, max_offset + 1, SITE_D_HILL_WIND);
    }
    down.x = 0;
    down.y = tr_f64_to_i32(scale * 12.0);
    up.x = down.x / -2;
    up.y = down.y / -2;
    tr_dunes_place_curved_line(ctx, start, mid,
                               wind != TR_DUNES_WIND_LEFT ? up : down,
                               surface, area);
    tr_dunes_place_curved_line(ctx, mid, end,
                               wind == TR_DUNES_WIND_LEFT ? up : down,
                               surface, area);
}

typedef struct {
    int valid;
    enum tr_dunes_wind wind;
    tr_rect_i32_t area;
    tr_dunes_surface_map_t surface;
} dunes_description_t;

static int create_from_placement(tr_wg_pass_ctx_t *ctx,
                                 dunes_description_t *desc,
                                 tr_point_i32_t origin,
                                 int32_t width,
                                 int32_t height)
{
    memset(desc, 0, sizeof(*desc));
    desc->area.x = origin.x - width / 2;
    desc->area.y = origin.y - height / 2;
    desc->area.width = width;
    desc->area.height = height;
    desc->valid = 1;
    if (tr_dunes_surface_map_from_area(&desc->surface, ctx,
                                       desc->area.x - 20,
                                       desc->area.width + 40) != 0) {
        return -1;
    }
    desc->wind = (tr_rng_next_max(ctx->gen_rand, 2, SITE_D_WIND) != 0) ? TR_DUNES_WIND_RIGHT
                                                                       : TR_DUNES_WIND_LEFT;
    return 0;
}

static void place_single(tr_wg_pass_ctx_t *ctx, const dunes_description_t *desc)
{
    int32_t count;
    int32_t i;
    int32_t large_count;
    double height_scale;
    if (!ctx || !desc) {
        return;
    }
    height_scale = ctx->dunes_height_scale;
    count = tr_rng_next_max(ctx->gen_rand, 3, SITE_D_HILL_COUNT) + 8;
    for (i = 0; i < count - 1; i++) {
        int32_t hill_width = tr_f64_to_i32(2.0 / (double)count * (double)desc->area.width);
        int32_t center = tr_f64_to_i32((double)i / (double)count * (double)desc->area.width
                                       + (double)desc->area.x)
                         + hill_width * 2 / 5;
        double t;
        double curve;
        center += tr_rng_next_range(ctx->gen_rand, -5, 6, SITE_D_HILL_JITTER);
        t = (double)i / (double)(count - 2);
        curve = 1.0 - fabs(t - 0.5) * 2.0;
        place_hill(ctx, center - hill_width / 2, center + hill_width / 2,
                   (curve * 0.3 + 0.2) * height_scale, desc->wind,
                   &desc->surface, desc->area);
    }
    large_count = tr_rng_next_max(ctx->gen_rand, 2, SITE_D_LARGE_COUNT) + 1;
    for (i = 0; i < large_count; i++) {
        int32_t hill_width = desc->area.width / 2;
        int32_t x = desc->area.x + desc->area.width / 2;
        x += tr_rng_next_range(ctx->gen_rand, -10, 11, SITE_D_LARGE_JITTER);
        place_hill(ctx, x - hill_width / 2, x + hill_width / 2,
                   0.8 * height_scale, desc->wind, &desc->surface, desc->area);
    }
    if (ctx->structures && ctx->structures->add_structure) {
        ctx->structures->add_structure(ctx->structures, desc->area, 20);
    }
}

int tr_dunes_biome_place(tr_wg_pass_ctx_t *ctx, tr_point_i32_t origin)
{
    int32_t height1;
    int32_t height2;
    int32_t width1;
    int32_t width2;
    dunes_description_t desc1;
    dunes_description_t desc2;
    tr_point_i32_t p1;
    tr_point_i32_t p2;
    if (!ctx || !ctx->world || !ctx->gen_rand) {
        return -1;
    }
    height1 = tr_f64_to_i32((double)tr_rng_next_range(ctx->gen_rand, 60, 100, SITE_D_HEIGHT)
                            * ctx->dunes_height_scale);
    height2 = tr_f64_to_i32((double)tr_rng_next_range(ctx->gen_rand, 60, 100, SITE_D_HEIGHT)
                            * ctx->dunes_height_scale);
    width1 = tr_dunes_range_next(ctx->gen_rand,
                                 ctx->single_dunes_width_min,
                                 ctx->single_dunes_width_max,
                                 TR_WG_SCALE_NONE,
                                 ctx->world->width,
                                 ctx->world->height,
                                 SITE_D_WIDTH);
    width2 = tr_dunes_range_next(ctx->gen_rand,
                                 ctx->single_dunes_width_min,
                                 ctx->single_dunes_width_max,
                                 TR_WG_SCALE_NONE,
                                 ctx->world->width,
                                 ctx->world->height,
                                 SITE_D_WIDTH);
    p1.x = origin.x - width1 / 2 + 30;
    p1.y = origin.y;
    p2.x = origin.x + width2 / 2 - 30;
    p2.y = origin.y;
    if (create_from_placement(ctx, &desc1, p1, width1, height1) != 0) {
        return -1;
    }
    if (create_from_placement(ctx, &desc2, p2, width2, height2) != 0) {
        return -1;
    }
    place_single(ctx, &desc1);
    place_single(ctx, &desc2);
    return 0;
}

static void record_pyramid(tr_wg_pass_ctx_t *ctx, int32_t x, int32_t y)
{
    if (!ctx->pyr_x || !ctx->pyr_y || ctx->num_pyr < 0
        || ctx->num_pyr >= ctx->pyr_capacity) {
        ctx->num_pyr++;
        return;
    }
    ctx->pyr_x[ctx->num_pyr] = x;
    ctx->pyr_y[ctx->num_pyr] = y;
    ctx->num_pyr++;
}

int tr_worldgen_dunes(tr_wg_pass_ctx_t *ctx)
{
    int32_t count;
    int32_t i;
    double chance;
    double width_scale;
    int32_t width;
    int32_t height;
    if (!ctx || !ctx->world || !ctx->gen_rand) {
        return -1;
    }
    width = ctx->world->width;
    height = ctx->world->height;
    count = tr_dunes_range_next(ctx->gen_rand,
                                ctx->dunes_count_min,
                                ctx->dunes_count_max,
                                ctx->dunes_count_scale,
                                width,
                                height,
                                SITE_D_COUNT);
    {
        int32_t n = count + 3;
        int32_t zi;
        if (n < 0)
            return -1;
        if (ctx->pyr_x && ctx->pyr_y) {
            if (n > ctx->pyr_capacity)
                return -1;
            for (zi = 0; zi < n; zi++) {
                ctx->pyr_x[zi] = 0;
                ctx->pyr_y[zi] = 0;
            }
        }
        ctx->pyr_length = n;
        ctx->num_pyr = 0;
    }
    chance = ctx->chance_of_pyramid;
    if ((ctx->flags & TR_WG_FLAG_DRUNK) != 0) {
        chance = 1.0;
    }
    width_scale = (double)width / 4200.0;
    for (i = 0; i < count; i++) {
        tr_point_i32_t origin;
        int placed = 0;
        int32_t attempts = 0;
        origin.x = 0;
        origin.y = 0;
        while (!placed) {
            int near_jungle;
            int near_center;
            int near_snow;
            origin = tr_dunes_random_world_point(ctx->gen_rand, width, height, 0, 500, 0, 500);
            near_jungle = i32_abs(origin.x - ctx->jungle_origin_x)
                          < tr_f64_to_i32(600.0 * width_scale);
            near_center = i32_abs(origin.x - width / 2) < 300;
            near_snow = origin.x > ctx->snow_origin_left - 300
                        && origin.x < ctx->snow_origin_right + 300;
            attempts++;
            if (attempts >= width) {
                near_jungle = 0;
            }
            if (attempts >= width * 2) {
                near_snow = 0;
            }
            placed = !(near_jungle || near_center || near_snow);
        }
        if (tr_dunes_biome_place(ctx, origin) != 0) {
            return -1;
        }
        if (tr_rng_next_double(ctx->gen_rand, SITE_D_PYRAMID) <= chance) {
            int32_t px = tr_rng_next_range(ctx->gen_rand, origin.x - 200, origin.x + 200,
                                           SITE_D_PYRAMID_X);
            int32_t y;
            for (y = 0; y < height; y++) {
                if (tile_active(ctx->world, px, y)) {
                    record_pyramid(ctx, px, y + 20);
                    break;
                }
            }
        }
    }
    return 0;
}
