/* Exact port of the inline aiStyle 33 body (Prime Saw).
 * Oracle: NPC.cs 19471-19718. Census ai_styles.json style=33.
 * Type 129 Prime Saw. Unknown types fail closed.
 * Fixtures reach the limb anchored on a live Skeletron Prime head
 * (aiStyle 32), a reach tick toward the player, the player on the
 * other side, the ai[2]==1 dash, and the ai[2]==2 recoil. Parent-dead
 * HitEffect, EncourageDespawn, and unreached ai[2] arms stay
 * fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style33_types[] = {
    129
};

int tr_npc_style33_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style33_types) / sizeof(k_style33_types[0]); i++) {
        if (k_style33_types[i] == type)
            return 1;
    }
    return 0;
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

/* Missing player slot matches a default Player at the origin. */
static void player_xywh(tr_tick_sim_t *sim, int32_t ti,
                        float *px, float *py, int32_t *pw, int32_t *ph)
{
    tr_tick_player_t *pl;

    pl = player_at(sim, ti);
    if (!pl) {
        *px = 0.0f;
        *py = 0.0f;
        *pw = 20;
        *ph = 42;
        return;
    }
    *px = pl->position.x;
    *py = pl->position.y;
    *pw = pl->width;
    *ph = pl->height;
}

