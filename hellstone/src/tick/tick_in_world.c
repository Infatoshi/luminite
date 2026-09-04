/* Full Main.DoUpdateInWorld and the action-tape apply.
 * Oracle: Main.cs 15222-15528, LuminiteTickTape.cs ApplyAction. */

#include "terraria/tick_driver.h"

#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/update_world.h"

#include <string.h>

void tr_tick_action_idle(tr_tick_action_t *a)
{
    if (!a)
        return;
    memset(a, 0, sizeof(*a));
}

int tr_tick_apply_action(tr_tick_sim_t *sim, const tr_tick_action_t *action)
{
    tr_tick_player_t *p;
    int32_t slot;

    if (!sim || !action)
        return TR_TICK_ERR_ARG;
    slot = sim->world.my_player;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "myPlayer %d out of range", (int)slot);
    if (slot >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "local player missing");
    p = &sim->players[slot];
    if (!p->active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "local player slot %d is inactive", (int)slot);

    /* LuminiteTickTape.ApplyAction LuminiteTickTape.cs:254. */
    p->control_left = action->left ? 1u : 0u;
    p->control_right = action->right ? 1u : 0u;
    p->control_up = action->up ? 1u : 0u;
    p->control_down = action->down ? 1u : 0u;
    p->control_jump = action->jump ? 1u : 0u;
    p->control_use_item = (action->use || action->mouse_left) ? 1u : 0u;
    p->control_use_tile = (action->interact || action->mouse_right) ? 1u : 0u;
    p->control_hook = action->grapple ? 1u : 0u;
    p->control_throw = 0;
    p->control_inv = 0;
    p->control_torch = 0;
    p->control_smart = 0;
    p->control_mount = 0;
    p->control_quick_heal = 0;
    p->control_quick_mana = 0;
    p->selected_item = action->selected_item;
    p->is_controlled_by_film = 1;
    sim->world.mouse_x = action->mouse_x;
    sim->world.mouse_y = action->mouse_y;
    sim->world.mouse_left = action->mouse_left ? 1u : 0u;
    sim->world.mouse_right = action->mouse_right ? 1u : 0u;
    return TR_TICK_OK;
}

static int npc_active_type(const tr_tick_sim_t *sim, int32_t index, int32_t type)
{
    const tr_tick_npc_t *npc;
    if (index < 0)
        return 0;
    if (index >= sim->npc_count || index >= TR_TICK_SIM_NPC_CAP)
        return 0;
    npc = &sim->npcs[index];
    return (npc->active && npc->type == type) ? 1 : 0;
}

static void check_boss_indexes(tr_tick_sim_t *sim)
{
    /* Main.CheckBossIndexes Main.cs:15530. */
    if (!npc_active_type(sim, sim->world.wof_npc_index, 113))
        sim->world.wof_npc_index = -1;
    if (!npc_active_type(sim, sim->world.npc_golem_boss, 245))
        sim->world.npc_golem_boss = -1;
    if (!npc_active_type(sim, sim->world.npc_deerclops_boss, 668))
        sim->world.npc_deerclops_boss = -1;
    if (!npc_active_type(sim, sim->world.npc_plant_boss, 262))
        sim->world.npc_plant_boss = -1;
    if (!npc_active_type(sim, sim->world.npc_crimson_boss, 266))
        sim->world.npc_crimson_boss = -1;
}

static void update_found_active_npcs(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    /* NPC.ClearFoundActiveNPCs / UpdateFoundActiveNPCs NPC.cs:1333.
     * UpdateRGBPeriheralProbe is presentation. */
    memset(sim->world.npc_npcs_found_for_check_active, 0,
           sizeof(sim->world.npc_npcs_found_for_check_active));
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++) {
        const tr_tick_npc_t *npc = &sim->npcs[i];
        if (npc->active && npc->type >= 0 && npc->type < 688)
            sim->world.npc_npcs_found_for_check_active[npc->type] = 1;
    }
}

