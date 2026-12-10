/* Exact port of NPC.AI_002_FloatingEye for census style-2 types.
 * Oracle: NPC.cs 39439-39758. Census ai_styles.json style=2. */

#include "terraria/dust_cull.h"
#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style2_types[] = {
    2, 116, 133, 170, 171, 180, 190, 191, 192, 193, 194, 317, 318
};

int tr_npc_style2_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style2_types) / sizeof(k_style2_types[0]); i++) {
        if (k_style2_types[i] == type)
            return 1;
    }
    return 0;
}

static int zone_graveyard(const tr_tick_player_t *pl)
{
    /* Player.ZoneGraveyard. Player.cs 2633-2639. zone4 bit 6. */
    return (pl->zone4.value & (uint8_t)(1u << 6)) != 0;
}

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay. Main.cs 54525-54530. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

static int floating_eye_discouraged(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    int32_t type;
    int32_t ti;
    /* DespawnEncouragement_AIStyle2_FloatingEye_IsDiscouraged. NPC.cs 39778-39787. */
    ti = npc->target;
    if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
        ti = 0;
    if (zone_graveyard(&sim->players[ti]))
        return 0;
    if (!is_it_day(sim))
        return 0;
    if ((double)npc->position.y > sim->world.world_surface * 16.0)
        return 0;
    type = npc->type;
    if (type != 2 && type != 133 && type != 190 && type != 191 && type != 192
        && type != 193 && type != 194 && type != 317)
        return type == 318;
    return 1;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
}

/* Flying-eye axis steering, NPC.cs 39604-39690 shape: accelerate by acc
 * toward the facing side, extra when beyond the cap, and "back" when moving
 * the other way (added with the facing sign; the C# adds +back when facing
 * -1 for the eyes and subtracts 0.2 for type 116, so back is signed). */
static void steer_x(tr_tick_npc_t *npc, float cap, float acc, float extra, float back)
{
    if (npc->direction == -1 && npc->velocity.x > -cap) {
        npc->velocity.x -= acc;
        if (npc->velocity.x > cap)
            npc->velocity.x -= extra;
        else if (npc->velocity.x > 0.0f)
            npc->velocity.x += back;
        if (npc->velocity.x < -cap)
            npc->velocity.x = -cap;
    } else if (npc->direction == 1 && npc->velocity.x < cap) {
        npc->velocity.x += acc;
        if (npc->velocity.x < -cap)
            npc->velocity.x += extra;
        else if (npc->velocity.x < 0.0f)
            npc->velocity.x -= back;
        if (npc->velocity.x > cap)
            npc->velocity.x = cap;
    }
}

static void steer_y(tr_tick_npc_t *npc, float cap, float acc, float extra, float back)
{
    if (npc->direction_y == -1 && npc->velocity.y > -cap) {
        npc->velocity.y -= acc;
        if (npc->velocity.y > cap)
            npc->velocity.y -= extra;
        else if (npc->velocity.y > 0.0f)
            npc->velocity.y += back;
        if (npc->velocity.y < -cap)
            npc->velocity.y = -cap;
    } else if (npc->direction_y == 1 && npc->velocity.y < cap) {
        npc->velocity.y += acc;
        if (npc->velocity.y < -cap)
            npc->velocity.y += extra;
        else if (npc->velocity.y < 0.0f)
            npc->velocity.y -= back;
        if (npc->velocity.y > cap)
            npc->velocity.y = cap;
    }
}

