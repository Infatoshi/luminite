/* Exact port of the inline aiStyle 17 body (perching birds).
 * Oracle: NPC.cs 16309-16404. Census ai_styles.json style=17.
 * Fixtures reach type 61 (Vulture). Type 301 uses the same AI body;
 * its FindFrame is ported. Wet stays fail-closed until a wet fixture. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style17_types[] = {
    61, 301
};

int tr_npc_style17_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style17_types) / sizeof(k_style17_types[0]); i++) {
        if (k_style17_types[i] == type)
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

int tr_npc_ai_style_017(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    tr_tick_player_t *pl;
    int32_t ti;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_017 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_017 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style17_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=17 NPC.cs 16309",
                                (int)type);

    /* NPC.cs 16310. */
    npc->no_gravity = 1;
    if (npc->ai[0] == 0.0f) {
        /* NPC.cs 16311-16327. */
        npc->no_gravity = 0;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        if (sim->world.net_mode != 1) {
            if (npc->velocity.x != 0.0f || npc->velocity.y < 0.0f
                || (double)npc->velocity.y > 0.3) {
                npc->ai[0] = 1.0f;
                npc->net_update = 1;
            } else {
                int32_t px, py, pw, ph;
                int32_t rx, ry, rw, rh;
                ti = npc->target;
                pl = player_at(sim, ti);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_017 target NPC.cs 16320");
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
                    npc->velocity.y -= 6.0f;
                    npc->net_update = 1;
                }
            }
        }
    } else {
        ti = npc->target;
        pl = player_at(sim, ti);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_017 fly target NPC.cs 16329");
        if (!pl->dead) {
            /* NPC.cs 16329-16390. */
            if (npc->collide_x) {
                npc->velocity.x = npc->old_velocity.x * -0.5f;
                if (npc->direction == -1 && npc->velocity.x > 0.0f
                    && npc->velocity.x < 2.0f)
                    npc->velocity.x = 2.0f;
                if (npc->direction == 1 && npc->velocity.x < 0.0f
                    && npc->velocity.x > -2.0f)
                    npc->velocity.x = -2.0f;
            }

            if (npc->collide_y) {
                npc->velocity.y = npc->old_velocity.y * -0.5f;
                if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
                    npc->velocity.y = 1.0f;
                if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
                    npc->velocity.y = -1.0f;
            }

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK) return rc;
            if (npc->direction == -1 && npc->velocity.x > -3.0f) {
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x -= 0.1f;
                else if (npc->velocity.x > 0.0f)
                    npc->velocity.x -= 0.05f;
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x = -3.0f;
            } else if (npc->direction == 1 && npc->velocity.x < 3.0f) {
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -3.0f)
                    npc->velocity.x += 0.1f;
                else if (npc->velocity.x < 0.0f)
                    npc->velocity.x += 0.05f;
                if (npc->velocity.x > 3.0f)
                    npc->velocity.x = 3.0f;
            }

            {
                float num269;
                float num270;
                ti = npc->target;
                pl = player_at(sim, ti);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented AI_017 fly player NPC.cs 16370");
                num269 = fabsf(npc->position.x + (float)(npc->width / 2)
                               - (pl->position.x + (float)(pl->width / 2)));
                num270 = pl->position.y - (float)(npc->height / 2);
                if (num269 > 50.0f)
                    num270 -= 100.0f;
                if (npc->position.y < num270) {
                    npc->velocity.y += 0.05f;
                    if (npc->velocity.y < 0.0f)
                        npc->velocity.y += 0.01f;
                } else {
                    npc->velocity.y -= 0.05f;
                    if (npc->velocity.y > 0.0f)
                        npc->velocity.y -= 0.01f;
                }
                if (npc->velocity.y < -3.0f)
                    npc->velocity.y = -3.0f;
                if (npc->velocity.y > 3.0f)
                    npc->velocity.y = 3.0f;
            }
        }
    }

    if (npc->wet) {
        /* NPC.cs 16393-16401 (critters lane). */
        int trc;
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        trc = tr_npc_target_closest(sim, npc, 1);
        if (trc != TR_TICK_OK)
            return trc;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style17(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Type 61: NPC.cs 55837-55854. Type 301: NPC.cs 55856-55890. */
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
    if (type == 61) {
        int32_t num167 = 5;
        int32_t num168 = 5;
        int32_t num169;
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.1f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= (double)(num167 * num168))
            npc->frame_counter = 0.0;
        num169 = (int32_t)(npc->frame_counter / (double)num167);
        npc->frame.y = (num169 + 1) * num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (type == 301) {
        if (npc->velocity.y == 0.0f) {
            npc->sprite_direction = -npc->direction;
        } else {
            if ((double)npc->velocity.x > 0.5)
                npc->sprite_direction = -1;
            if ((double)npc->velocity.x < -0.5)
                npc->sprite_direction = 1;
        }
        npc->rotation = npc->velocity.x * 0.1f;
        if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
            npc->frame.y = 0;
            npc->frame_counter = 0.0;
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
        if (npc->frame.y > num * 4 || npc->frame.y == 0)
            npc->frame.y = num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented FindFrame style-17 type NPC.cs 55837");
}
