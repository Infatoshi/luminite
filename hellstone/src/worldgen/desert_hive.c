#include "terraria/worldgen_desert_hive.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/fast_random.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert_work.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_HIVE_POINT_CAP = TR_WG20_HIVE_MAP_W_CAP * TR_WG20_HIVE_MAP_H_CAP,
    TR_TILE_SAND = 53,
    TR_TILE_TIGHT = 165,
    TR_TILE_LARGE_PILE2 = 187,
    TR_TILE_SANDSTONE = 396,
    TR_TILE_HARDENED_SAND = 397,
    TR_TILE_DESERT_FOSSIL = 404,
    TR_TILE_ROLLING_CACTUS = 484,
    TR_TILE_ANTLION_EGGS = 485,
    TR_WALL_HARDENED_SAND = 216,
    TR_WALL_SANDSTONE = 187,
    SITE_HIVE_ELLIPSE = 2000,
    SITE_HIVE_SEARCH = 2001,
    SITE_HIVE_CLAIM = 2002,
    SITE_HIVE_JITTER = 2003,
    SITE_HIVE_REMIX_ROCK = 2004,
    SITE_HIVE_VAR_EGGS = 2005,
    SITE_HIVE_VAR_CACTUS = 2006,
    SITE_HIVE_VAR_TIGHT = 2007,
    SITE_HIVE_VAR_PILE = 2008,
    SITE_HIVE_VAR_EGGS_STYLE = 2009,
    SITE_HIVE_VAR_PILE_STYLE = 2010
};

/* Cluster integer points and compacted jittered blocks. Fixed scratch, not
 * a heap. Generate writes these; PlaceClustersArea only reads them. */
static int16_t g_pt_x[TR_HIVE_POINT_CAP];
static int16_t g_pt_y[TR_HIVE_POINT_CAP];
static int32_t g_start[TR_HIVE_POINT_CAP];
static int32_t g_len[TR_HIVE_POINT_CAP];
static tr_vec2d_t g_block[TR_HIVE_POINT_CAP];
static int32_t g_cluster_n;
static int32_t g_block_n;
static int32_t g_group_w;
static int32_t g_group_h;

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int hive_idx(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                    int32_t *out)
{
    int64_t p;

    if (sim->desert_hive_w <= 0 || sim->desert_hive_h <= 0)
        return TR_WG_ERR_INVAL;
    if (x < 0 || y < 0 || x >= sim->desert_hive_w || y >= sim->desert_hive_h)
        return TR_WG_ERR_RANGE;
    p = (int64_t)x * (int64_t)sim->desert_hive_h + (int64_t)y;
    if (p > INT32_MAX)
        return TR_WG_ERR_OVERFLOW;
    *out = (int32_t)p;
    return TR_WG_OK;
}

static int post_idx(const tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                    int32_t *out)
{
    int64_t p;

    if (sim->desert_post_w <= 0 || sim->desert_post_h <= 0)
        return TR_WG_ERR_INVAL;
    if (x < 0 || y < 0 || x >= sim->desert_post_w || y >= sim->desert_post_h)
        return TR_WG_ERR_RANGE;
    p = (int64_t)x * (int64_t)sim->desert_post_h + (int64_t)y;
    if (p > INT32_MAX)
        return TR_WG_ERR_OVERFLOW;
    *out = (int32_t)p;
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_wall(tr_world_t *w, size_t id, uint16_t wall)
{
    w->wall_type[id] = wall;
}

static void set_liquid_amount(tr_world_t *w, size_t id, uint8_t amount)
{
    w->liquid[id].amount = amount;
}

static void set_lava(tr_world_t *w, size_t id)
{
    w->liquid[id].flags = (uint8_t)((w->liquid[id].flags & (uint8_t)~TR_LIQUID_TYPE_MASK)
                                    | (uint8_t)TR_LIQUID_LAVA);
}

static int remix_skip_wall(tr_worldgen_sim_t *sim, int32_t j, int *out_skip)
{
    int32_t n;

    if (!sim->identity.remix) {
        *out_skip = 0;
        return TR_WG_OK;
    }
    n = tr_rng_next_range(&sim->gen_rand, -1, 2, SITE_HIVE_REMIX_ROCK);
    *out_skip = ((double)j > sim->main_rock_layer + (double)n) ? 1 : 0;
    return TR_WG_OK;
}

int tr_worldgen_update_desert_hive_bounds(tr_worldgen_sim_t *sim, int32_t x,
                                          int32_t y)
{
    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->desert_hive_high > y)
        sim->desert_hive_high = y;
    if (sim->desert_hive_low < y)
        sim->desert_hive_low = y;
    if (sim->desert_hive_left > x)
        sim->desert_hive_left = x;
    if (sim->desert_hive_right < x)
        sim->desert_hive_right = x;
    return TR_WG_OK;
}

