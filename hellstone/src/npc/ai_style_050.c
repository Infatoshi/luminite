/* Exact port of the inline aiStyle 50 body (spores).
 * Oracle: NPC.cs 22520-22571. Census ai_styles.json style=50 Spore.
 * Types 261 Fungi Spore and 265 Spore. FindFrame has no case for either
 * type, so VanillaFindFrame is a netOffset no-op. NPC.cs 50535-50547 and
 * 58637-58685. Tile-hit death (HitEffect + checkDead) stays fail-closed
 * until a fixture starts with collideX/collideY already set. */

#include "terraria/npc/npc_ai.h"

#include "terraria/npc/npc.h"
#include "terraria/npc/combat.h"

static const int32_t k_style50_types[] = {
    261, 265
};

int tr_npc_style50_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style50_types) / sizeof(k_style50_types[0]); i++) {
        if (k_style50_types[i] == type)
            return 1;
    }
    return 0;
}

static void encourage_despawn(tr_tick_npc_t *npc, int32_t despawn_time)
{
    /* NPC.EncourageDespawn. NPC.cs 1439-1445. */
    if (npc->time_left > despawn_time)
        npc->time_left = despawn_time;
    npc->despawn_encouraged = 1;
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

int tr_npc_ai_style_050(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t type;
    int rc;
    int32_t ti;
    tr_tick_player_t *pl;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_050 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_050 has no checkpoint");

    type = npc->type;
    if (!tr_npc_style50_supported_type(type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=50 NPC.cs 22520",
                                (int)type);

    /* NPC.cs 22522. */
    encourage_despawn(npc, 5);
    if (type == 261) {
        /* NPC.cs 22523-22530. */
        npc->no_tile_collide = 0;
        if (npc->collide_x || npc->collide_y) {
            /* Fungi Spore pops on a wall. NPC.cs 22525-22528 (critters lane). */
            int hrc;
            npc->life = 0;
            hrc = tr_npc_combat_hit_effect_dmg(sim, npc, 0, 100.0);
            if (hrc != TR_TICK_OK)
                return hrc;
            return tr_npc_check_dead(sim, npc);
        }
    } else {
        /* NPC.cs 22532-22534. Type 265 keeps noTileCollide. */
        npc->no_tile_collide = 1;
    }

    /* NPC.cs 22536-22537. */
    npc->velocity.y += 0.02f;
    rc = tr_npc_target_closest(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;

    ti = npc->target;
    pl = player_at(sim, ti);
    if (!pl)
        pl = player_at(sim, 0);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "AI_050 missing player NPC.cs 22538");

    /* NPC.cs 22538-22542. */
    if (npc->velocity.y < 0.0f && pl->position.y > npc->position.y + 100.0f)
        npc->velocity.y *= 0.95f;
    if (npc->velocity.y > 1.0f)
        npc->velocity.y = 1.0f;

    /* NPC.cs 22544-22565. */
    if (npc->position.x + (float)npc->width < pl->position.x) {
        if (npc->velocity.x < 0.0f)
            npc->velocity.x *= 0.98f;
        if (expert_mode(sim) && npc->velocity.x < 0.0f)
            npc->velocity.x *= 0.98f;
        npc->velocity.x += 0.1f;
        if (expert_mode(sim))
            npc->velocity.x += 0.1f;
    } else if (npc->position.x > pl->position.x + (float)pl->width) {
        if (npc->velocity.x > 0.0f)
            npc->velocity.x *= 0.98f;
        if (expert_mode(sim) && npc->velocity.x > 0.0f)
            npc->velocity.x *= 0.98f;
        npc->velocity.x -= 0.1f;
        if (expert_mode(sim))
            npc->velocity.x -= 0.1f;
    }

    /* NPC.cs 22567-22570. */
    if (npc->velocity.x > 5.0f || npc->velocity.x < -5.0f)
        npc->velocity.x *= 0.97f;
    npc->rotation = npc->velocity.x * 0.2f;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style50(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * Types 261 and 265 have no VanillaFindFrame case. NPC.cs 58637-58685. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int32_t fh_unused;
        int frc = tr_npc_frame_height(sim, npc->type, &fh_unused);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style50_supported_type(npc->type)) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-50 type NPC.cs 50549");
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
