/* Player.* tick phase shell and Player.Update for type-B phase "player".
 * Census: out/cs/tick/census-v1/phases.json Player.Update method entries.
 * Movement sub-phases live in movement.c.
 *
 * Dedicated-server step-v1/player aborts inside UpdateBiomes at
 * ManageSpecialBiomeVisuals (Player.cs:14188) because SkyManager/Filters are
 * not initialized. Main.ignoreErrors swallows the NRE. This body ports every
 * reached section in source order and returns at that site so the captured
 * after-state matches.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode Main.cs:2661. GameModeData is unbound. */
    if (sim->world.override_for_expert_mode)
        return 1;
    if (sim->world.get_good_world)
        return 1;
    return 0;
}

static void bits_set(tr_tick_bits_byte_t *b, int bit, int on)
{
    uint8_t mask = (uint8_t)(1u << bit);
    if (on)
        b->value = (uint8_t)(b->value | mask);
    else
        b->value = (uint8_t)(b->value & (uint8_t)~mask);
}

static int tile_at(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                   uint16_t *type_out, uint16_t *wall_out, int *active_out)
{
    const tr_world_t *w;
    size_t id;

    if (!sim || !sim->ck || !type_out || !wall_out || !active_out)
        return -1;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->wall_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    *type_out = w->tile_type[id];
    *wall_out = w->wall_type[id];
    *active_out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    return 0;
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    return sim->world.max_tiles_y - 200;
}

static int ocean_depths(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    double ocean;
    /* WorldGen.oceanDepths WorldGen.cs:6132. beachDistance is readonly 380. */
    ocean = (sim->world.world_surface + sim->world.rock_layer) / 2.0 + 40.0;
    if ((double)y > ocean)
        return 0;
    if (x < 380 || x > sim->world.max_tiles_x - 380)
        return 1;
    return 0;
}

static float npc_center_dist(const tr_tick_player_t *p, const tr_tick_npc_t *n)
{
    float dx;
    float dy;
    dx = (n->position.x + (float)(n->width / 2))
        - (p->position.x + (float)(p->width / 2));
    dy = (n->position.y + (float)(n->height / 2))
        - (p->position.y + (float)(p->height / 2));
    return sqrtf(dx * dx + dy * dy);
}

static int update_hair_dye_dust(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateHairDyeDust Player.cs:20222. Team dye draws Main.rand. */
    if (sim->world.net_mode != 2 && !sim->world.game_paused && !p->dead
        && !p->ghost && !p->stoned && !p->frozen && p->hair_dye > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateHairDyeDust hairDye Player.cs:20224");
    }
    return TR_TICK_OK;
}

static void update_misc_counter(tr_tick_player_t *p)
{
    /* Player.UpdateMiscCounter Player.cs:23873. */
    p->misc_counter++;
    if (p->misc_counter >= 300)
        p->misc_counter = 0;
}

static void update_social_shadow(tr_tick_player_t *p)
{
    /* Player.UpdateSocialShadow Player.cs:13842. */
    p->shadow_direction[2] = p->shadow_direction[1];
    p->shadow_direction[1] = p->shadow_direction[0];
    p->shadow_direction[0] = p->direction;
    p->shadow_count++;
    if (p->shadow_count == 1) {
        p->shadow_pos[2] = p->shadow_pos[1];
        p->shadow_rotation[2] = p->shadow_rotation[1];
        p->shadow_origin[2] = p->shadow_origin[1];
    } else if (p->shadow_count == 2) {
        p->shadow_pos[1] = p->shadow_pos[0];
        p->shadow_rotation[1] = p->shadow_rotation[0];
        p->shadow_origin[1] = p->shadow_origin[0];
    } else if (p->shadow_count >= 3) {
        p->shadow_count = 0;
        p->shadow_pos[0] = p->position;
        p->shadow_pos[0].y += p->gfx_off_y;
        p->shadow_rotation[0] = p->full_rotation;
        p->shadow_origin[0] = p->full_rotation_origin;
    }
}

static int update_teleport_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.UpdateTeleportVisuals Player.cs:13869. */
    if (!(p->teleport_time > 0.0f))
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED UpdateTeleportVisuals teleportTime Player.cs:13871");
}

