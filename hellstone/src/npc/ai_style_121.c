/* Exact port of NPC.AI_121_QueenSlime.
 * Oracle: NPC.cs 32031-32032 / 33374-33939. Census ai_styles.json style=121.
 * Type 657 Queen Slime. Unknown types fail closed.
 * Fixtures reach grounded wait (ai[0]==0), the case-3 jump, an airborne
 * hop, and the landing tick. Teleport, phase-2 flight, stomp, crystal
 * volley, enrage, and minion spawns stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style121_types[] = {
    657
};

int tr_npc_style121_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style121_types) / sizeof(k_style121_types[0]); i++) {
        if (k_style121_types[i] == type)
            return 1;
    }
    return 0;
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_121_QueenSlime NPC.cs %d", line);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float npc_top_y(const tr_tick_npc_t *npc)
{
    /* Entity.Top.Y. Entity.cs 102-105. */
    return npc->position.y;
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float player_bottom_y(const tr_tick_player_t *pl)
{
    /* Entity.Bottom.Y. Entity.cs 129-132. */
    return pl->position.y + (float)pl->height;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

static int player_dead_or_far(tr_tick_sim_t *sim, const tr_tick_npc_t *npc,
                              float range_tiles)
{
    tr_tick_player_t *pl;
    float dx;

    /* NPC.cs 33391. Main.player[target] is a 256-slot array. */
    pl = player_at(sim, npc->target);
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    dx = npc_center_x(npc) - player_center_x(pl);
    if (fabsf(dx) / 16.0f > range_tiles)
        return 1;
    return 0;
}

static int can_hit_line_centers(tr_tick_sim_t *sim, float ax, float ay,
                                float bx, float by)
{
    tr_collision_query_t cq;

    /* Collision.CanHitLine(Center, 0, 0, Center, 0, 0). NPC.cs 33471. */
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit_line(&cq, ax, ay, 0, 0, bx, by, 0, 0);
}

int tr_npc_ai_style_121(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t num4;
    int32_t num18;
    int32_t num29;
    int flag;
    int flag2;
    float num3;
    float num13;
    float num20;
    tr_tick_player_t *pl;
    int rc;
    int hit;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_121 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_121 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style121_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=121 NPC.cs 33374",
                                (int)type);

    /* NPC.cs 33376-33381. num/num2 are projectile damage; unused until
     * stomp/crystal. expertMode is a discarded read. */
    num3 = 1.0f;
    flag = 0;
    flag2 = npc->life <= npc->life_max / 2 ? 1 : 0;

    /* NPC.cs 33382-33387. */
    if (npc->local_ai[0] == 0.0f) {
        npc->ai[1] = -100.0f;
        npc->local_ai[0] = (float)npc->life_max;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->net_update = 1;
    }

    /* Lighting.AddLight is presentation. NPC.cs 33389. */
    num4 = 500;
    if (player_dead_or_far(sim, npc, (float)num4)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (player_dead_or_far(sim, npc, (float)num4)) {
            /* NPC.cs 33394-33398. */
            encourage_despawn(npc, 10);
            pl = player_at(sim, npc->target);
            if (!pl)
                return fail_line(sim, 33395);
            if (player_center_x(pl) < npc_center_x(npc))
                npc->direction = 1;
            else
                npc->direction = -1;
        }
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        return fail_line(sim, 33402);

    /* NPC.cs 33402-33468. Teleport search draws Main.rand. */
    if (!pl->dead && npc->time_left > 10 && !flag2 && npc->ai[3] >= 300.0f
        && npc->ai[0] == 0.0f && npc->velocity.y == 0.0f)
        return fail_line(sim, 33402);

    /* NPC.cs 33471-33483. */
    hit = can_hit_line_centers(sim, npc_center_x(npc), npc_center_y(npc),
                               player_center_x(pl), player_center_y(pl));
    if (!flag2 && (!hit
                   || fabsf(npc_top_y(npc) - player_bottom_y(pl)) > 320.0f)) {
        npc->ai[3] += 1.5f;
    } else {
        num13 = npc->ai[3];
        npc->ai[3] -= 1.0f;
        if (npc->ai[3] < 0.0f) {
            if (sim->world.net_mode != 1 && num13 > 0.0f)
                npc->net_update = 1;
            npc->ai[3] = 0.0f;
        }
    }

    /* NPC.cs 33485-33495. timeLeft<=10 despawn rewrite. */
    if (npc->time_left <= 10
        && ((flag2 && npc->ai[0] != 0.0f) || (!flag2 && npc->ai[0] != 3.0f)))
        return fail_line(sim, 33485);

    npc->no_tile_collide = 0;
    npc->no_gravity = 0;

    /* NPC.cs 33499-33509. Phase-2 localAI[3] frame timer. */
    if (flag2)
        return fail_line(sim, 33499);

    switch ((int)npc->ai[0]) {
    case 0: {
        /* NPC.cs 33512-33569. Grounded wait. Phase-2 fly is fail-closed. */
        if (flag2)
            return fail_line(sim, 33514);
        npc->no_tile_collide = 0;
        npc->no_gravity = 0;
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            if ((double)npc->velocity.x > -0.1
                && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
        }
        if (npc->time_left <= 10 || (!flag2 && npc->velocity.y != 0.0f))
            break;
        npc->ai[1] += 1.0f;
        num18 = 60;
        if (flag2)
            num18 = 120;
        if (!(npc->ai[1] > (float)num18))
            break;
        npc->ai[1] = 0.0f;
        if (flag2)
            return fail_line(sim, 33538);
        /* NPC.cs 33555-33565. */
        switch (tr_rng_next_max(&sim->main_rand, 3, 33555u)) {
        default:
            npc->ai[0] = 3.0f;
            break;
        case 1:
            npc->ai[0] = 4.0f;
            break;
        case 2:
            npc->ai[0] = 5.0f;
            break;
        }
        npc->net_update = 1;
        break;
    }
    case 1:
        return fail_line(sim, 33571);
    case 2:
        return fail_line(sim, 33599);
    case 3:
        /* NPC.cs 33628-33685. Jump combo. */
        npc->rotation = 0.0f;
        if (npc->velocity.y == 0.0f) {
            npc->velocity.x *= 0.8f;
            if ((double)npc->velocity.x > -0.1
                && (double)npc->velocity.x < 0.1)
                npc->velocity.x = 0.0f;
            npc->ai[1] += 4.0f;
            if ((double)npc->life < (double)npc->life_max * 0.66)
                npc->ai[1] += 4.0f;
            if ((double)npc->life < (double)npc->life_max * 0.33)
                npc->ai[1] += 4.0f;
            if (!(npc->ai[1] >= 0.0f))
                break;
            npc->net_update = 1;
            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            if (npc->ai[2] == 3.0f) {
                npc->velocity.y = -13.0f;
                npc->velocity.x += 3.5f * (float)npc->direction;
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
                if (npc->time_left > 10)
                    npc->ai[0] = 0.0f;
                else
                    npc->ai[1] = -60.0f;
            } else if (npc->ai[2] == 2.0f) {
                npc->velocity.y = -6.0f;
                npc->velocity.x += 4.5f * (float)npc->direction;
                npc->ai[1] = -40.0f;
                npc->ai[2] += 1.0f;
            } else {
                npc->velocity.y = -8.0f;
                npc->velocity.x += 4.0f * (float)npc->direction;
                npc->ai[1] = -40.0f;
                npc->ai[2] += 1.0f;
            }
        } else {
            if (npc->target >= 255)
                break;
            num20 = 3.0f;
            if (sim->world.get_good_world)
                num20 = 7.0f;
            if ((npc->direction == 1 && npc->velocity.x < num20)
                || (npc->direction == -1 && npc->velocity.x > 0.0f - num20)) {
                if ((npc->direction == -1 && (double)npc->velocity.x < 0.1)
                    || (npc->direction == 1 && (double)npc->velocity.x > -0.1))
                    npc->velocity.x += 0.2f * (float)npc->direction;
                else
                    npc->velocity.x *= 0.93f;
            }
        }
        break;
    case 4:
        return fail_line(sim, 33686);
    case 5:
        return fail_line(sim, 33804);
    default:
        return fail_line(sim, 33511);
    }

    /* NPC.cs 33877. */
    npc->dont_take_damage = flag ? 1 : 0;
    npc->hide = flag ? 1 : 0;
    if (num3 != npc->scale) {
        /* NPC.cs 33878-33886. */
        npc->position.x += (float)(npc->width / 2);
        npc->position.y += (float)npc->height;
        npc->scale = num3;
        npc->width = (int)(114.0f * npc->scale);
        npc->height = (int)(100.0f * npc->scale);
        npc->position.x -= (float)(npc->width / 2);
        npc->position.y -= (float)npc->height;
    }

    if (npc->life <= 0)
        return TR_TICK_OK;

    /* NPC.cs 33891-33892. PlaySound is a TML no-op (SoundEngine.TML.cs 36-38).
     * Next(360) still runs. */
    (void)tr_rng_next_max(&sim->main_rand, 360, 33891u);

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    /* NPC.cs 33897-33903. Phase-2 transition. */
    if (npc->local_ai[0] >= (float)(npc->life_max / 2)
        && npc->life < npc->life_max / 2)
        return fail_line(sim, 33897);

    /* NPC.cs 33905-33938. Minion spawn. */
    num29 = (int)((float)npc->life_max * 0.02f);
    if (flag2)
        num29 = (int)((float)npc->life_max * 0.015f);
    if (!((float)(npc->life + num29) < npc->local_ai[0]))
        return TR_TICK_OK;
    return fail_line(sim, 33912);
}

int tr_npc_find_frame_style121(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num;
    int32_t num9;
    int32_t num10;
    int flag;
    int flag2;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 657. NPC.cs 50651-50748. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    num = 1;
    if (!sim->world.ded_serv) {
        /* Client frame height from the texture. NPC.cs 50539-50544. */
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style121_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-121 type NPC.cs 50651");
    }
    flag = npc->life <= npc->life_max / 2 ? 1 : 0;
    npc->frame.w = 180;
    num9 = npc->frame.y / num;
    if ((flag && npc->no_gravity) || npc->velocity.y < 0.0f) {
        if (num9 < 20 || num9 > 23) {
            if (num9 < 4 || num9 > 7) {
                num9 = 4;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= 4.0) {
                npc->frame_counter = 0.0;
                num9++;
                if (num9 >= 7)
                    num9 = (!flag) ? 7 : 22;
            }
        } else if ((npc->frame_counter += 1.0) >= 5.0) {
            npc->frame_counter = 0.0;
            num9++;
            if (num9 >= 24)
                num9 = 20;
        }
        npc->frame.y = num9 * num;
    } else if (npc->velocity.y > 0.0f) {
        if (num9 < 8 || num9 > 10) {
            num9 = 8;
            npc->frame_counter = -1.0;
        }
        if ((npc->frame_counter += 1.0) >= 8.0) {
            npc->frame_counter = 0.0;
            num9++;
            if (num9 >= 10)
                num9 = 10;
        }
        npc->frame.y = num9 * num;
    } else {
        if (npc->velocity.y != 0.0f) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return TR_TICK_OK;
        }
        if (npc->ai[0] == 5.0f) {
            npc->frame_counter = 0.0;
            switch ((int)npc->ai[1] / 3 % 3) {
            default:
                num9 = 13;
                break;
            case 1:
                num9 = 14;
                break;
            case 2:
                num9 = 15;
                break;
            }
        } else if (npc->ai[0] == 4.0f) {
            npc->frame_counter = 0.0;
            switch ((int)npc->ai[1] / 15) {
            default:
                num9 = 12;
                break;
            case 1:
                num9 = 11;
                break;
            case 2:
            case 3:
                num9 = 10;
                break;
            }
        } else {
            flag2 = (num9 >= 10 && num9 <= 12) ? 1 : 0;
            num10 = 10;
            if (flag2)
                num10 = 6;
            if (!flag2 && num9 >= 4) {
                num9 = 0;
                npc->frame_counter = -1.0;
            }
            if ((npc->frame_counter += 1.0) >= (double)num10) {
                npc->frame_counter = 0.0;
                num9++;
                if ((!flag2 || num9 == 13) && num9 >= 4)
                    num9 = 0;
            }
        }
        npc->frame.y = num9 * num;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
