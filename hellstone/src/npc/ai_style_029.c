/* Exact port of the inline aiStyle 29 body (The Hungry).
 * Oracle: NPC.cs 18043-18197. Census ai_styles.json style=29.
 * Type 115 The Hungry. Fixtures reach the no-wall despawn, tether lunge,
 * opposite-side rotation, and spring-back. Expert, enrage, and
 * GetAttackDamage_ScaledByStrength stay fail-closed until a fixture hits them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style29_types[] = {
    115
};

int tr_npc_style29_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style29_types) / sizeof(k_style29_types[0]); i++) {
        if (k_style29_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static tr_tick_npc_t *npc_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_NPC_CAP)
        return NULL;
    if (i >= sim->npc_count)
        return NULL;
    return &sim->npcs[i];
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    if (i >= sim->player_count)
        return NULL;
    return &sim->players[i];
}

int tr_npc_find_frame_style29(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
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
    if (npc->type != 115) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-29 type NPC.cs 56860");
    }
    /* VanillaFindFrame type 115. NPC.cs 56860-56872. */
    npc->frame_counter += 1.0;
    if (npc->frame_counter < 3.0)
        npc->frame.y = 0;
    else if (npc->frame_counter < 6.0)
        npc->frame.y = num;
    else if (npc->frame_counter < 12.0)
        npc->frame.y = num * 2;
    else if (npc->frame_counter < 15.0)
        npc->frame.y = num;
    if (npc->frame_counter == 15.0)
        npc->frame_counter = 0.0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_029(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t wof_i;
    tr_tick_npc_t *wall;
    tr_tick_player_t *pl;
    int rc;
    float num401;
    float num402;
    int32_t num403;
    float num404;
    float y3;
    float num405;
    float num406;
    float num407;
    float num408;
    float num409;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_029 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_029 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style29_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=29 NPC.cs 18043",
                                (int)type);

    /* NPC.cs 18044-18045. justHit starts the spring-back timer. */
    if (npc->just_hit)
        npc->ai[1] = 10.0f;

    /* NPC.cs 18047-18050. No Wall of Flesh: despawn and leave VanillaAI. */
    if (sim->world.wof_npc_index < 0) {
        npc->active = 0;
        return TR_TICK_OK;
    }

    wof_i = sim->world.wof_npc_index;
    wall = npc_at(sim, wof_i);
    if (!wall)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_029 wofNPCIndex NPC.cs 18057");

    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    /* NPC.cs 18053-18056. Classic full-health Wall keeps damage at defDamage. */
    num401 = 0.1f;
    num402 = 300.0f;
    npc->damage = npc->def_damage;
    num403 = 0;
    if ((double)wall->life < (double)wall->life_max * 0.5) {
        num403 = 60;
        npc->defense = 30;
        if (!expert_mode(sim))
            num402 = 700.0f;
        else
            num401 += 0.066f;
    } else if ((double)wall->life < (double)wall->life_max * 0.75) {
        num403 = 45;
        npc->defense = 20;
        if (!expert_mode(sim))
            num402 = 500.0f;
        else
            num401 += 0.033f;
    }

    /* GetAttackDamage_ScaledByStrength. NPC.cs 1168 / 18075.
     * (critters lane). */
    if (num403 > 0) /* classic EnemyDamageMultiplier 1 (strip 0081). */
        npc->damage = tr_f32_to_i32((float)num403 * tr_npc_enemy_damage_multiplier(sim) * npc->strength_multiplier);

    if (expert_mode(sim)) {
        /* NPC.cs 18077-18095. */
        npc->defense = npc->def_defense;
        if (npc->who_am_i % 4 == 0)
            num402 *= 1.75f;
        if (npc->who_am_i % 4 == 1)
            num402 *= 1.5f;
        if (npc->who_am_i % 4 == 2)
            num402 *= 1.25f;
        if (npc->who_am_i % 3 == 0)
            num402 *= 1.5f;
        if (npc->who_am_i % 3 == 1)
            num402 *= 1.25f;
        num402 *= 0.75f;
    }

    /* NPC.cs 18097-18100. Tether X is the Wall center; Y is the draw-area lerp. */
    num404 = wall->position.x + (float)(wall->width / 2);
    y3 = wall->position.y;
    num405 = (float)(sim->world.wof_draw_area_bottom - sim->world.wof_draw_area_top);
    y3 = (float)sim->world.wof_draw_area_top + num405 * npc->ai[0];
    npc->ai[2] += 1.0f;
    if (npc->ai[2] > 100.0f) {
        num402 = (float)tr_f32_to_i32(num402 * 1.3f);
        if (npc->ai[2] > 200.0f)
            npc->ai[2] = 0.0f;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_029 target NPC.cs 18109");

    /* NPC.cs 18109-18111. Offset from tether to the player, minus Hungry half-size. */
    num406 = pl->position.x + (float)(pl->width / 2) - (float)(npc->width / 2) - num404;
    num407 = pl->position.y + (float)(pl->height / 2) - (float)(npc->height / 2) - y3;
    num408 = (float)sqrt((double)(num406 * num406 + num407 * num407));
    if (npc->ai[1] == 0.0f) {
        /* NPC.cs 18113-18177. Lunge: clamp the aim vector, then spring the velocity. */
        if (num408 > num402) {
            num408 = num402 / num408;
            num406 *= num408;
            num407 *= num408;
        }

        if (npc->position.x < num404 + num406) {
            npc->velocity.x += num401;
            if (npc->velocity.x < 0.0f && num406 > 0.0f)
                npc->velocity.x += num401 * 2.5f;
        } else if (npc->position.x > num404 + num406) {
            npc->velocity.x -= num401;
            if (npc->velocity.x > 0.0f && num406 < 0.0f)
                npc->velocity.x -= num401 * 2.5f;
        }

        if (npc->position.y < y3 + num407) {
            npc->velocity.y += num401;
            if (npc->velocity.y < 0.0f && num407 > 0.0f)
                npc->velocity.y += num401 * 2.5f;
        } else if (npc->position.y > y3 + num407) {
            npc->velocity.y -= num401;
            if (npc->velocity.y > 0.0f && num407 < 0.0f)
                npc->velocity.y -= num401 * 2.5f;
        }

        num409 = 4.0f;
        if (expert_mode(sim) && sim->world.wof_npc_index >= 0) {
            /* NPC.cs 18142-18164. num411 is life / lifeMax in int division. */
            const tr_tick_npc_t *wof = &sim->npcs[sim->world.wof_npc_index];
            float num410 = 1.5f;
            float num411 = (float)(wof->life / wof->life_max);
            float hcx = npc->position.x + (float)(npc->width / 2);
            float wcx = wof->position.x + (float)(wof->width / 2);

            if ((double)num411 < 0.75)
                num410 += 0.7f;
            if ((double)num411 < 0.5)
                num410 += 0.7f;
            if ((double)num411 < 0.25)
                num410 += 0.9f;
            if ((double)num411 < 0.1)
                num410 += 0.9f;
            num410 *= 1.25f;
            num410 += 0.3f;
            num409 += num410 * 0.35f;
            if (hcx < wcx && wof->velocity.x > 0.0f)
                num409 += 6.0f;
            if (hcx > wcx && wof->velocity.x < 0.0f)
                num409 += 6.0f;
        }

        if (npc->velocity.x > num409)
            npc->velocity.x = num409;
        if (npc->velocity.x < 0.0f - num409)
            npc->velocity.x = 0.0f - num409;
        if (npc->velocity.y > num409)
            npc->velocity.y = num409;
        if (npc->velocity.y < 0.0f - num409)
            npc->velocity.y = 0.0f - num409;
    } else if (npc->ai[1] > 0.0f) {
        /* NPC.cs 18179-18181. Spring-back: count the justHit timer down. */
        npc->ai[1] -= 1.0f;
    } else {
        npc->ai[1] = 0.0f;
    }

    /* NPC.cs 18186-18194. Face the aim vector. num406 == 0 leaves rotation. */
    if (num406 > 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = (float)atan2((double)num407, (double)num406);
    }
    if (num406 < 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)num407, (double)num406) + 3.14f;
    }

    /* NPC.cs 18196. */
    return tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16,
                        (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16, 0.3f, 0.2f, 0.1f);
}