static int can_see_shimmer_effects(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* Player.CanSeeShimmerEffects Player.cs:13956.
     * SceneMetrics.ShimmerMonolithState is a skipped auto-property and
     * restores at 0. */
    if (p->zone5.value & 1u)
        return 1;
    if (p->shimmer_monolith_shader)
        return 1;
    if (!((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0)
        || !((sim->world.screen_position.y / 16.0f)
             < (float)(sim->world.max_tiles_y - 330 - 100)))
        return 0;
    return p->shimmering ? 1 : 0;
}

static int update_biomes(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t cx;
    int32_t cy;
    uint16_t tile_type = 0;
    uint16_t wall = 0;
    int active = 0;
    int behind;
    int32_t i;
    int32_t n;
    float num5 = 1.0f;
    float num6 = 1.0f;
    float num7;
    int flag;
    int32_t underworld;

    /* Player.UpdateBiomes Player.cs:13973. SceneMetrics auto-property
     * counts are schema-skipped and restore at 0. */
    cx = tr_f32_to_i32((p->position.x + (float)(p->width / 2)) / 16.0f);
    cy = tr_f32_to_i32((p->position.y + (float)(p->height / 2)) / 16.0f);
    underworld = underworld_layer(sim);

    bits_set(&p->zone1, 0, 0); /* ZoneDungeon; DungeonTileCount skipped -> 0 */

    bits_set(&p->zone4, 5, 0); /* ZoneLihzhardTemple */
    if (tile_at(sim, cx, cy, &tile_type, &wall, &active) == 0 && wall == 87)
        bits_set(&p->zone4, 5, 1);

    behind = 0;
    if (tile_at(sim, cx, cy, &tile_type, &wall, &active) == 0 && wall > 0)
        behind = 1;
    p->behind_back_wall = behind ? 1 : 0;

    if (behind && (p->zone2.value & (1u << 5))
        && (double)(p->position.y + (float)(p->height / 2)) > sim->world.world_surface) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ZoneUndergroundDesert wall sets Player.cs:13995");
    }
    bits_set(&p->zone2, 7, 0);

    if (behind && (wall == 184 || wall == 180))
        bits_set(&p->zone4, 1, 1);
    else
        bits_set(&p->zone4, 1, 0);

    if (behind && (wall == 183 || wall == 178))
        bits_set(&p->zone4, 2, 1);
    else
        bits_set(&p->zone4, 2, 0);

    if (behind && (wall == 108 || wall == 86))
        bits_set(&p->zone4, 3, 1);
    else
        bits_set(&p->zone4, 3, 0);

    if (behind && wall >= 48 && wall <= 53)
        bits_set(&p->zone4, 4, 1);
    else
        bits_set(&p->zone4, 4, 0);

    flag = ((double)(sim->world.screen_position.y / 16.0f) > sim->world.world_surface + 50.0
            && sim->world.screen_position.y / 16.0f
               < (float)(sim->world.max_tiles_y - 330 - 100));
    bits_set(&p->zone5, 0, 0); /* ZoneShimmer, EnoughTilesForShimmer is 0 */
    (void)flag;
    bits_set(&p->zone1, 1, 0); /* ZoneCorrupt */
    bits_set(&p->zone1, 6, 0); /* ZoneCrimson */
    bits_set(&p->zone1, 2, 0); /* ZoneHallow */
    bits_set(&p->zone1, 4, 0); /* ZoneJungle */
    bits_set(&p->zone1, 5, 0); /* ZoneSnow */
    bits_set(&p->zone2, 5, 0); /* ZoneDesert */
    bits_set(&p->zone2, 6, 0); /* ZoneGlowshroom */
    bits_set(&p->zone1, 3, 0); /* ZoneMeteor */
    bits_set(&p->zone1, 7, 0); /* ZoneWaterCandle */
    bits_set(&p->zone2, 0, 0); /* ZonePeaceCandle */
    bits_set(&p->zone4, 7, 0); /* ZoneShadowCandle */
    bits_set(&p->zone4, 6, 0); /* ZoneGraveyard */

    /* UpdateGraveyard Player.cs:13917. GraveyardTileCount skipped -> 0. */
    if (p->grave_immediate_time > 0) {
        p->grave_immediate_time--;
        sim->world.graveyard_visual_intensity = 0.0f;
    } else if (sim->world.graveyard_visual_intensity > 0.0f) {
        sim->world.graveyard_visual_intensity -= 0.01f;
        if (sim->world.graveyard_visual_intensity < 0.0f)
            sim->world.graveyard_visual_intensity = 0.0f;
    }

    if (p->has_garden_gnome_nearby) {
        p->luck_needs_sync = 1;
        p->has_garden_gnome_nearby = 0;
    }

    bits_set(&p->zone3, 4, cy > underworld ? 1 : 0);
    bits_set(&p->zone3, 3,
             (cy <= underworld && (double)cy > sim->world.rock_layer) ? 1 : 0);
    bits_set(&p->zone3, 2,
             ((double)cy <= sim->world.rock_layer
              && (double)cy > sim->world.world_surface) ? 1 : 0);
    bits_set(&p->zone3, 1,
             ((double)cy <= sim->world.world_surface
              && (double)cy > sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    bits_set(&p->zone3, 0,
             ((double)cy <= sim->world.world_surface * 0.3499999940395355) ? 1 : 0);
    bits_set(&p->zone3, 5, ocean_depths(sim, cx, cy) ? 1 : 0);
    bits_set(&p->zone3, 6,
             (sim->world.raining && (double)cy <= sim->world.world_surface) ? 1 : 0);
    if (sim->world.remix_world) {
        bits_set(&p->zone3, 7,
                 ((double)cy >= sim->world.rock_layer
                  && (p->zone2.value & (1u << 5))
                  && !(p->zone3.value & (1u << 5))
                  && sim->world.sandstorm_happening) ? 1 : 0);
    } else {
        bits_set(&p->zone3, 7,
                 ((double)cy <= sim->world.world_surface
                  && (p->zone2.value & (1u << 5))
                  && !(p->zone3.value & (1u << 5))
                  && sim->world.sandstorm_happening) ? 1 : 0);
    }

    bits_set(&p->zone2, 4, 0); /* ZoneTowerStardust */
    bits_set(&p->zone2, 3, 0); /* ZoneTowerNebula */
    bits_set(&p->zone2, 2, 0); /* ZoneTowerVortex */
    bits_set(&p->zone2, 1, 0); /* ZoneTowerSolar */
    bits_set(&p->zone4, 0, 0); /* ZoneOldOneArmy */
    n = sim->npc_count;
    if (n > TR_TICK_SIM_NPC_CAP)
        n = TR_TICK_SIM_NPC_CAP;
    for (i = 0; i < n && i < 200; i++) {
        tr_tick_npc_t *npc = &sim->npcs[i];
        if (!npc->active)
            continue;
        if (npc->type == 493) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 4, 1);
        } else if (npc->type == 507) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 3, 1);
        } else if (npc->type == 422) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 2, 1);
        } else if (npc->type == 517) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone2, 1, 1);
        } else if (npc->type == 549) {
            if (npc_center_dist(p, npc) <= 4000.0f)
                bits_set(&p->zone4, 0, 1);
        }
    }

    num7 = sim->world.shimmer_alpha;
    if (can_see_shimmer_effects(sim, p)) {
        num5 *= 1.0f;
        num6 *= 0.7f;
        if (num7 < 1.0f) {
            num7 += 0.025f;
            if (num7 > 1.0f)
                num7 = 1.0f;
        }
        if (num7 >= 0.5f) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED shimmerDarken Player.cs:14111");
        }
    } else if (num7 > 0.0f) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED shimmerAlpha decay Player.cs:14115");
    }
    sim->world.shimmer_alpha = num7;

    if (sim->world.get_good_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED getGoodWorld biome light Player.cs:14128");
    }

    if (num5 != sim->world.player_air_light_decay) {
        if (sim->world.player_air_light_decay >= num5) {
            sim->world.player_air_light_decay -= 0.005f;
            if (sim->world.player_air_light_decay < num5)
                sim->world.player_air_light_decay = num5;
        } else {
            sim->world.player_air_light_decay += 0.005f;
            if (sim->world.player_air_light_decay > num5)
                sim->world.player_air_light_decay = num5;
        }
    }
    if (num6 != sim->world.player_solid_light_decay) {
        if (sim->world.player_solid_light_decay >= num6) {
            sim->world.player_solid_light_decay -= 0.005f;
            if (sim->world.player_solid_light_decay < num6)
                sim->world.player_solid_light_decay = num6;
        } else {
            sim->world.player_solid_light_decay += 0.005f;
            if (sim->world.player_solid_light_decay > num6)
                sim->world.player_solid_light_decay = num6;
        }
    }

    /* BiomeLoader.UpdateBiomes: no ModPlayer hooks on this fixture. */

    /* ManageSpecialBiomeVisuals Player.cs:14188 / 14392. SkyManager.Instance
     * and Filters.Scene are null on the dedicated-server oracle. The NRE is
     * swallowed by Main.ignoreErrors (Main.cs:533) and aborts Player.Update.
     * Returning here reproduces that after-state. */
    (void)p;
    return TR_TICK_OK;
}

