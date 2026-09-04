/* Registered pass 105: WorldGen "Remove Broken Traps" lambda,
 * WorldGen.cs 13836-13851. Helpers: ClearBrokenTraps 15451-15521,
 * IsItATrap 15413-15422, IsItATrigger 15424-15438,
 * Minecart.IsPressurePlate Minecart.cs 484-493, KillTile 46207.
 * Caller-owned scan; BFS queues and visit bits are file-static. */

#include "terraria/worldgen_pass_105_remove_broken_traps.h"

#include <stdint.h>
#include <string.h>

#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_pass_015_support.h"

#define TR_STATE_WIRE_RED UINT32_C(0x10000000)

enum {
    TR_P105_PAD = 50,
    TR_P105_INWORLD_FLUFF = 5,
    TR_P105_QUEUE_CAP = 131072,
    TR_TILE_STATUE = 105,
    TR_TILE_DEAD_MANS_CHEST = 467,
    TR_TILE_MINECART_TRACK = 314
};

typedef struct {
    int32_t x;
    int32_t y;
} tr_p105_pt_t;

typedef struct {
    tr_p105_pt_t *pts;
    int32_t n;
} tr_p105_q_t;

#define TR_P105_VIS_WORDS \
    (((size_t)TR_WG_HARDENED_MAX_TILES_X * (size_t)TR_WG_HARDENED_MAX_TILES_Y \
      + 63u) / 64u)

static uint64_t g_global_vis[TR_P105_VIS_WORDS];
static uint64_t g_local_vis[TR_P105_VIS_WORDS];
static tr_p105_pt_t g_q0[TR_P105_QUEUE_CAP];
static tr_p105_pt_t g_q1[TR_P105_QUEUE_CAP];
static tr_p105_pt_t g_comp[TR_P105_QUEUE_CAP];

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_pass(const tr_worldgen_sim_t *sim)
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
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 13837: !noTrapsWorldGen || tenthAnniversaryWorldGen
     * || notTheBees. Other secret seeds still change earlier trap placement. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int wire_red_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_WIRE_RED) != 0;
}

static int actuator_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTUATOR) != 0;
}

static void vis_set(uint64_t *bits, size_t id)
{
    bits[id >> 6] |= (uint64_t)1 << (id & 63u);
}

static int vis_get(const uint64_t *bits, size_t id)
{
    return (bits[id >> 6] & ((uint64_t)1 << (id & 63u))) != 0;
}

static void vis_clear_one(uint64_t *bits, size_t id)
{
    bits[id >> 6] &= ~((uint64_t)1 << (id & 63u));
}

static int q_push(tr_p105_q_t *q, int32_t x, int32_t y)
{
    if (q->n >= TR_P105_QUEUE_CAP)
        return TR_WG_ERR_RANGE;
    q->pts[q->n].x = x;
    q->pts[q->n].y = y;
    q->n = cs_add(q->n, 1);
    return TR_WG_OK;
}

/* WorldGen.cs 15413-15422. actuator() is independent of active(). */
static int is_it_a_trap(const tr_world_t *w, size_t id)
{
    if (actuator_at(w, id))
        return 1;
    if (active_at(w, id)
        && tr_tile_sets_is_amechanism((int32_t)w->tile_type[id]))
        return 1;
    return 0;
}

/* Minecart.cs 484-493. */
static int minecart_is_pressure_plate(const tr_world_t *w, size_t id)
{
    int16_t fx;

    if (!active_at(w, id))
        return 0;
    if (w->tile_type[id] != (uint16_t)TR_TILE_MINECART_TRACK)
        return 0;
    fx = w->state[id].frame_x;
    return fx == 20 || fx == 21;
}

/* WorldGen.cs 15424-15438. */
static int is_it_a_trigger(const tr_world_t *w, size_t id)
{
    int32_t type;

    if (!active_at(w, id))
        return 0;
    type = (int32_t)w->tile_type[id];
    if (tr_tile_sets_is_atrigger(type))
        return 1;
    if (type == TR_TILE_DEAD_MANS_CHEST
        && ((int32_t)w->state[id].frame_x / 36) == 4)
        return 1;
    if (type == TR_TILE_MINECART_TRACK && minecart_is_pressure_plate(w, id))
        return 1;
    return 0;
}