static int search_for_cluster(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t level, int32_t *used)
{
    int32_t idx;
    int32_t w;
    int32_t h;
    int rc;

    rc = hive_idx(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    if (*used < 0 || *used >= TR_HIVE_POINT_CAP)
        return TR_WG_ERR_OVERFLOW;
    g_pt_x[*used] = (int16_t)x;
    g_pt_y[*used] = (int16_t)y;
    *used = *used + 1;
    sim->desert_hive_blocks[idx] = 0;
    level--;
    if (level == -1)
        return TR_WG_OK;
    w = sim->desert_hive_w;
    h = sim->desert_hive_h;
    if (x > 0) {
        rc = hive_idx(sim, x - 1, y, &idx);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->desert_hive_blocks[idx]) {
            rc = search_for_cluster(sim, x - 1, y, level, used);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    if (x < w - 1) {
        rc = hive_idx(sim, x + 1, y, &idx);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->desert_hive_blocks[idx]) {
            rc = search_for_cluster(sim, x + 1, y, level, used);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    if (y > 0) {
        rc = hive_idx(sim, x, y - 1, &idx);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->desert_hive_blocks[idx]) {
            rc = search_for_cluster(sim, x, y - 1, level, used);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    if (y < h - 1) {
        rc = hive_idx(sim, x, y + 1, &idx);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->desert_hive_blocks[idx]) {
            rc = search_for_cluster(sim, x, y + 1, level, used);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

static int attempt_claim(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         int32_t index, int32_t nlist)
{
    int32_t idx;
    int32_t num;
    int32_t num2;
    int32_t k;
    int32_t p;
    int32_t tidx;
    int rc;

    rc = hive_idx(sim, x, y, &idx);
    if (rc != TR_WG_OK)
        return rc;
    num = sim->desert_hive_clusters[idx];
    if (num == -1 || num == index)
        return TR_WG_OK;
    num2 = (tr_rng_next_max(&sim->gen_rand, 2, SITE_HIVE_CLAIM) == 0) ? -1 : index;
    if (num < 0 || num >= nlist)
        return TR_WG_ERR_INVAL;
    for (k = 0; k < g_len[num]; k++) {
        p = g_start[num] + k;
        if (p < 0 || p >= TR_HIVE_POINT_CAP)
            return TR_WG_ERR_OVERFLOW;
        rc = hive_idx(sim, (int32_t)g_pt_x[p], (int32_t)g_pt_y[p], &tidx);
        if (rc != TR_WG_OK)
            return rc;
        sim->desert_hive_clusters[tidx] = num2;
    }
    return TR_WG_OK;
}

static int generate_clusters(tr_worldgen_sim_t *sim, int32_t width, int32_t height)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t point_x;
    int32_t point_y;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int32_t idx;
    int32_t used;
    int32_t search_start;
    int32_t nlist;
    int32_t npts;
    int32_t write;
    int32_t p;
    int rc;

    g_cluster_n = 0;
    g_block_n = 0;
    g_group_w = width;
    g_group_h = height;
    rc = tr_worldgen_desert_hive_maps_begin(sim, width, height);
    if (rc != TR_WG_OK)
        return rc;

    num = width / 2 - 1;
    num2 = height / 2 - 1;
    if (num2 == 0)
        return TR_WG_ERR_INVAL;
    num3 = (num + 1) * (num + 1);
    point_x = num;
    point_y = num2;
    for (i = point_y - num2; i <= point_y + num2; i++) {
        double num4;
        int32_t num5;
        double root;

        num4 = (double)num / (double)num2 * (double)(i - point_y);
        root = sqrt((double)num3 - num4 * num4);
        num5 = num;
        {
            int32_t s = tr_f64_to_i32(root);
            if (s < num5)
                num5 = s;
        }
        for (j = point_x - num5; j <= point_x + num5; j++) {
            rc = hive_idx(sim, j, i, &idx);
            if (rc != TR_WG_OK)
                return rc;
            sim->desert_hive_blocks[idx] =
                (uint8_t)(tr_rng_next_max(&sim->gen_rand, 2, SITE_HIVE_ELLIPSE) == 0);
        }
    }

    used = 0;
    nlist = 0;
    for (k = 0; k < width; k++) {
        for (l = 0; l < height; l++) {
            rc = hive_idx(sim, k, l, &idx);
            if (rc != TR_WG_OK)
                return rc;
            if (!sim->desert_hive_blocks[idx])
                continue;
            if (tr_rng_next_max(&sim->gen_rand, 2, SITE_HIVE_SEARCH) != 0)
                continue;
            search_start = used;
            rc = search_for_cluster(sim, k, l, 2, &used);
            if (rc != TR_WG_OK)
                return rc;
            npts = used - search_start;
            if (npts > 2) {
                if (nlist >= TR_HIVE_POINT_CAP)
                    return TR_WG_ERR_OVERFLOW;
                g_start[nlist] = search_start;
                g_len[nlist] = npts;
                nlist++;
            } else {
                used = search_start;
            }
        }
    }

    for (k = 0; k < width; k++) {
        for (l = 0; l < height; l++) {
            rc = hive_idx(sim, k, l, &idx);
            if (rc != TR_WG_OK)
                return rc;
            sim->desert_hive_clusters[idx] = -1;
        }
    }
    for (i = 0; i < nlist; i++) {
        for (p = 0; p < g_len[i]; p++) {
            int32_t px = (int32_t)g_pt_x[g_start[i] + p];
            int32_t py = (int32_t)g_pt_y[g_start[i] + p];

            rc = hive_idx(sim, px, py, &idx);
            if (rc != TR_WG_OK)
                return rc;
            sim->desert_hive_clusters[idx] = i;
        }
    }

    for (i = 0; i < nlist; i++) {
        for (p = 0; p < g_len[i]; p++) {
            int32_t x = (int32_t)g_pt_x[g_start[i] + p];
            int32_t y = (int32_t)g_pt_y[g_start[i] + p];
            int32_t cur;

            rc = hive_idx(sim, x, y, &idx);
            if (rc != TR_WG_OK)
                return rc;
            if (sim->desert_hive_clusters[idx] == -1)
                break;
            cur = sim->desert_hive_clusters[idx];
            if (x > 0) {
                rc = attempt_claim(sim, x - 1, y, cur, nlist);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (x < width - 1) {
                rc = attempt_claim(sim, x + 1, y, cur, nlist);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (y > 0) {
                rc = attempt_claim(sim, x, y - 1, cur, nlist);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (y < height - 1) {
                rc = attempt_claim(sim, x, y + 1, cur, nlist);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    for (i = 0; i < nlist; i++)
        g_len[i] = 0;
    for (k = 0; k < width; k++) {
        for (l = 0; l < height; l++) {
            int32_t cid;

            rc = hive_idx(sim, k, l, &idx);
            if (rc != TR_WG_OK)
                return rc;
            cid = sim->desert_hive_clusters[idx];
            if (cid == -1)
                continue;
            if (cid < 0 || cid >= nlist)
                return TR_WG_ERR_INVAL;
            g_len[cid]++;
        }
    }
    write = 0;
    for (i = 0; i < nlist; i++) {
        int32_t n = g_len[i];

        g_start[i] = write;
        if (n > 0) {
            if (write > TR_HIVE_POINT_CAP - n)
                return TR_WG_ERR_OVERFLOW;
            write += n;
        }
        g_len[i] = 0;
    }
    for (k = 0; k < width; k++) {
        for (l = 0; l < height; l++) {
            int32_t cid;
            int32_t slot;

            rc = hive_idx(sim, k, l, &idx);
            if (rc != TR_WG_OK)
                return rc;
            cid = sim->desert_hive_clusters[idx];
            if (cid == -1)
                continue;
            slot = g_start[cid] + g_len[cid];
            if (slot < 0 || slot >= TR_HIVE_POINT_CAP)
                return TR_WG_ERR_OVERFLOW;
            g_pt_x[slot] = (int16_t)k;
            g_pt_y[slot] = (int16_t)l;
            g_len[cid]++;
        }
    }
    for (i = 0; i < nlist; i++) {
        if (g_len[i] < 4)
            g_len[i] = 0;
    }

    g_block_n = 0;
    g_cluster_n = 0;
    for (i = 0; i < nlist; i++) {
        int32_t n = g_len[i];
        int32_t start;
        int32_t q;

        if (n <= 0)
            continue;
        if (g_block_n > TR_HIVE_POINT_CAP - n)
            return TR_WG_ERR_OVERFLOW;
        start = g_block_n;
        for (q = 0; q < n; q++) {
            int32_t px = (int32_t)g_pt_x[g_start[i] + q];
            int32_t py = (int32_t)g_pt_y[g_start[i] + q];
            double jx = tr_rng_next_double(&sim->gen_rand, SITE_HIVE_JITTER);
            double jy = tr_rng_next_double(&sim->gen_rand, SITE_HIVE_JITTER);

            g_block[g_block_n].x = (double)px + (jx - 0.5) * 0.5;
            g_block[g_block_n].y = (double)py + (jy - 0.5) * 0.5;
            g_block_n++;
        }
        g_start[g_cluster_n] = start;
        g_len[g_cluster_n] = n;
        g_cluster_n++;
    }
    return TR_WG_OK;
}

static int place_clusters_area(tr_worldgen_sim_t *sim,
                               const tr_worldgen_desert_hive_description_t *description,
                               const tr_rect_i32_t *area)
{
    tr_fast_random_t fast_random;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    tr_vec2d_t vector2d3;
    tr_world_t *w;
    int32_t i;
    int32_t j;
    int rc;

    w = sim->world;
    tr_fast_random_init_i32(&fast_random, sim->identity.worldfile_seed);
    fast_random = tr_fast_random_with_modifier_u64(&fast_random, UINT64_C(57005));
    vector2d.x = (double)description->hive.width;
    vector2d.y = (double)description->hive.height;
    vector2d2.x = (double)g_group_w;
    vector2d2.y = (double)g_group_h;
    vector2d3.x = description->block_scale.x / 2.0;
    vector2d3.y = description->block_scale.y / 2.0;
    if (vector2d.x == 0.0 || vector2d.y == 0.0)
        return TR_WG_ERR_INVAL;

    for (i = area->x; i < area->x + area->width; i++) {
        for (j = area->y; j < area->y + area->height; j++) {
            uint8_t liquid;
            double num;
            int32_t num2;
            double num3;
            uint16_t type;
            int32_t num4;
            int32_t num5;
            tr_vec2d_t value;
            int32_t k;
            double num7;
            int flag;
            uint8_t post;
            int flag2;
            size_t id;
            int skip;
            int32_t pidx;
            int32_t map_x;
            int32_t map_y;

            if (!in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            liquid = w->liquid[id].amount;
            if (!tr_worldgen_in_world_sim(sim, i, j, 1))
                continue;

            num = 0.0;
            num2 = -1;
            num3 = 0.0;
            type = (uint16_t)TR_TILE_SAND;
            if (tr_fast_random_next(&fast_random, 3) == 0)
                type = (uint16_t)TR_TILE_HARDENED_SAND;
            num4 = i - description->hive.x;
            num5 = j - description->hive.y;
            value.x = ((double)num4 - vector2d3.x) / vector2d.x * vector2d2.x;
            value.y = ((double)num5 - vector2d3.y) / vector2d.y * vector2d2.y;
            for (k = 0; k < g_cluster_n; k++) {
                double num6;
                int32_t b;
                tr_vec2d_t first;

                first = g_block[g_start[k]];
                if (fabs(first.x - value.x) > 10.0 || fabs(first.y - value.y) > 10.0)
                    continue;
                num6 = 0.0;
                for (b = 0; b < g_len[k]; b++) {
                    double dx = g_block[g_start[k] + b].x - value.x;
                    double dy = g_block[g_start[k] + b].y - value.y;
                    num6 += 1.0 / (dx * dx + dy * dy);
                }
                if (num6 > num) {
                    if (num > num3)
                        num3 = num;
                    num = num6;
                    num2 = k;
                } else if (num6 > num3) {
                    num3 = num6;
                }
            }

            num7 = num + num3;
            {
                tr_vec2d_t edge;

                edge.x = ((double)num4 - vector2d3.x) / vector2d.x * 2.0 - 1.0;
                edge.y = ((double)num5 - vector2d3.y) / vector2d.y * 2.0 - 1.0;
                flag = sqrt(edge.x * edge.x + edge.y * edge.y) >= 0.8;
            }
            post = (uint8_t)TR_DESERT_HIVE_POST_NONE;
            flag2 = 1;
            if (num7 > 3.5) {
                post = (uint8_t)TR_DESERT_HIVE_POST_SMOOTH;
                tr_tile_clear(w, id);
                rc = remix_skip_wall(sim, j, &skip);
                if (rc != TR_WG_OK)
                    return rc;
                if (!skip) {
                    set_wall(w, id, (uint16_t)TR_WALL_SANDSTONE);
                    if (num2 % 15 == 2)
                        tr_tile_reset_to_type(w, id, (uint16_t)TR_TILE_DESERT_FOSSIL);
                }
            } else if (num7 > 1.8) {
                rc = remix_skip_wall(sim, j, &skip);
                if (rc != TR_WG_OK)
                    return rc;
                if (!skip)
                    set_wall(w, id, (uint16_t)TR_WALL_SANDSTONE);
                if ((double)j < sim->main_world_surface)
                    set_liquid_amount(w, id, 0);
                else if (!sim->identity.remix)
                    set_lava(w, id);
                if (!flag || tile_active(w, id)) {
                    tr_tile_reset_to_type(w, id, (uint16_t)TR_TILE_SANDSTONE);
                    post = (uint8_t)TR_DESERT_HIVE_POST_SMOOTH;
                }
            } else if (num7 > 0.7 || !flag) {
                rc = remix_skip_wall(sim, j, &skip);
                if (rc != TR_WG_OK)
                    return rc;
                if (!skip) {
                    set_wall(w, id, (uint16_t)TR_WALL_HARDENED_SAND);
                    set_liquid_amount(w, id, 0);
                }
                if (!flag || tile_active(w, id)) {
                    tr_tile_reset_to_type(w, id, type);
                    post = (uint8_t)TR_DESERT_HIVE_POST_SMOOTH;
                }
            } else if (num7 > 0.25) {
                tr_fast_random_t fast_random2;
                double num8;

                fast_random2 = tr_fast_random_with_modifier_xy(&fast_random, num4, num5);
                num8 = (num7 - 0.25) / 0.45;
                if (tr_fast_random_next_double(&fast_random2) < num8) {
                    rc = remix_skip_wall(sim, j, &skip);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!skip)
                        set_wall(w, id, (uint16_t)TR_WALL_SANDSTONE);
                    if ((double)j < sim->main_world_surface)
                        set_liquid_amount(w, id, 0);
                    else if (!sim->identity.remix)
                        set_lava(w, id);
                    if (tile_active(w, id)) {
                        tr_tile_reset_to_type(w, id, type);
                        post = (uint8_t)TR_DESERT_HIVE_POST_SMOOTH;
                    }
                }
            } else {
                flag2 = 0;
            }

            if (flag2) {
                rc = tr_worldgen_update_desert_hive_bounds(sim, i, j);
                if (rc != TR_WG_OK)
                    return rc;
            }
            map_x = i - area->x;
            map_y = j - area->y;
            rc = post_idx(sim, map_x, map_y, &pidx);
            if (rc != TR_WG_OK)
                return rc;
            sim->desert_post_effects[pidx] = post;
            if (sim->identity.remix)
                set_liquid_amount(w, id, liquid);
        }
    }
    return TR_WG_OK;
}

static int place_clusters(tr_worldgen_sim_t *sim,
                          const tr_worldgen_desert_hive_description_t *description)
{
    tr_rect_i32_t hive;
    int32_t i;
    int32_t j;
    int rc;

    hive = description->hive;
    hive.x = (int32_t)((uint32_t)hive.x - 20u);
    hive.y = (int32_t)((uint32_t)hive.y - 20u);
    hive.width = (int32_t)((uint32_t)hive.width + 40u);
    hive.height = (int32_t)((uint32_t)hive.height + 40u);
    if (hive.width <= 0 || hive.height <= 0)
        return TR_WG_ERR_INVAL;
    rc = tr_worldgen_desert_post_begin(sim, hive.width, hive.height);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_clusters_area(sim, description, &hive);
    if (rc != TR_WG_OK)
        return rc;
    for (i = hive.x; i < hive.x + hive.width; i++) {
        for (j = hive.y; j < hive.y + hive.height; j++) {
            int32_t pidx;
            uint8_t post;

            rc = post_idx(sim, i - hive.x, j - hive.y, &pidx);
            if (rc != TR_WG_OK)
                return rc;
            post = sim->desert_post_effects[pidx];
            if ((post & (uint8_t)TR_DESERT_HIVE_POST_SMOOTH) != 0) {
                rc = tr_worldgen_smooth_slope(sim, i, j, 0);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_add_tile_variance(
    tr_worldgen_sim_t *sim, const tr_worldgen_desert_hive_description_t *description)
{
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (description == NULL)
        return TR_WG_ERR_INVAL;

    for (i = -20; i < description->hive.width + 20; i++) {
        for (j = -20; j < description->hive.height + 20; j++) {
            int32_t num = i + description->hive.x;
            int32_t num2 = j + description->hive.y;
            tr_world_t *w = sim->world;
            size_t id;

            if (!tr_worldgen_in_world_sim(sim, num, num2, 1))
                continue;
            if (!in_array(w, num, num2))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num, num2);
            if (w->tile_type[id] == (uint16_t)TR_TILE_SAND) {
                int s1 = tr_worldgen_solid_tile(sim, num, num2 + 1, 0);
                int s2 = tr_worldgen_solid_tile(sim, num, num2 + 2, 0);

                if (s1 < 0)
                    return s1;
                if (s2 < 0)
                    return s2;
                if (!s1 || !s2)
                    w->tile_type[id] = (uint16_t)TR_TILE_HARDENED_SAND;
            }
        }
    }

    for (k = -20; k < description->hive.width + 20; k++) {
        for (l = -20; l < description->hive.height + 20; l++) {
            int32_t num3 = k + description->hive.x;
            int32_t num4 = l + description->hive.y;
            tr_world_t *w = sim->world;
            size_t id;
            int flag;
            int flag2;
            int32_t num5;
            int32_t m;
            int skip;
            int prc;

            if (!tr_worldgen_in_world_sim(sim, num3, num4, 1))
                continue;
            if (!in_array(w, num3, num4))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num3, num4);
            if (!tile_active(w, id) || w->tile_type[id] != (uint16_t)TR_TILE_SANDSTONE)
                continue;

            flag = 1;
            for (num5 = -1; num5 >= -3; num5--) {
                int32_t ny = num4 + num5;

                if (!in_array(w, num3, ny))
                    return TR_WG_ERR_RANGE;
                if (tile_active(w, tr_tile_id(w, num3, ny))) {
                    flag = 0;
                    break;
                }
            }
            flag2 = 1;
            for (m = 1; m <= 3; m++) {
                int32_t ny = num4 + m;

                if (!in_array(w, num3, ny))
                    return TR_WG_ERR_RANGE;
                if (tile_active(w, tr_tile_id(w, num3, ny))) {
                    flag2 = 0;
                    break;
                }
            }

            rc = remix_skip_wall(sim, num4, &skip);
            if (rc != TR_WG_OK)
                return rc;
            if (skip)
                continue;
            if (flag && tr_rng_next_max(&sim->gen_rand, 20, SITE_HIVE_VAR_EGGS) == 0) {
                int32_t style = tr_rng_next_max(&sim->gen_rand, 4,
                                                SITE_HIVE_VAR_EGGS_STYLE);
                prc = tr_worldgen_place_tile(sim, num3, num4 - 1,
                                             TR_TILE_ANTLION_EGGS, true, true, -1,
                                             style);
                if (prc < 0)
                    return prc;
            } else if (flag
                       && tr_rng_next_max(&sim->gen_rand, 5, SITE_HIVE_VAR_CACTUS) == 0) {
                prc = tr_worldgen_place_tile(sim, num3, num4 - 1,
                                             TR_TILE_ROLLING_CACTUS, true, true, -1, 0);
                if (prc < 0)
                    return prc;
            } else if ((flag ^ flag2)
                       && tr_rng_next_max(&sim->gen_rand, 5, SITE_HIVE_VAR_TIGHT) == 0) {
                int32_t dy = flag ? -1 : 1;
                prc = tr_worldgen_place_tile(sim, num3, num4 + dy, TR_TILE_TIGHT,
                                             true, true, -1, 0);
                if (prc < 0)
                    return prc;
            } else if (flag
                       && tr_rng_next_max(&sim->gen_rand, 5, SITE_HIVE_VAR_PILE) == 0) {
                int32_t style = 29 + tr_rng_next_max(&sim->gen_rand, 6,
                                                     SITE_HIVE_VAR_PILE_STYLE);
                prc = tr_worldgen_place_tile(sim, num3, num4 - 1, TR_TILE_LARGE_PILE2,
                                             true, true, -1, style);
                if (prc < 0)
                    return prc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_desert_hive_place(
    tr_worldgen_sim_t *sim, const tr_worldgen_desert_hive_description_t *description)
{
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (description == NULL)
        return TR_WG_ERR_INVAL;
    if (description->block_column_count <= 1 || description->block_row_count <= 1)
        return TR_WG_ERR_INVAL;
    if (description->hive.width <= 0 || description->hive.height <= 0)
        return TR_WG_ERR_INVAL;
    rc = generate_clusters(sim, description->block_column_count,
                           description->block_row_count);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_clusters(sim, description);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_desert_hive_add_tile_variance(sim, description);
}
