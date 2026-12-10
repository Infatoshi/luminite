/* Exact port of the inline aiStyle 41 body (herplings and derplings).
 * Oracle: NPC.cs 21068-21286. Census ai_styles.json style=41.
 * Types: 174 Herpling, 177 Derpling, 378 Fiery Island.
 * Fixtures reach 174 ground/jump/air/land/wall and 177 hop.
 * Type 378 dust, explode, and FindFrame stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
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

static int teeth_bomb(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* Chattering Teeth Bomb. NPC.cs 21080-21140. */
    float v_x = -6.0f * (float)npc->sprite_direction, v_y = -10.0f;
    int rc = TR_TICK_OK;
    int32_t k;

    if (npc->ai[1] != 5.0f && tr_rng_next_max(&sim->main_rand, 3, 21083u) == 0) {
        int32_t ds = 6000;
        float px = npc->position.x + npc->net_offset.x;
        float py = npc->position.y + npc->net_offset.y;
        float cx = px + (float)(npc->width / 2), cy = py + (float)(npc->height / 2);
        rc = tr_npc_dust_new(sim, cx + v_x - 5.0f, cy + v_y - 5.0f, 4, 4, 6, 0.0f, 0.0f, 0,
                             0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK) {
            float dvx, dvy, inv = 1.0f / (float)sqrt((double)(v_x * v_x + v_y * v_y));
            tr_tick_vec2_t r;
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
            if (rc == TR_TICK_OK) {
                dvx = dvx * 0.25f + v_x * inv * 1.0f;
                dvy = dvy * 0.25f + v_y * inv * 1.0f;
                r = tr_rotated_by(dvx, dvy,
                                  (double)(-3.14159274f / 2.0f * (float)npc->direction));
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", r.x, r.y);
            }
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->ai[1] != 5.0f)
        return TR_TICK_OK;

    npc->velocity.x = 0.0f;
    npc->velocity.y = 0.0f;
    npc->position.x += (float)(npc->width / 2);
    npc->position.y += (float)(npc->height / 2);
    npc->width = 160;
    npc->height = 160;
    npc->position.x -= (float)(npc->width / 2);
    npc->position.y -= (float)(npc->height / 2);
    npc->dont_take_damage = 1;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (npc->ai[2] > 7.0f) {
        for (k = 0; k < 8 && rc == TR_TICK_OK; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        }
        for (k = 0; k < 32 && rc == TR_TICK_OK; k++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                break;
            ds = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                 npc->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
        for (k = 0; k < 2 && rc == TR_TICK_OK; k++) {
            int32_t gs = 600;
            float gx = (float)(npc->width * tr_rng_next_max(&sim->main_rand, 100, 21117u)) / 100.0f;
            float gy = (float)(npc->height * tr_rng_next_max(&sim->main_rand, 100, 21117u)) / 100.0f;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 21117u);
            float gvx, gvy;
            rc = tr_npc_gore_new_slot(sim, npc->position.x + gx - 10.0f,
                                      npc->position.y + gy - 10.0f, 0.0f, 0.0f, gt, 1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK) {
                gvx *= 0.3f;
                gvy *= 0.3f;
                gvx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21120u) * 0.05f;
                gvy += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 21121u) * 0.05f;
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx, gvy);
            }
        }
    }
    if (rc == TR_TICK_OK && npc->ai[2] == 1.0f) {
        npc->life = -1;
        rc = tr_npc_combat_hit_effect(sim, npc);
        npc->active = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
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

    /* NPC.cs 21080-21148. Type 378 fuse dust, explosion, and proximity fuse. */
    if (type == 378) {
        rc = teeth_bomb(sim, npc);
        if (rc != TR_TICK_OK || npc->ai[1] == 5.0f || !npc->active)
            return rc;
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        {
            float dx = pl->position.x + (float)(pl->width / 2)
                - (npc->position.x + (float)(npc->width / 2));
            float dy = pl->position.y + (float)(pl->height / 2)
                - (npc->position.y + (float)(npc->height / 2));
            if (npc->wet || (float)sqrt((double)(dx * dx + dy * dy)) < 64.0f) {
                npc->ai[1] = 5.0f;
                npc->ai[2] = 10.0f;
                npc->net_update = 1;
                return TR_TICK_OK;
            }
        }
    } else if (npc->wet && type != 177) {
        /* NPC.cs 21150-21172. Wet hop for type 174 (critters lane).
         * direction *= -direction is as decompiled (always -1). */
        if (npc->collide_x) {
            npc->direction *= -npc->direction;
            npc->sprite_direction = npc->direction;
        }
        if (npc->collide_y) {
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (npc->old_velocity.y < 0.0f)
                npc->velocity.y = 5.0f;
            else
                npc->velocity.y -= 2.0f;
            npc->sprite_direction = npc->direction;
        }
        if (npc->velocity.y > 4.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.3f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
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
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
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
        /* Chattering Teeth Bomb. NPC.cs 53941-53960. */
        if (npc->velocity.y != 0.0f && npc->frame.y < num * 2)
            npc->frame.y += num * 2;
        if (npc->velocity.y == 0.0f && npc->frame.y > num * 2)
            npc->frame.y -= num * 2;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
            if (npc->velocity.y != 0.0f && npc->frame.y >= num * 4)
                npc->frame.y = num * 2;
            if (npc->velocity.y == 0.0f && npc->frame.y >= num * 2)
                npc->frame.y = 0;
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-41 type NPC.cs 55582");
    }
}
