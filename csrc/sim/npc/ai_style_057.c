/* Exact port of the inline aiStyle 57 body (Mourning Wood / Everscream).
 * Oracle: NPC.cs 23475-23732. Census ai_styles.json style=57.
 * Types: 325 Mourning Wood, 344 Everscream.
 * FindFrame: NPC.cs 55065-55108. Lighting.AddLight is presentation.
 * Day despawn, type-344 dust/shot, and unreached ai[0] 2/3/4 NewProjectile
 * paths stay fail-closed until a fixture reaches them. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style57_types[] = {
    325, 344
};

int tr_npc_style57_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style57_types) / sizeof(k_style57_types[0]); i++) {
        if (k_style57_types[i] == type)
            return 1;
    }
    return 0;
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int style57_feet_solid(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num909 = 80;
    int32_t num910 = 20;

    /* Collision.SolidCollision(vector116, 80, 20). NPC.cs 23698-23708. */
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    pos.x = npc->position.x + (float)(npc->width / 2) - (float)(num909 / 2);
    pos.y = npc->position.y + (float)npc->height - (float)num910;
    return tr_collision_solid_collision(&ctx, pos, num909, num910);
}

/* Projectile.NewProjectile from AI_057 with the NPC source bookkeeping. */
static int style57_shoot(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float x, float y, float vx,
                         float vy, int32_t type, int32_t damage, float ai0, float ai1)
{
    int32_t ps = 1000;
    int rc = tr_projectile_new(sim, x, y, vx, vy, type, damage, 0.0f, sim->world.my_player, ai0,
                               ai1, 0.0f, &ps);

    if (rc == TR_TICK_OK)
        rc = tr_npc_projectile_from_npc(sim, npc, ps);
    return rc;
}

