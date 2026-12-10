/* Exact port of NPC.AI_125_ClumsySlimeBalloon.
 * Oracle: NPC.cs 32042-32044 / 32053-32157. Census type 686.
 * FindFrame has no VanillaFindFrame case for 686, so the body is the
 * dedServ netOffset no-op. NPC.cs 50535-50547 and 58637-58685.
 * Pop (wet / collideX / upward collideY) calls HitEffect Transform(680)
 * and stays fail-closed until a fixture starts with those flags set. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style125_types[] = {
    686
};

int tr_npc_style125_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style125_types) / sizeof(k_style125_types[0]); i++) {
        if (k_style125_types[i] == type)
            return 1;
    }
    return 0;
}

static int math_sign_f32(float v)
{
    /* Math.Sign(float). */
    if (v < 0.0f)
        return -1;
    if (v > 0.0f)
        return 1;
    return 0;
}

static float vec2_len(float x, float y)
{
    /* FNA Vector2.Length. */
    return (float)sqrt((double)((x * x) + (y * y)));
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int player_can_hit(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl)
{
    tr_collision_query_t cq;
    fill_can_hit(sim, &cq);
    /* Collision.CanHit(position, width, height, player.position, ...).
     * NPC.cs 32128. */
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

int tr_npc_ai_style_125(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    float num;
    int32_t num2;
    float zero_x;
    float zero_y;
    int invalid;
    tr_tick_player_t *pl;
    int32_t ti;
    float num4;
    int32_t num5;
    int32_t num6;
    int flag;
    int32_t num7;
    int flag2;
    int32_t i;
    const tr_world_t *w;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_125 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_125 has no checkpoint");

    if (!tr_npc_style125_supported_type(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=125 NPC.cs 32053",
                                (int)npc->type);
    }

    w = &sim->ck->world;

    /* NPC.cs 32055-32059. */
    if (npc->local_ai[0] == 0.0f && sim->world.net_mode != 1) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->local_ai[0] = 1.0f;
        npc->net_update = 1;
    }

    /* NPC.cs 32061-32062. */
    npc->sprite_direction = npc->direction;
    npc->rotation = npc->velocity.x * 0.05f;

    /* GetTargetData. NPC.cs 32063 / 983-991. */
    ti = npc->target;
    invalid = 1;
    pl = NULL;
    if (ti >= 300 && ti < 500 && tr_npc_sets_uses_new_targetting(npc->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_125 NPC target NPC.cs 988");
    }
    if (ti >= 0 && ti < 255) {
        pl = player_at(sim, ti);
        if (pl && pl->active && !pl->dead && !pl->ghost)
            invalid = 0;
    }

    /* NPC.cs 32064-32075. */
    num = INFINITY;
    num2 = 0;
    zero_x = 0.0f;
    zero_y = 0.0f;
    if (!invalid) {
        /* NPCAimedTarget.Center is Position + Size/2f. NPCAimedTarget.cs 17. */
        zero_x = (pl->position.x + (float)pl->width * 0.5f)
            - (npc->position.x + (float)(npc->width / 2));
        zero_y = (pl->position.y + (float)pl->height * 0.5f)
            - (npc->position.y + (float)npc->height);
        if (zero_y < 0.0f)
            num2 = tr_f32_to_i32(zero_y) / -16;
        num = vec2_len(zero_x, zero_y);
        if (npc->direction != math_sign_f32(zero_x))
            num2 = 0;
    }

    /* NPC.cs 32077-32088. Type 686 has noTileCollide, so first-tick fixtures
     * keep wet/collideX/collideY false. HitEffect Transform(680) is closed. */
    if (npc->wet || npc->collide_x
        || (npc->collide_y && npc->old_velocity.y < 0.0f)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_125 pop HitEffect Transform NPC.cs 32077");
    }

    /* NPC.cs 32091-32094. */
    if (npc->collide_y) {
        npc->velocity.y = (npc->old_velocity.y > 0.0f) ? 1.0f : -1.0f;
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* NPC.cs 32096-32108. */
    num4 = 3.0f + fabsf(sim->world.wind_speed_target) * 2.0f;
    if (math_sign_f32(npc->velocity.x) != npc->direction
        || fabsf(npc->velocity.x) < num4) {
        npc->velocity.x += (float)npc->direction * 0.04f;
        if (npc->velocity.x * (float)npc->direction < 0.0f) {
            if (fabsf(npc->velocity.x) > num4)
                npc->velocity.x += (float)npc->direction * 0.15f;
            else
                npc->velocity.x += (float)npc->direction * 0.1f;
        } else if (fabsf(npc->velocity.x) > num4) {
            npc->velocity.x = (float)npc->direction * num4;
        }
    }

    /* NPC.cs 32110-32126. Tilemap OOB throws. Tilemap.cs 15-16. */
    num5 = tr_f32_to_i32((npc->position.x + (float)(npc->width / 2)) / 16.0f)
        + npc->direction;
    num6 = tr_f32_to_i32((npc->position.y + (float)npc->height) / 16.0f);
    flag = 1;
    num7 = 8 + num2;
    flag2 = 0;
    for (i = num6; i < num6 + num7; i++) {
        int32_t t;
        int solid;

        if (!tile_in(w, num5, i)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_125 tile OOB NPC.cs 32116");
        }
        t = (int32_t)tile_type_at(w, num5, i);
        solid = main_tile_solid(sim, t);
        if (solid < 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_125 tileSolid type NPC.cs 32119");
        }
        if ((tile_nactive(w, num5, i) && solid) || tile_liquid(w, num5, i) > 0) {
            if (i < num6 + 5 + num2)
                flag2 = 1;
            flag = 0;
            break;
        }
    }

    /* NPC.cs 32128-32156. */
    if (num < 400.0f && !invalid && player_can_hit(sim, npc, pl)) {
        float num8 = 2.0f;
        float num9 = 0.035f;
        float npc_y = npc->position.y + (float)(npc->height / 2)
            + (float)(npc->height / 4);
        float pl_y = pl->position.y + (float)(pl->height / 4);
        if (npc_y > pl_y && npc->velocity.y > 0.0f - num8) {
            npc->velocity.y -= num9;
            if (npc->velocity.y > 0.0f)
                npc->velocity.y -= num9;
        } else if (npc_y < pl_y && npc->velocity.y < num8) {
            npc->velocity.y += num9;
            if (npc->velocity.y < 0.0f)
                npc->velocity.y += num9;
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
    return TR_TICK_OK;
}

int tr_npc_find_frame_style125(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 686 has no VanillaFindFrame case. NPC.cs 58637-58685. */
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
    if (!tr_npc_style125_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-125 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
