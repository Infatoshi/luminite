/* Exact port of the inline aiStyle 53 body (Plantera tentacle).
 * Oracle: NPC.cs 23025-23130. Census ai_styles.json style=53 type 264.
 * Parent index is NPC.plantBoss, with ai[3] as an optional hook override.
 * StrikeNPCNoInteraction when plantBoss < 0 stays fail-closed. FindFrame
 * type 264 is NPC.cs 55391-55399. IdleSounds has no type-264 roll. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style53_types[] = {
    264
};

int tr_npc_style53_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style53_types) / sizeof(k_style53_types[0]); i++) {
        if (k_style53_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. Classic fixtures are game_mode 0. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

int tr_npc_ai_style_053(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t plant_i;
    int32_t num826;
    tr_tick_npc_t *plant;
    tr_tick_npc_t *anchor;
    float num827;
    float num828;
    float num829;
    float num830;
    float num831;
    float num832;
    float num833;
    float num834;
    float num835;
    float num836;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_053 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_053 has no checkpoint");
    if (!tr_npc_style53_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=53 NPC.cs 23025",
                                (int)npc->type);

    /* NPC.cs 23026-23031. */
    if (sim->world.get_good_world) {
        if (tr_rng_next_max(&sim->main_rand, 10, 23027u) == 0)
            npc->reflects_projectiles = 1;
        else
            npc->reflects_projectiles = 0;
    }

    /* NPC.cs 23033-23037. */
    if (sim->world.npc_plant_boss < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_053 plantBoss<0 StrikeNPCNoInteraction NPC.cs 23033");

    /* NPC.cs 23039-23041. */
    num826 = sim->world.npc_plant_boss;
    if (npc->ai[3] > 0.0f)
        num826 = tr_f32_to_i32(npc->ai[3]) - 1;

    /* NPC.cs 23043-23050. netMode 0/2 run the timer. */
    if (sim->world.net_mode != 1) {
        npc->local_ai[0] -= 1.0f;
        if (npc->local_ai[0] <= 0.0f) {
            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand,
                                                        120, 480, 23046u);
            npc->ai[0] = (float)tr_rng_next_range(&sim->main_rand,
                                                  -100, 101, 23047u);
            npc->ai[1] = (float)tr_rng_next_range(&sim->main_rand,
                                                  -100, 101, 23048u);
            npc->net_update = 1;
        }
    }

    /* NPC.cs 23053. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 23054-23069. Range and accel read plantBoss, not num826. */
    plant_i = sim->world.npc_plant_boss;
    if (plant_i < 0 || plant_i >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_053 plantBoss %d NPC.cs 23056", (int)plant_i);
    plant = &sim->npcs[plant_i];
    num827 = 0.2f;
    num828 = 200.0f;
    if ((double)plant->life < (double)plant->life_max * 0.25)
        num828 += 100.0f;
    if ((double)plant->life < (double)plant->life_max * 0.1)
        num828 += 100.0f;
    if (expert_mode(sim)) {
        num829 = 1.0f - (float)npc->life / (float)npc->life_max;
        num828 += num829 * 300.0f;
        num827 += 0.3f;
    }
    if (sim->world.get_good_world)
        num827 += 4.0f;

    /* NPC.cs 23071-23074. */
    if (num826 < 0 || num826 >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_053 parent index %d NPC.cs 23071", (int)num826);
    anchor = &sim->npcs[num826];
    if (!anchor->active || sim->world.npc_plant_boss < 0) {
        npc->active = 0;
        return TR_TICK_OK;
    }

    /* NPC.cs 23076-23119. */
    num830 = anchor->position.x + (float)(anchor->width / 2);
    num831 = anchor->position.y + (float)(anchor->height / 2);
    num832 = num830 + npc->ai[0];
    num833 = num831 + npc->ai[1];
    num834 = num832 - num830;
    num835 = num833 - num831;
    num836 = (float)sqrt((double)(num834 * num834 + num835 * num835));
    num836 = num828 / num836;
    num834 *= num836;
    num835 *= num836;
    if (npc->position.x < num830 + num834) {
        npc->velocity.x += num827;
        if (npc->velocity.x < 0.0f && num834 > 0.0f)
            npc->velocity.x *= 0.9f;
    } else if (npc->position.x > num830 + num834) {
        npc->velocity.x -= num827;
        if (npc->velocity.x > 0.0f && num834 < 0.0f)
            npc->velocity.x *= 0.9f;
    }
    if (npc->position.y < num831 + num835) {
        npc->velocity.y += num827;
        if (npc->velocity.y < 0.0f && num835 > 0.0f)
            npc->velocity.y *= 0.9f;
    } else if (npc->position.y > num831 + num835) {
        npc->velocity.y -= num827;
        if (npc->velocity.y > 0.0f && num835 < 0.0f)
            npc->velocity.y *= 0.9f;
    }
    if (npc->velocity.x > 8.0f)
        npc->velocity.x = 8.0f;
    if (npc->velocity.x < -8.0f)
        npc->velocity.x = -8.0f;
    if (npc->velocity.y > 8.0f)
        npc->velocity.y = 8.0f;
    if (npc->velocity.y < -8.0f)
        npc->velocity.y = -8.0f;

    /* NPC.cs 23121-23129. Two separate ifs; num834 == 0 leaves rotation. */
    if (num834 > 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = (float)atan2((double)num835, (double)num834);
    }
    if (num834 < 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)num835, (double)num834) + 3.14f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style53(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t frames;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 264 (shared with 250, 268). NPC.cs 55391-55399. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style53_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-53 type NPC.cs 55391");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->type >= 0 && npc->type < 688)
        frames = sim->world.npc_frame_count[npc->type];
    else
        frames = 1;
    if (npc->frame.y >= num * frames)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
