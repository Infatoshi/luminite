/* Exact port of the inline aiStyle 58 body (Pumpking).
 * Oracle: NPC.cs 23732-23858. Census ai_styles.json style=58 type 327.
 * Lighting.AddLight is presentation and has no RNG. NPC.cs 23742-23743.
 * Scythe NewNPC (type 328, NPC.cs 23771-23785) and pumpkin projectile
 * NewProjectile (NPC.cs 23751-23767) stay fail-closed until a fixture
 * reaches those slots. Day flee is ported; ai[1]==2 despawn is not. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style58_types[] = {
    327
};

int tr_npc_style58_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style58_types) / sizeof(k_style58_types[0]); i++) {
        if (k_style58_types[i] == type)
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

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int worldgen_solid_tile(tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile(i, j). WorldGen.cs 51917-51933. OOB/null catch is false. */
    const tr_world_t *w;
    uint32_t bits;
    int32_t type;
    size_t id;

    w = &sim->ck->world;
    if (!tile_in(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    bits = w->state[id].bits;
    if ((bits & TR_STATE_ACTIVE) == 0)
        return 0;
    type = (int32_t)w->tile_type[id];
    if (type < 0 || type >= 699)
        return -1;
    if (!sim->world.tile_solid[type])
        return 0;
    if (sim->world.tile_solid_top[type])
        return 0;
    if ((bits & TR_STATE_HALF_BLOCK) != 0)
        return 0;
    if ((bits & TR_STATE_SLOPE_MASK) != 0)
        return 0;
    if ((bits & TR_STATE_ACTUATED) != 0)
        return 0;
    return 1;
}

static int player_dead_or_far(const tr_tick_npc_t *npc, const tr_tick_player_t *pl)
{
    /* NPC.cs 23787. Abs of position, not center. */
    if (!pl)
        return 1;
    if (pl->dead)
        return 1;
    if (fabsf(npc->position.x - pl->position.x) > 2000.0f)
        return 1;
    if (fabsf(npc->position.y - pl->position.y) > 2000.0f)
        return 1;
    return 0;
}

static int fire_pumpkin(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    float vector117_x;
    float vector117_y;
    int32_t tx;
    int32_t ty;
    int solid;

    /* NPC.cs 23752-23767. SolidTile skip is exact. NewProjectile and its
     * five Main.rand sites stay fail-closed. */
    vector117_x = npc->position.x + (float)npc->width * 0.5f;
    vector117_y = npc->position.y + (float)npc->height * 0.5f + 30.0f;
    tx = tr_f32_to_i32(vector117_x) / 16;
    ty = tr_f32_to_i32(vector117_y) / 16;
    solid = worldgen_solid_tile(sim, tx, ty);
    if (solid < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SolidTile type NPC.cs 23754");
    if (solid)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Projectile.NewProjectile pumpkin NPC.cs 23767");
}

int tr_npc_ai_style_058(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    tr_tick_player_t *pl;
    float vector118_x;
    float vector118_y;
    float num917;
    float num918;
    float num919;
    float num920;
    float num921;
    float num922;
    float num923;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_058 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_058 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style58_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=58 NPC.cs 23732",
                                (int)type);

    /* NPC.cs 23734-23740. */
    npc->local_ai[0] += 1.0f;
    if (npc->local_ai[0] > 6.0f) {
        npc->local_ai[0] = 0.0f;
        npc->local_ai[1] += 1.0f;
        if (npc->local_ai[1] > 4.0f)
            npc->local_ai[1] = 0.0f;
    }

    /* Lighting.AddLight is presentation. NPC.cs 23742-23743. */

    if (sim->world.net_mode != 1) {
        /* NPC.cs 23745-23768. */
        npc->local_ai[2] += 1.0f;
        if (npc->local_ai[2] > 300.0f) {
            npc->ai[3] = (float)tr_rng_next_max(&sim->main_rand, 3, 23748u);
            npc->local_ai[2] = 0.0f;
        } else if (npc->ai[3] == 0.0f
                   && fmodf(npc->local_ai[2], 30.0f) == 0.0f
                   && npc->local_ai[2] > 30.0f) {
            rc = fire_pumpkin(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (npc->ai[0] == 0.0f && sim->world.net_mode != 1) {
        /* NPC.NewNPC two type-328 scythes. NPC.cs 23771-23785. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NewNPC type 328 scythe NPC.cs 23774");
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (player_dead_or_far(npc, pl)) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        ti = npc->target;
        pl = player_at(sim, ti);
        if (player_dead_or_far(npc, pl))
            npc->ai[1] = 2.0f;
    }

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_058 missing player NPC.cs 23787");

    if (sim->world.day_time) {
        /* NPC.cs 23793-23796. */
        npc->velocity.y += 0.3f;
        npc->velocity.x *= 0.9f;
    } else if (npc->ai[1] == 0.0f) {
        /* NPC.cs 23797-23830. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 300.0f) {
            if (npc->ai[3] != 1.0f) {
                npc->ai[1] = 0.0f;
                npc->ai[2] = 0.0f;
            } else {
                npc->ai[2] = 0.0f;
                npc->ai[1] = 1.0f;
                rc = tr_npc_target_closest(sim, npc, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                npc->net_update = 1;
                ti = npc->target;
                pl = player_at(sim, ti);
                if (!pl)
                    pl = player_at(sim, 0);
                if (!pl)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "AI_058 missing player after timer NPC.cs 23807");
            }
        }

        vector118_x = npc->position.x + (float)npc->width * 0.5f;
        vector118_y = npc->position.y + (float)npc->height * 0.5f;
        num917 = pl->position.x + (float)(pl->width / 2) - vector118_x;
        num918 = pl->position.y + (float)(pl->height / 2) - 200.0f - vector118_y;
        num919 = (float)sqrt((double)(num917 * num917 + num918 * num918));
        num920 = 6.0f;
        if (npc->ai[3] == 1.0f) {
            if (num919 > 900.0f)
                num920 = 12.0f;
            else if (num919 > 600.0f)
                num920 = 10.0f;
            else if (num919 > 300.0f)
                num920 = 8.0f;
        }
        if (num919 > 50.0f) {
            num919 = num920 / num919;
            npc->velocity.x = (npc->velocity.x * 14.0f + num917 * num919) / 15.0f;
            npc->velocity.y = (npc->velocity.y * 14.0f + num918 * num919) / 15.0f;
        }
    } else if (npc->ai[1] == 1.0f) {
        /* NPC.cs 23832-23845. */
        npc->ai[2] += 1.0f;
        if (npc->ai[2] >= 600.0f || npc->ai[3] != 1.0f) {
            npc->ai[2] = 0.0f;
            npc->ai[1] = 0.0f;
        }

        vector118_x = npc->position.x + (float)npc->width * 0.5f;
        vector118_y = npc->position.y + (float)npc->height * 0.5f;
        num921 = pl->position.x + (float)(pl->width / 2) - vector118_x;
        num922 = pl->position.y + (float)(pl->height / 2) - vector118_y;
        num923 = (float)sqrt((double)(num921 * num921 + num922 * num922));
        num923 = 16.0f / num923;
        npc->velocity.x = (npc->velocity.x * 49.0f + num921 * num923) / 50.0f;
        npc->velocity.y = (npc->velocity.y * 49.0f + num922 * num923) / 50.0f;
    } else if (npc->ai[1] == 2.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_058 despawn ai[1]==2 NPC.cs 23847");
    }

    /* NPC.cs 23857. */
    npc->rotation = npc->velocity.x * -0.02f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style58(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 327. NPC.cs 54950-54985. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented client FindFrame texture NPC.cs 50539");
    }
    if (!tr_npc_style58_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-58 type NPC.cs 54950");
    }

    if (npc->ai[3] == 0.0f) {
        if (npc->frame.y > num * 5)
            npc->frame_counter += 1.0;
        else if (npc->frame.y > 0)
            npc->frame_counter -= 1.0;
    } else if (npc->ai[3] == 1.0f) {
        if (npc->frame.y > num * 10)
            npc->frame_counter += 1.0;
        else if (npc->frame.y > num * 4)
            npc->frame_counter -= 1.0;
        else if (npc->frame.y < num * 4)
            npc->frame_counter += 1.0;
    } else if (npc->ai[3] == 2.0f) {
        if (npc->frame.y < num * 2)
            npc->frame_counter -= 1.0;
        else if (npc->frame.y > num * 8)
            npc->frame_counter -= 1.0;
        else if (npc->frame.y < num * 8)
            npc->frame_counter += 1.0;
    }

    if (npc->frame_counter > 6.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        if (npc->frame.y > num * 11)
            npc->frame.y = 0;
    }
    if (npc->frame_counter < 0.0) {
        npc->frame_counter = 6.0;
        npc->frame.y -= num;
        if (npc->frame.y < 0)
            npc->frame.y = num * 11;
    }

    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
