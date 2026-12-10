#include "terraria/worldgen_desert_work.h"

#include <limits.h>
#include <string.h>

static int i32_mul(int32_t a, int32_t b, int32_t *out)
{
    int64_t p;

    if (a < 0 || b < 0)
        return TR_WG_ERR_INVAL;
    p = (int64_t)a * (int64_t)b;
    if (p > INT32_MAX)
        return TR_WG_ERR_OVERFLOW;
    if (out != NULL)
        *out = (int32_t)p;
    return TR_WG_OK;
}

static int map_index(int32_t x, int32_t y, int32_t width, int32_t height,
                     int32_t *out)
{
    int32_t base;
    int rc;

    if (width <= 0 || height <= 0)
        return TR_WG_ERR_INVAL;
    if (x < 0 || y < 0 || x >= width || y >= height)
        return TR_WG_ERR_RANGE;
    rc = i32_mul(x, height, &base);
    if (rc != TR_WG_OK)
        return rc;
    if (base > INT32_MAX - y)
        return TR_WG_ERR_OVERFLOW;
    *out = base + y;
    return TR_WG_OK;
}

static int require_scratch(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->desert_surface_heights == NULL
        || sim->desert_hive_blocks == NULL
        || sim->desert_hive_clusters == NULL
        || sim->desert_post_effects == NULL
        || sim->desert_shape_points == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->desert_surface_cap != TR_WG20_SURFACE_HEIGHT_CAP
        || sim->desert_hive_w_cap != TR_WG20_HIVE_MAP_W_CAP
        || sim->desert_hive_h_cap != TR_WG20_HIVE_MAP_H_CAP
        || sim->desert_post_w_cap != TR_WG20_POST_W_CAP
        || sim->desert_post_h_cap != TR_WG20_POST_H_CAP
        || sim->desert_shape_point_cap != TR_WG20_SHAPE_POINT_CAP
        || sim->desert_shape_slot_cap != TR_WG20_SHAPE_SLOT_CAP)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

int tr_worldgen_desert_work_reset(tr_worldgen_sim_t *sim)
{
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    sim->desert_surface_len = 0;
    sim->desert_surface_x = 0;
    sim->desert_hive_w = 0;
    sim->desert_hive_h = 0;
    sim->desert_post_w = 0;
    sim->desert_post_h = 0;
    memset(sim->desert_shape_count, 0, sizeof(sim->desert_shape_count));
    return TR_WG_OK;
}

int tr_worldgen_desert_surface_begin(tr_worldgen_sim_t *sim, int32_t x, int32_t width)
{
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (width <= 0)
        return TR_WG_ERR_INVAL;
    if (width > sim->desert_surface_cap)
        return TR_WG_ERR_OVERFLOW;
    memset(sim->desert_surface_heights, 0, (size_t)width * sizeof(int16_t));
    sim->desert_surface_x = x;
    sim->desert_surface_len = width;
    return TR_WG_OK;
}

int tr_worldgen_desert_surface_put(tr_worldgen_sim_t *sim, int32_t absolute_x,
                                   int16_t height)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->desert_surface_len <= 0)
        return TR_WG_ERR_INVAL;
    idx = absolute_x - sim->desert_surface_x;
    if (idx < 0 || idx >= sim->desert_surface_len)
        return TR_WG_ERR_RANGE;
    sim->desert_surface_heights[idx] = height;
    return TR_WG_OK;
}

