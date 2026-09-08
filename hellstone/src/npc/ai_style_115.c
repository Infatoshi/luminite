/* Exact port of NPC.AI_115_LadyBugs.
 * Oracle: NPC.cs 32012-32015 / 35489-35601. Census ai_styles.json style=115. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"

#include <math.h>

static const int32_t k_style115_types[] = {
    604, 605, 669
};

static const float k_pi_f = (float)3.14159265358979323846;

int tr_npc_style115_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style115_types) / sizeof(k_style115_types[0]); i++) {
        if (k_style115_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float rng_next_float_direction(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloatDirection: (float)NextDouble * 2f - 1f. Utils.cs 755. */
    return (float)tr_rng_next_double(&sim->main_rand, site) * 2.0f - 1.0f;
}

static float lerp_f32(float a, float b, float t)
{
    /* MathHelper.Lerp. FNA MathHelper.cs 237. */
    return a + (b - a) * t;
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

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. Vector2.cs 387-390. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static float npc_distance_to(const tr_tick_npc_t *npc, float ox, float oy)
{
    /* Entity.Distance. Entity.cs 179. */
    return vec2_dist(npc_center_x(npc), npc_center_y(npc), ox, oy);
}

static float npc_angle_to(const tr_tick_npc_t *npc, float dest_x, float dest_y)
{
    /* Entity.AngleTo. Entity.cs 177. */
    float dx = dest_x - npc_center_x(npc);
    float dy = dest_y - npc_center_y(npc);
    return (float)atan2((double)dy, (double)dx);
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->liquid)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int tile_nactive(const tr_world_t *w, int32_t x, int32_t y)
{
    uint32_t bits;
    if (!tile_in(w, x, y))
        return 0;
    bits = w->state[tid(w, x, y)].bits;
    return ((bits & TR_STATE_ACTIVE) != 0) && ((bits & TR_STATE_ACTUATED) == 0);
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->tile_type[tid(w, x, y)];
}

static uint8_t tile_liquid(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!tile_in(w, x, y))
        return 0;
    return w->liquid[tid(w, x, y)].amount;
}

static int main_tile_solid(const tr_tick_sim_t *sim, int32_t type)
{
    if (type < 0 || type >= 699)
        return -1;
    return sim->world.tile_solid[type] != 0;
}

static int apply_heading(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float ang_scale, float ang_bias,
                         uint32_t ang_site, uint32_t dir_site)
{
    /* NPC.cs 35508-35510 / 35517-35519 / 35576-35577. */
    tr_tick_player_t *pl;
    int32_t ti;
    float dist;

    npc->ai[0] = rng_next_float(sim, ang_site) * ang_scale + ang_bias;
    ti = npc->target;
    if (ti < 0 || ti >= 255)
        ti = 0;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_115 player target NPC.cs 35509");
    dist = npc_distance_to(npc, player_center_x(pl), player_center_y(pl));
    if (dist > 700.0f) {
        float ang = npc_angle_to(npc, player_center_x(pl), player_center_y(pl));
        npc->ai[0] = ang + rng_next_float_direction(sim, dir_site) * 0.3f;
    }
    return TR_TICK_OK;
}

static int solid_or_liquid(tr_tick_sim_t *sim, int32_t x, int32_t y, uint32_t site)
{
    const tr_world_t *w = &sim->ck->world;
    int sol;

    if (!tile_in(w, x, y))
        return 0;
    sol = 0;
    if (tile_nactive(w, x, y)) {
        sol = main_tile_solid(sim, (int32_t)tile_type_at(w, x, y));
        if (sol < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented tileSolid OOB NPC.cs %u",
                                    (unsigned)site);
    }
    if (sol || tile_liquid(w, x, y) > 0)
        return 1;
    return 0;
}

static int flight_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 35526-35564. */
    float value_x;
    float value_y;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int hit;

    value_x = (float)cos((double)npc->ai[0]) * 1.0f;
    value_y = (float)sin((double)npc->ai[0]) * 1.0f;
    value_x += sim->world.wind_speed_target * 0.8f;
    npc->velocity.x = lerp_f32(npc->velocity.x, value_x, 0.0125f);
    npc->velocity.y = lerp_f32(npc->velocity.y, value_y, 0.0125f);

    if (npc->velocity.y > 0.0f) {
        num2 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        num3 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        for (i = num3; i < num3 + 4; i++) {
            hit = solid_or_liquid(sim, num2, i, 35535u);
            if (hit < 0)
                return hit;
            if (hit) {
                npc->ai[0] = 0.0f - npc->ai[0];
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.9f;
            }
        }
    }

    if (npc->velocity.y < 0.0f) {
        int flag = 0;
        int32_t j;
        num2 = tr_f32_to_i32(npc_center_x(npc)) / 16;
        num3 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        for (j = num3; j < num3 + 30; j++) {
            hit = solid_or_liquid(sim, num2, j, 35549u);
            if (hit < 0)
                return hit;
            if (hit)
                flag = 1;
        }
        if (!flag) {
            npc->ai[0] = 0.0f - npc->ai[0];
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.9f;
        }
    }

    if (npc->collide_x) {
        npc->ai[0] = 0.0f - npc->ai[0] + k_pi_f;
        npc->velocity.x *= -0.2f;
    }
    return TR_TICK_OK;
}

