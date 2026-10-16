/* Exact port of the inline aiStyle 14 body (bats and flyers).
 * Oracle: NPC.cs 15205-15672. Census ai_styles.json style=14. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include "terraria/collision_query.h"
#include "terraria/npc/npc.h"

#include <math.h>

static const int32_t k_style14_types[] = {
    48, 49, 51, 60, 62, 66, 93, 121, 137, 150, 151, 152, 156, 158, 226, 634,
    660
};

int tr_npc_style14_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style14_types) / sizeof(k_style14_types[0]); i++) {
        if (k_style14_types[i] == type)
            return 1;
    }
    return 0;
}

static int style14_can_hit_player(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_query_t cq;
    const tr_tick_player_t *pl;
    int32_t ti;

    /* Collision.CanHit(position, width, height, player.position, ...). */
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    pl = &sim->players[ti];
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    return tr_collision_can_hit(&cq,
                                npc->position.x, npc->position.y,
                                npc->width, npc->height,
                                pl->position.x, pl->position.y,
                                pl->width, pl->height);
}

/* NPC.cs 15391-15432 and 15490-15531. */
static void style14_steer_default(tr_tick_npc_t *npc)
{
    if (npc->direction == -1 && npc->velocity.x > -4.0f) {
        npc->velocity.x -= 0.1f;
        if (npc->velocity.x > 4.0f)
            npc->velocity.x -= 0.1f;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x += 0.05f;
        if (npc->velocity.x < -4.0f)
            npc->velocity.x = -4.0f;
    } else if (npc->direction == 1 && npc->velocity.x < 4.0f) {
        npc->velocity.x += 0.1f;
        if (npc->velocity.x < -4.0f)
            npc->velocity.x += 0.1f;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x -= 0.05f;
        if (npc->velocity.x > 4.0f)
            npc->velocity.x = 4.0f;
    }

    if (npc->direction_y == -1 && (double)npc->velocity.y > -1.5) {
        npc->velocity.y -= 0.04f;
        if ((double)npc->velocity.y > 1.5)
            npc->velocity.y -= 0.05f;
        else if (npc->velocity.y > 0.0f)
            npc->velocity.y += 0.03f;
        if ((double)npc->velocity.y < -1.5)
            npc->velocity.y = -1.5f;
    } else if (npc->direction_y == 1 && (double)npc->velocity.y < 1.5) {
        npc->velocity.y += 0.04f;
        if ((double)npc->velocity.y < -1.5)
            npc->velocity.y += 0.05f;
        else if (npc->velocity.y < 0.0f)
            npc->velocity.y -= 0.03f;
        if ((double)npc->velocity.y > 1.5)
            npc->velocity.y = 1.5f;
    }
}

/* NPC.cs 15245-15290: vampire bat steering, 7 px/tick cap. */
static void style14_axis_158(float *v, int dir)
{
    if (dir == -1 && *v > -7.0f) {
        *v -= 0.2f;
        if (*v > 4.0f)
            *v -= 0.1f;
        else if (*v > 0.0f)
            *v += 0.05f;
        if (*v < -7.0f)
            *v = -7.0f;
    } else if (dir == 1 && *v < 7.0f) {
        *v += 0.2f;
        if (*v < -4.0f)
            *v += 0.1f;
        else if (*v < 0.0f)
            *v -= 0.05f;
        if (*v > 7.0f)
            *v = 7.0f;
    }
}

static int style14_is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static void style14_steer_158(const tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    if ((double)npc->position.y < sim->world.world_surface * 16.0
        && style14_is_it_day(sim) && !sim->world.eclipse) {
        npc->direction_y = -1;
        npc->direction *= -1;
    }
    style14_axis_158(&npc->velocity.x, npc->direction);
    style14_axis_158(&npc->velocity.y, npc->direction_y);
}

static int style14_wet_boost(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.cs 15436-15444 and 15535-15543. */
    if (npc->velocity.y > 0.0f)
        npc->velocity.y *= 0.95f;
    npc->velocity.y -= 0.5f;
    if (npc->velocity.y < -4.0f)
        npc->velocity.y = -4.0f;
    rc = tr_npc_target_closest(sim, npc, 1);
    return rc;
}