int tr_npc_ai_style_002(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_002 has no sim");

    type = npc->type;

    /* NPC.cs 39441-39442. PlaySound is presentation; Next(1000) still runs. */
    if ((type == 170 || type == 171 || type == 180)
        && tr_rng_next_max(&sim->main_rand, 1000, 39441u) == 0) {
        /* SoundEngine.PlaySound skipped under dedServ. */
    }

    npc->no_gravity = 1;
    if (!npc->no_tile_collide) {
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
    }

    if (floating_eye_discouraged(sim, npc)) {
        encourage_despawn(npc, 10);
        npc->direction_y = -1;
        if (npc->velocity.y > 0.0f)
            npc->direction = 1;
        npc->direction = -1;
        if (npc->velocity.x > 0.0f)
            npc->direction = 1;
    } else {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }

    if (type == 170 || type == 171 || type == 180) {
        /* Pigrons. NPC.cs 39479-39549 (critters lane). */
        const tr_tick_player_t *tp;
        tr_collision_query_t cq;
        int32_t ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        tp = &sim->players[ti];
        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        if (tr_collision_can_hit(&cq, npc->position.x, npc->position.y, npc->width,
                                 npc->height, tp->position.x, tp->position.y,
                                 tp->width, tp->height)) {
            if (npc->ai[1] > 0.0f) {
                tr_collision_ctx_t ctx;
                memset(&ctx, 0, sizeof(ctx));
                ctx.world = &sim->ck->world;
                ctx.max_tiles_x = sim->world.max_tiles_x;
                ctx.max_tiles_y = sim->world.max_tiles_y;
                if (!tr_collision_solid_collision(&ctx,
                                                  (tr_vec2_t){ npc->position.x, npc->position.y },
                                                  npc->width, npc->height)) {
                    npc->ai[1] = 0.0f;
                    npc->ai[0] = 0.0f;
                    npc->net_update = 1;
                }
            }
        } else if (npc->ai[1] == 0.0f) {
            npc->ai[0] += 1.0f;
        }
        if (npc->ai[0] >= 300.0f) {
            npc->ai[1] = 1.0f;
            npc->ai[0] = 0.0f;
            npc->net_update = 1;
        }
        if (npc->ai[1] == 0.0f) {
            npc->alpha = 0;
            npc->no_tile_collide = 0;
        } else {
            npc->wet = 0;
            npc->alpha = 200;
            npc->no_tile_collide = 1;
        }
        npc->rotation = npc->velocity.y * 0.1f * (float)npc->direction;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        ti = npc->target;
        if (ti < 0 || ti >= TR_TICK_SIM_PLAYER_CAP)
            ti = 0;
        tp = &sim->players[ti];
        if (npc->direction == -1 && npc->velocity.x > -4.0f
            && npc->position.x > tp->position.x + (float)tp->width) {
            npc->velocity.x -= 0.08f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x -= 0.04f;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x -= 0.2f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x = -4.0f;
        } else if (npc->direction == 1 && npc->velocity.x < 4.0f
                   && npc->position.x + (float)npc->width < tp->position.x) {
            npc->velocity.x += 0.08f;
            if (npc->velocity.x < -4.0f)
                npc->velocity.x += 0.04f;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x += 0.2f;
            if (npc->velocity.x > 4.0f)
                npc->velocity.x = 4.0f;
        }
        if (npc->direction_y == -1 && npc->velocity.y > -2.5f
            && npc->position.y > tp->position.y + (float)tp->height) {
            npc->velocity.y -= 0.1f;
            if (npc->velocity.y > 2.5f)
                npc->velocity.y -= 0.05f;
            else if (npc->velocity.y > 0.0f)
                npc->velocity.y -= 0.15f;
            if (npc->velocity.y < -2.5f)
                npc->velocity.y = -2.5f;
        } else if (npc->direction_y == 1 && npc->velocity.y < 2.5f
                   && npc->position.y + (float)npc->height < tp->position.y) {
            npc->velocity.y += 0.1f;
            if (npc->velocity.y < -2.5f)
                npc->velocity.y += 0.05f;
            else if (npc->velocity.y < 0.0f)
                npc->velocity.y += 0.15f;
            if (npc->velocity.y > 2.5f)
                npc->velocity.y = 2.5f;
        }
    } else if (type == 116) {
        /* The Hungry II. NPC.cs 39551-39602 (critters lane). */
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
        rc = tr_light_add(sim, (int32_t)(npc->position.x + (float)(npc->width / 2)) / 16,
                          (int32_t)(npc->position.y + (float)(npc->height / 2)) / 16,
                          0.3f, 0.2f, 0.1f);
        if (rc != TR_TICK_OK) return rc;
        steer_x(npc, 6.0f, 0.1f, 0.1f, -0.2f);
        if (npc->direction_y == -1 && npc->velocity.y > -2.5f) {
            npc->velocity.y -= 0.04f;
            if (npc->velocity.y > 2.5f)
                npc->velocity.y -= 0.05f;
            else if (npc->velocity.y > 0.0f)
                npc->velocity.y -= 0.15f;
            if (npc->velocity.y < -2.5f)
                npc->velocity.y = -2.5f;
        } else if (npc->direction_y == 1 && npc->velocity.y < 1.5f) {
            npc->velocity.y += 0.04f;
            if (npc->velocity.y < -2.5f)
                npc->velocity.y += 0.05f;
            else if (npc->velocity.y < 0.0f)
                npc->velocity.y += 0.15f;
            if (npc->velocity.y > 2.5f)
                npc->velocity.y = 2.5f;
        }
        if (tr_rng_next_max(&sim->main_rand, 40, 39596u) == 0) {
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, npc->position.x + npc->net_offset.x,
                                 npc->position.y + npc->net_offset.y
                                     + (float)npc->height * 0.25f,
                                 npc->width, (int32_t)((float)npc->height * 0.5f), 5,
                                 npc->velocity.x, 2.0f, 0, 0, 0, 0, 0, 1.0f, &dslot);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, dslot, 0.5f, 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (type == 133) {
        /* Wandering Eye. NPC.cs 39604-39690 (critters lane). */
        if ((double)npc->life < (double)npc->life_max * 0.5) {
            steer_x(npc, 6.0f, 0.1f, 0.1f, 0.05f);
            steer_y(npc, 4.0f, 0.1f, 0.1f, 0.05f);
        } else {
            steer_x(npc, 4.0f, 0.1f, 0.1f, 0.05f);
            steer_y(npc, 1.5f, 0.04f, 0.05f, 0.03f);
        }
    } else
    /* Generic flying-eye steering. NPC.cs 39692-39737. */
    {
        float num2 = 4.0f;
        float num3 = 1.5f;
        num2 *= 1.0f + (1.0f - npc->scale);
        num3 *= 1.0f + (1.0f - npc->scale);
        if (npc->direction == -1 && npc->velocity.x > 0.0f - num2) {
            npc->velocity.x -= 0.1f;
            if (npc->velocity.x > num2)
                npc->velocity.x -= 0.1f;
            else if (npc->velocity.x > 0.0f)
                npc->velocity.x += 0.05f;
            if (npc->velocity.x < 0.0f - num2)
                npc->velocity.x = 0.0f - num2;
        } else if (npc->direction == 1 && npc->velocity.x < num2) {
            npc->velocity.x += 0.1f;
            if (npc->velocity.x < 0.0f - num2)
                npc->velocity.x += 0.1f;
            else if (npc->velocity.x < 0.0f)
                npc->velocity.x -= 0.05f;
            if (npc->velocity.x > num2)
                npc->velocity.x = num2;
        }
        if (npc->direction_y == -1 && npc->velocity.y > 0.0f - num3) {
            npc->velocity.y -= 0.04f;
            if (npc->velocity.y > num3)
                npc->velocity.y -= 0.05f;
            else if (npc->velocity.y > 0.0f)
                npc->velocity.y += 0.03f;
            if (npc->velocity.y < 0.0f - num3)
                npc->velocity.y = 0.0f - num3;
        } else if (npc->direction_y == 1 && npc->velocity.y < num3) {
            npc->velocity.y += 0.04f;
            if (npc->velocity.y < 0.0f - num3)
                npc->velocity.y += 0.05f;
            else if (npc->velocity.y < 0.0f)
                npc->velocity.y -= 0.03f;
            if (npc->velocity.y > num3)
                npc->velocity.y = num3;
        }
    }

    /* NPC.cs 39740-39746. Dust.NewDust screen-culls before any RNG. */
    if ((type == 2 || type == 133 || type == 190 || type == 191 || type == 192
         || type == 193 || type == 194)
        && tr_rng_next_max(&sim->main_rand, 40, 39740u) == 0) {
        int32_t dslot = 6000;
        float px = npc->position.x + npc->net_offset.x;
        float py = npc->position.y + npc->net_offset.y;

        rc = tr_npc_dust_new(sim, px, py + (float)npc->height * 0.25f,
                             npc->width,
                             (int32_t)((float)npc->height * 0.5f), 5,
                             npc->velocity.x, 2.0f, 0, 0, 0, 0, 0, 1.0f,
                             &dslot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_velocity(sim, dslot, 0.5f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->wet && type != 170 && type != 171 && type != 172) {
        if (npc->velocity.y > 0.0f)
            npc->velocity.y *= 0.95f;
        npc->velocity.y -= 0.5f;
        if (npc->velocity.y < -4.0f)
            npc->velocity.y = -4.0f;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK) return rc;
    }
    return TR_TICK_OK;
}