static int local_contains(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (!in_array(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    return vis_get(g_local_vis, id);
}

static void swap_q(tr_p105_q_t *a, tr_p105_q_t *b)
{
    tr_p105_q_t tmp = *a;

    *a = *b;
    *b = tmp;
}

static void clear_local_from_comp(const tr_world_t *w, int32_t n)
{
    int32_t i;

    for (i = 0; i < n; i = cs_add(i, 1)) {
        int32_t x = g_comp[i].x;
        int32_t y = g_comp[i].y;

        if (in_array(w, x, y))
            vis_clear_one(g_local_vis, tr_tile_id(w, x, y));
    }
}

/* WorldGen.cs 15451-15521 ClearBrokenTraps. */
static int clear_broken_traps(tr_worldgen_sim_t *sim, int32_t start_x,
                              int32_t start_y)
{
    tr_world_t *w = sim->world;
    tr_p105_q_t t;
    tr_p105_q_t t2;
    int32_t list_n = 0;
    int flag = 0;
    int flag2 = 0;
    int rc;
    int32_t i;

    t.pts = g_q0;
    t.n = 0;
    t2.pts = g_q1;
    t2.n = 0;
    rc = q_push(&t2, start_x, start_y);
    if (rc != TR_WG_OK)
        return rc;

    while (t2.n > 0) {
        int32_t head;

        swap_q(&t, &t2);
        t2.n = 0;
        head = 0;
        while (head < t.n) {
            tr_p105_pt_t item = t.pts[head];
            size_t id;

            head = cs_add(head, 1);
            /* WorldGen.cs 15464 InWorld(item.X, item.Y, 5). */
            if (!tr_worldgen_in_world_sim(sim, item.x, item.y,
                                          TR_P105_INWORLD_FLUFF))
                continue;
            if (!in_array(w, item.x, item.y))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, item.x, item.y);
            if (!wire_red_at(w, id))
                continue;

            vis_set(g_global_vis, id);
            vis_set(g_local_vis, id);
            if (list_n >= TR_P105_QUEUE_CAP) {
                clear_local_from_comp(w, list_n);
                return TR_WG_ERR_RANGE;
            }
            g_comp[list_n].x = item.x;
            g_comp[list_n].y = item.y;
            list_n = cs_add(list_n, 1);

            if (is_it_a_trap(w, id))
                flag = 1;
            if (is_it_a_trigger(w, id))
                flag2 = 1;
            if (flag2 && flag)
                break;

            /* WorldGen.cs 15480-15494: enqueue 4-neighbors not in list. */
            if (!local_contains(w, cs_sub(item.x, 1), item.y)) {
                rc = q_push(&t2, cs_sub(item.x, 1), item.y);
                if (rc != TR_WG_OK) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
            if (!local_contains(w, cs_add(item.x, 1), item.y)) {
                rc = q_push(&t2, cs_add(item.x, 1), item.y);
                if (rc != TR_WG_OK) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
            if (!local_contains(w, item.x, cs_sub(item.y, 1))) {
                rc = q_push(&t2, item.x, cs_sub(item.y, 1));
                if (rc != TR_WG_OK) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
            if (!local_contains(w, item.x, cs_add(item.y, 1))) {
                rc = q_push(&t2, item.x, cs_add(item.y, 1));
                if (rc != TR_WG_OK) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
        }
        if (flag2 && flag)
            break;
    }

    if (flag2 && flag) {
        clear_local_from_comp(w, list_n);
        return TR_WG_OK;
    }

    /* WorldGen.cs 15505-15520. */
    for (i = 0; i < list_n; i = cs_add(i, 1)) {
        size_t id;
        int32_t x = g_comp[i].x;
        int32_t y = g_comp[i].y;

        if (!in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, x, y);
        w->state[id].bits &= ~TR_STATE_WIRE_RED;
        if (is_it_a_trap(w, id)) {
            if (actuator_at(w, id))
                w->state[id].bits &= ~TR_STATE_ACTUATOR;
            else if ((int32_t)w->tile_type[id] != TR_TILE_STATUE) {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
                if (rc == TR_WG_CS_EXCEPTION) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
        } else if (is_it_a_trigger(w, id)) {
            if ((int32_t)w->tile_type[id] == TR_TILE_MINECART_TRACK)
                w->state[id].frame_x = 1;
            else {
                rc = tr_worldgen_kill_tile_basic(sim, x, y);
                if (rc < 0) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
                if (rc == TR_WG_CS_EXCEPTION) {
                    clear_local_from_comp(w, list_n);
                    return rc;
                }
            }
        }
    }
    clear_local_from_comp(w, list_n);
    return TR_WG_OK;
}

int tr_worldgen_pass_105_remove_broken_traps(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t num22;
    size_t ntiles;
    size_t nwords;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    ntiles = (size_t)w->width * (size_t)w->height;
    if (ntiles > (size_t)TR_WG_HARDENED_MAX_TILES_X
                     * (size_t)TR_WG_HARDENED_MAX_TILES_Y)
        return TR_WG_ERR_RANGE;
    nwords = (ntiles + 63u) / 64u;
    memset(g_global_vis, 0, nwords * sizeof(uint64_t));
    memset(g_local_vis, 0, nwords * sizeof(uint64_t));

    /* WorldGen.cs 13837: standard worlds always enter the scan. */
    /* WorldGen.cs 13840-13847. */
    x_hi = cs_sub(max_x, TR_P105_PAD);
    y_hi = cs_sub(max_y, TR_P105_PAD);
    for (num22 = TR_P105_PAD; num22 < x_hi; num22 = cs_add(num22, 1)) {
        int32_t num23;

        for (num23 = TR_P105_PAD; num23 < y_hi; num23 = cs_add(num23, 1)) {
            size_t id;

            if (!in_array(w, num22, num23))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num22, num23);
            if (!wire_red_at(w, id))
                continue;
            if (vis_get(g_global_vis, id))
                continue;
            rc = clear_broken_traps(sim, num22, num23);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
