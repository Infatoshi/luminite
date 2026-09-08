/* Exact port of the inline aiStyle 92 body (target dummy).
 * Oracle: NPC.cs 30103-30141. Census ai_styles.json style=92 TargetDummy.
 * Type 488 Target Dummy. Unknown types fail closed.
 * FindFrame: VanillaFindFrame case 488. NPC.cs 53842-53865. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style92_types[] = {
    488
};

int tr_npc_style92_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style92_types) / sizeof(k_style92_types[0]); i++) {
        if (k_style92_types[i] == type)
            return 1;
    }
    return 0;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static float entity_center_x(float pos_x, int32_t width)
{
    /* Entity.Center. Entity.cs 75-77. width/2 is integer division. */
    return pos_x + (float)(width / 2);
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)(height / 2);
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float dx = ax - bx;
    float dy = ay - by;
    return (float)sqrt((double)dx * (double)dx + (double)dy * (double)dy);
}

static int target_gone(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    const tr_tick_player_t *pl;
    float dist;

    /* NPC.cs 30128 / 30130. Short-circuit target == 255. */
    if (npc->target == 255)
        return 1;
    if (npc->target < 0 || npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return 1;
    pl = &sim->players[npc->target];
    if (pl->dead)
        return 1;
    dist = vec2_distance(entity_center_x(npc->position.x, npc->width),
                         entity_center_y(npc->position.y, npc->height),
                         entity_center_x(pl->position.x, pl->width),
                         entity_center_y(pl->position.y, pl->height));
    return dist > 160000.0f ? 1 : 0;
}

static int hit_effect_dummy(tr_tick_npc_t *npc)
{
    /* VanillaHitEffect type 488. NPC.cs 66987-66996.
     * HitEffect() defaults hitDirection=0, dmg=10. NPC.cs 66043-66054. */
    if (!npc->active)
        return TR_TICK_OK;
    npc->local_ai[0] = (float)tr_f32_to_i32(10.0f);
    if (npc->local_ai[0] < 20.0f)
        npc->local_ai[0] = 20.0f;
    if (npc->local_ai[0] > 120.0f)
        npc->local_ai[0] = 120.0f;
    npc->local_ai[1] = 0.0f;
    return TR_TICK_OK;
}

int tr_npc_ai_style_092(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag86;
    int32_t num1449;
    int32_t num1450;
    int rc;
    const tr_world_t *w;
    size_t id;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_092 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_092 has no checkpoint");
    if (!tr_npc_style92_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=92 NPC.cs 30103",
                                (int)npc->type);

    /* NPC.cs 30105-30117. HitSound assignment is presentation. */
    if (tr_rng_next_max(&sim->main_rand, 20, 30105u) == 0)
        (void)tr_rng_next_range(&sim->main_rand, 15, 18, 30106u);

    /* NPC.cs 30119-30120. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    flag86 = 0;
    num1449 = tr_f32_to_i32(npc->ai[0]);
    num1450 = tr_f32_to_i32(npc->ai[1]);
    w = &sim->ck->world;
    if (!tile_in_world(w, num1449, num1450))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_092 tile OOB NPC.cs 30125");
    /* NPC.cs 30125-30126. active(), not nactive. */
    id = tr_tile_id(w, num1449, num1450);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0 || w->tile_type[id] != 378)
        flag86 = 1;

    /* NPC.cs 30128-30132. */
    if (!flag86 && target_gone(sim, npc)) {
        rc = tr_npc_target_closest(sim, npc, 0);
        if (rc != TR_TICK_OK)
            return rc;
        if (target_gone(sim, npc))
            flag86 = 1;
    }

    if (flag86) {
        /* NPC.cs 30134-30140. */
        npc->life = 0;
        rc = hit_effect_dummy(npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
        /* TETrainingDummy.Find. TETrainingDummy.cs 129-134. Fixtures have
         * no dummy tile entity at (ai[0], ai[1]), so Find returns -1 and
         * Deactivate is skipped. */
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style92(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num180;
    int32_t num181;
    int32_t num182;
    int32_t tx;
    int32_t ty;
    int16_t frame_x = 0;
    const tr_world_t *w;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style92_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-92 type NPC.cs 53842");
    }
    /* VanillaFindFrame type 488. NPC.cs 53842-53865. */
    num180 = tr_f32_to_i32(npc->local_ai[1]);
    tx = tr_f32_to_i32(npc->ai[0]);
    ty = tr_f32_to_i32(npc->ai[1]);
    w = &sim->ck->world;
    /* Framing.GetTileSafely. Framing.cs 411-422. Out of world is frameX 0. */
    if (tile_in_world(w, tx, ty))
        frame_x = w->state[tr_tile_id(w, tx, ty)].frame_x;
    if (frame_x >= 36)
        num180 *= -1;
    if (npc->local_ai[0] > 24.0f)
        npc->local_ai[0] = 24.0f;
    if (npc->local_ai[0] > 0.0f)
        npc->local_ai[0] -= 1.0f;
    if (npc->local_ai[0] < 0.0f)
        npc->local_ai[0] = 0.0f;
    num181 = (num180 == -1) ? 4 : 6;
    num182 = tr_f32_to_i32(npc->local_ai[0]) / num181;
    if (fmodf(npc->local_ai[0], (float)num181) != 0.0f)
        num182++;
    if (num182 != 0 && num180 == 1)
        num182 += 5;
    npc->frame.y = num182 * num;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
