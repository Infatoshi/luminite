/* Exact port of the inline aiStyle 56 body (dungeon spirit).
 * Oracle: NPC.cs 23454-23475. Census ai_styles.json style=56 DungeonSpirit.
 * Type 288 Dungeon Spirit. Dust.NewDust is culled off-screen / netMode 2
 * before RNG; the sentinel slot is still written. NPC.cs 23468-23473. */

#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/npc/npc.h"
#include "terraria/numeric.h"

#include <math.h>
#include <string.h>

static const int32_t k_style56_types[] = {
    288
};

int tr_npc_style56_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style56_types) / sizeof(k_style56_types[0]); i++) {
        if (k_style56_types[i] == type)
            return 1;
    }
    return 0;
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 75-77. */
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

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}





int tr_npc_ai_style_056(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t type;
    int32_t ti;
    tr_tick_player_t *pl;
    float vector109_x;
    float vector109_y;
    float num872;
    float num873;
    float num874;
    float num875;
    float dust_x;
    float dust_y;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_056 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_056 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style56_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=56 NPC.cs 23454",
                                (int)type);

    /* NPC.cs 23456. */
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_056 missing player NPC.cs 23458");

    /* NPC.cs 23457-23467. Center is Entity.Center. Entity.cs 75-77. */
    vector109_x = npc_center_x(npc);
    vector109_y = npc_center_y(npc);
    num872 = player_center_x(pl) - vector109_x;
    num873 = player_center_y(pl) - vector109_y;
    num874 = (float)sqrt((double)(num872 * num872 + num873 * num873));
    num875 = 12.0f;
    num874 = num875 / num874;
    num872 *= num874;
    num873 *= num874;
    npc->velocity.x = (npc->velocity.x * 100.0f + num872) / 101.0f;
    npc->velocity.y = (npc->velocity.y * 100.0f + num873) / 101.0f;
    /* (float)Math.Atan2 then subtract 1.57f. NPC.cs 23467. */
    npc->rotation = (float)atan2((double)num873, (double)num872) - 1.57f;

    /* NPC.cs 23468-23474. position += netOffset around NewDust. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    dust_x = npc->position.x;
    dust_y = npc->position.y;
    {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, dust_x, dust_y, npc->width, npc->height, 180,
                             0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style56(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t type;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 288. NPC.cs 55219-55227. */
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
    if (!tr_npc_style56_supported_type(type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-56 type NPC.cs 55219");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 6.0) {
        npc->frame.y += num;
        npc->frame_counter = 0.0;
    }
    count = sim->world.npc_frame_count[type];
    if (npc->frame.y >= num * count)
        npc->frame.y = 0;
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
