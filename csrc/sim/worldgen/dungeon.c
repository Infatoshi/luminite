#include "terraria/worldgen_dungeon.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_dungeon_furniture.h"
#include "terraria/worldgen_dungeon_rooms.h"
#include "terraria/worldgen_dungeon_tree.h"
#include "terraria/worldgen_pass_032_dungeon.h"
#include "terraria/worldgen_place_wall.h"


static uint32_t wall_hash(int32_t x, int32_t y)
{
    uint32_t h;

    h = (uint32_t)x * 2246822519u + (uint32_t)y * 3266489917u;
    return h;
}

static int wall_vis_has(const tr_worldgen_dungeon_workspace_t *ws, int32_t x,
                        int32_t y)
{
    uint32_t h;
    uint32_t i;
    uint32_t n;

    h = wall_hash(x, y);
    n = (uint32_t)TR_DUNGEON_WALL_QCAP;
    for (i = 0; i < n; i++) {
        uint32_t slot;

        slot = (h + i) % n;
        if (!ws->vis_used[slot])
            return 0;
        if (ws->vis_x[slot] == x && ws->vis_y[slot] == y)
            return 1;
    }
    return 1;
}

static int wall_vis_add(tr_worldgen_dungeon_workspace_t *ws, int32_t x,
                        int32_t y)
{
    uint32_t h;
    uint32_t i;
    uint32_t n;

    h = wall_hash(x, y);
    n = (uint32_t)TR_DUNGEON_WALL_QCAP;
    for (i = 0; i < n; i++) {
        uint32_t slot;

        slot = (h + i) % n;
        if (!ws->vis_used[slot]) {
            ws->vis_used[slot] = 1;
            ws->vis_x[slot] = x;
            ws->vis_y[slot] = y;
            return TR_WG_OK;
        }
        if (ws->vis_x[slot] == x && ws->vis_y[slot] == y)
            return TR_WG_OK;
    }
    return TR_WG_ERR_OVERFLOW;
}

static void wall_vis_clear(tr_worldgen_dungeon_workspace_t *ws)
{
    int32_t i;

    for (i = 0; i < TR_DUNGEON_WALL_QCAP; i = tr_dungeon_cs_add(i, 1))
        ws->vis_used[i] = 0;
}

/* WorldGen.Spread.WallDungeon:441. List/HashSet become caller-owned queues. */
static int dungeon_wall_dungeon(tr_worldgen_sim_t *sim,
                                tr_worldgen_dungeon_workspace_t *ws, int32_t x,
                                int32_t y, int32_t wall_type)
{
    tr_world_t *w;
    int32_t qh;
    int32_t qt;
    int32_t max_x;
    int32_t max_y;
    uint16_t want;
    int rc;

    if (!tr_worldgen_in_world_sim(sim, x, y, 0))
        return TR_WG_OK;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    want = (uint16_t)wall_type;
    wall_vis_clear(ws);
    qh = 0;
    qt = 0;
    ws->wall_qx[qt] = x;
    ws->wall_qy[qt] = y;
    qt = 1;
    while (qh < qt) {
        int32_t px;
        int32_t py;
        size_t id;
        int solid;
        int32_t nx[4];
        int32_t ny[4];
        int k;

        px = ws->wall_qx[qh];
        py = ws->wall_qy[qh];
        qh++;
        if (!tr_worldgen_in_world(px, py, 1, max_x, max_y))
            continue;
        rc = wall_vis_add(ws, px, py);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_tile_id(w, px, py, &id);
        if (rc != TR_WG_OK)
            return rc;
        solid = tr_worldgen_solid_tile(sim, px, py, 0);
        if (solid < 0)
            return solid;
        /* Spread.WallDungeon:465. Missing else-if painted brick walls and
         * left wall 7 where the sidecar/oracle wrote 95 at (3113,564). */
        if (!solid && w->wall_type[id] != want && w->wall_type[id] > 0
            && w->wall_type[id] != (uint16_t)TR_DUNGEON_WALL_LAVA) {
            w->wall_type[id] = want;
            nx[0] = tr_dungeon_cs_sub(px, 1);
            ny[0] = py;
            nx[1] = tr_dungeon_cs_add(px, 1);
            ny[1] = py;
            nx[2] = px;
            ny[2] = tr_dungeon_cs_sub(py, 1);
            nx[3] = px;
            ny[3] = tr_dungeon_cs_add(py, 1);
            for (k = 0; k < 4; k++) {
                if (wall_vis_has(ws, nx[k], ny[k]))
                    continue;
                if (qt >= TR_DUNGEON_WALL_QCAP)
                    return TR_WG_ERR_OVERFLOW;
                ws->wall_qx[qt] = nx[k];
                ws->wall_qy[qt] = ny[k];
                qt++;
            }
        } else if (tr_dungeon_active(w, id)) {
            w->wall_type[id] = want;
        }
    }
    return TR_WG_OK;
}

/* INTEGRATE: replace with WorldGen.PlaceDoor owner. WorldGen.cs:19794. */
static int dungeon_place_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                              int32_t style)
{
    tr_world_t *w;
    size_t above2;
    size_t here;
    size_t up;
    size_t down;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t draw;
    int solid;
    int rc;

    w = sim->world;
    num = style / 36;
    num2 = style % 36;
    num3 = tr_dungeon_cs_mul(54, num);
    num4 = tr_dungeon_cs_mul(54, num2);
    rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_sub(j, 2), &above2);
    if (rc != TR_WG_OK)
        return 0;
    rc = tr_dungeon_tile_id(w, i, j, &here);
    if (rc != TR_WG_OK)
        return 0;
    rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_sub(j, 1), &up);
    if (rc != TR_WG_OK)
        return 0;
    rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_add(j, 1), &down);
    if (rc != TR_WG_OK)
        return 0;
    solid = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[above2]);
    if (solid < 0)
        solid = tr_worldgen_tbl_solid((int32_t)w->tile_type[above2]);
    if (!(tr_dungeon_nactive(w, above2) && solid))
        return 0;
    solid = tr_worldgen_solid_tile(sim, i, tr_dungeon_cs_add(j, 2), 0);
    if (solid < 0)
        return 0;
    if (!solid)
        return 0;
    tr_dungeon_set_active(w, up, 1);
    w->tile_type[up] = (uint16_t)TR_DUNGEON_DOOR;
    w->state[up].frame_y = tr_i32_to_i16(num4);
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 19805u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[up].frame_x = tr_i32_to_i16(tr_dungeon_cs_add(num3, draw * 18));
    tr_dungeon_set_active(w, here, 1);
    w->tile_type[here] = (uint16_t)TR_DUNGEON_DOOR;
    w->state[here].frame_y = tr_i32_to_i16(tr_dungeon_cs_add(num4, 18));
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 19809u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[here].frame_x = tr_i32_to_i16(tr_dungeon_cs_add(num3, draw * 18));
    tr_dungeon_set_active(w, down, 1);
    w->tile_type[down] = (uint16_t)TR_DUNGEON_DOOR;
    w->state[down].frame_y = tr_i32_to_i16(tr_dungeon_cs_add(num4, 36));
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 19813u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    w->state[down].frame_x = tr_i32_to_i16(tr_dungeon_cs_add(num3, draw * 18));
    return TR_WG_OK;
}