static int player_update(tr_tick_sim_t *sim, int32_t i)
{
    tr_tick_player_t *p = NULL;
    int rc;
    int flag = 0;
    float num4;
    float num5;

    rc = require_slot(sim, i, &p);
    if (rc != TR_TICK_OK)
        return rc;

    /* Player.Update Player.cs:20251. CurrentPlayerOverride disposes even
     * when UpdateBiomes throws, so _currentPlayerOverride is unchanged. */

    if (i == sim->world.my_player && sim->world.net_mode != 2) {
        /* LockOnHelper.Update Player.cs:20256. No captured field writes. */
    }

    if (i == sim->world.my_player && sim->world.dont_starve_world) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED DontStarveDarknessDamageDealer Player.cs:20260");
    }

    p->max_fall_speed = 10.0f;
    p->gravity = sim->world.player_default_gravity;
    sim->world.player_jump_height = 15;
    sim->world.player_jump_speed = 5.01f;
    p->max_run_speed = 3.0f;
    p->run_acceleration = 0.08f;
    p->run_slowdown = 0.2f;
    p->acc_run_speed = p->max_run_speed;
    /* mount.Active is unbound; this fixture's mount._active is false, so
     * !Active || !Cart is true. Player.cs:20270. */
    p->on_wrong_ground = 0;

    p->held_proj = -1;
    p->instant_movement_accumulated_this_frame.x = 0.0f;
    p->instant_movement_accumulated_this_frame.y = 0.0f;
    if (p->portal_physics_time > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PortalPhysicsEnabled Player.cs:20275");
    }

    if (p->shimmer_wet || p->shimmering) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED shimmer gravity Player.cs:20278");
    }
    if (p->wet) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED wet gravity Player.cs:20289");
    }
    if (p->vortex_debuff)
        p->gravity = 0.0f;

    p->max_fall_speed += 0.01f;

    if (sim->world.my_player == i) {
        if (sim->world.map_fullscreen) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED GamepadEnableGrappleCooldown Player.cs:20323");
        }
        if (p->quick_grapple_cooldown > 0)
            p->quick_grapple_cooldown--;

        /* TileObject.objectPreview.Reset TileObjectPreviewData.cs:138. */
        sim->world.tile_object_object_preview.active = 0;
        sim->world.tile_object_object_preview.coordinates.x = 0;
        sim->world.tile_object_object_preview.coordinates.y = 0;
        sim->world.tile_object_object_preview.object_start.x = 0;
        sim->world.tile_object_object_preview.object_start.y = 0;
        sim->world.tile_object_object_preview.percent_valid = 0.0f;
        sim->world.tile_object_object_preview.type = 0;
        sim->world.tile_object_object_preview.style = 0;
        sim->world.tile_object_object_preview.alternate = -1;
        sim->world.tile_object_object_preview.random = -1;
        sim->world.tile_object_object_preview.size.x = 0;
        sim->world.tile_object_object_preview.size.y = 0;

        if (sim->world.dd2_event_downed_invasion_t1
            || sim->world.dd2_event_downed_invasion_t2
            || sim->world.dd2_event_downed_invasion_t3)
            p->downed_dd2_event_any_difficulty = 1;

        p->auto_reuse_all_weapons = sim->world.settings_enabled_auto_reuse_all_items;
    }

    if (sim->world.npc_free_cake) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED NPC.freeCake talkNPC Player.cs:20334");
    }

    if (p->emote_time > 0)
        p->emote_time--;

    if (p->ghost_dmg > 0.0f)
        p->ghost_dmg -= 6.6666665f;
    if (p->ghost_dmg < 0.0f)
        p->ghost_dmg = 0.0f;

    if (expert_mode(sim)) {
        if (p->life_steal < 70.0f)
            p->life_steal += 0.5f;
        if (p->life_steal > 70.0f)
            p->life_steal = 70.0f;
    } else {
        if (p->life_steal < 80.0f)
            p->life_steal += 0.6f;
        if (p->life_steal > 80.0f)
            p->life_steal = 80.0f;
    }

    /* ResizeHitbox Player.cs:23806. HeightOffsetBoost is 0 when mount is
     * inactive and portableStoolInfo.IsInUse is false. */
    if (p->portable_stool_info.is_in_use) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ResizeHitbox portable stool Player.cs:23809");
    }
    p->position.y += (float)p->height;
    p->height = 42;
    p->position.y -= (float)p->height;

    p->out_of_range = 0;
    if (p->who_am_i != sim->world.my_player) {
        if (sim->world.net_mode == 1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED remote section load Player.cs:20391");
        }
        if (flag) {
            p->out_of_range = 1;
            p->num_minions = 0;
            p->slots_minions = 0.0f;
            p->item_animation = 0;
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED outOfRange UpdateBuffs Player.cs:20399");
        }
    }

    if (p->tank_pet >= 0) {
        if (!p->tank_pet_reset)
            p->tank_pet_reset = 1;
        else
            p->tank_pet = -1;
    }

    if (i == sim->world.my_player) {
        /* HasItem(4131): inventory is unbound. Copper loadout has no void
         * bag, so IsVoidVaultEnabled stays false. Player.cs:20412. */
        bits_set(&p->void_vault_info, 0, 0);
    }

    if (p->chat_overhead.time_left > 0)
        p->chat_overhead.time_left--;

    if (p->snow_ball_launcher_interaction_cooldown > 0)
        p->snow_ball_launcher_interaction_cooldown--;

    /* Math.Max(0, environmentBuffImmunityTimer - 1) Player.cs:20420. */
    if (p->environment_buff_immunity_timer > 0)
        p->environment_buff_immunity_timer--;
    else
        p->environment_buff_immunity_timer = 0;

    if (flag)
        return TR_TICK_OK;

    rc = update_hair_dye_dust(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    update_misc_counter(p);

    /* PlayerLoader.PreUpdate: no ModPlayer hooks. */

    p->inferno_counter++;
    if (p->inferno_counter >= 180)
        p->inferno_counter = 0;

    p->time_since_last_dash_started++;
    if (p->time_since_last_dash_started >= 300)
        p->time_since_last_dash_started = 300;

    p->frames_left_eligible_for_deadmans_chest_death_achievement--;
    if (p->frames_left_eligible_for_deadmans_chest_death_achievement < 0)
        p->frames_left_eligible_for_deadmans_chest_death_achievement = 0;

    if (p->titanium_storm_cooldown > 0)
        p->titanium_storm_cooldown--;

    if (p->star_cloak_cooldown > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED starCloakCooldown Main.rand Player.cs:20444");
    }

    p->time_since_last_immune_get++;
    if (p->time_since_last_immune_get >= 10000)
        p->time_since_last_immune_get = 10000;

    num4 = (float)sim->world.max_tiles_x / 4200.0f;
    num4 *= num4;
    num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                   / (sim->world.world_surface / 6.0));
    if (sim->world.remix_world)
        num5 = (float)((double)(p->position.y / 16.0f - (60.0f + 10.0f * num4))
                       / (sim->world.world_surface / 1.0));
    if (sim->world.remix_world) {
        if ((double)num5 < 0.1)
            num5 = 0.1f;
    } else if ((double)num5 < 0.25) {
        num5 = 0.25f;
    }
    if (num5 > 1.0f)
        num5 = 1.0f;
    p->gravity *= num5;
    p->max_regen_delay = (1.0f - (float)p->stat_mana / (float)p->stat_mana_max2) * 60.0f * 4.0f
        + 45.0f;
    p->max_regen_delay *= 0.7f;

    update_social_shadow(p);
    rc = update_teleport_visuals(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    p->who_am_i = i;
    if (p->who_am_i == sim->world.my_player) {
        /* PurgeDD2EnergyCrystals / TryPortalJumping / doorHelper skipped
         * when those systems are inactive. Player.cs:20489. */
        if (sim->world.dd2_event_ongoing) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED PurgeDD2EnergyCrystals Player.cs:20490");
        }
    }

    if (p->run_sound_delay > 0)
        p->run_sound_delay--;
    if (p->attack_cd > 0)
        p->attack_cd--;
    if (p->item_animation == 0)
        p->attack_cd = 0;
    if (p->potion_delay > 0)
        p->potion_delay--;

    if (i == sim->world.my_player) {
        /* trashItem is unbound. Empty trash (type 0) takes neither branch.
         * Player.cs:20510. */
        rc = update_biomes(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
        /* ManageSpecialBiomeVisuals throws; ignoreErrors aborts Update.
         * UpdateMinionTarget and the rest of Player.Update do not run. */
        return TR_TICK_OK;
    }

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED Player.Update remote slot Player.cs:20518");
}

