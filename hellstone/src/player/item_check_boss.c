/* Player.ItemCheck_UseBossSpawners for Suspicious Looking Eye (43) and
 * Slime Crown (560). Oracle: Player.cs 36429. ItemCheck entry stays in
 * item_check.c; CheckCanUse lives in item_consume.c.
 *
 * Lihzahrd altar (tile 237) TileInteractionsUse / MouseOver lives here
 * too: Player.cs 26496-26520 and 28417-28421. door.c dispatches to
 * tr_player_altar_tile_use / tr_player_altar_mouse_over.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/world.h"

enum {
    TR_ITEM_EYE = 43,
    TR_ITEM_SLIME_CROWN = 560,
    TR_ITEM_LIHZAHRD_POWER_CELL = 1293,
    TR_TILE_LIHZAHRD_ALTAR = 237,
    TR_NPC_GOLEM = 245,
    TR_PLAYER_INVENTORY_USE = 58,
    TR_NPC_SLOTS = 200
};

static int altar_any_npcs(const tr_tick_sim_t *sim, int32_t type);

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay Main.cs 54525. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

int tr_player_item_check_use_boss_spawners(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                           tr_tick_item_t *it)
{
    int rc;

    /* Player.ItemCheck_UseBossSpawners Player.cs 36429. */
    if (p->item_time != 0 || p->item_animation <= 0)
        return TR_TICK_OK;
    if (it->type != 43 && it->type != 70 && it->type != 544 && it->type != 556
        && it->type != 557 && it->type != 560 && it->type != 1133
        && it->type != 1331 && it->type != 4988 && it->type != 5120
        && it->type != 5334)
        return TR_TICK_OK;
    if (!tr_npc_summon_item_check(sim, it->type))
        return TR_TICK_OK;
    if (it->type == TR_ITEM_SLIME_CROWN) {
        rc = tr_player_item_apply_item_time(it, p);
        if (rc != TR_TICK_OK)
            return rc;
        /* SoundEngine.PlaySound 15 culled on dedServ. Player.cs 36436. */
        if (sim->world.net_mode != 1) {
            rc = tr_npc_spawn_on_player(sim, p->who_am_i, 50);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == TR_ITEM_EYE) {
        if (!is_it_day(sim)) {
            rc = tr_player_item_apply_item_time(it, p);
            if (rc != TR_TICK_OK)
                return rc;
            /* SoundEngine.PlaySound 15 culled on dedServ. Player.cs 36445. */
            if (sim->world.net_mode != 1) {
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 4);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    if (it->type == 70 || it->type == 544 || it->type == 556 || it->type == 557) {
        /* Worm Food (ZoneCorrupt) and the mechanical summons (night).
         * Player.cs 36452-36496 (critters lane). Item.Variant is the
         * default variant outside Everything-seed worlds, so the
         * DisabledBossSummonVariant test passes. */
        int ok = it->type == 70 ? ((p->zone1.value & 2u) != 0) : !is_it_day(sim);
        if (it->type != 70 && sim->world.remix_world && sim->world.get_good_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UseBossSpawners item Variant Player.cs:36472");
        if (!ok)
            return TR_TICK_OK;
        rc = tr_player_item_apply_item_time(it, p);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.net_mode != 1) {
            if (it->type == 70)
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 13);
            else if (it->type == 544) {
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 125);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_spawn_on_player(sim, p->who_am_i, 126);
            } else if (it->type == 556)
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 134);
            else
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 127);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == 1133 || it->type == 1331 || it->type == 4988 || it->type == 5120) {
        /* Abeemination (anywhere), Bloody Spine (ZoneCrimson, zone1 bit 6),
         * Gelatin Crystal (ZoneHallow, bit 2), Deer Thing (ZoneSnow, bit 5).
         * Player.cs 36505-36537. */
        int ok = it->type == 1133 ? 1
               : it->type == 1331 ? ((p->zone1.value & (1u << 6)) != 0)
               : it->type == 4988 ? ((p->zone1.value & (1u << 2)) != 0)
               : ((p->zone1.value & (1u << 5)) != 0);
        int32_t boss = it->type == 1133 ? 222 : it->type == 1331 ? 266
                     : it->type == 4988 ? 657 : 668;
        if (!ok)
            return TR_TICK_OK;
        /* The biome zones come only from a scene scan, which the tape
         * oracle runs on respawn; no fixture reaches the spawn yet. */
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseBossSpawners type %d SpawnOnPlayer %d Player.cs:36502",
                                (int)it->type, (int)boss);
    }
    if (it->type == 5334) {
        /* NPC.SpawnMechQueen NPC.cs 12922: false (no item time) while a
         * mechanical boss lives or outside remix / getGoodWorld worlds. */
        if (altar_any_npcs(sim, 127) || altar_any_npcs(sim, 134) || altar_any_npcs(sim, 125)
            || altar_any_npcs(sim, 126))
            return TR_TICK_OK;
        if (!sim->world.remix_world && !sim->world.get_good_world)
            return TR_TICK_OK;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SpawnMechQueen NPC.cs:12930");
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED UseBossSpawners type %d Player.cs:36452",
                            (int)it->type);
}