/* INTEGRATE: replace with tr_worldgen_place_tile type 10. WorldGen.cs:43257. */
static int dungeon_place_tile_door(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                   int32_t style)
{
    tr_world_t *w;
    tr_collision_query_t cq;
    size_t id;
    int empty;
    int solid_num;
    int rc;
    int32_t max_x;
    int32_t max_y;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (i < 0 || j < 0 || i >= max_x || j >= max_y)
        return TR_WG_OK;
    rc = tr_dungeon_tile_id(w, i, j, &id);
    if (rc != TR_WG_OK)
        return rc;
    solid_num = tr_worldgen_tile_solid(sim, TR_DUNGEON_DOOR);
    if (solid_num < 0)
        solid_num = tr_worldgen_tbl_solid(TR_DUNGEON_DOOR);
    tr_collision_query_init(&cq, w);
    cq.max_tiles_x = max_x;
    cq.max_tiles_y = max_y;
    cq.tile_solid = sim->tile_solid;
    cq.tile_solid_len = sim->tile_solid_len;
    cq.tile_solid_top = sim->tile_solid_top;
    cq.tile_solid_top_len = sim->tile_solid_top_len;
    {
        tr_cq_entity_t npcs[TR_CQ_MAX_NPCS];
        int32_t n = 0;
        int32_t k;

        for (k = 0; k < TR_WG_NPC_CAP && n < TR_CQ_MAX_NPCS; k++) {
            if (!sim->npcs[k].active)
                continue;
            npcs[n].active = 1;
            npcs[n].dead = 0;
            npcs[n].ghost = 0;
            npcs[n].x = (int32_t)sim->npcs[k].pos_x;
            npcs[n].y = (int32_t)sim->npcs[k].pos_y;
            npcs[n].width = sim->npcs[k].width;
            npcs[n].height = sim->npcs[k].height;
            n++;
        }
        cq.npcs = npcs;
        cq.npc_count = n;
        empty = 0;
        rc = tr_collision_empty_tile(&cq, i, j, 0, &empty);
    }
    if (rc != TR_CQ_OK)
        return TR_WG_ERR_RANGE;
    if (!(empty || !solid_num))
        return TR_WG_OK;
    /* WorldGen.cs 42988-42992 PlaceTile ResetsHalfBrickPlacementAttempt.
     * Type 10 defaults true. getGoodWorldGen flips DungeonEnt facing (25404),
     * so the door cell can be a leftover inactive brick; this writes 0 even
     * when PlaceDoor then no-ops. */
    if (tr_tile_sets_resets_half_brick_placement_attempt(TR_DUNGEON_DOOR)
        && (!tr_dungeon_active(w, id)
            || !tr_tile_sets_main_tile_frame_important(
                   (int32_t)w->tile_type[id]))) {
        w->state[id].bits &= ~TR_STATE_HALF_BLOCK;
        w->state[id].frame_y = 0;
        w->state[id].frame_x = 0;
    }
    {
        size_t up1;
        size_t up2;
        size_t up3;
        size_t dn1;
        size_t dn2;
        size_t dn3;
        int s3;

        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_sub(j, 1), &up1);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_sub(j, 2), &up2);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_sub(j, 3), &up3);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_add(j, 1), &dn1);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_add(j, 2), &dn2);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, tr_dungeon_cs_add(j, 3), &dn3);
        if (rc != TR_WG_OK)
            return TR_WG_OK;
        s3 = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[up3]);
        if (s3 < 0)
            s3 = tr_worldgen_tbl_solid((int32_t)w->tile_type[up3]);
        if (!tr_dungeon_active(w, up1) && !tr_dungeon_active(w, up2)
            && tr_dungeon_active(w, up3) && s3) {
            rc = dungeon_place_door(sim, i, tr_dungeon_cs_sub(j, 1), style);
            if (rc != TR_WG_OK)
                return rc;
            return tr_worldgen_pass_032_square_tile_frame(sim, i, j, 1);
        }
        s3 = tr_worldgen_tile_solid(sim, (int32_t)w->tile_type[dn3]);
        if (s3 < 0)
            s3 = tr_worldgen_tbl_solid((int32_t)w->tile_type[dn3]);
        if (tr_dungeon_active(w, dn1) || tr_dungeon_active(w, dn2)
            || !tr_dungeon_active(w, dn3) || !s3)
            return TR_WG_OK;
        rc = dungeon_place_door(sim, i, tr_dungeon_cs_add(j, 1), style);
        if (rc != TR_WG_OK)
            return rc;
        return tr_worldgen_pass_032_square_tile_frame(sim, i, j, 1);
    }
    return TR_WG_OK;
}

static void place_brick(tr_world_t *w, size_t id, uint16_t tile_type)
{
    tr_dungeon_set_active(w, id, 1);
    w->tile_type[id] = tile_type;
    tr_dungeon_clear_slope(w, id);
}

static int fill_brick_rect(tr_worldgen_sim_t *sim, int32_t x0, int32_t x1,
                           int32_t y0, int32_t y1, uint16_t tile_type,
                           int32_t wall_type, int only_if_not_wall)
{
    tr_world_t *w = sim->world;
    int32_t m;
    int32_t n;
    int rc;

    for (m = x0; m < x1; m = tr_dungeon_cs_add(m, 1)) {
        for (n = y0; n < y1; n = tr_dungeon_cs_add(n, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, m, n, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id].amount = 0;
            if (!only_if_not_wall || w->wall_type[id] != (uint16_t)wall_type)
                place_brick(w, id, tile_type);
        }
    }
    return TR_WG_OK;
}

/* WorldGen.DungeonPitTrap:24757-24860. */
int tr_worldgen_dungeon_pit_trap(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 uint16_t tile_type, int32_t wall_type,
                                 int *placed)
{
    tr_world_t *w;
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
    int32_t m;
    int32_t n;
    int32_t draw;
    int flag;
    int flag2;
    int solid;
    int rc;

    if (placed == NULL)
        return TR_WG_ERR_INVAL;
    *placed = 0;
    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    num = 30;
    num2 = j;
    num3 = num2;
    rc = tr_dungeon_next_range(&sim->gen_rand, 8, 19, 24763u, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 19, 46, 24764u, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 6, 10, 24765u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num6 = tr_dungeon_cs_add(num4, draw);
    rc = tr_dungeon_next_range(&sim->gen_rand, 6, 10, 24766u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num7 = tr_dungeon_cs_add(num5, draw);
    rc = tr_dungeon_tile_id(w, i, num2, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id]))
        return TR_WG_OK;
    if (tr_dungeon_active(w, id))
        return TR_WG_OK;
    for (k = num2; k < sim->identity.max_tiles_y; k = tr_dungeon_cs_add(k, 1)) {
        if (k > tr_dungeon_cs_sub(sim->identity.max_tiles_y, 300))
            return TR_WG_OK;
        rc = tr_dungeon_tile_id(w, i, k, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (tr_dungeon_active(w, id)) {
            solid = tr_worldgen_solid_tile(sim, i, k, 0);
            if (solid < 0)
                return solid;
            if (solid) {
                if (w->tile_type[id] == (uint16_t)TR_DUNGEON_SPIKE)
                    return TR_WG_OK;
                num2 = k;
                break;
            }
        }
    }
    rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(i, num4), num2, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id]))
        return TR_WG_OK;
    rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(i, num4), num2, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id]))
        return TR_WG_OK;
    flag = 1;
    for (l = num2; l < tr_dungeon_cs_add(num2, num); l = tr_dungeon_cs_add(l, 1)) {
        flag = 1;
        for (m = tr_dungeon_cs_sub(i, num4); m <= tr_dungeon_cs_add(i, num4);
             m = tr_dungeon_cs_add(m, 1)) {
            rc = tr_dungeon_tile_id(w, m, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_dungeon_active(w, id)
                && tr_dungeon_tile_dungeon((int32_t)w->tile_type[id]))
                flag = 0;
        }
        if (flag) {
            num2 = l;
            break;
        }
    }
    for (n = tr_dungeon_cs_sub(i, num4); n <= tr_dungeon_cs_add(i, num4);
         n = tr_dungeon_cs_add(n, 1)) {
        int32_t num8;

        for (num8 = num2; num8 <= tr_dungeon_cs_add(num2, num5);
             num8 = tr_dungeon_cs_add(num8, 1)) {
            rc = tr_dungeon_tile_id(w, n, num8, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_dungeon_active(w, id)
                && (tr_dungeon_tile_dungeon((int32_t)w->tile_type[id])
                    || w->tile_type[id] == sim->cracked_type))
                return TR_WG_OK;
        }
    }
    flag2 = 0;
    if (sim->dungeon_lake) {
        flag2 = 1;
        sim->dungeon_lake = false;
    } else {
        rc = tr_dungeon_next_max(&sim->gen_rand, 8, 24816u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            flag2 = 1;
    }
    for (n = tr_dungeon_cs_sub(i, num4); n <= tr_dungeon_cs_add(i, num4);
         n = tr_dungeon_cs_add(n, 1)) {
        int32_t num10;

        for (num10 = num3; num10 <= tr_dungeon_cs_add(num2, num5);
             num10 = tr_dungeon_cs_add(num10, 1)) {
            rc = tr_dungeon_tile_id(w, n, num10, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_dungeon_tile_dungeon((int32_t)w->tile_type[id])) {
                w->tile_type[id] = sim->cracked_type;
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
    }
    for (n = tr_dungeon_cs_sub(i, num6); n <= tr_dungeon_cs_add(i, num6);
         n = tr_dungeon_cs_add(n, 1)) {
        int32_t num12;

        for (num12 = num3; num12 <= tr_dungeon_cs_add(num2, num7);
             num12 = tr_dungeon_cs_add(num12, 1)) {
            rc = tr_dungeon_tile_id(w, n, num12, &id);
            if (rc != TR_WG_OK)
                return rc;
            tr_dungeon_lava_false(w, id);
            w->liquid[id].amount = 0;
            if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])
                && w->tile_type[id] != sim->cracked_type) {
                place_brick(w, id, tile_type);
                if (n > tr_dungeon_cs_sub(i, num6)
                    && n < tr_dungeon_cs_add(i, num6)
                    && num12 < tr_dungeon_cs_add(num2, num7))
                    w->wall_type[id] = (uint16_t)wall_type;
            }
        }
    }
    for (n = tr_dungeon_cs_sub(i, num4); n <= tr_dungeon_cs_add(i, num4);
         n = tr_dungeon_cs_add(n, 1)) {
        int32_t num14;

        for (num14 = num3; num14 <= tr_dungeon_cs_add(num2, num5);
             num14 = tr_dungeon_cs_add(num14, 1)) {
            rc = tr_dungeon_tile_id(w, n, num14, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (w->tile_type[id] != sim->cracked_type) {
                if (flag2)
                    w->liquid[id].amount = 255;
                if (n == tr_dungeon_cs_sub(i, num4)
                    || n == tr_dungeon_cs_add(i, num4)
                    || num14 == tr_dungeon_cs_add(num2, num5))
                    w->tile_type[id] = (uint16_t)TR_DUNGEON_SPIKE;
                else if ((n == tr_dungeon_cs_add(tr_dungeon_cs_sub(i, num4), 1)
                          && num14 % 2 == 0)
                         || (n == tr_dungeon_cs_sub(tr_dungeon_cs_add(i, num4), 1)
                             && num14 % 2 == 0)
                         || (num14
                                 == tr_dungeon_cs_sub(
                                     tr_dungeon_cs_add(num2, num5), 1)
                             && n % 2 == 0))
                    w->tile_type[id] = (uint16_t)TR_DUNGEON_SPIKE;
                else
                    tr_dungeon_set_active(w, id, 0);
            }
        }
    }
    *placed = 1;
    return TR_WG_OK;
}

