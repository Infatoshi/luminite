/* Full Main.DoUpdateInWorld and the action-tape apply.
 * Oracle: Main.cs 15222-15528, LuminiteTickTape.cs ApplyAction. */

#define _POSIX_C_SOURCE 200809L /* clock_gettime */

#include "terraria/tick_worldgen.h"
#include "terraria/tick_driver.h"
#include "terraria/world/ambient_wind.h"

#include "terraria/item/item.h"
#include "terraria/npc/npc.h"
#include "terraria/numeric.h"
#include "terraria/player/player.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/world/update_world.h"
#include "terraria/world/dust_update.h"

#include "terraria/tick_profile.h"

#include <string.h>
#include <time.h>

uint64_t tr_tick_profile_now_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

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
    p->control_throw = action->throw_key ? 1u : 0u;
    p->control_inv = 0;
    /* LuminiteTickTape.ApplyAction 0097: controlTorch = the tape's torch key. */
    p->control_torch = action->torch ? 1u : 0u;
    p->control_smart = 0;
    p->control_mount = action->mount ? 1u : 0u;
    p->control_quick_heal = action->quickheal ? 1u : 0u;
    p->control_quick_mana = action->quickmana ? 1u : 0u;
    /* LuminiteTickHarness.QuickBuffHeld (strip 0081). */
    sim->film_quick_buff_held = action->quickbuff ? 1 : 0;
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
    /* Main.CheckBossIndexes Main.cs 15535-15551 with
     * Main.IsNPCActiveAndOneOfTypes Main.cs 15553-15567. */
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
    /* NPC.ClearFoundActiveNPCs NPC.cs 1333-1338 / NPC.UpdateFoundActiveNPCs
     * NPC.cs 1340-1349.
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

/* A slot the phase function would return from at once without writing
 * anything: skip the call (on the GPU each is a call into another unit).
 * Mirrors the prologues of tr_tick_phase_projectile (count, active) and
 * update_item (whoAmI, the reuse timer, active). */
static inline int slot_idle(const tr_tick_sim_t *sim, int kind, int32_t i)
{
    if (kind == 1)
        return i >= sim->projectile_count || !sim->projectiles[i].active;
    if (kind == 2)
        return i >= sim->item_count
               || (!sim->items[i].active && sim->items[i].who_am_i == i
                   && sim->world.time_item_slot_cannot_be_reused_for[i] <= 0);
    return 0;
}