int tr_npc_ai_style_033(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_npc_t *parent;
    tr_tick_player_t *pl;
    int32_t pi;
    int rc;
    float vector56_x;
    float vector56_y;
    float num515;
    float num516;
    float num517;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_033 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_033 has no checkpoint");
    if (!tr_npc_style33_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=33 NPC.cs 19471",
                                (int)npc->type);

    /* NPC.cs 19473-19476. Parent index is (int)ai[1]. */
    pi = tr_f32_to_i32(npc->ai[1]);
    parent = npc_at(sim, pi);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_033 parent slot NPC.cs 19474");

    vector56_x = npc->position.x + (float)npc->width * 0.5f;
    vector56_y = npc->position.y + (float)npc->height * 0.5f;
    num515 = parent->position.x + (float)(parent->width / 2)
        - 200.0f * npc->ai[0] - vector56_x;
    num516 = parent->position.y + 230.0f - vector56_y;
    num517 = (float)sqrt((double)(num515 * num515 + num516 * num516));
    if (npc->ai[2] != 99.0f) {
        if (num517 > 800.0f)
            npc->ai[2] = 99.0f;
    } else if (num517 < 400.0f) {
        npc->ai[2] = 0.0f;
    }

    /* NPC.cs 19485. */
    npc->sprite_direction = -tr_f32_to_i32(npc->ai[0]);

    /* NPC.cs 19486-19492. Parent-dead HitEffect stays fail-closed. */
    if (!parent->active || parent->ai_style != 32) {
        /* Parent gone (critters lane): netMode != 2 dies, and the update
         * carries on with the limb inactive. */
        npc->ai[2] += 10.0f;
        npc->life = -1;
        rc = tr_npc_combat_hit_effect(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        npc->active = 0;
    }

    if (npc->ai[2] == 99.0f) {
        /* NPC.cs 19495-19529. Return toward the head. */
        if (npc->position.y > parent->position.y) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y -= 0.1f;
            if (npc->velocity.y > 8.0f)
                npc->velocity.y = 8.0f;
        } else if (npc->position.y < parent->position.y) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.96f;
            npc->velocity.y += 0.1f;
            if (npc->velocity.y < -8.0f)
                npc->velocity.y = -8.0f;
        }
        if (npc->position.x + (float)(npc->width / 2)
            > parent->position.x + (float)(parent->width / 2)) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x -= 0.5f;
            if (npc->velocity.x > 12.0f)
                npc->velocity.x = 12.0f;
        }
        if (npc->position.x + (float)(npc->width / 2)
            < parent->position.x + (float)(parent->width / 2)) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.96f;
            npc->velocity.x += 0.5f;
            if (npc->velocity.x < -12.0f)
                npc->velocity.x = -12.0f;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 0.0f || npc->ai[2] == 3.0f) {
        float vector58_x;
        float vector58_y;
        float num521;
        float num522;

        /* NPC.cs 19532-19533. Head despawn phase. */
        if (parent->ai[1] == 3.0f) {
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        }

        if (parent->ai[1] != 0.0f) {
            float vector57_x;
            float vector57_y;
            float num518;
            float num519;
            float num520;

            /* NPC.cs 19535-19585. Reach toward the player. */
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (pl && pl->dead) {
                npc->velocity.y += 0.1f;
                if (npc->velocity.y > 16.0f)
                    npc->velocity.y = 16.0f;
            } else {
                float px;
                float py;
                int32_t pw;
                int32_t ph;

                player_xywh(sim, npc->target, &px, &py, &pw, &ph);
                vector57_x = npc->position.x + (float)npc->width * 0.5f;
                vector57_y = npc->position.y + (float)npc->height * 0.5f;
                num518 = px + (float)(pw / 2) - vector57_x;
                num519 = py + (float)(ph / 2) - vector57_y;
                num520 = (float)sqrt((double)(num518 * num518 + num519 * num519));
                num520 = 7.0f / num520;
                num518 *= num520;
                num519 *= num520;
                npc->rotation = (float)atan2((double)num519, (double)num518)
                    - 1.57f;
                if (npc->velocity.x > num518) {
                    if (npc->velocity.x > 0.0f)
                        npc->velocity.x *= 0.97f;
                    npc->velocity.x -= 0.05f;
                }
                if (npc->velocity.x < num518) {
                    if (npc->velocity.x < 0.0f)
                        npc->velocity.x *= 0.97f;
                    npc->velocity.x += 0.05f;
                }
                if (npc->velocity.y > num519) {
                    if (npc->velocity.y > 0.0f)
                        npc->velocity.y *= 0.97f;
                    npc->velocity.y -= 0.05f;
                }
                if (npc->velocity.y < num519) {
                    if (npc->velocity.y < 0.0f)
                        npc->velocity.y *= 0.97f;
                    npc->velocity.y += 0.05f;
                }
            }
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 600.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
        } else {
            /* NPC.cs 19587-19628. Hover / anchor relative to the head. */
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 300.0f) {
                npc->ai[2] += 1.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
            if (npc->position.y > parent->position.y + 320.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y -= 0.04f;
                if (npc->velocity.y > 3.0f)
                    npc->velocity.y = 3.0f;
            } else if (npc->position.y < parent->position.y + 260.0f) {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y += 0.04f;
                if (npc->velocity.y < -3.0f)
                    npc->velocity.y = -3.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2)) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x -= 0.3f;
                if (npc->velocity.x > 12.0f)
                    npc->velocity.x = 12.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2) - 250.0f) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.96f;
                npc->velocity.x += 0.3f;
                if (npc->velocity.x < -12.0f)
                    npc->velocity.x = -12.0f;
            }
        }

        /* NPC.cs 19631-19635. Rotation toward the parent offset. */
        vector58_x = npc->position.x + (float)npc->width * 0.5f;
        vector58_y = npc->position.y + (float)npc->height * 0.5f;
        num521 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector58_x;
        num522 = parent->position.y + 230.0f - vector58_y;
        (void)sqrt((double)(num521 * num521 + num522 * num522));
        npc->rotation = (float)atan2((double)num522, (double)num521) + 1.57f;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 1.0f) {
        float vector59_x;
        float vector59_y;
        float num524;
        float num525;
        float num526;
        float px;
        float py;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19637-19659. Rise, then dash at the player. */
        vector59_x = npc->position.x + (float)npc->width * 0.5f;
        vector59_y = npc->position.y + (float)npc->height * 0.5f;
        num524 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector59_x;
        num525 = parent->position.y + 230.0f - vector59_y;
        num526 = (float)sqrt((double)(num524 * num524 + num525 * num525));
        npc->rotation = (float)atan2((double)num525, (double)num524) + 1.57f;
        npc->velocity.x *= 0.95f;
        npc->velocity.y -= 0.1f;
        if (npc->velocity.y < -8.0f)
            npc->velocity.y = -8.0f;
        if (npc->position.y < parent->position.y - 200.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = 2.0f;
            vector59_x = npc->position.x + (float)npc->width * 0.5f;
            vector59_y = npc->position.y + (float)npc->height * 0.5f;
            player_xywh(sim, npc->target, &px, &py, &pw, &ph);
            num524 = px + (float)(pw / 2) - vector59_x;
            num525 = py + (float)(ph / 2) - vector59_y;
            num526 = (float)sqrt((double)(num524 * num524 + num525 * num525));
            num526 = 22.0f / num526;
            npc->velocity.x = num524 * num526;
            npc->velocity.y = num525 * num526;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 2.0f) {
        float py;
        float px;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19661-19663. Recoil: dash until past the player. */
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        (void)px;
        (void)pw;
        (void)ph;
        if (npc->position.y > py || npc->velocity.y < 0.0f)
            npc->ai[2] = 3.0f;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 4.0f) {
        float vector60_x;
        float vector60_y;
        float num527;
        float num528;
        float num529;
        float px;
        float py;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19665-19713. Second chase, then rotate toward parent. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        vector60_x = npc->position.x + (float)npc->width * 0.5f;
        vector60_y = npc->position.y + (float)npc->height * 0.5f;
        num527 = px + (float)(pw / 2) - vector60_x;
        num528 = py + (float)(ph / 2) - vector60_y;
        num529 = (float)sqrt((double)(num527 * num527 + num528 * num528));
        num529 = 7.0f / num529;
        num527 *= num529;
        num528 *= num529;
        if (npc->velocity.x > num527) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.97f;
            npc->velocity.x -= 0.05f;
        }
        if (npc->velocity.x < num527) {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.97f;
            npc->velocity.x += 0.05f;
        }
        if (npc->velocity.y > num528) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y *= 0.97f;
            npc->velocity.y -= 0.05f;
        }
        if (npc->velocity.y < num528) {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y *= 0.97f;
            npc->velocity.y += 0.05f;
        }
        npc->ai[3] += 1.0f;
        if (npc->ai[3] >= 600.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[3] = 0.0f;
            npc->net_update = 1;
        }
        vector60_x = npc->position.x + (float)npc->width * 0.5f;
        vector60_y = npc->position.y + (float)npc->height * 0.5f;
        num527 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector60_x;
        num528 = parent->position.y + 230.0f - vector60_y;
        (void)sqrt((double)(num527 * num527 + num528 * num528));
        npc->rotation = (float)atan2((double)num528, (double)num527) + 1.57f;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 5.0f) {
        float px;
        float py;
        int32_t pw;
        int32_t ph;
        float saw_cx;
        float pl_cx;

        /* NPC.cs 19715-19716. */
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        (void)py;
        (void)ph;
        saw_cx = npc->position.x + (float)(npc->width / 2);
        pl_cx = px + (float)(pw / 2);
        if ((npc->velocity.x > 0.0f && saw_cx > pl_cx)
            || (npc->velocity.x < 0.0f && saw_cx < pl_cx))
            npc->ai[2] = 0.0f;
        return TR_TICK_OK;
    }

    return TR_TICK_OK;
}

int tr_npc_find_frame_style33(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* VanillaFindFrame type 129. NPC.cs 56577-56586.
     * dedServ keeps frame height 1. NPC.cs 50537-50544. */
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
    if (!tr_npc_style33_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-33 type NPC.cs 56577");
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 2.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->type < 0 || npc->type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56584");
        }
        count = sim->world.npc_frame_count[npc->type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