static int ent_clear_liquid_area(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t num = 60;
    int32_t k;
    int32_t l;
    int rc;

    for (k = tr_dungeon_cs_sub(i, num); k < tr_dungeon_cs_add(i, num);
         k = tr_dungeon_cs_add(k, 1)) {
        for (l = tr_dungeon_cs_sub(j, num); l < tr_dungeon_cs_add(j, num);
             l = tr_dungeon_cs_add(l, 1)) {
            size_t id;

            if (!tr_worldgen_in_world_sim(sim, k, l, 0))
                continue;
            rc = tr_dungeon_tile_id(w, k, l, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id].amount = 0;
            tr_dungeon_lava_false(w, id);
            tr_dungeon_clear_slope(w, id);
        }
    }
    return TR_WG_OK;
}

/* WorldGen.DungeonEnt:25381-25902. Old Man spawn is INTEGRATE. */
int tr_worldgen_dungeon_ent(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            uint16_t tile_type, int32_t wall_type)
{
    tr_world_t *w;
    tr_vec2d_t vector2d;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    int32_t num10;
    int32_t num15;
    int32_t num16;
    int32_t num17;
    int32_t num18;
    int32_t num20;
    int32_t draw;
    int32_t max_x;
    int32_t max_y;
    double dx;
    double dy;
    int rc;

    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    rc = ent_clear_liquid_area(sim, i, j);
    if (rc != TR_WG_OK)
        return rc;
    dx = sim->dx_strength1;
    dy = sim->dy_strength1;
    vector2d.x = (double)i;
    vector2d.y = (double)j - dy / 2.0;
    rc = tr_dungeon_conv_i32(vector2d.y, &sim->d_min_y);
    if (rc != TR_WG_OK)
        return rc;
    num2 = 1;
    if (i > max_x / 2)
        num2 = -1;
    /* WorldGen.cs 25404-25405: drunkWorldGen || getGoodWorldGen flips facing. */
    if (sim->identity.drunk || sim->identity.for_the_worthy)
        num2 = tr_dungeon_cs_mul(num2, -1);
    rc = tr_dungeon_next_range(&sim->gen_rand, 2, 5, 25407u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.6 - (double)draw, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 2, 5, 25408u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.6 + (double)draw, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 2, 5, 25409u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.6 - (double)draw, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 8, 16, 25410u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.6 + (double)draw, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t m;
        int32_t n;

        for (m = num3; m < num4; m = tr_dungeon_cs_add(m, 1)) {
            for (n = num5; n < num6; n = tr_dungeon_cs_add(n, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, m, n, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (w->wall_type[id] != (uint16_t)wall_type) {
                    w->wall_type[id] = 0;
                    if (m > tr_dungeon_cs_add(num3, 1)
                        && m < tr_dungeon_cs_sub(num4, 2)
                        && n > tr_dungeon_cs_add(num5, 1)
                        && n < tr_dungeon_cs_sub(num6, 2))
                        w->wall_type[id] = (uint16_t)wall_type;
                    place_brick(w, id, tile_type);
                }
            }
        }
    }
    num7 = num3;
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25438u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num8 = tr_dungeon_cs_add(tr_dungeon_cs_add(num3, 5), draw);
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25439u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num5, 3), draw);
    num10 = num5;
    rc = fill_brick_rect(sim, num7, num8, num9, num10, tile_type, wall_type, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25453u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num7 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num4, 5), draw);
    num8 = num4;
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25455u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num5, 3), draw);
    num10 = num5;
    rc = fill_brick_rect(sim, num7, num8, num9, num10, tile_type, wall_type, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25468u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num15 = tr_dungeon_cs_add(1, draw);
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25469u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num16 = tr_dungeon_cs_add(2, draw);
    num17 = 0;
    for (num18 = num3; num18 < num4; num18 = tr_dungeon_cs_add(num18, 1)) {
        int32_t num19;

        for (num19 = tr_dungeon_cs_sub(num5, num15); num19 < num5;
             num19 = tr_dungeon_cs_add(num19, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, num18, num19, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id].amount = 0;
            if (w->wall_type[id] != (uint16_t)wall_type) {
                place_brick(w, id, tile_type);
            }
        }
        num17++;
        if (num17 >= num16) {
            num18 = tr_dungeon_cs_add(num18, num16);
            num17 = 0;
        }
    }
    for (num20 = num3; num20 < num4; num20 = tr_dungeon_cs_add(num20, 1)) {
        int32_t num21;

        for (num21 = num6; (double)num21 < sim->main_world_surface;
             num21 = tr_dungeon_cs_add(num21, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, num20, num21, &id);
            if (rc != TR_WG_OK)
                return rc;
            w->liquid[id].amount = 0;
            if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                place_brick(w, id, tile_type);
            }
            if (num20 > num3 && num20 < tr_dungeon_cs_sub(num4, 1))
                w->wall_type[id] = (uint16_t)wall_type;
            tr_dungeon_clear_slope(w, id);
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.6, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.6, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.6, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.6, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t num22;
        int32_t num23;

        for (num22 = num3; num22 < num4; num22 = tr_dungeon_cs_add(num22, 1)) {
            for (num23 = num5; num23 < num6;
                 num23 = tr_dungeon_cs_add(num23, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num22, num23, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                w->wall_type[id] = (uint16_t)wall_type;
                tr_dungeon_clear_slope(w, id);
            }
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.6 - 1.0, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.6 + 1.0, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.6 - 1.0, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.6 + 1.0, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    /* WorldGen.cs 25543: drunk extends this wall fill 4 tiles left. */
    if (sim->identity.drunk)
        num3 = tr_dungeon_cs_sub(num3, 4);
    {
        int32_t num24;
        int32_t num25;

        for (num24 = num3; num24 < num4; num24 = tr_dungeon_cs_add(num24, 1)) {
            for (num25 = num5; num25 < num6;
                 num25 = tr_dungeon_cs_add(num25, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num24, num25, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                w->wall_type[id] = (uint16_t)wall_type;
                tr_dungeon_clear_slope(w, id);
            }
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.5, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.5, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t num26;
        int32_t num27;

        for (num26 = num3; num26 < num4; num26 = tr_dungeon_cs_add(num26, 1)) {
            for (num27 = num5; num27 < num6;
                 num27 = tr_dungeon_cs_add(num27, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num26, num27, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                tr_dungeon_set_active(w, id, 0);
                w->wall_type[id] = (uint16_t)wall_type;
            }
        }
    }
    {
        int32_t num28;
        int32_t num29;
        int32_t num30;

        rc = tr_dungeon_conv_i32(vector2d.x, &num28);
        if (rc != TR_WG_OK)
            return rc;
        num29 = num6;
        for (num30 = 0; num30 < 20; num30 = tr_dungeon_cs_add(num30, 1)) {
            size_t id;

            num28 = tr_dungeon_cs_sub((int32_t)tr_f64_to_i32(vector2d.x), num30);
            rc = tr_dungeon_tile_id(w, num28, num29, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)
                && tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                rc = tr_dungeon_append_platform(sim, num28, num29);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
            num28 = tr_dungeon_cs_add((int32_t)tr_f64_to_i32(vector2d.x), num30);
            rc = tr_dungeon_tile_id(w, num28, num29, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)
                && tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                rc = tr_dungeon_append_platform(sim, num28, num29);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
    }
    vector2d.x += dx * 0.6 * (double)num2;
    vector2d.y += dy * 0.5;
    dx = sim->dx_strength2;
    dy = sim->dy_strength2;
    vector2d.x += dx * 0.55 * (double)num2;
    vector2d.y -= dy * 0.5;
    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25604u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.6 - (double)draw, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25605u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.6 + (double)draw, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 1, 3, 25606u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.6 - (double)draw, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 6, 16, 25607u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.6 + (double)draw, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t num31;
        int32_t num32;

        for (num31 = num3; num31 < num4; num31 = tr_dungeon_cs_add(num31, 1)) {
            for (num32 = num5; num32 < num6;
                 num32 = tr_dungeon_cs_add(num32, 1)) {
                size_t id;
                int flag;

                rc = tr_dungeon_tile_id(w, num31, num32, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (w->wall_type[id] == (uint16_t)wall_type)
                    continue;
                flag = 1;
                if (num2 < 0) {
                    if ((double)num31 < vector2d.x - dx * 0.5)
                        flag = 0;
                } else if ((double)num31 > vector2d.x + dx * 0.5 - 1.0) {
                    flag = 0;
                }
                if (flag) {
                    w->wall_type[id] = 0;
                    place_brick(w, id, tile_type);
                }
            }
        }
    }
    {
        int32_t num33;
        int32_t num34;

        for (num33 = num3; num33 < num4; num33 = tr_dungeon_cs_add(num33, 1)) {
            for (num34 = num6; (double)num34 < sim->main_world_surface;
                 num34 = tr_dungeon_cs_add(num34, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num33, num34, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])) {
                    place_brick(w, id, tile_type);
                }
                w->wall_type[id] = (uint16_t)wall_type;
                tr_dungeon_clear_slope(w, id);
            }
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
    if (rc != TR_WG_OK)
        return rc;
    num7 = num3;
    if (num2 < 0)
        num7++;
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25663u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num8 = tr_dungeon_cs_add(tr_dungeon_cs_add(num7, 5), draw);
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25664u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num5, 3), draw);
    num10 = num5;
    rc = fill_brick_rect(sim, num7, num8, num9, num10, tile_type, wall_type, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25677u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num7 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num4, 5), draw);
    num8 = num4;
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 25679u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num5, 3), draw);
    num10 = num5;
    rc = fill_brick_rect(sim, num7, num8, num9, num10, tile_type, wall_type, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25692u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num15 = tr_dungeon_cs_add(1, draw);
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25693u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num16 = tr_dungeon_cs_add(2, draw);
    num17 = 0;
    if (num2 < 0)
        num4++;
    {
        int32_t num39;

        for (num39 = tr_dungeon_cs_add(num3, 1);
             num39 < tr_dungeon_cs_sub(num4, 1);
             num39 = tr_dungeon_cs_add(num39, 1)) {
            int32_t num40;

            for (num40 = tr_dungeon_cs_sub(num5, num15); num40 < num5;
                 num40 = tr_dungeon_cs_add(num40, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num39, num40, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                if (w->wall_type[id] != (uint16_t)wall_type) {
                    place_brick(w, id, tile_type);
                }
            }
            num17++;
            if (num17 >= num16) {
                num39 = tr_dungeon_cs_add(num39, num16);
                num17 = 0;
            }
        }
    }
    /* WorldGen.cs 25715: drunk skips this inner-wall wipe. */
    if (!sim->identity.drunk) {
        rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.6, &num3);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.6, &num4);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.6, &num5);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.6, &num6);
        if (rc != TR_WG_OK)
            return rc;
        if (num3 < 0)
            num3 = 0;
        if (num4 > max_x)
            num4 = max_x;
        if (num5 < 0)
            num5 = 0;
        if (num6 > max_y)
            num6 = max_y;
        {
            int32_t num41;
            int32_t num42;

            for (num41 = num3; num41 < num4; num41 = tr_dungeon_cs_add(num41, 1)) {
                for (num42 = num5; num42 < num6;
                     num42 = tr_dungeon_cs_add(num42, 1)) {
                    size_t id;

                    rc = tr_dungeon_tile_id(w, num41, num42, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->liquid[id].amount = 0;
                    w->wall_type[id] = 0;
                }
            }
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.5, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.5, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t num43;
        int32_t num44;

        for (num43 = num3; num43 < num4; num43 = tr_dungeon_cs_add(num43, 1)) {
            for (num44 = num5; num44 < num6;
                 num44 = tr_dungeon_cs_add(num44, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num43, num44, &id);
                if (rc != TR_WG_OK)
                    return rc;
                w->liquid[id].amount = 0;
                tr_dungeon_set_active(w, id, 0);
                w->wall_type[id] = 0;
            }
        }
    }
    rc = tr_dungeon_conv_i32(vector2d.x, &sim->main_dungeon_x);
    if (rc != TR_WG_OK)
        return rc;
    sim->main_dungeon_y = num6;
    /* WorldGen.cs 25766-25769: NPC.NewNPC Old Man before GrowDungeonTree so
     * Collision.EmptyTile in PlaceTile sees the hitbox. */
    {
        tr_worldgen_dungeon_furniture_workspace_t old_man_ws;

        memset(&old_man_ws, 0, sizeof(old_man_ws));
        old_man_ws.main_dungeon_x = sim->main_dungeon_x;
        old_man_ws.main_dungeon_y = sim->main_dungeon_y;
        rc = tr_worldgen_dungeon_place_old_man(sim, &old_man_ws);
        if (rc != TR_WG_OK)
            return rc;
    }
    /* WorldGen.cs 25770-25779: drunk grows a dungeon tree instead of the
     * side brick ramps. */
    if (sim->identity.drunk) {
        int32_t num46;
        int32_t look;

        rc = tr_dungeon_conv_i32(sim->main_world_surface, &num46);
        if (rc != TR_WG_OK)
            return rc;
        while (1) {
            int blocked = 0;

            for (look = 0; look <= 4; look = tr_dungeon_cs_add(look, 1)) {
                size_t id;
                int32_t y;

                y = tr_dungeon_cs_sub(num46, look);
                rc = tr_dungeon_tile_id(w, sim->dungeon_x, y, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id) || w->wall_type[id] > 0)
                    blocked = 1;
            }
            if (!blocked)
                break;
            num46 = tr_dungeon_cs_sub(num46, 1);
            if (num46 < 50)
                break;
        }
        if (num46 > 50) {
            tr_worldgen_living_tree_workspace_t tree_ws;

            rc = tr_worldgen_dungeon_tree(sim, &tree_ws, sim->dungeon_x, num46,
                                          0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    /* WorldGen.cs 25782: standard side ramps. */
    if (!sim->identity.drunk) {
        int32_t num47 = 100;

        if (num2 == 1) {
            int32_t num48 = 0;
            int32_t num49;

            for (num49 = num4; num49 < tr_dungeon_cs_add(num4, num47);
                 num49 = tr_dungeon_cs_add(num49, 1)) {
                int32_t num50;

                num48++;
                for (num50 = tr_dungeon_cs_add(num6, num48);
                     num50 < tr_dungeon_cs_add(num6, num47);
                     num50 = tr_dungeon_cs_add(num50, 1)) {
                    size_t id;
                    size_t id1;
                    size_t id2;
                    size_t id3;

                    rc = tr_dungeon_tile_id(w, num49, num50, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num49, tr_dungeon_cs_sub(num50, 1),
                                            &id1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num49, tr_dungeon_cs_sub(num50, 2),
                                            &id2);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num49, tr_dungeon_cs_sub(num50, 3),
                                            &id3);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->liquid[id].amount = 0;
                    w->liquid[id1].amount = 0;
                    w->liquid[id2].amount = 0;
                    w->liquid[id3].amount = 0;
                    if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])
                        && w->wall_type[id] != 3 && w->wall_type[id] != 83) {
                        place_brick(w, id, tile_type);
                    }
                }
            }
        } else {
            int32_t num51 = 0;
            int32_t num52;

            for (num52 = num3; num52 > tr_dungeon_cs_sub(num3, num47);
                 num52 = tr_dungeon_cs_sub(num52, 1)) {
                int32_t num53;

                num51++;
                for (num53 = tr_dungeon_cs_add(num6, num51);
                     num53 < tr_dungeon_cs_add(num6, num47);
                     num53 = tr_dungeon_cs_add(num53, 1)) {
                    size_t id;
                    size_t id1;
                    size_t id2;
                    size_t id3;

                    rc = tr_dungeon_tile_id(w, num52, num53, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num52, tr_dungeon_cs_sub(num53, 1),
                                            &id1);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num52, tr_dungeon_cs_sub(num53, 2),
                                            &id2);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = tr_dungeon_tile_id(w, num52, tr_dungeon_cs_sub(num53, 3),
                                            &id3);
                    if (rc != TR_WG_OK)
                        return rc;
                    w->liquid[id].amount = 0;
                    w->liquid[id1].amount = 0;
                    w->liquid[id2].amount = 0;
                    w->liquid[id3].amount = 0;
                    if (!tr_dungeon_wall_dungeon((int32_t)w->wall_type[id])
                        && w->wall_type[id] != 3 && w->wall_type[id] != 83) {
                        place_brick(w, id, tile_type);
                    }
                }
            }
        }
    }
    rc = tr_dungeon_next_max(&sim->gen_rand, 2, 25820u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num15 = tr_dungeon_cs_add(1, draw);
    rc = tr_dungeon_next_max(&sim->gen_rand, 4, 25821u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num16 = tr_dungeon_cs_add(2, draw);
    num17 = 0;
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 25825-25838. */
    if (sim->identity.drunk) {
        if (num2 == 1) {
            num4 = tr_dungeon_cs_sub(num4, 1);
            num3 = tr_dungeon_cs_sub(num3, 1);
        } else {
            num3 = tr_dungeon_cs_add(num3, 1);
            num4 = tr_dungeon_cs_add(num4, 1);
        }
    } else {
        num3 = tr_dungeon_cs_add(num3, 2);
        num4 = tr_dungeon_cs_sub(num4, 2);
    }
    {
        int32_t num54;

        for (num54 = num3; num54 < num4; num54 = tr_dungeon_cs_add(num54, 1)) {
            int32_t num55;

            for (num55 = num5; num55 < tr_dungeon_cs_add(num6, 1);
                 num55 = tr_dungeon_cs_add(num55, 1)) {
                rc = tr_worldgen_place_wall(sim, num54, num55, wall_type, true);
                if (rc != TR_WG_OK)
                    return rc;
            }
            /* WorldGen.cs 25845: drunk does not skip columns. */
            if (!sim->identity.drunk) {
                num17++;
                if (num17 >= num16) {
                    num54 = tr_dungeon_cs_add(num54,
                                              tr_dungeon_cs_mul(num16, 2));
                    num17 = 0;
                }
            }
        }
    }
    /* WorldGen.cs 25854-25868: drunk extra brick plug. */
    if (sim->identity.drunk) {
        int32_t num56;
        int32_t num57;

        rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
        if (rc != TR_WG_OK)
            return rc;
        if (num2 == 1)
            num3 = tr_dungeon_cs_sub(num4, 3);
        else
            num4 = tr_dungeon_cs_add(num3, 3);
        for (num56 = num3; num56 < num4; num56 = tr_dungeon_cs_add(num56, 1)) {
            for (num57 = num5; num57 < tr_dungeon_cs_add(num6, 1);
                 num57 = tr_dungeon_cs_add(num57, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num56, num57, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_set_active(w, id, 1);
                w->tile_type[id] = tile_type;
                tr_dungeon_clear_slope(w, id);
            }
        }
    }
    vector2d.x -= dx * 0.6 * (double)num2;
    vector2d.y += dy * 0.5;
    dx = 15.0;
    dy = 3.0;
    vector2d.y -= dy * 0.5;
    rc = tr_dungeon_conv_i32(vector2d.x - dx * 0.5, &num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.x + dx * 0.5, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y - dy * 0.5, &num5);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_conv_i32(vector2d.y + dy * 0.5, &num6);
    if (rc != TR_WG_OK)
        return rc;
    if (num3 < 0)
        num3 = 0;
    if (num4 > max_x)
        num4 = max_x;
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_y)
        num6 = max_y;
    {
        int32_t num58;
        int32_t num59;

        for (num58 = num3; num58 < num4; num58 = tr_dungeon_cs_add(num58, 1)) {
            for (num59 = num5; num59 < num6;
                 num59 = tr_dungeon_cs_add(num59, 1)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num58, num59, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_set_active(w, id, 0);
            }
        }
    }
    if (num2 < 0)
        vector2d.x -= 1.0;
    {
        int32_t door_x;
        int32_t door_y;

        rc = tr_dungeon_conv_i32(vector2d.x, &door_x);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_conv_i32(vector2d.y + 1.0, &door_y);
        if (rc != TR_WG_OK)
            return rc;
        rc = dungeon_place_tile_door(sim, door_x, door_y, 13);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int make_dungeon_spikes(tr_worldgen_sim_t *sim, int32_t wall_type,
                               int32_t num16)
{
    tr_world_t *w = sim->world;
    int32_t num13;
    int32_t num14;
    int32_t num15;
    int32_t surf;
    int32_t draw;
    int rc;

    rc = tr_dungeon_conv_i32(sim->main_world_surface, &surf);
    if (rc != TR_WG_OK)
        return rc;
    num13 = 0;
    num14 = 1000;
    num15 = 0;
    while (num15 < num16) {
        int32_t num17;
        int32_t num18;
        int32_t num19;
        int32_t num20;
        size_t id;

        num13++;
        rc = tr_dungeon_next_range(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                   22535u, &num17);
        if (rc != TR_WG_OK)
            return rc;
        /* WorldGen.cs 22537-22538: always draw surface+25, drunk overwrites
         * with a second Next(dungeonY+25, dMaxY). */
        rc = tr_dungeon_next_range(&sim->gen_rand, tr_dungeon_cs_add(surf, 25),
                                   sim->d_max_y, 22536u, &num18);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->identity.drunk)
            rc = tr_dungeon_next_range(&sim->gen_rand,
                                       tr_dungeon_cs_add(sim->dungeon_y, 25),
                                       sim->d_max_y, 22537u, &num18);
        if (rc != TR_WG_OK)
            return rc;
        num19 = num17;
        rc = tr_dungeon_tile_id(w, num17, num18, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] == (uint16_t)wall_type && !tr_dungeon_active(w, id)) {
            num20 = 1;
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 22543u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                num20 = -1;
            for (;;) {
                rc = tr_dungeon_tile_id(w, num17, num18, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num18 = tr_dungeon_cs_add(num18, num20);
            }
            {
                size_t left;
                size_t right;
                size_t lu;
                size_t ru;

                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num17, 1), num18,
                                        &left);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num17, 1), num18,
                                        &right);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num17, 1),
                                        tr_dungeon_cs_sub(num18, num20), &lu);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num17, 1),
                                        tr_dungeon_cs_sub(num18, num20), &ru);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, left) && tr_dungeon_active(w, right)
                    && w->tile_type[left] != sim->cracked_type
                    && !tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ru)) {
                    int32_t num21;

                    num15++;
                    rc = tr_dungeon_next_range(&sim->gen_rand, 5, 13, 22551u,
                                               &num21);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (;;) {
                        size_t cur;
                        size_t down;
                        size_t up;

                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num17, 1),
                                                num18, &left);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17, num18, &cur);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17,
                                                tr_dungeon_cs_add(num18, num20),
                                                &down);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17,
                                                tr_dungeon_cs_sub(num18, num20),
                                                &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(tr_dungeon_active(w, left)
                              && w->tile_type[left] != sim->cracked_type
                              && tr_dungeon_active(w, down)
                              && tr_dungeon_active(w, cur)
                              && !tr_dungeon_active(w, up) && num21 > 0))
                            break;
                        w->tile_type[cur] = (uint16_t)TR_DUNGEON_SPIKE;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num17, 1),
                                                tr_dungeon_cs_sub(num18, num20),
                                                &lu);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num17, 1),
                                                tr_dungeon_cs_sub(num18, num20),
                                                &ru);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ru)) {
                            size_t a;
                            size_t b;

                            rc = tr_dungeon_tile_id(
                                w, num17, tr_dungeon_cs_sub(num18, num20), &a);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tr_dungeon_tile_id(
                                w, num17,
                                tr_dungeon_cs_sub(num18,
                                                  tr_dungeon_cs_mul(num20, 2)),
                                &b);
                            if (rc != TR_WG_OK)
                                return rc;
                            tr_dungeon_clear_slope(w, a);
                            w->tile_type[a] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, a, 1);
                            tr_dungeon_clear_slope(w, b);
                            w->tile_type[b] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, b, 1);
                        }
                        num17--;
                        num21--;
                    }
                    rc = tr_dungeon_next_range(&sim->gen_rand, 5, 13, 22567u,
                                               &num21);
                    if (rc != TR_WG_OK)
                        return rc;
                    num17 = tr_dungeon_cs_add(num19, 1);
                    for (;;) {
                        size_t cur;
                        size_t down;
                        size_t up;
                        size_t rgt;

                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num17, 1),
                                                num18, &rgt);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17, num18, &cur);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17,
                                                tr_dungeon_cs_add(num18, num20),
                                                &down);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num17,
                                                tr_dungeon_cs_sub(num18, num20),
                                                &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(tr_dungeon_active(w, rgt)
                              && w->tile_type[rgt] != sim->cracked_type
                              && tr_dungeon_active(w, down)
                              && tr_dungeon_active(w, cur)
                              && !tr_dungeon_active(w, up) && num21 > 0))
                            break;
                        w->tile_type[cur] = (uint16_t)TR_DUNGEON_SPIKE;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num17, 1),
                                                tr_dungeon_cs_sub(num18, num20),
                                                &lu);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num17, 1),
                                                tr_dungeon_cs_sub(num18, num20),
                                                &ru);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ru)) {
                            size_t a;
                            size_t b;

                            rc = tr_dungeon_tile_id(
                                w, num17, tr_dungeon_cs_sub(num18, num20), &a);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tr_dungeon_tile_id(
                                w, num17,
                                tr_dungeon_cs_sub(num18,
                                                  tr_dungeon_cs_mul(num20, 2)),
                                &b);
                            if (rc != TR_WG_OK)
                                return rc;
                            tr_dungeon_clear_slope(w, a);
                            w->tile_type[a] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, a, 1);
                            tr_dungeon_clear_slope(w, b);
                            w->tile_type[b] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, b, 1);
                        }
                        num17++;
                        num21--;
                    }
                }
            }
        }
        if (num13 > num14) {
            num13 = 0;
            num15++;
        }
    }
    num13 = 0;
    num14 = 1000;
    num15 = 0;
    while (num15 < num16) {
        int32_t num22;
        int32_t num23;
        int32_t num24;
        int32_t num25;
        size_t id;

        num13++;
        rc = tr_dungeon_next_range(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                   22598u, &num22);
        if (rc != TR_WG_OK)
            return rc;
        rc = tr_dungeon_next_range(&sim->gen_rand, tr_dungeon_cs_add(surf, 25),
                                   sim->d_max_y, 22599u, &num23);
        if (rc != TR_WG_OK)
            return rc;
        num24 = num23;
        rc = tr_dungeon_tile_id(w, num22, num23, &id);
        if (rc != TR_WG_OK)
            return rc;
        if (w->wall_type[id] == (uint16_t)wall_type && !tr_dungeon_active(w, id)) {
            num25 = 1;
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 22603u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0)
                num25 = -1;
            for (;;) {
                if (num22 <= 5
                    || num22 >= tr_dungeon_cs_sub(sim->identity.max_tiles_x, 5))
                    break;
                rc = tr_dungeon_tile_id(w, num22, num23, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num22 = tr_dungeon_cs_add(num22, num25);
            }
            {
                size_t up;
                size_t dn;
                size_t lu;
                size_t ld;

                rc = tr_dungeon_tile_id(w, num22, tr_dungeon_cs_sub(num23, 1),
                                        &up);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, num22, tr_dungeon_cs_add(num23, 1),
                                        &dn);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                        tr_dungeon_cs_sub(num23, 1), &lu);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                        tr_dungeon_cs_add(num23, 1), &ld);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, up) && tr_dungeon_active(w, dn)
                    && w->tile_type[up] != sim->cracked_type
                    && !tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ld)) {
                    int32_t num26;

                    num15++;
                    rc = tr_dungeon_next_range(&sim->gen_rand, 5, 13, 22611u,
                                               &num26);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (;;) {
                        size_t cur;
                        size_t side;
                        size_t open;

                        rc = tr_dungeon_tile_id(w, num22,
                                                tr_dungeon_cs_sub(num23, 1),
                                                &up);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num22, num23, &cur);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num22, num25),
                                                num23, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                num23, &open);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(tr_dungeon_active(w, up)
                              && w->tile_type[up] != sim->cracked_type
                              && tr_dungeon_active(w, side)
                              && tr_dungeon_active(w, cur)
                              && !tr_dungeon_active(w, open) && num26 > 0))
                            break;
                        w->tile_type[cur] = (uint16_t)TR_DUNGEON_SPIKE;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                tr_dungeon_cs_sub(num23, 1),
                                                &lu);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                tr_dungeon_cs_add(num23, 1),
                                                &ld);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ld)) {
                            size_t a;
                            size_t b;

                            rc = tr_dungeon_tile_id(
                                w, tr_dungeon_cs_sub(num22, num25), num23, &a);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tr_dungeon_tile_id(
                                w,
                                tr_dungeon_cs_sub(num22,
                                                  tr_dungeon_cs_mul(num25, 2)),
                                num23, &b);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[a] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, a, 1);
                            tr_dungeon_clear_slope(w, a);
                            w->tile_type[b] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, b, 1);
                            tr_dungeon_clear_slope(w, b);
                        }
                        num23--;
                        num26--;
                    }
                    rc = tr_dungeon_next_range(&sim->gen_rand, 5, 13, 22627u,
                                               &num26);
                    if (rc != TR_WG_OK)
                        return rc;
                    num23 = tr_dungeon_cs_add(num24, 1);
                    for (;;) {
                        size_t cur;
                        size_t side;
                        size_t open;
                        size_t below;

                        rc = tr_dungeon_tile_id(w, num22,
                                                tr_dungeon_cs_add(num23, 1),
                                                &below);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, num22, num23, &cur);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num22, num25),
                                                num23, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                num23, &open);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!(tr_dungeon_active(w, below)
                              && w->tile_type[below] != sim->cracked_type
                              && tr_dungeon_active(w, side)
                              && tr_dungeon_active(w, cur)
                              && !tr_dungeon_active(w, open) && num26 > 0))
                            break;
                        w->tile_type[cur] = (uint16_t)TR_DUNGEON_SPIKE;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                tr_dungeon_cs_sub(num23, 1),
                                                &lu);
                        if (rc != TR_WG_OK)
                            return rc;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num22, num25),
                                                tr_dungeon_cs_add(num23, 1),
                                                &ld);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (!tr_dungeon_active(w, lu) && !tr_dungeon_active(w, ld)) {
                            size_t a;
                            size_t b;

                            rc = tr_dungeon_tile_id(
                                w, tr_dungeon_cs_sub(num22, num25), num23, &a);
                            if (rc != TR_WG_OK)
                                return rc;
                            rc = tr_dungeon_tile_id(
                                w,
                                tr_dungeon_cs_sub(num22,
                                                  tr_dungeon_cs_mul(num25, 2)),
                                num23, &b);
                            if (rc != TR_WG_OK)
                                return rc;
                            w->tile_type[a] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, a, 1);
                            tr_dungeon_clear_slope(w, a);
                            w->tile_type[b] = (uint16_t)TR_DUNGEON_SPIKE;
                            tr_dungeon_set_active(w, b, 1);
                            tr_dungeon_clear_slope(w, b);
                        }
                        num23++;
                        num26--;
                    }
                }
            }
        }
        if (num13 > num14) {
            num13 = 0;
            num15++;
        }
    }
    return TR_WG_OK;
}