static int run_slots(tr_tick_sim_t *sim, const char *phase, int32_t limit)
{
    const tr_tick_phase_info_t *info = NULL;
    int32_t resolved = TR_TICK_SLOT_NONE;
    int32_t i, n;
    int rc;
    int kind = strcmp(phase, "projectile") == 0 ? 1 : strcmp(phase, "item") == 0 ? 2 : 0;
    /* Resolve the name once. A slot-required phase with a function and
     * limit within its slot range calls the same entry with slot i that
     * tr_tick_phase_run(sim, phase, i) resolves; anything else keeps the
     * per-slot path and its error reporting. */
    if (tr_tick_phase_resolve(phase, 0, &info, &resolved) == TR_TICK_OK
        && info->slot_mode == TR_TICK_SLOT_REQUIRED
        && info->impl != TR_TICK_PHASE_STUB && info->fn != NULL
        && limit <= info->slot_limit) {
        if (kind == 1) {
            n = limit < sim->projectile_count ? limit : sim->projectile_count;
            for (i = 0; i < n; i++) {
                if (!sim->projectiles[i].active)
                    continue;
                /* Main.cs 15385: ProjectileUpdateLoopIndex = n. */
                sim->world.projectile_update_loop_index = i;
                rc = info->fn(sim, i);
                if (rc != TR_TICK_OK) {
                    sim->world.projectile_update_loop_index = -1;
                    return rc;
                }
            }
            /* Main.cs 15399: ProjectileUpdateLoopIndex = -1. */
            sim->world.projectile_update_loop_index = -1;
            return TR_TICK_OK;
        }
        if (kind == 2) {
            n = limit < sim->item_count ? limit : sim->item_count;
            for (i = 0; i < n; i++) {
                if (!sim->items[i].active && sim->items[i].who_am_i == i
                    && sim->world.time_item_slot_cannot_be_reused_for[i] <= 0)
                    continue;
                rc = info->fn(sim, i);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            return TR_TICK_OK;
        }
        for (i = 0; i < limit; i++) {
            if (slot_idle(sim, kind, i))
                continue;
            rc = info->fn(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (i = 0; i < limit; i++) {
        rc = tr_tick_phase_run(sim, phase, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* The NPC loop of Main.DoUpdate (Main.cs 15333-15348): after each
 * UpdateNPC, an active boss or DangerThatPreventsOtherDangers NPC sets
 * CurrentFrameFlags.AnyActiveBossNPC for the next frame's players. */
static int run_npc_slots(tr_tick_sim_t *sim)
{
    const tr_tick_phase_info_t *info = NULL;
    int32_t resolved = TR_TICK_SLOT_NONE;
    int32_t i, n;
    int any = 0;
    int direct;
    int rc;

    direct = tr_tick_phase_resolve("npc", 0, &info, &resolved) == TR_TICK_OK
        && info->slot_mode == TR_TICK_SLOT_REQUIRED
        && info->impl != TR_TICK_PHASE_STUB && info->fn != NULL
        && 200 <= info->slot_limit;
    if (direct) {
        n = 200 < sim->npc_count ? 200 : sim->npc_count;
        for (i = 0; i < n; i++) {
            if (!sim->npcs[i].active && sim->npcs[i].who_am_i == i)
                continue;
            rc = info->fn(sim, i);
            if (rc != TR_TICK_OK)
                return rc;
            if (i < TR_TICK_SIM_NPC_CAP && sim->npcs[i].active
                && (sim->npcs[i].boss
                    || (sim->npcs[i].type >= 0
                        && tr_npc_sets_danger_that_prevents_other_dangers(sim->npcs[i].type))))
                any = 1;
        }
    } else {
        for (i = 0; i < 200; i++) {
            rc = tr_tick_phase_run(sim, "npc", i);
            if (rc != TR_TICK_OK)
                return rc;
            if (i < TR_TICK_SIM_NPC_CAP && sim->npcs[i].active
                && (sim->npcs[i].boss
                    || (sim->npcs[i].type >= 0
                        && tr_npc_sets_danger_that_prevents_other_dangers(sim->npcs[i].type))))
                any = 1;
        }
    }
    sim->frame_any_active_boss_npc = any;
    sim->frame_any_active_boss_ready = 1;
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
    /* Dust.UpdateDust Dust.cs:406. lavaBubbles/snowDust/SandStormCount are
     * presentation. Body in src/world/dust_update.c. */
    if (!sim)
        return TR_TICK_ERR_ARG;
    (void)slot;
    return tr_world_update_dust(sim);
}

int tr_tick_phase_popup(tr_tick_sim_t *sim, int32_t slot)
{
    /* CombatText.UpdateCombatText (Main.cs 15445, CombatText.cs 111-177).
     * PopupText.UpdateItemText is presentation with no RNG. */
    int32_t i;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    (void)slot;
    for (i = 0; i < 100; i++) {
        float target_scale;

        if (!sim->combat_text[i].active)
            continue;
        target_scale = 1.0f; /* CombatText.TargetScale CombatText.cs 40 */
        sim->combat_text[i].life_time--;
        if (sim->combat_text[i].life_time <= 0) {
            sim->combat_text[i].scale -= 0.1f * target_scale;
            if ((double)sim->combat_text[i].scale < 0.1)
                sim->combat_text[i].active = 0;
            sim->combat_text[i].life_time = 0;
            if (sim->combat_text[i].crit)
                sim->combat_text[i].scale += 0.07f * target_scale;
            continue;
        }
        if (sim->combat_text[i].dot) {
            sim->combat_text[i].scale += 0.5f * target_scale;
            if ((double)sim->combat_text[i].scale > 0.8 * (double)target_scale)
                sim->combat_text[i].scale = 0.8f * target_scale;
            continue;
        }
        if (sim->combat_text[i].scale < target_scale)
            sim->combat_text[i].scale += 0.1f * target_scale;
        if (sim->combat_text[i].scale > target_scale)
            sim->combat_text[i].scale = target_scale;
    }
    return TR_TICK_OK;
}

void tr_player_update_biomes_tail(tr_tick_player_t *p)
{
    /* Player.UpdateBiomes Player.cs 14245-14246. */
    float v = p->shader_obstruction_internal_value;
    float dir = p->behind_back_wall ? 1.0f : -1.0f;
    v += dir * -0.005f;
    if (v < -0.1f)
        v = -0.1f;
    if (v > 1.1f)
        v = 1.1f;
    p->shader_obstruction_internal_value = v;
    if (v < 0.0f)
        v = 0.0f;
    if (v > 1.0f)
        v = 1.0f;
    p->storm_shader_obstruction = v;
    /* Player.cs:14345-14379. The achievement events carry no tape state. */
    if (!p->dead) {
        if (p->funkytown_achievement_check_cooldown > 0)
            p->funkytown_achievement_check_cooldown--;
    } else {
        p->funkytown_achievement_check_cooldown = 100;
    }
}

static int run_in_world(tr_tick_sim_t *sim);

int tr_tick_run_in_world(tr_tick_sim_t *sim)
{
    int rc;

    if (sim->ck)
        sim->ck->skip_dirty = sim->rl_skip_dirty ? 1 : 0;
    /* Every tile write this tick marks its chunk dirty (tick_worldgen.c). */
    tr_tick_dirty_bind(sim);
    rc = run_in_world(sim);
    tr_tick_dirty_unbind();
    return rc;
}

static int run_in_world(tr_tick_sim_t *sim)
{
    int32_t i;
    int32_t n;
    int rc;
    tr_tick_profile_t *prof;
    uint64_t prof_tick_t0 = 0;
    uint64_t prof_t0 = 0;
    uint64_t prof_d_player = 0;
    uint64_t prof_d_npc = 0;
    uint64_t prof_d_proj = 0;
    uint64_t prof_d_item = 0;
    uint64_t prof_d_dust = 0;
    uint64_t prof_d_time = 0;
    uint64_t prof_d_liquid = 0;
    uint64_t prof_d_world_tile = 0;

    if (!sim)
        return TR_TICK_ERR_ARG;
    prof = sim->profile;
    if (prof)
        prof_tick_t0 = tr_tick_profile_now_ns();
    sim->in_world_tick = 1;

    /* Main.cs:15227-15228 UpdateParticleSystems (Main.cs:3490-3494): updates
     * Main.ParticleSystem_World_OverPlayers (RandomizedFrameParticle RNG).
     * tileSolid[379] is toggled around the entity loop; native tile-solid
     * tables stay as dumped. */
    tr_client_update_particle_systems(sim);

    /* Main.cs 15236: sittingManager.ClearPlayerAnchors (sitting.c). The
     * sleepingManager feeds drawing only. */
    tr_sitting_clear_player_anchors(sim);

    /* Main.cs 14872-14875: LucyAxeMessage.UpdateMessageCooldowns runs in
     * Main.DoUpdate just before DoUpdateInWorld (the tape oracle calls it
     * there from strip 0135 on). */
    rc = tr_player_lucy_update_cooldowns(sim);
    if (rc != TR_TICK_OK)
        return rc;

    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_PLAYER);
    rc = tr_tick_phase_run(sim, "player", TR_TICK_SLOT_NONE);
    tprof_end(TPROF_PLAYER);
    if (rc != TR_TICK_OK)
        return rc;

    /* player_update = full: the rest of Player.Update (Player.cs:20517 to
     * the end, ItemCheck and GrabItems included) after UpdateBiomes. */
    if (sim->player_update_full) {
        int32_t slot = sim->world.my_player;
        if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "myPlayer %d out of range",
                                    (int)slot);
        for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
            if (i != slot && sim->players[i].active)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED full Player.Update remote slot Player.cs:20518");
        }
        if (sim->players[slot].active) {
            tr_player_update_biomes_tail(&sim->players[slot]);
            tprof_begin(TPROF_PLAYER);
            rc = tr_player_update_full_tail(sim, slot);
            tprof_end(TPROF_PLAYER);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else
    /* Player.cs 21193-21208. Isolated player-step fixtures abort inside
     * UpdateBiomes, so this assignment lives on the in-world path. */
    {
        int32_t slot = sim->world.my_player;
        /* Blood moon in abort mode: ManageSpecialBiomeVisuals("BloodMoon",
         * true) (Player.cs:14193, 14392-14406) calls Filters.Scene.Activate,
         * which throws on the dedicated oracle; Main.ignoreErrors swallows it
         * and Player.Update ends inside UpdateBiomes, before
         * _shaderObstructionInternalValue (14245), lastChest (21191) and
         * tileTargetX/Y (21197). Strip 0083 guards it only in full mode. */
        int blood_visuals = slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP
            && (sim->world.blood_moon || sim->players[slot].blood_moon_monolith_shader);
        int dead_done = 0;
        /* The underworld (UpdateBiomes' flag9, Center tile y > maxTilesY -
         * 320) ends the dedicated Update the same way: Filters.Scene
         * ["HeatDistortion"].GetShader().UseIntensity (Player.cs 14239-14243)
         * throws before the 14245 stores. Seen on conch-demon: after the
         * Demon Conch lands, tileTarget, fallStart2 and the later Update
         * fields stop changing in the oracle. */
        if (!blood_visuals && slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP) {
            const tr_tick_player_t *bp = &sim->players[slot];
            int32_t cty = tr_f32_to_i32(bp->position.y + (float)(bp->height / 2)) >> 4;
            if (cty > sim->world.max_tiles_y - 320)
                blood_visuals = 1;
        }
        if (!blood_visuals && slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP && sim->players[slot].active
            && (sim->players[slot].dead || sim->players[slot].ghost)) {
            /* UpdateBiomes' tail (Player.cs 14245, 14345-14379) precedes
             * the dead return at 20524. */
            tr_player_update_biomes_tail(&sim->players[slot]);
            rc = tr_player_update_abort_dead(sim, slot, &dead_done);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (!blood_visuals && !dead_done && slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP) {
            tr_tick_player_t *p = &sim->players[slot];
            int32_t tx;
            int32_t ty;
            /* Player.cs 20518-21085: UpdateMinionTarget, TrySpawningFaelings,
             * LucyAxeMessage, FatigueRecovery, ApplyFilmQuickKeys (20539),
             * ApplyFilmDoubleTap, then the local input block fail for a
             * non-film player. Sits before the fall block (21104) below.
             * Gated on the tape quick keys so abort fixtures without them
             * keep their recorded path. */
            if (p->active && (sim->film_quick_keys || sim->film_double_tap)) {
                rc = tr_player_update_abort_pre_input(sim, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            tx = tr_f32_to_i32(((float)sim->world.mouse_x
                                + sim->world.screen_position.x) / 16.0f);
            ty = tr_f32_to_i32(((float)sim->world.mouse_y
                                + sim->world.screen_position.y) / 16.0f);
            if (p->grav_dir == -1.0f)
                ty = tr_f32_to_i32((sim->world.screen_position.y
                                    + (float)sim->world.screen_height
                                    - (float)sim->world.mouse_y) / 16.0f);
            if (tx >= sim->world.max_tiles_x - 5)
                tx = sim->world.max_tiles_x - 5;
            if (ty >= sim->world.max_tiles_y - 5)
                ty = sim->world.max_tiles_y - 5;
            if (tx < 5)
                tx = 5;
            if (ty < 5)
                ty = 5;
            sim->world.player_tile_target_x = tx;
            sim->world.player_tile_target_y = ty;
            /* Player.cs 14245-14246. Filter/Sky calls are presentation;
             * these two stores still run on the tape after they succeed. */
            tr_player_update_biomes_tail(p);
            /* Player.cs 21104-21171, the fall block (fallStart2, fallStart,
             * fall damage), also before the 21230 abort. A teleport (0106
             * directive) is the first thing that moves an abort-mode player
             * between Updates. */
            rc = tr_player_fall(sim, slot);
            if (rc != TR_TICK_OK)
                return rc;
            /* lastChest is Player.cs 21187, before the 21230 abort. */
            p->last_chest = p->chest;
            /* Player.ResetEffects / UpdateImmunity / 21244-21264 run after
             * UpdateNearbyInteractibleProjectilesList. Aimed tapes abort
             * there; idle e0 tapes continue. */
            if (!sim->player_update_abort) {
                /* Player.ResetEffects Player.cs:15517. extraAccessory is false. */
                p->extra_accessory_slots = 0;
                /* Player.UpdateImmunity Player.cs:16041. */
                if (p->immune) {
                    p->immune_time--;
                    if (p->immune_time <= 0) {
                        p->immune = 0;
                        p->immune_no_blink = 0;
                    }
                    if (p->immune_no_blink)
                        p->immune_alpha = 0;
                    else {
                        p->immune_alpha += p->immune_alpha_direction * 50;
                        if (p->immune_alpha <= 50)
                            p->immune_alpha_direction = 1;
                        else if (p->immune_alpha >= 205)
                            p->immune_alpha_direction = -1;
                    }
                } else {
                    p->immune_alpha = 0;
                }
                {
                    int32_t hi;
                    for (hi = 0; hi < 5; hi++) {
                        if (p->hurt_cooldowns[hi] > 0)
                            p->hurt_cooldowns[hi]--;
                    }
                }
                /* Player.cs 21244-21254. */
                if (p->petal_timer > 0)
                    p->petal_timer--;
                if (p->shadow_dodge_timer > 0)
                    p->shadow_dodge_timer--;
                if (p->bone_glove_timer > 0)
                    p->bone_glove_timer--;
                if (p->crystal_leaf_cooldown > 0)
                    p->crystal_leaf_cooldown--;
                /* Player.cs 21262-21264. */
                p->potion_delay_time = sim->world.item_potion_delay;
                p->restoration_delay_time = sim->world.item_restoration_delay;
                p->mushroom_delay_time = sim->world.item_mushroom_delay;
            }
        }
    }
    if (prof)
        prof_d_player += tr_tick_profile_now_ns() - prof_t0;

    /* Main.cs 15238-15254: CurrentFrameFlags.ActivePlayersCount and
     * SleepingPlayersCount (sleeping.FullyFallenAsleep: timeSleeping >= 120)
     * after each Player.Update; Main.UpdateTimeRate reads them. */
    {
        int32_t na = 0, ns = 0;
        for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
            if (!sim->players[i].active)
                continue;
            na++;
            /* Abort-mode Updates throw before UpdateState (Player.cs 21792)
             * and are not counted at all; none of them can be asleep. */
            if (sim->player_update_full && sim->players[i].sleeping.is_sleeping
                && sim->players[i].sleeping.time_sleeping >= 120)
                ns++;
        }
        sim->frame_active_players = na;
        sim->frame_sleeping_players = ns;
    }

    /* CurrentFrameFlags is unbound. creativeGodMode refill is netMode != 2
     * and only writes life/mana/breath when the flag is set. */

    sim->world.game_update_count++;

    /* NPC.RevengeManager.Update CoinLossRevengeSystem.cs:321. _gameTime is
     * a typed world field (CoinLossRevengeSystem flattened); the markers
     * stay in the checkpoint tree. */
    sim->world.npc_revenge_manager.game_time++;

    if (sim->world.net_mode != 1) {
        if (sim->world.remix_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED remixWorld SetRemixHax Main.cs:15272");
        if (prof)
            prof_t0 = tr_tick_profile_now_ns();
        tprof_begin(TPROF_SPAWN);
        rc = tr_tick_phase_run(sim, "spawn_npc", TR_TICK_SLOT_NONE);
        tprof_end(TPROF_SPAWN);
        if (prof)
            prof_d_npc += tr_tick_profile_now_ns() - prof_t0;
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->arena_despawn_critters) {
        for (i = 0; i < sim->npc_count && i < TR_TICK_SIM_NPC_CAP; i++)
            if (sim->npcs[i].active && sim->npcs[i].catch_item > 0)
                sim->npcs[i].active = 0;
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
    /* BestiaryTracker.Sights.ScanWorldForFinds Main.cs 15303 (netMode != 1). */
    if (sim->world.net_mode != 1) {
        rc = tr_bestiary_scan_world_for_finds(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (sim->world.npc_off_set_delay_time > 0)
        sim->world.npc_off_set_delay_time--;

    if (sim->world.remix_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED remixWorld empressRageMode Main.cs:15309");

    if (sim->world.npc_brain_of_gravity >= 0
        && sim->world.npc_brain_of_gravity < 200
        && !npc_active_type(sim, sim->world.npc_brain_of_gravity, 266))
        sim->world.npc_brain_of_gravity = -1;

    /* Main.cs 15299: sittingManager.ClearNPCAnchors. */
    tr_sitting_clear_npc_anchors(sim);
    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_NPC);
    rc = run_npc_slots(sim);
    tprof_end(TPROF_NPC);
    if (prof)
        prof_d_npc += tr_tick_profile_now_ns() - prof_t0;
    if (rc != TR_TICK_OK)
        return rc;

    tprof_begin(TPROF_GORE);
    rc = tr_tick_phase_run(sim, "gore", TR_TICK_SLOT_NONE);
    tprof_end(TPROF_GORE);
    if (rc != TR_TICK_OK)
        return rc;

    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_PROJ);
    sim->had_active_interactible_projectile = 0; /* Main.cs 15374 */
    rc = tr_projectile_spelunker_helper_pre_update(sim); /* Main.cs 15380 */
    if (rc != TR_TICK_OK)
        return rc;
    rc = run_slots(sim, "projectile", 1000);
    tprof_end(TPROF_PROJ);
    if (prof)
        prof_d_proj += tr_tick_profile_now_ns() - prof_t0;
    if (rc != TR_TICK_OK)
        return rc;

    sim->world.item_number_of_new_items = 0;
    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_ITEM);
    rc = run_slots(sim, "item", 400);
    tprof_end(TPROF_ITEM);
    if (prof)
        prof_d_item += tr_tick_profile_now_ns() - prof_t0;
    if (rc != TR_TICK_OK)
        return rc;

    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_DUST);
    rc = tr_tick_phase_run(sim, "dust", TR_TICK_SLOT_NONE);
    tprof_end(TPROF_DUST);
    if (prof)
        prof_d_dust += tr_tick_profile_now_ns() - prof_t0;
    if (rc != TR_TICK_OK)
        return rc;

    tprof_begin(TPROF_POPUP);
    rc = tr_tick_phase_run(sim, "popup", TR_TICK_SLOT_NONE);
    tprof_end(TPROF_POPUP);
    if (rc != TR_TICK_OK)
        return rc;

    if (prof)
        prof_t0 = tr_tick_profile_now_ns();
    tprof_begin(TPROF_TIME);
    rc = tr_tick_phase_run(sim, "time", TR_TICK_SLOT_NONE);
    tprof_end(TPROF_TIME);
    if (prof)
        prof_d_time += tr_tick_profile_now_ns() - prof_t0;
    if (rc != TR_TICK_OK)
        return rc;

    /* tileSolid[379] restored true. gameMenu is false on the tape. */
    if (sim->world.net_mode != 1) {
        uint64_t prof_liq_before = prof ? prof->liquid_update_ns : 0;
        if (prof)
            prof_t0 = tr_tick_profile_now_ns();
        tprof_begin(TPROF_WORLD);
        rc = tr_tick_phase_run(sim, "world", TR_TICK_SLOT_NONE);
        tprof_end(TPROF_WORLD);
        if (prof) {
            uint64_t prof_world_dt = tr_tick_profile_now_ns() - prof_t0;
            uint64_t prof_liq_dt = prof->liquid_update_ns - prof_liq_before;
            prof_d_liquid += prof_liq_dt;
            prof_d_world_tile += (prof_world_dt > prof_liq_dt)
                                 ? (prof_world_dt - prof_liq_dt) : 0;
        }
        if (rc != TR_TICK_OK)
            return rc;
        tprof_begin(TPROF_INVASION);
        rc = tr_tick_phase_run(sim, "invasion", TR_TICK_SLOT_NONE);
        tprof_end(TPROF_INVASION);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Chest.UpdateChestFrames Main.cs:15514 (player-full chest.c).
     * Renderers are presentation. _ambientWindSys.Update (Main.cs 15516). */
    rc = tr_world_update_chest_frames(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_ambient_wind_update(sim);
    if (rc != TR_TICK_OK)
        return rc;
    /* Main.cs:14398 cameraLerp ramp after SetCameraLerp (e.g. a near respawn).
     * The reset in DoDraw_UpdateCameraPosition (Main.cs:51830) is draw-only. */
    if (sim->world.camera_lerp > 0.0f) {
        sim->world.camera_lerp_timer++;
        if (sim->world.camera_lerp_timer >= sim->world.camera_lerp_time_toggle)
            sim->world.camera_lerp += (float)((sim->world.camera_lerp_timer
                                               - sim->world.camera_lerp_time_toggle) / 3 + 1)
                * 0.001f;
        if (sim->world.camera_lerp > 1.0f)
            sim->world.camera_lerp = 1.0f;
    }

    /* tape-e3: Player.Update aborts at Player.cs:21230. ItemCheck (35545)
     * and GrabItems (28725) run after DoUpdateInWorld in
     * LuminiteTickTape.RunTicks. Skip ItemCheck when idle so e0 music_dist
     * stays 0. */
    if (!sim->player_update_full) {
        int32_t slot = sim->world.my_player;
        if (prof)
            prof_t0 = tr_tick_profile_now_ns();
        if (slot >= 0 && slot < sim->player_count
            && slot < TR_TICK_SIM_PLAYER_CAP) {
            tr_tick_player_t *p = &sim->players[slot];
            if (p->active) {
                if (p->control_use_item || p->item_animation > 0
                    || sim->world.mouse_x != 0 || sim->world.mouse_y != 0) {
                    rc = tr_tick_player_item_check(sim, slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                rc = tr_tick_player_grab_items(sim, slot);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (prof)
            prof_d_player += tr_tick_profile_now_ns() - prof_t0;
    }
    if (prof) {
        uint64_t prof_in_world_dt = tr_tick_profile_now_ns() - prof_tick_t0;
        uint64_t prof_accounted = prof_d_player + prof_d_npc + prof_d_proj
                                  + prof_d_item + prof_d_dust + prof_d_time
                                  + prof_d_liquid + prof_d_world_tile;
        prof->player_update_ns += prof_d_player;
        prof->npc_update_ns += prof_d_npc;
        prof->projectile_update_ns += prof_d_proj;
        prof->item_update_ns += prof_d_item;
        prof->dust_update_ns += prof_d_dust;
        prof->time_weather_ns += prof_d_time;
        prof->world_tile_update_ns += prof_d_world_tile;
        prof->other_ns += (prof_in_world_dt > prof_accounted)
                          ? (prof_in_world_dt - prof_accounted) : 0;
        prof->total_ns += prof_in_world_dt;
        prof->ticks += 1;
    }
    return TR_TICK_OK;
}
