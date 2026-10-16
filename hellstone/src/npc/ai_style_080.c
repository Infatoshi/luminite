/* Exact port of the inline aiStyle 80 body (Martian Probe).
 * Oracle: NPC.cs 27815-27892. Census ai_styles.json style=80 type 399.
 * Lighting.AddLight is presentation and is skipped under dedServ with no RNG.
 * Main.StartInvasion(4) on despawn stays fail-closed until a fixture reaches
 * NPC.cs 27879-27882. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/world/invasion_start.h"

#include <float.h>
#include <math.h>

static const int32_t k_style80_types[] = {
    399
};

int tr_npc_style80_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style80_types) / sizeof(k_style80_types[0]); i++) {
        if (k_style80_types[i] == type)
            return 1;
    }
    return 0;
}

static float max_f(float a, float b)
{
    return (a > b) ? a : b;
}

static float min_f(float a, float b)
{
    return (a < b) ? a : b;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

/* NPC.FindClosestPlayer. NPC.cs 58748-58785. */
static int find_closest_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                               float *out_dist)
{
    float cx;
    float cy;
    float best = FLT_MAX;
    int best_i = -1;
    int32_t n;
    int32_t i;

    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        tr_tick_player_t *pl = &sim->players[i];
        float dx;
        float dy;
        float d2;
        if (!pl->active || pl->dead || pl->ghost)
            continue;
        dx = cx - player_center_x(pl);
        dy = cy - player_center_y(pl);
        d2 = (dx * dx) + (dy * dy);
        if (d2 < best) {
            best = d2;
            best_i = (int)i;
        }
    }
    if (best_i < 0) {
        for (i = 0; i < n; i++) {
            tr_tick_player_t *pl = &sim->players[i];
            float dx;
            float dy;
            float d2;
            if (!pl->active)
                continue;
            dx = cx - player_center_x(pl);
            dy = cy - player_center_y(pl);
            d2 = (dx * dx) + (dy * dy);
            if (d2 < best) {
                best = d2;
                best_i = (int)i;
            }
        }
    }
    *out_dist = (float)sqrt((double)best);
    return best_i;
}

int tr_npc_ai_style_080(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_080 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_080 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style80_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=80 NPC.cs 27816",
                                (int)type);

    if (npc->ai[0] == 0.0f) {
        int32_t tx;
        int32_t ty;
        int32_t num1277;
        int32_t k;
        float distance_to_player;
        int closest;
        tr_tick_player_t *pl;

        /* NPC.cs 27817-27821. */
        if (npc->direction == 0) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }

        /* NPC.cs 27823-27826. */
        if (npc->collide_x) {
            npc->direction = -npc->direction;
            npc->net_update = 1;
        }

        /* NPC.cs 27828. */
        npc->velocity.x = 3.0f * (float)npc->direction;

        /* NPC.cs 27829-27846. Utils.ToTileCoordinates: (int)v >> 4. Utils.cs 1035. */
        tx = tr_f32_to_i32(npc_center_x(npc)) >> 4;
        ty = tr_f32_to_i32(npc_center_y(npc)) >> 4;
        num1277 = 30;
        if (tr_worldgen_in_world(tx, ty, 30, sim->world.max_tiles_x,
                                 sim->world.max_tiles_y)) {
            for (k = 0; k < 30; k++) {
                int solid = worldgen_solid_tile(sim, tx, ty + k);
                if (solid < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented SolidTile type NPC.cs 27834");
                if (solid) {
                    num1277 = k;
                    break;
                }
            }
        }
        if (num1277 < 15)
            npc->velocity.y = max_f(npc->velocity.y - 0.05f, -3.5f);
        else if (num1277 < 20)
            npc->velocity.y *= 0.95f;
        else
            npc->velocity.y = min_f(npc->velocity.y + 0.05f, 1.5f);

        /* NPC.cs 27848-27857. */
        closest = find_closest_player(sim, npc, &distance_to_player);
        if (closest == -1)
            return TR_TICK_OK;
        if (closest < 0 || closest >= TR_TICK_SIM_PLAYER_CAP)
            return TR_TICK_OK;
        pl = &sim->players[closest];
        if (pl->dead)
            return TR_TICK_OK;
        if (distance_to_player < 352.0f && player_center_y(pl) > npc_center_y(npc)) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 1.0f) {
        int closest;
        float ignored_dist;

        /* NPC.cs 27859-27872. */
        npc->ai[1] += 1.0f;
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        if (npc->ai[1] >= 60.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 2.0f;
            closest = find_closest_player(sim, npc, &ignored_dist);
            if (closest != -1 && closest >= 0 && closest < TR_TICK_SIM_PLAYER_CAP)
                npc->ai[3] = (player_center_x(&sim->players[closest])
                              > npc_center_x(npc)) ? -1.0f : 1.0f;
            else
                npc->ai[3] = 1.0f;
            npc->net_update = 1;
        }
    } else if (npc->ai[0] == 2.0f) {
        /* NPC.cs 27874-27883. */
        npc->no_tile_collide = 1;
        npc->ai[1] += 1.0f;
        npc->velocity.y = max_f(npc->velocity.y - 0.1f, -10.0f);
        npc->velocity.x = min_f(npc->velocity.x + npc->ai[3] * 0.05f, 4.0f);
        if ((npc->position.y < (float)(-npc->height) || npc->ai[1] >= 180.0f)
            && sim->world.net_mode != 1) {
            /* Main.StartInvasion(4) (Main.cs 55962-56005), then the probe
             * leaves. NPC.cs 27880-27882. */
            int irc = tr_tick_start_invasion(sim, 4);
            if (irc != TR_TICK_OK)
                return irc;
            npc->active = 0;
            npc->net_update = 1;
        }
    }

    {
        /* NPC.cs 27886-27891: Color.SkyBlue (135, 206, 235), or Red when
         * ai[0] == 2, ToVector3() * 0.65. */
        float lr = 135.0f / 255.0f, lg = 206.0f / 255.0f, lb = 235.0f / 255.0f;
        if (npc->ai[0] == 2.0f) {
            lr = 1.0f;
            lg = 0.0f;
            lb = 0.0f;
        }
        return tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, lr * 0.65f, lg * 0.65f, lb * 0.65f);
    }
}

int tr_npc_find_frame_style80(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style80_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-80 type NPC.cs 54633");
    }
    /* VanillaFindFrame type 399. NPC.cs 54633-54636. */
    npc->frame_counter = fmod(npc->frame_counter + 0.25, 4.0)
        + ((npc->ai[0] != 0.0f) ? 4.0 : 0.0);
    npc->frame.y = num * tr_f64_to_i32(npc->frame_counter);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
