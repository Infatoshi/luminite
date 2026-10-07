/* Exact port of the inline aiStyle 105 body (Eternia Crystal).
 * Oracle: NPC.cs 31712-31922. Census ai_styles.json style=105.
 * Type 548 Eternia Crystal. Unknown types fail closed. Win/loss scenes
 * (ai[1] == 2 / 1) stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <float.h>
#include <stdint.h>

static const int32_t k_style105_types[] = {
    548
};

int tr_npc_style105_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style105_types) / sizeof(k_style105_types[0]); i++) {
        if (k_style105_types[i] == type)
            return 1;
    }
    return 0;
}

static int32_t i32_abs(int32_t v)
{
    if (v < 0)
        return -v;
    return v;
}

static int32_t to_tile(float v)
{
    /* Utils.ToTileCoordinates. Utils.cs 1035: (int)x >> 4. */
    return tr_f32_to_i32(v) >> 4;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

/* WorldGen.SolidTile3. WorldGen.cs 52112-52128. */
static int solid_tile3(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;

    if (!sim || !sim->ck)
        return 0;
    if (!tr_worldgen_in_world(x, y, 1, sim->world.max_tiles_x, sim->world.max_tiles_y))
        return 0;
    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tr_tile_id(w, x, y)].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    type = (int32_t)w->tile_type[tr_tile_id(w, x, y)];
    if (type < 0 || type >= 699)
        return 0;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    return 1;
}

/* Collision.ExpandVertically. Collision.cs 2946-2984. */
static void expand_vertically(const tr_tick_sim_t *sim, int32_t start_x,
                              int32_t start_y, int32_t *top_y, int32_t *bottom_y,
                              int32_t max_up, int32_t max_down)
{
    int32_t i;

    *top_y = start_y;
    *bottom_y = start_y;
    if (!tr_worldgen_in_world(start_x, start_y, 10, sim->world.max_tiles_x,
                              sim->world.max_tiles_y))
        return;
    for (i = 0; i < max_up; i++) {
        if (*top_y <= 0)
            break;
        if (*top_y < 10)
            break;
        if (solid_tile3(sim, start_x, *top_y))
            break;
        *top_y -= 1;
    }
    for (i = 0; i < max_down; i++) {
        if (*bottom_y >= sim->world.max_tiles_y - 10)
            break;
        if (*bottom_y > sim->world.max_tiles_y - 10)
            break;
        if (solid_tile3(sim, start_x, *bottom_y))
            break;
        *bottom_y += 1;
    }
}

/* StrayMethods.SendWalker. StrayMethods.cs 95-137. showDebug is false. */
static void send_walker(const tr_tick_sim_t *sim, int32_t start_x, int32_t start_y,
                        int32_t height, int32_t direction, int32_t max_distance,
                        int32_t *last_x, int32_t *last_y)
{
    int32_t distance = 0;
    int32_t i;
    int32_t j;
    int32_t top_y;
    int32_t bottom_y;
    int32_t top_y2;
    int32_t bottom_y2;

    start_y -= 1;
    *last_x = start_x;
    *last_y = start_y;
    for (i = 0; i < max_distance; i++) {
        for (j = 0; j < 3; j++) {
            if (!solid_tile3(sim, start_x, start_y))
                break;
            start_y -= 1;
        }
        expand_vertically(sim, start_x, start_y, &top_y, &bottom_y, height, 2);
        top_y += 1;
        bottom_y -= 1;
        if (!solid_tile3(sim, start_x, bottom_y + 1)) {
            expand_vertically(sim, start_x, bottom_y, &top_y2, &bottom_y2, 0, 6);
            if (!solid_tile3(sim, start_x, bottom_y2))
                break;
        }
        if (bottom_y - top_y < height - 1)
            break;
        distance += direction;
        start_x += direction;
        start_y = bottom_y;
        *last_x = start_x;
        *last_y = start_y;
        if (i32_abs(distance) >= max_distance)
            break;
    }
}

/* StrayMethods.CheckArenaScore. StrayMethods.cs 74-93. flag/debug is false. */
static void check_arena_score(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              int32_t *left_x, int32_t *left_y,
                              int32_t *right_x, int32_t *right_y)
{
    int32_t point_x;
    int32_t point_y;
    int32_t unused_top;
    int32_t bottom_y;
    float bottom_cx;
    float bottom_cy;

    /* Entity.Bottom. Entity.cs 129-131. */
    bottom_cx = npc->position.x + (float)(npc->width / 2);
    bottom_cy = npc->position.y + (float)npc->height;
    point_x = to_tile(bottom_cx);
    point_y = to_tile(bottom_cy);
    expand_vertically(sim, point_x, point_y, &unused_top, &bottom_y, 0, 4);
    point_y = bottom_y;
    send_walker(sim, point_x, point_y, 10, -1, 120, left_x, left_y);
    send_walker(sim, point_x, point_y, 10, 1, 120, right_x, right_y);
    *left_x += 1;
    *right_x -= 1;
}

