/* Exact port of the inline aiStyle 10 body (cursed skulls).
 * Oracle: NPC.cs 14356-14473. Census ai_styles.json style=10.
 * Types 34 Cursed Skull and 289 Giant Cursed Skull.
 * Type 289 projectile fire (NPC.cs 14457) stays fail-closed until a fixture
 * reaches ai[3] != 0. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"

#include <math.h>

static const int32_t k_style10_types[] = {
    34, 289
};

int tr_npc_style10_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style10_types) / sizeof(k_style10_types[0]); i++) {
        if (k_style10_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_npc_ai_style_010(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    const tr_tick_player_t *pl;
    float num138;
    float num139;
    float vector18_x;
    float vector18_y;
    float num140;
    float num141;
    float num142;
    float num143;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_010 has no sim");

    type = npc->type;
    if (!tr_npc_style10_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=10 NPC.cs 14357",
                                (int)type);

    /* NPC.cs 14358-14360. */
    num138 = 1.0f;
    num139 = 0.011f;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];

    /* NPC.cs 14361-14366. */
    vector18_x = npc->position.x + (float)npc->width * 0.5f;
    vector18_y = npc->position.y + (float)npc->height * 0.5f;
    num140 = pl->position.x + (float)(pl->width / 2) - vector18_x;
    num141 = pl->position.y + (float)(pl->height / 2) - vector18_y;
    num142 = (float)sqrt((double)(num140 * num140 + num141 * num141));
    num143 = num142;
    npc->ai[1] += 1.0f;
    if (npc->ai[1] > 600.0f) {
        num139 *= 8.0f;
        num138 = 4.0f;
        if (npc->ai[1] > 650.0f)
            npc->ai[1] = 0.0f;
    } else if (num143 < 250.0f) {
        npc->ai[0] += 0.9f;
        if (npc->ai[0] > 0.0f)
            npc->velocity.y += 0.019f;
        else
            npc->velocity.y -= 0.019f;

        if (npc->ai[0] < -100.0f || npc->ai[0] > 100.0f)
            npc->velocity.x += 0.019f;
        else
            npc->velocity.x -= 0.019f;

        if (npc->ai[0] > 200.0f)
            npc->ai[0] = -200.0f;
    }

    /* NPC.cs 14389-14400. Distance bands pick per-range speed/accel. */
    if (num143 > 350.0f) {
        num138 = 5.0f;
        num139 = 0.3f;
    } else if (num143 > 300.0f) {
        num138 = 3.0f;
        num139 = 0.2f;
    } else if (num143 > 250.0f) {
        num138 = 1.5f;
        num139 = 0.1f;
    }

    num142 = num138 / num142;
    num140 *= num142;
    num141 *= num142;
    if (pl->dead) {
        num140 = (float)npc->direction * num138 / 2.0f;
        num141 = (0.0f - num138) / 2.0f;
    }

    if (npc->velocity.x < num140)
        npc->velocity.x += num139;
    else if (npc->velocity.x > num140)
        npc->velocity.x -= num139;

    if (npc->velocity.y < num141)
        npc->velocity.y += num139;
    else if (npc->velocity.y > num141)
        npc->velocity.y -= num139;

    if (num140 > 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)num141, (double)num140);
    }
    if (num140 < 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = (float)atan2((double)num141, (double)num140) + 3.14f;
    }

    if (type != 289)
        return TR_TICK_OK;

    /* Giant Cursed Skull extra. NPC.cs 14433-14472. */
    if (npc->just_hit) {
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
    }

    vector18_x = npc->position.x + (float)npc->width * 0.5f;
    vector18_y = npc->position.y + (float)npc->height * 0.5f;
    num140 = pl->position.x + (float)(pl->width / 2) - vector18_x;
    num141 = pl->position.y + (float)(pl->height / 2) - vector18_y;
    num142 = (float)sqrt((double)(num140 * num140 + num141 * num141));
    if (num142 <= 500.0f) {
        npc->ai[2] += 1.0f;
        if (npc->ai[3] == 0.0f) {
            if (npc->ai[2] > 120.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = 1.0f;
                npc->net_update = 1;
            }
            return TR_TICK_OK;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_010 type 289 projectile NPC.cs 14454");
    }
    npc->ai[2] = 0.0f;
    npc->ai[3] = 0.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style10(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type == 34) {
        /* VanillaFindFrame type 34. NPC.cs 58515-58523. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y >= num * count)
            npc->frame.y = 0;
    } else if (type == 289) {
        /* VanillaFindFrame type 289. NPC.cs 55202-55218. */
        npc->frame_counter += 1.0;
        if (npc->frame_counter < 4.0) {
            npc->frame.y = 0;
        } else if (npc->frame_counter < 8.0) {
            npc->frame.y = num;
        } else {
            npc->frame.y = num * 2;
            npc->frame_counter = 0.0;
            if (npc->frame_counter > 12.0)
                npc->frame_counter = 0.0;
        }
        if (npc->ai[3] == 1.0f)
            npc->frame.y += num * 3;
    } else {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-10 type NPC.cs 58515");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
