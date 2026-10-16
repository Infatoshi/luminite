/* Exact port of the inline aiStyle 34 body (Prime Vice).
 * Oracle: NPC.cs 19718-19941. Census ai_styles.json style=34.
 * Type 130 Prime Vice. Unknown types fail closed.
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

static const int32_t k_style34_types[] = {
    130
};

int tr_npc_style34_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style34_types) / sizeof(k_style34_types[0]); i++) {
        if (k_style34_types[i] == type)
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

int tr_npc_ai_style_034(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_npc_t *parent;
    tr_tick_player_t *pl;
    int32_t pi;
    int rc;
    float vector61_x;
    float vector61_y;
    float num530;
    float num531;
    float num532;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_034 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_034 has no checkpoint");
    if (!tr_npc_style34_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=34 NPC.cs 19718",
                                (int)npc->type);

    /* NPC.cs 19720. spriteDirection = -(int)ai[0]. */
    npc->sprite_direction = -tr_f32_to_i32(npc->ai[0]);

    /* NPC.cs 19721-19724. Parent index is (int)ai[1]. */
    pi = tr_f32_to_i32(npc->ai[1]);
    parent = npc_at(sim, pi);
    if (!parent)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_034 parent slot NPC.cs 19722");

    vector61_x = npc->position.x + (float)npc->width * 0.5f;
    vector61_y = npc->position.y + (float)npc->height * 0.5f;
    num530 = parent->position.x + (float)(parent->width / 2)
        - 200.0f * npc->ai[0] - vector61_x;
    num531 = parent->position.y + 230.0f - vector61_y;
    num532 = (float)sqrt((double)(num530 * num530 + num531 * num531));
    if (npc->ai[2] != 99.0f) {
        if (num532 > 800.0f)
            npc->ai[2] = 99.0f;
    } else if (num532 < 400.0f) {
        npc->ai[2] = 0.0f;
    }

    /* NPC.cs 19733-19740. Parent-dead HitEffect stays fail-closed. */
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
        /* NPC.cs 19742-19777. Return toward the head. */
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
        float vector63_x;
        float vector63_y;
        float num536;
        float num537;

        /* NPC.cs 19779-19780. Head despawn phase. */
        if (parent->ai[1] == 3.0f) {
            if (npc->time_left > 10)
                npc->time_left = 10;
            npc->despawn_encouraged = 1;
        }

        if (parent->ai[1] != 0.0f) {
            float vector62_x;
            float vector62_y;
            float num533;
            float num534;
            float num535;

            /* NPC.cs 19782-19815. Reach toward the player. */
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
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
                vector62_x = npc->position.x + (float)npc->width * 0.5f;
                vector62_y = npc->position.y + (float)npc->height * 0.5f;
                num533 = px + (float)(pw / 2) - vector62_x;
                num534 = py + (float)(ph / 2) - vector62_y;
                num535 = (float)sqrt((double)(num533 * num533 + num534 * num534));
                num535 = 12.0f / num535;
                num533 *= num535;
                num534 *= num535;
                npc->rotation = (float)atan2((double)num534, (double)num533)
                    - 1.57f;
                if (fabsf(npc->velocity.x) + fabsf(npc->velocity.y) < 2.0f) {
                    npc->rotation = (float)atan2((double)num534, (double)num533)
                        - 1.57f;
                    npc->velocity.x = num533;
                    npc->velocity.y = num534;
                    npc->net_update = 1;
                } else {
                    npc->velocity.x *= 0.97f;
                    npc->velocity.y *= 0.97f;
                }
                npc->ai[3] += 1.0f;
                if (npc->ai[3] >= 600.0f) {
                    npc->ai[2] = 0.0f;
                    npc->ai[3] = 0.0f;
                    npc->net_update = 1;
                }
            }
        } else {
            /* NPC.cs 19817-19859. Hover / anchor relative to the head. */
            npc->ai[3] += 1.0f;
            if (npc->ai[3] >= 600.0f) {
                npc->ai[2] += 1.0f;
                npc->ai[3] = 0.0f;
                npc->net_update = 1;
            }
            if (npc->position.y > parent->position.y + 300.0f) {
                if (npc->velocity.y > 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y -= 0.1f;
                if (npc->velocity.y > 3.0f)
                    npc->velocity.y = 3.0f;
            } else if (npc->position.y < parent->position.y + 230.0f) {
                if (npc->velocity.y < 0.0f)
                    npc->velocity.y *= 0.96f;
                npc->velocity.y += 0.1f;
                if (npc->velocity.y < -3.0f)
                    npc->velocity.y = -3.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2) + 250.0f) {
                if (npc->velocity.x > 0.0f)
                    npc->velocity.x *= 0.94f;
                npc->velocity.x -= 0.3f;
                if (npc->velocity.x > 9.0f)
                    npc->velocity.x = 9.0f;
            }
            if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2)) {
                if (npc->velocity.x < 0.0f)
                    npc->velocity.x *= 0.94f;
                npc->velocity.x += 0.2f;
                if (npc->velocity.x < -8.0f)
                    npc->velocity.x = -8.0f;
            }
        }

        /* NPC.cs 19861-19866. Rotation toward the parent offset. */
        vector63_x = npc->position.x + (float)npc->width * 0.5f;
        vector63_y = npc->position.y + (float)npc->height * 0.5f;
        num536 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector63_x;
        num537 = parent->position.y + 230.0f - vector63_y;
        (void)sqrt((double)(num536 * num536 + num537 * num537));
        npc->rotation = (float)atan2((double)num537, (double)num536) + 1.57f;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 1.0f) {
        float vector64_x;
        float vector64_y;
        float num539;
        float num540;
        float num541;
        float px;
        float py;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19867-19894. Rise, then dash at the player. */
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.9f;
        vector64_x = npc->position.x + (float)npc->width * 0.5f;
        vector64_y = npc->position.y + (float)npc->height * 0.5f;
        num539 = parent->position.x + (float)(parent->width / 2)
            - 280.0f * npc->ai[0] - vector64_x;
        num540 = parent->position.y + 230.0f - vector64_y;
        num541 = (float)sqrt((double)(num539 * num539 + num540 * num540));
        npc->rotation = (float)atan2((double)num540, (double)num539) + 1.57f;
        npc->velocity.x = (npc->velocity.x * 5.0f + parent->velocity.x) / 6.0f;
        npc->velocity.x += 0.5f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -9.0f)
            npc->velocity.y = -9.0f;
        if (npc->position.y < parent->position.y - 280.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = 2.0f;
            vector64_x = npc->position.x + (float)npc->width * 0.5f;
            vector64_y = npc->position.y + (float)npc->height * 0.5f;
            player_xywh(sim, npc->target, &px, &py, &pw, &ph);
            num539 = px + (float)(pw / 2) - vector64_x;
            num540 = py + (float)(ph / 2) - vector64_y;
            num541 = (float)sqrt((double)(num539 * num539 + num540 * num540));
            num541 = 20.0f / num541;
            npc->velocity.x = num539 * num541;
            npc->velocity.y = num540 * num541;
            npc->net_update = 1;
        }
        (void)num541;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 2.0f) {
        float py;
        float px;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19895-19906. Recoil: dash until past the player. */
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        (void)px;
        (void)pw;
        (void)ph;
        if (npc->position.y > py || npc->velocity.y < 0.0f) {
            if (npc->ai[3] >= 4.0f) {
                npc->ai[2] = 3.0f;
                npc->ai[3] = 0.0f;
            } else {
                npc->ai[2] = 1.0f;
                npc->ai[3] += 1.0f;
            }
        }
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 4.0f) {
        float vector65_x;
        float vector65_y;
        float num542;
        float num543;
        float num544;
        float px;
        float py;
        int32_t pw;
        int32_t ph;

        /* NPC.cs 19907-19930. Horizontal chase, then dash at the player. */
        vector65_x = npc->position.x + (float)npc->width * 0.5f;
        vector65_y = npc->position.y + (float)npc->height * 0.5f;
        num542 = parent->position.x + (float)(parent->width / 2)
            - 200.0f * npc->ai[0] - vector65_x;
        num543 = parent->position.y + 230.0f - vector65_y;
        num544 = (float)sqrt((double)(num542 * num542 + num543 * num543));
        npc->rotation = (float)atan2((double)num543, (double)num542) + 1.57f;
        npc->velocity.y = (npc->velocity.y * 5.0f + parent->velocity.y) / 6.0f;
        npc->velocity.x += 0.5f;
        if (npc->velocity.x > 12.0f)
            npc->velocity.x = 12.0f;
        if (npc->position.x + (float)(npc->width / 2)
                < parent->position.x + (float)(parent->width / 2) - 500.0f
            || npc->position.x + (float)(npc->width / 2)
                > parent->position.x + (float)(parent->width / 2) + 500.0f) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->ai[2] = 5.0f;
            vector65_x = npc->position.x + (float)npc->width * 0.5f;
            vector65_y = npc->position.y + (float)npc->height * 0.5f;
            player_xywh(sim, npc->target, &px, &py, &pw, &ph);
            num542 = px + (float)(pw / 2) - vector65_x;
            num543 = py + (float)(ph / 2) - vector65_y;
            num544 = (float)sqrt((double)(num542 * num542 + num543 * num543));
            num544 = 17.0f / num544;
            npc->velocity.x = num542 * num544;
            npc->velocity.y = num543 * num544;
            npc->net_update = 1;
        }
        (void)num544;
        return TR_TICK_OK;
    }

    if (npc->ai[2] == 5.0f) {
        float px;
        float py;
        int32_t pw;
        int32_t ph;
        float vice_cx;
        float pl_cx;

        /* NPC.cs 19931-19940. */
        player_xywh(sim, npc->target, &px, &py, &pw, &ph);
        (void)py;
        (void)ph;
        vice_cx = npc->position.x + (float)(npc->width / 2);
        pl_cx = px + (float)(pw / 2);
        if (vice_cx < pl_cx - 100.0f) {
            if (npc->ai[3] >= 4.0f) {
                npc->ai[2] = 0.0f;
                npc->ai[3] = 0.0f;
            } else {
                npc->ai[2] = 4.0f;
                npc->ai[3] += 1.0f;
            }
        }
        return TR_TICK_OK;
    }

    return TR_TICK_OK;
}

int tr_npc_find_frame_style34(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* VanillaFindFrame type 130. NPC.cs 56588-56598.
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
    if (!tr_npc_style34_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-34 type NPC.cs 56588");
    }
    if (npc->velocity.y == 0.0f)
        npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->type < 0 || npc->type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56595");
        }
        count = sim->world.npc_frame_count[npc->type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
