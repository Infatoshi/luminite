/* Exact port of the inline aiStyle 21 body (blazing wheel).
 * Oracle: NPC.cs 16775-16821. Census ai_styles.json style=21 type 72.
 * Lighting.AddLight is presentation (Lighting.cs 178, TerraRL_Headless). */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"

#include <stddef.h>

static const int32_t k_style21_types[] = {
    72
};

int tr_npc_style21_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style21_types) / sizeof(k_style21_types[0]); i++) {
        if (k_style21_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_npc_ai_style_021(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t num296;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_021 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_021 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style21_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=21 NPC.cs 16775",
                                (int)type);

    /* NPC.cs 16777-16781. */
    if (npc->ai[0] == 0.0f) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->direction_y = 1;
        npc->ai[0] = 1.0f;
    }

    /* NPC.cs 16783-16818. */
    num296 = 6;
    if (npc->ai[1] == 0.0f) {
        npc->rotation += (float)(npc->direction * npc->direction_y) * 0.13f;
        if (npc->collide_y)
            npc->ai[0] = 2.0f;
        if (!npc->collide_y && npc->ai[0] == 2.0f) {
            npc->direction = -npc->direction;
            npc->ai[1] = 1.0f;
            npc->ai[0] = 1.0f;
        }
        if (npc->collide_x) {
            npc->direction_y = -npc->direction_y;
            npc->ai[1] = 1.0f;
        }
    } else {
        npc->rotation -= (float)(npc->direction * npc->direction_y) * 0.13f;
        if (npc->collide_x)
            npc->ai[0] = 2.0f;
        if (!npc->collide_x && npc->ai[0] == 2.0f) {
            npc->direction_y = -npc->direction_y;
            npc->ai[1] = 0.0f;
            npc->ai[0] = 1.0f;
        }
        if (npc->collide_y) {
            npc->direction = -npc->direction;
            npc->ai[1] = 0.0f;
        }
    }

    npc->velocity.x = (float)(num296 * npc->direction);
    npc->velocity.y = (float)(num296 * npc->direction_y);
    {
        /* NPC.cs 16819-16820. */
        float num297 = (float)(270 - (int32_t)sim->world.mouse_text_color) / 400.0f;
        return tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16,
                            (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16, 0.9f,
                            0.3f + num297, 0.2f);
    }
}

int tr_npc_find_frame_style21(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* VanillaFindFrame blazing wheel. NPC.cs 56651-56659.
     * dedServ keeps frame height 1. NPC.cs 50535-50547. */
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
    if (!tr_npc_style21_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-21 type NPC.cs 56651");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 3.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56656");
        }
        count = sim->world.npc_frame_count[type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