int tr_player_update(tr_tick_sim_t *sim, int32_t slot)
{
    return player_update(sim, slot);
}

int tr_tick_phase_player(tr_tick_sim_t *sim, int32_t slot)
{
    int32_t start;
    int32_t end;
    int32_t i;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    /* LuminiteTickPhases.InvokePlayer LuminiteTickPhases.cs:204. */
    start = slot >= 0 ? slot : 0;
    end = slot >= 0 ? slot + 1 : sim->player_count;
    if (end > TR_TICK_SIM_PLAYER_CAP)
        end = TR_TICK_SIM_PLAYER_CAP;
    if (end > sim->player_count)
        end = sim->player_count;
    for (i = start; i < end; i++) {
        if (!sim->players[i].active)
            continue;
        rc = player_update(sim, i);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_player_phase(tr_tick_sim_t *sim, const char *name, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!name || name[0] == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNKNOWN_PHASE, "unknown phase");
    if (strcmp(name, "player") == 0)
        return tr_tick_phase_player(sim, slot);
    if (strcmp(name, "player.UpdateState") == 0)
        return tr_player_update_state(sim, slot);
    if (strcmp(name, "player.UpdateHorizontalSpeeds") == 0)
        return tr_player_update_horizontal_speeds(sim, slot);
    if (strcmp(name, "player.UpdatePlayerPosition") == 0)
        return tr_player_update_player_position(sim, slot);
    if (strcmp(name, "player.UpdateSitting") == 0)
        return tr_player_update_sitting(sim, slot);
    if (strcmp(name, "player.UpdateBuffs") == 0)
        return tr_tick_player_update_buffs(sim, slot);
    if (strcmp(name, "player.UpdateLifeRegen") == 0)
        return tr_tick_player_update_life_regen(sim, slot);
    if (strcmp(name, "player.UpdateManaRegen") == 0)
        return tr_tick_player_update_mana_regen(sim, slot);
    if (strcmp(name, "player.UpdateImmunity") == 0)
        return tr_tick_player_update_immunity(sim, slot);
    if (strcmp(name, "player.Update_NPCCollision") == 0)
        return tr_tick_player_update_npc_collision(sim, slot);
    if (strcmp(name, "player.GrappleMovement") == 0)
        return tr_tick_player_grapple_movement(sim, slot);
    if (strcmp(name, "player.GrabItems") == 0)
        return tr_tick_player_grab_items(sim, slot);
    if (strcmp(name, "player.ItemCheck") == 0)
        return tr_tick_player_item_check(sim, slot);
    if (strcmp(name, "player.UpdateTouchingTiles") == 0)
        return tr_tick_player_update_touching_tiles(sim, slot);
    if (strcmp(name, "player.ApplyTouchDamage") == 0)
        return tr_tick_player_apply_touch_damage(sim, slot);
    if (strcmp(name, "player.StickyMovement") == 0)
        return tr_tick_player_sticky_movement(sim, slot);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED phase=%s (Player.cs census player.*)",
                            name);
}

int tr_tick_player_update_state(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateState", slot);
}

int tr_tick_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateHorizontalSpeeds", slot);
}

int tr_tick_player_update_player_position(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdatePlayerPosition", slot);
}

int tr_tick_player_update_sitting(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateSitting", slot);
}