static int record_room_exits(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t k;
    int rc;

    for (k = 0; k < sim->num_d_rooms; k = tr_dungeon_cs_add(k, 1)) {
        int32_t l;
        int32_t m;
        int32_t n;
        int32_t num12;

        for (l = sim->d_room_l[k]; l <= sim->d_room_r[k];
             l = tr_dungeon_cs_add(l, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, l, tr_dungeon_cs_sub(sim->d_room_t[k], 1),
                                    &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)) {
                rc = tr_dungeon_append_platform(
                    sim, l, tr_dungeon_cs_sub(sim->d_room_t[k], 1));
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
        for (m = sim->d_room_l[k]; m <= sim->d_room_r[k];
             m = tr_dungeon_cs_add(m, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, m, tr_dungeon_cs_add(sim->d_room_b[k], 1),
                                    &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)) {
                rc = tr_dungeon_append_platform(
                    sim, m, tr_dungeon_cs_add(sim->d_room_b[k], 1));
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
        for (n = sim->d_room_t[k]; n <= sim->d_room_b[k];
             n = tr_dungeon_cs_add(n, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(sim->d_room_l[k], 1), n,
                                    &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)) {
                rc = tr_dungeon_append_door(
                    sim, tr_dungeon_cs_sub(sim->d_room_l[k], 1), n, -1);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
        for (num12 = sim->d_room_t[k]; num12 <= sim->d_room_b[k];
             num12 = tr_dungeon_cs_add(num12, 1)) {
            size_t id;

            rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(sim->d_room_r[k], 1),
                                    num12, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_active(w, id)) {
                rc = tr_dungeon_append_door(
                    sim, tr_dungeon_cs_add(sim->d_room_r[k], 1), num12, 1);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
    }
    return TR_WG_OK;
}

static int dungeon_clear_everything(tr_world_t *w, size_t id)
{
    tr_tile_clear(w, id);
    return TR_WG_OK;
}

static int make_dungeon_doors(tr_worldgen_sim_t *sim, uint16_t tile_type,
                              int32_t wall_type)
{
    tr_world_t *w = sim->world;
    int32_t num27;
    int rc;

    for (num27 = 0; num27 < sim->num_d_doors; num27 = tr_dungeon_cs_add(num27, 1)) {
        int32_t num28 = tr_dungeon_cs_sub(sim->d_door_x[num27], 10);
        int32_t num29 = tr_dungeon_cs_add(sim->d_door_x[num27], 10);
        int32_t num30 = 100;
        int32_t num31 = 0;
        int32_t num32 = 0;
        int32_t num33 = 0;
        int32_t num34;
        int32_t num44;
        int32_t num45;
        int32_t num46;
        int32_t style;
        int32_t draw;

        for (num34 = num28; num34 < num29; num34 = tr_dungeon_cs_add(num34, 1)) {
            int flag = 1;
            int32_t num35 = sim->d_door_y[num27];
            size_t id;

            while (num35 > 10) {
                rc = tr_dungeon_tile_id(w, num34, num35, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num35--;
            }
            rc = tr_dungeon_tile_id(w, num34, num35, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_tile_dungeon((int32_t)w->tile_type[id]))
                flag = 0;
            num32 = num35;
            num35 = sim->d_door_y[num27];
            for (;;) {
                rc = tr_dungeon_tile_id(w, num34, num35, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num35++;
            }
            rc = tr_dungeon_tile_id(w, num34, num35, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tr_dungeon_tile_dungeon((int32_t)w->tile_type[id]))
                flag = 0;
            num33 = num35;
            if (tr_dungeon_cs_sub(num33, num32) < 3)
                continue;
            {
                int32_t num36 = tr_dungeon_cs_sub(num34, 20);
                int32_t num37 = tr_dungeon_cs_add(num34, 20);
                int32_t num38 = tr_dungeon_cs_sub(num33, 10);
                int32_t num39 = tr_dungeon_cs_add(num33, 10);
                int32_t num40;
                int32_t num41;

                for (num40 = num36; num40 < num37;
                     num40 = tr_dungeon_cs_add(num40, 1)) {
                    for (num41 = num38; num41 < num39;
                         num41 = tr_dungeon_cs_add(num41, 1)) {
                        rc = tr_dungeon_tile_id(w, num40, num41, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (tr_dungeon_active(w, id)
                            && w->tile_type[id] == (uint16_t)TR_DUNGEON_DOOR) {
                            flag = 0;
                            break;
                        }
                    }
                }
            }
            if (flag) {
                int32_t num42;
                int32_t num43;

                for (num42 = tr_dungeon_cs_sub(num33, 3); num42 < num33;
                     num42 = tr_dungeon_cs_add(num42, 1)) {
                    for (num43 = tr_dungeon_cs_sub(num34, 3);
                         num43 <= tr_dungeon_cs_add(num34, 3);
                         num43 = tr_dungeon_cs_add(num43, 1)) {
                        rc = tr_dungeon_tile_id(w, num43, num42, &id);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (tr_dungeon_active(w, id)) {
                            flag = 0;
                            break;
                        }
                    }
                }
            }
            if (flag && tr_dungeon_cs_sub(num33, num32) < 20) {
                int flag2 = 0;

                if (sim->d_door_pos[num27] == 0
                    && tr_dungeon_cs_sub(num33, num32) < num30)
                    flag2 = 1;
                if (sim->d_door_pos[num27] == -1 && num34 > num31)
                    flag2 = 1;
                if (sim->d_door_pos[num27] == 1
                    && (num34 < num31 || num31 == 0))
                    flag2 = 1;
                if (flag2) {
                    num31 = num34;
                    num30 = tr_dungeon_cs_sub(num33, num32);
                }
            }
        }
        if (num30 >= 20)
            continue;
        num44 = num31;
        num45 = sim->d_door_y[num27];
        num46 = num45;
        for (;;) {
            size_t id;

            rc = tr_dungeon_tile_id(w, num44, num45, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_dungeon_active(w, id))
                break;
            tr_dungeon_set_active(w, id, 0);
            num45++;
        }
        while (1) {
            size_t id;

            rc = tr_dungeon_tile_id(w, num44, num46, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (tr_dungeon_active(w, id))
                break;
            num46--;
        }
        num45--;
        num46++;
        {
            int32_t num47;

            for (num47 = num46; num47 < tr_dungeon_cs_sub(num45, 2);
                 num47 = tr_dungeon_cs_add(num47, 1)) {
                size_t id;
                size_t side;

                rc = tr_dungeon_tile_id(w, num44, num47, &id);
                if (rc != TR_WG_OK)
                    return rc;
                tr_dungeon_clear_slope(w, id);
                tr_dungeon_set_active(w, id, 1);
                w->tile_type[id] = tile_type;
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 1), num47,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 2), num47,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 1), num47,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 2), num47,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
            }
        }
        style = 13;
        rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22769u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0) {
            switch (wall_type) {
            case TR_DUNGEON_WALL_BLUE:
                style = 16;
                break;
            case TR_DUNGEON_WALL_GREEN:
                style = 17;
                break;
            case TR_DUNGEON_WALL_PINK:
                style = 18;
                break;
            default:
                break;
            }
        }
        rc = dungeon_place_tile_door(sim, num44, num45, style);
        if (rc != TR_WG_OK)
            return rc;
        num44--;
        {
            int32_t num48 = tr_dungeon_cs_sub(num45, 3);

            while (1) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num44, num48, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num48--;
            }
            if (tr_dungeon_cs_sub(num45, num48)
                    < tr_dungeon_cs_add(tr_dungeon_cs_sub(num45, num46), 5)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num44, num48, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_tile_dungeon((int32_t)w->tile_type[id])) {
                    int32_t num49;

                    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22791u, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (num49 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num45, 4),
                                                    draw);
                         num49 > num48; num49--) {
                        size_t cell;
                        size_t side;

                        rc = tr_dungeon_tile_id(w, num44, num49, &cell);
                        if (rc != TR_WG_OK)
                            return rc;
                        tr_dungeon_clear_slope(w, cell);
                        tr_dungeon_set_active(w, cell, 1);
                        w->tile_type[cell] = tile_type;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 1),
                                                num49, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[side] == tile_type) {
                            tr_dungeon_set_active(w, side, 0);
                            dungeon_clear_everything(w, side);
                            w->wall_type[side] = (uint16_t)wall_type;
                        }
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 2),
                                                num49, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[side] == tile_type) {
                            tr_dungeon_set_active(w, side, 0);
                            dungeon_clear_everything(w, side);
                            w->wall_type[side] = (uint16_t)wall_type;
                        }
                    }
                }
            }
        }
        num44 = tr_dungeon_cs_add(num44, 2);
        {
            int32_t num48 = tr_dungeon_cs_sub(num45, 3);

            while (1) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num44, num48, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_active(w, id))
                    break;
                num48--;
            }
            if (tr_dungeon_cs_sub(num45, num48)
                    < tr_dungeon_cs_add(tr_dungeon_cs_sub(num45, num46), 5)) {
                size_t id;

                rc = tr_dungeon_tile_id(w, num44, num48, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (tr_dungeon_tile_dungeon((int32_t)w->tile_type[id])) {
                    int32_t num50;

                    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22816u, &draw);
                    if (rc != TR_WG_OK)
                        return rc;
                    for (num50 = tr_dungeon_cs_sub(tr_dungeon_cs_sub(num45, 4),
                                                    draw);
                         num50 > num48; num50--) {
                        size_t cell;
                        size_t side;

                        rc = tr_dungeon_tile_id(w, num44, num50, &cell);
                        if (rc != TR_WG_OK)
                            return rc;
                        tr_dungeon_set_active(w, cell, 1);
                        tr_dungeon_clear_slope(w, cell);
                        w->tile_type[cell] = tile_type;
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 1),
                                                num50, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[side] == tile_type) {
                            tr_dungeon_set_active(w, side, 0);
                            dungeon_clear_everything(w, side);
                            w->wall_type[side] = (uint16_t)wall_type;
                        }
                        rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 2),
                                                num50, &side);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (w->tile_type[side] == tile_type) {
                            tr_dungeon_set_active(w, side, 0);
                            dungeon_clear_everything(w, side);
                            w->wall_type[side] = (uint16_t)wall_type;
                        }
                    }
                }
            }
        }
        num45++;
        num44--;
        {
            int32_t num51;

            for (num51 = tr_dungeon_cs_sub(num45, 8); num51 < num45;
                 num51 = tr_dungeon_cs_add(num51, 1)) {
                size_t side;

                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 2), num51,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 3), num51,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 2), num51,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
                rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 3), num51,
                                        &side);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[side] == tile_type) {
                    tr_dungeon_set_active(w, side, 0);
                    dungeon_clear_everything(w, side);
                    w->wall_type[side] = (uint16_t)wall_type;
                }
            }
        }
        {
            size_t id;

            rc = tr_dungeon_tile_id(w, tr_dungeon_cs_sub(num44, 1), num45, &id);
            if (rc != TR_WG_OK)
                return rc;
            place_brick(w, id, tile_type);
            rc = tr_dungeon_tile_id(w, tr_dungeon_cs_add(num44, 1), num45, &id);
            if (rc != TR_WG_OK)
                return rc;
            place_brick(w, id, tile_type);
        }
    }
    return TR_WG_OK;
}

