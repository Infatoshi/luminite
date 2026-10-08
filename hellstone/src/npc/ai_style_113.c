/* Exact port of NPC.AI_113_WindyBalloon.
 * Oracle: NPC.cs 32007-32009 / 35753-35915. Census ai_styles.json style=113.
 * Type 594 Windy Balloon. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style113_types[] = {
    594
};

int tr_npc_style113_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style113_types) / sizeof(k_style113_types[0]); i++) {
        if (k_style113_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_bottom_x(const tr_tick_npc_t *npc)
{
    /* Entity.Bottom.X. Entity.cs 129-131. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_bottom_y(const tr_tick_npc_t *npc)
{
    /* Entity.Bottom.Y. Entity.cs 129-131. */
    return npc->position.y + (float)npc->height;
}

static int32_t math_sign_f32(float v)
{
    /* System.Math.Sign(float). */
    if (v > 0.0f)
        return 1;
    if (v < 0.0f)
        return -1;
    return 0;
}

static float clamp_f32(float v, float lo, float hi)
{
    /* Microsoft.Xna.Framework.MathHelper.Clamp. */
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    return &sim->npcs[i];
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

static void fill_can_hit(tr_tick_sim_t *sim, tr_collision_query_t *cq)
{
    tr_collision_query_init(cq, &sim->ck->world);
    cq->max_tiles_x = sim->world.max_tiles_x;
    cq->max_tiles_y = sim->world.max_tiles_y;
    cq->tile_solid = sim->world.tile_solid;
    cq->tile_solid_len = 699;
    cq->tile_solid_top = sim->world.tile_solid_top;
    cq->tile_solid_top_len = 699;
}

static int player_can_hit(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static int pop(tr_tick_sim_t *sim, tr_tick_npc_t *npc, tr_tick_npc_t *slave)
{
    /* NPC.cs 35796-35806 (slave) / 35883-35892 (solo): shift back, turn,
     * life = -1, HitEffect(), active = false. PlaySound is presentation. */
    int rc;
    float num4 = npc->old_velocity.x + (float)(npc->direction * 8);

    npc->position.x -= num4;
    if (slave)
        slave->position.x -= num4;
    rc = tr_npc_target_closest(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    npc->direction *= -1;
    npc->velocity.x = (float)(npc->direction * 2);
    npc->life = -1;
    rc = tr_npc_combat_hit_effect(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    npc->active = 0;
    npc->net_update = 1;
    return TR_TICK_OK;
}

static int spawn_slave(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t slot;
    int32_t nx;
    int32_t ny;
    tr_tick_npc_t *slave;

    /* NPC.cs 35755-35771. netMode != 1. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    npc->local_ai[0] = 1.0f;
    npc->ai[2] = (float)(tr_rng_next_max(&sim->main_rand, 7, 35758u) + 1);
    nx = tr_f32_to_i32(npc->position.x);
    ny = tr_f32_to_i32(npc->position.y);
    rc = tr_npc_new(sim, nx, ny, 1, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_113 NewNPC slot %d NPC.cs 35759", slot);
    slave = npc_at(sim, slot);
    if (!slave)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_113 NewNPC slot %d NPC.cs 35759", slot);
    if (tr_rng_next_max(&sim->main_rand, 180, 35760u) == 0) {
        rc = tr_npc_set_defaults_keep_place(sim, slave, -4);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_rng_next_max(&sim->main_rand, 10, 35762u) == 0) {
        rc = tr_npc_set_defaults_keep_place(sim, slave, -7);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (tr_rng_next_max(&sim->main_rand, 3, 35764u) == 0) {
        rc = tr_npc_set_defaults_keep_place(sim, slave, -3);
        if (rc != TR_TICK_OK)
            return rc;
    }
    slave->ai[0] = -999.0f;
    slave->net_update = 1;
    npc->ai[3] = (float)slot;
    npc->net_update = 1;
    npc->ai[1] = slave->scale;
    return TR_TICK_OK;
}

static tr_tick_npc_t *get_slave(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* AI_113_WindyBalloon_GetSlaveNPC. NPC.cs 35898-35915. */
    int32_t num;
    tr_tick_npc_t *slave;

    num = tr_f32_to_i32(npc->ai[3]);
    if (num >= 0 && num < 200) {
        slave = npc_at(sim, num);
        if (!slave)
            return NULL;
        if (!slave->active || slave->type != 1 || slave->ai[0] != -999.0f) {
            npc->ai[3] = -1.0f;
            npc->net_update = 1;
            return NULL;
        }
        return slave;
    }
    return NULL;
}

static int slave_physics(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         tr_tick_npc_t *slave)
{
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;
    int invalid;
    float zero_x;
    float zero_y;
    float num2;
    int32_t num3;
    float num5;
    int32_t num6;
    int32_t num7;
    int flag;
    int32_t num8;
    int flag2;
    int32_t i;
    int32_t sol;
    const tr_world_t *w;

    /* GetTargetData. NPC.cs 35781 / 983-991. */
    ti = npc->target;
    pl = NULL;
    invalid = 1;
    if (ti >= 0 && ti < 255) {
        pl = player_at(sim, ti);
        if (pl && pl->active && !pl->dead && !pl->ghost)
            invalid = 0;
    }
    num2 = (float)INFINITY;
    num3 = 0;
    zero_x = 0.0f;
    zero_y = 0.0f;
    if (!invalid && pl) {
        /* NPCAimedTarget.Center is Position + Size/2f. NPCAimedTarget.cs 17. */
        zero_x = (pl->position.x + (float)pl->width * 0.5f) - npc_bottom_x(npc);
        zero_y = (pl->position.y + (float)pl->height * 0.5f) - npc_bottom_y(npc);
        if (zero_y < 0.0f)
            num3 = tr_f32_to_i32(zero_y) / -16;
        num2 = vec2_len(zero_x, zero_y);
        if (npc->direction != math_sign_f32(zero_x))
            num3 = 0;
    }

    /* NPC.cs 35795-35807. */
    if (npc->wet || slave->wet || npc->collide_x
        || (npc->collide_y && npc->old_velocity.y < 0.0f))
        return pop(sim, npc, slave);

    /* NPC.cs 35810-35813. */
    if (npc->collide_y) {
        npc->velocity.y = (npc->old_velocity.y > 0.0f) ? 1.0f : -1.0f;
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 35815-35827. */
    num5 = 2.0f + fabsf(sim->world.wind_speed_target) * 2.0f;
    if (math_sign_f32(npc->velocity.x) != npc->direction
        || fabsf(npc->velocity.x) < num5) {
        npc->velocity.x += (float)npc->direction * 0.01f;
        if (npc->velocity.x * (float)npc->direction < 0.0f) {
            if (fabsf(npc->velocity.x) > num5)
                npc->velocity.x += (float)npc->direction * 0.1f;
            else
                npc->velocity.x += (float)npc->direction * 0.05f;
        } else if (fabsf(npc->velocity.x) > num5) {
            npc->velocity.x = (float)npc->direction * num5;
        }
    }

    /* NPC.cs 35829-35845. */
    num6 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction;
    num7 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    flag = 1;
    num8 = 8 + num3;
    flag2 = 0;
    w = &sim->ck->world;
    for (i = num7; i < num7 + num8; i++) {
        /* Main.tile null becomes an empty Tile. Out of the packed map is empty. */
        if (tile_nactive(w, num6, i) && tile_in(w, num6, i)) {
            sol = main_tile_solid(sim, (int32_t)tile_type_at(w, num6, i));
            if (sol < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented tileSolid type NPC.cs 35838");
            if (sol) {
                if (i < num7 + 5 + num3)
                    flag2 = 1;
                flag = 0;
                break;
            }
        }
        if (tile_liquid(w, num6, i) > 0) {
            if (i < num7 + 5 + num3)
                flag2 = 1;
            flag = 0;
            break;
        }
    }

    /* NPC.cs 35847-35875. */
    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (num2 < 400.0f && pl
        && player_can_hit(sim, npc, pl)) {
        float num9 = 2.0f;
        float num10 = 0.035f;
        float cy = npc_center_y(npc) + (float)(npc->height / 4);
        float py = pl->position.y + (float)(pl->height / 4);
        if (cy > py && npc->velocity.y > 0.0f - num9) {
            npc->velocity.y -= num10;
            if (npc->velocity.y > 0.0f)
                npc->velocity.y -= num10;
        } else if (cy < py && npc->velocity.y < num9) {
            npc->velocity.y += num10;
            if (npc->velocity.y < 0.0f)
                npc->velocity.y += num10;
        }
    } else {
        if (flag)
            npc->velocity.y += 0.05f;
        else
            npc->velocity.y -= 0.1f;
        if (flag2)
            npc->velocity.y -= 0.2f;
        if (npc->velocity.y > 2.0f)
            npc->velocity.y = 2.0f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
    }

    /* NPC.cs 35877-35878. Entity.Center setter. Entity.cs 79-81. */
    {
        float sx = npc_bottom_x(npc) + 0.0f;
        float sy = npc_bottom_y(npc) + -8.0f + 56.0f * npc->ai[1];
        slave->position.x = sx - (float)(slave->width / 2);
        slave->position.y = sy - (float)(slave->height / 2);
        slave->velocity = npc->velocity;
    }
    return TR_TICK_OK;
}

static int solo_physics(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.cs 35880-35894. */
    npc->velocity.y = clamp_f32(npc->velocity.y - 0.2f, -8.0f, 8.0f);
    npc->velocity.x = clamp_f32(
        npc->velocity.x + sim->world.wind_speed_target * 0.3f, -4.0f, 4.0f);
    if (npc->collide_x || npc->collide_y)
        return pop(sim, npc, NULL);
    return TR_TICK_OK;
}

int tr_npc_ai_style_113(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t nw;
    int32_t nh;
    float cx;
    float cy;
    tr_tick_npc_t *slave;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_113 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_113 has no checkpoint");
    if (!tr_npc_style113_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=113 NPC.cs 35753",
                                (int)npc->type);

    /* NPC.cs 35755-35772. */
    if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
        rc = spawn_slave(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 35774-35777. position = Center; Size = 20*ai[1]; scale; Center. */
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    nw = tr_f32_to_i32(20.0f * npc->ai[1]);
    nh = tr_f32_to_i32(20.0f * npc->ai[1]);
    npc->width = nw;
    npc->height = nh;
    npc->scale = npc->ai[1];
    npc->position.x = cx - (float)(nw / 2);
    npc->position.y = cy - (float)(nh / 2);

    slave = get_slave(sim, npc);
    npc->rotation = npc->velocity.x * 0.05f;
    if (slave)
        return slave_physics(sim, npc, slave);
    return solo_physics(sim, npc);
}

int tr_npc_find_frame_style113(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t fh_unused;

    /* FindFrame. NPC.cs 50535-50547 (frame height unused for 594).
     * VanillaFindFrame type 594. NPC.cs 51601-51605. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style113_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-113 type NPC.cs 51601");
    }
    npc->sprite_direction = 1;
    npc->frame.y = tr_f32_to_i32(npc->ai[2]);
    npc->frame.w = 32;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