/* DD2Event.FindArenaHitbox. DD2Event.cs 606-643. */
static void find_arena_hitbox(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    float min_x;
    float min_y;
    float max_x;
    float max_y;
    float pad;

    if (sim->world.dd2_event_arena_hitboxing_cooldown > 0) {
        sim->world.dd2_event_arena_hitboxing_cooldown--;
        return;
    }
    sim->world.dd2_event_arena_hitboxing_cooldown = 60;
    min_x = FLT_MAX;
    min_y = FLT_MAX;
    max_x = 0.0f;
    max_y = 0.0f;
    n = sim->npc_count;
    if (n > 200)
        n = 200;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *other = &sim->npcs[i];
        float tlx;
        float tly;
        float brx;
        float bry;

        if (!other->active)
            continue;
        if (other->type != 549 && other->type != 548)
            continue;
        tlx = other->position.x;
        tly = other->position.y;
        brx = other->position.x + (float)other->width;
        bry = other->position.y + (float)other->height;
        if (min_x > tlx)
            min_x = tlx;
        if (min_y > tly)
            min_y = tly;
        if (max_x < brx)
            max_x = brx;
        if (max_y < bry)
            max_y = bry;
    }
    pad = 16.0f * 50.0f;
    min_x -= pad;
    min_y -= pad;
    max_x += pad;
    max_y += pad;
    sim->world.dd2_event_arena_hitbox.x = tr_f32_to_i32(min_x);
    sim->world.dd2_event_arena_hitbox.y = tr_f32_to_i32(min_y);
    sim->world.dd2_event_arena_hitbox.w = tr_f32_to_i32(max_x - min_x);
    sim->world.dd2_event_arena_hitbox.h = tr_f32_to_i32(max_y - min_y);
}

static int set_npc_bottom_world(tr_tick_npc_t *npc, int32_t tile_x, int32_t tile_y)
{
    float wx;
    float wy;

    /* Point.ToWorldCoordinates(8f, 16f). Utils.cs 1018.
     * Entity.Bottom setter. Entity.cs 133-135. */
    wx = (float)tile_x * 16.0f + 8.0f;
    wy = (float)tile_y * 16.0f + 16.0f;
    npc->position.x = wx - (float)(npc->width / 2);
    npc->position.y = wy - (float)npc->height;
    return TR_TICK_OK;
}

static int spawn_etherian_portals(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t left_x;
    int32_t left_y;
    int32_t right_x;
    int32_t right_y;
    int32_t slot;
    int rc;
    tr_tick_npc_t *spawned;

    /* NPC.cs 31727-31737. */
    check_arena_score(sim, npc, &left_x, &left_y, &right_x, &right_y);
    npc->local_ai[0] = 1.0f;
    left_x += 2;
    right_x -= 2;
    rc = tr_npc_new(sim, left_x, left_y, 549, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewNPC type 549 slot %d NPC.cs 31731", slot);
    spawned = &sim->npcs[slot];
    set_npc_bottom_world(spawned, left_x, left_y);
    rc = tr_npc_new(sim, right_x, right_y, 549, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255,
                    &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= 200 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "NewNPC type 549 slot %d NPC.cs 31733", slot);
    spawned = &sim->npcs[slot];
    set_npc_bottom_world(spawned, right_x, right_y);
    if (sim->world.net_mode != 1)
        find_arena_hitbox(sim);
    return TR_TICK_OK;
}

int tr_npc_ai_style_105(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_105 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_105 has no checkpoint");
    if (!tr_npc_style105_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=105 NPC.cs 31712",
                                (int)npc->type);

    /* Lighting.AddLight is presentation and has no RNG. NPC.cs 31714-31715. */

    if (npc->ai[1] == 0.0f) {
        /* NPC.cs 31717-31737. */
        if (npc->ai[0] > 0.0f)
            npc->ai[0] -= 1.0f;
        if (npc->ai[0] != 0.0f)
            return TR_TICK_OK;
        npc->ai[0] = 180.0f;
        npc->net_update = 1;
        if (npc->local_ai[0] == 0.0f) {
            rc = spawn_etherian_portals(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[1] == 2.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 105 win scene NPC.cs 31739");
    if (npc->ai[1] != 1.0f)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 105 loss scene NPC.cs 31834");
}

int tr_npc_find_frame_style105(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 548 has no VanillaFindFrame case. NPC.cs 50557 switch. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style105_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-105 type NPC.cs 50557");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