static int make_dungeon_wall_paint(tr_worldgen_sim_t *sim,
                                   tr_worldgen_dungeon_workspace_t *ws,
                                   int32_t wall_type)
{
    int32_t array[3];
    int32_t num52;
    int32_t num53;
    int32_t surf;
    int rc;

    switch (wall_type) {
    case TR_DUNGEON_WALL_BLUE:
        array[0] = 7;
        array[1] = 94;
        array[2] = 95;
        break;
    case TR_DUNGEON_WALL_PINK:
        array[0] = 9;
        array[1] = 96;
        array[2] = 97;
        break;
    default:
        array[0] = 8;
        array[1] = 98;
        array[2] = 99;
        break;
    }
    rc = tr_dungeon_conv_i32(sim->main_world_surface, &surf);
    if (rc != TR_WG_OK)
        return rc;
    for (num52 = 0; num52 < 5; num52 = tr_dungeon_cs_add(num52, 1)) {
        for (num53 = 0; num53 < 3; num53 = tr_dungeon_cs_add(num53, 1)) {
            int32_t num54;
            int32_t num55;
            int32_t num56;
            int32_t num57;
            int32_t num58;

            rc = tr_dungeon_next_range(&sim->gen_rand, 40, 240, 22891u, &num54);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_dungeon_next_range(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                       22892u, &num55);
            if (rc != TR_WG_OK)
                return rc;
            rc = tr_dungeon_next_range(&sim->gen_rand, sim->d_min_y, sim->d_max_y,
                                       22893u, &num56);
            if (rc != TR_WG_OK)
                return rc;
            for (num57 = tr_dungeon_cs_sub(num55, num54);
                 num57 < tr_dungeon_cs_add(num55, num54);
                 num57 = tr_dungeon_cs_add(num57, 1)) {
                for (num58 = tr_dungeon_cs_sub(num56, num54);
                     num58 < tr_dungeon_cs_add(num56, num54);
                     num58 = tr_dungeon_cs_add(num58, 1)) {
                    size_t id;
                    double num59;
                    double num60;

                    if ((double)num58 <= sim->main_world_surface)
                        continue;
                    num59 = fabs((double)tr_dungeon_cs_sub(num55, num57));
                    num60 = fabs((double)tr_dungeon_cs_sub(num56, num58));
                    if (sqrt(num59 * num59 + num60 * num60)
                        >= (double)num54 * 0.4)
                        continue;
                    if (!tr_worldgen_tile_in_array(sim->world, num57, num58))
                        continue;
                    id = tr_tile_id(sim->world, num57, num58);
                    if (!tr_dungeon_wall_dungeon((int32_t)sim->world->wall_type[id]))
                        continue;
                    rc = dungeon_wall_dungeon(sim, ws, num57, num58,
                                               array[num53]);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.MakeDungeon:22348. Geometry through wall paint. */
int tr_worldgen_make_dungeon(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             tr_worldgen_dungeon_workspace_t *workspace)
{
    int32_t num;
    int32_t draw;
    uint16_t num2;
    int32_t num3;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t i;
    int32_t num9;
    int32_t num10;
    int32_t num16;
    double num4;
    double num5;
    int rc;

    rc = tr_dungeon_require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_require_standard(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_len <= TR_DUNGEON_CRACKED_PINK)
        return TR_WG_ERR_INVAL;
    sim->d_enterance_x = 0;
    sim->num_d_rooms = 0;
    sim->num_d_doors = 0;
    sim->num_dungeon_platforms = 0;
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22354u, &num);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22355u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    switch (num) {
    case 0:
        num2 = (uint16_t)TR_DUNGEON_TILE_BLUE;
        num3 = TR_DUNGEON_WALL_BLUE;
        sim->cracked_type = (uint16_t)TR_DUNGEON_CRACKED_BLUE;
        break;
    case 1:
        num2 = (uint16_t)TR_DUNGEON_TILE_GREEN;
        num3 = TR_DUNGEON_WALL_GREEN;
        sim->cracked_type = (uint16_t)TR_DUNGEON_CRACKED_GREEN;
        break;
    default:
        num2 = (uint16_t)TR_DUNGEON_TILE_PINK;
        num3 = TR_DUNGEON_WALL_PINK;
        sim->cracked_type = (uint16_t)TR_DUNGEON_CRACKED_PINK;
        break;
    }
    sim->tile_solid[sim->cracked_type] = 0;
    sim->dungeon_lake = true;
    sim->num_d_doors = 0;
    sim->num_dungeon_platforms = 0;
    sim->num_d_rooms = 0;
    sim->dungeon_x = x;
    sim->dungeon_y = y;
    sim->d_min_x = x;
    sim->d_max_x = x;
    sim->d_min_y = y;
    sim->d_max_y = y;
    rc = tr_dungeon_next_range(&sim->gen_rand, 25, 30, 22390u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->dx_strength1 = (double)draw;
    rc = tr_dungeon_next_range(&sim->gen_rand, 20, 25, 22391u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->dy_strength1 = (double)draw;
    rc = tr_dungeon_next_range(&sim->gen_rand, 35, 50, 22392u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->dx_strength2 = (double)draw;
    rc = tr_dungeon_next_range(&sim->gen_rand, 10, 15, 22393u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    sim->dy_strength2 = (double)draw;
    num4 = (double)(sim->identity.max_tiles_x / 60);
    rc = tr_dungeon_conv_i32(num4 / 3.0, &draw);
    if (rc != TR_WG_OK)
        return rc;
    rc = tr_dungeon_next_range(&sim->gen_rand, 0, draw, 22395u, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num4 += (double)draw;
    num5 = num4;
    num6 = 5;
    rc = tr_worldgen_dungeon_room(sim, sim->dungeon_x, sim->dungeon_y, num2,
                                  num3);
    if (rc != TR_WG_OK)
        return rc;
    while (num4 > 0.0) {
        if (sim->dungeon_x < sim->d_min_x)
            sim->d_min_x = sim->dungeon_x;
        if (sim->dungeon_x > sim->d_max_x)
            sim->d_max_x = sim->dungeon_x;
        if (sim->dungeon_y > sim->d_max_y)
            sim->d_max_y = sim->dungeon_y;
        num4 -= 1.0;
        if (num6 > 0)
            num6--;
        rc = tr_dungeon_next_max(&sim->gen_rand, 3, 22414u, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if ((num6 == 0) & (draw == 0)) {
            int32_t dungeon_x;
            int32_t dungeon_y;

            num6 = 5;
            rc = tr_dungeon_next_max(&sim->gen_rand, 2, 22416u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                dungeon_x = sim->dungeon_x;
                dungeon_y = sim->dungeon_y;
                rc = tr_worldgen_dungeon_halls(sim, sim->dungeon_x,
                                               sim->dungeon_y, num2, num3, 0);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_dungeon_next_max(&sim->gen_rand, 2, 22420u, &draw);
                if (rc != TR_WG_OK)
                    return rc;
                if (draw == 0) {
                    rc = tr_worldgen_dungeon_halls(sim, sim->dungeon_x,
                                                   sim->dungeon_y, num2, num3,
                                                   0);
                    if (rc != TR_WG_OK)
                        return rc;
                }
                rc = tr_worldgen_dungeon_room(sim, sim->dungeon_x, sim->dungeon_y,
                                              num2, num3);
                if (rc != TR_WG_OK)
                    return rc;
                sim->dungeon_x = dungeon_x;
                sim->dungeon_y = dungeon_y;
            } else {
                rc = tr_worldgen_dungeon_room(sim, sim->dungeon_x, sim->dungeon_y,
                                              num2, num3);
                if (rc != TR_WG_OK)
                    return rc;
            }
        } else {
            rc = tr_worldgen_dungeon_halls(sim, sim->dungeon_x, sim->dungeon_y,
                                           num2, num3, 0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    rc = tr_worldgen_dungeon_room(sim, sim->dungeon_x, sim->dungeon_y, num2,
                                  num3);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->num_d_rooms <= 0)
        return TR_WG_ERR_RANGE;
    num7 = sim->d_room_x[0];
    num8 = sim->d_room_y[0];
    for (i = 0; i < sim->num_d_rooms; i = tr_dungeon_cs_add(i, 1)) {
        if (sim->d_room_y[i] < num8) {
            num7 = sim->d_room_x[i];
            num8 = sim->d_room_y[i];
        }
    }
    sim->dungeon_x = num7;
    sim->dungeon_y = num8;
    sim->d_enterance_x = num7;
    sim->d_surface = false;
    num6 = 5;
    /* WorldGen.cs 22451: drunk starts already on the surface, so the
     * DungeonStairs climb never runs. */
    if (sim->identity.drunk)
        sim->d_surface = true;
    while (!sim->d_surface) {
        if (num6 > 0)
            num6--;
        if (num6 == 0) {
            rc = tr_dungeon_next_max(&sim->gen_rand, 5, 22458u, &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0
                && (double)sim->dungeon_y > sim->main_world_surface + 100.0) {
                int32_t dungeon_x2;
                int32_t dungeon_y2;

                num6 = 10;
                dungeon_x2 = sim->dungeon_x;
                dungeon_y2 = sim->dungeon_y;
                rc = tr_worldgen_dungeon_halls(sim, sim->dungeon_x,
                                               sim->dungeon_y, num2, num3, 1);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tr_worldgen_dungeon_room(sim, sim->dungeon_x, sim->dungeon_y,
                                              num2, num3);
                if (rc != TR_WG_OK)
                    return rc;
                sim->dungeon_x = dungeon_x2;
                sim->dungeon_y = dungeon_y2;
            }
        }
        rc = tr_worldgen_dungeon_stairs(sim, sim->dungeon_x, sim->dungeon_y, num2,
                                        num3);
        if (rc != TR_WG_OK)
            return rc;
    }
    rc = tr_worldgen_dungeon_ent(sim, sim->dungeon_x, sim->dungeon_y, num2, num3);
    if (rc != TR_WG_OK)
        return rc;
    num9 = tr_dungeon_cs_mul(sim->identity.max_tiles_x, 2);
    for (num10 = 0; num10 < num9; num10++) {
        int32_t i2;
        int32_t num11;
        int32_t jpit;
        int placed;

        rc = tr_dungeon_next_range(&sim->gen_rand, sim->d_min_x, sim->d_max_x,
                                   22476u, &i2);
        if (rc != TR_WG_OK)
            return rc;
        num11 = sim->d_min_y;
        if ((double)num11 < sim->main_world_surface) {
            rc = tr_dungeon_conv_i32(sim->main_world_surface, &num11);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tr_dungeon_next_range(&sim->gen_rand, num11, sim->d_max_y, 22481u,
                                   &jpit);
        if (rc != TR_WG_OK)
            return rc;
        placed = 0;
        rc = tr_worldgen_dungeon_pit_trap(sim, i2, jpit, num2, num3, &placed);
        if (rc != TR_WG_OK)
            return rc;
        num10 = placed ? tr_dungeon_cs_add(num10, 1500)
                       : tr_dungeon_cs_add(num10, 1);
    }
    rc = record_room_exits(sim);
    if (rc != TR_WG_OK)
        return rc;
    num16 = sim->identity.max_tiles_x / 100;
    /* WorldGen.cs 22530-22531: getGoodWorldGen triples spike count. */
    if (sim->identity.for_the_worthy)
        num16 *= 3;
    rc = make_dungeon_spikes(sim, num3, num16);
    if (rc != TR_WG_OK)
        return rc;
    rc = make_dungeon_doors(sim, num2, num3);
    if (rc != TR_WG_OK)
        return rc;
    rc = make_dungeon_wall_paint(sim, workspace, num3);
    if (rc != TR_WG_OK)
        return rc;
    /* Platforms, chests, books, dMin/dMax expand, and furniture tail are
     * owned by pass_032_dungeon.c. Expanding here used to run before those
     * loops, so the first special-chest Next(dMinX, dMaxX) (native gen_draw
     * 41518, sidecar block starting at 40960) saw the padded range. */
    (void)num5;
    return TR_WG_OK;
}
