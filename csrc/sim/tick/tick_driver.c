#include "terraria/tick_driver.h"
#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/npc/npc.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/world/door.h"
#include "terraria/world/update_world.h"
#include "terraria/world/tile_frame.h"
#include "terraria/world/pressure_plate.h"
#include "terraria/world/hardmode_start.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int phase_time_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    (void)slot;
    return tr_tick_phase_time(sim);
}

static int phase_weather_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    (void)slot;
    return tr_tick_phase_weather(sim);
}

static int phase_npc_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_tick_phase_npc(sim, slot);
}

static int phase_player_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_tick_phase_player(sim, slot);
}

static int phase_world_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    (void)slot;
    return tr_tick_phase_world(sim);
}

static int phase_world_start_hardmode_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    (void)slot;
    return tr_tick_phase_world_start_hardmode(sim);
}

static int phase_projectile_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_tick_phase_projectile(sim, slot);
}

static int phase_spawn_npc_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_tick_phase_spawn_npc(sim, slot);
}

static int phase_item_prefix_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_CS_MAX_ITEMS)
        return TR_TICK_ERR_SLOT;
    return tr_item_prefix(sim, &sim->items[slot], -1);
}

static int phase_invasion_wrap(tr_tick_sim_t *sim, int32_t slot)
{
    (void)slot;
    return tr_tick_phase_invasion(sim);
}