int tr_npc_ai_style_057(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float num877;
    int flag45;
    int rc;
    tr_tick_player_t *pl;
    float npc_cx;
    float pl_cx;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_057 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_057 has no checkpoint");
    if (!tr_npc_style57_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=57 NPC.cs 23475",
                                (int)npc->type);

    /* NPC.cs 23477-23480. */
    num877 = 2.0f;
    npc->no_gravity = 1;
    npc->no_tile_collide = 1;
    if (!sim->world.day_time) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }

    flag45 = 0;
    if ((double)npc->life < (double)npc->life_max * 0.75)
        num877 = 3.0f;
    if ((double)npc->life < (double)npc->life_max * 0.5)
        num877 = 4.0f;

    {
        /* Lighting.AddLight(Bottom + (0, -30), ...). NPC.cs 23490-23494. */
        float bx = npc->position.x + (float)(npc->width / 2);
        float by = npc->position.y + (float)npc->height - 30.0f;
        int lrc = TR_TICK_OK;
        if (npc->type == 344)
            lrc = tr_light_add_pos(sim, bx, by, 0.3f, 0.16f, 0.125f);
        if (lrc == TR_TICK_OK && npc->type == 325)
            lrc = tr_light_add_pos(sim, bx, by, 0.3f, 0.125f, 0.06f);
        if (lrc != TR_TICK_OK)
            return lrc;
    }

    if (sim->world.day_time) {
        /* EncourageDespawn(10), num877 = 8. NPC.cs 23496-23499. */
        if (npc->time_left > 10)
            npc->time_left = 10;
        npc->despawn_encouraged = 1;
        num877 = 8.0f;
    } else if (npc->ai[0] == 0.0f) {
        npc->ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 300.0f && sim->world.net_mode != 1) {
            /* NPC.cs 23508-23515. */
            npc->ai[1] = 0.0f;
            if ((double)npc->life < (double)npc->life_max * 0.25 && npc->type != 344)
                npc->ai[0] = (float)tr_rng_next_range(&sim->main_rand, 3, 5, 23511u);
            else
                npc->ai[0] = (float)tr_rng_next_range(&sim->main_rand, 1, 3, 23513u);
            npc->net_update = 1;
        }
    } else {
        pl = player_at(sim, npc->target);
        if (!pl)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "AI_057 missing player NPC.cs 23519");
        if (npc->ai[0] == 1.0f && npc->type == 344) {
            /* Everscream needles. NPC.cs 23519-23548. */
            if (tr_rng_next_max(&sim->main_rand, 5, 23520u) == 0) {
                /* position + NextVector2Square(0, 1) * Size - (1, 2). */
                float qx = (1.0f - 0.0f) * (float)tr_rng_next_double(&sim->main_rand, 23521u) + 0.0f;
                float qy = (1.0f - 0.0f) * (float)tr_rng_next_double(&sim->main_rand, 23521u) + 0.0f;
                int32_t ds = 6000;

                rc = tr_npc_dust_new(sim, npc->position.x + qx * (float)npc->width - 1.0f,
                                     npc->position.y + qy * (float)npc->height - 2.0f, 10, 14,
                                     245, 0.0f, 0.0f, 254, 0, 0, 0, 0, 0.25f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            flag45 = 1;
            npc->ai[1] += 1.0f;
            if (fmodf(npc->ai[1], 5.0f) == 0.0f) {
                float vx0 = npc->position.x + 20.0f
                    + (float)tr_rng_next_max(&sim->main_rand, npc->width - 40, 23529u);
                float vy0 = npc->position.y + 20.0f
                    + (float)tr_rng_next_max(&sim->main_rand, npc->height - 40, 23529u);
                float a = pl->position.x + (float)pl->width * 0.5f - vx0;
                float b = pl->position.y - vy0;
                float d;

                a += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 23532u);
                b += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 23533u);
                b -= fabsf(a) * ((float)tr_rng_next_range(&sim->main_rand, 0, 21, 23534u) * 0.01f);
                d = (float)sqrt((double)(a * a + b * b));
                d = 12.5f / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23540u) * 0.02f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23541u) * 0.02f;
                rc = style57_shoot(sim, npc, vx0, vy0, a, b, 345, 43,
                                   (float)tr_rng_next_range(&sim->main_rand, 0, 31, 23542u), 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 180.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 0.0f;
            }
        } else if (npc->ai[0] == 1.0f) {
            /* NPC.cs 23550-23569. */
            flag45 = 1;
            npc->ai[1] += 1.0f;
            if (fmodf(npc->ai[1], 15.0f) == 0.0f) {
                float vx0 = npc->position.x + (float)npc->width * 0.5f;
                float vy0 = npc->position.y + (float)npc->height * 0.5f + 30.0f;
                float a = pl->position.x + (float)pl->width * 0.5f - vx0;
                float b = pl->position.y - vy0;
                float d = (float)sqrt((double)(a * a + b * b));

                d = 10.0f / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23562u) * 0.01f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23563u) * 0.01f;
                rc = style57_shoot(sim, npc, vx0, vy0, a, b, 325, 50, 0.0f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 120.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 0.0f;
            }
        } else if (npc->ai[0] == 2.0f) {
            /* NPC.cs 23573-23628. */
            int ev = npc->type == 344;

            flag45 = 1;
            npc->ai[1] += 1.0f;
            if (npc->ai[1] > 60.0f && npc->ai[1] < 240.0f
                && fmodf(npc->ai[1], ev ? 15.0f : 8.0f) == 0.0f) {
                float sp = ev ? 4.5f : 10.0f;
                float vx0, vy0, a, b, d;

                if (ev) {
                    vx0 = npc->position.x + 20.0f
                        + (float)tr_rng_next_max(&sim->main_rand, npc->width - 40, 23580u);
                    vy0 = npc->position.y + 60.0f
                        + (float)tr_rng_next_max(&sim->main_rand, npc->height - 80, 23580u);
                } else {
                    vx0 = npc->position.x + (float)npc->width * 0.5f;
                    vy0 = npc->position.y + (float)npc->height * 0.5f + 30.0f;
                }
                a = pl->position.x + (float)pl->width * 0.5f - vx0;
                b = pl->position.y - vy0;
                b -= fabsf(a) * 0.3f;
                sp += fabsf(a) * 0.004f;
                if (!ev && sp > 14.0f)
                    sp = 14.0f;
                a += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 23585u);
                b -= (float)tr_rng_next_range(&sim->main_rand, 50, 201, 23586u);
                d = (float)sqrt((double)(a * a + b * b));
                d = sp / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23592u) * 0.01f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23593u) * 0.01f;
                if (ev)
                    rc = style57_shoot(sim, npc, vx0, vy0, a, b, 346, 57, 0.0f,
                                       (float)tr_rng_next_max(&sim->main_rand, 2, 23594u));
                else
                    rc = style57_shoot(sim, npc, vx0, vy0, a, b,
                                       tr_rng_next_range(&sim->main_rand, 326, 329, 23621u), 40,
                                       0.0f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 300.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 0.0f;
            }
        } else if (npc->ai[0] == 3.0f) {
            /* NPC.cs 23630-23650. */
            num877 = 4.0f;
            npc->ai[1] += 1.0f;
            if (fmodf(npc->ai[1], 30.0f) == 0.0f) {
                float vx0 = npc->position.x + (float)npc->width * 0.5f;
                float vy0 = npc->position.y + (float)npc->height * 0.5f + 30.0f;
                float a = pl->position.x + (float)pl->width * 0.5f - vx0;
                float b = pl->position.y - vy0;
                float d = (float)sqrt((double)(a * a + b * b));

                d = 16.0f / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23641u) * 0.001f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23642u) * 0.001f;
                rc = style57_shoot(sim, npc, vx0, vy0, a, b, 325, 75, 0.0f, 0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 120.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 0.0f;
            }
        } else if (npc->ai[0] == 4.0f) {
            /* NPC.cs 23652-23679. */
            num877 = 4.0f;
            npc->ai[1] += 1.0f;
            if (fmodf(npc->ai[1], 10.0f) == 0.0f) {
                float sp = 12.0f;
                float vx0 = npc->position.x + (float)npc->width * 0.5f;
                float vy0 = npc->position.y + (float)npc->height * 0.5f + 30.0f;
                float a = pl->position.x + (float)pl->width * 0.5f - vx0;
                float b = pl->position.y - vy0;
                float d;

                b -= fabsf(a) * 0.2f;
                sp += fabsf(a) * 0.002f;
                if (sp > 16.0f)
                    sp = 16.0f;
                a += (float)tr_rng_next_range(&sim->main_rand, -50, 51, 23664u);
                b -= (float)tr_rng_next_range(&sim->main_rand, 50, 201, 23665u);
                d = (float)sqrt((double)(a * a + b * b));
                d = sp / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23671u) * 0.005f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 23672u) * 0.005f;
                rc = style57_shoot(sim, npc, vx0, vy0, a, b,
                                   tr_rng_next_range(&sim->main_rand, 326, 329, 23673u), 50, 0.0f,
                                   0.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (npc->ai[1] >= 240.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[0] = 0.0f;
            }
        }
    }

    pl = player_at(sim, npc->target);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_057 missing player NPC.cs 23682");

    npc_cx = npc->position.x + (float)(npc->width / 2);
    pl_cx = pl->position.x + (float)(pl->width / 2);
    if (fabsf(npc_cx - pl_cx) < 50.0f)
        flag45 = 1;

    if (flag45) {
        npc->velocity.x *= 0.9f;
        if ((double)npc->velocity.x > -0.1 && (double)npc->velocity.x < 0.1)
            npc->velocity.x = 0.0f;
    } else {
        if (npc->direction > 0)
            npc->velocity.x = (npc->velocity.x * 20.0f + num877) / 21.0f;
        if (npc->direction < 0)
            npc->velocity.x = (npc->velocity.x * 20.0f - num877) / 21.0f;
    }

    {
        int flag46 = 0;

        /* NPC.cs 23702-23703. */
        if (npc->position.x < pl->position.x
            && npc->position.x + (float)npc->width
                > pl->position.x + (float)pl->width
            && npc->position.y + (float)npc->height
                < pl->position.y + (float)pl->height - 16.0f)
            flag46 = 1;

        if (flag46) {
            npc->velocity.y += 0.5f;
        } else if (style57_feet_solid(sim, npc)) {
            if (npc->velocity.y > 0.0f)
                npc->velocity.y = 0.0f;
            if ((double)npc->velocity.y > -0.2)
                npc->velocity.y -= 0.025f;
            else
                npc->velocity.y -= 0.2f;
            if (npc->velocity.y < -4.0f)
                npc->velocity.y = -4.0f;
        } else {
            if (npc->velocity.y < 0.0f)
                npc->velocity.y = 0.0f;
            if ((double)npc->velocity.y < 0.1)
                npc->velocity.y += 0.025f;
            else
                npc->velocity.y += 0.5f;
        }
    }

    if (npc->velocity.y > 10.0f)
        npc->velocity.y = 10.0f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style57(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame cases 344 / 325. NPC.cs 55065-55108. */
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
    if (type == 344) {
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 9)
                npc->frame.y = 0;
        } else {
            npc->frame_counter += (double)fmaxf(1.0f, fabsf(npc->velocity.x) * 0.75f);
            if (npc->frame_counter > 5.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 9)
                npc->frame.y = 0;
        }
    } else if (type == 325) {
        if (npc->velocity.x == 0.0f) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y > num * 4)
                npc->frame.y = 0;
        } else {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y += num;
            }
            if (npc->frame.y < num * 5)
                npc->frame.y = num * 5;
            if (npc->frame.y > num * 9)
                npc->frame.y = num * 5;
        }
    } else {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-57 type NPC.cs 55065");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