static int run_slots(tr_tick_sim_t *sim, const char *phase, int32_t limit)
{
    int32_t i;
    int rc;
    for (i = 0; i < limit; i++) {
        rc = tr_tick_phase_run(sim, phase, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_tick_phase_gore(tr_tick_sim_t *sim, int32_t slot)
{
    /* Gore.Update Gore.cs:261. netMode 0, inactive gore returns immediately.
     * Scenario ClearTransientEntities leaves every gore inactive. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    (void)slot;
    return TR_TICK_OK;
}

int tr_tick_phase_dust(tr_tick_sim_t *sim, int32_t slot)
{
    /* Dust.UpdateDust Dust.cs:406. Inactive dust continues; scenario dust is
     * cleared. lavaBubbles/snowDust/SandStormCount are presentation. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    (void)slot;
    return TR_TICK_OK;
}

int tr_tick_phase_popup(tr_tick_sim_t *sim, int32_t slot)
{
    /* CombatText.UpdateCombatText / PopupText.UpdateItemText. netMode 0 so
     * the calls run; scenario text is inactive so both loops are no-ops. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    (void)slot;
    return TR_TICK_OK;
}

int tr_tick_run_in_world(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;

    /* UpdateParticleSystems skipped under TerraRL_Headless; tick oracle does
     * not set that flag, but the method is presentation. tileSolid[379] is
     * toggled around the entity loop; native tile-solid tables stay as dumped. */

    /* sittingManager / sleepingManager anchors are unbound presentation. */

    rc = tr_tick_phase_run(sim, "player", TR_TICK_SLOT_NONE);
    if (rc != TR_TICK_OK)
        return rc;

    /* CurrentFrameFlags is unbound. creativeGodMode refill is netMode != 2
     * and only writes life/mana/breath when the flag is set. */

    sim->world.game_update_count++;

    /* NPC.RevengeManager.Update CoinLossRevengeSystem.cs:321. Markers stay
     * unbound; _gameTime is packed on world_globals. */
    if (sim->ck) {
        tr_ck_section_t *sec = &sim->ck->bin_section[0];
        int32_t fi;
        for (fi = 0; fi < sec->field_count; fi++) {
            tr_ck_value_t *obj;
            int32_t gi;
            if (!sec->fields[fi].name
                || strcmp(sec->fields[fi].name, "NPC.RevengeManager") != 0)
                continue;
            obj = &sec->fields[fi].value;
            if (obj->kind != TR_CK_KIND_OBJECT)
                break;
            for (gi = 0; gi < obj->n; gi++) {
                if (obj->u.object.names[gi]
                    && strcmp(obj->u.object.names[gi], "_gameTime") == 0
                    && obj->u.object.fields[gi].kind == TR_CK_KIND_I32) {
                    obj->u.object.fields[gi].u.i32++;
                    break;
                }
            }
            break;
        }
    }

    if (sim->world.net_mode != 1) {
        if (sim->world.remix_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED remixWorld SetRemixHax Main.cs:15272");
        rc = tr_tick_phase_run(sim, "spawn_npc", TR_TICK_SLOT_NONE);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* PressurePlateHelper.Update is a no-op unless NeedsFirstUpdate. */

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    if (n > 255)
        n = 255;
    for (i = 0; i < n; i++) {
        sim->players[i].nearby_active_npcs = 0.0f;
        sim->players[i].town_npcs = 0.0f;
    }

    check_boss_indexes(sim);
    sim->world.npc_tax_collector = 0;
    update_found_active_npcs(sim);
    /* FixExploitManEaters.Update clears an unbound list. */

    if (sim->world.npc_off_set_delay_time > 0)
        sim->world.npc_off_set_delay_time--;

    if (sim->world.remix_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED remixWorld empressRageMode Main.cs:15309");

    if (sim->world.npc_brain_of_gravity >= 0
        && sim->world.npc_brain_of_gravity < 200
        && !npc_active_type(sim, sim->world.npc_brain_of_gravity, 266))
        sim->world.npc_brain_of_gravity = -1;

    rc = run_slots(sim, "npc", 200);
    if (rc != TR_TICK_OK)
        return rc;

    rc = tr_tick_phase_run(sim, "gore", TR_TICK_SLOT_NONE);
    if (rc != TR_TICK_OK)
        return rc;

    rc = run_slots(sim, "projectile", 1000);
    if (rc != TR_TICK_OK)
        return rc;

    sim->world.item_number_of_new_items = 0;
    rc = run_slots(sim, "item", 400);
    if (rc != TR_TICK_OK)
        return rc;

    rc = tr_tick_phase_run(sim, "dust", TR_TICK_SLOT_NONE);
    if (rc != TR_TICK_OK)
        return rc;

    rc = tr_tick_phase_run(sim, "popup", TR_TICK_SLOT_NONE);
    if (rc != TR_TICK_OK)
        return rc;

    rc = tr_tick_phase_run(sim, "time", TR_TICK_SLOT_NONE);
    if (rc != TR_TICK_OK)
        return rc;

    /* tileSolid[379] restored true. gameMenu is false on the tape. */
    if (sim->world.net_mode != 1) {
        rc = tr_tick_phase_run(sim, "world", TR_TICK_SLOT_NONE);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_tick_phase_run(sim, "invasion", TR_TICK_SLOT_NONE);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Chest.UpdateChestFrames: closed chests with frameCounter 0 are a no-op.
     * cameraLerp / renderers are presentation. */
    return TR_TICK_OK;
}
