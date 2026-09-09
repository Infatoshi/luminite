/* Exact port of the inline aiStyle 43 body (Queen Bee).
 * Oracle: NPC.cs 21309-21861. Census type 222.
 * Fixtures reach ai[0] phase select, charge line-up, first charge,
 * mid-charge, and hover. Expert, despawn, bee/stinger spawns, and the
 * far-chase enrage stay fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style43_types[] = {
    222
};

int tr_npc_style43_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style43_types) / sizeof(k_style43_types[0]); i++) {
        if (k_style43_types[i] == type)
            return 1;
    }
    return 0;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int zone_jungle(const tr_tick_player_t *pl)
{
    /* Player.ZoneJungle. Player.cs 2383. zone1 bit 4. */
    return (pl->zone1.value & (uint8_t)(1u << 4)) != 0;
}

static float entity_center_x(float pos_x, int32_t width)
{
    return pos_x + (float)width * 0.5f;
}

static float entity_center_y(float pos_y, int32_t height)
{
    return pos_y + (float)height * 0.5f;
}

static float vec2_distance(float ax, float ay, float bx, float by)
{
    float dx = ax - bx;
    float dy = ay - by;
    /* Vector2.Distance. FNA Vector2.cs. (float)Math.Sqrt of float sum. */
    return (float)sqrt((double)(dx * dx + dy * dy));
}

static int fail_line(tr_tick_sim_t *sim, int32_t line)
{
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented AI_043 NPC.cs %d", line);
}