int tr_npc_ai_style_014(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t ti;
    const tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_014 has no sim");

    type = npc->type;

    /* NPC.cs 15207. Defaults leave noGravity false for bats; AI sets it. */
    npc->no_gravity = 1;
    if (npc->collide_x) {
        npc->velocity.x = npc->old_velocity.x * -0.5f;
        if (npc->direction == -1 && npc->velocity.x > 0.0f && npc->velocity.x < 2.0f)
            npc->velocity.x = 2.0f;
        if (npc->direction == 1 && npc->velocity.x < 0.0f && npc->velocity.x > -2.0f)
            npc->velocity.x = -2.0f;
    }
    if (npc->collide_y) {
        npc->velocity.y = npc->old_velocity.y * -0.5f;
        if (npc->velocity.y > 0.0f && npc->velocity.y < 1.0f)
            npc->velocity.y = 1.0f;
        if (npc->velocity.y < 0.0f && npc->velocity.y > -1.0f)
            npc->velocity.y = -1.0f;
    }

    if (type == 226) {
        /* NPC.cs 15226-15240: keep heading without line of sight. */
        int num201 = npc->velocity.x < 0.0f ? -1 : 1;
        int num202 = npc->velocity.y < 0.0f ? -1 : 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        if (!style14_can_hit_player(sim, npc)) {
            npc->direction = num201;
            npc->direction_y = num202;
        }
    } else {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    if (type == 158) {
        style14_steer_158(sim, npc);
    } else if (type == 226) {
        /* Flying Snake. NPC.cs 15293-15334. */
        if (npc->direction == -1 && npc->velocity.x > -4.0f) {
            npc->velocity.x -= 0.2f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x -= 0.1f;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x += 0.05f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x = -4.0f;
        } else if (npc->direction == 1 && npc->velocity.x < 4.0f) {
            npc->velocity.x += 0.2f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x += 0.1f;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x -= 0.05f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x = 4.0f;
        }
        if (npc->direction_y == -1 && (double)npc->velocity.y > -2.5) {
            npc->velocity.y -= 0.1f;
            if ((double)npc->velocity.y > 2.5)
                npc->velocity.y -= 0.05f;
            else if (npc->velocity.y > 0.0f)
                npc->velocity.y += 0.03f;
            if ((double)npc->velocity.y < -2.5)
                npc->velocity.y = -2.5f;
        } else if (npc->direction_y == 1 && (double)npc->velocity.y < 2.5) {
            npc->velocity.y += 0.1f;
            if ((double)npc->velocity.y < -2.5)
                npc->velocity.y += 0.05f;
            else if (npc->velocity.y < 0.0f)
                npc->velocity.y -= 0.03f;
            if ((double)npc->velocity.y > 2.5)
                npc->velocity.y = 2.5f;
        }
    } else if (type == 660) {
        /* Heavenly Slime. NPC.cs 15336-15389 (critters lane). */
        const float a = 0.35f, ay = 0.3f, cap = 6.0f, capy = 5.0f;
        if (npc->direction == -1 && npc->velocity.x > 0.0f - cap) {
            npc->velocity.x -= a;
            if (npc->velocity.x > cap)
                npc->velocity.x -= a;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x += a * 0.5f;
            if (npc->velocity.x < 0.0f - cap)
                npc->velocity.x = 0.0f - cap;
        } else if (npc->direction == 1 && npc->velocity.x < cap) {
            npc->velocity.x += a;
            if (npc->velocity.x < 0.0f - cap)
                npc->velocity.x += a;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x -= a * 0.5f;
            if (npc->velocity.x > cap)
                npc->velocity.x = cap;
        }
        if (npc->direction_y == -1 && npc->velocity.y > 0.0f - capy) {
            npc->velocity.y -= ay;
            if (npc->velocity.y > capy)
                npc->velocity.y -= ay;
            else if (npc->velocity.y > 0.0f)
                npc->velocity.y += ay * 0.75f;
            if (npc->velocity.y < 0.0f - capy)
                npc->velocity.y = 0.0f - capy;
        } else if (npc->direction_y == 1 && npc->velocity.y < capy) {
            npc->velocity.y += ay;
            if (npc->velocity.y < 0.0f - capy)
                npc->velocity.y += ay;
            else if (npc->velocity.y < 0.0f)
                npc->velocity.y -= ay * 0.75f;
            if (npc->velocity.y > capy)
                npc->velocity.y = capy;
        }
    } else {
        style14_steer_default(npc);
    }

    if (type == 49 || type == 51 || type == 60 || type == 62 || type == 66
        || type == 93 || type == 137 || type == 150 || type == 151
        || type == 152 || type == 634) {
        if (npc->wet) {
            rc = style14_wet_boost(sim, npc);
            if (rc != TR_TICK_OK) return rc;
        }
        if (type == 60) {
            /* Hellbat. NPC.cs 15447-15488 (critters lane). */
            if (npc->direction == -1 && npc->velocity.x > -4.0f) {
                npc->velocity.x -= 0.1f;
                if (npc->velocity.x > 4.0f)
                    npc->velocity.x -= 0.07f;
                else if (npc->velocity.x > 0.0f)
                    npc->velocity.x += 0.03f;
                if (npc->velocity.x < -4.0f)
                    npc->velocity.x = -4.0f;
            } else if (npc->direction == 1 && npc->velocity.x < 4.0f) {
                npc->velocity.x += 0.1f;
                if (npc->velocity.x < -4.0f)
                    npc->velocity.x += 0.07f;
                else if (npc->velocity.x < 0.0f)
                    npc->velocity.x -= 0.03f;
                if (npc->velocity.x > 4.0f)
                    npc->velocity.x = 4.0f;
            }
            if (npc->direction_y == -1 && (double)npc->velocity.y > -1.5) {
                npc->velocity.y -= 0.04f;
                if ((double)npc->velocity.y > 1.5)
                    npc->velocity.y -= 0.03f;
                else if (npc->velocity.y > 0.0f)
                    npc->velocity.y += 0.02f;
                if ((double)npc->velocity.y < -1.5)
                    npc->velocity.y = -1.5f;
            } else if (npc->direction_y == 1 && (double)npc->velocity.y < 1.5) {
                npc->velocity.y += 0.04f;
                if ((double)npc->velocity.y < -1.5)
                    npc->velocity.y += 0.03f;
                else if (npc->velocity.y < 0.0f)
                    npc->velocity.y -= 0.02f;
                if ((double)npc->velocity.y > 1.5)
                    npc->velocity.y = 1.5f;
            }
        } else {
            style14_steer_default(npc);
        }
    }

    if (type == 48 && npc->wet) {
        rc = style14_wet_boost(sim, npc);
        if (rc != TR_TICK_OK) return rc;
    }

    if (type == 158 && sim->world.net_mode != 1) {
        /* NPC.cs 15546-15552: dive at a player below and in reach. */
        const tr_tick_player_t *tp;
        float dx, dy, dist;

        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        tp = &sim->players[ti];
        dx = tp->position.x + (float)tp->width * 0.5f
            - (npc->position.x + (float)npc->width * 0.5f);
        dy = tp->position.y + (float)tp->height * 0.5f
            - (npc->position.y + (float)npc->height * 0.5f);
        dist = (float)sqrt((double)(dx * dx + dy * dy));
        if (dist < 200.0f
            && npc->position.y + (float)npc->height
                   < tp->position.y + (float)tp->height
            && style14_can_hit_player(sim, npc)) {
            rc = tr_npc_transform(sim, npc, 159);
            if (rc != TR_TICK_OK) return rc;
            type = npc->type;
        }
    }

    npc->ai[1] += 1.0f;
    if (type == 158)
        npc->ai[1] += 1.0f;

    if (npc->ai[1] > 200.0f) {
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        pl = &sim->players[ti];
        if (!pl->wet && style14_can_hit_player(sim, npc))
            npc->ai[1] = 0.0f;

        {
            float num211 = 0.2f;
            float num212 = 0.1f;
            float num213 = 4.0f;
            float num214 = 1.5f;
            if (type == 48 || type == 62 || type == 66) {
                num211 = 0.12f;
                num212 = 0.07f;
                num213 = 3.0f;
                num214 = 1.25f;
            }
            if (npc->ai[1] > 1000.0f)
                npc->ai[1] = 0.0f;
            npc->ai[2] += 1.0f;
            if (npc->ai[2] > 0.0f) {
                if (npc->velocity.y < num214)
                    npc->velocity.y += num212;
            } else if (npc->velocity.y > 0.0f - num214) {
                npc->velocity.y -= num212;
            }
            if (npc->ai[2] < -150.0f || npc->ai[2] > 150.0f) {
                if (npc->velocity.x < num213)
                    npc->velocity.x += num211;
            } else if (npc->velocity.x > 0.0f - num213) {
                npc->velocity.x -= num211;
            }
            if (npc->ai[2] > 300.0f)
                npc->ai[2] = -300.0f;
        }
    }

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;

    if (type == 48) {
        /* Harpy feathers. NPC.cs 15601-15621. */
        npc->ai[0] += 1.0f;
        if (npc->ai[0] == 30.0f || npc->ai[0] == 60.0f || npc->ai[0] == 90.0f) {
            if (style14_can_hit_player(sim, npc)) {
                const tr_tick_player_t *tp;
                float cx, cy, dx, dy, len;
                int32_t slot = -1;

                ti = npc->target;
                if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
                    ti = 0;
                tp = &sim->players[ti];
                cx = npc->position.x + (float)npc->width * 0.5f;
                cy = npc->position.y + (float)npc->height * 0.5f;
                dx = tp->position.x + (float)tp->width * 0.5f - cx
                    + (float)tr_rng_next_range(&sim->main_rand, -100, 101, 15607u);
                dy = tp->position.y + (float)tp->height * 0.5f - cy
                    + (float)tr_rng_next_range(&sim->main_rand, -100, 101, 15608u);
                len = (float)sqrt((double)(dx * dx + dy * dy));
                len = 6.0f / len;
                dx *= len;
                dy *= len;
                rc = tr_projectile_new(sim, cx, cy, dx, dy, 38, 15, 0.0f,
                                       sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                       &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                rc = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                    sim->projectiles[slot].time_left = 300;
            }
        } else if (npc->ai[0] >= (float)(400 + tr_rng_next_max(&sim->main_rand, 400, 15619u))) {
            npc->ai[0] = 0.0f;
        }
    }
    if (type == 62 || type == 66) {
        /* Demon Scythe volleys. NPC.cs 15624-15645 (critters lane). */
        npc->ai[0] += 1.0f;
        if (npc->ai[0] == 20.0f || npc->ai[0] == 40.0f || npc->ai[0] == 60.0f
            || npc->ai[0] == 80.0f) {
            if (style14_can_hit_player(sim, npc)) {
                tr_tick_player_t *tp;
                float vx = npc->position.x + (float)npc->width * 0.5f;
                float vy = npc->position.y + (float)npc->height * 0.5f;
                float n223, n224, n225;
                int32_t slot = -1;
                int rc2;
                ti = npc->target;
                if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
                    ti = 0;
                tp = &sim->players[ti];
                n223 = tp->position.x + (float)tp->width * 0.5f - vx
                    + (float)tr_rng_next_range(&sim->main_rand, -100, 101, 15629u);
                n224 = tp->position.y + (float)tp->height * 0.5f - vy
                    + (float)tr_rng_next_range(&sim->main_rand, -100, 101, 15630u);
                n225 = (float)sqrt((double)(n223 * n223 + n224 * n224));
                n225 = 0.2f / n225;
                n223 *= n225;
                n224 *= n225;
                rc2 = tr_projectile_new(sim, vx, vy, n223, n224, 44, 21, 0.0f,
                                        sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                rc2 = tr_npc_projectile_from_npc(sim, npc, slot);
                if (rc2 != TR_TICK_OK)
                    return rc2;
                if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                    sim->projectiles[slot].time_left = 300;
            }
        } else if (npc->ai[0] >= (float)(300 + tr_rng_next_max(&sim->main_rand, 300, 15643u))) {
            npc->ai[0] = 0.0f;
        }
    }
    if (type != 156)
        return TR_TICK_OK;
    /* Red Devil trident. NPC.cs 15647-15672. */
    npc->ai[0] += 1.0f;
    if (npc->ai[0] == 20.0f || npc->ai[0] == 40.0f || npc->ai[0] == 60.0f
        || npc->ai[0] == 80.0f || npc->ai[0] == 100.0f) {
        if (style14_can_hit_player(sim, npc)) {
            const tr_tick_player_t *tp;
            int32_t t156 = npc->target;
            float vx = npc->position.x + (float)npc->width * 0.5f;
            float vy = npc->position.y + (float)npc->height * 0.5f;
            float n230, n231, n232;
            int32_t slot = -1;
            if (t156 < 0 || t156 >= TR_TICK_SIM_PLAYER_CAP)
                t156 = 0;
            tp = &sim->players[t156];
            n230 = tp->position.x + (float)tp->width * 0.5f - vx
                + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 15652u);
            n231 = tp->position.y + (float)tp->height * 0.5f - vy
                + (float)tr_rng_next_range(&sim->main_rand, -50, 51, 15653u);
            n232 = (float)sqrt((double)(n230 * n230 + n231 * n231));
            n232 = 0.2f / n232;
            n230 *= n232;
            n231 *= n232;
            vx += npc->velocity.x * 5.0f;
            vy += npc->velocity.y * 5.0f;
            rc = tr_projectile_new(sim, vx + n230 * 100.0f, vy + n231 * 100.0f, n230, n231,
                                   115, 80, 0.0f, sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                   &slot);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_projectile_from_npc(sim, npc, slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                sim->projectiles[slot].time_left = 300;
        }
    } else if (npc->ai[0] >= (float)(250 + tr_rng_next_max(&sim->main_rand, 250, 15668u))) {
        npc->ai[0] = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_npc_find_frame_style14(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;
    int32_t num292;
    int32_t num293;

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
    case 121:
    case 660: {
        /* Slimer, Heavenly Slime. NPC.cs 56227-56262 (critters lane). */
        if (npc->local_ai[0] == 0.0f) {
            npc->local_ai[0] = 1.0f;
            npc->frame.y = num * 2;
        }
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= (type == 660 ? 6.0 : 8.0)) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * sim->world.npc_frame_count[type])
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    case 62:
    case 66: {
        /* Demons. NPC.cs 56119-56131 (critters lane). */
        int32_t num227;
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 25.0)
            npc->frame_counter = 0.0;
        num227 = (int32_t)(npc->frame_counter / 5.0);
        npc->frame.y = num227 * num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    case 150:
    case 151:
    case 152:
    case 158:
    case 226: {
        /* VanillaFindFrame ice bat / hellbat group. NPC.cs 56704-56732. */
        int32_t dslot = 6000;
        int rc;

        if (type == 151) {
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                 npc->width, npc->height, 6,
                                 npc->velocity.x * 0.2f, npc->velocity.y * 0.2f,
                                 100, 0, 0, 0, 0, 2.0f, &dslot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (type == 150 && tr_rng_next_max(&sim->main_rand, 10, 56713u) == 0) {
            rc = tr_npc_dust_new(sim, npc->position.x, npc->position.y,
                                 npc->width, npc->height, 67,
                                 npc->velocity.x * 0.5f, npc->velocity.y * 0.5f,
                                 90, 0, 0, 0, 0, 1.5f, &dslot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, dslot, 0.2f, 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, dslot, "noLight", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 6.0) {
            npc->frame.y += num;
            npc->frame_counter = 0.0;
        }
        if (npc->frame.y >= num * 4)
            npc->frame.y = 0;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    }
    case 48:
    case 49:
    case 51:
    case 60:
    case 93:
    case 137:
    case 634:
        /* VanillaFindFrame bat/harpy group. NPC.cs 56733-56789. */
        if (type == 60) {
            /* Hellbat fire. NPC.cs 56747-56750 (critters lane): real
             * Dust.NewDust; off-screen it returns the dummy 6000. */
            int32_t ds = 6000;
            int frc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                      npc->height, 6, npc->velocity.x * 0.2f,
                                      npc->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (frc == TR_TICK_OK)
                frc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (frc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return frc;
            }
        }
        if (type == 634 && tr_rng_next_max(&sim->main_rand, 10, 56753u) == 0) {
            /* NPC.cs 56753-56758. */
            int32_t ds = 6000;
            int frc = tr_npc_dust_new(sim, npc->position.x, npc->position.y, npc->width,
                                      npc->height, 165, npc->velocity.x, npc->velocity.y, 50,
                                      0, 0, 0, 0, 1.0f, &ds);
            if (frc == TR_TICK_OK)
                frc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (frc == TR_TICK_OK)
                frc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (frc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return frc;
            }
        }
        if (npc->velocity.x > 0.0f)
            npc->sprite_direction = 1;
        if (npc->velocity.x < 0.0f)
            npc->sprite_direction = -1;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        num292 = 6;
        if (type < 0 || type >= 688) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FindFrame type NPC.cs 56774");
        }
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    case 156:
        /* Red Devil. NPC.cs 56133-56143. */
        npc->sprite_direction = npc->direction;
        npc->rotation = npc->velocity.x * 0.1f;
        npc->frame_counter += 1.0;
        if (npc->frame_counter >= 20.0)
            npc->frame_counter = 0.0;
        npc->frame.y = ((int32_t)npc->frame_counter / 4) * num;
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return TR_TICK_OK;
    default:
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-14 type NPC.cs 56733");
    }
}
