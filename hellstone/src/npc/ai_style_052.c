/* Exact port of the inline aiStyle 52 body (Plantera hook).
 * Oracle: NPC.cs 22883-23024. Census ai_styles.json style=52 type 263.
 * Parent index is NPC.plantBoss. StrikeNPCNoInteraction when plantBoss < 0,
 * player-dead despawn extras that fixtures do not reach, getGoodWorld
 * SpawnPlanteraThorns, and client netMode==1 stay fail-closed. FindFrame
 * type 263 is NPC.cs 55171-55188. IdleSounds has no type-263 roll. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <math.h>

static const int32_t k_style52_types[] = {
    263
};

int tr_npc_style52_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style52_types) / sizeof(k_style52_types[0]); i++) {
        if (k_style52_types[i] == type)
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

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-78. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static int zone_jungle(const tr_tick_player_t *pl)
{
    /* Player.ZoneJungle. Player.cs 2383-2389. zone1 bit 4. */
    return (pl->zone1.value & (uint8_t)(1u << 4)) != 0;
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    /* Main.UnderworldLayer. Main.cs 2684. */
    return sim->world.max_tiles_y - 200;
}

static int tile_in_world(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.InWorld(x, y). WorldGen.cs 5069-5074. fluff defaults to 0. */
    if (x < 0 || y < 0)
        return 0;
    if (x >= sim->world.max_tiles_x || y >= sim->world.max_tiles_y)
        return 0;
    return 1;
}

static int tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state || !w->wall_type)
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
        return 0;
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

static uint16_t tile_wall_at(const tr_world_t *w, int32_t x, int32_t y)
{
    /* Tile.wall. Outer try/catch in NPC.cs 22962-22971 treats OOB as miss. */
    if (!tile_in(w, x, y))
        return 0;
    return w->wall_type[tr_tile_id(w, x, y)];
}

