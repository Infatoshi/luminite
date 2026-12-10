/* Exact port of the inline aiStyle 23 body (flying weapons).
 * Oracle: NPC.cs 17255-17321. Census ai_styles.json style=23.
 * Types 83 Enchanted Sword, 84 Cursed Hammer, 179 Crimson Axe. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/light.h"

#include <math.h>

static const int32_t k_style23_types[] = {
    83, 84, 179
};

int tr_npc_style23_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style23_types) / sizeof(k_style23_types[0]); i++) {
        if (k_style23_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

int tr_npc_ai_style_023(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;
    int need_target;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_023 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_023 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style23_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=23 NPC.cs 17255",
                                (int)type);

    /* NPC.cs 17256-17263. */
    npc->no_gravity = 1;
    npc->no_tile_collide = 1;
    {
        int32_t lx = (int32_t)((npc->position.x + (float)(npc->width / 2)) / 16.0f);
        int32_t ly = (int32_t)((npc->position.y + (float)(npc->height / 2)) / 16.0f);
        int lrc;
        if (type == 83)
            lrc = tr_light_add(sim, lx, ly, 0.2f, 0.05f, 0.3f);
        else if (type == 179)
            lrc = tr_light_add(sim, lx, ly, 0.3f, 0.15f, 0.05f);
        else
            lrc = tr_light_add(sim, lx, ly, 0.05f, 0.2f, 0.3f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    need_target = 0;
    ti = npc->target;
    if (ti < 0 || ti == 255)
        need_target = 1;
    else {
        pl = player_at(sim, ti);
        if (!pl || pl->dead)
            need_target = 1;
    }
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_023 missing player NPC.cs 17265");

    if (npc->ai[0] == 0.0f) {
        float num335 = 9.0f;
        float vx = npc->position.x + (float)npc->width * 0.5f;
        float vy = npc->position.y + (float)npc->height * 0.5f;
        float num336 = pl->position.x + (float)(pl->width / 2) - vx;
        float num337 = pl->position.y + (float)(pl->height / 2) - vy;
        float num338 = (float)sqrt((double)(num336 * num336 + num337 * num337));
        num338 = num335 / num338;
        num336 *= num338;
        num337 *= num338;
        npc->velocity.x = num336;
        npc->velocity.y = num337;
        npc->rotation = (float)atan2((double)npc->velocity.y,
                                     (double)npc->velocity.x)
            + 0.785f;
        npc->ai[0] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->net_update = 1;
    } else if (npc->ai[0] == 1.0f) {
        if (npc->just_hit) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
        }
        npc->velocity.x *= 0.99f;
        npc->velocity.y *= 0.99f;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 100.0f) {
            npc->net_update = 1;
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
            npc->velocity.x = 0.0f;
            npc->velocity.y = 0.0f;
        } else {
            npc->rotation = (float)atan2((double)npc->velocity.y,
                                         (double)npc->velocity.x)
                + 0.785f;
        }
    } else {
        float num340;
        if (npc->just_hit) {
            npc->ai[0] = 2.0f;
            npc->ai[1] = 0.0f;
        }
        npc->velocity.x *= 0.96f;
        npc->velocity.y *= 0.96f;
        npc->ai[1] += 1.0f;
        num340 = npc->ai[1] / 120.0f;
        num340 = 0.1f + num340 * 0.4f;
        npc->rotation += num340 * (float)npc->direction;
        if (npc->ai[1] >= 120.0f) {
            npc->net_update = 1;
            npc->ai[0] = 0.0f;
            npc->ai[1] = 0.0f;
        }
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style23(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* VanillaFindFrame enchanted sword / cursed hammer / crimson axe.
     * NPC.cs 56635-56650. dedServ keeps frame height 1. NPC.cs 50535-50547. */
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
    type = npc->type;
    if (!tr_npc_style23_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-23 type NPC.cs 56635");
    }
    if (npc->ai[0] == 2.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 4.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56647");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