static int walk_state(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int *early_return)
{
    /* NPC.cs 35565-35597. */
    const tr_world_t *w;
    int32_t num8;
    int32_t num9;
    int32_t k;
    int rc;

    *early_return = 0;
    if (npc->velocity.y > 0.0f) {
        num8 = tr_f32_to_i32(npc_center_x(npc)) / 16 + npc->direction;
        num9 = tr_f32_to_i32(npc_center_y(npc)) / 16;
        w = &sim->ck->world;
        for (k = num9; k < num9 + 4; k++) {
            if (!tile_in(w, num8, k))
                continue;
            if (tile_liquid(w, num8, k) > 0) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->velocity.y = -1.0f;
                npc->ai[2] = 0.0f;
                rc = apply_heading(sim, npc, k_pi_f / 4.0f, 0.0f - k_pi_f / 2.0f,
                                   35576u, 35577u);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->net_update = 1;
                *early_return = 1;
                return TR_TICK_OK;
            }
        }
    }

    if (npc->velocity.y != 0.0f) {
        npc->velocity.x *= 0.98f;
        npc->velocity.y = lerp_f32(npc->velocity.y, 2.0f, 0.005f);
    } else {
        float dest_x = (float)npc->direction;
        npc->velocity.x = lerp_f32(npc->velocity.x, dest_x, 0.05f);
        npc->velocity.y = lerp_f32(npc->velocity.y, 0.0f, 0.05f);
        npc->velocity.y += 0.2f;
        if (npc->collide_x) {
            npc->direction *= -1;
            npc->velocity.x *= -0.2f;
            npc->net_update = 1;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_ai_style_115(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int early;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_115 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_115 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style115_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=115 NPC.cs 35489",
                                (int)type);

    /* NPC.cs 35491-35523. */
    if (sim->world.net_mode != 1) {
        if (npc->ai[1] == 0.0f) {
            npc->ai[1] = rng_next_float(sim, 35493u) * 0.2f + 0.7f;
            npc->net_update = 1;
        }
        npc->local_ai[0] -= 1.0f;
        if (npc->local_ai[0] <= 0.0f) {
            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand, 60, 181, 35498u);
            if (tr_rng_next_max(&sim->main_rand, 5, 35499u) == 0) {
                if (npc->ai[2] == 0.0f) {
                    npc->ai[2] = 1.0f;
                    npc->ai[0] = 0.0f;
                    npc->net_update = 1;
                } else if (npc->ai[2] == 1.0f) {
                    rc = tr_npc_target_closest(sim, npc, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    npc->ai[2] = 0.0f;
                    rc = apply_heading(sim, npc, k_pi_f * 2.0f, 0.0f, 35508u, 35510u);
                    if (rc != TR_TICK_OK)
                        return rc;
                    npc->net_update = 1;
                }
            }
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            rc = apply_heading(sim, npc, k_pi_f * 2.0f, 0.0f, 35517u, 35519u);
            if (rc != TR_TICK_OK)
                return rc;
            npc->net_update = 1;
        }
    }

    npc->scale = npc->ai[1];
    if (npc->ai[2] == 0.0f) {
        rc = flight_state(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = walk_state(sim, npc, &early);
        if (rc != TR_TICK_OK)
            return rc;
        if (early)
            return TR_TICK_OK;
    }

    npc->direction = (npc->velocity.x > 0.0f) ? 1 : -1;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style115(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t num155 = 2;
    int32_t num156 = 4;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame ladybug 604/605 NPC.cs 50750-50763 and stinkbug 669
     * NPC.cs 50765-50777. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (!tr_npc_style115_supported_type(type) || type < 0 || type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-115 type NPC.cs 50750");
    }
    npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= (double)(num156 * num155))
        npc->frame_counter = 0.0;
    if (npc->velocity.y == 0.0f)
        npc->frame.y = num * (tr_f64_to_i32(npc->frame_counter) / num155);
    else
        npc->frame.y = num * (4 + tr_f64_to_i32(npc->frame_counter) / num155);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