int tr_worldgen_desert_surface_at(const tr_worldgen_sim_t *sim, int32_t absolute_x,
                                  int16_t *out)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL || sim->desert_surface_len <= 0)
        return TR_WG_ERR_INVAL;
    idx = absolute_x - sim->desert_surface_x;
    if (idx < 0 || idx >= sim->desert_surface_len)
        return TR_WG_ERR_RANGE;
    *out = sim->desert_surface_heights[idx];
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_maps_begin(tr_worldgen_sim_t *sim, int32_t width,
                                       int32_t height)
{
    int32_t n = 0;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (width <= 0 || height <= 0)
        return TR_WG_ERR_INVAL;
    rc = i32_mul(width, height, &n);
    if (rc != TR_WG_OK)
        return rc;
    if (width > sim->desert_hive_w_cap || height > sim->desert_hive_h_cap)
        return TR_WG_ERR_OVERFLOW;
    memset(sim->desert_hive_blocks, 0, (size_t)n * sizeof(uint8_t));
    memset(sim->desert_hive_clusters, 0, (size_t)n * sizeof(int32_t));
    sim->desert_hive_w = width;
    sim->desert_hive_h = height;
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_block_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                      uint8_t value)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = map_index(x, y, sim->desert_hive_w, sim->desert_hive_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    sim->desert_hive_blocks[idx] = value;
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_block_at(const tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y, uint8_t *out)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    rc = map_index(x, y, sim->desert_hive_w, sim->desert_hive_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    *out = sim->desert_hive_blocks[idx];
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_cluster_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                        int32_t value)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = map_index(x, y, sim->desert_hive_w, sim->desert_hive_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    sim->desert_hive_clusters[idx] = value;
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_cluster_at(const tr_worldgen_sim_t *sim, int32_t x,
                                       int32_t y, int32_t *out)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    rc = map_index(x, y, sim->desert_hive_w, sim->desert_hive_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    *out = sim->desert_hive_clusters[idx];
    return TR_WG_OK;
}

int tr_worldgen_desert_post_begin(tr_worldgen_sim_t *sim, int32_t width,
                                  int32_t height)
{
    int32_t n = 0;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (width <= 0 || height <= 0)
        return TR_WG_ERR_INVAL;
    rc = i32_mul(width, height, &n);
    if (rc != TR_WG_OK)
        return rc;
    if (width > sim->desert_post_w_cap || height > sim->desert_post_h_cap)
        return TR_WG_ERR_OVERFLOW;
    memset(sim->desert_post_effects, 0, (size_t)n * sizeof(uint8_t));
    sim->desert_post_w = width;
    sim->desert_post_h = height;
    return TR_WG_OK;
}

int tr_worldgen_desert_post_set(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                uint8_t value)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = map_index(x, y, sim->desert_post_w, sim->desert_post_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    sim->desert_post_effects[idx] = value;
    return TR_WG_OK;
}

int tr_worldgen_desert_post_at(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               uint8_t *out)
{
    int32_t idx;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    rc = map_index(x, y, sim->desert_post_w, sim->desert_post_h, &idx);
    if (rc != TR_WG_OK)
        return rc;
    *out = sim->desert_post_effects[idx];
    return TR_WG_OK;
}

static int shape_slot(const tr_worldgen_sim_t *sim, int32_t slot, int32_t *base)
{
    int rc;

    if (slot < 0)
        return TR_WG_ERR_INVAL;
    if (slot >= sim->desert_shape_slot_cap)
        return TR_WG_ERR_RANGE;
    rc = i32_mul(slot, sim->desert_shape_point_cap, base);
    if (rc != TR_WG_OK)
        return rc;
    return TR_WG_OK;
}

int tr_worldgen_desert_shape_reset(tr_worldgen_sim_t *sim, int32_t slot)
{
    int32_t base;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = shape_slot(sim, slot, &base);
    if (rc != TR_WG_OK)
        return rc;
    (void)base;
    sim->desert_shape_count[slot] = 0;
    return TR_WG_OK;
}

int tr_worldgen_desert_shape_add(tr_worldgen_sim_t *sim, int32_t slot, int16_t x,
                                 int16_t y)
{
    int32_t base;
    int32_t n;
    int32_t i;
    tr_point16_t *pts;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = shape_slot(sim, slot, &base);
    if (rc != TR_WG_OK)
        return rc;
    n = sim->desert_shape_count[slot];
    if (n < 0)
        return TR_WG_ERR_INVAL;
    pts = sim->desert_shape_points + base;
    for (i = 0; i < n; i++) {
        if (pts[i].x == x && pts[i].y == y)
            return TR_WG_OK;
    }
    if (n >= sim->desert_shape_point_cap)
        return TR_WG_ERR_OVERFLOW;
    pts[n].x = x;
    pts[n].y = y;
    sim->desert_shape_count[slot] = n + 1;
    return TR_WG_OK;
}

int tr_worldgen_desert_shape_contains(const tr_worldgen_sim_t *sim, int32_t slot,
                                      int16_t x, int16_t y, int *out)
{
    int32_t base;
    int32_t n;
    int32_t i;
    const tr_point16_t *pts;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    rc = shape_slot(sim, slot, &base);
    if (rc != TR_WG_OK)
        return rc;
    n = sim->desert_shape_count[slot];
    if (n < 0)
        return TR_WG_ERR_INVAL;
    if (n > sim->desert_shape_point_cap)
        return TR_WG_ERR_OVERFLOW;
    pts = sim->desert_shape_points + base;
    for (i = 0; i < n; i++) {
        if (pts[i].x == x && pts[i].y == y) {
            *out = 1;
            return TR_WG_OK;
        }
    }
    *out = 0;
    return TR_WG_OK;
}

int tr_worldgen_desert_shape_view(const tr_worldgen_sim_t *sim, int32_t slot,
                                  const tr_point16_t **points, int32_t *count)
{
    int32_t base;
    int rc = require_scratch(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (points == NULL || count == NULL)
        return TR_WG_ERR_INVAL;
    rc = shape_slot(sim, slot, &base);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->desert_shape_count[slot] < 0)
        return TR_WG_ERR_INVAL;
    if (sim->desert_shape_count[slot] > sim->desert_shape_point_cap)
        return TR_WG_ERR_OVERFLOW;
    *points = sim->desert_shape_points + base;
    *count = sim->desert_shape_count[slot];
    return TR_WG_OK;
}

int tr_worldgen_desert_shape_remove(tr_worldgen_sim_t *sim, int32_t slot,
                                    int16_t x, int16_t y)
{
    int32_t base;
    int32_t n;
    int32_t i;
    int32_t j;
    tr_point16_t *pts;
    int rc = require_scratch(sim);

    if (rc != TR_WG_OK)
        return rc;
    rc = shape_slot(sim, slot, &base);
    if (rc != TR_WG_OK)
        return rc;
    n = sim->desert_shape_count[slot];
    if (n < 0)
        return TR_WG_ERR_INVAL;
    pts = sim->desert_shape_points + base;
    for (i = 0; i < n; i++) {
        if (pts[i].x == x && pts[i].y == y) {
            for (j = i; j < n - 1; j++)
                pts[j] = pts[j + 1];
            sim->desert_shape_count[slot] = n - 1;
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}
