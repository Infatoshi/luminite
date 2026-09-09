/* Exact port of the inline aiStyle 57 body (Mourning Wood / Everscream).
 * Oracle: NPC.cs 23475-23732. Census ai_styles.json style=57.
 * Types: 325 Mourning Wood, 344 Everscream.
 * FindFrame: NPC.cs 55065-55108. Lighting.AddLight is presentation.
 * Day despawn, type-344 dust/shot, and unreached ai[0] 2/3/4 NewProjectile
 * paths stay fail-closed until a fixture reaches them. */

#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/npc.h"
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

static int style57_fire_greek(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              float x, float y, float vx, float vy,
                              int32_t damage, uint32_t line)
{
    int32_t slot;
    tr_tick_projectile_t *proj;
    int rc;

    /* Projectile.NewProjectile type 325 (GreekFire1). NPC.cs 23564 / 23644.
     * GetSpawnSource_ForProjectile is EntitySource_Parent(this). NPC.cs 74013.
     * NPCtoBanner(325/344) default 0. Item.cs 2636-2640. */
    rc = tr_projectile_new(sim, x, y, vx, vy, 325, damage, 0.0f,
                           sim->world.my_player, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_PROJECTILE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "AI_057 NewProjectile slot %d NPC.cs %u",
                                (int)slot, line);
    proj = &sim->projectiles[slot];
    /* ApplyStatsFromSource. Projectile.TML.cs 121. */
    proj->original_damage = proj->damage;
    /* FindBannerToAssociateTo. Projectile.cs 9381-9388. */
    proj->banner_id_to_respond_to = 0;
    (void)npc;
    return TR_TICK_OK;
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

    /* Lighting.AddLight is presentation. NPC.cs 23490-23494. */

    if (sim->world.day_time) {
        /* EncourageDespawn(10) plus num877 = 8. NPC.cs 23496-23498. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_057 day despawn NPC.cs 23496");
    } else if (npc->ai[0] == 0.0f) {
        npc->ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.5)
            npc->ai[1] += 1.0f;
        if ((double)npc->life < (double)npc->life_max * 0.25)
            npc->ai[1] += 1.0f;
        if (npc->ai[1] >= 300.0f && sim->world.net_mode != 1) {
            /* Main.rand.Next(1, 3) or Next(3, 5). NPC.cs 23508-23515. */
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_057 ai[0] select NPC.cs 23508");
        }
    } else if (npc->ai[0] == 1.0f) {
        if (npc->type == 344) {
            /* Dust.NewDust plus projectile 345. NPC.cs 23519-23548. */
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented AI_057 type 344 ai[0]=1 NPC.cs 23519");
        }
        flag45 = 1;
        npc->ai[1] += 1.0f;
        if (fmodf(npc->ai[1], 15.0f) == 0.0f) {
            float vector111_x;
            float vector111_y;
            float num884;
            float num885;
            float num886;
            float num887;

            vector111_x = npc->position.x + (float)npc->width * 0.5f;
            vector111_y = npc->position.y + (float)npc->height * 0.5f + 30.0f;
            pl = player_at(sim, npc->target);
            if (!pl)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "AI_057 missing player NPC.cs 23555");
            num884 = pl->position.x + (float)pl->width * 0.5f - vector111_x;
            num885 = pl->position.y - vector111_y;
            num886 = (float)sqrt((double)(num884 * num884 + num885 * num885));
            num887 = 10.0f;
            num886 = num887 / num886;
            num884 *= num886;
            num885 *= num886;
            num884 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23562u)
                * 0.01f;
            num885 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, -20, 21, 23563u)
                * 0.01f;
            rc = style57_fire_greek(sim, npc, vector111_x, vector111_y,
                                    num884, num885, 50, 23564u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->ai[1] >= 120.0f) {
            npc->ai[1] = 0.0f;
            npc->ai[0] = 0.0f;
        }
    } else if (npc->ai[0] == 2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_057 ai[0]=2 NPC.cs 23573");
    } else if (npc->ai[0] == 3.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_057 ai[0]=3 NPC.cs 23630");
    } else if (npc->ai[0] == 4.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_057 ai[0]=4 NPC.cs 23652");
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
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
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
