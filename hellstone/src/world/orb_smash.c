/* WorldGen.CheckOrb type 31 (shadow orb / crimson heart) smash drops.
 * Oracle: WorldGen.cs 38961-39116, drop arm 39019-39106.
 * Overlap: npc-spawn-boss owns SpawnOnPlayer; this lane calls it for
 * NPC 13 and 266. Item.NewItem / Prefix live in item_new.c.
 */

#include "terraria/world/orb_smash.h"

#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_NPC_SLOTS = 200,
    TR_NPC_EATER = 13,
    TR_NPC_BRAIN = 266
};

static int any_npcs(const tr_tick_sim_t *sim, int32_t type)
{
    int32_t i;
    int32_t n;

    /* NPC.AnyNPCs NPC.cs 73327. */
    n = sim->npc_count;
    if (n > TR_NPC_SLOTS)
        n = TR_NPC_SLOTS;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static int32_t closest_player(const tr_tick_sim_t *sim, float num5, float num6)
{
    int32_t plr = 0;
    float num7 = -1.0f;
    int32_t i;
    int32_t n;

    /* WorldGen.cs 39080-39087. */
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < 255; i++) {
        const tr_tick_player_t *p;
        float num9;

        if (i >= n)
            continue;
        p = &sim->players[i];
        num9 = fabsf(p->position.x - num5) + fabsf(p->position.y - num6);
        if (num9 < num7 || num7 == -1.0f) {
            plr = i;
            num7 = num9;
        }
    }
    return plr;
}

static int dust_on_screen(tr_tick_sim_t *sim, int32_t x, int32_t y, int *hit)
{
    int32_t pad;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t px;
    int32_t py;

    /* Dust.NewDust Dust.cs 144-165. Screen cull before any Main.rand. */
    *hit = 0;
    if (sim->world.game_menu || sim->world.game_paused
        || sim->world.world_gen_gen || sim->world.net_mode == 2)
        return TR_TICK_OK;
    pad = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x) - pad;
    ry = tr_f32_to_i32(sim->world.screen_position.y) - pad;
    rw = sim->world.screen_width + pad * 2;
    rh = sim->world.screen_height + pad * 2;
    px = x * 16;
    py = y * 16;
    if (px + 10 <= rx || py + 10 <= ry || px >= rx + rw || py >= ry + rh)
        return TR_TICK_OK;
    *hit = 1;
    return TR_TICK_OK;
}

int tr_tick_orb_kill_tile_dust(tr_tick_sim_t *sim, int32_t x, int32_t y,
                               int fail)
{
    const tr_world_t *w;
    size_t id;
    int32_t type;
    int32_t frame_x;
    int32_t n;
    int32_t k;
    int on_screen;
    int rc;

    if (!sim || !sim->ck || !sim->ck->world_owned)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    if (!w->tile_type || !w->state)
        return TR_TICK_OK;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return TR_TICK_OK;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return TR_TICK_OK;
    type = (int32_t)w->tile_type[id];
    if (type != 31)
        return TR_TICK_OK;
    frame_x = (int32_t)w->state[id].frame_x;
    /* KillTile_GetTileDustAmount_Vanilla default. WorldGen.cs 49076-49079. */
    n = fail ? 3 : 10;
    for (k = 0; k < n; k++) {
        int32_t num;

        /* WorldGen.cs 50923-50924. Crimson (frameX >= 36) is dust 5
         * with no genRand draw; corruption draws Next(2). */
        if (frame_x >= 36)
            num = 5;
        else
            num = (tr_rng_next_max(&sim->gen_rand, 2, 50924u) != 0) ? 1 : 14;
        (void)num;
        rc = dust_on_screen(sim, x, y, &on_screen);
        if (rc != TR_TICK_OK)
            return rc;
        if (on_screen)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED KillTile_MakeTileDust Dust.NewDust WorldGen.cs:51011");
    }
    return TR_TICK_OK;
}

static int drop_item(tr_tick_sim_t *sim, int32_t ox, int32_t oy, int32_t type,
                     int32_t stack, int32_t pfix)
{
    int32_t slot;
    int rc;

    /* Item.NewItem WorldGen.cs 39027-39068. 32x32 at the 2x2 origin. */
    rc = tr_item_new_item(sim, ox * 16, oy * 16, 32, 32, type, stack, pfix,
                          &slot);
    if (rc != TR_TICK_OK)
        return rc;
    (void)slot;
    return TR_TICK_OK;
}