int tr_npc_ai_style_052(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int flag42;
    int flag43;
    int32_t plant_i;
    tr_tick_npc_t *plant;
    tr_tick_player_t *pl;
    int32_t ti;
    float num820;
    float num821;
    float num822;
    float num823;
    float num824;
    float num825;
    float cx;
    float cy;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_052 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_052 has no checkpoint");
    if (!tr_npc_style52_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=52 NPC.cs 22883",
                                (int)npc->type);

    /* NPC.cs 22885-22891. */
    flag42 = 0;
    flag43 = 0;
    if (sim->world.npc_plant_boss < 0) {
        /* NPC.cs 22887-22891 (critters lane). */
        int rcs = tr_npc_strike_no_interaction_kill(sim, npc);
        npc->net_update = 1;
        return rcs;
    }

    plant_i = sim->world.npc_plant_boss;
    if (plant_i < 0 || plant_i >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_052 plantBoss %d NPC.cs 22893", (int)plant_i);
    plant = &sim->npcs[plant_i];
    ti = plant->target;
    pl = player_at(sim, ti);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_052 missing plant target player NPC.cs 22893");

    /* NPC.cs 22893-22898. */
    if (pl->dead)
        flag43 = 1;
    if ((plant_i != -1 && !zone_jungle(pl))
        || (double)pl->position.y < sim->world.world_surface * 16.0
        || pl->position.y > (float)(underworld_layer(sim) * 16)
        || flag43) {
        npc->local_ai[0] -= 4.0f;
        flag42 = 1;
    }

    /* NPC.cs 22901-22907. netMode 0/2 skip the client tile seed. */
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_052 client netMode NPC.cs 22901");

    /* NPC.cs 22909-22973. */
    if (sim->world.net_mode != 1) {
        if (npc->ai[0] == 0.0f || npc->ai[1] == 0.0f)
            npc->local_ai[0] = 0.0f;
        npc->local_ai[0] -= 1.0f;
        if (plant->life < plant->life_max / 2)
            npc->local_ai[0] -= 2.0f;
        if (plant->life < plant->life_max / 4)
            npc->local_ai[0] -= 2.0f;
        if (flag42)
            npc->local_ai[0] -= 6.0f;
        if (!flag43 && npc->local_ai[0] <= 0.0f && npc->ai[0] != 0.0f) {
            int32_t num811;
            int32_t n;

            n = sim->npc_count;
            if (n > 200)
                n = 200;
            if (n > TR_TICK_SIM_NPC_CAP)
                n = TR_TICK_SIM_NPC_CAP;
            for (num811 = 0; num811 < 200; num811++) {
                tr_tick_npc_t *other;

                if (num811 >= n)
                    continue;
                other = &sim->npcs[num811];
                if (num811 != npc->who_am_i && other->active && other->type == npc->type
                    && (other->velocity.x != 0.0f || other->velocity.y != 0.0f))
                    npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand,
                                                                60, 300, 22926u);
            }
        }
        if (npc->local_ai[0] <= 0.0f) {
            int flag44;
            int32_t num812;

            npc->local_ai[0] = (float)tr_rng_next_range(&sim->main_rand,
                                                        300, 600, 22931u);
            flag44 = 0;
            num812 = 0;
            while (!flag44 && num812 <= 1000) {
                int32_t num813;
                int32_t num814;
                int32_t num815;
                int32_t num816;
                int32_t num817;

                num812++;
                num813 = tr_f32_to_i32(player_center_x(pl) / 16.0f);
                num814 = tr_f32_to_i32(player_center_y(pl) / 16.0f);
                if (npc->ai[0] == 0.0f) {
                    num813 = tr_f32_to_i32((player_center_x(pl)
                                            + npc_center_x(plant)) / 32.0f);
                    num814 = tr_f32_to_i32((player_center_y(pl)
                                            + npc_center_y(plant)) / 32.0f);
                }
                if (flag43) {
                    num813 = tr_f32_to_i32(plant->position.x) / 16;
                    num814 = tr_f32_to_i32(plant->position.y + 400.0f) / 16;
                }
                num815 = 20;
                num815 += tr_f32_to_i32(100.0f * ((float)num812 / 1000.0f));
                num816 = num813 + tr_rng_next_range(&sim->main_rand, -num815,
                                                    num815 + 1, 22950u);
                num817 = num814 + tr_rng_next_range(&sim->main_rand, -num815,
                                                    num815 + 1, 22951u);
                if (plant->life < plant->life_max / 2
                    && tr_rng_next_max(&sim->main_rand, 6, 22952u) == 0) {
                    int rc;
                    tr_tick_player_t *tpl;
                    int32_t num818;
                    int32_t num819;

                    rc = tr_npc_target_closest(sim, npc, 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                    tpl = player_at(sim, npc->target);
                    if (!tpl)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "AI_052 TargetClosest player NPC.cs 22954");
                    num818 = tr_f32_to_i32(player_center_x(tpl) / 16.0f);
                    num819 = tr_f32_to_i32(player_center_y(tpl) / 16.0f);
                    if (tile_wall_at(&sim->ck->world, num818, num819) > 0) {
                        num816 = num818;
                        num817 = num819;
                    }
                }
                /* NPC.cs 22962-22971. try/catch: OOB/null is a miss. */
                if (tile_in_world(sim, num816, num817)
                    && (worldgen_solid_tile(sim, num816, num817)
                        || (tile_wall_at(&sim->ck->world, num816, num817) > 0
                            && (num812 > 500
                                || plant->life < plant->life_max / 2)))) {
                    flag44 = 1;
                    npc->ai[0] = (float)num816;
                    npc->ai[1] = (float)num817;
                    npc->net_update = 1;
                }
            }
        }
    }

    /* NPC.cs 22976-22977. */
    if (!(npc->ai[0] > 0.0f) || !(npc->ai[1] > 0.0f))
        return TR_TICK_OK;

    /* NPC.cs 22979-22996. */
    num820 = 6.0f;
    if (plant->life < plant->life_max / 2)
        num820 = 8.0f;
    if (plant->life < plant->life_max / 4)
        num820 = 10.0f;
    if (expert_mode(sim))
        num820 += 1.0f;
    if (expert_mode(sim) && plant->life < plant->life_max / 2)
        num820 += 1.0f;
    if (flag42)
        num820 *= 2.0f;
    if (flag43)
        num820 *= 2.0f;

    /* NPC.cs 22998-23018. */
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    num821 = npc->ai[0] * 16.0f - 8.0f - cx;
    num822 = npc->ai[1] * 16.0f - 8.0f - cy;
    num823 = (float)sqrt((double)(num821 * num821 + num822 * num822));
    if (num823 < 12.0f + num820) {
        if (sim->world.net_mode != 1 && sim->world.get_good_world
            && npc->local_ai[3] == 1.0f) {
            /* WorldGen.SpawnPlanteraThorns. WorldGen.cs 56190. */
            int rc;

            npc->local_ai[3] = 0.0f;
            rc = tr_tick_spawn_plantera_thorns(sim, npc_center_x(npc),
                                               npc_center_y(npc));
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->velocity.x = num821;
        npc->velocity.y = num822;
    } else {
        if (sim->world.net_mode != 1 && sim->world.get_good_world)
            npc->local_ai[3] = 1.0f;
        num823 = num820 / num823;
        npc->velocity.x = num821 * num823;
        npc->velocity.y = num822 * num823;
    }

    /* NPC.cs 23020-23023. */
    cx = npc_center_x(npc);
    cy = npc_center_y(npc);
    num824 = npc_center_x(plant) - cx;
    num825 = npc_center_y(plant) - cy;
    npc->rotation = (float)atan2((double)num825, (double)num824) - 1.57f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style52(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 263. NPC.cs 55171-55188. */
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
    if (!tr_npc_style52_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-52 type NPC.cs 55171");
    }
    if (npc->velocity.x == 0.0f && npc->velocity.y == 0.0f) {
        if (npc->frame.y > 0) {
            npc->frame_counter += 1.0;
            if (npc->frame_counter > 4.0) {
                npc->frame_counter = 0.0;
                npc->frame.y -= num;
            }
        }
    } else if (npc->frame.y < 2) {
        npc->frame_counter += 1.0;
        if (npc->frame_counter > 4.0) {
            npc->frame_counter = 0.0;
            npc->frame.y += num;
        }
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