static const tr_tick_phase_info_t k_phases[] = {
    {"player", "player", TR_TICK_SLOT_OPTIONAL, TR_TICK_CS_MAX_PLAYERS,
     TR_TICK_PHASE_BODY, phase_player_wrap},
    {"spawn_npc", "spawn_npc", TR_TICK_SLOT_FORBIDDEN, 0,
     TR_TICK_PHASE_BODY, phase_spawn_npc_wrap},
    {"npc", "npc[slot]", TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_NPCS,
     TR_TICK_PHASE_BODY, phase_npc_wrap},
    {"gore", "gore", TR_TICK_SLOT_OPTIONAL, TR_TICK_CS_MAX_GORE,
     TR_TICK_PHASE_BODY, tr_npc_gore_update},
    {"projectile", "projectile[slot]", TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_PROJECTILES,
     TR_TICK_PHASE_BODY, phase_projectile_wrap},
    {"item", "item[slot]", TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_ITEMS,
     TR_TICK_PHASE_BODY, tr_tick_phase_item},
    {"item.Prefix", "item.Prefix", TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_ITEMS,
     TR_TICK_PHASE_BODY, phase_item_prefix_wrap},
    {"dust", "dust", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_NOOP, tr_tick_phase_dust},
    {"popup", "popup", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_NOOP, tr_tick_phase_popup},
    {"time", "time", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_BODY, phase_time_wrap},
    {"weather", "weather", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_BODY, phase_weather_wrap},
    {"world", "world", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_BODY, phase_world_wrap},
    {"world.SquareTileFrame", "world.SquareTileFrame", TR_TICK_SLOT_REQUIRED,
     TR_WORLD_FRAME_SLOT_LIMIT, TR_TICK_PHASE_BODY, tr_tick_phase_square_tile_frame},
    {"world.TileFrame", "world.TileFrame", TR_TICK_SLOT_REQUIRED,
     TR_WORLD_FRAME_SLOT_LIMIT, TR_TICK_PHASE_BODY, tr_tick_phase_tile_frame},
    {"world.SquareWallFrame", "world.SquareWallFrame", TR_TICK_SLOT_REQUIRED,
     TR_WORLD_FRAME_SLOT_LIMIT, TR_TICK_PHASE_BODY, tr_tick_phase_square_wall_frame},
    {"world.WallFrame", "world.WallFrame", TR_TICK_SLOT_REQUIRED,
     TR_WORLD_FRAME_SLOT_LIMIT, TR_TICK_PHASE_BODY, tr_tick_phase_wall_frame},
    {"world.StartHardmode", "world.StartHardmode", TR_TICK_SLOT_FORBIDDEN, 0,
     TR_TICK_PHASE_BODY, phase_world_start_hardmode_wrap},
    {"invasion", "invasion", TR_TICK_SLOT_FORBIDDEN, 0, TR_TICK_PHASE_BODY, phase_invasion_wrap},
    {"player.ResetEffects", "player.ResetEffects", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_reset_effects},
    {"player.UpdateBuffs", "player.UpdateBuffs", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_buffs},
    {"player.ItemCheck", "player.ItemCheck", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_item_check},
    {"player.QuickHeal", "player.QuickHeal", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_quick_heal},
    {"player.QuickMana", "player.QuickMana", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_quick_mana},
    {"player.QuickBuff", "player.QuickBuff", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_quick_buff},
    {"player.QuickMount", "player.QuickMount", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_quick_mount},
    {"player.QuickActions", "player.QuickActions", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_quick_actions},
    {"player.UpdateHairDyeDust", "player.UpdateHairDyeDust", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateMiscCounter", "player.UpdateMiscCounter", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateSocialShadow", "player.UpdateSocialShadow", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateTeleportVisuals", "player.UpdateTeleportVisuals", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateBiomes", "player.UpdateBiomes", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_biomes},
    {"player.UpdateMinionTarget", "player.UpdateMinionTarget", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_minion_target},
    {"player.UpdateDead", "player.UpdateDead", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_dead},

    {"player.KillMe", "player.KillMe", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_kill_me},
    {"player.UpdateProjectileCaches", "player.UpdateProjectileCaches", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_projectile_caches},
    {"player.UpdateNearbyInteractibleProjectilesList",
     "player.UpdateNearbyInteractibleProjectilesList", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateImmunity", "player.UpdateImmunity", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_immunity},
    {"player.UpdateDyes", "player.UpdateDyes", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_dyes},
    {"player.UpdateVisibleAccessories", "player.UpdateVisibleAccessories",
     TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY,
     tr_tick_player_update_visible_accessories},
    {"player.ResetVisibleAccessories", "player.ResetVisibleAccessories",
     TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY,
     tr_tick_player_reset_visible_accessories},
    {"player.UpdatePet", "player.UpdatePet", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdatePetLight", "player.UpdatePetLight", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateEquips", "player.UpdateEquips", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_equips},
    {"player.UpdatePermanentBoosters", "player.UpdatePermanentBoosters", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateLuck", "player.UpdateLuck", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdatePortableStoolUsage", "player.UpdatePortableStoolUsage", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateEffects", "player.UpdateEffects", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_mount_update_effects},
    {"player.UpdateArmorLights", "player.UpdateArmorLights", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateArmorSets", "player.UpdateArmorSets", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_armor_sets},
    {"player.UpdateMaxTurrets", "player.UpdateMaxTurrets", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateLifeRegen", "player.UpdateLifeRegen", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_life_regen},
    {"player.UpdateManaRegen", "player.UpdateManaRegen", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_mana_regen},
    {"player.UpdateJumpHeight", "player.UpdateJumpHeight", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_jump_height},
    {"player.JumpMovement", "player.JumpMovement", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_jump_movement},
    {"player.UpdatePettingAnimal", "player.UpdatePettingAnimal", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateSitting", "player.UpdateSitting", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_sitting},
    {"player.UpdateState", "player.UpdateState", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_state},
    {"player.UpdateControlHolds", "player.UpdateControlHolds", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.UpdateHorizontalSpeeds", "player.UpdateHorizontalSpeeds", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_horizontal_speeds},
    {"player.UpdateDrill", "player.UpdateDrill", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.Update_NPCCollision", "player.Update_NPCCollision", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_npc_collision},
    {"player.UpdateTouchingTiles", "player.UpdateTouchingTiles", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_touching_tiles},
    {"player.ApplyTouchDamage", "player.ApplyTouchDamage", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_apply_touch_damage},
    {"player.StickyMovement", "player.StickyMovement", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_sticky_movement},
    {"player.UpdatePlayerPosition", "player.UpdatePlayerPosition", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_player_position},
    {"player.Rope", "player.Rope", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_update_rope},
    {"player.SwitchTiles", "player.SwitchTiles", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_switch_tiles},
    {"player.UpdateReleaseUseTile", "player.UpdateReleaseUseTile", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.LookForTileInteractions", "player.LookForTileInteractions",
     TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY,
     tr_tick_player_look_for_tile_interactions},
    {"player.HandleBeingInChestRange", "player.HandleBeingInChestRange",
     TR_TICK_SLOT_REQUIRED, TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY,
     tr_tick_player_handle_being_in_chest_range},
    {"player.DashMovement", "player.DashMovement", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_player_dash_movement},
    {"player.DoubleTap", "player.DoubleTap", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_player_double_tap},
    {"player.UpdateAdvancedShadows", "player.UpdateAdvancedShadows", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_STUB, NULL},
    {"player.GrappleMovement", "player.GrappleMovement", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_grapple_movement},
    {"player.GrabItems", "player.GrabItems", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_grab_items},
    {"player.WingMovement", "player.WingMovement", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_player_wing_movement},
    {"player.Wings", "player.Wings", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_player_wings},
    {"player.CheckMountBuff", "player.CheckMountBuff", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_mount_check_buff},
    {"player.UpdateFrame", "player.UpdateFrame", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_mount_update_frame},
    {"player.MountRunSpeeds", "player.MountRunSpeeds", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_mount_run_speeds},
    {"player.LavaHoney", "player.LavaHoney", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_lava_honey},
    {"player.HoneyCollision", "player.HoneyCollision", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_honey_collision},
    {"player.Fall", "player.Fall", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_player_fall},
    {"player.CheckDrowning", "player.CheckDrowning", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_check_drowning},
    {"player.Water", "player.Water", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_water},
    {"player.WaterCollision", "player.WaterCollision", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_water_collision},
    {"player.Craft", "player.Craft", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_craft},
    {"player.FindRecipes", "player.FindRecipes", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_find_recipes},
    {"player.dropItemCheck", "player.dropItemCheck", TR_TICK_SLOT_REQUIRED,
     TR_TICK_CS_MAX_PLAYERS, TR_TICK_PHASE_BODY, tr_tick_player_drop_item_check}
};

const tr_tick_phase_info_t *tr_tick_phase_table(size_t *count)
{
    if (count) *count = sizeof(k_phases) / sizeof(k_phases[0]);
    return k_phases;
}

int tr_tick_phase_parse(const char *name, char *key, size_t key_cap,
                        int32_t *slot_from_name, int *has_slot)
{
    size_t n;
    size_t open;
    size_t i;
    long slot;
    char *end = NULL;
    if (!name || !key || key_cap < 2 || !slot_from_name || !has_slot)
        return TR_TICK_ERR_ARG;
    while (*name == ' ' || *name == '\t') name++;
    n = strlen(name);
    while (n > 0 && (name[n - 1] == ' ' || name[n - 1] == '\t')) n--;
    if (n == 0) return TR_TICK_ERR_UNKNOWN_PHASE;
    *has_slot = 0;
    *slot_from_name = TR_TICK_SLOT_NONE;
    if (n >= 2 && name[n - 1] == ']') {
        for (open = n - 1; open > 0; open--) {
            if (name[open] == '[') break;
        }
        if (open == 0 || open + 1 >= n - 1) return TR_TICK_ERR_UNKNOWN_PHASE;
        if (open >= key_cap) return TR_TICK_ERR_UNKNOWN_PHASE;
        memcpy(key, name, open);
        key[open] = 0;
        if (key[0] == 0) return TR_TICK_ERR_UNKNOWN_PHASE;
        for (i = open + 1; i < n - 1; i++) {
            if (name[i] < '0' || name[i] > '9') {
                if (!(i == open + 1 && name[i] == '-'))
                    return TR_TICK_ERR_UNKNOWN_PHASE;
            }
        }
        slot = strtol(name + open + 1, &end, 10);
        if (!end || end != name + (n - 1)) return TR_TICK_ERR_UNKNOWN_PHASE;
        if (slot < INT32_MIN || slot > INT32_MAX) return TR_TICK_ERR_UNKNOWN_PHASE;
        *has_slot = 1;
        *slot_from_name = (int32_t)slot;
        return TR_TICK_OK;
    }
    if (n >= key_cap) return TR_TICK_ERR_UNKNOWN_PHASE;
    memcpy(key, name, n);
    key[n] = 0;
    return TR_TICK_OK;
}

static const tr_tick_phase_info_t *find_key(const char *key)
{
    size_t i;
    size_t n = sizeof(k_phases) / sizeof(k_phases[0]);
    for (i = 0; i < n; i++) {
        if (strcmp(k_phases[i].key, key) == 0) return &k_phases[i];
    }
    return NULL;
}

int tr_tick_phase_resolve(const char *name, int32_t slot_arg,
                          const tr_tick_phase_info_t **info, int32_t *slot_out)
{
    char key[128];
    int32_t name_slot = TR_TICK_SLOT_NONE;
    int has_slot = 0;
    const tr_tick_phase_info_t *e;
    int32_t slot;
    int rc;
    if (!info || !slot_out) return TR_TICK_ERR_ARG;
    *info = NULL;
    *slot_out = TR_TICK_SLOT_NONE;
    rc = tr_tick_phase_parse(name, key, sizeof(key), &name_slot, &has_slot);
    if (rc != TR_TICK_OK) return rc;
    if (strcmp(key, "npc-spawn") == 0)
        memcpy(key, "spawn_npc", 10);
    e = find_key(key);
    if (!e) return TR_TICK_ERR_UNKNOWN_PHASE;
    slot = slot_arg;
    if (has_slot && slot_arg != TR_TICK_SLOT_NONE && name_slot != slot_arg)
        return TR_TICK_ERR_SLOT;
    if (slot == TR_TICK_SLOT_NONE && has_slot) slot = name_slot;
    switch (e->slot_mode) {
    case TR_TICK_SLOT_REQUIRED:
        if (slot == TR_TICK_SLOT_NONE) return TR_TICK_ERR_SLOT;
        if (slot < 0 || slot >= e->slot_limit) return TR_TICK_ERR_SLOT;
        break;
    case TR_TICK_SLOT_FORBIDDEN:
        if (slot != TR_TICK_SLOT_NONE) return TR_TICK_ERR_SLOT;
        break;
    case TR_TICK_SLOT_OPTIONAL:
        if (slot != TR_TICK_SLOT_NONE && (slot < 0 || slot >= e->slot_limit))
            return TR_TICK_ERR_SLOT;
        break;
    default:
        return TR_TICK_ERR_UNKNOWN_PHASE;
    }
    *info = e;
    *slot_out = slot;
    return TR_TICK_OK;
}

int tr_tick_phase_run(tr_tick_sim_t *sim, const char *name, int32_t slot)
{
    const tr_tick_phase_info_t *info = NULL;
    int32_t resolved = TR_TICK_SLOT_NONE;
    int err_before;
    int rc = tr_tick_phase_resolve(name, slot, &info, &resolved);
    if (rc != TR_TICK_OK) {
        if (sim && sim->err[0] == 0) {
            if (rc == TR_TICK_ERR_UNKNOWN_PHASE)
                snprintf(sim->err, sizeof(sim->err), "unknown phase '%s'",
                         name ? name : "");
            else if (rc == TR_TICK_ERR_SLOT)
                snprintf(sim->err, sizeof(sim->err), "bad slot for phase '%s'",
                         name ? name : "");
            else
                snprintf(sim->err, sizeof(sim->err), "phase resolve failed");
        }
        return rc;
    }
    if (info->impl == TR_TICK_PHASE_STUB || info->fn == NULL) {
        if (sim) {
            snprintf(sim->err, sizeof(sim->err), "UNIMPLEMENTED phase=%s",
                     info->registry_name);
        }
        return TR_TICK_ERR_UNIMPLEMENTED;
    }
    if (!sim) return TR_TICK_ERR_ARG;
    err_before = sim->err[0] != 0;
    rc = info->fn(sim, resolved);
    /* tr_tick_sim_fail records its message and returns the code; a phase
     * that comes back OK with a new message set dropped a failure somewhere
     * below it. Stop rather than carry on from a half-done step. */
    if (rc == TR_TICK_OK && !err_before && sim->err[0] != 0) {
        size_t n = strlen(sim->err);
        static const char k_tag[] = " (failure dropped by a caller)";
        if (n + sizeof(k_tag) <= sizeof(sim->err))
            memcpy(sim->err + n, k_tag, sizeof(k_tag));
        return TR_TICK_ERR_STATE;
    }
    return rc;
}