int tr_tick_orb_smash_drops(tr_tick_sim_t *sim, int32_t origin_x,
                            int32_t origin_y, int crimson)
{
    int32_t pick;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    /* WorldGen.cs 39011. netMode 1 returns before the switch. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (sim->world.world_gen_no_tile_actions)
        return TR_TICK_OK;

    if (crimson) {
        /* WorldGen.cs 39020-39044. */
        pick = tr_rng_next_max(&sim->main_rand, 5, 39021u);
        if (!sim->world.world_gen_shadow_orb_smashed)
            pick = 0;
        switch (pick) {
        case 0: {
            int32_t stack;

            rc = drop_item(sim, origin_x, origin_y, 800, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            stack = tr_rng_next_range(&sim->gen_rand, 100, 101, 39028u);
            rc = drop_item(sim, origin_x, origin_y, 97, stack, 0);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
        case 1:
            rc = drop_item(sim, origin_x, origin_y, 1256, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        case 2:
            rc = drop_item(sim, origin_x, origin_y, 802, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        case 3:
            rc = drop_item(sim, origin_x, origin_y, 3062, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        default:
            rc = drop_item(sim, origin_x, origin_y, 1290, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    } else {
        /* WorldGen.cs 39046-39070. */
        pick = tr_rng_next_max(&sim->main_rand, 5, 39047u);
        if (!sim->world.world_gen_shadow_orb_smashed)
            pick = 0;
        switch (pick) {
        case 0: {
            int32_t stack;

            rc = drop_item(sim, origin_x, origin_y, 96, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            stack = tr_rng_next_range(&sim->gen_rand, 100, 101, 39054u);
            rc = drop_item(sim, origin_x, origin_y, 97, stack, 0);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
        case 1:
            rc = drop_item(sim, origin_x, origin_y, 64, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        case 2:
            rc = drop_item(sim, origin_x, origin_y, 162, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        case 3:
            rc = drop_item(sim, origin_x, origin_y, 115, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        default:
            rc = drop_item(sim, origin_x, origin_y, 111, 1, -1);
            if (rc != TR_TICK_OK)
                return rc;
            break;
        }
    }

    /* WorldGen.cs 39072-39073. spawnMeteor is not written here in 1.4.4.9;
     * it is set when EoW/BoC dies (NPC.cs 60625) or at night (Main.cs 56572). */
    sim->world.world_gen_shadow_orb_smashed = 1;
    sim->world.world_gen_shadow_orb_count++;
    if (sim->world.world_gen_shadow_orb_count >= 3) {
        /* WorldGen.cs 39074-39093. */
        if (!(any_npcs(sim, TR_NPC_BRAIN) && crimson)
            && (!any_npcs(sim, TR_NPC_EATER) || crimson)) {
            float num5;
            float num6;
            int32_t plr;

            sim->world.world_gen_shadow_orb_count = 0;
            num5 = (float)(origin_x * 16);
            num6 = (float)(origin_y * 16);
            plr = closest_player(sim, num5, num6);
            if (crimson)
                rc = tr_npc_spawn_on_player(sim, plr, TR_NPC_BRAIN);
            else
                rc = tr_npc_spawn_on_player(sim, plr, TR_NPC_EATER);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        /* WorldGen.cs 39095-39103. netMode 0 Main.NewText plus PlaySound(12).
         * chatMonitor is presentation; SoundEngine returns before RNG on
         * dedServ. Culled. */
    }
    /* AchievementsHelper.NotifyProgressionEvent(7) WorldGen.cs 39105.
     * netMode != 2 and OnProgressionEvent is null. No-op. */
    /* SoundEngine.PlaySound 4 or 13 WorldGen.cs 39110-39113. dedServ cull. */
    return TR_TICK_OK;
}

/* libhellstone packs src/world sources without item_new.c or spawn_boss.c.
 * Strong definitions win when the tick driver is linked. */
__attribute__((weak))
int tr_item_new_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t pfix, int32_t *out_slot)
{
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)stack;
    (void)pfix;
    (void)out_slot;
    if (!sim)
        return TR_TICK_ERR_ARG;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Item.NewItem type=%d Item.cs:50475",
                            (int)type);
}

__attribute__((weak))
int tr_npc_spawn_on_player(tr_tick_sim_t *sim, int32_t plr, int32_t type)
{
    (void)plr;
    if (!sim)
        return TR_TICK_ERR_ARG;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED SpawnOnPlayer type=%d NPC.cs:64951",
                            (int)type);
}
