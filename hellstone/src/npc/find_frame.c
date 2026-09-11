/* Shared NPC.FindFrame / VanillaFindFrame port.
 * Oracle: NPC.cs 50535-50547 (FindFrame) and 50549-58685 (VanillaFindFrame).
 * This lane owns types 1, 2, 3, 22, and 49. Every other type stays
 * fail-closed. Per-style copies in npc_update.c and ai_style_*.c remain
 * for the integrator to drop once this port covers their types. */

#include "terraria/npc/npc.h"

#include "terraria/numeric.h"

#include <math.h>

int tr_npc_find_frame_owned(int32_t type)
{
    return type == 1 || type == 2 || type == 3 || type == 22 || type == 49;
}

static int frame_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num,
                       int num2)
{
    int32_t type = npc->type;
    int32_t count;

    /* VanillaFindFrame slime group. NPC.cs 53805-53841. Type 1 only. */
    if (type == 302 || type == 304)
        npc->sprite_direction = npc->direction;
    npc->frame_counter += 1.0;
    if (num2 > 0)
        npc->frame_counter += 1.0;
    if (num2 == 4)
        npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 53839");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    return TR_TICK_OK;
}

static int frame_demon_eye(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type = npc->type;
    int32_t count;

    /* VanillaFindFrame flying-eye group. NPC.cs 56208-56266. Type 2 only.
     * Type 23 Dust.NewDust is presentation; not reached here. */
    if (npc->velocity.x > 0.0f) {
        npc->sprite_direction = 1;
        npc->rotation = (float)atan2((double)npc->velocity.y,
                                     (double)npc->velocity.x);
    }
    if (npc->velocity.x < 0.0f) {
        npc->sprite_direction = -1;
        npc->rotation = (float)atan2((double)npc->velocity.y,
                                     (double)npc->velocity.x)
            + 3.14f;
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 8.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56263");
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    return TR_TICK_OK;
}

static int frame_zombie(tr_tick_npc_t *npc, int32_t num)
{
    /* VanillaFindFrame zombie family. NPC.cs 57903-57953. Type 3. */
    if (npc->velocity.y == 0.0f) {
        if (npc->direction == 1)
            npc->sprite_direction = 1;
        if (npc->direction == -1)
            npc->sprite_direction = -1;
    }
    if (npc->velocity.y != 0.0f
        || (npc->direction == -1 && npc->velocity.x > 0.0f)
        || (npc->direction == 1 && npc->velocity.x < 0.0f)) {
        npc->frame_counter = 0.0;
        npc->frame.y = num * 2;
        return TR_TICK_OK;
    }
    if (npc->velocity.x == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
        return TR_TICK_OK;
    }
    npc->frame_counter += (double)fabsf(npc->velocity.x);
    if (npc->frame_counter < 8.0)
        npc->frame.y = 0;
    else if (npc->frame_counter < 16.0)
        npc->frame.y = num;
    else if (npc->frame_counter < 24.0)
        npc->frame.y = num * 2;
    else if (npc->frame_counter < 32.0)
        npc->frame.y = num;
    else
        npc->frame_counter = 0.0;
    return TR_TICK_OK;
}

static int frame_guide(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    /* Type 22 shares VanillaFindFrame town-like arms in find_frame_styles.c.
     * Shooting (ai[0]==12), talk (3/4), idle, walk, and airborne live there. */
    return tr_npc_find_frame_town_like(sim, npc, num);
}

static int frame_bat(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t num)
{
    int32_t type = npc->type;
    int32_t count;
    int32_t num292;
    int32_t num293;

    /* VanillaFindFrame bat / harpy group. NPC.cs 56733-56789. Type 49.
     * Type 60 Dust.NewDust and type 634 Main.rand are not reached. */
    if (npc->velocity.x > 0.0f)
        npc->sprite_direction = 1;
    if (npc->velocity.x < 0.0f)
        npc->sprite_direction = -1;
    npc->rotation = npc->velocity.x * 0.1f;
    npc->frame_counter += 1.0;
    num292 = 6;
    if (type < 0 || type >= 688)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame type NPC.cs 56774");
    count = sim->world.npc_frame_count[type];
    num293 = count;
    if (type == 49 || type == 51 || type == 60 || type == 634)
        num293--;
    if (type == 48)
        num292 = 5;
    if (npc->frame_counter >= (double)num292) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y >= num * num293)
        npc->frame.y = 0;
    return TR_TICK_OK;
}

static int vanilla_find_frame(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t num)
{
    int num2 = 0;
    int32_t type;

    /* VanillaFindFrame. NPC.cs 50551-50555. */
    if (npc->ai_action == 0)
        num2 = ((npc->velocity.y < 0.0f) ? 2
                : ((npc->velocity.y > 0.0f) ? 3
                   : ((npc->velocity.x != 0.0f) ? 1 : 0)));
    else if (npc->ai_action == 1)
        num2 = 4;

    type = npc->type;
    switch (type) {
    case 1:
        return frame_slime(sim, npc, num, num2);
    case 2:
        return frame_demon_eye(sim, npc, num);
    case 3:
        return frame_zombie(npc, num);
    case 22:
        return frame_guide(sim, npc, num);
    case 49:
        return frame_bat(sim, npc, num);
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented VanillaFindFrame type=%d NPC.cs 50557",
                                (int)type);
    }
}

int tr_npc_find_frame(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "FindFrame has no sim");

    /* FindFrame. NPC.cs 50537-50546. dedServ keeps frame height 1.
     * NPCLoader.FindFrame calls VanillaFindFrame. NPCLoader.cs 435-437.
     * VanillaFindFrame subtracts netOffset at NPC.cs 58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    rc = vanilla_find_frame(sim, npc, num);
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}
