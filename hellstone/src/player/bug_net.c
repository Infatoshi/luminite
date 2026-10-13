/* Critter catching: Player.ItemCheck CatchingTool arm, ItemCheck_CatchCritters,
 * NPC.CheckCatchNPC, NPC.CatchNPC. This lane owns this file.
 *
 * Overlap: player-item-swing item_check.c ports ItemCheck_Inner / melee and
 * fail-closes at CatchCritters Player.cs:36364. Integrator should keep that
 * ItemCheck, call tr_player_item_check_catch_critters there, and drop
 * tr_tick_player_item_check from this file. CatchNPC uses Item.NewItem
 * (item_new.c); GetItem is the item-pickup lane and is not called from
 * CatchNPC (inventory fill happens on a later GrabItems).
 *
 * Oracle: Player.cs 35545 ItemCheck, 35553 Inner, 36234 OwnerOnlyCode,
 * 36351 CatchingTool gate, 36364 CatchCritters, 37267 CatchCritters body,
 * NPC.TML.cs 138 CheckCatchNPC, NPC.cs 60969 CatchNPC.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/checkpoint.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200
};

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int poof_of_smoke(tr_tick_sim_t *sim, float px, float py)
{
    /* Utils.PoofOfSmoke. Utils.cs 644-659 (critters lane). */
    const float tau = (float)3.141592653589793 * 2.0f;
    int32_t num = tr_rng_next_range(&sim->main_rand, 3, 7, 646u), i;
    for (i = 0; i < num; i++) {
        float a = (float)tr_rng_next_double(&sim->main_rand, 648u) * tau;
        float vx = (float)cos((double)a) * 2.0f * 0.7f;
        float vy = (float)sin((double)a) * 0.7f * 0.7f;
        int32_t type = tr_rng_next_range(&sim->main_rand, 11, 14, 648u), gs = 600;
        struct tr_ck_value *g, *f;
        int rc = tr_npc_gore_new_slot(sim, px, py, vx, vy, type, 1.0f, &gs);
        if (rc != TR_TICK_OK)
            return rc;
        g = tr_npc_gore_obj(sim, gs);
        f = g ? tr_ck_obj_field_fast(g, "scale") : NULL;
        if (!f || f->kind != TR_CK_KIND_F32)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "PoofOfSmoke gore scale Utils.cs:649");
        f->u.f32 = 0.7f;
        tr_tick_gore_slot_load(sim, gs);
        rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &vx, &vy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_gore_set_vec2(sim, gs, "velocity", vx * 0.5f, vy * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 10; i++) {
        int32_t ds = 6000;
        float dx = 0.0f, dy = 0.0f, a, m;
        int rc = tr_npc_dust_new(sim, px, py, 14, 14, 16, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &dx, &dy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", dx + 5.0f, dy + 5.0f);
        a = (float)tr_rng_next_double(&sim->main_rand, 656u) * tau;
        m = 0.5f + 0.5f * (float)tr_rng_next_double(&sim->main_rand, 656u);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", (float)cos((double)a) * 2.0f * 0.7f * m,
                                      (float)sin((double)a) * 0.7f * 0.7f * m);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int poof_and_vanish(tr_tick_sim_t *sim, tr_tick_npc_t *n)
{
    /* Utils.PoofOfSmoke(Center - (20, 20)); active = false. */
    int rc = poof_of_smoke(sim, n->position.x + (float)(n->width / 2) - 20.0f,
                           n->position.y + (float)(n->height / 2) - 20.0f);
    n->active = 0;
    return rc;
}

static int mystic_frog_teleport(tr_tick_sim_t *sim, tr_tick_npc_t *n)
{
    /* NPC.TryTeleportingCaughtMysticFrog. NPC.cs 60943-60966 (critters lane). */
    float tx = 0.0f, ty = 0.0f;
    int found = 0, rc;
    int32_t px = tr_f32_to_i32((n->position.x + (float)(n->width / 2)) / 16.0f);
    int32_t py = tr_f32_to_i32((n->position.y + (float)(n->height / 2)) / 16.0f);
    rc = tr_npc_attempt_teleport_spot(sim, n, px, py, 15, 8, &tx, &ty, &found);
    if (rc != TR_TICK_OK)
        return rc;
    if (found)
        return tr_npc_teleport(sim, n, tx * 16.0f - (float)(n->width / 2),
                               ty * 16.0f - (float)n->height, 13, 0);
    return poof_and_vanish(sim, n);
}

int tr_npc_catch_npc(tr_tick_sim_t *sim, int32_t npc_slot, int32_t player_slot)
{
    tr_tick_npc_t *n;
    tr_tick_player_t *p;
    int32_t cx;
    int32_t cy;
    int32_t item_slot = 0;
    int rc;

    /* NPC.CatchNPC NPC.cs 60969. Dedicated-server netMode 0. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (npc_slot < 0 || npc_slot >= TR_NPC_SLOTS
        || npc_slot >= TR_TICK_SIM_NPC_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "CatchNPC npc slot %d NPC.cs:60969",
                                (int)npc_slot);
    n = &sim->npcs[npc_slot];
    if (!n->active)
        return TR_TICK_OK;
    if (player_slot < 0)
        player_slot = sim->world.my_player;
    if (player_slot < 0 || player_slot >= TR_TICK_SIM_PLAYER_CAP
        || player_slot >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "CatchNPC player slot %d NPC.cs:60974",
                                (int)player_slot);
    p = &sim->players[player_slot];
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CatchNPC netMode 1 NPC.cs:60977");
    if (n->catch_item <= 0)
        return TR_TICK_OK;
    if (n->type == 687)
        return mystic_frog_teleport(sim, n);
    if (n->spawned_from_statue)
        return poof_and_vanish(sim, n); /* NPC.cs 60984-60990. */
    /* Item.NewItem NPC.cs 60997. noBroadcast and noGrabDelay only affect
     * netMode 2 SendData; netMode 0 reserves the item for myPlayer. */
    cx = tr_f32_to_i32(p->position.x + (float)(p->width / 2));
    cy = tr_f32_to_i32(p->position.y + (float)(p->height / 2));
    rc = tr_item_new_item(sim, cx, cy, 0, 0, n->catch_item, 1, 0, &item_slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* NetMessage.SendData SyncItem NPC.cs 60999 culled on netMode 0. */
    n->active = 0;
    /* NetMessage.SendData 23 NPC.cs 61002 culled on netMode 0. */
    (void)item_slot;
    return TR_TICK_OK;
}

static int check_catch_npc(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *item, int32_t npc_slot,
                           int32_t rx, int32_t ry, int32_t rw, int32_t rh)
{
    tr_tick_npc_t *n;
    int32_t nx;
    int32_t ny;
    int lava_proof;

    /* NPC.CheckCatchNPC NPC.TML.cs 138. CombinedHooks.CanCatchNPC is null
     * with no mods. */
    n = &sim->npcs[npc_slot];
    nx = tr_f32_to_i32(n->position.x);
    ny = tr_f32_to_i32(n->position.y);
    if (!rect_intersects(rx, ry, rw, rh, nx, ny, n->width, n->height))
        return TR_TICK_OK;
    lava_proof = tr_item_sets_lavaproof_catching_tool(item->type);
    if (!lava_proof && tr_item_sets_is_lava_bait(n->catch_item))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCatchNPC lava bait Hurt NPC.TML.cs:153");
    if (n->type == 585 || n->type == 583 || n->type == 584) {
        /* A fairy leading to treasure (ai[2] > 1) cannot be caught.
         * NPC.TML.cs 160-166 (critters lane). */
        if (n->ai[2] > 1.0f)
            return TR_TICK_OK;
    }
    /* CombinedHooks.OnCatchNPC is a no-op with no mods. */
    return tr_npc_catch_npc(sim, npc_slot, p->who_am_i);
}

int tr_player_item_check_catch_critters(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        tr_tick_item_t *item,
                                        int32_t rx, int32_t ry, int32_t rw,
                                        int32_t rh)
{
    int32_t i;
    int rc;

    /* Player.ItemCheck_CatchCritters Player.cs 37267. */
    for (i = 0; i < TR_NPC_SLOTS; i++) {
        if (i >= sim->npc_count)
            break;
        if (!sim->npcs[i].active || sim->npcs[i].catch_item <= 0)
            continue;
        rc = check_catch_npc(sim, p, item, i, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Oracle loops i < 200. Remaining slots above npc_count are inactive. */
    for (; i < TR_NPC_SLOTS && i < TR_TICK_SIM_NPC_CAP; i++) {
        if (!sim->npcs[i].active || sim->npcs[i].catch_item <= 0)
            continue;
        rc = check_catch_npc(sim, p, item, i, rx, ry, rw, rh);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

