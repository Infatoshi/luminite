/* Exact port of the inline aiStyle 43 body (Queen Bee).
 * Oracle: NPC.cs 21309-21861. Census type 222.
 * Fixtures reach ai[0] phase select, charge line-up, first charge,
 * mid-charge, hover, bee volleys, stinger volleys, far chase and despawn
 * (critters lane). Expert stays fail-closed. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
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
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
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

static int can_hit_player(tr_tick_sim_t *sim, float x, float y, const tr_tick_player_t *pl)
{
    /* Collision.CanHit(point, 1, 1, player.position, player.width, player.height). */
    tr_collision_query_t cq;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    return tr_collision_can_hit(&cq, x, y, 1, 1, pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

static void seek_xy(tr_tick_npc_t *npc, float want_x, float want_y, float acc, float extra)
{
    /* Accelerate toward (want_x, want_y); reversing adds `extra`. */
    if (npc->velocity.x < want_x) {
        npc->velocity.x += acc;
        if (npc->velocity.x < 0.0f && want_x > 0.0f)
            npc->velocity.x += extra;
    } else if (npc->velocity.x > want_x) {
        npc->velocity.x -= acc;
        if (npc->velocity.x > 0.0f && want_x < 0.0f)
            npc->velocity.x -= extra;
    }
    if (npc->velocity.y < want_y) {
        npc->velocity.y += acc;
        if (npc->velocity.y < 0.0f && want_y > 0.0f)
            npc->velocity.y += extra;
    } else if (npc->velocity.y > want_y) {
        npc->velocity.y -= acc;
        if (npc->velocity.y > 0.0f && want_y < 0.0f)
            npc->velocity.y -= extra;
    }
}

static int bee_spawn_tick(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num644)
{
    /* Bee volley. NPC.cs 21626-21717. */
    int rc;
    tr_tick_player_t *pl;
    float v84x;
    float v84y;
    float num664;
    float num665;
    float num666;
    int flag35;
    int32_t num669;

    npc->local_ai[0] = 0.0f;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_043 bee player NPC.cs 21628");
    v84x = npc->position.x + (float)(npc->width / 2)
        + (float)(tr_rng_next_max(&sim->main_rand, 20, 21629u) * npc->direction);
    v84y = npc->position.y + (float)npc->height * 0.8f;
    num664 = pl->position.x + (float)(pl->width / 2) - (npc->position.x + (float)npc->width * 0.5f);
    num665 = pl->position.y + (float)(pl->height / 2) - (npc->position.y + (float)npc->height * 0.5f);
    num666 = (float)sqrt((double)(num664 * num664 + num665 * num665));
    npc->ai[1] += 1.0f;
    if (expert_mode(sim)) {
        /* NPC.cs 21635-21653: + (players within 1000 px) / 2, then +0.25
         * per life threshold. */
        int32_t num667 = 0, k;
        float ncx = npc->position.x + (float)(npc->width / 2);
        float ncy = npc->position.y + (float)(npc->height / 2);

        for (k = 0; k < 255 && k < TR_TICK_SIM_PLAYER_CAP; k++) {
            const tr_tick_player_t *q = &sim->players[k];
            float dx, dy;

            if (!q->active || q->dead)
                continue;
            dx = ncx - (q->position.x + (float)(q->width / 2));
            dy = ncy - (q->position.y + (float)(q->height / 2));
            if ((float)sqrt((double)(dx * dx + dy * dy)) < 1000.0f)
                num667++;
        }
        npc->ai[1] += (float)(num667 / 2);
        if ((double)npc->life < (double)npc->life_max * 0.75)
            npc->ai[1] += 0.25f;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->ai[1] += 0.25f;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            npc->ai[1] += 0.25f;
        if ((double)npc->life < (double)npc->life_max * 0.1)
            npc->ai[1] += 0.25f;
    }

    flag35 = 0;
    num669 = (int32_t)(40.0f - 18.0f * num644);
    if (npc->ai[1] > (float)num669) {
        npc->ai[1] = 0.0f;
        npc->ai[2] += 1.0f;
        flag35 = 1;
    }
    if (flag35 && can_hit_player(sim, v84x, v84y, pl) && sim->world.net_mode != 1) {
        /* NPC.cs 21662-21673. Bee or Small Bee aimed at the player. */
        int32_t num670 = tr_rng_next_range(&sim->main_rand, 210, 212, 21667u);
        int32_t slot = -1;
        rc = tr_npc_new(sim, tr_f32_to_i32(v84x), tr_f32_to_i32(v84y), num670, 0,
                        0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_NPC_CAP) {
            tr_tick_npc_t *b = &sim->npcs[slot];
            float vx = (pl->position.x + (float)pl->width * 0.5f)
                - (npc->position.x + (float)npc->width * 0.5f);
            float vy = (pl->position.y + (float)pl->height * 0.5f)
                - (npc->position.y + (float)npc->height * 0.5f);
            float inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            b->velocity.x = vx * inv * 5.0f;
            b->velocity.y = vy * inv * 5.0f;
            b->can_be_replaced_by_other_npcs = 1;
            b->local_ai[0] = 60.0f;
            b->net_update = 1;
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_043 bee slot 200 NPC.cs 21666");
        }
    }

    if (num666 > 400.0f || !can_hit_player(sim, v84x, v84y - 30.0f, pl)) {
        /* NPC.cs 21677-21704. Speed num672 is computed but unused. */
        float num673 = 0.1f;
        num664 = pl->position.x + (float)(pl->width / 2) - v84x;
        num665 = pl->position.y + (float)(pl->height / 2) - v84y;
        seek_xy(npc, num664, num665, num673, num673);
    } else {
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
    }
    npc->sprite_direction = npc->direction;
    if (npc->ai[2] > 5.0f) {
        npc->ai[0] = -1.0f;
        npc->ai[1] = 1.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int stinger_tick(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float num644)
{
    /* Stinger volley from above. NPC.cs 21720-21839. */
    int rc;
    tr_tick_player_t *pl;
    float num674 = 4.0f;
    float num675 = 0.05f;
    float v86x;
    float v86y;
    float num676;
    float num677;
    float num678;
    int32_t num679;
    float num689;

    if (expert_mode(sim)) {
        num675 = 0.075f;
        num674 = 6.0f;
    }
    num675 += 0.2f * num644;
    num674 += 6.0f * num644;
    (void)num674; /* num678 = num674 / num678 is unused. */
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_043 stinger player NPC.cs 21731");
    v86x = npc->position.x + (float)(npc->width / 2)
        + (float)(tr_rng_next_max(&sim->main_rand, 20, 21730u) * npc->direction);
    v86y = npc->position.y + (float)npc->height * 0.8f;
    num676 = pl->position.x + (float)(pl->width / 2) - (npc->position.x + (float)npc->width * 0.5f);
    num677 = pl->position.y + (float)(pl->height / 2) - 300.0f
        - (npc->position.y + (float)npc->height * 0.5f);
    num678 = (float)sqrt((double)(num676 * num676 + num677 * num677));
    npc->ai[1] += 1.0f;
    num679 = 40;
    if (expert_mode(sim)) {
        /* NPC.cs 21738-21739. */
        num679 = (double)npc->life < (double)npc->life_max * 0.1 ? 15
            : npc->life < npc->life_max / 3 ? 25 : npc->life >= npc->life_max / 2 ? 35 : 30;
    }
    num679 -= (int32_t)(5.0f * num644);
    if (fmodf(npc->ai[1], (float)num679) == (float)(num679 - 1)
        && npc->position.y + (float)npc->height < pl->position.y
        && can_hit_player(sim, v86x, v86y, pl) && sim->world.net_mode != 1) {
        /* NPC.cs 21742-21770. Stinger 719, damage 11, timeLeft 300. */
        float num680 = 8.0f;
        int32_t num681;
        int32_t num682;
        float num683;
        float num684;
        float num685;
        int32_t slot = -1;

        if (expert_mode(sim))
            num680 += 2.0f;
        if (expert_mode(sim) && (double)npc->life < (double)npc->life_max * 0.1)
            num680 += 3.0f;
        num680 += 7.0f * num644;
        num681 = (int32_t)(80.0f - 39.0f * num644);
        num682 = (int32_t)(40.0f - 19.0f * num644);
        if (num681 < 1)
            num681 = 1;
        if (num682 < 1)
            num682 = 1;
        num683 = pl->position.x + (float)pl->width * 0.5f - v86x
            + (float)tr_rng_next_range(&sim->main_rand, -num681, num681 + 1, 21761u);
        num684 = pl->position.y + (float)pl->height * 0.5f - v86y
            + (float)tr_rng_next_range(&sim->main_rand, -num682, num682 + 1, 21762u);
        num685 = (float)sqrt((double)(num683 * num683 + num684 * num684));
        num685 = num680 / num685;
        num683 *= num685;
        num684 *= num685;
        rc = tr_projectile_new(sim, v86x, v86y, num683, num684, 719, 11, 0.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_projectile_from_npc(sim, npc, slot);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
            sim->projectiles[slot].time_left = 300;
    }

    if (!can_hit_player(sim, v86x, v86y - 30.0f, pl)) {
        /* NPC.cs 21773-21800. */
        num675 = 0.1f;
        if (num644 > 0.0f)
            num675 = 0.5f;
        num676 = pl->position.x + (float)(pl->width / 2) - v86x;
        num677 = pl->position.y + (float)(pl->height / 2) - v86y;
        seek_xy(npc, num676, num677, num675, num675);
    } else if (num678 > 100.0f) {
        /* NPC.cs 21801-21825. Reversing adds twice the accel. */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->sprite_direction = npc->direction;
        seek_xy(npc, num676, num677, num675, num675 * 2.0f);
    }

    num689 = 20.0f;
    num689 -= 5.0f * num644;
    if (npc->ai[1] > (float)num679 * num689) {
        npc->ai[0] = -1.0f;
        npc->ai[1] = 3.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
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

    /* NPC.cs 21311-21314. Expert defense rises as life drops. */
    if (expert_mode(sim)) {
        int32_t num643 = (int32_t)(20.0f * (1.0f - (float)npc->life / (float)npc->life_max));

        npc->defense = npc->def_defense + num643;
    }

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

    if (npc->ai[0] == 5.0f) {
        /* Despawn: drift off toward the near world edge. NPC.cs 21346-21371. */
        npc->velocity.y *= 0.98f;
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        if (npc->position.x < (float)(sim->world.max_tiles_x * 8)) {
            if (npc->velocity.x > 0.0f)
                npc->velocity.x *= 0.98f;
            else
                npc->local_ai[0] = 1.0f;
            npc->velocity.x -= 0.08f;
        } else {
            if (npc->velocity.x < 0.0f)
                npc->velocity.x *= 0.98f;
            else
                npc->local_ai[0] = 1.0f;
            npc->velocity.x += 0.08f;
        }
        tr_npc_encourage_despawn(npc, 10);
        return TR_TICK_OK;
    }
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
        if (expert_mode(sim)) {
            /* NPC.cs 21398-21407 (int life / lifeMax divisions). */
            if (npc->life < npc->life_max / 2)
                num648++;
            if (npc->life < npc->life_max / 3)
                num648++;
            if (npc->life < npc->life_max / 5)
                num648++;
        }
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
                if (expert_mode(sim)) {
                    /* NPC.cs 21428-21441. */
                    num650 = 16.0f;
                    if ((double)npc->life < (double)npc->life_max * 0.75)
                        num650 += 2.0f;
                    if ((double)npc->life < (double)npc->life_max * 0.5)
                        num650 += 2.0f;
                    if ((double)npc->life < (double)npc->life_max * 0.25)
                        num650 += 2.0f;
                    if ((double)npc->life < (double)npc->life_max * 0.1)
                        num650 += 2.0f;
                }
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
            if (expert_mode(sim)) {
                /* NPC.cs 21459-21479. */
                if ((double)npc->life < (double)npc->life_max * 0.75) {
                    num654 += 1.0f;
                    num655 += 0.05f;
                }
                if ((double)npc->life < (double)npc->life_max * 0.5) {
                    num654 += 1.0f;
                    num655 += 0.05f;
                }
                if ((double)npc->life < (double)npc->life_max * 0.25) {
                    num654 += 2.0f;
                    num655 += 0.05f;
                }
                if ((double)npc->life < (double)npc->life_max * 0.1) {
                    num654 += 2.0f;
                    num655 += 0.1f;
                }
            }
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
        if (expert_mode(sim)) {
            /* NPC.cs 21518-21527. */
            if ((double)npc->life < (double)npc->life_max * 0.1)
                num656 = 300;
            else if ((double)npc->life < (double)npc->life_max * 0.25)
                num656 = 450;
            else if ((double)npc->life < (double)npc->life_max * 0.5)
                num656 = 500;
            else if ((double)npc->life < (double)npc->life_max * 0.75)
                num656 = 550;
        }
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
            if (expert_mode(sim)) {
                /* NPC.cs 21554-21569. */
                if (npc->life < npc->life_max / 2) {
                    npc->velocity.x *= 0.9f;
                    npc->velocity.y *= 0.9f;
                    num658 += 0.05f;
                }
                if (npc->life < npc->life_max / 3) {
                    npc->velocity.x *= 0.9f;
                    npc->velocity.y *= 0.9f;
                    num658 += 0.05f;
                }
                if (npc->life < npc->life_max / 5) {
                    npc->velocity.x *= 0.9f;
                    npc->velocity.y *= 0.9f;
                    num658 += 0.05f;
                }
            }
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
        if (expert_mode(sim))
            num660 = 0.1f; /* NPC.cs 21589-21590. */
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
        return bee_spawn_tick(sim, npc, num644);
    if (npc->ai[0] == 3.0f)
        return stinger_tick(sim, npc, num644);
    if (npc->ai[0] == 4.0f) {
        /* Far chase. NPC.cs 21842-21858. */
        float cx = entity_center_x(pl->position.x, pl->width) - npc_cx;
        float cy = entity_center_y(pl->position.y, pl->height) - npc_cy;
        float inv = 1.0f / (float)sqrt((double)(cx * cx + cy * cy));
        npc->local_ai[0] = 1.0f;
        cx = cx * inv * 14.0f;
        cy = cy * inv * 14.0f;
        /* FNA Vector2 / float multiplies by the reciprocal. */
        npc->velocity.x = (npc->velocity.x * 14.0f + cx) * (1.0f / 15.0f);
        npc->velocity.y = (npc->velocity.y * 14.0f + cy) * (1.0f / 15.0f);
        if (npc->velocity.x < 0.0f)
            npc->direction = -1;
        else
            npc->direction = 1;
        npc->sprite_direction = npc->direction;
        if (num645 < 2000.0f) {
            npc->ai[0] = -1.0f;
            npc->local_ai[0] = 0.0f;
        }
        return TR_TICK_OK;
    }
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
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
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