int tr_npc_ai_style_043(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int need_target;
    int dead4;
    tr_tick_player_t *pl;
    float num644;
    float num645;
    float npc_cx;
    float npc_cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_043 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_043 has no checkpoint");
    type = npc->type;
    if (!tr_npc_style43_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=43 NPC.cs 21309",
                                (int)type);

    /* NPC.cs 21311-21314. Classic fixtures skip the defense bump. */
    if (expert_mode(sim))
        return fail_line(sim, 21311);

    need_target = 0;
    if (npc->target < 0 || npc->target == 255)
        need_target = 1;
    else {
        pl = player_at(sim, npc->target);
        if (!pl || pl->dead || !pl->active)
            need_target = 1;
    }
    if (need_target) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_043 missing player NPC.cs 21319");

    dead4 = pl->dead ? 1 : 0;
    num644 = 0.0f;
    if ((double)(npc->position.y / 16.0f) < sim->world.world_surface)
        num644 += 1.0f;
    if (!zone_jungle(pl))
        num644 += 1.0f;
    /* NPC.cs 21327. getGoodWorld is already fail-closed via expertMode. */

    npc_cx = entity_center_x(npc->position.x, npc->width);
    npc_cy = entity_center_y(npc->position.y, npc->height);
    num645 = vec2_distance(npc_cx, npc_cy,
                           entity_center_x(pl->position.x, pl->width),
                           entity_center_y(pl->position.y, pl->height));
    if (npc->ai[0] != 5.0f) {
        if (npc->time_left < 60)
            npc->time_left = 60;
        if (num645 > 3000.0f) {
            npc->ai[0] = 4.0f;
            npc->net_update = 1;
        }
    }

    if (dead4) {
        npc->ai[0] = 5.0f;
        npc->net_update = 1;
    }

    if (npc->ai[0] == 5.0f)
        return fail_line(sim, 21346);
    if (npc->ai[0] == -1.0f) {
        float num646;
        int32_t num647;

        /* NPC.cs 21373-21395. netMode 1 returns; fixtures are netMode 0. */
        if (sim->world.net_mode == 1)
            return TR_TICK_OK;
        num646 = npc->ai[1];
        do {
            num647 = tr_rng_next_max(&sim->main_rand, 3, 21380u);
            if (num647 == 1)
                num647 = 2;
            else if (num647 == 2)
                num647 = 3;
        } while ((float)num647 == num646);
        npc->ai[0] = (float)num647;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (npc->ai[0] == 0.0f) {
        int32_t num648;
        int32_t num656;
        int32_t num657;
        int flag34;

        num648 = 2;
        /* NPC.cs 21398-21407 expert charge-count extras skipped. */
        num648 += (int32_t)(1.0f * num644);
        if (npc->ai[1] > (float)(2 * num648) && fmodf(npc->ai[1], 2.0f) == 0.0f) {
            npc->ai[0] = -1.0f;
            npc->ai[1] = 0.0f;
            npc->ai[2] = 0.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }

        if (fmodf(npc->ai[1], 2.0f) == 0.0f) {
            float num649;
            float num654;
            float num655;

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            pl = player_at(sim, npc->target);
            if (!pl)
                pl = player_at(sim, 0);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_043 charge lineup player NPC.cs 21419");
            num649 = 20.0f;
            num649 += 20.0f * num644;
            if (fabsf(entity_center_y(npc->position.y, npc->height)
                      - entity_center_y(pl->position.y, pl->height)) < num649) {
                float num650;
                float vector82_x;
                float vector82_y;
                float num651;
                float num652;
                float num653;

                npc->local_ai[0] = 1.0f;
                npc->ai[1] += 1.0f;
                npc->ai[2] = 0.0f;
                npc->net_update = 1;
                num650 = 12.0f;
                /* NPC.cs 21428-21441 expert charge-speed extras skipped. */
                num650 += 7.0f * num644;
                vector82_x = npc->position.x + (float)npc->width * 0.5f;
                vector82_y = npc->position.y + (float)npc->height * 0.5f;
                num651 = pl->position.x + (float)(pl->width / 2) - vector82_x;
                num652 = pl->position.y + (float)(pl->height / 2) - vector82_y;
                num653 = (float)sqrt((double)(num651 * num651 + num652 * num652));
                num653 = num650 / num653;
                npc->velocity.x = num651 * num653;
                npc->velocity.y = num652 * num653;
                npc->sprite_direction = npc->direction;
                /* SoundEngine.PlaySound. NPC.cs 21452. Presentation under dedServ. */
                return TR_TICK_OK;
            }

            npc->local_ai[0] = 0.0f;
            num654 = 12.0f;
            num655 = 0.15f;
            /* NPC.cs 21459-21479 expert hover extras skipped. */
            num654 += 3.0f * num644;
            num655 += 0.5f * num644;
            if (npc->position.y + (float)(npc->height / 2)
                < pl->position.y + (float)(pl->height / 2))
                npc->velocity.y += num655;
            else
                npc->velocity.y -= num655;
            if (npc->velocity.y < 0.0f - num654)
                npc->velocity.y = 0.0f - num654;
            if (npc->velocity.y > num654)
                npc->velocity.y = num654;
            if (fabsf(npc->position.x + (float)(npc->width / 2)
                      - (pl->position.x + (float)(pl->width / 2))) > 600.0f)
                npc->velocity.x += 0.15f * (float)npc->direction;
            else if (fabsf(npc->position.x + (float)(npc->width / 2)
                           - (pl->position.x + (float)(pl->width / 2))) < 300.0f)
                npc->velocity.x -= 0.15f * (float)npc->direction;
            else
                npc->velocity.x *= 0.8f;
            if (npc->velocity.x < -16.0f)
                npc->velocity.x = -16.0f;
            if (npc->velocity.x > 16.0f)
                npc->velocity.x = 16.0f;
            npc->sprite_direction = npc->direction;
            return TR_TICK_OK;
        }

        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        num656 = 600;
        /* NPC.cs 21518-21527 expert charge-length extras skipped. */
        num657 = 1;
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_043 mid-charge player NPC.cs 21530");
        if (npc->position.x + (float)(npc->width / 2)
            < pl->position.x + (float)(pl->width / 2))
            num657 = -1;
        num656 -= (int32_t)(100.0f * num644);
        flag34 = 0;
        if (npc->direction == num657
            && fabsf(entity_center_x(npc->position.x, npc->width)
                     - entity_center_x(pl->position.x, pl->width))
            > (float)num656) {
            npc->ai[2] = 1.0f;
            flag34 = 1;
        }
        if (fabsf(entity_center_y(npc->position.y, npc->height)
                  - entity_center_y(pl->position.y, pl->height))
            > (float)num656 * 1.5f) {
            npc->ai[2] = 1.0f;
            flag34 = 1;
        }
        if (num644 > 0.0f && flag34) {
            npc->velocity.x *= 0.5f;
            npc->velocity.y *= 0.5f;
        }
        if (npc->ai[2] == 1.0f) {
            float num658;

            rc = tr_npc_target_closest(sim, npc, 1);
            if (rc != TR_TICK_OK)
                return rc;
            npc->sprite_direction = npc->direction;
            npc->local_ai[0] = 0.0f;
            npc->velocity.x *= 0.9f;
            npc->velocity.y *= 0.9f;
            num658 = 0.1f;
            /* NPC.cs 21554-21569 expert slowdown extras skipped. */
            if (num644 > 0.0f) {
                npc->velocity.x *= 0.7f;
                npc->velocity.y *= 0.7f;
            }
            if (fabsf(npc->velocity.x) + fabsf(npc->velocity.y) < num658) {
                npc->ai[2] = 0.0f;
                npc->ai[1] += 1.0f;
                npc->net_update = 1;
            }
        } else {
            npc->local_ai[0] = 1.0f;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[0] == 2.0f) {
        float num659;
        float num660;
        float vector83_x;
        float vector83_y;
        float num661;
        float num662;
        float num663;

        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        num659 = 12.0f;
        num660 = 0.07f;
        /* NPC.cs 21589 expert hover accel skipped. */
        pl = player_at(sim, npc->target);
        if (!pl)
            pl = player_at(sim, 0);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                    "AI_043 hover player NPC.cs 21592");
        vector83_x = npc->position.x + (float)npc->width * 0.5f;
        vector83_y = npc->position.y + (float)npc->height * 0.5f;
        num661 = pl->position.x + (float)(pl->width / 2) - vector83_x;
        num662 = pl->position.y + (float)(pl->height / 2) - 200.0f - vector83_y;
        num663 = (float)sqrt((double)(num661 * num661 + num662 * num662));
        if (num663 < 200.0f) {
            npc->ai[0] = 1.0f;
            npc->ai[1] = 0.0f;
            npc->net_update = 1;
            return TR_TICK_OK;
        }
        num663 = num659 / num663;
        (void)num663;
        if (npc->velocity.x < num661) {
            npc->velocity.x += num660;
            if (npc->velocity.x < 0.0f && num661 > 0.0f)
                npc->velocity.x += num660;
        } else if (npc->velocity.x > num661) {
            npc->velocity.x -= num660;
            if (npc->velocity.x > 0.0f && num661 < 0.0f)
                npc->velocity.x -= num660;
        }
        if (npc->velocity.y < num662) {
            npc->velocity.y += num660;
            if (npc->velocity.y < 0.0f && num662 > 0.0f)
                npc->velocity.y += num660;
        } else if (npc->velocity.y > num662) {
            npc->velocity.y -= num660;
            if (npc->velocity.y > 0.0f && num662 < 0.0f)
                npc->velocity.y -= num660;
        }
        return TR_TICK_OK;
    }
    if (npc->ai[0] == 1.0f)
        return fail_line(sim, 21626);
    if (npc->ai[0] == 3.0f)
        return fail_line(sim, 21720);
    if (npc->ai[0] == 4.0f)
        return fail_line(sim, 21842);
    return fail_line(sim, 21310);
}

int tr_npc_find_frame_style43(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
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
    if (type != 222) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-43 type NPC.cs 55501");
    }
    /* VanillaFindFrame type 222. NPC.cs 55501-55522. */
    npc->frame_counter += 1.0;
    if (npc->local_ai[0] == 1.0f) {
        if (npc->frame_counter > 4.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    if (npc->frame_counter > 4.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    if (npc->frame.y < num * 4)
        npc->frame.y = num * 4;
    if (npc->frame.y >= num * 12)
        npc->frame.y = num * 4;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