static int altar_any_npcs(const tr_tick_sim_t *sim, int32_t type)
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

static int altar_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int altar_tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!altar_tile_in(w, x, y))
        return 0;
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t altar_tile_type(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!altar_tile_in(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)];
}

int tr_player_altar_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               int32_t my_x, int32_t my_y)
{
    const tr_world_t *w;

    /* Player.TileInteractionsMouseOver type 237 Player.cs 28417. */
    if (!sim || !p)
        return TR_TICK_ERR_ARG;
    if (my_x != sim->world.player_tile_target_x
        || my_y != sim->world.player_tile_target_y)
        return TR_TICK_OK;
    w = &sim->ck->world;
    if (!altar_tile_in(w, my_x, my_y) || !altar_tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    if (altar_tile_type(w, my_x, my_y) != TR_TILE_LIHZAHRD_ALTAR)
        return TR_TICK_OK;
    p->no_throw = 2;
    p->cursor_item_icon_enabled = 1;
    p->cursor_item_icon_id = TR_ITEM_LIHZAHRD_POWER_CELL;
    return TR_TICK_OK;
}

int tr_player_altar_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t my_x, int32_t my_y, int *flag2)
{
    const tr_world_t *w;
    int32_t m;
    int flag8;
    int rc;
    tr_tick_item_t *it;

    /* Player.TileInteractionsUse type 237 Player.cs 26496-26520. */
    if (!sim || !p || !flag2)
        return TR_TICK_ERR_ARG;
    w = &sim->ck->world;
    if (!altar_tile_in(w, my_x, my_y) || !altar_tile_active(w, my_x, my_y))
        return TR_TICK_OK;
    if (altar_tile_type(w, my_x, my_y) != TR_TILE_LIHZAHRD_ALTAR)
        return TR_TICK_OK;
    *flag2 = 1;
    flag8 = 0;
    if (!altar_any_npcs(sim, TR_NPC_GOLEM) && sim->world.hard_mode
        && sim->world.npc_downed_plant_boss) {
        for (m = 0; m < TR_PLAYER_INVENTORY_USE; m++) {
            it = &p->inventory[m];
            if (it->type == TR_ITEM_LIHZAHRD_POWER_CELL) {
                /* ItemLoader.ConsumeItem Player.cs 26502. Vanilla returns true. */
                it->stack--;
                if (it->stack <= 0) {
                    rc = tr_item_set_defaults(it, 0);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                flag8 = 1;
                break;
            }
        }
    }
    if (flag8) {
        /* SoundEngine.PlaySound 15 culled on dedServ. Player.cs 26515. */
        if (sim->world.net_mode != 1) {
            rc = tr_npc_spawn_on_player(sim, p->who_am_i, TR_NPC_GOLEM);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
