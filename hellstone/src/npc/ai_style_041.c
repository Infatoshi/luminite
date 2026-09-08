/* Exact port of the inline aiStyle 41 body (herplings and derplings).
 * Oracle: NPC.cs 21068-21286. Census ai_styles.json style=41.
 * Types: 174 Herpling, 177 Derpling, 378 Fiery Island.
 * Fixtures reach 174 ground/jump/air/land/wall and 177 hop.
 * Type 378 dust, explode, and FindFrame stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style41_types[] = {
    174, 177, 378
};

int tr_npc_style41_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style41_types) / sizeof(k_style41_types[0]); i++) {
        if (k_style41_types[i] == type)
            return 1;
    }
    return 0;
}

static const tr_tick_player_t *player_at(const tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

int tr_npc_ai_style_041(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    const tr_tick_player_t *pl;
    int rc;
    float num636;
    float num637;
    float num638;
    float num639;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_041 has no sim");

    type = npc->type;
    if (!tr_npc_style41_supported_type(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=41 NPC.cs 21068",
                                (int)type);
    }

    /* NPC.cs 21070-21071. */
    if (npc->ai[2] > 1.0f)
        npc->ai[2] -= 1.0f;

    /* NPC.cs 21073-21078. */
    if (npc->ai[2] == 0.0f) {
        npc->ai[0] = -100.0f;
        npc->ai[2] = 1.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
    }

    /* NPC.cs 21080-21148. Type 378 dust, explode, and proximity fuse. */
    if (type == 378) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_041 type 378 NPC.cs 21080");
    }

    /* NPC.cs 21150-21172. Wet hop for type 174. Type 177 skips it. */
    if (npc->wet && type != 177) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_041 wet hop NPC.cs 21150");
    }

    if (npc->velocity.y == 0.0f) {
        /* NPC.cs 21174-21256. Ground hop timer and jump. */
        if (npc->ai[3] == npc->position.x) {
            npc->direction *= -1;
            npc->ai[2] = 300.0f;
        }

        npc->ai[3] = 0.0f;
        npc->velocity.x *= 0.8f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;

        if (type == 177)
            npc->ai[0] += 2.0f;
        else
            npc->ai[0] += 5.0f;

        pl = player_at(sim, npc->target);
        if (!pl) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_041 ground target NPC.cs 21191");
        }
        cx = npc->position.x + (float)npc->width * 0.5f;
        cy = npc->position.y + (float)npc->height * 0.5f;
        num636 = pl->position.x + (float)pl->width * 0.5f - cx;
        num637 = pl->position.y + (float)pl->height * 0.5f - cy;
        num638 = (float)sqrt((double)(num636 * num636 + num637 * num637));
        num639 = 400.0f / num638;
        num639 = (type != 177) ? (num639 * 10.0f) : (num639 * 5.0f);
        if (num639 > 30.0f)
            num639 = 30.0f;

        npc->ai[0] += (float)tr_f32_to_i32(num639);
        if (npc->ai[0] >= 0.0f) {
            npc->net_update = 1;
            if (npc->ai[2] == 1.0f) {
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }

            if (type == 177) {
                if (npc->ai[1] == 2.0f) {
                    npc->velocity.y = -11.5f;
                    npc->velocity.x += 2.0f * (float)npc->direction;
                    if (num638 < 350.0f && num638 > 200.0f)
                        npc->velocity.x += (float)npc->direction;
                    npc->ai[0] = -200.0f;
                    npc->ai[1] = 0.0f;
                    npc->ai[3] = npc->position.x;
                } else {
                    npc->velocity.y = -7.5f;
                    npc->velocity.x += (float)(4 * npc->direction);
                    if (num638 < 350.0f && num638 > 200.0f)
                        npc->velocity.x += (float)npc->direction;
                    npc->ai[0] = -120.0f;
                    npc->ai[1] += 1.0f;
                }
            } else {
                /* Type 378 PlaySound is presentation. NPC.cs 21227-21228. */
                if (npc->ai[1] == 3.0f) {
                    npc->velocity.y = -9.0f;
                    npc->velocity.x += (float)(3 * npc->direction);
                    if (num638 < 350.0f && num638 > 200.0f)
                        npc->velocity.x += (float)npc->direction;
                    npc->ai[0] = -200.0f;
                    npc->ai[1] = 0.0f;
                    npc->ai[3] = npc->position.x;
                } else {
                    npc->velocity.y = -5.0f;
                    npc->velocity.x += (float)(5 * npc->direction);
                    if (num638 < 350.0f && num638 > 200.0f)
                        npc->velocity.x += (float)npc->direction;
                    npc->ai[0] = -120.0f;
                    npc->ai[1] += 1.0f;
                }
            }
        } else if (npc->ai[0] >= -30.0f) {
            npc->ai_action = 1;
        }

        npc->sprite_direction = npc->direction;
    } else {
        /* NPC.cs 21257-21284. Airborne steering. */
        if (npc->target >= 255)
            return TR_TICK_OK;

        pl = player_at(sim, npc->target);
        if (!pl) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_041 air target NPC.cs 21261");
        }

        if (type == 177) {
            int flag33 = 0;
            if (npc->position.y + (float)npc->height < pl->position.y
                && npc->position.x + (float)npc->width > pl->position.x
                && npc->position.x < pl->position.x + (float)pl->width) {
                flag33 = 1;
                npc->velocity.x *= 0.92f;
                if (npc->velocity.y < 0.0f) {
                    npc->velocity.y *= 0.9f;
                    npc->velocity.y += 0.1f;
                }
            }

            if (!flag33 && ((npc->direction == 1 && npc->velocity.x < 4.0f)
                            || (npc->direction == -1 && npc->velocity.x > -4.0f))) {
                if ((npc->direction == -1 && (double)npc->velocity.x < 0.1)
                    || (npc->direction == 1 && (double)npc->velocity.x > -0.1))
                    npc->velocity.x += 0.2f * (float)npc->direction;
                else
                    npc->velocity.x *= 0.93f;
            }
        } else if ((npc->direction == 1 && npc->velocity.x < 3.0f)
                   || (npc->direction == -1 && npc->velocity.x > -3.0f)) {
            if ((npc->direction == -1 && (double)npc->velocity.x < 0.1)
                || (npc->direction == 1 && (double)npc->velocity.x > -0.1))
                npc->velocity.x += 0.2f * (float)npc->direction;
            else
                npc->velocity.x *= 0.93f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style41(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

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
    switch (type) {
    case 174:
        /* VanillaFindFrame type 174. NPC.cs 55582-55605. */
        if (npc->is_a_bestiary_icon_dummy) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type 174 dummy NPC.cs 55583");
        }
        if (npc->velocity.y == 0.0f)
            npc->frame.y = 0;
        else if ((double)npc->velocity.y < -1.5)
            npc->frame.y = num;
        else if ((double)npc->velocity.y > 1.5)
            npc->frame.y = num * 3;
        else
            npc->frame.y = num * 2;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 177:
        /* VanillaFindFrame type 177. NPC.cs 55606-55624. */
        if (npc->velocity.y == 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter >= 10.0) {
                npc->frame_counter = 30.0;
                npc->frame.y = 0;
            } else {
                npc->frame.y = num;
            }
        } else if (npc->velocity.y < 0.0f) {
            npc->frame.y = num * 2;
        } else {
            npc->frame_counter = 0.0;
            npc->frame.y = num * 2;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 378:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type 378 NPC.cs 53941");
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-41 type NPC.cs 55582");
    }
}
