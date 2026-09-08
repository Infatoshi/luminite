/* Exact port of the inline aiStyle 25 mimic body.
 * Oracle: NPC.cs 17478-17554. Census ai_styles.json style=25.
 * Types: 85 Mimic, 341 Present Mimic, 629 Ice Mimic. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

static const int32_t k_style25_types[] = {
    85, 341, 629
};

int tr_npc_style25_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style25_types) / sizeof(k_style25_types[0]); i++) {
        if (k_style25_types[i] == type)
            return 1;
    }
    return 0;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return bx < ax + aw && ax < bx + bw && by < ay + ah && ay < by + bh;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

int tr_npc_find_frame_style25(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t num173;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame mimic cases. NPC.cs 55768-55819. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    type = npc->type;
    if (type != 85 && type != 341 && type != 629) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-25 type NPC.cs 55768");
    }
    if (npc->ai[0] == 0.0f) {
        npc->frame_counter = 0.0;
        npc->frame.y = 0;
    } else {
        num173 = 3;
        if (npc->velocity.y == 0.0f)
            npc->frame_counter -= 1.0;
        else
            npc->frame_counter += 1.0;
        if (npc->frame_counter < 0.0)
            npc->frame_counter = 0.0;
        if (npc->frame_counter > (double)(num173 * 4))
            npc->frame_counter = (double)(num173 * 4);
        if (npc->frame_counter < (double)num173)
            npc->frame.y = num;
        else if (npc->frame_counter < (double)(num173 * 2))
            npc->frame.y = num * 2;
        else if (npc->frame_counter < (double)(num173 * 3))
            npc->frame.y = num * 3;
        else if (npc->frame_counter < (double)(num173 * 4))
            npc->frame.y = num * 4;
        else if (npc->frame_counter < (double)(num173 * 5))
            npc->frame.y = num * 5;
        else if (npc->frame_counter < (double)(num173 * 6))
            npc->frame.y = num * 4;
        else if (npc->frame_counter < (double)(num173 * 7))
            npc->frame.y = num * 3;
        else {
            npc->frame.y = num * 2;
            if (npc->frame_counter >= (double)(num173 * 8))
                npc->frame_counter = (double)num173;
        }
    }
    if (npc->ai[3] == 2.0f || (npc->is_a_bestiary_icon_dummy && type == 85))
        npc->frame.y += num * 6;
    else if (npc->ai[3] == 3.0f)
        npc->frame.y += num * 12;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}

int tr_npc_ai_style_025(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag25;
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;
    int32_t num348;
    int32_t px, py, pw, ph;
    int32_t rx, ry, rw, rh;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_025 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_025 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style25_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=25 NPC.cs 17478",
                                (int)type);

    /* NPC.cs 17479. Present Mimic skips targeting off snow moon. */
    flag25 = (type == 341 && !sim->world.snow_moon) ? 1 : 0;

    /* NPC.cs 17480-17492. First tick picks the chest variant from depth. */
    if (npc->ai[3] == 0.0f) {
        npc->position.x += 8.0f;
        if (npc->position.y / 16.0f > (float)(sim->world.max_tiles_y - 200)) {
            npc->ai[3] = 3.0f;
        } else if ((double)(npc->position.y / 16.0f) > sim->world.world_surface) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            npc->ai[3] = 2.0f;
        } else {
            npc->ai[3] = 1.0f;
        }
    }

    /* NPC.cs 17494-17495. */
    if (type == 341 || type == 629)
        npc->ai[3] = 1.0f;

    if (npc->ai[0] == 0.0f) {
        /* Dormant chest. NPC.cs 17497-17515. */
        if (!flag25) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        if (npc->velocity.x != 0.0f || npc->velocity.y < 0.0f
            || (double)npc->velocity.y > 0.3) {
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_025 target NPC.cs 17510");
        px = tr_f32_to_i32(pl->position.x);
        py = tr_f32_to_i32(pl->position.y);
        pw = pl->width;
        ph = pl->height;
        rx = tr_f32_to_i32(npc->position.x) - 100;
        ry = tr_f32_to_i32(npc->position.y) - 100;
        rw = npc->width + 200;
        rh = npc->height + 200;
        if (rect_intersects(rx, ry, rw, rh, px, py, pw, ph)
            || npc->life < npc->life_max) {
            npc->ai[0] = 1.0f;
            npc->net_update = 1;
        }
        return TR_TICK_OK;
    }

    if (npc->velocity.y == 0.0f) {
        /* Grounded jump wind-up and lunge. NPC.cs 17516-17547. */
        npc->ai[2] += 1.0f;
        num348 = 20;
        if (npc->ai[1] == 0.0f)
            num348 = 12;
        if (npc->ai[2] < (float)num348) {
            npc->velocity.x *= 0.9f;
            return TR_TICK_OK;
        }
        npc->ai[2] = 0.0f;
        if (!flag25) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
        }
        if (npc->direction == 0)
            npc->direction = -1;
        npc->sprite_direction = npc->direction;
        npc->ai[1] += 1.0f;
        if (npc->ai[1] == 2.0f) {
            npc->velocity.x = (float)npc->direction * 2.5f;
            npc->velocity.y = -8.0f;
            npc->ai[1] = 0.0f;
        } else {
            npc->velocity.x = (float)npc->direction * 3.5f;
            npc->velocity.y = -4.0f;
        }
        npc->net_update = 1;
        return TR_TICK_OK;
    }

    /* Airborne steering. NPC.cs 17548-17553. */
    if (npc->direction == 1 && npc->velocity.x < 1.0f)
        npc->velocity.x += 0.1f;
    else if (npc->direction == -1 && npc->velocity.x > -1.0f)
        npc->velocity.x -= 0.1f;
    return TR_TICK_OK;
}
