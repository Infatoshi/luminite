/* TrackGenerator.cs. Used by pass 102 long/standard minecart tracks. */

#include "terraria/worldgen_micro_biomes.h"

#include <math.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world_utils.h"
#include "terraria/worldgen_minecart.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_pass_057_wall_variety.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P102_TRACK_AVAIL = 0,
    TR_P102_TRACK_OBSTRUCTED = 1,
    TR_P102_TRACK_INVALID = 2,
    SITE_P102_TRACK_H = 10270
};

static const uint16_t k_invalid_walls[20] = {
    7, 94, 95, 8, 98, 99, 9, 96, 97, 3, 83, 68, 62, 78, 87, 86, 42, 74, 27, 149
};
static const uint16_t k_invalid_tiles[24] = {
    383, 384, 15, 304, 30, 321, 245, 246, 240, 241, 242, 16, 34, 158, 377, 94,
    10, 19, 86, 219, 484, 190, 664, 665
};

static int32_t min_i(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static int is_minecart(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    return w->tile_type[id] == 314;
}

static int location_invalid(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t under;
    uint16_t wall;
    uint16_t type;
    int32_t i;
    size_t id;
    int32_t k;

    under = sim->identity.max_tiles_y - 200;
    if (y > under || x < 5 || y < tr_f64_to_i32(sim->main_world_surface)
        || x > sim->identity.max_tiles_x - 5)
        return 1;
    if (fabs((double)x - sim->shimmer_position.x)
            < (double)(TR_P57_SHIMMER_SAFETY / 2)
        && fabs((double)y - sim->shimmer_position.y)
            < (double)(TR_P57_SHIMMER_SAFETY / 2))
        return 1;
    if (tr_worldgen_ocean_depths(sim, x, y))
        return 1;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return 1;
    id = tr_tile_id(w, x, y);
    wall = w->wall_type[id];
    for (i = 0; i < 20; i++) {
        if (wall == k_invalid_walls[i])
            return 1;
    }
    type = w->tile_type[id];
    for (i = 0; i < 24; i++) {
        if (type == k_invalid_tiles[i])
            return 1;
    }
    for (k = -1; k <= 1; k++) {
        if (!tr_worldgen_tile_in_array(w, x + k, y))
            return 1;
        id = tr_tile_id(w, x + k, y);
        if ((w->state[id].bits & TR_STATE_ACTIVE) != 0
            && (w->tile_type[id] == 314
                || !tr_tile_sets_general_placement_tiles(
                    (int32_t)w->tile_type[id])))
            return 1;
    }
    return 0;
}

static int calc_state(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    int nearby;
    const tr_world_t *w = sim->world;

    for (i = 0; i < 6; i++) {
        if (location_invalid(sim, x, y - i))
            return TR_P102_TRACK_INVALID;
    }
    for (i = 0; i < 6; i++) {
        if (is_minecart(w, x, y + i))
            return TR_P102_TRACK_INVALID;
    }
    for (i = 0; i < 6; i++) {
        if (tr_worldgen_solid_tile(sim, x, y - i, 0))
            return TR_P102_TRACK_OBSTRUCTED;
    }
    nearby = 0;
    {
        int32_t a;
        int32_t b;

        for (a = x - 30; a <= x + 30; a++) {
            for (b = y - 30; b <= y + 30; b++) {
                if (tr_worldgen_in_world_sim(sim, a, b, 0)
                    && tr_worldgen_tile_in_array(w, a, b)
                    && (w->state[tr_tile_id(w, a, b)].bits & TR_STATE_ACTIVE)
                    && w->tile_type[tr_tile_id(w, a, b)] == 314) {
                    nearby = 1;
                    a = x + 31;
                    break;
                }
            }
        }
    }
    if (nearby)
        return TR_P102_TRACK_INVALID;
    return TR_P102_TRACK_AVAIL;
}

static int find_origin(tr_worldgen_sim_t *sim, int32_t *ox, int32_t *oy)
{
    int st;

    st = calc_state(sim, *ox, *oy);
    while (st != TR_P102_TRACK_OBSTRUCTED) {
        *oy += 1;
        if (st == TR_P102_TRACK_INVALID)
            return 0;
        st = calc_state(sim, *ox, *oy);
    }
    *oy -= 1;
    return calc_state(sim, *ox, *oy) == TR_P102_TRACK_AVAIL;
}

static int can_slopes_touch(int8_t left, int8_t right)
{
    if (left != right && left != 0)
        return right == 0;
    return 1;
}

static void append_hist(tr_worldgen_pass_102_workspace_t *ws, int8_t slope,
                        uint8_t mode)
{
    int32_t n = ws->track_len;

    ws->hist_x[n] = (int16_t)(ws->hist_x[n - 1] + ws->track_xdir);
    ws->hist_y[n] = (int16_t)((int)ws->hist_y[n - 1] + (int)slope);
    ws->hist_slope[n] = slope;
    ws->hist_mode[n] = mode;
    ws->track_len++;
}

static int segment_state(tr_worldgen_sim_t *sim,
                         tr_worldgen_pass_102_workspace_t *ws, int start,
                         int length)
{
    int result = TR_P102_TRACK_AVAIL;
    int i;
    int st;

    for (i = start; i < start + length; i++) {
        st = calc_state(sim, ws->hist_x[i], ws->hist_y[i]);
        if (st == TR_P102_TRACK_INVALID)
            return st;
        if (st == TR_P102_TRACK_OBSTRUCTED && ws->hist_mode[i] != 1)
            result = st;
    }
    return result;
}

static void rewrite_slope(tr_worldgen_pass_102_workspace_t *ws, int index,
                          int8_t slope)
{
    int num = (int)slope - (int)ws->hist_slope[index];
    int i;

    ws->hist_slope[index] = slope;
    for (i = index; i < ws->track_len; i++)
        ws->hist_y[i] = (int16_t)(ws->hist_y[i] + num);
}

static int try_rewrite(tr_worldgen_sim_t *sim,
                       tr_worldgen_pass_102_workspace_t *ws)
{
    int num;
    int num2;
    int i;
    int st;

    num = ws->track_len - 1;
    num2 = min_i(ws->track_len, TR_P102_TRACK_REWRITE);
    for (i = 0; i < num2; i++) {
        ws->rewrite_x[i] = ws->hist_x[num - i];
        ws->rewrite_y[i] = ws->hist_y[num - i];
        ws->rewrite_slope[i] = ws->hist_slope[num - i];
        ws->rewrite_mode[i] = ws->hist_mode[num - i];
    }
    while (num >= ws->track_len - num2) {
        if (ws->hist_slope[num] == 1) {
            st = segment_state(sim, ws, num, ws->track_len - num);
            if (st == TR_P102_TRACK_AVAIL)
                return st;
            rewrite_slope(ws, num, 0);
        }
        num--;
    }
    if (segment_state(sim, ws, num + 1, ws->track_len - (num + 1))
        == TR_P102_TRACK_AVAIL)
        return TR_P102_TRACK_AVAIL;
    for (num = ws->track_len - 1; num >= ws->track_len - num2 + 1; num--) {
        if (ws->hist_slope[num] == 0) {
            st = segment_state(sim, ws, ws->track_len - num2, num2);
            if (st == TR_P102_TRACK_AVAIL)
                return st;
            rewrite_slope(ws, num, (int8_t)-1);
        }
    }
    for (i = 0; i < num2; i++) {
        ws->hist_x[ws->track_len - 1 - i] = ws->rewrite_x[i];
        ws->hist_y[ws->track_len - 1 - i] = ws->rewrite_y[i];
        ws->hist_slope[ws->track_len - 1 - i] = ws->rewrite_slope[i];
        ws->hist_mode[ws->track_len - 1 - i] = ws->rewrite_mode[i];
    }
    rewrite_slope(ws, ws->track_len - 1, 0);
    return segment_state(sim, ws, num + 1, ws->track_len - (num + 1));
}

static int create_tunnel(tr_worldgen_sim_t *sim,
                         tr_worldgen_pass_102_workspace_t *ws)
{
    int8_t track_slope = 0;
    int num = 10;
    int st = TR_P102_TRACK_INVALID;
    int x = ws->hist_x[ws->track_len - 1];
    int y = ws->hist_y[ws->track_len - 1];
    int8_t s2;
    int st2;
    int i;
    int j;

    for (s2 = (int8_t)-1; s2 <= 1; s2++) {
        st2 = TR_P102_TRACK_INVALID;
        for (i = 1; i < num; i++) {
            st2 = calc_state(sim, x + i * ws->track_xdir, y + i * (int)s2);
            switch (st2) {
            default:
                track_slope = s2;
                num = i;
                st = st2;
                break;
            case TR_P102_TRACK_OBSTRUCTED:
                continue;
            case TR_P102_TRACK_INVALID:
                break;
            }
            break;
        }
        if (st != 0 && st2 == TR_P102_TRACK_OBSTRUCTED
            && (st != TR_P102_TRACK_OBSTRUCTED || track_slope != 0)) {
            track_slope = s2;
            num = 10;
            st = st2;
        }
    }
    if (ws->track_len == 0
        || !can_slopes_touch(ws->hist_slope[ws->track_len - 1], track_slope))
        rewrite_slope(ws, ws->track_len - 1, 0);
    ws->hist_mode[ws->track_len - 1] = 1;
    for (j = 1; j < num; j++)
        append_hist(ws, track_slope, 1);
    return st;
}

static void smooth_track(tr_worldgen_pass_102_workspace_t *ws)
{
    int num = ws->track_len - 1;
    int flag = 0;
    int num2;
    int i;

    for (num2 = ws->track_len - 1; num2 >= 0; num2--) {
        if (flag) {
            num = min_i(num2 + 15, num);
            if (ws->hist_y[num2] >= ws->hist_y[num]) {
                for (i = num2 + 1; ws->hist_y[i] > ws->hist_y[num2]; i++) {
                    ws->hist_y[i] = ws->hist_y[num2];
                    ws->hist_slope[i] = 0;
                }
                if (ws->hist_y[num2] == ws->hist_y[num])
                    flag = 0;
            }
        } else if (ws->hist_y[num2] > ws->hist_y[num]) {
            flag = 1;
        } else {
            num = num2;
        }
    }
}

static int find_path(tr_worldgen_sim_t *sim, tr_worldgen_pass_102_workspace_t *ws,
                     int min_len, int max_len)
{
    int length = ws->track_len;
    int8_t slope;
    int st;
    int st2;

    while (ws->track_len < TR_P102_TRACK_HIST - 100) {
        slope = (ws->hist_slope[ws->track_len - 1] != (int8_t)-1) ? (int8_t)1
                                                                  : (int8_t)0;
        append_hist(ws, slope, 0);
        st = try_rewrite(sim, ws);
        if (st == TR_P102_TRACK_INVALID)
            break;
        length = ws->track_len;
        st2 = st;
        while (st2 != 0) {
            st2 = create_tunnel(sim, ws);
            if (st2 == TR_P102_TRACK_INVALID)
                break;
            length = ws->track_len;
        }
        if (ws->track_len >= max_len)
            break;
    }
    ws->track_len = min_i(max_len, length);
    if (ws->track_len < min_len)
        return 0;
    smooth_track(ws);
    return segment_state(sim, ws, 0, ws->track_len) != TR_P102_TRACK_INVALID;
}

static int place_path(tr_worldgen_sim_t *sim, tr_worldgen_pass_102_workspace_t *ws)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t l;
    int32_t m;
    size_t id;
    int rc;
    int placed;
    int wire;

    for (i = 0; i < ws->track_len; i++)
        ws->track_was_plate[i] = 0;
    for (i = 0; i < ws->track_len; i++) {
        if (tr_rng_next_max(&sim->gen_rand, 7, SITE_P102_TRACK_H) == 0)
            ws->player_height = tr_rng_next_range(&sim->gen_rand, 5, 9,
                                                  SITE_P102_TRACK_H);
        for (j = 0; j < ws->player_height; j++) {
            if (tr_worldgen_tile_in_array(w, ws->hist_x[i],
                                          ws->hist_y[i] - j - 1)
                && w->wall_type[tr_tile_id(w, ws->hist_x[i],
                                           ws->hist_y[i] - j - 1)]
                    == 244)
                w->wall_type[tr_tile_id(w, ws->hist_x[i],
                                        ws->hist_y[i] - j - 1)] = 0;
            if (tr_worldgen_tile_in_array(w, ws->hist_x[i], ws->hist_y[i] - j)
                && w->wall_type[tr_tile_id(w, ws->hist_x[i],
                                           ws->hist_y[i] - j)]
                    == 244)
                w->wall_type[tr_tile_id(w, ws->hist_x[i], ws->hist_y[i] - j)] =
                    0;
            if (tr_worldgen_tile_in_array(w, ws->hist_x[i],
                                          ws->hist_y[i] - j + 1)
                && w->wall_type[tr_tile_id(w, ws->hist_x[i],
                                           ws->hist_y[i] - j + 1)]
                    == 244)
                w->wall_type[tr_tile_id(w, ws->hist_x[i],
                                        ws->hist_y[i] - j + 1)] = 0;
            if (tr_worldgen_tile_in_array(w, ws->hist_x[i], ws->hist_y[i] - j)
                && w->tile_type[tr_tile_id(w, ws->hist_x[i],
                                           ws->hist_y[i] - j)]
                    == 135)
                ws->track_was_plate[i] = 1;
            rc = tr_worldgen_kill_tile_basic(sim, ws->hist_x[i],
                                             ws->hist_y[i] - j);
            if (rc < 0)
                return rc;
        }
    }
    for (k = 0; k < ws->track_len; k++) {
        if (tr_rng_next_max(&sim->gen_rand, 7, SITE_P102_TRACK_H) == 0)
            ws->player_height = tr_rng_next_range(&sim->gen_rand, 5, 9,
                                                  SITE_P102_TRACK_H);
        rc = tr_worldgen_smooth_slope(sim, ws->hist_x[k], ws->hist_y[k] + 1, 1);
        if (rc < 0)
            return rc;
        rc = tr_worldgen_smooth_slope(sim, ws->hist_x[k],
                                      ws->hist_y[k] - ws->player_height, 1);
        if (rc < 0)
            return rc;
        if (!tr_worldgen_tile_in_array(w, ws->hist_x[k], ws->hist_y[k]))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, ws->hist_x[k], ws->hist_y[k]);
        wire = (w->state[id].bits & UINT32_C(0x10000000)) != 0;
        if (ws->track_was_plate[k] && k < ws->track_len && k > 0
            && ws->hist_y[k - 1] == ws->hist_y[k]
            && ws->hist_y[k + 1] == ws->hist_y[k]) {
            tr_tile_clear(w, id);
            placed = tr_worldgen_place_tile(sim, ws->hist_x[k], ws->hist_y[k],
                                            314, false, true, -1, 1);
            if (placed < 0)
                return placed;
        } else {
            rc = tr_worldgen_reset_to_type(sim, ws->hist_x[k], ws->hist_y[k],
                                           314);
            if (rc != TR_WG_OK)
                return rc;
        }
        id = tr_tile_id(w, ws->hist_x[k], ws->hist_y[k]);
        if (wire)
            w->state[id].bits |= UINT32_C(0x10000000);
        else
            w->state[id].bits &= ~UINT32_C(0x10000000);
        if (k == 0)
            continue;
        for (l = 0; l < 8; l++) {
            rc = tr_world_utils_tile_frame(sim, ws->hist_x[k - 1],
                                           ws->hist_y[k - 1] - l, 1);
            if (rc < 0)
                return rc;
        }
        if (k == ws->track_len - 1) {
            for (m = 0; m < ws->player_height; m++) {
                rc = tr_world_utils_tile_frame(sim, ws->hist_x[k],
                                               ws->hist_y[k] - m, 1);
                if (rc < 0)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_p102_track_place(tr_worldgen_sim_t *sim,
                        tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                        int32_t oy, int32_t min_len, int32_t max_len,
                        int *placed)
{
    int32_t i;

    *placed = 0;
    if (!find_origin(sim, &ox, &oy))
        return TR_WG_OK;
    ws->track_xdir = (ox <= sim->identity.max_tiles_x / 2) ? 1 : -1;
    ws->track_len = 1;
    /* TrackGenerator.cs 100: playerHeight is an instance field initialized
     * to 6 at `new TrackGenerator()` (WorldGen.cs 13656). Place() at 102-113
     * does not reset it, so leftover height from one PlacePath carries into
     * the next long/standard track. */
    for (i = 0; i < TR_P102_TRACK_HIST; i++) {
        ws->hist_x[i] = (int16_t)(ox + i * ws->track_xdir);
        ws->hist_y[i] = (int16_t)(oy + i);
        ws->hist_slope[i] = 1;
        ws->hist_mode[i] = 0;
    }
    if (!find_path(sim, ws, min_len, max_len))
        return TR_WG_OK;
    {
        int rc = place_path(sim, ws);

        if (rc != TR_WG_OK)
            return rc;
    }
    *placed = 1;
    return TR_WG_OK;
}
