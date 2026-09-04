/* DeadMansChestBiome.cs. Used by pass 102. */

#include "terraria/worldgen_micro_biomes.h"

#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_spider_caves_helpers.h"
#include "terraria/worldgen_structure_map.h"
#include "terraria/worldgen_tile_core.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)
#define TR_STATE_ACTUATOR UINT32_C(0x00000004)

enum {
    SITE_P102_BOULDER_N = 10210,
    SITE_P102_BOULDER_STEP = 10211,
    SITE_P102_DART_N = 10212,
    SITE_P102_DART_DIR = 10213,
    SITE_P102_EXP_PICK = 10214,
    SITE_P102_EXP_OFF = 10215,
    SITE_P102_DEAD_ITEM = 10216
};

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void clear_caches(tr_worldgen_pass_102_workspace_t *ws)
{
    ws->dart_n = 0;
    ws->wire_n = 0;
    ws->boulder_n = 0;
    ws->exp_n = 0;
}

static int add_wire(tr_worldgen_pass_102_workspace_t *ws, int32_t x, int32_t y,
                    int32_t dx, int32_t dy, int32_t steps)
{
    if (ws->wire_n >= TR_P102_WIRE_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->wires[ws->wire_n].x = x;
    ws->wires[ws->wire_n].y = y;
    ws->wires[ws->wire_n].dir_x = dx;
    ws->wires[ws->wire_n].dir_y = dy;
    ws->wires[ws->wire_n].steps = steps;
    ws->wire_n = tr_p102_add(ws->wire_n, 1);
    return TR_WG_OK;
}

static int is_good_spot(tr_worldgen_sim_t *sim,
                        tr_worldgen_pass_102_workspace_t *ws, int32_t x,
                        int32_t y, int *ok)
{
    const tr_world_t *w;
    size_t id;
    int32_t wires;
    int32_t tiles;
    int rc;

    *ok = 0;
    if (!tr_worldgen_in_world_sim(sim, x, y, 50))
        return TR_WG_OK;
    if (tr_worldgen_ocean_depths(sim, x, y))
        return TR_WG_OK;
    w = sim->world;
    if (!tr_worldgen_tile_in_array(w, x, y)
        || !tr_worldgen_tile_in_array(w, x, y + 2))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (w->tile_type[id] != 21)
        return TR_WG_OK;
    if ((int32_t)w->state[id].frame_x / 36 != 1)
        return TR_WG_OK;
    id = tr_tile_id(w, x, y + 2);
    if (!tr_tile_sets_can_be_cleared_during_generation((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    rc = tr_p102_count_wires(sim, x, y, 20, &wires);
    if (rc != TR_WG_OK)
        return rc;
    if (wires > 0)
        return TR_WG_OK;
    rc = tr_worldgen_count_tiles(sim, &ws->count, x, y, 0, 1, &tiles);
    if (rc != TR_WG_OK)
        return rc;
    if (tiles < 40)
        return TR_WG_OK;
    *ok = 1;
    return TR_WG_OK;
}

static int place_boulder_spot(tr_worldgen_sim_t *sim,
                              tr_worldgen_pass_102_workspace_t *ws,
                              int32_t px, int32_t py, int32_t y_push)
{
    const tr_world_t *w = sim->world;
    int32_t counts[TR_TILE_SETS_COUNT];
    int32_t i;
    int32_t j;
    size_t id;
    int32_t best;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;

    memset(counts, 0, sizeof(counts));
    for (i = px; i < px + 2; i++) {
        for (j = py - 4; j <= py; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id)
                && !tr_tile_sets_main_tile_frame_important(
                    (int32_t)w->tile_type[id])
                && sim->tile_solid[w->tile_type[id]]) {
                if ((int32_t)w->tile_type[id] >= TR_TILE_SETS_COUNT)
                    return TR_WG_ERR_RANGE;
                counts[w->tile_type[id]]++;
            }
            if ((active_at(w, id)
                 && !tr_tile_sets_can_be_cleared_during_generation(
                     (int32_t)w->tile_type[id]))
                || (active_at(w, id)
                    && tr_tile_sets_is_acontainer((int32_t)w->tile_type[id])))
                return TR_WG_OK;
        }
    }
    for (i = px - 1; i < px + 2 + 1; i++) {
        for (j = py - 4 - 1; j <= py - 4 + 2; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (!active_at(w, id)
                || tr_tile_sets_is_acontainer((int32_t)w->tile_type[id]))
                return TR_WG_OK;
        }
    }
    num = 2;
    num2 = px - num;
    num3 = py - 4 - num;
    num4 = px + num + 1;
    num5 = py - 4 + num + 1;
    for (i = num2; i <= num4; i++) {
        for (j = num3; j <= num5; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (active_at(w, id)
                && tr_tile_sets_is_acontainer((int32_t)w->tile_type[id]))
                return TR_WG_OK;
        }
    }
    best = -1;
    for (i = 0; i < TR_TILE_SETS_COUNT; i++) {
        if (best == -1 || counts[best] < counts[i])
            best = i;
    }
    if (ws->boulder_n >= TR_P102_BOULDER_CAP)
        return TR_WG_ERR_OVERFLOW;
    ws->boulders[ws->boulder_n].x = px;
    ws->boulders[ws->boulder_n].y = py;
    ws->boulders[ws->boulder_n].y_push = y_push - 1;
    ws->boulders[ws->boulder_n].required_height = 4;
    ws->boulders[ws->boulder_n].best_type = best;
    ws->boulder_n = tr_p102_add(ws->boulder_n, 1);
    return TR_WG_OK;
}

static int find_boulder_spot(tr_worldgen_sim_t *sim,
                             tr_worldgen_pass_102_workspace_t *ws, int32_t x,
                             int32_t y)
{
    const tr_world_t *w = sim->world;
    int32_t i;

    for (i = 0; i < 50; i++) {
        if (!tr_worldgen_tile_in_array(w, x, y - i))
            return TR_WG_ERR_RANGE;
        if (active_at(w, tr_tile_id(w, x, y - i)))
            return place_boulder_spot(sim, ws, x, y - i, i);
    }
    return TR_WG_OK;
}

static int find_boulder_spots(tr_worldgen_sim_t *sim,
                              tr_worldgen_pass_102_workspace_t *ws,
                              int32_t pos_x, int32_t pos_y)
{
    int32_t x;
    int32_t n;
    int32_t n2;
    int32_t n3;
    int32_t i;
    int32_t n4;
    int32_t n5;
    int32_t x2;
    int rc;

    x = pos_x;
    n = tr_rng_next_range(&sim->gen_rand, 2, 5, SITE_P102_BOULDER_N);
    n2 = tr_rng_next_range(&sim->gen_rand, 2, 5, SITE_P102_BOULDER_STEP);
    x -= (n / 2) * n2;
    n3 = pos_y - 6;
    for (i = 0; i <= n; i++) {
        rc = find_boulder_spot(sim, ws, x, n3);
        if (rc != TR_WG_OK)
            return rc;
        x += n2;
    }
    if (ws->boulder_n <= 0)
        return TR_WG_OK;
    n4 = ws->boulders[0].x;
    n5 = ws->boulders[0].x;
    for (i = 1; i < ws->boulder_n; i++) {
        x2 = ws->boulders[i].x;
        if (n4 > x2)
            n4 = x2;
        if (n5 < x2)
            n5 = x2;
    }
    if (n4 > pos_x)
        n4 = pos_x;
    if (n5 < pos_x)
        n5 = pos_x;
    rc = add_wire(ws, n4, n3 - 1, 1, 0, n5 - n4);
    if (rc != TR_WG_OK)
        return rc;
    return add_wire(ws, pos_x, pos_y, 0, -1, 7);
}

static int find_dart_single(tr_worldgen_sim_t *sim,
                            tr_worldgen_pass_102_workspace_t *ws,
                            int32_t pos_x, int32_t pos_y, int32_t dir, int *hit)
{
    const tr_world_t *w = sim->world;
    int32_t i;
    int32_t tx;
    size_t id;

    *hit = 0;
    for (i = 0; i < 20; i++) {
        tx = pos_x + i * dir;
        if (!tr_worldgen_tile_in_array(w, tx, pos_y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, tx, pos_y);
        if ((!active_at(w, id)
             || !tr_tile_sets_is_acontainer((int32_t)w->tile_type[id]))
            && active_at(w, id) && sim->tile_solid[w->tile_type[id]]) {
            if (i >= 5 && (w->state[id].bits & TR_STATE_ACTUATOR) == 0
                && !tr_tile_sets_main_tile_frame_important(
                    (int32_t)w->tile_type[id])
                && tr_tile_sets_can_be_cleared_during_generation(
                    (int32_t)w->tile_type[id])) {
                if (ws->dart_n >= TR_P102_DART_CAP)
                    return TR_WG_ERR_OVERFLOW;
                ws->darts[ws->dart_n].x = pos_x;
                ws->darts[ws->dart_n].y = pos_y;
                ws->darts[ws->dart_n].direction_x = dir;
                ws->darts[ws->dart_n].tile_x = pos_x;
                ws->darts[ws->dart_n].tile_y = pos_y;
                ws->darts[ws->dart_n].x_push = i;
                ws->dart_n = tr_p102_add(ws->dart_n, 1);
                *hit = 1;
                return TR_WG_OK;
            }
            return TR_WG_OK;
        }
    }
    return TR_WG_OK;
}

static int find_dart_spots(tr_worldgen_sim_t *sim,
                           tr_worldgen_pass_102_workspace_t *ws, int32_t pos_x,
                           int32_t pos_y)
{
    int32_t n;
    int32_t dir;
    int32_t steps;
    int32_t i;
    int hit;
    int rc;

    n = tr_rng_next_range(&sim->gen_rand, 3, 7, SITE_P102_DART_N);
    dir = (tr_rng_next_max(&sim->gen_rand, 2, SITE_P102_DART_DIR) != 0) ? 1 : -1;
    steps = -1;
    for (i = 0; i < n; i++) {
        rc = find_dart_single(sim, ws, pos_x, pos_y, dir, &hit);
        if (rc != TR_WG_OK)
            return rc;
        dir *= -1;
        pos_y--;
        if (hit)
            steps = i;
    }
    return add_wire(ws, pos_x, pos_y + n, 0, -1, steps);
}

static int enough_traps(const tr_worldgen_pass_102_workspace_t *ws)
{
    if (ws->boulder_n >= 1 || ws->exp_n >= 1)
        return ws->dart_n >= 1;
    return 0;
}

int tr_p102_dead_mans_possible(tr_worldgen_sim_t *sim,
                               tr_worldgen_pass_102_workspace_t *ws)
{
    uint8_t valid[TR_TILE_SETS_COUNT];
    int32_t j;
    int ok;
    int can;
    int rc;
    tr_rect_i32_t area;

    ws->trap_chest_n = 0;
    tr_p102_fill_general(valid, TR_TILE_SETS_COUNT);
    valid[21] = 1;
    valid[467] = 1;
    for (j = 0; j < TR_WG_CHEST_CAP; j++) {
        if (!sim->chests->chests[j].occupied)
            continue;
        rc = is_good_spot(sim, ws, sim->chests->chests[j].x,
                          sim->chests->chests[j].y, &ok);
        if (rc != TR_WG_OK)
            return rc;
        if (!ok)
            continue;
        clear_caches(ws);
        rc = find_boulder_spots(sim, ws, sim->chests->chests[j].x,
                                sim->chests->chests[j].y + 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = find_dart_spots(sim, ws, sim->chests->chests[j].x,
                             sim->chests->chests[j].y + 1);
        if (rc != TR_WG_OK)
            return rc;
        if (!enough_traps(ws))
            continue;
        area.x = sim->chests->chests[j].x;
        area.y = sim->chests->chests[j].y;
        area.width = 1;
        area.height = 1;
        rc = tr_worldgen_structure_can_place(sim, area, valid, TR_TILE_SETS_COUNT,
                                             10, &can);
        if (rc != TR_WG_OK)
            return rc;
        if (!can)
            continue;
        if (ws->trap_chest_n >= TR_P102_CHEST_LIST_CAP)
            return TR_WG_ERR_OVERFLOW;
        ws->trap_chests[ws->trap_chest_n] = j;
        ws->trap_chest_n = tr_p102_add(ws->trap_chest_n, 1);
    }
    return TR_WG_OK;
}

static int is_good_explosive(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int *ok)
{
    const tr_world_t *w = sim->world;
    size_t id;

    *ok = 0;
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (active_at(w, id)
        && tr_tile_sets_is_acontainer((int32_t)w->tile_type[id]))
        return TR_WG_OK;
    if (active_at(w, id) && sim->tile_solid[w->tile_type[id]]
        && !tr_tile_sets_main_tile_frame_important((int32_t)w->tile_type[id])
        && !sim->tile_solid_top[w->tile_type[id]])
        *ok = 1;
    return TR_WG_OK;
}

static int find_explosive_spots(tr_worldgen_sim_t *sim,
                                tr_worldgen_pass_102_workspace_t *ws,
                                int32_t pos_x, int32_t pos_y)
{
    int32_t list[16];
    int32_t ln;
    int32_t x;
    int32_t y;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t i;
    int ok;
    int rc;

    x = pos_x;
    y = pos_y + 3;
    ln = 0;
    rc = is_good_explosive(sim, x, y, &ok);
    if (rc != TR_WG_OK)
        return rc;
    if (ok) {
        list[ln] = x;
        ln++;
    }
    x++;
    rc = is_good_explosive(sim, x, y, &ok);
    if (rc != TR_WG_OK)
        return rc;
    if (ok) {
        if (ln >= 16)
            return TR_WG_ERR_OVERFLOW;
        list[ln] = x;
        ln++;
    }
    num = -1;
    if (ln > 0)
        num = list[tr_rng_next_max(&sim->gen_rand, ln, SITE_P102_EXP_PICK)];
    ln = 0;
    x += tr_rng_next_range(&sim->gen_rand, 2, 6, SITE_P102_EXP_OFF);
    num2 = 4;
    for (i = x; i < x + num2; i++) {
        rc = is_good_explosive(sim, i, y, &ok);
        if (rc != TR_WG_OK)
            return rc;
        if (ok) {
            if (ln >= 16)
                return TR_WG_ERR_OVERFLOW;
            list[ln] = i;
            ln++;
        }
    }
    num3 = -1;
    if (ln > 0)
        num3 = list[tr_rng_next_max(&sim->gen_rand, ln, SITE_P102_EXP_PICK)];
    x = pos_x - num2 - tr_rng_next_range(&sim->gen_rand, 2, 6, SITE_P102_EXP_OFF);
    for (i = x; i < x + num2; i++) {
        rc = is_good_explosive(sim, i, y, &ok);
        if (rc != TR_WG_OK)
            return rc;
        if (ok) {
            if (ln >= 16)
                return TR_WG_ERR_OVERFLOW;
            list[ln] = i;
            ln++;
        }
    }
    num4 = -1;
    if (ln > 0)
        num4 = list[tr_rng_next_max(&sim->gen_rand, ln, SITE_P102_EXP_PICK)];
    if (num4 != -1) {
        if (ws->exp_n >= TR_P102_EXP_CAP)
            return TR_WG_ERR_OVERFLOW;
        ws->explosives[ws->exp_n].x = num4;
        ws->explosives[ws->exp_n].y = y;
        ws->exp_n = tr_p102_add(ws->exp_n, 1);
    }
    if (num != -1) {
        if (ws->exp_n >= TR_P102_EXP_CAP)
            return TR_WG_ERR_OVERFLOW;
        ws->explosives[ws->exp_n].x = num;
        ws->explosives[ws->exp_n].y = y;
        ws->exp_n = tr_p102_add(ws->exp_n, 1);
    }
    if (num3 != -1) {
        if (ws->exp_n >= TR_P102_EXP_CAP)
            return TR_WG_ERR_OVERFLOW;
        ws->explosives[ws->exp_n].x = num3;
        ws->explosives[ws->exp_n].y = y;
        ws->exp_n = tr_p102_add(ws->exp_n, 1);
    }
    return TR_WG_OK;
}

static int place_wire_line(tr_world_t *w, int32_t x, int32_t y, int32_t dx,
                           int32_t dy, int32_t steps)
{
    int32_t i;
    int32_t px;
    int32_t py;

    for (i = 0; i <= steps; i++) {
        px = x + dx * i;
        py = y + dy * i;
        if (!tr_worldgen_tile_in_array(w, px, py))
            return TR_WG_ERR_RANGE;
        w->state[tr_tile_id(w, px, py)].bits |= TR_STATE_WIRE_RED;
    }
    return TR_WG_OK;
}

static int turn_gold(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    size_t id;
    int32_t chest;
    int32_t k;
    tr_worldgen_chest_item_t item2;

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            if (!tr_worldgen_tile_in_array(w, x + i, y + j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, x + i, y + j);
            w->tile_type[id] = 467;
            w->state[id].frame_x = (int16_t)(144 + i * 18);
            w->state[id].frame_y = (int16_t)(j * 18);
        }
    }
    if (tr_rng_next_max(&sim->gen_rand, 3, SITE_P102_DEAD_ITEM) != 0)
        return TR_WG_OK;
    chest = -1;
    for (k = 0; k < TR_WG_CHEST_CAP; k++) {
        if (sim->chests->chests[k].occupied && sim->chests->chests[k].x == x
            && sim->chests->chests[k].y == y) {
            chest = k;
            break;
        }
    }
    if (chest <= -1)
        return TR_WG_OK;
    for (k = TR_WG_CHEST_ITEMS - 2; k > 0; k--) {
        if (sim->chests->chests[chest].item[k].stack != 0) {
            item2 = sim->chests->chests[chest].item[k];
            sim->chests->chests[chest].item[k + 1] = item2;
        }
    }
    sim->chests->chests[chest].item[1].type = 5007;
    sim->chests->chests[chest].item[1].stack = 1;
    sim->chests->chests[chest].item[1].prefix = 0;
    return TR_WG_OK;
}

static int place_dart(tr_worldgen_sim_t *sim, const tr_p102_dart_t *d)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (!tr_worldgen_tile_in_array(w, d->tile_x + d->x_push * d->direction_x,
                                   d->tile_y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, d->tile_x + d->x_push * d->direction_x, d->tile_y);
    w->tile_type[id] = 137;
    w->state[id].frame_y = 0;
    w->state[id].frame_x = (d->direction_x == -1) ? 18 : 0;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    /* DeadMansChestBiome.cs 444: TileFrame(x, y) uses the stored chest cell. */
    rc = tr_worldgen_tile_frame(sim, d->tile_x, d->tile_y, 1);
    if (rc < 0)
        return rc;
    return place_wire_line(w, d->x, d->y, d->direction_x, 0, d->x_push);
}

static int place_boulder(tr_worldgen_sim_t *sim, const tr_p102_boulder_t *b)
{
    tr_world_t *w = sim->world;
    int32_t i;
    int32_t j;
    size_t id;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t k;
    int32_t l;
    int rc;
    int placed;

    for (i = b->x; i < b->x + 2; i++) {
        for (j = b->y - b->required_height; j <= b->y + 2; j++) {
            if (!tr_worldgen_tile_in_array(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if (j < b->y - b->required_height + 2) {
                w->state[id].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK
                                       | TR_STATE_ACTIVE | TR_STATE_ACTUATED);
            } else if (j <= b->y) {
                if (!active_at(w, id)) {
                    w->state[id].bits |= TR_STATE_ACTIVE;
                    w->tile_type[id] = (uint16_t)b->best_type;
                }
                w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
                w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
                w->state[id].bits |= TR_STATE_ACTUATOR;
                w->state[id].bits |= TR_STATE_WIRE_RED;
                rc = tr_worldgen_tile_frame(sim, i, j, 1);
                if (rc < 0)
                    return rc;
            } else {
                w->state[id].bits &= ~(TR_STATE_SLOPE_MASK | TR_STATE_HALF_BLOCK
                                       | TR_STATE_ACTIVE | TR_STATE_ACTUATED);
            }
        }
    }
    num = b->x + 1;
    num2 = b->y - b->required_height + 1;
    num3 = 3;
    num4 = num - num3;
    num5 = num2 - num3;
    num6 = num + num3 - 1;
    num7 = num2 + num3 - 1;
    for (k = num4; k <= num6; k++) {
        for (l = num5; l <= num7; l++) {
            if (!tr_worldgen_tile_in_array(w, k, l))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, k, l);
            if (w->tile_type[id] != 138)
                w->tile_type[id] = 1;
        }
    }
    placed = tr_worldgen_place_tile(sim, num, num2, 138, false, false, -1, 0);
    if (placed < 0)
        return placed;
    return place_wire_line(w, b->x, b->y, 0, 1, b->y_push);
}

static int place_explosive(tr_worldgen_sim_t *sim, const tr_p102_exp_t *e)
{
    tr_world_t *w = sim->world;
    size_t id;
    int rc;

    if (!tr_worldgen_tile_in_array(w, e->x, e->y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, e->x, e->y);
    w->tile_type[id] = 141;
    w->state[id].frame_x = 0;
    w->state[id].frame_y = 0;
    w->state[id].bits &= ~TR_STATE_SLOPE_MASK;
    w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
    rc = tr_worldgen_tile_frame(sim, e->x, e->y, 1);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

static int place_wires_for_explosives(tr_world_t *w,
                                      const tr_worldgen_pass_102_workspace_t *ws,
                                      int32_t ox, int32_t oy)
{
    int32_t num;
    int32_t num2;
    int32_t y;
    int32_t i;
    int32_t x;
    int rc;

    if (ws->exp_n <= 0)
        return TR_WG_OK;
    rc = place_wire_line(w, ox, oy, 0, 1, ws->explosives[0].y - oy);
    if (rc != TR_WG_OK)
        return rc;
    num = ws->explosives[0].x;
    num2 = ws->explosives[0].x;
    y = ws->explosives[0].y;
    for (i = 1; i < ws->exp_n; i++) {
        x = ws->explosives[i].x;
        if (num > x)
            num = x;
        if (num2 < x)
            num2 = x;
    }
    return place_wire_line(w, num, y, 1, 0, num2 - num);
}

int tr_p102_dead_mans_place(tr_worldgen_sim_t *sim,
                            tr_worldgen_pass_102_workspace_t *ws, int32_t ox,
                            int32_t oy, int *placed)
{
    int ok;
    int rc;
    int32_t i;

    *placed = 0;
    rc = is_good_spot(sim, ws, ox, oy, &ok);
    if (rc != TR_WG_OK)
        return rc;
    if (!ok)
        return TR_WG_OK;
    clear_caches(ws);
    rc = find_boulder_spots(sim, ws, ox, oy + 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = find_dart_spots(sim, ws, ox, oy + 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = find_explosive_spots(sim, ws, ox, oy + 1);
    if (rc != TR_WG_OK)
        return rc;
    if (!enough_traps(ws))
        return TR_WG_OK;
    rc = turn_gold(sim, ox, oy);
    if (rc != TR_WG_OK)
        return rc;
    for (i = 0; i < ws->dart_n; i++) {
        rc = place_dart(sim, &ws->darts[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (i = 0; i < ws->wire_n; i++) {
        rc = place_wire_line(sim->world, ws->wires[i].x, ws->wires[i].y,
                             ws->wires[i].dir_x, ws->wires[i].dir_y,
                             ws->wires[i].steps);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (i = 0; i < ws->boulder_n; i++) {
        rc = place_boulder(sim, &ws->boulders[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    for (i = 0; i < ws->exp_n; i++) {
        rc = place_explosive(sim, &ws->explosives[i]);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = place_wires_for_explosives(sim->world, ws, ox, oy);
    if (rc != TR_WG_OK)
        return rc;
    *placed = 1;
    return TR_WG_OK;
}
